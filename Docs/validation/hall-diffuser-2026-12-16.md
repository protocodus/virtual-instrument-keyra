# The hall's echo spacing — 3.5.1 against 3.5.0

The reference is 3.5.0 (`c4d1142`) on ProtocodusDSP 0.99.0; the candidate is
3.5.1 on 0.103.0. Development-machine figures throughout.

## What changed

Four allpass delays spread each note's sound before it enters the concert
hall. They stood in golden-ratio proportion, 2.1, 3.4, 5.5 and 8.9 ms, where
each is the sum of the two before it: an echo through two of them landed on one
through the third. The two middle delays are now 3.73 and 4.98 ms. The change
is in the shared library (`Reverbs/ConcertHall.h`), which Keyra alone uses; the
reasoning stands beside the constants there.

3.5.1 also carries a change that reached `main` after 3.5.0 without a version:
the open-string cloud under the sustain pedal scatters its echoes through
`Reverbs/ParaunitaryScatter.h` instead of a plain Hadamard matrix, with its
decay time corrected for the added delay. The comparison below plays single
notes without the pedal, so it cannot judge that: `main` with the change and
the old hall gave every score of 3.5.0 unchanged, on both pianos. Everything
the comparison shows is the hall's. A pedalled chord renders in the same time
with the change as without it. Nobody has judged it by ear here.

## The hall alone

The complete hall's late sound after an impulse on both channels at 48 kHz. A
slot is an eighth of a millisecond; the figure is the share of slots holding an
echo.

| Size | 0–40 ms, before | after | 40–80 ms, before | after | 80–160 ms, before | after |
|---|---|---|---|---|---|---|
| 0.25 | .274 | .285 | .367 | .368 | .274 | .324 |
| 0.45 | .241 | .333 | .418 | .519 | .348 | .376 |
| 0.6 | .366 | .374 | .521 | .548 | .416 | .439 |
| 0.75 | .323 | .398 | .482 | .551 | .421 | .438 |
| 1 | .441 | .465 | .614 | .676 | .563 | .593 |

The 1/12-octave ripple of its spectrum, its colour, stayed within 0.05 dB. At
44.1 and 96 kHz (Size 0.45, 0.6 and 0.75) most figures rise too; at 44.1 kHz
two of nine fall, by .02 or less.

## The pianos

- `KeyraLevels --check` passes on all five pianos' 88 keys. `KeyVoicing.h` was
  measured again and moves by 0.002 at most; `pascalScale` puts each piano back
  at −9.00 VU (the Studio Grand stood 0.25 dB over).
- The `unit`, `audio` and `perf` suites pass (14 of 14), and `KeyraDSPCxx17`
  builds. A Distant Hall render takes the same time as before.

## Against the recordings

`Tools/benchmark_recordings.py`, train and dev. The averages stand where they
stood: the [grand](grand-hall-diffuser-benchmark-2026-12-16.md)'s partial
levels 9.04 → 9.03 and 9.09 → 9.09 dB, its level 4.26 → 4.30 and 4.44 → 4.45;
the [upright](upright-hall-diffuser-benchmark-2026-12-16.md)'s 7.36 → 7.35 and
7.15 → 7.18, and 3.54 → 3.62 and 2.77 → 2.68.

Worse on single notes, 12 on the grand and 7 on the upright, all listed in the
reports. The largest: the rise time of the grand's A1 (27.9 → 32.4 ms off the
recording) and the upright's A♯3 (27.7 → 36.2 ms), and the level of the grand's
A7 (5.0 → 6.1 dB) and the upright's G7 (1.7 → 2.7 dB).

## Listening

The owner chose the new hall by ear ([decision](../decisions.md)).
