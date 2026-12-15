#!/usr/bin/env python3
"""Fit a fixed Close scattering field for each board from 3.4.3's own output.

See Docs/validation/pickup-2026-12-12.md. The temporary, instrumented renderer
never enters the product. A normal build only needs the generated header.
"""
import argparse
import csv
import os
from pathlib import Path
import subprocess
import tempfile

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
REFERENCE = "fd31abd487a2e701dc4d7eb3881f620b0d122e26"
BODIES = ("concert", "parlor", "baby", "upright", "studio")
WIDTH = (.82, .75, .65, .75, .60)
BATCHES = (("capture", (8, 64, 127)), ("extra", (1, 96)))
# A4 in Hz, lid travel, unison spread, MIDI velocity. Exercise tuning
# changes at low velocities, where a single partial can dominate a key.
SWEEP = ((432, 1, .2, 20), (436, 1, .1, 16), (440, 1, .1, 12),
         (444, 1, .1, 16), (448, 1, .2, 20), (440, .5, .3, 32),
         (444, .15, .65, 100), (436, .35, .45, 80))
LID = ((436, .8, .08, 20), (440, .8, .08, 20), (444, .8, .08, 20),
       (438, .96, .12, 12), (442, .96, .12, 12), (440, .6, .45, 80),
       (444, .3, .8, 116), (436, .2, .8, 116))
SHUT = ((436, 0, .35, 18), (440, 0, .35, 18), (444, 0, .35, 18),
        (436, .35, .35, 24), (440, .35, .35, 24), (444, .35, .35, 24),
        (436, .6, .35, 32), (444, .6, .35, 32))
SOFT = ((436, .15, .55, 8), (440, .15, .55, 8), (444, .15, .55, 8),
        (436, .4, .45, 16), (440, .4, .45, 16), (444, .4, .45, 16))
MODES = 224
SIZE = 2 * MODES

DRIVER = r"""
#include "DSP/KeyraPresets.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>

void resetProbe();
int main() {
  keyra::Engine e(48000);
  int b, n, v;
  while (std::scanf("%d %d %d", &b, &n, &v) == 3) {
    keyra::Parameters p{};
    p.body = static_cast<keyra::model::Body>(b);
    if (!std::getenv("BODY")) {
      for (const auto& a : keyra::factoryPresets)
        if (a.body == p.body) { p = keyra::withPreset(p,a); break; }
    }
    float tuning, lid, detune;
    if (std::getenv("SWEEP")) {
      if (std::scanf("%f %f %f",&tuning,&lid,&detune)!=3) std::abort();
      p.tuning=tuning; p.lid=lid; p.detune=detune; p.mechanics=0;
      p.roomHeard=false; p.width=.75f;
    }
    e.setParameters(p);
    e.reset();
    e.noteOn(n, v/127.f);
    resetProbe();
    double l=0, r=0, m=0;
    float x[128], y[128];
    for (int at=0; at<24000;) {
      const int count = std::min(24000-at, 55+(at%31));
      e.process(x,y,count);
      if (std::getenv("SWEEP")) for(int j=0; j<count; ++j) {
        if (at+j<2400+e.outputLatencySamples()) continue;
        const double a=x[j], b=y[j];
        l+=a*a; r+=b*b; m+=(a+b)*(a+b);
      }
      at += count;
    }
    if (std::getenv("SWEEP"))
      std::fprintf(stderr,"%.10f %.10f\n",10*std::log10(r/l),10*std::log10(m/(2*(l+r))));
  }
  return std::ferror(stdout) ? 1 : 0;
}
"""


