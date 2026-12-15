#!/usr/bin/env python3
"""Check all 88 notes from reset on every body with the same first strike draw.

Build the offline probe and analyze its native float stream using NumPy.

  cmake --build build-dsp --target KeyraKeyboardProbe
  python3 Tools/audit_keyboard.py build-dsp/KeyraKeyboardProbe results.csv --jobs 3

By default only the piano body changes. Add --factory to use each piano's
named preset with its own microphones, room, width and voicing.
Each record contains one second of 48 kHz stereo output. The key is
held 600 ms. Times in this script are ms after output latency. The probe
resets before every isolated strike. No cross-note averaging is applied
to the audio. The CSV preserves the raw measurements. Review flags are advisory.
"""
import argparse
import csv
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

PIANOS = ('concert', 'parlor', 'baby', 'upright', 'studio')
VELOCITIES = (1, 8, 24, 40, 64, 80, 96, 100, 112, 127)
RATE = 48000


def db(power):
    return 10 * np.log10(np.maximum(power, 1e-30))


def measure(record, body, velocity, note):
    x = record[96:].astype(float)
    if not np.isfinite(record).all() or np.max(np.abs(record)) > 1:
        raise ValueError(f'unsafe sample on {body} {velocity} {note}')
    power = np.mean(x*x, axis=1)

    def rms(a, b):
        return db(power[a*48:b*48].mean())

    if not np.any(power[:4800]):
        raise ValueError(f'silent attack on {body} {velocity} {note}')
    peak = np.max(np.abs(record))
    lr = x[2400:24000]
    l, r = np.mean(lr*lr, axis=0)
    if min(l, r) <= 0:
        raise ValueError(f'silent channel on {body} {velocity} {note}')
    mono = db(np.mean(lr.mean(axis=1)**2)/np.mean(lr*lr))
    # Spectrum of both channels. A sum to mono could hide a phase null.
    y = x[960:24960]
    spectrum = np.fft.rfft(y*np.hanning(len(y))[:, None], n=32768, axis=0)
    p = np.sum(np.abs(spectrum)**2, axis=1)
    f = np.fft.rfftfreq(32768, 1/RATE)
    f0 = 440 * 2**((note-69)/12)
    # The strongest peak near the expected pitch. At the top allow for
    # stretch, in the bass for FFT resolution. Report weak fundamentals too.
    ix = np.flatnonzero(np.abs(f-f0) <= max(.078*f0, 5))
    i = ix[p[ix].argmax()]
    a, b, c = db(p[i-1:i+2])
    offset = np.clip(.5*(a-c)/min(-1e-20, a-2*b+c), -.5, .5)
    cents = 1200*np.log2((i+offset)*f[1]/f0)
    part = db(p[ix].sum()/p.sum())
    selected = f >= .70*f0
    bright = np.average(np.log2(f[selected]/f0), weights=p[selected])
    # Locate unusually isolated high-frequency impulses *after* the attack.
    # Compare the worst 1 ms fourth-difference energy with 8 ms on either
    # side. Save its actual level to avoid promoting inaudible tail events.
    diff = np.diff(x, n=4, axis=0)
    clicks = db(np.mean(diff[:997*48].reshape(997, 48, 2)**2, axis=(1, 2)))
    score = clicks[8:-8] - np.median(np.lib.stride_tricks.sliding_window_view(clicks, 17), axis=1)
    # A quiet tail can have a higher contrast than a glitch early on.
    # Check every eligible bin before picking the one to show in the CSV.
    contrast = score[42:]
    above_floor = clicks[50:-8] > -80
    if np.any(above_floor & (contrast > 15)):
        contrast = np.where(above_floor, contrast, -np.inf)
    t = 50 + np.argmax(contrast)
    return dict(piano=body, note=note, velocity=velocity, peak=db(float(peak)**2),
                attack=rms(0,70), level=rms(50,500), body_level=rms(0,600),
                decay=rms(400,580)-rms(40,160), release=rms(600,680),
                tail=rms(850,990), balance=db(r)-db(l), mono=mono,
                coherence=np.mean(lr[:,0]*lr[:,1])/np.sqrt(l*r), brightness=bright,
                cents=cents, fundamental=part, sub=db(p[~selected].sum()/p.sum()),
                air=db(p[f>12000].sum()/p.sum()), impulse_ms=t,
                impulse_contrast=score[t-8], impulse_db=clicks[t])


def analyze(data, b, v):
    matrix = np.frombuffer(data, dtype=np.float32).reshape(88, RATE, 2)
    return [measure(x, PIANOS[b], v, k+21) for k, x in enumerate(matrix)]


def review(rows):
    # This compares isolated strikes. Musical repeats depend on the state
    # of the action and strings and need their own test.
    by_key = {(r['piano'], r['note'], r['velocity']): r for r in rows}
    pairs = [(by_key[p, n, lo], by_key[p, n, hi])
             for p in PIANOS for n in range(21, 109)
             for lo, hi in zip(VELOCITIES, VELOCITIES[1:])]
    print(f"{len(rows)} strikes, largest sample {max(r['peak'] for r in rows):.2f} dBFS")
    for field in ('body_level', 'level', 'attack'):
        drops = [(a, b) for a, b in pairs if b[field] < a[field]]
        if drops:
            a, b = min(drops, key=lambda pair: pair[1][field] - pair[0][field])
            delta = b[field] - a[field]
            print(f"{field} decreases on {len(drops)} of {len(pairs)} steps. Worst change {delta:.2f} dB "
                  f"on {a['piano']} MIDI {a['note']} at {a['velocity']} to {b['velocity']}")
        else:
            print(f"{field} never falls across {len(pairs)} velocity steps")
    for label, flag in (
        ('Mono loss above 10 dB', lambda r: r['mono'] < -10),
        ('Channel imbalance above 10 dB', lambda r: abs(r['balance']) > 10),
        ('Impulse above -80 dB with more than 15 dB contrast',
         lambda r: r['impulse_contrast'] > 15 and r['impulse_db'] > -80),
    ):
        hits = [r for r in rows if flag(r)]
        print(f"{label} on {len(hits)} strikes across "
              f"{len({(r['piano'], r['note']) for r in hits})} keys")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    parser.add_argument('csv', type=Path)
    parser.add_argument('--jobs', type=int, default=2)
    parser.add_argument('--factory', action='store_true', help="load each piano's named factory preset")
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")

    def task(pair):
        b, v = pair
        command = [str(args.probe.resolve()), str(b), str(v)]
        if args.factory:
            command.append('--factory')
        audio = subprocess.check_output(command)
        return analyze(audio, b, v)

    with ThreadPoolExecutor(args.jobs) as pool, args.csv.open('w', newline='') as fp:
        jobs = [(b, v) for b in range(len(PIANOS)) for v in VELOCITIES]
        all_rows = []
        writer = None
        for rows in pool.map(task, jobs):
            if writer is None:
                writer = csv.DictWriter(fp, fieldnames=rows[0], lineterminator='\n')
                writer.writeheader()
            writer.writerows(rows)
            all_rows.extend(rows)
    review(all_rows)


if __name__ == '__main__':
    main()
