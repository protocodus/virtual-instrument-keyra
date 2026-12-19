# 3.7.0: five proposed improvements, each built and measured

After 3.6.0's scan the engine was compared with published piano models and
with the shared DSP library, and five improvements were proposed. The owner
asked for all five. Each was built on 3.6.0 and measured before it was kept.
Three are in 3.7.0, one half of the fifth is in, and one and a half were
measured and left out. Nothing here is a listening verdict; a listening set
was rendered, and the owner's choice of it is in
[the decision log](../decisions.md).

Measured on an Apple M1 Max at 48 kHz unless a rate is named. "The
recordings" are the Salamander grand (276 fitted-split and 156 other notes)
and the Helsinki 1967 upright (137 and 21), scored by
`Tools/benchmark_recordings.py`; lower is closer.

## What is in and what is not

| Proposal | Result |
|---|---|
| 1. Rest the open strings when nothing drives them | In. The cause was not the one proposed |
| 2. The give of the string modes the hammer's contact left out | In. The top hammers were not fitted again |
| 3. Tap delays between samples and a rate-matched radiation low-pass | In, with the board's line lengths |
| 4. Let go of partials a blow never raises | Measured, not kept |
| 5a. The strings' own loss from the wire | Measured, not kept |
| 5b. The panel's full radiation | In |

## 1. Rest under the pedal

**Found.** With the pedal held and nothing played, 3.6.0 went on working for
190 s after the pedal's own whisper: 60 s of that silence cost 3.74 s of
processor time, 120 s cost 7.19 s and 240 s cost 11.47 s (without the pedal:
0.3 s). The open strings were not the cost. They are let go one by one under
a floor, and all 88 were asleep 80 s in. What kept the engine up was the
halo stage after them: at every chunk boundary it was armed again by any
answer of any open string at all, down to the last bit a float holds, and
while it was armed the engine counted as sounding and never reached its two
seconds of quiet.

**Changed.** The open strings hold the engine up while one of them answers
above the floor under which a damped string is let go, and no longer. When
the engine rests it clears the halo stage's state with the rest.

**Measured.** 60, 120 and 240 s of silence under a held pedal: 3.65, 5.07
and 5.08 s. The output is bit-identical to 3.6.0's until 83.68 s; 3.6.0's
peak in the second before that is -198.6 dBFS. The last sample that is not
zero comes at 83.78 s (3.6.0: 190.43 s). Nothing changes while a note
sounds: the renders of every other score here are bit-identical with this
change alone.

The proposal estimated that the open strings cost 5.85 % of a core when
idle under the pedal. That figure was the pedal's own whisper, which is
sound; the saving is the 106 s after it.

## 2. The give of the string modes left out

**Found.** A string gives under its hammer by all of its modes. The contact
kept the modes under 19.5 kHz, so the hammer met a string stiffer than the
one it is on. Each mode above answers a blow as a spring, 2 shape² /
(density · length · ω²) metres per newton; summed from the first mode left
out until the felt's width has taken the shape away:

| Key | C4 | C5 | C6 | F♯6 | C7 | F♯7 | A7 | C8 |
|---|---|---|---|---|---|---|---|---|
| modes kept | 54 | 28 | 15 | 10 | 7 | 5 | 4 | 4 |
| give left out, µm/N (concert grand) | 0.23 | 0.27 | 0.46 | 0.29 | 0.77 | 0.93 | 0.90 | 0.67 |

(C8's whole static give is 1.93 µm/N, its kept modes' 1.25. The upright's
figures are within 0.03 of these.)

**Changed.** The contact adds that give, as a spring in series with the
felt, each string under its own share of the blow. Nothing is fitted.

**Measured.** It tells where the felt is as stiff as that, at the top. The
fundamental over the first 0.4 s, 3.7.0 less 3.6.0, dB:

