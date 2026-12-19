#!/usr/bin/env python3
"""How a note's fundamental dies in its first second, against recorded pianos.

  cmake --build build-dsp --target keyra_render
  python3 Tools/measure_decay_stages.py build-dsp/keyra_render \\
      --bodies concert,upright --notes 60-108 \\
      --maps <MAPS root> --library Salamander=out/salamander/wav/{name}v12.wav \\
      --library Helsinki=out/helsinki/wav/n{midi}v3r1.wav [--cache real.json]

A piano's treble strings give the bridge their fundamental in two stages: the
three strings of a unison first move together and lose it fast (the prompt
sound), then what is left of their difference rings on slowly (the
aftersound; G. Weinreich, "Coupled piano strings", JASA 62, 1977). How fast
the first stage falls says what the bridge is to the string, so it is the
measure the board's impedance under the treble is checked against
(PianoModel.cpp, ribHertz and panelImpedance).

Per note, from the fundamental's level in a band 60 cents either side of it
(second-order Butterworth, forward and backward; 10 ms hops), with time
counted from the band's peak in its first 80 ms:

first120   fall over 10 to 120 ms, dB/s (a straight line through the hops)
L.15 L.30  level 150 and 300 ms after the peak, against the peak, dB
0.3-0.8    fall from 0.3 to 0.8 s, dB/s
L.80       level 800 ms after the peak, dB

A figure is left out where the band is within 8 dB of the recording's floor
(the median of its quietest tenth). The recorded figure for a note is the
median over the pianos that have it, at least three; the model is struck at
velocity 100, held 2.2 s, through the default panel. Notes are taken every
minor third.

Recordings (none is in the repository; nothing here feeds the instrument):
--maps takes the MAPS database's isolated notes (V. Emiya et al., "MAPS",
2010; ISOL/NO, forte, one folder per piano: ENSTDkCl, ENSTDkAm and the
AkPn* sets), each note cut at the onset and offset its .txt names.
--library NAME=PATTERN takes any note-per-file library; {midi} is the MIDI
note and {name} its name (C4, F#6).
"""
import argparse, glob, json, os, subprocess, tempfile
import numpy as np
from scipy import signal
from scipy.io import wavfile

NAMES = 'C C# D D# E F F# G G# A A# B'.split()
MAPS_PIANOS = ('ENSTDkCl', 'ENSTDkAm', 'AkPnStgb', 'AkPnBcht', 'AkPnBsdf', 'AkPnCGdD')
HOP = .01


def hz(note):
    return 440 * 2 ** ((note - 69) / 12)


def load(path):
    rate, x = wavfile.read(path)
    if x.dtype.kind == 'i':
        x = x / float(np.iinfo(x.dtype).max)
    x = x.astype(float)
    return rate, (x[:, None] if x.ndim == 1 else x[:, :2])


def onset(x, rate):
    power = np.mean(x * x, axis=1)
    n = int(.002 * rate)
    smooth = np.convolve(power, np.ones(n) / n, 'same')
    first = np.flatnonzero(smooth > smooth.max() * 10 ** -2.5)[0]
    return max(0, first - int(.001 * rate))


def fundamental_level(x, rate, note):
    """The fundamental's level in 10 ms hops from the note's onset, dB."""
    x = x[onset(x, rate):]
    head = x[:int(.3 * rate)].mean(axis=1)
    spectrum = np.abs(np.fft.rfft(head * np.hanning(len(head)), 1 << 18))
    f = np.fft.rfftfreq(1 << 18, 1 / rate)
    near = (f > hz(note) * .96) & (f < hz(note) * 1.07)
    f1 = f[near][spectrum[near].argmax()]
    half = f1 * (2 ** (60 / 1200) - 1)
    sos = signal.butter(2, [f1 - half, f1 + half], 'bandpass', fs=rate, output='sos')
    power = np.mean(signal.sosfiltfilt(sos, x, axis=0) ** 2, axis=1)
    hop = int(HOP * rate)
    return 10 * np.log10(np.maximum(np.add.reduceat(power, np.arange(0, len(power) - hop, hop)) / hop, 1e-30))


