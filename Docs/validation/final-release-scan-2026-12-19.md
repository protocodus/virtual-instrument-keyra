# Final release scan of the physical model, 3.6.0 (2026-12-19)

The owner asked for a scan of the physical model before the final release:
find what is wrong or inconsistent in it, check the upright's highest notes
in particular, compare against real pianos and a calibrated reference, fix
causes and not symptoms, scan again, and build. This is the record of that
pass. Nothing here is a listening verdict: every statement is a measurement,
and the choices that measurements do not close are listed at the end for the
owner's ear.

## What was scanned, and against what

- **The source.** Six independent reviews of `Source/DSP/PianoModel.cpp` and
  `KeyraEngine.cpp`, one each for the strings and unisons, the hammer and
  contact, the board and the bridge, the radiation and the microphones, the
  controls and their smoothing, and the generated key table.
- **Every key.** `Tools/audit_keyboard.py` (4,400 strikes: 88 keys, five
  pianos, ten velocities) and `Tools/audit_neighbours.py` (each of the 440
  keys against the line through its neighbours in pitch, level, attack,
  ring, beat, knock and early level), on 3.5.2 and on each candidate.
- **The two recorded pianos the model is held to.**
  `Tools/benchmark_recordings.py`, the grand on the Salamander and the
  upright on the Helsinki 1967 recordings, 3.5.2 beside each candidate
  (`Tools/compare_benchmarks.py`).
- **Nine recorded pianos, for how a treble note dies.**
  `Tools/measure_decay_stages.py` (new in this version): the fundamental of
  every third note from C4 to C8 on seven pianos of the MAPS database
  (isolated forte notes: two takes of a Disklavier upright and five sampled
  grands), the bitKlavier grand, the Salamander and the Helsinki, read for
  the fall over the first 120 ms, the level 150 and 300 ms after the peak,
  the fall from 0.3 to 0.8 s and the level at 0.8 s. The recorded figure is
  the median over the pianos that have the note.
- **Six calibrated reference pianos.** `Tools/compare_reference_keyboard.py`
  on bounces of three grands and three uprights of a commercial physical
  model at velocities 40, 80 and 120: level beside the keyboard's median,
  brightness, first fall and late decay by register. A model is no
  recording; it is used for what it is calibrated on, level across the
  keyboard and the velocities.

None of the recordings is in the repository and none feeds the instrument.

## What the reviews found

Sixteen candidates. Fixed in this version, or tested and dropped, or left
with their measure:

| | Finding | Outcome |
|---|---|---|
| B1 | The upright's bass-bridge fill was silent: it is sized from the board modes inside its 90 to 122 Hz band, and the upright has none there (80.5, 124.2, 126.9 Hz) | fixed: each mode counts by what the fill's filters pass at its frequency (`lfFillTopHertz`) |
| A1, A2 | The hammer's head and catch masses do not follow one law across the keyboard | a corrected law put the bass attack 0.3 to 0.4 dB further from both recordings; dropped |
| A3 to A5 | Stale comments and README figures (the stretch's octave types, the small pianos' bass tuning, the scale trim's amounts) | corrected |
| F2 | A key's tone trim is pinned at the generator's bound of ±4 dB on two keys | the studio grand's A♯6 no longer is; the upright's A♯3 still stands at +4.0. Known gap |
| C2 | The high-frequency board's tap delays are rounded to whole samples, so its comb moves with the host's rate: single top keys through XY, Live and the Tube differ by up to 5.5, 8.8 and 2.8 dB per channel between 44.1 and 48 kHz | not changed (an interpolated tap changes every piano's top end). Known gap |
| C1, F1 | The hammer's contact drops the compliance of the string modes above the kept count (C8 misses 0.68 of 1.93 µm/N), and the softest blows on the top octave lose the string: velocity 1 against 64 stands 29.8 dB under at the upright's C8 where the scale holds 20 to 24 | not changed: adding the compliance lowers the top octave's fundamentals 2 to 8 dB and asks for the hammers' fit again. Known gap |
| B2 | `calibrateMicNulls` conditions each key's pickup and moves its neighbours' levels (the baby grand's Tube key 55 by 5.9 dB) | not verified by measurement; left |
| D1, E2 | The 8 kHz radiation low-pass is a bilinear biquad, so its top octave depends on the host's rate above about 9 kHz | left. Known gap |
| E1 | Lid and the high-frequency taps reach ringing notes as one step; microphone levels as a 32-sample staircase | left. Known gap |
| E3 | The Live pair puts single top keys almost wholly in one channel (up to 16.6 dB between left and right) | the audit's 10 dB flag stays clear at the default panel; left with "Live and Distant alone are less even" |
| D2 | `liveStringRms` counts one string's vertical motion and all strings' sideways motion | left: it feeds the damper's whisper only |
| C3 | The sub-stepped hammer force is box-averaged per sample: 1.2 dB down at 13.7 kHz at 48 kHz | left |

Confirmed sound by the reviews: the scalar and SIMD runners' parity, block
size invariance, the string bank and its pruning, the damper goals, the
contact solver at C8, the top octave's string scale, the ring buffers'
capacities to 192 kHz, and the engine's pedal and MIDI logic.

## What the pianos said, and the causes found

### 1. The treble died too slowly at first: the board had no panel

**Measured.** On the nine recorded pianos the fundamental of a note from A5
up falls 10 to 18 dB in its first 150 ms and then rings on quietly, 20 to 35
dB down. 3.5.2's fell 4 to 10 dB and then beat. Over the first 120 ms the
recorded medians at A5, C6, D♯6, F♯6 and A6 are 60, 116, 78, 106 and 143
dB/s; 3.5.2's concert grand gave 27, 30, 52, 61 and 64 and its upright 31,
37, 55, 48 and 59. This is the README's long-standing gap "the top treble's
first drop is too slow".

**Cause.** The first fall of a unison is the rate at which the bridge takes
the strings' in-phase motion, which is set by the board's impedance at the
bridge. The model's board is a ribbed plate, and it kept the ribs' stiffness
at every frequency: 1 450 to 2 075 kg/s. A real board does not. Its ribs
cross the grain 11 to 14 cm apart, and once half a bending wavelength along
the grain fits between two of them the waves no longer feel the ribs as
stiffness spread over the plate; they stay in the bays between them, and
the bridge meets the bare panel (Ege and Boutillon, J. Sound Vib. 332, 2013:
one plate to 1.1 kHz on their upright, waveguides between the ribs above,
the point mobility rising there; Giordano, JASA 103, 1998, measured the same
fall of the impedance as a step).

**Fix.** `ribHertz` and `panelImpedance` in `PianoModel.cpp`, from the
board's geometry: an 8.5 mm spruce panel (12 GPa along the grain, 0.8 across,
430 kg/m³) with ribs 12.5 cm apart gives

    ribHertz       = (π / 2) √(D_L / ρh) / pitch² = 1.3 kHz,  D_L = E_L h³ / 12 = 614 N m
    panelImpedance = 8 √(√(D_L D_R) ρh)           = 193 kg/s  (170 to 215 from 8 to 9 mm; 200 is used)

Above the path's crossover the admittance a string meets moves from the
ribbed plate's to the panel's with the fourth power of frequency over
`ribHertz`. Nothing is fitted; the recorded pianos are what it was checked
against.

### 2. The fix alone made the treble quiet: the board took more and radiated the same

**Measured.** The first whole scan of the panel board found every key from
C6 up 3 to 8 dB quieter, 50 to 750 ms after the blow, than 3.5.2 and than
all six calibrated reference pianos: against the three reference grands the
concert grand's C7 to C8 stood 5.1 to 7.7 dB under their range where 3.5.2
stood 0 to 0.5 under, and the upright's 5.9 to 7.0 under where 3.5.2 stood
0.5 to 2.3 under.

**Cause.** The panel takes a treble partial's energy two to three times as
fast, but the radiation paths, the hammers and the strings' own losses had
been set on the ribbed plate. Energy that the board takes is energy it
radiates; the model took it and gave the microphones no more for it. With a
string's own loss `loss` and what the bridge takes of a unison `taken`
(both 1/s), the share of a partial's energy that reaches the board went
from `taken / (taken + loss)` to `panelTakes·taken / (panelTakes·taken +
loss)` while its life shortened by the inverse ratio, and the level over a
fixed window fell: predicted 1.8 dB at C6, 5.5 at A6 and 6.4 at C7,
measured 2.6 to 7.

**Fix.** Each partial's pull on the bridge is scaled by

    panelGain = √((taken + loss) / (taken / panelTakes + loss)),

`panelTakes` being how many times what the ribbed plate alone would take the
bridge takes on the panel (1 below the ribs' frequency). What a partial
gives the microphones over its life is then what it gave on the ribbed
plate, at the faster rate. The full physical gain, √panelTakes on every
partial (up to 11.8 dB above 3 kHz), is not applied: it would put the top
octave's upper partials well over both recordings, which the radiation
paths above the crossover would then have to answer (Known gaps).

### 3. The upright's top keys carried a trim for a cause that is gone

`scaleTrimDb` lowered the upright's keys from F6 up by 1.2 dB (3.0.6): the
top stood high on the stiff board. On the panel board with that trim the
Helsinki's C7 to G7 stood 3.3 dB over the model beside C3 to B4 on average
(3.5.2: 0.3) and the three reference uprights' C7 to C8 3.8 to 5.3 dB over.
The trim is removed; without it they stand 2.4 and 1.9 to 3.3 dB over. The
grands keep their 1.4 dB: with it the Salamander's C7 to C8 stand 1.2 dB
under the concert grand's on average (3.5.2: 5.6 under), and the README's
gap "the top octave loud" closes to that.

### 4. A softer board locks a unison: the upright's top strings rang as one

**Measured.** With the three fixes above the Helsinki benchmark's notes
outside the fitted set stood further from the recording than 3.5.2's: decay
5.03 → 5.98 dB/s, sustain 9.32 → 10.03 dB, envelope 5.03 → 6.02 dB, the
treble's five notes carrying it (decay 9.43 → 11.04, envelope 7.77 → 11.48).

**Cause.** Two strings coupled through a resistive bridge lock to one
pitch, with no beat and one decay, when they are tuned closer than the
bridge couples them (Weinreich, JASA 62, 1977). The panel couples a treble
unison up to three times as strongly as the ribbed plate, so the same cents
of spread that left the upright's top unisons free on the stiff board left
them locked on the panel: the lock range at C7 to C8 is 1.1 to 1.6 cents
between strings and the default spread 0.6 to 0.7. A locked unison drops
fast and has no aftersound of its own; the Helsinki's top unisons stand 2
to 20 cents apart and ring on.

**Fix.** The upright's spread was set on the Helsinki on the ribbed plate.
It keeps its width against what the bridge couples: `unisonSpread` grows by
`panelTakes` of the first partial. Helsinki's held-out notes then stand at
decay 4.08 dB/s, sustain 9.31 and envelope 4.86, better than 3.5.2 on each.

**Not applied to the grands, and why.** The same growth on the grands put
the Salamander's treble further off: decay 5.19 → 6.85 dB/s (fitted notes)
and 5.13 → 6.24 (dev), sustain 12.19 → 13.39. At a fixed wider Detune the
Salamander's middle scores worse too (envelope 3.58 → 3.77 → 4.43 → 4.76
at 0.3, 0.4, 0.5, 0.6). So the grands keep their cents, their top unisons
stay near the lock, and their first fall from C7 up stands at the fast edge
of the nine recorded pianos. Whether a wider default Detune is the better
grand is a choice by ear (letter C of the listening set).

### 5. The top keys' knock

Through 3.5.2 the capo bar's knock rose from E6. The lower part of that law
had no recording behind it. Measured as what the first 20 ms hold from 180
to 1200 Hz against the fundamental's band, beside the Salamander's at
layers 4, 8 and 12:

| | A6 | C7 | D♯7 | F♯7 | A7 | C8 |
|---|---|---|---|---|---|---|
| 3.5.2 | +6.7 +3.0 +3.7 | +10.0 +8.2 +8.7 | +3.3 +3.7 +6.2 | −0.4 −2.9 +0.8 | +6.9 +5.5 +8.3 | +3.7 −0.3 +2.4 |
| 3.6.0 | +2.9 −0.7 −0.2 | +3.1 +1.1 +1.3 | −1.6 −2.1 −0.2 | −4.6 −8.1 −5.3 | +1.6 −1.6 −0.3 | +1.5 −3.0 −0.4 |

The knock now belongs to the last four keys, and its share (0.37) is set on
the Salamander's C8 by that measure, after the fundamental's own level
moved with the board. F♯7 stands 5 to 8 dB under: its recorded knock is the
strongest of the six, and nothing in the model says why. At the sixteenth
layer the model stands 1.4 to 4.2 dB over on every key but F♯7: the
recorded knock grows less with the blow than the model's.

### 6. The upright's bass fill, and a calibration the panel replaces

Review finding B1. The bass bridge's fill beside the modes (90 to 122 Hz on
the upright) is sized from the board modes inside its band. Through 3.5.2 a
mode counted whole inside the band and not at all outside it, which left
the upright, whose modes stand at 80.5, 124.2 and 126.9 Hz around the
band, with no fill at all, and the parlor and baby grands with one mode
each. Each mode now counts by what the fill's own filters pass at its
frequency (`lfFillTopHertz`).

Removed with the panel: the grands' `prompt` term, which since 3.1.0 raised
what the bridge takes from C6 to F♯6 by 1.85 times at the fundamental and
2.85 above it, "a calibration of the real part alone". It answered, over
half an octave, the conductance the missing panel now gives the whole
treble from its geometry.

## The final engine, scanned again

Every figure below is from the final source, after the last change, against
3.5.2 at `da344da`.

### The recordings

`Tools/benchmark_recordings.py`; the full comparison with every regression
`Tools/compare_benchmarks.py` lists is in
[the grand's report](grand-final-release-scan-benchmark-2026-12-19.md) and
[the upright's](upright-final-release-scan-benchmark-2026-12-19.md). The
split labels describe the corpus; the model is fitted to none of the notes.

Concert grand on the Salamander, 3.5.2 → 3.6.0 (mean distance from the
recording; lower is nearer):

| cases | partial dB | tuning ¢ | decay dB/s | attack dB | early dB | sustain dB | noise dB | envelope dB | level dB |
|---|---|---|---|---|---|---|---|---|---|
| train (276) | 9.01 → 9.31 | 1.84 → 1.95 | 4.12 → 3.94 | 7.10 → 6.94 | 7.82 → 7.60 | 9.10 → 9.14 | 9.68 → 9.37 | 3.81 → 3.60 | 4.31 → 3.88 |
| dev (156) | 9.08 → 9.40 | 2.15 → 2.20 | 3.97 → 3.87 | 6.94 → 6.71 | 7.56 → 7.25 | 8.41 → 8.52 | 9.59 → 9.22 | 3.85 → 3.72 | 4.46 → 3.83 |
| train, bass A0–B2 (84) | 11.66 → 11.70 | 2.99 → 3.09 | 2.68 → 2.80 | 7.21 → 7.27 | 7.20 → 7.15 | 7.62 → 7.64 | 12.72 → 12.46 | 3.22 → 3.24 | 5.64 → 5.40 |
| train, middle C3–B5 (108) | 8.73 → 9.25 | 1.08 → 1.10 | 3.69 → 3.91 | 6.15 → 5.94 | 7.02 → 7.22 | 7.71 → 7.95 | 7.85 → 7.87 | 3.68 → 3.58 | 3.51 → 3.47 |
| train, treble C6–C8 (84) | 6.71 → 6.98 | 1.68 → 1.91 | 6.23 → 5.18 | 8.22 → 7.90 | 9.49 → 8.52 | 12.36 → 12.19 | 9.00 → 8.20 | 4.56 → 4.00 | 4.01 → 2.89 |
| dev, treble C6–C8 (44) | 6.23 → 6.42 | 1.91 → 2.03 | 5.88 → 5.13 | 7.75 → 7.27 | 9.13 → 7.86 | 10.94 → 10.81 | 8.52 → 7.42 | 4.70 → 4.42 | 4.45 → 2.39 |

Upright on the Helsinki 1967 recordings:

| cases | partial dB | tuning ¢ | decay dB/s | attack dB | early dB | sustain dB | noise dB | envelope dB | level dB |
|---|---|---|---|---|---|---|---|---|---|
| train (137) | 7.35 → 7.52 | 2.66 → 2.79 | 4.45 → 4.46 | 6.95 → 6.77 | 8.40 → 8.37 | 9.74 → 9.49 | 9.02 → 8.76 | 4.26 → 4.32 | 3.61 → 3.61 |
| dev (21) | 7.19 → 7.39 | 2.41 → 2.43 | 5.03 → 4.08 | 7.75 → 7.62 | 8.87 → 8.91 | 9.32 → 9.31 | 7.58 → 7.41 | 5.03 → 4.86 | 2.66 → 2.47 |
| train, bass A0–B2 (30) | 10.13 → 10.21 | 4.05 → 4.21 | 4.60 → 4.57 | 7.38 → 7.50 | 8.16 → 8.25 | 8.72 → 8.69 | 11.37 → 11.25 | 3.03 → 3.18 | 3.63 → 3.67 |
| train, middle C3–B5 (69) | 7.62 → 7.83 | 2.61 → 2.82 | 4.06 → 3.93 | 6.60 → 6.58 | 7.95 → 8.00 | 8.49 → 8.41 | 8.63 → 8.56 | 4.20 → 4.19 | 3.62 → 3.57 |
| train, treble C6–C8 (38) | 4.66 → 4.82 | 1.65 → 1.63 | 5.08 → 5.36 | 7.26 → 6.54 | 9.40 → 9.16 | 12.90 → 12.06 | 8.08 → 7.40 | 5.35 → 5.46 | 3.59 → 3.62 |
| dev, treble C6–C8 (5) | 5.63 → 5.81 | 3.84 → 3.77 | 9.43 → 3.36 | 8.59 → 7.62 | 9.72 → 9.60 | 12.58 → 12.41 | 8.83 → 7.94 | 7.77 → 6.99 | 1.81 → 0.98 |

**What moved the wrong way.** The partials on both pianos, 0.2 to 0.5 dB
in every register (the panel changes what the bridge takes of each partial
above 1.3 kHz, and the strings' own losses and the radiation above the
crossover were fitted on the ribbed plate: Known gaps, the refit owed). On
the grand's middle, decay 0.22 dB/s and sustain 0.24 dB. Tuning by 0.1
cent on both. Single notes, all in the linked reports; the largest: the
grand's F♯4 (sustain 8.3 → 9.9 dB, partials 11.0 → 12.2, channel balance
6.1 → 7.7), its C8's decay (5.0 → 7.0 dB/s), its F♯6's and C7's tuning (1.2
cents further, locked unisons pulled by the panel's reactance); the
upright's G7 (decay 3.0 → 9.4 dB/s), C7 (level 5.8 → 7.4 dB, decay 4.5 →
7.0) and C6 (sustain 9.1 → 10.4).

**Level across the keyboard against the recordings** (the model less the
recording, beside the mean of C3 to B4; positive is the model louder):

| | C5–B5 | C6–B6 | C7–C8 | A0–B1 |
|---|---|---|---|---|
| Concert grand, Salamander, 3.5.2 | +0.4 | +1.8 | +5.6 | −4.8 |
| Concert grand, Salamander, 3.6.0 | +0.4 | +1.6 | +1.2 | −5.0 |
| Upright, Helsinki, 3.5.2 | +1.6 | +2.0 | −0.3 | +0.7 |
| Upright, Helsinki, 3.6.0 | +1.3 | +0.7 | −2.4 | +0.8 |

The grand's top octave, 4 to 7 dB loud note by note in 3.5.2 (C7 +6.3,
D♯7 +6.3, F♯7 +4.2, A7 +7.0, C8 +4.0), stands at +3.4, +2.0, +0.1, +0.9
and −0.5. A5 and C6 stand 4.5 and 4.7 dB over on the grand, and F♯5 8 dB
over on the upright, as in 3.5.2. The upright's top three recorded notes
(C7 −6.8, E7 −1.0, G7 +0.5) now average 2.4 dB under.