| Velocity | 1 | 8 | 24 | 48 | 64 | 96 | 127 |
|---|---|---|---|---|---|---|---|
| Concert C6 | -0.3 | -0.3 | -0.3 | -0.2 | -0.2 | -0.2 | -0.1 |
| Concert C7 | -1.6 | -1.4 | -1.1 | -0.8 | -0.8 | -0.6 | -0.5 |
| Concert F♯7 | -4.2 | -3.9 | -2.9 | -2.1 | -1.8 | -1.5 | -1.3 |
| Concert A7 | -7.6 | -7.1 | -5.1 | -3.1 | -2.4 | -1.9 | -1.7 |
| Concert C8 | -10.9 | -9.9 | -6.5 | -3.6 | -2.7 | -2.2 | -1.8 |
| Upright C7 | -1.6 | -1.4 | -1.0 | -0.7 | -0.6 | -0.5 | -0.4 |
| Upright A7 | -4.2 | -3.8 | -2.9 | -2.1 | -2.1 | -1.7 | -1.5 |
| Upright C8 | -8.1 | -7.8 | -5.9 | -3.4 | -2.5 | -2.0 | -1.8 |

(with the panel's radiation of section 5 in both columns' difference, which
adds a few tenths.) On the recordings the term alone, before anything else
of 3.7.0, moved the grand's treble partials 6.98 → 6.77 dB, early 8.52 →
8.27 and sustain 12.19 → 11.86, and its attack 7.90 → 8.02, decay 5.18 →
5.33 dB/s and level 2.89 → 3.01 the other way; the upright's treble
partials 4.82 → 4.95 and level 3.62 → 3.85.

**What it leaves worse.** The softest blows of the top octave already lost
their string in 3.6.0 (velocity 1 against 64 at the upright's C8: 30.4 dB
under, where the scale holds 20 to 24). They lose more: 36.1 dB under, the
concert grand's C8 38.7 (30.6). The recordings agree that the model's soft
top layers were too quiet before: the Salamander's C8 at its layers for
velocities 14 to 54 asks 8 to 10 dB more of the model than at forte, and
the term adds 1 to 2.9 dB to that. The give is not the cause of that gap and does
not close it.

**Tried and not kept: the top hammers fitted again.** A stiffer felt from
C6 up, added to the law's own top term at 0.15, 0.25 and 0.35 decades by
C8, brings the fundamental back (0.35: within 1 dB of 3.6.0 at every
velocity) and scores worse on the recorded partials at each step: the
grand's treble 6.77 → 7.01 → 7.30 → 7.56 dB (fitted split), 6.30 → 6.69 →
6.85 → 6.87 (others), early 8.27 → 8.37 → 8.48 → 8.60. A lower felt
exponent at the top (0.15 and 0.30 less by C8, the force kept at 0.94 mm)
moves the loud blows under 0.5 dB and takes C8's softest further down
(-10.5 → -13.0 → -15.0 dB against 3.6.0). Neither is in.

## 3. The same piano at every rate

**Found.** Three things in the radiation above the board's modes were set
per sample, not per second:

