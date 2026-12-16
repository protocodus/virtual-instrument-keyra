#!/usr/bin/env python3
"""Is any key out of tune, or out of line with the keys beside it?

  cmake --build build-dsp --target KeyraKeyboardProbe render_model
  python3 Tools/audit_neighbours.py build-dsp results.csv [--jobs 5] [--factory]

Every key of every piano is struck alone from reset at steady velocities,
held 3.6 s and heard through the default panel (--factory: each piano's own
preset). 48 kHz, latency removed. Per strike:

pitch     cents between what sounds and what the tuner set (render_model
          --report: the stretch and the string's inharmonicity). Each of the
          first eight partials is read as the peak of a Hann-windowed
          spectrum from 60 ms to 1.5 s (3 s below C3); the key's pitch is
          their mean, weighted by K-weighted power, so it counts the
          partials the ear hears.
pitch1    the same for the first partial alone, where it carries > -20 dB.
loud      K-weighted level (BS.1770), 0 to 500 ms, dB.
attack    the same, 0 to 50 ms, against loud.
bright    the K-weighted mean of log2(f/f1), octaves, 20 to 500 ms.
o0..o4    level of the partials in each octave above the fundamental
          (f1 to 2 f1, ...) against the whole, dB, 20 to 500 ms.
knock     what lies under 0.7 f1, against the whole, dB, 0 to 100 ms.
early     fall in level, dB/s, 0.1 to 0.6 s; late: 0.8 to 3.4 s.
beat      rms of the fundamental's level about its line, dB, 0.2 to 3.4 s.
ring      K-weighted level 350 ms after the key is let go, against loud.

A key's residual in a measure is its value less a line fitted through the
four keys either side of it, the key itself left out (Theil-Sen, so one odd
neighbour does not mark its neighbours). Nothing is compared with a recording.
"""
import argparse, csv, subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
from scipy import signal

PIANOS = ('concert', 'parlor', 'baby', 'upright', 'studio')
VELOCITIES = (16, 40, 64, 96, 120)
RATE, SECONDS = 48000, 4
MEASURES = ('pitch', 'pitch1', 'loud', 'attack', 'bright', 'o0', 'o1', 'o2', 'o3', 'o4',
            'knock', 'early', 'late', 'beat', 'ring')
NAMES = 'C C# D D# E F F# G G# A A# B'.split()


def name(n): return f'{NAMES[n % 12]}{n // 12 - 1}'
def db(p): return 10 * np.log10(np.maximum(p, 1e-30))


# BS.1770-4's two filters at 48 kHz.
K = np.array([[1.53512485958697, -2.69169618940638, 1.19839281085285, 1, -1.69065929318241, 0.73248077421585],
              [1, -2, 1, 1, -1.99004745483398, 0.99007225036621]])


def design(build, piano):
    """Hertz of each partial as tuned, by key, from the model's own report."""
    out = subprocess.check_output([str(build / 'render_model'), '--report', '--body', piano], text=True)
    table = {}
    for line in out.splitlines():
        v = line.split()
        if len(v) == 9 and v[0].isdigit():
            hertz, b, cents = float(v[3]), float(v[6]), float(v[7])
            f1 = hertz * 2 ** (cents / 1200)
            n = np.arange(1, 161)
            table[int(v[0]) + 21] = f1 * n * np.sqrt((1 + b * n * n) / (1 + b))
    assert len(table) == 88
    return table


def peak(f, p, centre, half):
    ix = np.flatnonzero(np.abs(f - centre) <= half)
    i = ix[p[ix].argmax()]
    a, b, c = db(p[i-1:i+2])
    return f[i] + np.clip(.5 * (a - c) / min(-1e-20, a - 2*b + c), -.5, .5) * f[1], p[ix].sum()