def instrument(src):
    # The block endpoint has both the instantaneous modal state and the
    # pressure that reached the two capsules. Vary block sizes to avoid
    # sampling at a fixed phase of a partial.
    def insert(text, match, code):
        if text.count(match) != 1:
            raise ValueError(f"Unexpected reference source around {match}")
        return text.replace(match, match + code)

    src = """#include <cstdio>
#include <cstdlib>
static int atFrame=0, pickFrame=0;
static float micValues[2]{};
void resetProbe() { atFrame=0; pickFrame=1; }
""" + src
    src = insert(src, "  calibrateClosePair(t);", """
  if (const char* path = std::getenv("MEASURE")) {
    auto* f=std::fopen(path,body==0?"wb":"ab");
    if (!f) std::abort();
    std::fwrite(t.diffuse[0],sizeof(float),4*224,f);
    std::fwrite(t.modeHertz,sizeof(float),224,f);
    if (std::fclose(f)) std::abort();
  }""")
    src = insert(src, "      if(left){\n        const double lvl=levelNow[m];", """
        if (pickFrame) {
          const int j=frames-1;
          if (m==0) micValues[0]=micValues[1]=0;
          micValues[0]+=levelNow[m]*(o0[j]+earlyCh[0][j]+rShare*roomL[j]);
          micValues[1]+=levelNow[m]*(o1[j]+earlyCh[1][j]+rShare*roomR[j]);
        }""")
    return insert(src, "      stemExceeded|=radiateBlock(mixRadiation,mixEarly,0,micCount,"
                       "mixHeard,left,right,mics,sameBoard,frames);", """
      if (pickFrame && (atFrame+=frames)>=pickFrame) {
        const float obs[]={float(atFrame),float(levelNow[0]),micValues[0],micValues[1]};
        std::fwrite(obs,sizeof(float),4,stdout);
        std::fwrite(mixRadiation.boardRe,sizeof(float),224,stdout);
        std::fwrite(mixRadiation.boardIm,sizeof(float),224,stdout);
        pickFrame+=83+(pickFrame%13);
      }""")


def build_probe(work):
    shared = ROOT / "External/ProtocodusDSP"

    def git(*args, cwd=ROOT):
        return subprocess.check_output(["git", *args], cwd=cwd, text=True).strip()

    expected = git("rev-parse", REFERENCE + ":External/ProtocodusDSP")
    if git("rev-parse", "HEAD", cwd=shared) != expected or git("status", "--porcelain", "--", "Source", cwd=shared):
        raise ValueError(f"Requires clean shared DSP sources at {expected}")
    dsp = work / "Source/DSP"
    dsp.mkdir(parents=True)
    for name in git("ls-tree", "-r", "--name-only", REFERENCE, "Source/DSP").splitlines():
        content = subprocess.check_output(["git", "show", f"{REFERENCE}:{name}"], cwd=ROOT)
        if name.endswith("/PianoModel.cpp"):
            content = instrument(content.decode()).encode()
        (work / name).write_bytes(content)
    driver = work / "probe.cpp"
    driver.write_text(DRIVER)
    program = work / "probe"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=gnu++17", "-O3", "-DNDEBUG", "-fno-builtin",
                    "-I", work / "Source", "-I", shared / "Source", driver, dsp / "KeyraEngine.cpp",
                    dsp / "PianoModel.cpp", "-o", program], check=True)
    return program


def layouts(body):
    # Concert already opens on its factory settings.
    return (1,) if body == 0 else (1, 0)


def settings_for(body):
    # The long Concert and the Studio's mixed Close/XY pickup also
    # showed pressure nulls at intermediate lid positions on soft notes.
    sweeps = (("sweep", SWEEP), ("lid", LID))
    if BODIES[body] in ("concert", "studio"):
        sweeps += (("shut", SHUT), ("soft", SOFT))
    return sweeps


def sweep(directory, program, env, body, name, settings):
    notes = "".join(f"{body} {key} {v} {hz} {lid} {spread}\n"
                    for key in range(21, 109) for hz, lid, spread, v in settings)
    with (directory / f"{name}{body}.bin").open("wb") as stream:
        result = subprocess.run([program], input=notes.encode(), stdout=stream, stderr=subprocess.PIPE,
                                check=True, env=dict(env, BODY="1", SWEEP="1"))
    (directory / f"{name}{body}.txt").write_bytes(result.stderr)


def capture(directory):
    env = {k: v for k, v in os.environ.items() if k not in ("BODY", "MEASURE", "SWEEP")}
    with tempfile.TemporaryDirectory() as work:
        program = build_probe(Path(work))
        subprocess.run([program], env=dict(env, MEASURE=str(directory / "raw.f32")),
                       stdin=subprocess.DEVNULL, check=True)
        for body in range(5):
            for name, settings in settings_for(body):
                sweep(directory, program, env, body, name, settings)
            for plain in layouts(body):
                for batch, velocities in BATCHES:
                    path = directory / f"{batch}{body}{plain}.bin"
                    notes = "".join(f"{body} {key} {v}\n" for key in range(21, 109) for v in velocities)
                    print("Measuring", path.name, flush=True)
                    with path.open("wb") as stream:
                        subprocess.run([program], input=notes.encode(), stdout=stream, check=True,
                                       env=dict(env, BODY="1") if plain else env)