- every arrival at a microphone (the direct path, the floor's, the lid's
  and the rib scatter's taps) went to the host's nearest sample, so the comb
  the arrivals make differed at every rate;
- the sixteen lines of the high-frequency board were cut to whole samples,
  the rest leaning on the loss filter, which is right at the lowest
  frequencies only;
- the 8 kHz radiation low-pass was a bilinear design at the host's rate:
  against its 48 kHz response it stood 2.0 dB under at 16 kHz at 44.1 kHz
  and 5.1 dB over at 96 kHz.

**Changed.** A tap keeps the delay it has on the 48 kHz grid, where it was
set and everything heard through it fitted. At 44.1, 88.2 and 176.4 kHz
that falls between two samples and is read by the cubic through the four
around it (within 0.8 dB to 10 kHz at 44.1 kHz). A line keeps its travel
time: whole samples from the ring and the rest from a first-order allpass,
flat in level. The low-pass keeps its 48 kHz poles in hertz and damping and
has its zeros solved to meet the 48 kHz response at 0, 8 and 16 kHz: within
0.21 dB of it to 16 kHz from 88.2 to 192 kHz and 0.54 dB at 44.1 kHz.

**Measured.** 48 kHz renders are bit-identical with all three. C7 to C8,
each key alone, the largest difference in a channel from 9 to 16 kHz
between two rates, dB, 3.6.0 → 3.7.0:

| Pair | Concert, 44.1 against 48 | Concert, 96 against 48 | Upright, 44.1 against 48 | Upright, 96 against 48 |
|---|---|---|---|---|
| Close | 5.6 → 1.8 | 4.7 → 2.8 | 4.5 → 1.7 | 6.1 → 2.3 |
| XY | 4.1 → 1.4 | 4.3 → 2.6 | 3.1 → 2.8 | 6.2 → 3.9 |
| Live | 5.3 → 3.2 | 5.9 → 2.4 | 3.2 → 1.6 | 7.0 → 2.1 |
| Distant | 9.5 → 2.6 | 6.8 → 3.4 | 6.3 → 4.4 | 5.7 → 3.6 |
| Tube | 3.1 → 1.9 | 5.2 → 3.4 | 4.3 → 1.2 | 4.0 → 2.1 |

**Left.** On average over those keys the band from 9 to 16 kHz still stands
0.8 to 2.7 dB higher at 96 kHz than at 48 (3.6.0: 2.1 to 3.5) and 0.4 to
2.1 dB lower at 44.1: the lines' loss filter and the filters behind the
distant pair are still designed at the host's rate. The action's own taps
(the knock) are still read at the nearest sample. Cost: at 44.1 kHz the
exact arrivals take 2 to 5 % more of a core (section 7); at 48, 96 and 192
kHz the taps are whole and cost what they did.

## 4. Partials a blow never raises: not kept

The proposal expected partials that a blow leaves near nothing to cost
processor time until the note ends. They do not: the engine already lets a
partial go within milliseconds once it is under its floor. Raising that
floor was measured instead:

| Floor | Saved | Largest difference from 3.6.0 | Grade |
|---|---|---|---|
| ×10 | 2.4 to 7 % | -101 to -119 dBFS peak; 81.5 dB under the signal on held soft notes | fails "measured inaudible" (90 dB) |
| ×57 | 6 to 13 % | -92 to -105 dBFS peak; 74 to 76 dB under the signal on soft material | fails |

Letting every partial a blow does not raise go at once, the exact form,
saves nothing measurable. The floor stays where it is.

## 5. The wire's loss and the panel's radiation

### 5a. The strings' own loss from the wire: not kept

How fast a string dies on its own is a fitted law in Keyra. The published
physical one (air friction, the wire's thermoelastic loss and its
viscoelastic bending) was built as a floor under the fitted law for the
plain strings, with the steel constants the string-model papers quote
(1/Q 2.03e-4; bending 4.5e-3), in two forms: without and with the bending
term.

Against nine recorded pianos' treble (`Tools/measure_decay_stages.py`, C4 to
C8), model less recorded median:

| | First fall, dB/s | Level at 0.3 s | Fall 0.3 to 0.8 s, dB/s | Level at 0.8 s |
|---|---|---|---|---|
| Concert, 3.6.0's law | 15.8 | -0.6 | -12.0 | 5.0 |
| Concert, wire floor | 18.4 | -1.4 | -9.3 | 2.9 |
| Concert, with bending | 19.9 | -1.9 | -7.6 | 1.5 |
| Upright, 3.6.0's law | 8.6 | 0.4 | 0.6 | -1.7 |
| Upright, wire floor | 12.1 | -0.6 | 4.1 | -4.5 |
| Upright, with bending | 13.8 | -1.1 | 5.9 | -6.0 |

The grand's aftersound moves towards the recorded pianos and the upright's
away from them. On the two benchmarked pianos, note by note:

| | Partials, dB | Decay, dB/s | Sustain, dB |
|---|---|---|---|
| Grand, fitted split | 9.26 → 10.09 → 11.66 | 3.98 → 4.82 → 5.91 | 9.05 → 9.22 → 9.68 |
| Grand, other notes | 9.38 → 10.26 → 11.80 | 3.86 → 4.78 → 5.86 | 8.48 → 9.21 → 9.86 |
| Grand's middle, fitted | 9.29 → 11.04 → 13.52 | 3.91 → 5.10 → 6.50 | 7.96 → 8.75 → 9.47 |
| Grand's treble, fitted | 6.77 → 6.54 → 7.92 | 5.33 → 6.09 → 8.07 | 11.86 → 10.82 → 11.00 |
| Upright, fitted split | 7.56 → 8.28 → 9.81 | 4.46 → 5.14 → 6.97 | 9.45 → 10.47 → 11.02 |
| Upright, other notes | 7.41 → 8.13 → 10.36 | 4.06 → 5.07 → 7.77 | 9.31 → 10.22 → 11.05 |

(the fitted law → the wire floor → with bending, each on 3.7.0's contact.)
Both pianos' middle strings ring longer than the law with those constants
allows. Air friction alone, whose constants are not in doubt, lies under
the fitted law on every key and changes nothing. The law is not in. What it
shows is that the grand's treble strings lose too little (its partials and
sustain score better with the floor, its decay worse), which 3.6.0's test of
a higher loss floor had also found and left.

### 5b. The panel radiates what it takes: in

Above the ribs' frequency the bridge meets the panel between two ribs,
which takes a partial several times as fast as the ribbed plate
(`panelTakes`, 3.6.0). The power a partial gives the bridge is that many
times the ribbed plate's at the same swing, so its pull on the bridge, as
the paths to the microphones hear it, is the square root of that. 3.6.0
gave less: as much as kept a partial's energy over its life what it was on
the ribbed plate, which is nothing where the string's own loss is most of a
partial's, the upper partials of every key under C6. It expected the full
figure to need every hammer voiced again. It does not:

| Recordings, the term alone | Partials, dB | Early, dB | Sustain, dB | Attack, dB | Level, dB |
|---|---|---|---|---|---|
| Grand, fitted split | 9.26 → 9.03 | 7.52 → 7.48 | 9.05 → 8.98 | 6.98 → 6.99 | 3.87 → 3.95 |
| Grand, other notes | 9.38 → 9.14 | 7.18 → 7.13 | 8.48 → 8.39 | 6.76 → 6.74 | 3.72 → 3.81 |
| Grand's middle, fitted | 9.29 → 8.88 | 7.23 → 7.09 | 7.96 → 7.82 | 5.95 → 5.91 | 3.51 → 3.55 |
| Upright, fitted split | 7.56 → 7.51 | 8.37 → 8.42 | 9.45 → 9.44 | 6.78 → 6.84 | 3.67 → 3.66 |
| Upright, other notes | 7.41 → 7.36 | 8.88 → 8.95 | 9.31 → 9.28 | 7.62 → 7.74 | 2.48 → 2.50 |

What it does to the sound, each note alone at velocity 80 through the
default sound, dB against 3.6.0's radiation (measured before the key table
was written again):

| Band, Hz | 250–500 | 500–1k | 1–2k | 2–3k | 3–4.5k | 4.5–6.5k | 6.5–9k | 9–13k |
|---|---|---|---|---|---|---|---|---|
| Concert E1 | +0.1 | +0.7 | +2.0 | +1.8 | +2.5 | +1.9 | +1.4 | +0.7 |
| Concert C3 | 0.0 | +0.5 | +1.4 | +1.9 | +2.2 | +1.5 | +1.3 | +1.0 |
| Concert C4 | 0.0 | +0.2 | +1.0 | +1.5 | +1.7 | +1.4 | +0.7 | +0.8 |
| Concert C6 | 0.0 | +0.1 | +0.3 | +0.9 | +1.4 | +1.3 | +1.3 | +1.1 |
| Concert C8 | 0.0 | 0.0 | 0.0 | +0.5 | +0.6 | +0.6 | +0.8 | +0.8 |
| Upright C3 | 0.0 | +0.3 | +1.1 | +1.5 | +1.3 | +1.0 | +0.8 | +0.6 |
| Upright C4 | 0.0 | +0.1 | +0.8 | +1.1 | +1.1 | +0.8 | +0.4 | +0.5 |
| Upright C6 | 0.0 | 0.0 | +0.2 | +0.5 | +0.7 | +0.6 | +0.6 | +0.5 |