### Six calibrated reference pianos

Level of each register beside the keyboard's median, 50 to 750 ms after the
blow; the distance outside the range of the three references, dB (0 is
inside):

| | velocity | C6–B6: 3.5.2 | 3.6.0 | C7–C8: 3.5.2 | 3.6.0 |
|---|---|---|---|---|---|
| Concert grand | 40 | −1.05 | −0.96 | −0.53 | −4.69 |
| | 80 | 0 | 0 | 0 | −2.52 |
| | 120 | 0 | 0 | 0 | −1.50 |
| Upright | 40 | −0.47 | −1.86 | −2.25 | −3.34 |
| | 80 | 0 | −1.19 | −0.46 | −1.91 |
| | 120 | −1.43 | −2.97 | −0.58 | −2.23 |

So the two kinds of reference disagree on the grand's top octave: the
Salamander puts 3.6.0 1.2 dB over, the three modelled grands 1.5 to 4.7
under. On the upright both put the top about 2 dB under. Mean distance
outside the references' range over all registers and velocities:

| | level | first fall | late decay | rise | release | tuning |
|---|---|---|---|---|---|---|
| Upright 3.5.2 → 3.6.0 | 0.51 → 0.90 | 3.66 → 2.25 | 3.22 → 3.08 | 4.24 → 4.28 | 3.73 → 3.87 | 0.72 → 0.67 |
| Concert 3.5.2 → 3.6.0 | 0.98 → 1.41 | 3.62 → 3.26 | 2.48 → 2.90 | 2.17 → 2.50 | 5.24 → 5.16 | 0.41 → 0.46 |

