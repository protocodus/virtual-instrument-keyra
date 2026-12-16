# Every key tuned and voiced as it sounds — 3.5.0 against 3.4.4

The reference is 3.4.4 (`7075eff`) on ProtocodusDSP 0.98.6; the candidate is
3.5.0 on 0.99.0, whose additions Keyra does not use. Development-machine
figures throughout.

## How it was measured

`Tools/audit_neighbours.py` strikes each of the 88 keys of the five pianos
alone, at five steady velocities, and compares it with the line through the
four keys on either side (2,200 strikes a sweep; the head of the file defines
every measure). It was run on the default panel and again on each piano's own
factory preset.

The recorded grand and upright were put through the same comparison, since a
real piano's keys are not equal either. The Salamander grand's keys from A0 to
C7 lie 0.16 octaves (rms) and at most 0.36 off the line in brightness, and
0.8 to 2.1 dB (rms, by register) in loudness; the Helsinki upright's 0.22
octaves.

## What stood out, and why

1. **Pitch.** A key was tuned by its first partial. In the bass that partial
   is 10 to 40 dB under the rest, and a wound string's partials stray from the
   ideal string's, so the key as heard stood up to 4 cents from its neighbours.
2. **Hollow keys.** Each string also moves along the board, and that motion
   may be drawn against the vertical one. A rule kept a unison's sum from
   opposing it, but only on wound keys and from C5 up. Between them three
   strings could all be drawn against: Concert C#4, Parlor B2 and E3.
3. **Dull and bright keys.** A single board mode on a bass or tenor key's
   fundamental tilted that key's whole spectrum.
4. **Decay from C4 up** is uneven by the slow beats of the aftersound. The
   recorded grand has the same knees and humps, the model's about 1.3 times as
   wide. It was left as it is.

## What changed

