# Fortissimo repeats in Keyra 3.4.2

The owner selected C by ear in the **Fast, loud repeats** comparison.
A was 3.4.1 at `6504ca5`. B coupled local stiffness to the depth of the
firmer part of the felt. C added the change in effective impact inertia.
All share the 3.4.1 damper and close microphones. The reference for the
earlier [keyboard and recording comparisons](keyboard-2026-12-12.md)
was 3.4.0.

## Why the hardest repeats sounded alike

MIDI 127 already delivers the maximum launch speed. The symmetric player
variation has no room to move at that endpoint. Silencing the action
changed adjacent 2.5–6 kHz attack correlations by less than 0.001 on
the opening A2 across the five pianos. Most of the sameness survived.

For a quick repeat on a compressed hammer, use the same draw that
selects a patch of felt. An extra hardness offset in log stiffness is
bounded to ±0.22 decades, fading in from 0.78 to 1 in the velocity
received by the hammer after touch variation. It tapers off from MIDI
72 to 99. A positive offset also reduces the depth to the core following
the existing Hammer control. For a power-law spring of exponent p at
fixed launch speed, contact duration scales as stiffness to the power
−1/(p+1). C uses this ratio as an estimate of the change in effective
impact inertia with shank flex. The shank contribution, spread and
tapers are estimates. The hammer mass at the catch is unchanged.

No new random draws or event delays. The effect depends on the previous
contact on this key, expires at 180 ms and is absent on a first blow,
a plucked preparation or a steady measurement. The change needs a
repeated-note test in addition to the held-note benchmark.

## Listening comparison and reproduction

Each piano starts from reset with default controls at 48 kHz through
the Rack adapter in a native host with 64-frame blocks. Play A2 sixteen
times at velocity 127, 125 ms apart and held 88 ms. Then play middle C
ten times at 127 (100 ms apart, 70 ms down), eight times at 119 (125 ms,
88 ms), and G4 eight times at 127 (125 ms, 80 ms). Allow one second of
decay. Repeat for Concert, Parlor, Baby, Upright and Studio. A 25 ms
fade ends each section. Whole-file stereo RMS was −16.228 dBFS with
0, +0.0006 and +0.0020 dB trim. The 3.4.2 DSP reproduced C sample for
sample before the fades and matching trims. SHA-256 of the interleaved
stereo little-endian float32 stream is
`4ebd1353ad2ff0ee3ea0d0d6702947cd30aaa74ece4c2991cef8df45766a3ed6`.

Separately, reset and strike each of the 88 keys of each piano eight
times at 125 ms spacing and 88 ms duration at velocities 64, 112 and
127. Across all three builds these 31,680 strikes had finite main
output with a maximum of −1.50 dBFS. The first strike in every run and
all of the velocity 64 runs matched A byte for byte.

Measure attacks 2–8 in the first 70 ms after latency. Brightness is
the Hann-windowed stereo power ratio of 2.5–6 kHz to 200–1,000 Hz in
dB. The table gives medians at 127 for MIDI 36–80, a region with useful
energy in both bands.

| Within-run statistic | A | B | C |
|---|---:|---:|---:|
| Brightness standard deviation | 0.33 dB | 0.82 dB | 1.10 dB |
| Level standard deviation | 0.26 dB | 0.30 dB | 0.31 dB |
| Level range | 0.76 dB | 0.92 dB | 0.96 dB |
| Median adjacent waveform correlation | 0.992 | 0.976 | 0.958 |

On the opening Concert A2, brightness spread rose from 0.17 to 0.96 dB.
At 127, each key's mean attack level stayed within 0.38 dB of A. The
Upright gained more variable accents, including G4 (0.29 to 2.22 dB
range) and its first undamped key E♭6 (2.78 to 4.53 dB). The largest
range overall, 4.72 dB on Concert MIDI 104, was unchanged. The engine
test checks the Upright A2 high-frequency share and level range, and
keeps the previous middle C power and velocity tests.

## Recorded repeats

Using the [same eight MAPS performances](keyboard-2026-12-12.md#same-key-repeats-against-maps)
and the last six attacks of each, median brightness spread measured
2.16 dB on the Disklavier. The Concert went from 2.22 to 2.12 dB and
the Upright from 1.55 to 1.99 dB. Median level spread was 1.20 dB
recorded, 1.48 to 1.56 dB on Concert and 1.35 to 1.37 dB on Upright.
A2 at 127 alone still varied more in brightness on the recording
(2.47 dB) than on Concert (0.63 to 0.86) or Upright (1.34 to 1.96).
These are accelerandos with different gaps from the fixed-grid study.
The listening choice concerns the character of repeated notes.

## Release checks on 3.4.2

The final 3.4.2 engine matched all 15 groups of the selected C renders
byte for byte (10,560 strikes). The 30-second study also matched across
the native Release library, the arm64 slice of the universal macOS library
and the Rack contract objects. The isolated 4,400-strike CSV matched
3.4.1 exactly. The 432 grand and 158 upright recording cases retained
all summary and register scores. One grand partial error differed by
3.1 × 10⁻¹⁵ dB. Rerendering that A7v6 case gave identical WAVs.

### Check the five factory pianos separately

The original sweep changes just the body, leaving the same Close pair
and room on each piano. The five named presets include their own voicing,
room and mic mix. Use the same [measurement windows](keyboard-2026-12-12.md)
with the factory bank to catch interactions between these controls.

```sh
cmake --build build-dsp --target KeyraKeyboardProbe
python3 Tools/audit_keyboard.py build-dsp/KeyraKeyboardProbe factory.csv --factory --jobs 2
```

All 3,960 velocity increases raised the level over both 0–600 and
50–500 ms. Two 70 ms attacks fell slightly, Upright MIDI 46 by 0.25 dB
from velocity 1 to 8, and Studio MIDI 90 by 0.29 dB from 112 to 127.
No impulse flags. The peak over 4,400 strikes was −1.50 dBFS.
75 strikes had a left/right difference over 10 dB across the five presets.
No strike lost more than 10 dB in mono.

### Baby Grand factory mix

In the first candidate, eight strikes lost over 10 dB in mono, all
on the Baby Grand's A5. At velocity 64 the strongest component near
882 Hz reached 172° between channels over 50–500 ms. At full level
Close alone lost 6.06 dB and XY alone 5.01 dB. The previous 83% Close
and 62% XY blend lost 10.92 dB. At 72% on both it lost 11.82 dB.

The factory Baby Grand now uses 99% Close, 31% XY and 65% Width.
At the original 75% Width, the new mic balance brought the worst mono
loss across all 880 Baby Grand strikes to 9.61 dB. At 65% Width it was
8.52 dB, with seven channel differences over 10 dB, down from 32.
A5 at velocity 64 lost 7.27 dB. The narrower mix averaged 0.35 dB
quieter over 50–500 ms. Width scales the stereo difference, so the
improvement in the mono signal itself comes from changing the microphone
blend. The preset name, program order and other fourteen patches are
unchanged. Sessions retain their saved levels.