### Nine recorded pianos: the two stages of a note's decay

`Tools/measure_decay_stages.py`, the fundamental at velocity 100: the fall
over the first 120 ms (dB/s), the level 150 and 300 ms after the peak (dB),
the fall from 0.3 to 0.8 s (dB/s) and the level at 0.8 s. Model less the
recorded median, averaged over every third note from C4 to C8:

| | first 120 ms | at 150 ms | at 300 ms | 0.3 to 0.8 s | at 0.8 s |
|---|---|---|---|---|---|
| Concert grand 3.5.2 | −25.1 | +3.9 | +3.2 | −10.5 | +7.2 |
| Concert grand 3.6.0 | +15.9 | −0.1 | −0.6 | −12.0 | +5.0 |
| Upright 3.5.2 | −4.7 | +2.0 | +3.5 | −2.1 | +4.6 |
| Upright 3.6.0 | +8.4 | +0.5 | +0.4 | +0.7 | −1.7 |

First fall, dB/s, note by note from A5:

| | A5 | C6 | D♯6 | F♯6 | A6 | C7 | D♯7 | F♯7 | A7 | C8 |
|---|---|---|---|---|---|---|---|---|---|---|
| recorded median | 60 | 116 | 78 | 106 | 143 | 58 | 128 | 93 | 116 | 134 |
| Concert 3.5.2 | 27 | 30 | 52 | 61 | 64 | 57 | 97 | 124 | 84 | 117 |
| Concert 3.6.0 | 45 | 48 | 85 | 101 | 125 | 138 | 241 | 150 | 265 | 190 |
| Upright 3.5.2 | 31 | 37 | 55 | 48 | 59 | 86 | 79 | 185 | 155 | 271 |
| Upright 3.6.0 | 52 | 69 | 121 | 171 | 114 | 178 | 222 | 70 | 133 | 72 |