A note's whole level moves 0.0 to 0.6 dB. The decay of the treble is what
it was in 3.6.0: against the nine recorded pianos the concert grand's
aftersound still stands 5.0 dB over at 0.8 s and falls 12.0 dB/s slower
from 0.3 to 0.8 s, and the upright's figures are unchanged.

## 6. 3.7.0 against 3.6.0 on the recordings

`*` further off by 0.05 or more, `+` closer.

| Salamander grand | Partials | Decay | Attack | Early | Sustain | Noise | Envelope | Rise, ms | Level |
|---|---|---|---|---|---|---|---|---|---|
| Fitted split (276) | 9.31 → 9.03 + | 3.94 → 3.97 | 6.94 → 6.98 | 7.60 → 7.47 + | 9.14 → 8.98 + | 9.37 → 9.35 | 3.60 → 3.59 | 11.39 → 11.56 * | 3.88 → 3.94 * |
| Other notes (156) | 9.40 → 9.14 + | 3.87 → 3.84 | 6.71 → 6.74 | 7.25 → 7.13 + | 8.52 → 8.40 + | 9.22 → 9.09 + | 3.72 → 3.71 | 11.03 → 10.77 + | 3.83 → 3.81 |
| Bass, fitted | 11.70 → 11.52 + | 2.80 → 2.79 | 7.27 → 7.33 * | 7.15 → 7.11 | 7.64 → 7.55 + | 12.46 → 12.38 + | 3.24 → 3.24 | 23.13 → 23.70 * | 5.40 → 5.33 + |
| Middle, fitted | 9.25 → 8.88 + | 3.91 → 3.92 | 5.94 → 5.89 + | 7.22 → 7.09 + | 7.95 → 7.83 + | 7.87 → 7.87 | 3.58 → 3.57 | 7.17 → 7.10 + | 3.47 → 3.54 * |
| Treble, fitted | 6.98 → 6.72 + | 5.18 → 5.31 * | 7.90 → 8.02 * | 8.52 → 8.33 + | 12.19 → 11.90 + | 8.20 → 8.21 | 4.00 → 3.98 | 5.08 → 5.17 * | 2.89 → 3.06 * |
| Treble, others | 6.42 → 6.29 + | 5.13 → 5.07 + | 7.27 → 7.45 * | 7.86 → 7.70 + | 10.81 → 10.67 + | 7.42 → 7.44 | 4.42 → 4.39 | 4.70 → 4.59 + | 2.39 → 2.28 + |

| Helsinki upright | Partials | Decay | Attack | Early | Sustain | Noise | Envelope | Rise, ms | Level |
|---|---|---|---|---|---|---|---|---|---|
| Fitted split (137) | 7.52 → 7.51 | 4.46 → 4.45 | 6.77 → 6.84 * | 8.37 → 8.42 * | 9.49 → 9.44 + | 8.76 → 8.80 | 4.32 → 4.32 | 10.19 → 10.21 | 3.61 → 3.66 * |
| Other notes (21) | 7.39 → 7.32 + | 4.08 → 4.09 | 7.62 → 7.73 * | 8.91 → 8.94 | 9.31 → 9.29 | 7.41 → 7.50 * | 4.86 → 4.85 | 8.65 → 9.12 * | 2.47 → 2.50 |
| Middle, fitted | 7.83 → 7.76 + | 3.93 → 3.93 | 6.58 → 6.67 * | 8.00 → 8.06 * | 8.41 → 8.38 | 8.56 → 8.62 * | 4.19 → 4.18 | 12.97 → 12.99 | 3.57 → 3.57 |
| Treble, fitted | 4.82 → 4.94 * | 5.36 → 5.37 | 6.54 → 6.63 * | 9.16 → 9.18 | 12.06 → 11.96 + | 7.40 → 7.45 * | 5.46 → 5.47 | 3.77 → 3.82 * | 3.62 → 3.81 * |