def stages(level):
    level = np.asarray(level)
    peak_at = int(level[:8].argmax())
    peak = level[peak_at]
    floor = np.median(np.sort(level)[:max(3, len(level) // 10)])

    def at(seconds):
        i = peak_at + int(round(seconds / HOP))
        if i + 2 >= len(level):
            return np.nan
        value = 10 * np.log10(np.mean(10 ** (level[i - 1:i + 2] / 10)))
        return value - peak if value > floor + 8 else np.nan

    def fall(start, end):
        i, j = peak_at + int(round(start / HOP)), peak_at + int(round(end / HOP))
        if j >= len(level) or level[j] < floor + 8:
            return np.nan
        return -np.polyfit(np.arange(i, j + 1) * HOP, level[i:j + 1], 1)[0]

    return [fall(.01, .12), at(.15), at(.3), fall(.3, .8), at(.8)]


def recorded(notes, maps, libraries):
    out = {}
    for note in notes:
        rows = {}
        for piano in MAPS_PIANOS if maps else ():
            found = glob.glob(os.path.join(maps, '**', f'MAPS_ISOL_NO_F_S?_M{note}_{piano}.wav'), recursive=True)
            if not found:
                continue
            rate, x = load(found[0])
            start, end = (float(v) for v in open(found[0][:-4] + '.txt').read().split('\n')[1].split('\t')[:2])
            rows[piano] = stages(fundamental_level(x[max(0, int((start - .05) * rate)):int(end * rate)], rate, note))
        for name, pattern in libraries:
            path = pattern.format(midi=note, name=NAMES[note % 12] + str(note // 12 - 1))
            if os.path.exists(path):
                rate, x = load(path)
                rows[name] = stages(fundamental_level(x, rate, note))
        out[str(note)] = rows
    return out


def render(renderer, body, note):
    with tempfile.TemporaryDirectory() as tmp:
        events, wav = os.path.join(tmp, 'events'), os.path.join(tmp, 'note.wav')
        with open(events, 'w') as f:
            f.write(f'0.1 on {note} 100\n2.3 off {note} 0\n')
        subprocess.run([renderer, '--events', events, '--output', wav, '--duration', '2.6', '--body', body],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return load(wav)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('renderer')
    parser.add_argument('--bodies', default='concert,upright')
    parser.add_argument('--notes', default='60-108')
    parser.add_argument('--maps')
    parser.add_argument('--library', action='append', default=[], metavar='NAME=PATTERN')
    parser.add_argument('--cache', help='keep the recordings\' figures here and read them back')
    args = parser.parse_args()
    low, high = (int(v) for v in args.notes.split('-'))
    notes = list(range(low, high + 1, 3))
    if args.cache and os.path.exists(args.cache):
        real = json.load(open(args.cache))
    else:
        real = recorded(notes, args.maps, [entry.split('=', 1) for entry in args.library])
        if args.cache:
            json.dump(real, open(args.cache, 'w'))
    bodies = args.bodies.split(',')
    print('note  | recorded median: first120  L.15  L.30  0.3-0.8  L.80  (pianos) | '
          + ' | '.join(f'{b}: first120 L.15 L.30 0.3-0.8 L.80' for b in bodies))
    apart = {b: [] for b in bodies}
    for note in notes:
        rows = np.array(list(real.get(str(note), {}).values()), float)
        if len(rows) < 3:
            continue
        median = np.nanmedian(rows, axis=0)
        line = (f'{NAMES[note % 12] + str(note // 12 - 1):5} | {median[0]:6.0f} {median[1]:6.1f} {median[2]:6.1f} '
                f'{median[3]:6.0f} {median[4]:6.1f} ({len(rows)}) |')
        for body in bodies:
            rate, x = render(args.renderer, body, note)
            mine = np.array(stages(fundamental_level(x, rate, note)))
            apart[body].append(mine - median)
            line += f' {mine[0]:5.0f} {mine[1]:6.1f} {mine[2]:6.1f} {mine[3]:5.0f} {mine[4]:6.1f} |'
        print(line)
    for body in bodies:
        if apart[body]:
            print(body, 'mean model less recorded:', ' '.join(f'{v:6.1f}' for v in np.nanmean(np.array(apart[body]), axis=0)))


if __name__ == '__main__':
    main()