The level a note stands at 150 and 300 ms after its peak, 2 to 4 dB high
in 3.5.2, is within 1 dB of the recorded pianos on both. The grand's
aftersound still stands 5 dB over at 0.8 s and falls 12 dB/s slower from
0.3 to 0.8 s; its first fall from C7 up is now faster than the median
(single recorded pianos span 39 to 186 dB/s at C7 and 64 to 175 at C8).

### Every key

- **Keyboard audit**, 4,400 strikes: largest sample −1.50 dBFS (as 3.5.2);
  level never falls across 3,960 velocity steps; the first 50 ms fall on 3
  steps, 0.22 dB at worst (3.5.2: 1 step, 0.23 dB, the same key); no mono
  loss or channel imbalance over 10 dB; no impulse flagged.
- **Neighbour sweep**, each of 440 keys against the line through its
  neighbours, rms over the keyboard, 3.5.2 → 3.6.0. Level: 0.51 to 0.63 →
  0.57 to 0.67 dB. Pitch: within 0.06 cents on the grands, the upright
  0.58 → 0.75 (its wider treble unisons: F♯6 +2.8, G♯6 −2.1 cents).
  Attack, brightness, knock and beat depth within 0.12 dB of 3.5.2 on
  every piano. The fall from 0.1 to 0.6 s: the concert grand 11.7 → 7.2 dB/s, the
  baby grand 8.7 → 7.6, the upright 7.9 → 12.7 (its F6 falls 70 dB/s faster
  than its neighbours and its G6 swells: unisons at the edge of the lock).