Tuning, the level differences between the channels and their coherence are
unchanged to 0.03. Single notes over the tool's tolerances, the grand: A7's
attack (7.67 → 8.42 and 7.78 → 8.59) and noise (7.32 → 7.89 and 7.37 →
7.93), C8's level (3.82 → 4.32), the rise of A0, C1 and C2 by 1.0 to 1.8
ms; the upright: A♯6's partials (4.03 → 4.68) and D♯2's rise (11.19 →
13.07 ms). Every case is in the
[grand's](grand-panel-radiation-benchmark-2026-12-19.md) and the
[upright's](upright-panel-radiation-benchmark-2026-12-19.md) comparison.

## 7. Cost

Share of one core, the least of three interleaved runs, the concert
grand's default sound:

| Playing | 3.6.0 | 3.7.0 |
|---|---|---|
| Single held notes | 3.85 % | 3.75 % |
| Twenty held notes | 4.73 % | 4.67 % |
| Eight-note chords twice a second | 11.11 % | 11.01 % |
| The same with the pedal | 16.84 % | 16.61 % |
| The same, soft, and hard | 10.31 and 11.58 % | 10.24 and 11.34 % |
| Chords every 60 ms, and soft | 20.61 and 20.29 % | 20.34 and 20.22 % |
| Four minutes of silence under a held pedal | 4.88 % | 2.41 % |
| Chords with the pedal at 44.1 kHz | 16.60 % | 16.99 % |
| Twenty held notes at 44.1 kHz | 4.43 % | 4.67 % |
| Chords with the pedal at 96 kHz | 33.76 % | 32.77 % |

Playing at 48 kHz costs what it did, within 2 %.

## 8. Levels, table and tests

- `KeyVoicing.h` is written again. `pascalScale` is pinned to `.174806`,
  `.196101`, `.179595`, `.198759` and `.185402`: every piano's default
  sound reads -9.00 VU. The concert grand's comes down 0.40 dB, the others
  0.08 to 0.11, for what the panel's radiation adds.
- Felt Nocturne, a felted concert grand, has nothing above 1 kHz to gain
  from the panel and came out 0.38 dB quieter under the new scale: -11.22
  VU, outside the 2 dB its level is held within (3.6.0: -10.84). Its Close
  and XY pairs are at the top of their range, so its Live, Distant and Tube
  pairs come up a tenth (0.87 → 0.96, 0.35 → 0.39, 0.87 → 0.96): -10.80
  VU.
- The key table holds ten corrections of a key's first arrival where a
  pair hears its fundamental in a null (3.6.0: nine): the concert grand's
  G♯4 through the close pair is new.
- `KeyraLevels --check`, the `unit`, `audio` and `perf` tiers and
  `KeyraDSPCxx17` pass. The plug-in build's own suites were not run for
  this note.
- One fixture of `Keyra.PianoModel` is corrected, with its reason beside
  it: A6's second partial against its fundamental through the close pair
  was held under -19 dB, 2.x's reading. With the panel's radiation it reads
  -18.7 (3.6.0: -19.2), nearer the median of 35 recorded notes (-18.3), and
  is held under that median. Through the five-microphone mix it reads -11.6
  (-12.1), further from the median; its limit, the brightest recorded note
  (-7.5), stands.

## 9. Tried and not kept

- A higher floor for letting partials go (section 4).
- The wire's loss law with the papers' constants, with and without the
  bending term (section 5a).
- Stiffer top hammers at three settings and a lower felt exponent at two,
  to give the top octave back what the string's give takes (section 2).

## 10. Listening set

Rendered for the owner, not committed: **A** 3.6.0; **B** 3.7.0; **C** 3.7.0
without the hammer's term of section 2; **D** 3.7.0 with 3.6.0's panel
radiation. Three phrases on the concert grand and the upright (the top
octave soft, medium and loud; chords with the treble above them; a middle
passage with the pedal) and one line through the XY pair at 44.1 and 48 kHz
for A and B. C and D play on B's key table and level scale. The owner
chose B by ear on 2026-12-19.