def measure(record, note, partials):
    x = record[96:].astype(float)
    k = signal.sosfilt(K, x, axis=0)
    def rms(a, b): return float(db(np.mean(k[int(a*RATE):int(b*RATE)] ** 2) * 2))
    f1 = partials[0]
    row = {'loud': rms(0, .5)}
    row['attack'] = rms(0, .05) - row['loud']
    row['ring'] = rms(3.9, 3.98) - row['loud']
    # Pitch.
    end = 3.0 if note < 48 else 1.5
    y = x[int(.06*RATE):int(end*RATE)]
    size = 1 << 19
    s = np.fft.rfft(y * np.hanning(len(y))[:, None], n=size, axis=0)
    p = np.sum(np.abs(s)**2, axis=1)
    f = np.fft.rfftfreq(size, 1/RATE)
    _, h = signal.sosfreqz(K, f, fs=RATE)
    pk = p * np.abs(h)**2
    cents, weight = [], []
    for n in range(8):
        c = partials[n]
        if c > 15000: break
        hz, _ = peak(f, p, c, max(2/end, c * .02))
        w = pk[np.abs(f - c) <= max(2/end, c * .02)].sum()
        cents.append(1200*np.log2(hz/c)); weight.append(w)
    weight = np.array(weight); cents = np.array(cents)
    row['pitch'] = float(np.average(cents, weights=weight))
    row['pitch1'] = float(cents[0]) if weight[0] > .01 * weight.sum() else float('nan')
    for n in range(8): row[f'c{n+1}'] = float(cents[n]) if n < len(cents) else float('nan')
    # Timbre.
    y = k[int(.02*RATE):int(.5*RATE)]
    s = np.fft.rfft(y * np.hanning(len(y))[:, None], n=65536, axis=0)
    p = np.sum(np.abs(s)**2, axis=1); f = np.fft.rfftfreq(65536, 1/RATE)
    up = f >= .7*f1
    row['bright'] = float(np.average(np.log2(f[up]/f1), weights=p[up]))
    for o in range(5):
        lo, hi = f1 * 2**o * .75 ** .5, f1 * 2**(o+1) * .75 ** .5
        row[f'o{o}'] = float(db(p[(f >= lo) & (f < hi)].sum() / p.sum())) if hi < 20000 else float('nan')
    y = x[:int(.1*RATE)]
    s = np.fft.rfft(y * signal.windows.tukey(len(y), .2)[:, None], n=32768, axis=0)
    p = np.sum(np.abs(s)**2, axis=1); f = np.fft.rfftfreq(32768, 1/RATE)
    row['knock'] = float(db(p[(f > 25) & (f < .7*f1)].sum() / p.sum())) if note >= 48 else float('nan')
    # Decay.
    hop = RATE // 50
    e = db(np.add.reduceat(np.sum(k**2, axis=1), np.arange(0, 3*RATE + RATE//2, hop)) / hop)
    t = (np.arange(len(e)) + .5) / 50
    def slope(a, b):
        m = (t >= a) & (t < b)
        return float(np.polyfit(t[m], e[m], 1)[0])
    row['early'], row['late'] = slope(.1, .6), slope(.8, 3.4)
    half = min(.3*f1, 40)
    band = signal.sosfiltfilt(signal.butter(2, [f1 - half, f1 + half], 'bandpass', fs=RATE, output='sos'), x, axis=0)
    e = db(np.add.reduceat(np.sum(band**2, axis=1), np.arange(0, 3*RATE + RATE//2, hop)) / hop)
    m = (t >= .2) & (t < 3.4)
    c = np.polyfit(t[m], e[m], 2)
    row['beat'] = float(np.std(e[m] - np.polyval(c, t[m])))
    return row


def residuals(values):
    out = np.full(len(values), np.nan)
    for i in range(len(values)):
        j = np.array([q for q in range(max(0, i-4), min(len(values), i+5)) if q != i and np.isfinite(values[q])])
        if len(j) < 4 or not np.isfinite(values[i]): continue
        v = values[j]
        a, b = np.triu_indices(len(j), 1)
        m = np.median((v[b]-v[a]) / (j[b]-j[a]))
        out[i] = values[i] - np.median(v - m*(j-i))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('build', type=Path); ap.add_argument('csv', type=Path)
    ap.add_argument('--jobs', type=int, default=4)
    ap.add_argument('--factory', action='store_true')
    ap.add_argument('--worst', type=int, default=4)
    a = ap.parse_args()
    build = a.build.resolve()

    def task(job):
        b, v = job
        tuned = design(build, PIANOS[b])
        cmd = [str(build / 'KeyraKeyboardProbe'), str(b), str(v), '--steady', '--seconds', str(SECONDS)]
        if a.factory: cmd.append('--factory')
        data = np.frombuffer(subprocess.check_output(cmd), np.float32).reshape(88, SECONDS*RATE, 2)
        return [dict(piano=PIANOS[b], velocity=v, note=n, **measure(data[n-21], n, tuned[n])) for n in range(21, 109)]

    jobs = [(b, v) for b in range(5) for v in VELOCITIES]
    with ThreadPoolExecutor(a.jobs) as pool: rows = [r for rs in pool.map(task, jobs) for r in rs]
    for b, v in jobs:
        run = [r for r in rows if r['piano'] == PIANOS[b] and r['velocity'] == v]
        for m in MEASURES:
            for r, d in zip(run, residuals(np.array([r[m] for r in run]))): r['d_' + m] = d
    with a.csv.open('w', newline='') as fp:
        w = csv.DictWriter(fp, fieldnames=rows[0], lineterminator='\n'); w.writeheader(); w.writerows(rows)
    print(f'{"measure":8} {"piano":8} {"rms":>6}  furthest keys from their neighbours (median over velocities)')
    for m in MEASURES:
        for p in PIANOS:
            d = np.array([[r['d_' + m] for r in rows if r['piano'] == p and r['velocity'] == v] for v in VELOCITIES])
            with np.errstate(all='ignore'):
                mid = np.array([np.median(c[np.isfinite(c)]) if np.isfinite(c).sum() > 2 else np.nan for c in d.T])
            order = np.argsort(-np.abs(np.nan_to_num(mid)))[:a.worst]
            print(f'{m:8} {p:8} {np.sqrt(np.nanmean(d**2)):6.2f}  ' + '  '.join(f'{name(i+21)} {mid[i]:+.1f}' for i in order))


if __name__ == '__main__':
    main()