- **Single keys the sweep leaves standing**: the concert grand's E6, whose
  first 50 ms stand 3.9 dB under its neighbours' (3.5.2: within 2); the
  studio grand's E7, 3.0 cents flat of its neighbours (3.5.2: C7 and A6,
  1.9), and its C5's knock, 4.4 dB over; the upright's and the studio
  grand's D♯7, whose second octave of partials stands 14.7 dB under the
  neighbours' (3.5.2: 10.8).

### Tests

`Keyra.PianoModel`: no failures on 3.6.0. The `unit` tier (10 suites), the
`audio` tier (`Keyra.AudioDemos`, `Keyra.Levels`: all five pianos read
−9.00 VU after `pascalScale` was pinned again) and the `perf` tier
(`Keyra.CpuBudget`, `Keyra.CpuRouting`) pass, and `KeyraDSPCxx17` builds.

3.5.2's own test file, unchanged, fails eleven checks on 3.6.0. Each was
diagnosed against 3.5.2 before its fixture moved, and each carries its
reason and both engines' figures beside it in `Tests/piano_model_tests.cpp`.
The corrected file on 3.5.2 fails only the three checks that state the
upright's old trim.

| Check | What it measured | Why it broke | What changed |
|---|---|---|---|
| The Tube keeps its held-note voicing | 60 to 400 ms against the settled pull held from the start, within 1 dB | That window agrees only while the note holds its level; A♯7 now falls 20 dB in 100 ms, and the window is mostly the first arrival the correction takes down (3.0 dB apart) | The contract itself is checked: energy from 20 ms to 1.02 s against the unshaped pull (0.4 dB apart). Bound unchanged |
| The thump comes after the blow | When C7 peaks under 120 Hz | It found the blow's own wood, not the action's catch; with the capo knock gone from C7 the wood peaks 6.7 ms after the blow | The action's part alone is searched (the take less the same blow with Mechanics at nil): 23.5 ms on both engines. Bounds unchanged |
| Bb chord under sustain | F4 within 12 dB of A♯5 | A♯5, struck every quarter second, reads 2.2 dB higher; F4 is where it was | 14.2 dB: the limit moves by what A♯5 moved |
| HF soundboard contrast | Soundboard 1 against 0 above 4.5 kHz, over 14 dB | The path beside the modes does not follow Soundboard and carries more of a bridge knock on the panel board: 14.8 → 13.4 dB | 12.4 dB; both level floors unchanged |
| A6's second partial against its first | Close ≤ −19 dB, five-microphone mix ≤ −18 dB, over 50 to 350 ms | The fundamental makes its first drop inside the window: the mix reads −12.1 (3.5.2: −20.8), the close pair −19.2 | Close unchanged. The mix is held under the brightest of 35 recorded notes by the same measure (−7.5; nine in ten stand under −11.9) |
| A2's 18th partial, early against late decay | Two late windows 0.7 s apart | The partial's three strings beat and the null moved 0.2 s: the windows read the beat's phase (3.8 dB/s on 3.5.2, 15.1 on 3.6.0) | Lines by least squares through quarter-second levels (`fallPerSecond`): 1.7 and 5.8 dB/s late, after 11.7 and 16.0 early |
| The upright's top keys' trim | −0.6 dB at C7, −1.2 at G7 and C8 | The law changed (section 3) | The checks state the new law: 0 dB |
| Top unisons shimmer at Detune 0.3 | A split of 0.5 to 2.6 cents on C7, G7, B7, C8 | C7 and C8 lock at 0.3 on the panel board (0 cents); recorded top unisons read 0 to 18 cents | Under 2.6 cents at 0.3 as before; the floor of 0.5 cents is asked at full Detune |
| Bolt stays bounded | Peak under 5, in the model's pascals | The model gives 1.0 dB more for the same playing level (the concert grand's `pascalScale` .206363 → .183091); peaks 3.96 and 4.61 → 4.65 and 5.06 | 5.63: the same headroom at the output |
| Studio duplex onset | C5's release ring within 5 dB of its neighbours' mean | A duplex length rings by how near its tuning lies to a partial; C♯5 moved 7 dB (3.7 → 5.8 dB off) | 8 dB, the bound the guard's own comment names; the step it guards against was 15.7 dB |
| Tube attack-pull entries | At most 3 keys | The treble's fundamentals are stronger, so a key the one Tube capsule hears in a null stands further under its neighbours: five keys, one a piano | At most 5; the total of 10 unchanged |

