# Repeated notes in the 3.4.0 preview

The reference was the 3.3.3 engine at `2b8a726`. All three versions used
the same input, default controls, 48 kHz stereo output, 64-frame blocks and
the same initial random seed.

- A played the original engine.
- B added hammer and key recovery and linked the range of hammer contact
  variation to the preceding strike's felt compression.
- C also carried a fraction of the player's touch deviation into the
  following strike of the same key.

The owner chose B. The rebuilt engine matched the original B render
sample for sample over the full 16 seconds, both in the test adapter
and when linked against the standalone application's DSP library.

The 16-second listening study plays the same eight seconds on the concert
grand and the upright. It includes soft and loud repetitions, gaps of 6 to
45 ms after release, and high notes over a sustained chord. Whole-file
stereo RMS matched A at −19.44 dBFS with trims of 0, −0.002 and +0.040 dB.
The return times and the amount of variation are estimates. This test
compares versions of Keyra and cannot establish how closely they reproduce
a particular acoustic action.

## Fixed velocity

Each run starts from reset on the concert grand. Play MIDI 60 sixteen
times with no pedal, 125 ms apart and held for 80 ms. Measure the stereo
RMS during the first 70 ms of each attack after the 96-frame latency.
The table gives the difference between the loudest and quietest attacks
at the original gain.

| MIDI velocity | A | B (selected) | C |
|---|---:|---:|---:|
| 64 | 8.30 dB | 8.23 dB | 5.46 dB |
| 96 | 4.83 dB | 4.84 dB | 3.12 dB |
| 127 | 1.08 dB | 1.05 dB | 1.05 dB |

At 127 the standard deviation of brightness rose from 0.27 dB in A
to 0.34 dB in both B and C.
For each attack, brightness is the ratio of power in 2.5–6 kHz to power
in 200 Hz–1 kHz, in dB, summed across both channels after a Hann window.
The difference is small. A fully quantized forte run can still sound uniform.
In a second test with 500 ms spacing and a 300 ms hold, the full outputs at
velocities 1, 64, 96 and 127 each matched A sample for sample.

## Return and range checks

`Keyra.Engine` isolates the return by holding the damper up with sostenuto
and silencing the action microphones. It checks final release across
channels, CC123, different release velocities, time to recover, repeated
attack levels and deterministic reset. `Keyra.PianoModel` covers cancellation
of a delayed release when a new note arrives during a piano change.

An offline probe rendered a prior full strike on each of the 88 keys of all
five pianos at 44.1, 48, 96 and 192 kHz. For each resulting contact it
checked launch speed across all 127 velocities, seven Dynamics settings
and 16 combinations of onset spacing, release timing and release velocity.
With player variation held steady, every speed step was positive and both
endpoints equalled the fully recovered speed. The probe checked the model
state directly. It rendered 440 prior strikes per sample rate.

Two edge cases informed the implementation. Near the softest blow at high
Dynamics, scaling the entire speed could put a harder note below MIDI 1.
Only speed above that floor can now be lost to incomplete recovery. On the
shortest strings, the new range of strike positions could move part of the
felt beyond the string end. A symmetric limit on the top nine keys of each
piano keeps the full felt width inside the speaking length.