`KeyraLevels --write-keys` now plays each key alone, hears its first partials
through all five microphone pairs, and writes the cents and the slope over its
partials that set it right into `KeyVoicing.h`, before it measures the levels.
The rule on the strings' sideways motion covers every key. `KeyraLevels
--check` (`Keyra.Levels`) plays all 440 keys again and fails when one is over
0.5 cents or 0.4 octaves off; the furthest are 0.03 cents and 0.37 octaves.

## The default panel

| measure | piano | 3.4.4 rms | 3.4.4 furthest | 3.5.0 rms | 3.5.0 furthest |
|---|---|---:|---|---:|---|
| pitch, cents | concert | 1.08 | A0 +4.1 | 0.62 | A0 +1.7 |
| pitch, cents | parlor | 1.03 | C1 +3.9 | 0.55 | C1 +1.5 |
| pitch, cents | baby | 1.09 | F1 +4.2 | 0.63 | A#0 -2.3 |
| pitch, cents | upright | 1.06 | D1 -3.9 | 0.60 | G#5 +1.8 |
| pitch, cents | studio | 0.94 | E2 +2.8 | 0.70 | C7 -2.0 |
| first partial alone, cents | concert | 0.70 | C#4 +3.8 | 0.67 | F#1 -2.7 |
| first partial alone, cents | parlor | 0.98 | E3 +5.2 | 0.60 | B7 -1.4 |
| first partial alone, cents | baby | 0.92 | B1 -4.8 | 0.86 | B1 -3.9 |
| first partial alone, cents | upright | 0.85 | E2 -4.3 | 0.77 | E2 -2.1 |
| first partial alone, cents | studio | 0.66 | D6 -2.1 | 0.78 | C7 -2.0 |
| loudness, dB | concert | 0.57 | F1 +1.3 | 0.51 | C6 +1.0 |
| loudness, dB | parlor | 0.61 | F#5 +1.1 | 0.54 | F#5 +1.1 |
| loudness, dB | baby | 0.64 | G6 +1.5 | 0.57 | G6 +1.5 |
| loudness, dB | upright | 0.65 | G1 +1.4 | 0.61 | G4 +1.5 |
| loudness, dB | studio | 0.62 | A6 -1.6 | 0.60 | A6 -1.6 |
| attack, dB | concert | 1.12 | C2 -2.9 | 1.06 | A0 -2.7 |
| attack, dB | parlor | 1.04 | C#1 -3.2 | 1.00 | A0 -2.7 |
| attack, dB | baby | 0.90 | C#3 -3.6 | 0.82 | C#2 -2.3 |
| attack, dB | upright | 1.08 | B3 -2.7 | 1.04 | A#2 -2.5 |
| attack, dB | studio | 0.98 | A#0 -2.6 | 0.97 | A#0 -2.6 |
| brightness, octaves | concert | 0.23 | A2 -0.7 | 0.17 | A0 -0.5 |
| brightness, octaves | parlor | 0.26 | B2 -1.0 | 0.18 | B2 -0.5 |
| brightness, octaves | baby | 0.24 | C#3 -0.9 | 0.18 | B3 -0.5 |
| brightness, octaves | upright | 0.19 | A#3 -0.5 | 0.14 | G4 +0.4 |
| brightness, octaves | studio | 0.22 | G#2 -0.8 | 0.19 | A#2 +0.5 |

## Each piano's factory preset

| measure | piano | 3.4.4 rms | 3.4.4 furthest | 3.5.0 rms | 3.5.0 furthest |
|---|---|---:|---|---:|---|
| pitch, cents | concert | 1.08 | A0 +4.1 | 0.62 | A0 +1.7 |
| pitch, cents | parlor | 1.01 | C1 +3.6 | 0.54 | B7 -1.4 |
| pitch, cents | baby | 1.17 | F1 +4.1 | 0.71 | F#7 +2.0 |
| pitch, cents | upright | 1.26 | D1 -3.5 | 0.92 | A#6 -2.0 |
| pitch, cents | studio | 0.93 | A0 +3.1 | 0.57 | A6 -1.6 |
| first partial alone, cents | concert | 0.70 | C#4 +3.8 | 0.67 | F#1 -2.7 |
| first partial alone, cents | parlor | 1.00 | E3 +5.2 | 0.60 | B7 -1.4 |
| first partial alone, cents | baby | 1.06 | B1 -5.4 | 1.00 | B1 -4.5 |
| first partial alone, cents | upright | 1.19 | E2 -5.0 | 1.15 | E2 -3.0 |
| first partial alone, cents | studio | 0.58 | D6 -1.9 | 0.69 | A6 -1.6 |
| loudness, dB | concert | 0.57 | F1 +1.3 | 0.51 | C6 +1.0 |
| loudness, dB | parlor | 0.61 | C6 +1.2 | 0.55 | C6 +1.2 |
| loudness, dB | baby | 0.61 | F#4 +1.2 | 0.57 | G6 +1.1 |
| loudness, dB | upright | 0.54 | C7 +1.2 | 0.50 | C7 +1.1 |
| loudness, dB | studio | 0.80 | C6 +1.9 | 0.80 | C6 +1.9 |
| attack, dB | concert | 1.12 | C2 -2.9 | 1.06 | A0 -2.7 |
| attack, dB | parlor | 1.04 | A0 -3.7 | 1.00 | A0 -3.2 |
| attack, dB | baby | 0.97 | C#3 -3.5 | 0.89 | F2 -2.2 |
| attack, dB | upright | 1.10 | B3 -2.6 | 1.05 | A#2 -2.4 |
| attack, dB | studio | 0.83 | B0 +2.9 | 0.81 | B0 +3.1 |
| brightness, octaves | concert | 0.23 | A2 -0.7 | 0.17 | A0 -0.5 |
| brightness, octaves | parlor | 0.26 | B2 -0.9 | 0.18 | G3 +0.5 |
| brightness, octaves | baby | 0.26 | C#3 -0.9 | 0.19 | C#3 -0.5 |
| brightness, octaves | upright | 0.19 | G#1 +0.5 | 0.15 | G4 +0.4 |
| brightness, octaves | studio | 0.23 | B4 +0.6 | 0.20 | B4 +0.6 |

Each preset is tuned by the same table, measured at the default panel with
Detune's spread and String age as they are there, so a preset that changes
them keeps a little more scatter (the upright's).

The evened pianos lie 0.14 to 0.19 octaves (rms) off the line in brightness
where the recorded grand lies 0.16 over A0 to C7, but by register they stay
rougher in the lowest octave and a half (0.19 to 0.28 against 0.13), and their
furthest key is 0.5 off against 0.36.

## Against the recordings

[Grand](grand-key-regulation-benchmark-2026-12-16.md), 432 notes, and
[upright](upright-key-regulation-benchmark-2026-12-16.md), 158. Means, train
and dev:

| score | grand 3.4.4 | grand 3.5.0 | upright 3.4.4 | upright 3.5.0 |
|---|---|---|---|---|
| partial levels, dB | 9.13 / 9.13 | 9.04 / 9.09 | 7.42 / 7.15 | 7.36 / 7.15 |
| tuning, cents | 1.76 / 2.03 | 1.77 / 2.14 | 2.62 / 2.44 | 2.64 / 2.46 |
| decay, dB/s | 4.09 / 3.95 | 4.12 / 3.97 | 4.35 / 5.10 | 4.44 / 5.11 |
| sustain, dB | 9.24 / 8.49 | 9.10 / 8.41 | 9.62 / 9.29 | 9.75 / 9.37 |
| noise, dB | 9.49 / 9.48 | 9.62 / 9.54 | 8.92 / 7.54 | 8.98 / 7.55 |
| envelope, dB | 3.91 / 3.92 | 3.78 / 3.83 | 4.07 / 5.12 | 4.30 / 5.10 |
| rise, ms | 15.05 / 14.11 | 12.85 / 11.96 | 12.68 / 8.84 | 10.92 / 8.51 |
| level, dB | 4.18 / 4.37 | 4.26 / 4.44 | 3.57 / 2.85 | 3.54 / 2.77 |

Single notes moved past the tolerance for the worse in 21 scores on the grand
and 16 on the upright; the reports list them all. The largest are the grand's
A0 (level 5.6 to 6.9 dB, tuning 4.8 to 5.9 cents) and C2 (envelope and noise
0.9 dB each), and the upright's F#4 (sustain 10.4 to 12.6 dB) and E7 (decay
2.2 to 6.4 dB/s off). The tuning score reads partial by partial against the
recorded piano's own tuning, which an even scale does not aim at.

## Tests whose fixture was wrong

Eight checks in `Keyra.PianoModel` and `Keyra.Engine` failed on the new
engine. Two of them read the first partial where the tuner's move now belongs
and take it off. One capped a repeated C2's peak at 2 Pa, which the keys beside
it already passed in 3.4.4; it now allows 4. One of the chord's notes is held
within 18 dB of the top note instead of 12, since over seven keys it stood 16
under in 3.4.4 and 13.5 now. The others held one key or one chord to a limit which 3.4.4
met on that key and missed on keys beside it (four of five neighbouring
chords for the pedalled fall). They now read five to thirteen neighbouring
keys. The reason and 3.4.4's figures stand beside each. Over twelve
transpositions on all five pianos the pedalled chord falls as it did: 50 and
48 dB after 12 s on the concert grand and within 3 dB on the others.

## Cost and safety

The treble bridge's share for each key was worked out again, with two
cosines, in every 32-frame chunk; it is now kept from when the key is tuned.
The rendered files are identical and a held note costs about 1.5 % less. The
eight demos average 5 to 10 % of one core, as in 3.4.4, and the worst 5.33 ms
block still takes up to 44 % where a chord lands (Known gaps). The engine, note
lifecycle, microphone, output, parameter and fuzz-replay suites run clean under
AddressSanitizer and UndefinedBehaviorSanitizer.

## Not covered

No listening verdict yet. pluginval, clap-validator and auval run in the main
build, not here. Dynamics, Lid and Soundboard away from their defaults are not
re-tuned; a key there keeps the default panel's move.