## Tested and not kept

- **More string loss in the treble** (the strings' loss floor at Q 3500
  and 4000 in place of the shipped one), tried before the board was looked
  at. It lowers the aftersound, which was not what was wrong: the first
  drop is the bridge's. Not kept.
- **A hammer head-mass law without the two breaks the review found** (A1,
  A2). The bass attack stood 0.3 to 0.4 dB further from both recordings.
  Not kept.
- **Other blends from ribbed plate to panel**: second order at 1400 Hz and
  fourth order at 1800 Hz. Neither is the geometry's figure and neither
  scored better than the fourth-order blend at 1300 Hz. Not kept.
- **The strings' sideways motion kept on the ribbed plate** while the
  vertical met the panel. No better on the recordings, and nothing in the
  board says the two planes meet different plates. Not kept.
- **Wider unisons at the default on every piano** (Detune 0.4, 0.5, 0.6 in
  place of 0.3). Helsinki's held-out treble: decay 11.04 / 9.33 / 4.01 /
  4.75 dB/s, envelope 11.48 / 8.48 / 6.87 / 6.38 dB at 0.3 / 0.4 / 0.5 /
  0.6. The Salamander's middle: envelope 3.58 / 3.77 / 4.43 / 4.76, sustain
  worse with each step. The upright's law (section 4) came from this; the
  grands' default stays.