def references(bodies, factory):
    result = {}
    for plain, path in enumerate((factory, bodies)):
        with path.open() as stream:
            for row in csv.DictReader(stream):
                key = (plain, BODIES.index(row["piano"]), int(row["note"]), int(row["velocity"]))
                result[key] = (float(row["balance"]), float(row["mono"]))
    return result


def observations(directory, body, scale, reference):
    keys, pieces = [], []
    for plain in layouts(body):
        for batch, velocities in BATCHES:
            path = directory / f"{batch}{body}{plain}.bin"
            records = np.fromfile(path, "<f4").reshape(len(velocities) * 88, 271, SIZE + 4)
            if not np.isfinite(records).all() or not np.all(records[:, :, 0] == records[0, :, 0]):
                raise ValueError(f"Inconsistent probe records in {path}")
            keys.extend((plain, body, key, v) for key in range(21, 109) for v in velocities)
            pieces.append(records)
    points = np.concatenate(pieces)
    measured = np.array([reference[k] for k in keys])
    widths = [(.82 if k[0] else WIDTH[body]) / .75 for k in keys]
    matrix = .5 * np.array([[[1+w, 1-w], [1-w, 1+w]] for w in widths])
    held = points[0, :, 0] >= 2400
    pressure = points[:, :, 2:4].astype(float) @ matrix
    modes = points[:, :, 4:] * points[:, :, 1, None]
    modes *= scale[None, None, :].astype("f")
    # Give a pianissimo attack as much weight as a loud one.
    rms = (pressure[:, held, :] ** 2).mean((1, 2)) ** .5
    modes /= rms[:, None, None].astype("f")
    pressure /= rms[:, None, None]
    # The dry sweeps already have a full-rate energy reference from the driver.
    observations = []
    for name, settings in settings_for(body):
        count = 88 * len(settings)
        points = np.fromfile(directory / f"{name}{body}.bin", "<f4").reshape(count, 271, SIZE + 4)
        if not np.isfinite(points).all() or not np.all((points[:, :, 0] >= 2400) == held):
            raise ValueError(f"Inconsistent tuning records for body {body}")
        dry = points[:, :, 2:4].astype(float)
        board = points[:, :, 4:] * points[:, :, 1, None]
        board *= scale[None, None, :].astype("f")
        rms = (dry[:, held, :] ** 2).mean((1, 2)) ** .5
        board /= rms[:, None, None].astype("f")
        dry /= rms[:, None, None]
        measured = np.vstack((measured, np.loadtxt(directory / f"{name}{body}.txt")))
        observations.append((board, dry, np.tile(np.eye(2), (count, 1, 1))))
    return (np.concatenate([modes] + [o[0] for o in observations]),
            np.concatenate([pressure] + [o[1] for o in observations]),
            np.concatenate([matrix] + [o[2] for o in observations]), held, measured)


def levels(signal):
    power = np.mean(signal * signal, axis=1)
    mono = (signal.mean(2) ** 2).mean(1)
    return np.column_stack((10 * np.log10(power[:, 1] / power[:, 0]),
                            10 * np.log10(mono / power.mean(1)),
                            10 * np.log10(power.mean(1))))