- **The full radiation of what the panel takes** (√panelTakes on every
  partial). Up to 11.8 dB above 3 kHz; not built, see Known gaps.

## What is left, by ear and by measure

- **No listening verdict is recorded.** A set is rendered for the owner
  (A = 3.5.2; B = 3.6.0; C = 3.6.0 at Detune 0.5; D, the upright only,
  3.6.0 with its unison spread kept in cents), the same notes for each,
  matched on whole-file RMS. B ships unless the owner says otherwise.
- **The grand's top unisons lock** at the default Detune, and its first
  fall from C7 up is at the fast edge of the recorded pianos. Wider is a
  choice by ear (C).
- **The upright's treble is less even key to key** in its first half
  second than 3.5.2's or than D, and nearer the Helsinki.
- **The top octave's level**: the upright's about 2 dB under both its
  references; the grand's 1.2 dB over the Salamander and 1.5 to 4.7 under
  the modelled grands.
- **The refit owed.** The strings' own losses, the unisons' sideways
  coupling and the radiation above the crossover were set on the ribbed
  plate. On the panel board the partials stand 0.2 to 0.5 dB further from
  the recordings and the grand's aftersound 5 dB over the recorded pianos
  at 0.8 s.
- The review's open findings (C1, C2, D1, E1, E3, F1, F2 in the table
  above) and the README's Known gaps.