def fit(directory, body, reference):
    table = np.fromfile(directory / "raw.f32", "<f4").reshape(5, 5, MODES)[body].astype(float)
    scale = np.tile(np.sqrt((table[:4] ** 2).sum(0) * .5), 2)
    # Preserve the Concert's distinctive upper contour and bridge response.
    if body == 0:
        scale *= np.tile(np.clip((1380 - table[4]) / 510, .05, 1), 2)
    modes, pressure, width, held, measured = observations(directory, body, scale, reference)
    sustain = np.ascontiguousarray(modes[:, held])
    attack = np.ascontiguousarray(modes[:, ~held])
    x = sustain.reshape(-1, SIZE)
    a = attack.reshape(-1, SIZE)
    penalty = (x.T @ x / sustain.shape[1] + .14 * (a.T @ a) / attack.shape[1] + .05 * np.eye(SIZE))
    # Correct for the sparse observation times and the rest of the output
    # chain using the full-band, full-rate stereo audit of the same strikes.
    residual = measured - levels(pressure[:, held])[:, :2]
    count = 88 * sum(len(settings) for _, settings in settings_for(body))
    other = np.arange(len(measured)) >= len(measured) - count
    limit = np.where(other, 5.6, 5.65)
    fold = np.where(other, 7.5, 7.)
    importance = np.where(other, 1.2, 1.3)
    # Retain the fully open reference while checking soft strikes at
    # shorter lid positions, where the direct arrivals are different.
    extra = count - 88 * (len(SWEEP) + len(LID))
    if extra:
        importance[-extra:] = 1.
        limit[-extra:] = 6.
    regularization = .012 if extra else .020
    delta = np.zeros((SIZE, 2))
    for _ in range(6):
        current = pressure[:, held] + (sustain @ delta.astype("f")) @ width
        db = levels(current)
        db[:, :2] += residual

        def gradient(channel):
            signal = current @ channel
            product = np.einsum("ntk,nt->nk", sustain, signal, dtype="d", optimize=False)
            power = np.einsum("nt,nt->n", signal, signal)
            ratio = product / np.maximum(power, 1e-12)[:, None]
            return ratio[:, None, :] * (width @ channel)[:, :, None] * (20 / np.log(10.))

        left = gradient(np.array([1., 0.]))
        right = gradient(np.array([0., 1.]))
        mono = gradient(np.array([.5, .5]))
        share = 1 / (1 + 10 ** (db[:, 0] / 10))
        total = left * share[:, None, None] + right * (1-share[:, None, None])
        terms = ((right-left, db[:, 0] - np.clip(db[:, 0], -limit, limit), 1.),
                 (mono-total, np.minimum(db[:, 1] + fold, 0.), 1.6),
                 (total, db[:, 2], 1.3))
        rows, targets = [], []
        for derivative, deviation, weight in terms:
            active = np.ones(len(db), bool) if derivative is total else abs(deviation) > 0
            weight = weight * importance[active]
            row = derivative[active].reshape(-1, SIZE * 2) * weight[:, None]
            rows.append(row)
            targets.append(row @ delta.T.reshape(-1) - deviation[active] * weight)
        design = np.concatenate(rows)
        normal = design.T @ design
        for start in (0, SIZE):
            # Pressure to dB squared, divided between the two channels.
            normal[start:start+SIZE, start:start+SIZE] += penalty * regularization * 37.72
        target = np.linalg.solve(normal, design.T @ np.concatenate(targets)).reshape(2, SIZE).T
        delta += .65 * (target - delta)

    result = (delta.T * scale).astype("<f4")
    if body == 0:
        # Stop short of the entire least-squares displacement. A full move
        # overemphasises Close in a two-handed chord on this board.
        result *= .85
        # Preserve the common motion below about one wavelength across
        # the long axis. This is a soft weight on the correction.
        freq = table[4].astype("f")
        result *= np.tile(freq / np.sqrt(170.**2 + freq*freq), 2)
        # A bridge-only fit steers keybed impacts the wrong way. In the
        # lower-middle modes retain more of the original case image.
        result *= np.tile(1 - .5*np.exp(-.5*((freq-550)/65)**2), 2)
    return result


def write_header(source, destination):
    delta = np.asarray(source, dtype='<f4').reshape(5, 2, 2, 224)
    if not np.all(np.isfinite(delta)):
        raise ValueError("Nonfinite board correction")
    with open(destination, 'w') as stream:
        print('// Written by Tools/calibrate_pickup.py. See Docs/validation/pickup-2026-12-12.md.', file=stream)
        print('#pragma once\nnamespace keyra { namespace model {', file=stream)
        print('// Scattered pressure per board, Close channel, modal quadrature and mode.', file=stream)
        print('constexpr float closeScatterChange[5][2][2][224]{', file=stream)
        for body in delta:
            print('  {', file=stream)
            for pair in body:
                print('    {', file=stream)
                for part in pair:
                    print('      {', file=stream)
                    for group in part.reshape(-1, 8):
                        print('        ' + ','.join('0.f' if v == 0 else f'{float(v):.8e}f' for v in group) + ',', file=stream)
                    print('      },', file=stream)
                print('    },', file=stream)
            print('  },', file=stream)
        print('};\n}}', file=stream)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bodies", required=True, type=Path, help="3.4.3 default keyboard CSV")
    parser.add_argument("--factory", required=True, type=Path, help="3.4.3 factory keyboard CSV")
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--cache", type=Path, help="save or reuse a complete set of probe records")
    args = parser.parse_args()
    reference = references(args.bodies, args.factory)
    with tempfile.TemporaryDirectory() as work:
        directory = args.cache or Path(work)
        directory.mkdir(parents=True, exist_ok=True)
        if not (directory / "raw.f32").exists():
            capture(directory)
        result = np.array([fit(directory, body, reference) for body in range(5)])
        write_header(result, args.output)


if __name__ == "__main__":
    main()
