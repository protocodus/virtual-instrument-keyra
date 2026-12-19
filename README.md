# Keyra

Keyra is a physically modelled piano that plays no samples: felt hammers
thrown at stiff strings, the strings of each unison coupled at the bridge, a
soundboard of plate modes radiating to four microphone pairs and a valve
microphone, each with its own output, and the open
strings and duplex scales ringing with them. Five pianos are designed, a
concert grand, a studio grand, a parlor grand, a baby grand and an upright,
and each is kept
as you like it: the hammers' felt, the strings' age, the unisons' tuning, the
tuner's stretch, the dynamic range, the lid, and how the soundboard, the
sympathetic strings and the duplex scales ring. Key, damper, and pedal
mechanics are physically synthesized inside the model and excite the soundboard
rim and near-field air directly. It builds as VST3 and CLAP plug-ins, an Audio Unit on macOS
and a standalone application; what is not yet verified is listed
under Known gaps.

![Keyra](Docs/screenshots/keyra.png)

## Audio demos

Eight curated demo phrases rendered from `Docs/audio/midi/` through the
shipping engine.

<!-- audio-demos-begin -->

| # | Preset | Demo | Length | Peak |
| --- | --- | --- | --- | --- |
| 1 | Concert Grand | [01-concert-grand.wav](Docs/audio/01-concert-grand.wav) | 11.2 s | -1.5 dBFS |
| 4 | Baby Grand | [04-baby-grand.wav](Docs/audio/04-baby-grand.wav) | 9.7 s | -9.7 dBFS |
| 5 | Upright | [05-upright.wav](Docs/audio/05-upright.wav) | 11.6 s | -3.9 dBFS |
| 6 | Felt Nocturne | [06-felt-nocturne.wav](Docs/audio/06-felt-nocturne.wav) | 10.7 s | -17.7 dBFS |
| 7 | Open Strings | [07-open-strings.wav](Docs/audio/07-open-strings.wav) | 11.7 s | -1.5 dBFS |
| 8 | Distant Hall | [08-distant-hall.wav](Docs/audio/08-distant-hall.wav) | 10.8 s | -3.8 dBFS |
| 9 | Warm Walnut | [09-warm-walnut.wav](Docs/audio/09-warm-walnut.wav) | 11.1 s | -11.0 dBFS |
| 12 | Pop Upright | [12-pop-upright.wav](Docs/audio/12-pop-upright.wav) | 11.6 s | -1.7 dBFS |

<!-- audio-demos-end -->

### Listening against the recordings

The physical model is fitted to no recording note by note, and against the
Salamander grand that 1.0.0 was fitted to it stands further off than 1.0.0 on
every score of `Tools/benchmark_recordings.py`
([report](Docs/validation/grand-recording-benchmark-2026-11-11.md), and Known
gaps). The owner judges it by ear against 1.0.0 in A/B sets, which are not
committed; `Docs/decisions.md` records the verdicts. The
[live renders](Docs/audio/live/manifest.json) are musical passages through
0.2.0's engine, frozen evidence from that version's review.

## Version history

### 3.7.0 — 2026-12-19 — the panel radiates what it takes, and one piano at every rate

Five improvements proposed after 3.6.0's scan, each built and measured
before it was kept ([every figure, and what was left out](Docs/validation/five-improvements-2026-12-19.md)).
Sessions load as they were and the playing level is unchanged (−9 VU). At
48 kHz the sound changes by the first two items only. Everything below is
measured. The owner then chose it by ear over 3.6.0, and over the same
engine without the hammer's term and without the panel's
([the choice](Docs/decisions.md)).

- **The panel radiates all it takes.** Above the ribs' frequency the panel
  takes a partial several times as fast as the ribbed plate (3.6.0), and
  the power it takes is the power it radiates. 3.6.0 gave a partial only
  as much more as kept its energy over its life, which is nothing where
  the string's own loss is most of it: the upper partials of every key
  under C6. Each partial now pulls by the square root of what the panel
  takes. Single notes gain 1 to 2.5 dB from 1 to 6 kHz on the grands and
  0.5 to 1.5 dB on the upright; a note's whole level moves under 0.6 dB.
- **The hammer meets the whole string.** The contact kept the string's
  modes under 19.5 kHz and left out the give of those above: 0.67 µm/N of
  C8's 1.93, 0.90 at A7, 0.23 at C4. It is in, as a spring in series with
  the felt, from the string and the felt's width alone. Where the felt is
  that stiff it tells: the fundamental stands 0.8 dB lower at C7 and 2.7
  at C8 at velocity 64, and the softest blows lose more (Known gaps).
- **One piano at 44.1, 48 and 96 kHz.** Every arrival at a microphone is
  read at its own place between samples, the high-frequency board's lines
  keep their length to a fraction of a sample, and the 8 kHz radiation
  low-pass keeps its 48 kHz response at every rate. Single top keys, from
  9 to 16 kHz, stood up to 9.5 dB apart in a channel between 44.1 and 48
  kHz and stand 1.2 to 4.4 apart. 48 kHz renders are bit-identical with
  this item.
- **The engine rests under a held pedal.** With the pedal down and nothing
  played it worked for 190 s after the last sound, because any answer of
  an open string, to the last bit, kept it up. It rests after 84 s; what
  is cut lies at −200 dBFS. Four minutes of such silence cost 4.9 % of a
  core and cost 2.4.
- **Against the recordings** (3.6.0 → 3.7.0). Salamander grand, the 276
  fitted-split notes: partials 9.31 → 9.03 dB, early 7.60 → 7.47, sustain
  9.14 → 8.98; the 156 others 9.40 → 9.14, 7.25 → 7.13 and 8.52 → 8.40.
  Further off: its treble's attack (7.90 → 8.02 and 7.27 → 7.45 dB),
  fitted decay (5.18 → 5.31 dB/s) and level (2.89 → 3.06), the rise by 0.2
  ms. Helsinki upright: partials 7.52 → 7.51 and 7.39 → 7.32. Further off:
  attack 6.77 → 6.84 and 7.62 → 7.73 dB, early 8.37 → 8.42, its fitted
  treble's partials (4.82 → 4.94) and level (3.62 → 3.81), and single
  notes, all listed in the [grand's](Docs/validation/grand-panel-radiation-benchmark-2026-12-19.md)
  and the [upright's](Docs/validation/upright-panel-radiation-benchmark-2026-12-19.md)
  comparison.
- **Measured and left out.** The strings' own loss from the wire's physics,
  with the constants the string-model papers give: both recorded pianos
  ring longer than it allows (the grand's decay 3.98 → 4.82 dB/s off, the
  upright's 4.46 → 5.14). A higher floor for letting quiet partials go: 2
  to 7 % of the cost for a difference that fails the inaudibility grade
  on soft notes. Stiffer or flatter top hammers to give the top octave
  back its level: worse on the recorded partials, or no help.
- **Felt Nocturne**'s Live, Distant and Tube pairs come up a tenth (0.87 →
  0.96, 0.35 → 0.39, 0.87 → 0.96). The felted grand gains nothing from
  the panel and had fallen 0.4 dB under the level every preset is held
  to; it reads what it did.
- `KeyVoicing.h` is written again and `pascalScale` pinned to `.174806`,
  `.196101`, `.179595`, `.198759` and `.185402`. One check of
  `Keyra.PianoModel` is corrected with its reason beside it. Playing at 48
  kHz costs what it did within 2 %; at 44.1 kHz 2 to 5 % more.

### 3.6.0 — 2026-12-19 — a treble that drops as a piano's does

The scan of the physical model before the final release: six reviews of the
source, every key of the five pianos, both recorded pianos, the decay of
nine recorded pianos' notes and six calibrated reference pianos
([what was found, fixed and left](Docs/validation/final-release-scan-2026-12-19.md)).
Presets and sessions load as they were and the playing level is unchanged
(−9 VU). Everything below is measured; no listening verdict is recorded.

- **The soundboard has a panel between its ribs.** Through 3.5.2 the board
  kept its ribs' stiffness at every frequency, so a treble string met 1 450
  to 2 075 kg/s at the bridge and gave it its sound two to three times too
  slowly. Above 1.3 kHz, where half a bending wave fits between two ribs,
  the bridge now meets the bare panel (`ribHertz`, `panelImpedance`: 200
  kg/s, within the 170 to 215 of an 8 to 9 mm spruce panel with ribs 12.5
  cm apart; from the geometry, nothing fitted). A note from A5 up makes its first drop: over
  the first 120 ms the fundamentals of A5 to A6 fall 45 to 125 dB/s on the
  concert grand and 52 to 171 on the upright (3.5.2: 27 to 64 and 31 to 59;
  nine recorded pianos' medians 60 to 143), and the level a note stands at
  150 and 300 ms after its peak, 2 to 4 dB over those pianos' in 3.5.2, is
  within 1 dB of it on both.
- **What the panel takes, the board radiates.** Each partial pulls on the
  bridge by as much more as the panel takes it faster (`panelGain`), so
  the treble keeps its level beside the middle. The grands' calibration of
  what the bridge takes from C6 to F♯6 (3.1.0) is gone: the panel gives it
  from the board. Against the Salamander the grand's top octave, 4 to 7 dB
  loud note by note in 3.5.2, stands within 3.5 dB.
- **The upright.** Its 1.2 dB trim of the keys from F6 up is removed: it
  answered a top that stood high on the stiff board. Its unison spread
  grows by as much as the panel couples a unison's strings more strongly
  (`unisonSpread`), which keeps the beating it had: left in cents its top
  unisons locked and rang as one string. Its bass bridge's low fill, silent
  through 3.5.2 because no board mode fell inside its band, sounds.
- **The top keys' knock** belongs to the last four keys and is set on the
  Salamander's C8. From A6 to A7 it stood up to 10 dB over the recording in
  3.5.2 and stands within 3 dB at the soft and middle layers (F♯7 5 to 8
  under).
- **Against the recordings** (`Tools/benchmark_recordings.py`, 3.5.2 →
  3.6.0). Salamander grand, all 276 fitted-split notes: level 4.31 → 3.88
  dB, decay 4.12 → 3.94 dB/s, envelope 3.81 → 3.60, attack 7.10 → 6.94,
  noise 9.68 → 9.37; its treble: decay 6.23 → 5.18 dB/s, early 9.49 →
  8.52, level 4.01 → 2.89. Helsinki upright, the 21 notes outside the
  fitted split: decay 5.03 → 4.08 dB/s, envelope 5.03 → 4.86, level 2.66 →
  2.47. Further off: the partials on both pianos by 0.2 to 0.5 dB (the
  grand's 9.01 → 9.31, the upright's 7.35 → 7.52), tuning by 0.1 cent, the
  grand's middle in decay (3.69 → 3.91 dB/s) and sustain (7.71 → 7.95 dB),
  the upright's fitted treble in decay (5.08 → 5.36 dB/s), and single
  notes, all listed in the [grand's](Docs/validation/grand-final-release-scan-benchmark-2026-12-19.md)
  and the [upright's](Docs/validation/upright-final-release-scan-benchmark-2026-12-19.md)
  comparison.
- **Left as it is**: the grands' top unisons lock at the default Detune,
  the upright's treble is less even from key to key in its first half
  second, the upright's top octave stands about 2 dB low, and the strings'
  losses and the radiation above the crossover await a refit on the new
  board (Known gaps).
- `KeyVoicing.h` is written again and `pascalScale` pinned to `.183091`,
  `.198356`, `.181356`, `.201408` and `.187468`. `Tools/measure_decay_stages.py`
  is the measure of a note's two decay stages against recorded pianos.
  Eleven checks of `Keyra.PianoModel` measured something the faster treble
  moves; each fixture is corrected with its reason and both engines'
  figures beside it.

### 3.5.2 — 2026-12-18 — smoother breaks and cleaner mic calibration

- Smoothed the grand duplex onset over five semitones (`C5..E5`) so Studio
  Grand's `C5` release ring no longer jumps sharply above its neighbours.
- Raised short-scale plain break tension to at least `645 N` (targeting Baby
  Grand's `C#3` break without changing Concert, Parlor, Upright, or Studio
  strings) and smoothed wound-to-plain stray tuning, horizontal polarisation,
  and bass LF bypass transitions.
- Added frequency-local, phase-preserving cancellation-null conditioning
  (`calibrateMicNulls`) across all five microphones (`-10.5 dB` extreme Close
  floor, `-4.5 dB` auxiliary floor) plus symmetric L/R `SignBalance` on
  auxiliary diffuse HF rays, preserving `ClosePickup.h` and consistent
  `micLevel` anchors.
- Switched physical sympathetic/duplex bridge drive (`standardVoicing`) to
  smooth scale voicing (`trim`) rather than inverting `micClose`'s per-key
  radiation nulls (matching `KeyraLevels` calibration), eliminating `+12 dB`
  duplex release-ring spikes such as Studio Grand `C5`.
- Updated `External/ProtocodusDSP` to `f761693` (`SignBalance` and primed-path
  `ParaunitaryScatter` used by `harpScatter` and `DiffuseRoom`) and added
  boundary-continuity and attack-pull budget guards in `piano_model_tests.cpp`.
- Benchmarks remain neutral vs 3.5.1 (Salamander Grand `<= 0.05 dB`, Helsinki
  Upright `<= 0.06 dB`, zero regressions).

### 3.5.1 — 2026-12-17 — a denser hall

The concert hall answers a note with more separate echoes in its first
moments. Two of the delays that spread the sound on its way into the hall used
to add up to a third, so their echoes landed on top of each other; they no
longer do. The owner chose the new hall by ear. It is heard where the Live and
Distant microphones are up, and hardly at all on the close ones. Presets and
sessions keep their settings, and the hall costs no more to play.

It also carries a change that reached `main` after 3.5.0 without a version:
the cloud of open strings that answers under the sustain pedal now spreads its
echoes through a lossless network of short delays, with its decay time kept.
See the [measurements and recording comparisons](Docs/validation/hall-diffuser-2026-12-16.md).

### 3.5.0 — 2026-12-16 — every key in tune and in line with its neighbours

Each key of the five pianos is now tuned and voiced by how it sounds rather
than by its first partial, which in the bass is the quietest. The furthest key
from its neighbours in pitch stands about 2 cents off instead of 4. The keys
that sounded dull or hollow beside the rest (the Parlor Grand's B2 and E3, the
Baby Grand's C♯3, the Concert Grand's C♯4) come back into line, the furthest
from an octave under its neighbours' brightness to half of one, and overall
the pianos run about as evenly from key to key as a recorded grand. Typical
playing keeps its level.
Presets and sessions keep their settings and may sound slightly different.
See the [sweep of all 440 keys and the recording comparisons](Docs/validation/key-regulation-2026-12-16.md).

### 3.4.4 — 2026-12-12 — stereo balance and consistent treble

Close microphones give a steadier image on quiet notes across the five
pianos. The deepest grand notes settle sooner after release, and changing
sample rate keeps the treble closer to its original level. Studio Grand
F♯6 responds more evenly to the hardest blows. Fast overlapping strikes
follow the order the hammers leave the strings. Earlier presets keep their
settings and play through the revised model. See the [calibration and
tests](Docs/validation/pickup-2026-12-12.md).

### 3.4.3 — 2026-12-12 — short releases and pedal catches, a preview

Short notes keep more of their upper partials as the damper seats.
When sustain or sostenuto catches a note, the speed of the earlier
key release no longer changes the later pedal release. The Close pair
picks up less opposing sound from the top of the treble bridge. This
reduces several left-right jumps and narrows the image on some high
notes. Existing presets and velocity mapping carry over. The new
response applies to saved sessions too.
See [damper and microphone measurements](Docs/validation/dampers-2026-12-12.md).

### 3.4.2 — 2026-12-12 — more varied fortissimo repeats

On rapid loud repeats, the hammer can meet firmer or softer felt and
transfer slightly different weight to the strings. The first strike,
MIDI timing, velocity endpoints and saved settings stay the same.
The Baby Grand factory preset uses more Close, less XY and a narrower
stereo image to reduce cancellation around A5 in mono.
See the [listening choice and repeat tests](Docs/validation/fortissimo-2026-12-12.md).

### 3.4.1 — 2026-12-12 — damper release and close microphones

Short, hard repeats retain more of their upper partials as the damper
seats. Several notes that lost much of their level in mono now come
through more clearly. The five pianos keep 3.4.0's touch and action.
Existing patches keep their settings and may sound different. See the
[keyboard sweep and recording comparisons](Docs/validation/keyboard-2026-12-12.md).

### 3.4.0 — 2026-12-12 — repeated notes

Rapid repeats respond to how long the key has been up and how far the
previous blow compressed the felt. A grand can repeat with less key lift
than the upright. Hard repeats have more variation in attack colour,
with the same player touch as 3.3.3. MIDI 1 and 127
still reach the ends of the velocity range. Existing presets keep their
settings. Passages with rapid repeats can sound different. See the
[comparison and range checks](Docs/validation/repeated-notes-2026-12-12.md).

### 3.3.3 — 2026-12-12 — an uneven touch that gives way smoothly at the ends

- **Smooth, not a hard edge.** 3.3.2's uneven touch kept its full spread until a blow neared the softest or hardest one, then narrowed abruptly to the room left. It now gives way smoothly toward both ends, the way a player's effort saturates (`model::touchDb`: the widest move times the tanh of each end's room over it): at the default Dynamics 97 % of the spread at velocity 16, 80 % at 64, less and less above, and none at 1 and 127, which still land exactly. It still never clips and moves a blow as far up as down, so every velocity keeps its level on average (`Keyra.Engine`, all five pianos at velocities 40 to 127). Mid-high velocities scatter a little less than in 3.3.2.
- **Output re-pinned.** Typical playing moved 0.1 to 0.4 dB; `pascalScale` is re-pinned and every piano's default sound is at −9 VU.
- **Reopening older sessions.** The plug-in now saves a value for every control after importing a 1.x session. Older builds could leave new controls blank, causing the next load to discard the whole preset. Keyra can also recover those earlier saves when the original controls and the order of the added fields identify the old import. For early builds with a Strings blend, Keyra now picks the upright or the concert grand according to which piano supplied most of the strings. These are still approximations of the retired measured pianos.

### 3.3.2 — 2026-12-12 — an uneven touch that keeps every velocity's level

- **One rule for the whole range.** 3.3.1 narrowed a player's uneven touch near the top so that velocities 120 to 127 no longer land soft; the same clip stood at the bottom, where the softest velocities could only ever land louder, and at low Dynamics, where the whole keyboard spans only 12 to 25 dB of hammer speed and the touch was clipped at both ends well inside the range. Each strike's move now narrows to the room left between its blow and the softest and hardest blows, the same both ways, at every velocity and Dynamics (`model::touchDb`): nothing is clipped, every velocity keeps its level on average, and 1 and 127 land exactly. At the default Dynamics the full spread holds from velocity 6 to 68; only velocities 1 to 5 change against 3.3.1.
- **Held by tests.** `Keyra.Engine` checks every MIDI velocity at five Dynamics (the move never leaves the range and is as far up as down) and, through the engine on all five pianos at velocities 40, 100, 120, 126 and 127, that sixteen uneven strikes average within 0.6 dB of a steady one and none lands over the hardest blow. On 3.3.0 every piano failed it, 1.3 to 1.5 dB soft on average and 127 spread over 5 dB. Levels stand where 3.3.1 put them (−9 VU).

### 3.3.1 — 2026-12-11 — velocity 127 is always the hardest blow

- **The hardest strike no longer lands soft at random.** Each strike's level moves by a player's uneven touch (spread 2.17 dB), but at the top of the range that draw was clipped at the hardest blow, so it could only ever land softer: on about half the strikes at velocity 127 a note sounded like velocity 100 to 120, 1 to 7 dB under the one before (the baby grand's C5 at 127 landed anywhere from 0 to 6.8 dB under its hardest blow). The spread now narrows near the top so that its widest draw still fits under the hardest blow: velocity 127 always lands it (ten C5s within 0.1 dB, `Keyra.Engine`), every velocity keeps its intended level on average, and from velocity 68 down the spread is as before. Above it the variation is smaller, to none at 127.
- **Output re-pinned.** Without the clipping, typical playing stands 0.1 to 1.1 dB louder on the meter, so `pascalScale` is re-pinned and every piano's default sound is back at −9 VU (`KeyraLevels --check`). Steady measurement strikes are unchanged, so the recording benchmarks, which take each render's level out, read as for 3.3.0.

### 3.3.0 — 2026-12-11 — the softest blows voiced, preparations over the whole pot, mixes with their room

A second pass before release over every key of the five pianos at seventeen velocities (7,480 single notes through the default sound on 3.2.0 and again on this version), each key's level read against the even line through its neighbours. One thing was wrong there, at the soft end; nothing in the default sound moves from velocity 64 up. The two preparations and the five pairs' fit in a mix were measured after it, key by key, and each had one thing to mend.

- **Soft notes are as even as loud ones.** Each key's strings pull on the board by what brings the key onto an even scale through the microphones that are up, and that pull was measured at half velocity alone. A slow hammer leaves little but the fundamental, which the board and each pair answer in their own way, so the scale was less even the softer it was played: from velocity 56 up a key stood 0.4 to 0.7 dB (rms) from the line through its neighbours, at velocity 16 and under 1.1 to 1.5 dB, and single keys 3.5 to 5.6 dB off (the parlor grand's G3, the baby grand's F♯4, the concert grand's B3), which 3.2.0 measured and left. `KeyVoicing.h` now holds what every pair, and every two together, hear of each key's softest blow as well (`keySoft`), and a key's pull goes over from the one to the other as its hammer slows, along the logarithm of the hammer's speed. At velocities 1 to 16 the keys now stand 0.4 to 0.6 dB (rms) from their neighbours on the five pianos (1.1 to 1.5), and the furthest key 1.3 to 1.9 dB on the grands and 2.1 on the upright (3.5 to 5.6). It is a change of single keys against their neighbours: no velocity's mean level over the keys moves by more than 0.02 dB, a single key by up to 6.3 dB at velocity 1 and 1.0 at velocity 56, and every key still grows louder with every velocity. A session that plays softly hears single keys a few dB louder or quieter than in 3.2.0.
- **Every pair and every mix.** The softest blows are evened for each microphone pair alone and for the mix that is set, as the voiced blows are, since each pair hears a different pattern (a pair's softest blows follow the close pair's with a correlation of 0.3 to 0.7). `KeyraLevels --check` now holds the softest blows of every key to an even scale too: within 1.6 dB for every pair alone and 2.0 dB for the three mixes it plays (3 to 9 dB off without the table), but for one key, the Studio Grand's G♯5 through all five pairs at 2.6 dB; its limit is 3 dB.
- **Against 3.2.0 on the recordings** (`Tools/benchmark_recordings.py`, train and dev, the Salamander grand): the means stand where they stood (partial levels 9.08 and 9.11 dB, attack 7.18 and 7.00, sustain 9.18 and 8.45, level 4.25 → 4.26 and 4.41 → 4.44). Worse: A1's rise time by 1.4 ms and C3's level by 0.5 dB. The Helsinki upright, 158 notes, stands where it stood too (partial levels 7.45 and 7.19 dB, attack 6.92 → 6.91 and 7.71 → 7.72, sustain 9.62 → 9.61 and 9.33 → 9.32, level 3.53 and 2.81 → 2.83), its rise time 0.14 ms nearer on train. Worse there: D3's and C2's noise by 0.9 and 0.5 dB, A♯3's and C3's level by 0.6 and 0.5 dB. Every regression is in [the grand's report](Docs/validation/grand-soft-voicing-benchmark-2026-12-11.md) and [the upright's](Docs/validation/upright-soft-voicing-benchmark-2026-12-11.md). Both play the unprepared default sound, which the preparations' and the mixes' changes leave bit for bit as it was.
- **Bolt comes on over the whole of Amount.** The bolt's mass grew in proportion to Amount, so a twentieth of the pot had already moved the concert grand's spectrum 11.8 dB (rms over semitone bands against the unprepared note, the median of 30 keys at velocity 80) of the 15.9 dB the whole pot moves it, and had lowered the bolted strings' partials by 52 cents. The mass now grows by equal ratios, over three decades from the lightest bolt an active preparation has had since 3.0.5 to the same heaviest: 1.9 dB and 2 cents at a twentieth, 2.6 dB and 5 cents at a quarter, 7.3 dB and 32 cents at half, 14.5 dB and 168 cents at three quarters, 15.9 dB and 661 cents at the end, and alike on the upright (2.7, 7.6, 15.6 and 16.6 dB from a quarter on). The rattle is as it was. `Prepared Bolt` stands at 93 % for the mass it had at 65 % (1.1 against 1.2 times the string's), within 0.2 dB of its level; a session saved with Bolt under 100 % has a lighter bolt at the same Amount.
- **Plucked goes from the blow to the pluck over the whole of Amount.** 3.2.0 crossed the hammer over to the plectrum in the first half of the pot and only pulled harder over the second. Its mute took the blow first, so the note fell 8 to 12 dB by a sixth of the pot (single keys 18.8 dB), and at the end stood 8 dB over the unprepared note at velocity 80 and 16 dB at velocity 40. The blow now gives way to the pluck at equal power from one end to the other, and the mute comes on with Amount's sixth power. At a quarter, half, three quarters and the whole of the pot a register's median stands within 3.2 dB of the unprepared note at velocities 80 and 120 on the concert grand and within 4.2 dB on the upright; a whole pluck stands 1 to 7 dB over a soft blow at velocity 40, since a plectrum's pull now follows the speed the hammer would have had (from velocity 40 to 80 a pluck grew 5.6 dB where a blow grows 12.5). Four things had to change with it. The hammer keeps its own point on the string: through the shape the blow shared with the pluck a treble hammer found the string four times as yielding and the note fell 8 dB at half Amount. Each force keeps its strength through the shared shape. The plectrum leaves a unison's strings within a twelfth of their period, where a fixed 0.4 ms either way set neighbouring treble keys 4 to 7 dB apart. And the blow's felt noise goes over to the plectrum's tick with Amount, so the pot's last step is no jump. `Plucked Grand` is the whole pluck at 100 % (75 % before), its three pairs raised by 2.9 dB (−9.5 VU); a session saved with Plucked under 100 % plays a mix of blow and pluck where it played a pluck from 50 % on.
- **A mix with its room.** How the five pairs fit was measured on every key of the five pianos (velocity 64, each pair's own output). No pair repeats another: two pairs' outputs follow each other with a correlation of −0.18 to +0.36, all arrive within 2 ms, and under 150 Hz their partials add (phase cosine +0.18 to +0.87 in every combination on every piano), so the bass of a mix is that of its pairs together (all five: 5.9 dB over their powers at 57 Hz). Each has its own image and room: left and right follow each other by 0.4 to 0.7 on Close, 0.6 to 0.8 on XY, 0.3 to 0.5 on Live, 0.1 to 0.3 on Distant, and Tube is one capsule; a released note leaves a tail 50 to 56 dB under the note on Close and Tube, 44 to 47 on Live, 38 to 42 on Distant. Above 500 Hz two pairs' partials are unrelated, and on single treble keys of one strong partial they cancel, by 5 to 17 dB on the worst key of two pairs at unity, as spaced microphones do. The mix's voicing has always brought such a key back to its neighbours' level, and brought the room, which is not cancelled, up with it: with all five pairs up the Studio Grand's F♯6 stood 10.0 dB over its neighbours (the other four pianos' furthest keys 2.8 to 3.7 dB from theirs). The voicing now counts the room the mix hears (`roomOfDistant`): that key stands 2.8 dB over, and the Studio Grand's keys 1.27 dB (rms) from their neighbours with all five up, from 1.66; the other four pianos stand where they stood (0.96 to 1.17 dB, from 0.96 to 1.16). A pair alone, any mix without the room and the default sound are bit for bit as before. No microphone model changed.
- **Levels.** `KeyVoicing.h` written again; `pascalScale` stands (every piano's default sound reads −9.00 VU within 0.01 dB), every preset within 1.5 dB of it and every key within 1.8 dB of the even scale in every pair at half velocity (`KeyraLevels --check`).
- **Left as it is, having been measured.** Some fifteen of the 440 keys' unisons, most above C5, die through a beat 20 to 29 dB deep; by register the model's median beat is the recorded grand's, and two rules that would have flattened the deepest were dropped (Known gaps). Live and Distant alone stand 1.1 to 1.8 dB (rms) from key to key with their room, as in 3.2.0: a room answers single keys ten times apart in power, as rooms do. Between a quarter and three quarters of Plucked's Amount the blow and the pluck are about equally strong and add as waves, so single keys stand up to 6 dB under and 6 dB over their blow there at velocities 80 and 120 (Known gaps).

### 3.2.0 — 2026-12-11 — the soft end of every key, and the top keys' knock

A pass over every key of the five pianos at seventeen velocities (7,480 single notes through the default sound, then every key through each microphone pair alone), read beside the Salamander grand's and the Helsinki upright's layers. Three things were wrong, all at the edges of the keyboard and of the dynamics. From velocity 56 up no key's level moves by more than 1.5 dB against its velocity 64; at velocity 64 the keys from C7 up are 1.1 to 1.6 dB louder than in 3.1.0 (A7 2.3), at velocity 127 every key is within 0.9 dB.

- **The softest blows sound.** At the default Dynamics velocity 1 was a blow of 0.009 m/s and velocity 8 one of 0.05: on the strings 82 and 55 dB under velocity 64, under the action's own noise, where a hammer needs 0.2 m/s only to rise the last 2 mm from the let-off. The softest blow is now 0.2 m/s on the grands' bass and 0.28 on the upright's, and rises up the treble to 0.95 m/s at the top, where the felt's contact outlasts the string's period and the same speed leaves 20 dB less (C6's fundamental fell 4 to 5 dB for each dB of hammer speed under 0.8 m/s, A2's 1.1). It is set on the model's own keys: velocity 1 stands 21 to 22 dB under velocity 64 from A0 to B5 and 20 to 24 from C6 up on every piano (medians; single keys 18 to 28), where it stood 44 to 51 and 34 to 37. The Salamander's softest layer, whose fundamental lies 7 to 20 dB under its eighth's on every key measured from A1 to C8, stood 19 dB from the model's level and stands 7; the Helsinki upright's stood 19 and stands 3.5. A session that plays velocities under about 48 is louder there, by 3 dB at velocity 24 from A0 to B5 and 8 to 9 from C6 up.
- **The catch after a soft blow.** A grand's hammer falls from its string under gravity as well as by its rebound, so the thump of the catch comes some 60 ms after a blow that barely rebounds; it came up to 1.25 s after, as a knock of its own. The upright's is as it was.
- **The top keys' knock is not voiced.** The wood under a blow from A5 up was scaled by its key's voicing pull, which evens what the strings give the microphones: A7, whose strings lie in a null of the close pair, played its knock 18 to 26 dB over the Salamander's against its fundamental, and single notes from A7 to C8 reached the output's ceiling at velocity 127 where every other key peaks 3 dB and more under it. The knock now answers the blow alone, as How it works says, and the top keys' share is set on the recorded C8 (its first 20 ms within 2 dB of the recording's at three layers, 7 dB over at the loudest, and A7's 4 to 14 dB over, where 3.1.0 stood 6 to 13 and 18 to 26 dB over). At velocity 127 those keys peak 4 to 9 dB lower on the concert grand and 1 to 5 on the other grands.
- **Also in this version**, on `main` since 3.1.0 without a number (`95edaee`): the close pair holds a board mode's left and right within 3.2 dB from 400 to 1350 Hz, the upright's close pair takes the grands' compact high band, the wider dynamics above a Dynamics of 0.5 keep a third of their width at the top of the treble, where they had none, and the capo wood follows the board's size.
- **Against 3.1.0 on the recordings** (`Tools/benchmark_recordings.py`, train and dev): the grand's partial levels 9.95 → 9.08 and 9.46 → 9.10 dB, attack 7.81 → 7.19 and 7.29 → 7.00, sustain 9.76 → 9.18 and 8.68 → 8.45, level 5.28 → 4.25 and 4.76 → 4.41; the upright's partials 8.32 → 7.45 and 8.18 → 7.19, attack 7.81 → 6.92 and 8.77 → 7.71, level 6.05 → 3.53 and 5.40 → 2.81. Worse: C8's partials, early level and sustain by 0.9 to 1.5 dB with the smaller knock, the level of A5, C7, D♯7 and A7 by 1.0 to 2.9 dB (their soft layers now stand as far over the recorded top octave as their loud ones did), the dev treble's decay by 0.2 dB/s, and the rise time of five bass and tenor notes by 3 to 7 ms; on the upright F♯5's noise and early level by 1.5 to 1.8 dB and three notes' rise time. Every regression is in [the grand's](Docs/validation/grand-softest-blow-benchmark-2026-12-11.md) and [the upright's](Docs/validation/upright-softest-blow-benchmark-2026-12-11.md) reports.
- **Levels.** `KeyVoicing.h` written again and `pascalScale` re-pinned: every piano's default sound reads −9.00 VU, every preset within 1.5 dB of it and every key within 1.8 dB of the even scale in every pair (`KeyraLevels --check`).
- **Left as it is, having been measured.** Neighbouring keys' left and right balance through the close pair steps by 3.5 to 4.3 dB on average, as the Salamander's does (4.5); the concert grand's C♯4, whose second decay sets in 20 dB down, is read as a string meeting a board mode, as single keys of a piano do, and not as a fault.

### 3.1.0 — 2026-12-10 — the review of what followed 3.0.7: a treble nearer the recorded grand, and a harp that follows the dampers

3.0.7 was followed on `main` by fourteen audible commits without a version: the open-harp cloud under the pedal, the two-layer felt, the tenor's focus, the grand treble from C6 up, the wider dynamics at a default Dynamics of 0.75, the Concert Grand's contour and Close image. 3.1.0 is that work after a review in three rounds, each patch kept only where a measurement holds it up.

- **The harp cloud follows the dampers.** The pedal-gated cloud of open strings had a pedal curve of its own: it opened before any damper left its string and ignored Felt Mute (with every control at its maximum, the pedal held and the strings muted, it still stood at −54 dBFS 4.3 s after the keys' release, which failed `Keyra.ParameterMatrix`). It now takes the open strings' own damper law on the smoothed pedal. Sympathetic feeds it; turned to 0 under a held pedal, what rings is left to the dampers, so the turn is no step (42 dB under the chord's own).
- **The grand treble, patch by patch against the Salamander.** Each register patch added since 3.0.7 was switched off in turn and scored on the recordings. Removed: the string-loss and sideways-share bumps about E5 and G6, and the grands' own top-octave terms of felt stiffness and fortissimo rise, which did nothing. Trimmed: the square-law string loss now ends at A6 (held through E7 it took A6's and C7's second partials 10 and 15 dB under the recorded ones), and the bridge's prompt factor is one curve from C6 to F#6, gone by C7. Kept, as each helps on its own keys: the tenor's focus, the C6 to A6 aftersound, the undamped strings' loss and the treble wood.
- **Against 3.0.7's successor at the same Room and Width** (`Tools/benchmark_recordings.py`, 276 train and 156 dev notes): partial levels 10.45 → 9.87 and 10.06 → 9.46 dB, late decay 4.62 → 4.29 and 4.45 → 3.98 dB/s, the rest within 0.1 dB but the dev sustain (8.90 → 8.65). From C6 to C8: partials 9.11 → 7.19 and 8.24 → 6.13 dB, decay 7.63 → 6.59 and 7.26 → 5.75 dB/s, sustain 13.21 → 12.76 and 11.56 → 10.81 dB. The middle's sustain on the train notes is 0.2 dB further off (8.31 → 8.53). The upright's strings and hammers are as they were.
- **Fixes.** The contact solver's Newton step weighted one term twice (no measurable change: it converged either way). The cloud's sleep is counted at the chunk boundary, so the host's block size does not decide it. Felt Nocturne's Close and XY levels were above the plug-in's range (1.16; the plug-in played 1.0, the demo renderer 1.16): they are 1.0 now, the other pairs as they were. A fresh instance's Room and Width are program 0's (0.5 and 0.82), checked at compile time with every preset's ranges.
- **Tidying.** The body checks inside the board's design are `Design` table fields; five fields nothing read, the unused `bodyVoicing` filters and the upright's unused felt hump are gone.
- **Levels.** `KeyVoicing.h` written again and `pascalScale` re-pinned: every piano's default sound reads −9.00 VU and every preset within 1.4 dB of it (`KeyraLevels --check`).
- **CI.** `Keyra.PluginProcessor` segfaulted on Linux (the editor test had no display) and failed on macOS (Felt Nocturne). The Linux plug-in tests run under xvfb.

### 3.0.7 — 2026-12-09 — Dry mechanics-only stereo out and soundboard resonator audio input

- **Dry mechanics-only stereo output (`PianoModel.h/.cpp`, `KeyraEngine.h/.cpp`, `PluginProcessor.cpp`):** added an optional, control-free `"Mechanics"` stereo auxiliary output carrying the dry Close-mic action/keybed/damper/shank/felt mechanics at maximum unclipped level with a transparent safety soft-limiter above `0.90`, sample-aligned with `Piano` and independent of the `Mechanics` knob and factory presets (zero CPU and zero impact on main/mic buses when disabled).
- **Soundboard / sympathetic resonator stereo input (`PianoModel.h/.cpp`, `KeyraEngine.h/.cpp`, `PluginProcessor.cpp`):** added a control-free `"Resonator In"` stereo input bus (sidechain) that DC-blocks, sanitizes, and softly limits external audio, shades it by `Lid`, and couples it directly into the 16-point bridge (`bridged`) and FEM soundboard (`struck`), waking the piano smoothly when audio arrives and exciting held/pedaled sympathetic strings, duplex scales, board body resonance, mics, and room with zero overhead when silent or disconnected.

### 3.0.6 — 2026-12-09 — Top-octave physical realism, full-keyboard velocity & tuning calibration

- **Top-octave hammer, board radiation, and felt-impact physics (`PianoModel.cpp`):** tapered top-octave `hammerMass` smoothly above C6 toward `1.22–1.36 g/string` at C8, removed the G#7–C8 turn-off on `trebleExpDelta` and extended smooth treble felt-exponent tapering through C8 on both grands and upright, raised the soundboard HF radiation LP (`hpCoeffs[2]`) from `5.6 kHz` to `8.0 kHz`, raised the design partial ceiling from `15.0 kHz` to `19.5 kHz`, moderated top-octave `k.loss1`/`k.loss3` over-damping, smoothly crossfaded `FeltBurst` across `F#5..D#6` with parallel bands reaching `5.0–6.8 kHz` (eliminating the hard MIDI 81 boolean flip), gently tapered C7–C8 `capoArm`, tapered Upright `hammerTau` above C5 toward `~16 µs` (eliminating `8–16 kHz` glare and restoring velocity brightness opening), and gave Upright a realistic `10–18 ms` backcheck catch with `caseArm = 0.24` (eliminating instant treble thump).
- **Consistent velocity response across all 88 keys (`PianoModel.cpp`):** calibrated `hammerSpeed` (`softest = 0.04`, `dynamicsPower(0.5) = 1.12`, smooth `u^4` high-velocity flare replacing `u^8`) with smooth upper-register contact-time velocity compensation (`hiReg`) so bass, mid, and top C7–C8 share a balanced `~20–24 dB` `pp→ff` dynamic range with even intermediate steps and no C8 `pp` collapse.
- **Tuning, bass mode-0 stability, unison beating, and key-to-key smoothness (`PianoModel.cpp`, `KeyVoicing.h`, `KeyraEngine.cpp`):** blended Railsback treble octaves smoothly from `4:2` toward `2:1` above `A5/C6` (landing Grands near `+16/+27/+35/+44 ¢` at `C7/F#7/A7/C8` and Upright near `+13/+21/+33 ¢` at `C7/F#7/C8`), capped board resistive admittance uniformly at `1.8 × unit` across all bodies (eliminating Studio F#1 `+13 ¢` and Parlor A1 `+23 ¢` mode-0 pitch pulls), soft-bounded extreme random unison detune outliers with symmetric-null breaking and non-inverting bass/upper horizontal excitation, replaced piecewise-linear `scaleTrimDb` corners and hard `bridgeSnapFrom = 68` snapping with C1 cosine transitions, regenerated `Source/DSP/KeyVoicing.h`, and re-pinned `pascalScale` so all five bodies hit `−9.00 VU` and all 15 presets pass `KeyraLevels --check`.

### 3.0.5 — 2026-12-08 — Restrained mechanics propagation into room reverb & nonzero prepared-mode floor

- **Mechanics room routing (`PianoModel.cpp`):** removed `ActionBurst`'s direct `cased` room-tank bypass and attenuated `ActionBurst`/`DamperWoosh` near-field mechanical air sent to `roomOut` (`actionRoomAirScale = 0.15`, `-16.5 dB`) via `roomAirRing`, while keeping struck hammer-on-string impact (`ShankVoice`/`FeltBurst`) and all direct microphone pickup unchanged; pedal and key mechanics reverb tails on room mics drop cleanly below note tails without affecting dry action balance, and `Plucked Grand` preset mic levels were trimmed `0.8×` to center it at `−9 VU`.
- **Nonzero prepared-mode floor (`PianoModel.h`, `PianoModel.cpp`, `PluginEditor.cpp`):** active prepared piano modes (`Bolt`, `Plucked`) now floor `prepAmount` via `effectivePrepAmount()` at `minimumPrepAmount = 0.001` (`0.1%`..`100%`), linearize `Bolt` coupling mass `mu` from `0` (`1.8 * eff`), and blend `Plucked` continuously from subtle hammer+plectrum hybrid (`0.1%..<50%`) to pure plectrum (`50%..100%`), with `0.1%..100%` editor readout while keeping `Preparation::none` dry bit-exact and host/session parameter range `0..1` unchanged.
- **Per-microphone mechanics pickup (`PianoModel.cpp`):** routed mechanical rim excitation through a shared 2-channel `mechBoard` pass and combined it with airborne `airRing` pickups via `micMechSpec` (`rimGain`, `airGain`, and 1-pole air-absorption/occlusion LPFs `mechLpAlpha`) across `Close`, `XY`, `Live`, `Distant`, and `Tube` for both Grand (`Close` brightest/closest through `Tube`/`XY`/`Live` to dark/recessed `Distant`) and Upright (loudest/brightest on player-side `Live` and open-top `Tube`, warmer behind-the-board `Close`/`XY` and far `Distant`).

### 3.0.4 — 2026-12-08 — Shared `ProtocodusDSP` `OnePole`, `DcBlocker`, `SettlingGlide`, and `Random` (`v0.26.0`)

- **Shared `ProtocodusDSP` (`v0.26.0`):** migrated the harmonic bloom TPT filters (`PianoModel.cpp`) onto double-precision `filters::OnePole`, the 10 Hz output DC blocker (`KeyraEngine.cpp`) onto Nyquist-normalized `filters::DcBlocker`, the stereo width/gain smoothers onto `control::SettlingGlide`, and strike/action random streams onto `math::Random` (`Uniform()` preserving the 4-uniform sum strike spread distribution and `Bipolar()` action noise); regenerated `Source/DSP/KeyVoicing.h`, re-pinned `pascalScale` so all five bodies sit at `−9.00 VU` (`KeyraLevels --check`), and verified all `Keyra` CTest suites pass.

### 3.0.3 — 2026-12-07 — True-peak output stage (`OutputStage<2>`)

- **Output stage (`ForteOutput.h`, `ProtocodusDSP` `v0.25.0`):** replaced the custom 2-block crest guard with `ProtocodusDSP::OutputStage<2>` configured with the shifted `kVuGuard` compressor (`+20 log10(2)` dB threshold at unity gain) and `kTruePeakLimiter` (30 ms hold, 60 ms release, 4× true-peak detector at `−1.5 dBFS`). Total output look-ahead latency drops from `2.5 ms` (`120` samples at `48 kHz`) to `2.0 ms` (`96` samples at `48 kHz`, `88` at `44.1 kHz`), and forte peaks above `−1.5 dBFS` sound tighter/slightly more restrained due to `kTruePeakLimiter`'s hold/release and true-peak limiting rather than the previous per-block crest curve.

### 3.0.2 — 2026-12-07 — shared `ProtocodusDSP` math, complex, SIMD, and biquad migration

- **Shared `ProtocodusDSP` (`v0.24.0`):** migrated `Source/DSP/` math, complex, SIMD (`Four`/`Two` backed by `Float4`/`Double2`), and biquad design/`BiquadCascade2` filtering onto `ProtocodusDSP`; output differs from `3.0.1` by ULP rounding only (`< 0.006 dB` RMS across all eight demos, with `KeyraLevels --check` passing).

### 3.0.1 — 2026-12-07 — shared concert hall & microphones, editor controls, hardening, and SIMD performance

Completes the 3.0.x line ahead of release:

- **Editor controls & multi-bus recall:** wired the 8 historical temperaments (`Temperament`) and Prepared Piano (`Off`, `Bolt`, `Plucked`, `Prep amount`, `Prep position`, `Prep` view, `34` saved parameters) into the JUCE plug-in/UI; fixed A4 tuning sync, preset change gestures, theme/paint caching, bypass entry reset/silence sync, live mid-note state restore, and per-bus runtime channel bounds checks.
- **Shared `ProtocodusDSP` acoustics & output stage:** integrated the 32-line golden-ratio `ConcertHall` reverberator (`0.34–2.33 s` RT60, 13 early reflections, dual decay + sub-bass clarity shelves), shared `Microphone` models, and `ForteOutput` output stage across all five pianos.
- **DSP stability & SIMD optimization:** hardened tail decay, look-ahead sleep draining, unilateral Newton hammer contact, bolt coupling stability, NaN/stem guards, and O(1) key sync; delivered portable and ARM64/NEON SIMD optimizations across coupled unison strings, sympathetic string banks, longitudinal modes, harmonic bloom, 2D ribbed FEM `boardPressure`, and shared multi-mic radiation/early-reflection paths.

### 3.0.0 — 2026-12-05 — treble composure, expressive releases, and pedal realism

Refines high-frequency radiation, treble dynamic balance, key release realism, and continuous sustain/una corda pedal behavior across all five pianos, confirmed by ear against the prior 3.0.0 baseline (`A`) and a commercial physical-modeling reference (`P`):

- **Radiation, bloom, and bass balance:** switched the bridge-radiation high roll-off to a critically damped two-pole lowpass (`5600 Hz`, `Q = 0.54`) with Soundboard-scaled diffuse HF weighting, lowered the grand odd-order harmonic bloom focus to `1800 Hz` (`gain = 0.50`), velocity-scaled below-C6 `FeltBurst` high-band energy (`0.30–0.80`), and trimmed bass `lfBypassGain` from `0.30` to `0.18`.
- **Treble composure & keybed mass:** smoothed the `C5–E7` treble velocity floor lift and `F#5–E7` top-rise taper, and tapered keybed rim impulse mass up the compass (`1.0x` at `A0` to `0.55x` at `C8`).
- **Release velocity & string-coupled damper brush:** added `Engine::noteOff(note, releaseVelocity01, channel)` (keeping `noteOff(note, channel)` backward-compatible), wired MIDI Note-Off velocity in the plug-in and `keyra_render`, modulated damper seating speed (`0.55x–1.45x`), expanded `actionSlots` (`16 -> 24`), and added a live-string-energy-coupled felt-on-string contact brush (`650–2200 Hz`) on damped releases.
- **Pedal nuance:** scaled continuous sustain pedal end-stop mechanics by ramp speed (`0.55x–1.30x`), added chord-string-energy coupling to upward pedal release `woosh`, and extended grand `una corda` felt relaxation time by `+22%` on ungrooved edge felt.
- **Temperaments, prepared piano, & 15-preset bank:** added 8 historical temperaments (`temperament`) and Prepared Piano (`Off`, `Bolt`, `Plucked`) with two factory presets (`Prepared Bolt`, `Plucked Grand`, 15 total), retired the unused `Source/DSP/Measured*.h` headers, regenerated `Source/DSP/KeyVoicing.h`, re-pinned `pascalScale` (`-9.00 VU` exact on all five bodies), and verified `KeyraLevels --check` and `KeyraDSPCxx17`.

### 2.29.1 — 2026-12-01 — a gentler grand treble

The grand's hammer felt forgets its compression sooner: 90 microseconds at
middle C instead of 260, and less up the scale. Held as long as 2.28.0
held it, the felt was still pushing when the hammer left the strings, and
the treble's attack stood 9.5 dB over the Salamander recordings from 4 to
8 kHz and 13.5 dB from 8 to 16 kHz on C4 to F#6; it now stands 2.0 and
1.3 dB over. The felt's hard core sits deeper from middle C up (1.0 mm,
0.68 before) so loud blows reach it later. On the Salamander notes the
grand's partial levels, attack, early decay and noise all come closer than
in 2.28.0 or 2.29.0 (partials 6.91 and 6.69 dB off on the train and dev
notes, 2.29.0 6.88 and 6.81). The upright keeps 2.29.0's felt, which the
Helsinki recordings favour on every score. Against 2.27.0 the top octave
is still brighter on medium-loud blows (README, Known gaps).
The hammers' and the action's noises now keep their level at every sample
rate (at 192 kHz they had fallen about 5 dB), and the near-field air path
no longer replays a stale fragment when it wakes.

### 2.29.0 — 2026-11-30 — 2D ribbed FEM soundboards, 4× Verlet contact & near-field air projection, and unified physical action mechanics

Three foundational physical-modeling architecture upgrades across all five pianos (zero per-note fitting), verified against CTest (`13/13`) and the Salamander, Helsinki 1967 Upright, and Yamaha C3 benchmarks:

- **2D ribbed FEM soundboards & 16-point split bridge:** replaced the smeared rectangular plate with a 2D tapered, ribbed, wing-shaped Kirchhoff finite-element modal solver (`Tools/solve_ribbed_boards.py` -> `Source/DSP/RibbedBoardData.h`), coupled through a 16-point split bridge (`0–11` treble, `12–15` cantilevered bass) and a 4-zone × 4-line Hadamard FDN above ~`2.6 kHz`. Removed the 3-pass modal flattener and above-`160 Hz` stereo phase collapse, keeping a smooth `±2.5 dB` wood-formant guard and `±4.5 dB` L/R diffraction bound (`Studio` vs `Parlor` `−20.36 vs −22.12 dB`; `Upright` dev `partial_db 7.36 -> 6.37`; `Studio` dev `partial_db 7.51 -> 6.84`; `Grand` dev `partial_db 6.88 -> 6.81`).
- **4× Velocity-Verlet hammer contact & unified spatial air path:** upgraded the Stulov felt + Sherman-Morrison contact solver to 4× substeps (`≤55 kHz`, 2× `<110 kHz`, 1× above) with bridge coupling and damper state inside `Contact`, added a 16-slot action pool + per-key flexural hammer-shank (`220–520 Hz`, `1.05–2.1 kHz`) and deterministic felt-on-wire impact noise bursts (`1.2–8.5 kHz`), extended capillary/capo lean across all 88 keys with a `~2 kHz` agraffe low-pass below key `60`, and projected local air/transient sources through a unified 3D `airDirect` / `airFloor` / `airLid` delay matrix into all five mic pairs and the 32-line room (`C1` pre-onset `-32.4 dB`, capo knock `-29.7 dB`, `96 vs 48 kHz` `-0.06 dB`).
- **Unified physical mechanics inside `PianoModel`:** retired the legacy `1.0.0` `Measured*` modal/noise action synthesizer and separate 16-line room FDN from `Source/DSP/KeyraEngine.cpp`, routing keybed landing, velocity-tracked key return, register-weighted damper seating (`2 dB/s` hold fade), and sustain-pedal trapwork (all five bodies including Upright) through the FEM rim and near-field air paths via `Piano::triggerKeyDown` / `triggerKeyUp` / `triggerPedal`. All five direct mic stems now carry stereo-panned mechanical action shaped by lid opening and room size, while preserving exact block-size invariance, reset repeatability, zero audio-thread allocations, `−9.00 VU` voicing across all 5 default bodies, and exact silence at `Mechanics = 0` or all five mic faders down (`realtime_factor 0.057–0.106` on Apple M1 Max).

### 2.28.0 — 2026-11-30 — Stulov hammer felt, 8-line HF soundboard FDN, sympathetic mutual coupling, case/lid imaging, and per-body physical identity

Five global and continuous physics upgrades across all five pianos (zero per-note fitting), verified against the Salamander, Helsinki 1967 Upright, and Yamaha C3 recording benchmarks:

- **Hammer & dynamics (`pp → fff`):** Stulov finite-memory two-layer hammer felt combined with a Sherman-Morrison 1–3 string coupled unison contact solver, plus upright felt calibration.
- **Soundboard & bridge acoustics:** upgraded the high-frequency soundboard Hadamard FDN from 4 to 8 log-spaced prime delay lines, expanded plain-wire horizontal aftersound (`plainKh = 32`), smoothed upper-treble `loss1` / `acrossDrive` tapering, and added gentle bass viscoelastic damping (`180 Hz` knee) while holding all five Rayleigh bridge-mode probes within `1–2 dB`.
- **Sympathetic strings & pedals:** cleared open-string dampers by full pedal (`bankDamperGoal`), added Weinreich aftersound transfer (`bankBridgeShare = 0.87`) and passive mutual bridge coupling via a chunk-invariant 32-sample ring (`sympMutual = 0.10`), refined asymmetric damper lift (`15 ms`) vs. register-dependent seating, and added smooth dual-polarization damper contact on the Upright (Yamaha C3 Parlor pedal-wash signed bias `-11.3 -> -1.3 dB` train / `-14.2 -> -4.6 dB` dev; Helsinki release error `9.32 -> 5.37 dB` train / `8.78 -> 5.32 dB` dev).
- **Action, case, lid & 5-mic imaging:** coupled key strike/release and sustain-pedal heave into rim/case resonance via `Piano::knockCase` (zero when `mechanics == 0` or `mic == 0`), added lid-closed interior room isolation and ceiling bounce shading on grand close/tube mics, and expanded early-reflection rib scatter with spaced-pair decorrelation (`0.58` C6–E6 Close ICC).
- **Per-body physical `Design` identity & tuning:** extended `Design` with felt time-constant/exponent scaling, wound-core stiffness scaling, wire loss scaling, and horizontal/vertical balance across all five bodies (distinct Studio clarity vs. rounded Parlor warmth vs. punchy Baby Grand with `6:3` bass stretch `-29.9 -> -20.4 c`), smoothed bass octave stretch (`maxBassCurvature <= 0.70 c`), re-pinned `KeyVoicing.h` / `pascalScale` (`-9.00 VU` across all five bodies), with Apple M1 Max CPU `realtime_factor 0.067–0.119` (6.7%–11.9% demo average across all 8 presets).

### 2.27.0 — 2026-11-30 — clean HF soundboard FDN crossover, uniform bridge injection and low-key open-string upper partials

Refinements to the high-frequency soundboard FDN crossover and lower-register open-string sympathetic spectrum across all five pianos (recording benchmarks remain open while `out/salamander`, `out/helsinki`, and `out/yamaha-c3` are absent locally):

- **Isolated HF soundboard FDN crossover:** an additional 4th-order Butterworth high-pass filter (`8th` order total at `table->crossover`) isolates sub-crossover soundboard modes from FDN tail coloration, restoring the Studio Grand's `2172 Hz` bridge-mode probe from `+1.66 dB` to `+0.19 dB` off reference (`< 1 dB` across all five probes), with the HF filter's attenuation at `4 kHz` folded into the FDN power normalization.
- **Bridge-point-invariant uniform HF injection:** the eight bridge-point lines now sum into a single `hfInputHp` filter and drive the 4 Hadamard delay lines with alternating unit weights (`0.5 * {+1, -1, +1, -1}`), eliminating the `+3.46 dB` (`2.26.0`) HF-tail swing between even- and odd-straddling bridge points (`F5` vs. `F4` now `−0.06 dB`).
- **Twelve speaking partials on non-duplex keys:** keys without duplex scales (`A0–B4` on grands, all `88` keys on the upright) now reclaim bank slots `10–11` for speaking partials `11–12` (rising `A1` `605.7 Hz` sympathetic ring from `−102.5 dB` in `2.26.0` to `−38.6 dB`).
- **Sixteen upper open-string partials (`13–28`) on keys whose 12th design partial lies below crossover:** non-duplex keys whose `12th` design partial lies below `table->crossover` (`~A0–G3`) extend into `16` additional speaking partials (`13–28`), raising `C3`'s open-string answer at `0.5 s` from `−15.89 dB` (`2.26.0`) to `−10.94 dB` (`+4.95 dB`), with Concert and Upright `C1` `16th` partial sympathetic excitation (`+17.76` / `+27.86 dB` under `C5`).
- **Voicing and playing levels:** `KeyVoicing.h` and `pascalScale` are re-pinned so all five default sounds sit at `−9.00 VU`, with pair mixtures within `1.55 dB` of an even scale.

### 2.26.0 — 2026-11-30 — high-frequency soundboard decay, broadband capo knock and spatial frame coupling

Refinements to high-frequency board decay, upper-register attack transients, and frame-coupled sympathetic bleed across all five pianos:

- **High-frequency soundboard decay above `2.6 kHz`:** a passive 4-line Hadamard feedback delay network (`1.1` to `2.7` ms) replaces the two static scattered HF bridge taps (`0.4` to `3.9` ms). Its decay tracks the board's loss factor ($T_{60} = 2.2 / (f \eta)$ from the crossover to about `4 kHz`, `21.8–24.9 ms` at `48 kHz` and default `Soundboard`, and about `1.5×` longer at `8 kHz`, `14.8–17.3 ms`, because the shelf places the `8 kHz` target at Nyquist); its gain matches the `0.2925` diffuse patch share at `4 kHz` (assuming uncorrelated bridge points) with a $\propto 1/(f\eta)$ steady-state tilt (`+1.5 dB` at `2.6 kHz`, `−2.4 dB` at `8 kHz`, `−4.0 dB` at `12 kHz`), and eliminates the static comb null on the Upright's `C7` Tube pickup.
- **Broadband capo-bar knock above `2.6 kHz`:** the top-key capo-bar impulse (`capoFrom = 60` upward) now also excites the board's above-modes path (`> 2.6 kHz`) via the derived `modeEdge / modeIn` RMS ratio over `[0.5 * crossover, crossover]`, leaving bass keys and pre-onset silence untouched.
- **Spatial frame coupling (`1/beta = 0.25 m`):** the strings' front-rail frame compliance is evaluated across the eight `placeOf` keyboard places with a Hetényi beam-on-elastic-foundation distance kernel $K(\Delta x) = e^{-\beta|\Delta x|}(\cos\beta\Delta x + \sin\beta\Delta x)$ and exact own-key subtraction, cutting pedalled `C6`-to-`A0` far-bass frame bleed by `7.5 dB` pending joint `beta` / `frameGive` scoring against `Tools/benchmark_pedal_wash.py`.
- **Voicing and playing levels:** `KeyVoicing.h` and `pascalScale` are re-pinned so every default sound remains at `−9.00 VU`.

### 2.25.0 — 2026-11-29 — finite-width dampers, darker early reflections and smoothed bass stretch

Refinements to dampers, early room reflections, bass stretch and low-bass partials across all five pianos:

- **Finite-width damper felt:** the dampers now average their contact across an estimated width along the string instead of touching at a point, damping released partials near nodes of `0.115` of the string faster (on middle C, the ninth partial from `0.21` to `0.34` of full damper weight and the seventeenth from `0.22` to `0.56`) while keeping fundamentals and the 7–12 s full-pedal decay intact; upper partials under a grazing pedal damp faster too.
- **Darker early wall reflections:** each microphone's five first reflections off the walls and ceiling now roll off high frequencies through a first-order shelf matching the room's decay ratio (a shelf turning over at 4.5 kHz, 3.8 dB down at the top of the band).
- **Smoothed scale-break stretch:** the tuner's downward octave chain now blends across each break over an estimated three-semitone half-width, turning the 1.2 to 4.2 cent jumps into small local dips (0.21 to 1.22 cents) while leaving A4 exact.
- **Stronger stray on single bass strings:** wound monochords now draw 3.2 cents of partial stray against 1.5 cents on wound pairs, set against the Salamander's ~3 cents on A0 to D♯1.
- **Voicing and playing levels:** each piano's key voicing and output scale are pinned again so every default sound remains at −9.00 VU.

### 2.24.4 — 2026-11-20 — lower CPU with multiple microphones

The strings reuse each partial’s motion when calculating the bridge force,
and repeated notes reuse the current string coefficients. The microphone
pickups and room reflections process adjacent samples together. A solo
microphone and its matching direct output share the soundboard calculation
while their input and history agree.

Reset now returns the sympathetic strings to concert pitch even when the
pitch wheel was centered immediately beforehand. The string design now
draws each seeded variation in the same order on Windows and macOS.
[Pitch-wheel reset listening test](Docs/validation/pitch-wheel-reset-2026-11-20.md)

### 2.24.3 — 2026-11-20 — held-note pickup calibration

The calibration now measures how each microphone hears the soundboard and room after the initial strike. This restores the held level on keys such as F♯5 on the Concert Grand’s Distant microphone while retaining the measured hammer attack. [Keyboard and resonance measurements](Docs/validation/microphone-consistency-2026-11-20.md)

### 2.24.2 — 2026-11-20 — soundboard radiation and microphone output evenness

Dedicated microphone outputs now use the same per-key voicing as the corresponding solo microphone. This fixes sudden level jumps between neighbouring keys, especially on the Baby Grand’s Distant and Parlor Grand’s XY outputs. The soundboard calculation resolves acoustic propagation across the plate at high frequencies. The Tube uses one capsule for its direct and reflected sound. On keys where the microphone hears a strong initial strike and a weak sustain, the engine now voices the hammer arrival separately.

### 2.24.1 — 2026-11-19 — physical-model fixes, listening candidate

A struck key carries its existing sympathetic motion into the next hammer
contact and continues to hear other notes. Grand duplex segments respond to
their own key with either pedal position. Same-frame chords retain one
hammer per key across the whole keyboard. Pitch bends that take a partial
past the band limit retire its state, and a stalled hammer can return to rest.

Dedicated microphone outputs keep a fixed voicing when the main faders move.
The grand XY pair's diffuse room tail now follows its capsule angle. Release
mechanics use each body's damper boundary, continuous pedal travel and the
last channel holding the physical key.


### 2.24.0 — 2026-11-16 — the keyboard's two ends against the recording (the owner's choice)

The owner asked for Keyra to be set closer to a commercial physical-modeling reference and gave
bounces of its three grands and two uprights. What that physical-modeling reference and the recorded
Salamander grand both say was put to the owner as a listening set with the
recording as reference; the owner chose by ear
([decisions](Docs/decisions.md)).

- **The lowest octave is louder**: 3.5 dB from A0 to D♯1, to nothing at A1.
  Against the curve of level through the Salamander's 30 recorded keys it
  stood 3.5 to 4.4 dB low at medium velocity and 1.1 to 3.1 dB low at full.
- **The top is softer, most at fortissimo**: 2 dB down from D♯7 (from
  nothing at C7), and the top velocities' extra hammer speed fades from A6
  to none at C8. From D♯7 to C8 the model stood up to 3.1 dB over the
  recording's curve at medium velocity and 4.6 to 8.4 dB over it at full,
  and now 0.2 to 1.7 dB.
- Over the 30 keys the curve's error goes from 2.26 to 1.63 dB at medium
  velocity and 3.31 to 2.37 dB at full. The physical-modeling reference's grands stand as the
  recording does on both points at full velocity, and its uprights against
  the Upright; every piano takes the same trim.
- **Each piano's level is pinned again**, 0.34 to 1.17 dB down, as typical
  playing reads louder with the bass up; every default sound reads
  −9.00 VU.
- Against the Salamander recordings the level error falls from 2.56 to
  2.11 dB (train) and 2.81 to 2.03 dB (dev), in the bass from 2.02 to 1.03
  and 2.79 to 0.91, in the treble from 3.72 to 3.09 and 3.82 to 2.56; the
  treble's attack, early and noise errors fall 0.3 to 0.7 dB and nothing
  else moves by more than 0.1. The comparison lists 12 note regressions, all
  level, 0.57 to 0.75 dB, on keys the trim does not touch (A1 to F#5): that
  is the concert grand's re-pin, 0.75 dB down, read at the earlier gain
  ([report](Docs/validation/grand-keyboard-levels-benchmark-2026-11-16.md)).
  The Upright's Helsinki benchmark is run with the build.
- Left alone: the physical-modeling reference's bass is 10 to 14 dB brighter than Keyra's at
  fortissimo and its treble dies twice as fast, but the recording stands
  with Keyra on the first and rings longer than Keyra on the second. From
  A2 to middle C both references have more bite at fortissimo than Keyra
  (Known gaps).

### 2.23.0 — 2026-11-16 — no two strikes alike (the owner's choice)

The owner asked for more variety and accident in each note, within what a
piano does, and chose by ear among five renders of repeated notes and chords
([decisions](Docs/decisions.md)).

- **A player's strikes spread twice as far**: each blow's level moves by a
  draw of 2.2 dB (1.1 before, the spread of the upright library's genuine
  second strikes). Twice that is a less even player, the owner's choice, not
  a measurement.
- **The hammer does not land the same twice.** Its shank flexes and its
  centre has play, so on each strike the felt tilts across the unison (one
  end string takes up to a twentieth more of the blow and the other less,
  one spread), lands 0.3 mm along the string either way and meets felt 5 %
  softer or harder beside its grooves. These sizes are estimates from an
  action's tolerances, not measurements: the recordings' genuine second
  strikes differ in their partials' balance by no more than the
  measurement's scatter, about 2 dB, which bounds them. With both changes
  middle C's first eight partials spread 0.9 dB from strike to strike, level
  removed (0.4 before; 0.5 with the hammer's play alone).
  The beginning of a note's aftersound and beating changes most.
- A strike played exactly (`keyra_render` without `--vary`, and so every
  benchmark and the keys' voicing) is the same samples as in 2.22.0 before
  the level is pinned.
- **Each piano's level is pinned again** for the wider spread, 0.10 to
  0.66 dB up (the Parlor Grand 0.04 dB down); every default sound reads
  −9.00 VU. Felt Upright's XY and Live pairs come up (0.6 to 0.8 and 0.5 to
  0.65), which keeps it within 2 dB of the others: it reads −10.1 VU.
- **Against the Salamander grand**
  ([report](Docs/validation/grand-strike-variety-benchmark-2026-11-16.md)),
  which is struck exactly: every measure within 0.01 of 2.22.0's and no
  regression. The upright was not run again: its strikes are the same
  samples 0.10 dB louder.

### 2.22.0 — 2026-11-16 — the bass keeps a softer fortissimo (the owner's choice)

The owner asked for a more real fortissimo and chose by ear, against the
Salamander grand's hardest takes of the same notes
([decisions](Docs/decisions.md)).

- **Below middle C the top velocities' extra speed fades with the key**, to
  none at A0: velocity 127 throws the hammer at 5.0 m/s at A0, 5.7 at C2 and
  2.21.0's 6.75 from middle C up. 2.21.0 threw every hammer at 6.75 and its
  hardest bass notes stood over the recorded ones: on the eight recorded
  keys from A0 to A2 the step from the eighth layer to the sixteenth stood
  1.6 dB from the recording's on average and now stands 0.6. The loudest
  bass notes are 1.4 to 1.9 dB softer and hold 2 to 5 dB less above 4 kHz.
  Soft and medium playing, and everything from middle C up, is as it was.
- **The keys are voiced again** (`KeyVoicing.h`) and each piano's level is
  pinned again, 0.05 to 0.36 dB up; every default sound reads −9.00 VU.
- **Against the Salamander grand**
  ([report](Docs/validation/grand-fortissimo-bass-benchmark-2026-11-16.md)):
  the noise between the partials stands 0.22 dB closer on the fitted notes
  (8.17 to 7.95) and 0.27 on the others (7.82 to 7.56), all of it in the
  bass (9.01 to 8.33 and 8.82 to 7.96); at the bass's two hardest layers it
  reads 10.1 dB where 2.21.0 read 13.8 and 2.20.0 8.6. The partials are
  within 0.03 dB (7.77 to 7.79 and 7.23 to 7.26; the bass's two hardest
  layers 10.0 to 10.3) and the levels within 0.04. A1's rise time is 2 to
  5 ms further off.
- **Against the Helsinki upright**
  ([report](Docs/validation/upright-fortissimo-bass-benchmark-2026-11-16.md)),
  measured on the owner's computer: the noise between the partials stands
  0.20 dB closer on the fitted notes (11.20 to 11.00) and 0.19 on the
  others (9.84 to 9.65), five notes from A1 to A2 by 0.6 to 1.2 dB; at the
  bass's two hardest layers it reads 14.8 dB where 2.21.0 read 16.6 and
  2.20.0 13.3. The partials are within 0.03 dB. The levels stand 0.11 dB
  further off on the fitted notes (3.92 to 4.01) and 0.02 on the others,
  in the bass, C1's by 0.54 dB.

### 2.21.0 — 2026-11-16 — String age, the practice felt and the fortissimo go further (the owner's choices)

The owner asked that every control be audible before the first release,
heard five listening sets and chose by ear
([decisions](Docs/decisions.md)).

- **String age reaches further.** At full it took 0.2 dB from a note's
  first quarter second, and 2 dB at 2 kHz. Old strings now lose their upper
  partials 60 times as fast as new plain ones at full and 120 times as fast
  as new wound ones (6 and 11 before), growing as a power of the control: a
  note loses 6 to 19 dB at 2 kHz in its first quarter second. A voiced
  range, not a measurement. Every sound that sets String age is older for
  it, Old Parlor and Bar Piano most.
- **The practice felt is softer.** Four decades of softness at full where
  there were three: a forte middle C stands 14 dB under the open piano where
  it stood 8, the notes from C5 to C7 16 to 23 dB and those from C1 to C3
  6 to 9. A voiced range too. Felt Nocturne and Felt Upright play softer
  under it.
- **Velocity 127 is a fortissimo.** The top velocities throw the hammer
  faster than the velocity alone gives: 6.75 m/s at 127 where it was 5.0,
  13 % more at 112, 4 % at 96 and next to nothing below. The middle of the
  keyboard now rises 9.0 dB from the recorded grand's eighth layer to its
  sixteenth (6.6 before; the recording 8.2). The owner chose this top over
  one fitted to the recording's step, so it is harder than the recording
  (Known gaps).
- **Duplex and Sympathetic stay as they were**, by the same listening.
- **The keys are voiced again** (`KeyVoicing.h`) and each piano's level is
  pinned again, 0.45 to 1.03 dB down, since ordinary playing reaches the
  velocities the rise lifts; every default sound reads −9.00 VU.
- **Against the Salamander grand**
  ([report](Docs/validation/grand-fortissimo-benchmark-2026-11-16.md)),
  whose default sound has neither String age nor the strip, so only the top
  velocities move: the partials stand 0.11 dB closer on the fitted notes
  (7.88 to 7.77) and 0.09 on the others (7.32 to 7.23), most at the two
  hardest layers (the bass 10.5 to 10.0, the middle 8.1 to 7.6, the treble
  7.1 to 6.1). The noise between the partials is 0.36 and 0.48 dB worse in
  the paired means, on ten bass notes from A0 to D#3 by 0.8 to 1.6 dB; at
  the bass's two hardest layers it reads 13.8 dB where it read 8.6. The
  level of C4, A6 and C8 is 0.5 to 0.9 dB further off and A4's rise 1 ms.
- **Against the Helsinki upright**
  ([report](Docs/validation/upright-fortissimo-benchmark-2026-11-16.md)),
  measured on the owner's computer: the notes' levels stand closer, by 0.38
  dB on the fitted notes (4.31 to 3.93) and 0.52 on the others (3.25 to
  2.74). The partials stand within 0.03 dB on the fitted notes (7.30 to
  7.27) and 0.17 worse on the others (7.19 to 7.36), all of it on E6. The
  noise between the partials is 0.52 and 0.49 dB worse in the paired means,
  on twelve notes from D#1 to C4 by 0.6 to 2.0 dB; at the bass's two hardest
  layers it reads 16.6 dB where it read 13.3, and the third-octave levels of
  those notes' first half second 0.5 dB further off.

### 2.20.0 — 2026-11-16 — a stiff string's bending in its pull on the bridge (the owner's choice)

2.19.0's audit found it and left it out; the owner heard the listening sets
and chose to take it before the first release
([decisions](Docs/decisions.md)).

- **A stiff string pulls the bridge by its bending too.** The pull was the
  tension times the string's slope at the bridge, T k pi / L per metre of
  partial k. A hinged stiff string's is 1 + B k^2 times that, and it loses
  to the bridge in the same measure: 1.4 dB more at 1.2 kHz and 6 dB at
  4 kHz on the concert grand's A0, 1 dB at 7 kHz on A4. Notes are a little
  brighter the stiffer their strings, most in the low bass; a phrase differs
  from 2.19.0's by 40 dB under it on the grand and 31 dB on the upright
  (measured on the listening set, before the keys were voiced again).
- **The keys are voiced again** (`KeyVoicing.h`) and each piano's level is
  pinned again, by 0.01 to 0.16 dB; every default sound reads −9.00 VU.
- **Against the Salamander grand**
  ([report](Docs/validation/grand-bending-pull-benchmark-2026-11-16.md))
  the partials score the same, 7.89 to 7.88 dB on the fitted notes and 7.35
  to 7.32 on the others, and every paired mean but one stands within 0.06.
  The noise between the partials is 0.44 dB (fitted notes) and 0.29 dB (the
  others) worse, all of it on seven bass notes, A0 to F#2, by 0.5 to 3.4 dB:
  their hammers and losses were fitted without the bending (Known gaps).
- **Against the Helsinki upright**
  ([report](Docs/validation/upright-bending-pull-benchmark-2026-11-16.md))
  the same: the partials stand within 0.06 dB (7.28 to 7.30 on the fitted
  notes, 7.24 to 7.19 on the others) and the noise between the partials is
  0.53 and 0.62 dB worse in the paired means, on nine notes from C1 to E3
  by 0.7 to 2.3 dB. Three of them, C1, D#1 and A1, also score 0.5 to 1.0 dB
  worse on the third-octave levels of the first half second.

### 2.19.0 — 2026-11-16 — a key struck again meets its moving string (chosen by ear)

From an audit of the physical model the owner asked for. The owner heard
the listening set and chose the hammer that meets the moving string
([decisions](Docs/decisions.md)).

- **The hammer meets the string as it moves.** A blow was solved against a
  string at rest and added to what rang, whatever the string was doing under
  the felt. The contact now starts from the unison's own motion at the
  strike point: a string coming at the hammer is struck harder, one running
  from it softer, and a soft blow on a loud string takes some of its ring
  away. A first strike on resting strings is the same samples as in 2.18.1.
  Pedal down, velocity 80, each strike's first 100 ms against the first
  strike's, six strikes at 0.25 s:

  | | 2nd | 3rd | 4th | 5th | 6th |
  | --- | --- | --- | --- | --- | --- |
  | grand C4, 2.18.1 | +1.9 | +2.5 | +2.6 | +2.5 | +2.1 |
  | grand C4, 2.19.0 | +1.8 | +3.3 | +3.8 | +4.0 | +4.0 |
  | grand C2, 2.18.1 | +1.6 | +2.5 | +4.5 | +5.4 | +6.0 |
  | grand C2, 2.19.0 | +1.6 | +2.6 | +3.1 | +3.4 | +3.6 |
  | upright C4, 2.18.1 | +0.3 | −0.2 | −0.0 | −0.4 | −0.1 |
  | upright C4, 2.19.0 | +1.4 | +2.4 | +2.5 | +2.5 | +2.5 |
  | upright C2, 2.18.1 | +1.3 | +2.5 | +3.2 | +3.6 | +3.7 |
  | upright C2, 2.19.0 | +1.0 | +1.1 | +0.6 | +0.6 | +0.6 |

- **The pitch glide counts one string.** Above a unison's 48th partial the
  strings are kept as their sum, and the glide read that sum as one string's
  swing, four times a pair's share and nine times three strings'. It moves
  a hard blow by under 0.02 cents and its sound by 60 dB under the note or
  less.
- **Against the recordings nothing moves**
  ([grand](Docs/validation/grand-struck-again-benchmark-2026-11-16.md),
  [upright](Docs/validation/upright-struck-again-benchmark-2026-11-16.md)):
  no paired regression, every paired mean within 0.003 on the Salamander
  grand and 0.001 on the Helsinki upright. The benchmark plays single notes,
  which the hammer's change does not reach; what moves is the glide's count,
  on the wound pairs and the low plain strings.
- **Found and left as it is:** a stiff string's pull on the bridge leaves
  out its bending (taken in 2.20.0).

### 2.18.1 — 2026-11-16 — Room turns without a click

Fixes from a review of 2.18.0 that the owner asked for ("ok lets fix").

- **Turning Room no longer clicks.** Each wall's reflection now changes its
  strength over the same glide as its delay; set at once, it clicked on
  every microphone for a large move and on the distant pair for a small one
  (the click's highs stood up to 28 dB over the playing's for a large move,
  and 9.5 dB over for Room 0.6 to 0.65 on the distant pair; now every move
  measured stays 0.8 to 11 dB under them).
- **The XY pair hears its own room.** It read the room's lines under the
  same signs the strings go in by, so it heard the room's first pass back
  coherently: 6.2 dB short at 20 to 60 Hz and 2.5 dB over below 20 Hz. It
  now has a row of its own like the other pairs, and the keys are voiced
  again (each piano's output scale moves by under 0.01 dB). Presets that use
  the XY pair keep their level within 0.2 dB, with a different room in them.
- **A bass note's last partials keep their longitudinal pull.** Once a note
  had been pruned to a few partials, the pairs of partials that drive the
  longitudinal modes were all left out; now each pair still sounding counts.
  It reaches only the tails, at least 120 dB under the note in the demos.
- **Against the recordings nothing moves**
  ([grand](Docs/validation/grand-review-fixes-benchmark-2026-11-16.md),
  [upright](Docs/validation/upright-review-fixes-benchmark-2026-11-16.md)):
  no paired regression, every paired mean within 0.001. The benchmark plays
  the close pair at a fixed Room, which neither the click nor the XY pair's
  room reaches.

### 2.18.0 — 2026-11-16 — the room in every microphone, and Room its size

The owner asked for the room back inside the microphones ("it makes more
sense. one knob to impact size of the room. that is more realistic"), and
for each to hear it from its own place ("each mic stands in a differnt
place, therefore, the reverb will sound differently in each";
Docs/decisions.md). A saved session keeps its Room value, which now sizes the
room.

- **The room is in every microphone again**, each at its own share by its
  distance, as through 2.15.0; 2.16.0's return to the mix is gone, and with
  every microphone down nothing sounds.
- **Room is the room's size.** It scales the room's paths and its decay time
  together, as rooms of one shape and surface do (Sabine): 0.29 s at 0, a
  small room; 0.8 s at 0.5, 2.17.0's room; 2.2 s at 1, a hall's (0.16, 0.43
  and 1.2 s at 5 kHz). A larger room rings longer and sparser, not louder.
  Turning it while the piano sounds glides the room there without a click.
- **Each microphone hears its own room.** Its own uncorrelated read of the
  room's lines, so no microphone in reverse polarity cancels another's room;
  its own first reflections off four walls and the ceiling, from where it
  stands; its two channels as alike as their spacing makes them; and a
  darker room inside the case, for the close pair and the tube.
- **Presets in rooms of their kind:** Concert Grand in a recital room (1 s,
  also Room's default), Studio Grand in a studio's live room, Parlor Grand in
  a parlor, Baby Grand and Upright in a living room, Distant Hall in a large
  hall (1.8 s). The keys are voiced again with each microphone's room; each
  piano's output scale moves by -0.12 to +0.11 dB.
- **CPU:** the microphones' own rooms and reflections cost about 1 %: a 12 s
  phrase renders in 1.15 s of one core through the close pair (1.14) and
  1.67 s through all five (1.66), on an Apple M1 Max.
- **Against the recordings the movement is mixed**
  ([grand](Docs/validation/grand-room-size-benchmark-2026-11-16.md),
  [upright](Docs/validation/upright-room-size-benchmark-2026-11-16.md), against
  2.17.0, each at its default Room). On the grand the partials, the sustain
  and the image come nearer (by 0.1 to 0.2 dB), the level between the
  partials goes further off (0.18 and 0.30 dB) and the onsets of the notes
  1.0.0 fitted rise 1.3 ms slower; on the upright the tuning and the rise come
  nearer and the attack, the early decay and the level between the partials
  go further off (0.1 to 0.35 dB). 89 single scores are worse on the grand and
  62 on the upright, most of them the level between the partials and the
  early decay, which the close pair's own reflections and room now fill.

### 2.17.0 — 2026-11-16 — a denser room (chosen by ear)

The owner asked for a room that is "more dense, higher quality", after felt
notes rang in it in a way that did not sound real. Of four rooms heard
blind, A as shipped and three denser ones, the owner said C or D would do;
D is taken (Docs/decisions.md). The panel, the presets and a saved session
do not change.

- **Twice the lines.** The room is 32 delay lines where it was 16, their
  lengths spread evenly on a log scale over 19 to 97 ms, each the first
  prime number of samples at or above its length, so that no two lines'
  echoes fall together. Fed an impulse where the strings go in, 679 of its
  first 50 ms' samples carry an echo where 156 did, and its echoes grow
  dense in 140 ms where they took 210: the sparse start a soft felt attack
  exposed most. The strings go into it as before, with no extra
  diffusion (the strings through allpass sections cost the upright's bass
  0.4 dB against its recordings in 2.7.0).
- **Each line decays as the room does.** Every line took the same 5.2 kHz
  loss each pass, so a short line's top died twice as fast as a long one's
  (at 5 kHz in 0.28 s on the 19 ms line, 0.58 s on the 97 ms one). Each
  line's loss is now a shelf over its own length (Jot and Chaigne 1991), so
  every line rings 0.79 s at 500 Hz, 0.45 s at 5 kHz and 0.22 s at 20 kHz,
  the room's mean before.
- **The room 2.2 dB lower at the same Room**, as the owner heard D. The
  return averages 2.0 dB lower over the concert grand's keys and 3.0 dB over
  the upright's; Distant Hall plays at -10.33 VU (-9.97). The keys are
  voiced again with the new room: the furthest key in Keyra.Levels' mixes
  stands -1.12 to +1.19 dB off the even scale (-1.18 to +1.16 in 2.16.1),
  and each piano's output scale moves by -0.03 to +0.23 dB.
- **CPU.** The 32 lines cost about a tenth more: a 12 s phrase under the
  sustain pedal renders in 1.14 s of one core where it took 1.02 (an Apple
  M1 Max, `keyra_render`).
- **Against the recordings the movement is mixed**
  ([grand](Docs/validation/grand-room-d-benchmark-2026-11-16.md),
  [upright](Docs/validation/upright-room-d-benchmark-2026-11-16.md), against
  2.16.2 at each piano's default Room, 0.1). The image moves away from them:
  the level difference between the channels by 0.40 dB on the grand's
  unfitted notes and 1.25 dB on the upright's (0.19 and 0.23 on the notes
  1.0.0 fitted). The upright's partials come nearer, by 0.53 dB (0.29), and
  the grand's onsets by 0.5 to 0.8 ms, while the grand's unfitted partials
  and sustain stand 0.12 dB further off. 64 single scores are worse on the
  grand and 47 on the upright, most of them the image. The 32 lines do it,
  not the lines' new losses: the room as the owner heard it scores within
  0.06 dB of this one on every mean.

### 2.16.2 — 2026-11-16 — the phantom partials under una corda

One more correction from the same review, not chosen by ear. The panel, the
presets and a saved session do not change, and the keys' level table stands
(`KeyraLevels --check` passes).

- **Each string stretches by its own share of the blow.** The pull the
  strings' stretching gives the bridge along them (the phantom partials of
  the keys to C5, and the longitudinal modes they ring) is read off a key's
  first string and was taken as every string's. Under a full una corda,
  which strikes a grand's last string at 0.08 of the blow, it stood 2 to
  6 dB too strong (6 on the bichords, which then sound on one string), and
  the hammer's uneven face moved it up to 1.8 dB either way by the first
  string's share alone. It now takes the sum of the strings' squared
  shares, set at each blow.
- The benchmark plays no soft pedal, so it scores only the shares. On the
  Salamander grand
  ([report](Docs/validation/grand-phantom-shares-benchmark-2026-11-16.md))
  no note is worse and every paired mean moves by under 0.05 (dB, cents or
  ms). On the Helsinki 1967 upright
  ([report](Docs/validation/upright-phantom-shares-benchmark-2026-11-16.md))
  the means move as little and one note is worse: C2, among the notes 1.0.0
  fitted, whose level between its partials in the first 300 ms stands
  0.88 dB further from the recording's. Its phantom partials are 0.5 dB
  weaker, by its first string's share.

### 2.16.1 — 2026-11-16 — each string at its own share

Four corrections a review of the model found, none of them chosen by ear.
The panel, the presets and a saved session do not change, and the keys'
level table and output scales stand as 2.16.0 left them (`KeyraLevels
--check` passes; no piano's scale moves by 0.01 dB).

- **A string across the bridge meets its own share of the coupling.** Above
  its first 48 partials a unison's coupling is all its strings' at once;
  each wound string's partials 49 to 64 across the bridge, which 2.14.0
  added, met all of it, and lost twice their share there.
- **The partials the strings play together take each string's blow.**
  Above the first 48 partials the blow drives the strings' sum by each
  string's own share of it, the last shifted off under una corda, where it
  took the first string's share as every string's: a key's partials from
  the 49th up stood up to 0.8 dB off by that one string's share.
- **The open strings hear the piano, not the mix.** The bridge under the
  open strings moved with each key's pull as voiced for the microphones
  that were up, so a pair or Room moved what the sympathetic strings and
  duplex scales were given by up to 11 dB on a key. They now take each
  key's pull at the default mix, whatever the mix.
- **A change of mix glides in 2.3 ms at every rate.** It took a quarter of
  the way each 32 samples, which at 192 kHz was 0.6 ms.
- **The hammers described as they are.** How it works and the model's notes
  said Stulov's measured hammers, and a restrike meeting its string as it
  moves; the felt is Stulov's in the limit of a short memory, the hammers
  are fitted to recordings, and a restrike meets its string as if at rest,
  now among the Known gaps.
- Against the recordings no paired note is worse: on the Salamander grand
  ([report](Docs/validation/grand-shares-benchmark-2026-11-16.md)) every
  paired mean moves by under 0.01 dB or 0.01 cents, and on the Helsinki
  1967 upright ([report](Docs/validation/upright-shares-benchmark-2026-11-16.md))
  by under 0.03 dB or 0.01 cents.

### 2.16.0 — 2026-11-15 — each piano's own preset first, and Room its own level

The factory bank starts with each piano as built, in the selector's order
(Concert Grand, Studio Grand, Parlor Grand, Baby Grand, Upright), and then
the special versions, piano by piano. Parlor Grand is new: the parlor grand
as built, close pair, lid open. A host's program numbers move with the new
order; a session now saves its program's name, and one saved before 2.16.0
finds its program by the older order.

- **Room is its own level in the mix** (the owner's choice by decision card,
  after Room did nothing with every microphone down). The room returns to
  the main mix at the share the distant pair hears it at, with no
  microphone's circuit, whatever the microphones' levels; each pair still
  hears its own share, and a microphone's own output carries no return. The
  return comes from the room's lines under signs orthogonal to the pairs',
  so no pair's polarity cancels it (the upright's distant pair, as wired,
  did). With every microphone down, Room at 1 plays the room at about
  -14 dB in Keyra.Engine's C4 where it was silent; with only the close pair
  up, Room from 0 to 1 raises a held C4 by 6.5 dB on the concert grand and
  5.9 on the upright, and its tail after release by 12.6 and 26 dB (by
  under 0.2 dB held in 2.15.0).
- **A small hint of room by default.** Room's default is 0.1 and every
  factory preset's Room is a fifth of what it was (Concert Grand 0.5 to
  0.1, Distant Hall 0.8 to 0.16): "clean with a small hint of room", the
  owner's words after two A–D sets (Docs/decisions.md). The action's own
  room follows Room as before. Distant Hall's pairs are raised (0, 0.12,
  0.27, 0.39 to 0, 0.2, 0.44, 0.64) to keep its level: -9.97 VU, where its
  smaller room left it at -13.3 (-10.25 in 2.15.0).
- The keys are voiced with the return in the mix: `KeyVoicing.h` also holds
  what each key gives the return and its even scale, and the model's pull
  adds the return once, at its Room. The furthest key in Keyra.Levels'
  mixes stands -0.77 to +1.16 dB off the even scale (-0.82 to +1.14 in
  2.15.0); each piano's output scale moved by -0.16 to +0.08 dB.
- Against the Helsinki 1967 upright (each engine at its own default Room,
  0.5 and 0.1; Docs/validation/upright-room-benchmark-2026-11-15.md), the
  paired dev means move both ways: the early decay 0.48 dB, the image's
  level difference 0.76 dB and the attack 0.12 dB nearer the recordings,
  the partials 0.42 dB and the tuning 0.33 cents further, with 42 single
  notes worse by more than their tolerance. The grand was not scored: its
  Salamander recordings are not on the machine this was built on.

### 2.15.0 — 2026-11-15 — five microphones, each with its own output

A mono valve microphone joins the four pairs, and each of the five now has
a circuit of the kind of microphone an engineer would put there, a polarity
switch and an output of its own. A session from 2.14 loads as it was: the
tube is down, no polarity is flipped and the new outputs are off until the
host enables them. Every piano's row of the keys' level table is written
again with five microphones; the output scale stays where it was.

- **Five kinds of microphone.** Flat pressure omnis close over the
  hammers, small cardioids in XY at the lid, valve omnis on spheres for the
  live pair, diffuse-field omnis for the distant pair, and one valve
  cardioid over the strings. Each circuit is its maker's published curve and
  distortion (How it works, Microphones and the room).
- **The microphones add up.** On the upright the pairs behind the board
  and those in front stood -0.3 to -0.4 alike in the bass, so all five up
  together lost 2.9 dB under their power sum below 80 Hz. Each is now
  wired so the board's bass reaches it in one polarity: every pair stands
  -0.02 to +0.67 alike with the close pair from 30 to 250 Hz on every
  piano, and all five together sum 4.9 to 5.8 dB over the power sum below
  80 Hz and within 0.8 dB of it above 250 Hz.
- **An output for every microphone.** Four stereo buses and a mono one
  after the main output, each at full level and in its polarity, delayed to
  stay in time with the main output.
- **Against the Salamander** on the default close pair
  ([2.15.0 against 2.14.0](Docs/validation/microphones-benchmark-2026-11-15.md)),
  paired: every mean within 0.03 of 2.14.0's but the rise, 14.04 to 13.85
  ms (train) and 12.98 to 12.75 (dev). One note is worse: the rise of A1,
  7.4 to 9.9 ms. Against the Helsinki upright
  ([2.15.0 against 2.14.0](Docs/validation/upright-microphones-benchmark-2026-11-15.md)),
  paired: every mean within 0.1 of 2.14.0's, the attack closer (7.67 to
  7.60 dB train, 7.71 to 7.62 dev). Two notes are worse: the rise of D3,
  68.8 to 72.0 ms, and the noise of C2, 10.65 to 11.54 dB.
- **CPU.** The close pair alone costs what it did; all five up cost 14 % of
  real time on the development machine where 2.14.0's four cost 11.6 %.

### 2.14.0 — 2026-11-14 — strings that die as recorded ones do (chosen by ear)

How a held note falls away changes on every piano: the bass and the middle
lose their first sound faster and ring on after it, a bass note's partials
swing as they die, a loud bass note has more between its partials, and a
hard blow's pitch settles a fraction of a cent. The panel and the saved
state do not change. Every piano's row of the keys' level table is written
again and its output scale pinned to it. On the development machine the
demos and stress phrases cost a median 8 % more than 2.13.1 (one run each
of `Keyra.CpuBudget`, 7 % less to 19 % more).

- **The bridge takes more from the strings**, half as much again up to C5.
  The Salamander's notes from D♯3 to D♯5 fall 20.2 dB/s in their first
  half second; 2.13.1's fell 15.0. From A0 to A2 the whole note falls 8.4,
  4.9 and 3.0 dB/s over its first five seconds; 2.13.1's 7.5, 4.4 and 3.1.
  The bridge's springiness, which that would also have raised, is held to
  0.4 of an endless plate's above the board's lowest mode: it pulls the
  strings' shared motion off the pitch of their motion against each other,
  so a note's early and late pitch part. The owner heard that in the first
  listening set as a mistuned F4 on the upright (3.5 cents). The first
  partial's drift across a note on the upright, rms over the keyboard:
  2.13.1 1.24 cents, the first candidate 1.66 (worst 4.51), this 1.30
  (worst 2.68).
- **A wound string's two polarisations are kept apart to its 64th partial**
  (16 before), each partial a hair apart along the bridge and down into
  it. The recorded bass partials swing 0.7 to 2 dB about a smooth fall;
  2.13.1's swung under 0.1.
- **The strings ring along their length.** Up to six longitudinal modes a
  string, driven by its stretch, add the tones between a bass note's
  partials (Bank and Sujbert 2005). Each mode is tuned midway between the
  nearest tones that drive it: in the first candidate a mode could sit on
  one, and the owner heard C2 whistle (1836 Hz, 5 dB under the note's
  strongest partial; the Salamander's worst such tone is 22 dB under, its
  median 39). The grand's worst sustained tone between partials is now 26
  dB under and its median 44; the upright, which takes half the
  lengthwise pull, 26 and 40. The modes' decay, 0.1 s, is a published
  model's, not a measurement.
- **A hard blow's pitch glides.** The string's tension rises with its
  swing; a quarter of the stretch between rigid ends is kept, set against
  the Salamander's hardest layer, whose notes glide 0.2 to 0.5 cents.
  These glide 0.34 to 0.43.
- **Estimates the owner asked for (2026-11-14), not measurements:** each
  plain string strays 0.45 cents of its own up to C5, fading out by C6
  (the recorded stray from C3 to B4 is 0.59), and Detune scales it; the
  hammer strikes a unison's strings up to a tenth unevenly; and the felt
  touches 8 mm of a bass string, 3 mm of the top one, which thins the
  partials shorter than that.
- **Against the Salamander recordings**
  ([report](Docs/validation/grand-strings-second-round-benchmark-2026-11-14.md)),
  on the notes 1.0.0 never fitted: the partials' levels 7.58 to 7.32 dB,
  tuning 2.32 to 2.28 cents, attack 6.34 to 6.13, early 6.02 to 5.88,
  sustain 7.90 to 7.72 and the envelope 4.02 to 3.88 dB closer; decay 3.31
  to 3.40 dB/s and rise 12.0 to 13.0 ms further. 55 single-note scores are
  worse, the largest the rise of F♯2 and F♯3 (0.3 and 5.4 ms off to 12
  and 13), which is the pull before the note. The run precedes the
  upright's halved lengthwise pull, which the grand does not take.
- **The upright against the Helsinki recordings**
  ([report](Docs/validation/upright-strings-benchmark-2026-11-14.md)):
  small and mixed. On the notes it was fitted beside, the partials' levels
  7.54 to 7.32 dB and rise 12.8 to 12.1 ms closer, decay 4.37 to 4.56 dB/s
  further. On the 21 notes 1.0.0 never fitted, the envelope 4.13 to 4.62
  dB (B3 and C5 the most, 2.4 and 1.7), tuning 3.39 to 3.57 cents, decay
  4.65 to 4.81 dB/s, level 3.19 to 3.38 and the stereo level 5.94 to 6.17
  dB further; partials 7.27 to 7.18 and early 9.10 to 9.00 dB closer. 29
  single-note scores are worse. Beside three reference uprights of
  another modelled instrument, key by key
  ([report](Docs/validation/upright-reference-uprights-comparison-2026-11-14.md)),
  its early fall moves from 4.7 to 2.9 dB/s outside their range and the
  rest holds; they are a comparison, not a recording, and nothing is
  fitted to them.
- **The Piano list is sorted:** the grands from the longest (Concert,
  Studio, Parlor, Baby), then the Upright. Saved sessions and automation
  keep their piano: only the editor's list changes, and a host's own
  parameter list keeps the stored order.
- **Four checks changed with their reasons beside them:** a bass string is
  preceded by its own stretch, 28 dB under the note, so the check that
  nothing precedes it allows that and still excludes a knock; the held C4
  of the sostenuto check stands 3.5 dB lower a second on, so its margin is
  20 dB where it was 25; the soft pedal's darkening is read over five keys
  (each string's own stray makes one key's upper partials sum by its own
  draw; over 13 keys the pedal darkens a median 4.4 dB before and after);
  and a unison's beat is read against a cubic fall, since a pure unison's
  two decays bend more sharply now and are not a beat.

### 2.13.1 — 2026-11-13 — the upright's bass tuned as an upright's is

The upright's keys below A3 sit higher again: A0 stands 8.9 cents under
equal temperament at Stretch 1 where 2.13.0 put it 28.7 under, A1 5.4
(14.8) and A2 2.8 (3.7). The four grands are 2.13.0's to the byte. The
panel and the saved state do not change. The upright's rows of the keys'
level table are written again and its output scale pinned to them (0.07
dB higher).

- **The upright's bass octaves are 4:2 all the way down.** 2.13.0 gave every piano the
  bass octaves read from the Salamander grand (6:3 by A2, 8:4 from A1).
  The Helsinki upright does not read so. On its own stiffness, about three
  times that grand's in the bass, 4:2 leaves its stretch from C1 to A2
  within 2.4 cents rms, 6:3 within 9.1 and 8:4 within 19.6; the grands'
  ladder stands 14.9 cents flat of it, 30 at C1
  (`Tools/measure_tuner_octaves.py --model upright`, which now also prints
  each recorded octave's partials beside one another: C1 to C2 stands 0.8
  cents narrow at 4:2, 5 at 6:3 and 18 at 8:4, where the grand's A0 to A1
  stands 4 wide at 8:4). Strings that stiff put the high partials a grand's
  tuner listens to too far apart to tune on.
- **The baby grand is not changed.** Its bass strings are as stiff as the
  model's upright's, and no small grand is among the recordings to say how
  one is tuned, so it keeps the grands' ladder (Known gaps).
- **Against the Helsinki recordings**
  ([against 2.13.0](Docs/validation/upright-bass-octaves-benchmark-2026-11-13.md),
  [2.12.0](Docs/validation/upright-bass-octaves-since-2-12-0-benchmark-2026-11-13.md)
  and [the shipping 2.11.0](Docs/validation/upright-bass-octaves-since-shipping-benchmark-2026-11-13.md)):
  beside 2.13.0 no single-note score is worse and nine are better, all at
  C1, D♯1, C2 and D♯2. The bass's tuning goes from 5.22 to 4.74 cents on
  the notes 1.0.0 fitted and 4.12 to 3.34 on the others, and its partials
  from 10.80 to 10.07 dB and 10.30 to 9.22; both stand under 2.12.0's
  too (4.77 and 4.02 cents, 10.62 and 9.98 dB). Beside 2.12.0 one score
  is worse: G♯3's tuning on the unfitted notes, 0.89 to 1.41 cents, the
  key under A3 that 2.12.0 tuned 6:3. Beside 2.11.0 it carries 2.12.0's
  changes to the image: 55 single-note scores worse and 60 better.

### 2.13.0 — 2026-11-13 — the bass tuned as a tuner tunes it, and half the cost in Reason

The bass sits lower, most on the small pianos, and the keyboard no longer
steps a cent at every A. The panel and the saved state are 2.11.0's; a
session opens as saved. Only the keys below A3 are retuned. The keys'
level table is written again and each piano's output scale pinned to it
(the baby grand's 0.1 dB lower).

- **Bass octaves on higher partials.** Through 2.12.0 every bass octave
  was tuned 6:3 and A3 itself 4:2, so G♯3 stood a cent off the line beside
  it, and the line stepped again at every A below. A tuner hears a bass octave on higher partials
  the lower it lies. The octave is now 4:2 at A3, 6:3 by A2 and 8:4 from
  A1 down, passing from one to the next key by key. Set against the
  Salamander grand: on that piano's own stiffness, 8:4 leaves its stretch
  from A0 to A2 within 1.4 cents rms and this ladder within 2.2, where 6:3
  throughout stood 3.6 cents sharp of it, 7.6 at A0
  (`Tools/measure_tuner_octaves.py`). At Stretch 1, A0 now stands 9.7
  cents under equal temperament on the concert grand (6.5 in 2.12.0), 19.6
  on the parlor grand (12.1), 29.9 on the baby grand (18.6), 28.7 on the
  upright (18.1) and 15.3 on the studio grand (9.5); A1 stands 4.7, 9.5,
  14.8, 14.8 and 7.7 under. A2 moves by under 0.3 cents. The Salamander's
  own A0 and A1 stand 16.5 and 5.1 under; the Studio Grand, whose bass
  strings are set against that piano, is the one to read beside it.
- **Four floats abreast, said in the source.** The strings' partials, the
  open strings, the board's modes and the dot products behind them are
  written four at a time (`Source/DSP/Four.h`). Each lane does what the
  one-float loop did, in its order: the same compiler gives the same bytes
  before and after, and so does the plain-loop fallback other compilers
  take. A plug-in's compiler already took most of these loops four at a
  time, so there a dense pedalled phrase costs about a tenth less (GCC 13:
  38 to 33 % of one core; Clang 18: 36 to 32 %). Reason's compiler takes a
  loop one float at a time unless the source says four: built the way it
  builds (no vectoriser, no builtins), the same phrase costs 73 % of a core
  before and 33 % after, a melody 14 % and 8 %. Those are 30 s renders on a
  development machine (an Intel Xeon at 2.1 GHz), not Reason's meter.
- **A new instance is ready sooner.** Designing the five pianos took half a
  second there, half of it asking the library for the same powers and
  exponentials again and again; they are taken once, the tables come out
  the same to the bit, and it takes a fifth of a second.
- **Nothing on the heap asks for more than a double's alignment.** The
  Rack's allocator promises 8 bytes, and code that trusts 16 or 32 faults
  on x86 there. The engine's members no longer ask.
- **Against the recordings**
  ([grand](Docs/validation/grand-tuner-ladder-benchmark-2026-11-13.md);
  [against the shipping 2.11.0](Docs/validation/grand-since-shipping-benchmark-2026-11-13.md)):
  the benchmark's tuning score moves the wrong way, 2.13 to 2.20 cents on
  the notes 1.0.0 fitted and 2.22 to 2.32 on the others, all of it in the
  bass (2.68 to 2.85 and 3.29 to 3.52); four single-note scores are worse:
  A0's tuning, 4.9 to 5.6 cents on both sets, A1's partials, 10.4 to 10.9
  dB, and F♯3's rise, 3.1 to 5.4 ms. That score is the mean over a note's
  first thirty partials, and the concert grand's bass strings are 26 to
  53 % less stiff than the Salamander's from A0 to C2 (Known gaps): with
  the fundamental nearer the recording's, the partials above it stand
  further under. Everything else moves by 0.03 or less. The
  [upright](Docs/validation/upright-tuner-ladder-benchmark-2026-11-13.md)
  against the Helsinki recordings: its tuning goes from 3.36 to 3.43
  cents on the fitted notes and 3.41 to 3.55 on the others, its bass's
  from 4.77 to 5.22 and 4.02 to 4.12, and its bass's partials 0.2 to 0.3
  dB further off; seven single-note scores are worse, all at C1, D♯1 and
  C2 (their tuning by 0.6 to 1.0 cents, C1's and C2's partials by 0.8 to
  0.9 dB, D♯1's rise, 10.6 to 19.4 ms, and decay). Nothing above the bass
  moves but the middle's tuning on the unfitted notes, 2.08 to 2.29
  cents.

### 2.12.0 — 2026-11-13 — the image a spaced pair hears

The close pair's image is wider and its bass holds together, as the recorded
grand's does; every pair's image changes. The panel and the saved state are
2.11.0's; a 2.11.0 session opens as saved. Every piano sounds different
through every pair, with each piano's level pinned again.

- **The phase between a pair's two microphones is the sound field's.** The
  model's board is one smeared plate whose modes are exact: every second
  one is odd across the board's middle and reaches two microphones either
  side of it exactly out of phase, in the bass too. 2.11.0 held those to
  70 to 90° and left the others as they fell, half of them in step. Each
  microphone now keeps the level it hears of a mode, and the angle between
  the two is what the sound field at a pair gives in the mean: for the
  board's own sound sin(kr)/(kr), r the most that the two paths from one
  point of the board can differ (van Cittert–Zernike); for the room's
  sin(kd)/(kd) across the spacing d (Cook and others 1955), times what the
  two patterns share; each weighed by how much of it the pair hears. A
  mode keeps the side its own phase fell on, and the turn is shared
  between the two microphones. Nothing in it is fitted to a recording.
- **Beside the recorded pair.** Over 150 of the Salamander's notes
  (`Tools/measure_pair_image.py`: 30 pitches at five layers) the
  recording's two channels are 0.79, −0.17, 0.05 and 0.08 alike in the
  octaves at 125, 250, 500 and 1000 Hz, each within 0.04. The close pair
  gives 0.78, 0.01, −0.05 and 0.08; 2.11.0 gave 0.57, 0.30, 0.27 and 0.17.
  Over everything above 20 Hz a note is 0.22 alike recorded, 0.15 now and
  0.40 in 2.11.0, so its mono sum holds 2.1, 2.4 and 1.5 dB less than its
  two channels.
- **Every pair in mono.** On three phrases the concert grand's close pair
  sums to mono 1.9 to 2.5 dB under its two channels (2.11.0 1.3 to 1.6),
  the XY pair 0.3 to 0.5 (0.6 to 0.9), the live pair 1.1 to 2.2 (1.1 to
  2.1) and the distant pair 2.5 to 3.2 (1.8 to 2.8), where two unrelated
  channels stand 3.0 under; the upright's close pair 2.4 to 3.0 (1.6 to
  1.8). No pair's phrase sums out of phase: the least alike, the distant
  pair's, reads −0.04.
- **Levels.** The keys' level table is written again and each piano's
  output scale pinned to it. Bar Piano's two pairs stand 1.6 dB higher
  (0.72 and 0.96): with the new image its typical playing read −11.4 VU
  where every preset is held near −9.
- **Against the recordings**
  ([grand](Docs/validation/grand-pair-image-benchmark-2026-11-13.md)): the
  benchmark's stereo balance stands 4.79 dB from the Salamander's on the
  notes 1.0.0 fitted (5.03) and 4.96 on the others (5.15). Its other
  stereo score reads how strongly two channels are related, not in which
  sense, and does not move (0.20 and 0.18; 0.20 and 0.19). Further off:
  the middle register's partials, 7.48 dB on the fitted notes (6.46) and
  7.05 on the others (6.52), and with them its attack, early and sustained
  spectra by 0.2 to 0.7 dB; the bass's level by 0.2 to 0.3 dB and the
  treble's stereo balance by 0.1 to 0.4 dB; the rise on the fitted notes,
  14.2 ms (13.3); 89 single-note scores, the largest C1's rise, 35.0 ms
  (12.0), then C3's, F♯4's and A3's. How much of that is the change and
  how much is chance is not told apart: 2.11.0 with nothing changed but the draw of its
  room's phases
  ([control](Docs/validation/grand-room-draw-control-2026-11-13.md)) moves
  the same scores as far: the middle's partials on the unfitted notes from
  6.52 to 7.36 dB, the stereo balance on the fitted notes from 5.03 to
  5.97, and 103 single-note scores worse. The law is drawn when the piano
  is designed and costs no CPU while it plays.
- **The upright against the Helsinki recordings**
  ([report](Docs/validation/upright-pair-image-benchmark-2026-11-13.md),
  run with 2.13.0's): its stereo balance stands 6.43 dB off on the fitted
  notes (6.62) and 6.03 on the others (6.21). Further off: its attack,
  7.65 dB (7.50) and 7.68 (7.33), its early spectrum on the unfitted
  notes, 9.08 (8.70), its noise, 9.80 (9.66) and 8.66 (8.49), the
  treble's partials on the fitted notes, 5.80 (5.35), and 58 single-note
  scores, the largest D3's rise, 79 ms (68), and the stereo balance of
  D7, C3 and D4, 7 to 12 dB (3 to 7). Those recordings are a coincident
  ribbon pair, so they score the upright's tone and level and not a
  spaced pair's image; as on the grand, a change of the phases alone
  moves single notes this far.
- **Tried and left out** (`Docs/decisions.md`): the whole turn given to
  one microphone; each mode put on whichever side was nearer, which took
  the bass apart (0.56 alike at 125 Hz); and the angle smoothed over a
  third of an octave instead of set mode by mode (0.38 alike at 250 Hz).

### 2.11.0 — 2026-11-12 — bass strings that beat each their own way

A held bass chord no longer sweeps like a phaser. The panel and the saved
state are 2.10.0's; a 2.10.0 session opens as saved. Every piano's wound
strings sound different, and the plain strings play as in 2.10.0, up to
0.25 dB louder with each piano's level pinned again.

- **Each wound string strays on its own.** A real string's partials stray
  from the ideal stiff string's series: the Salamander's bass partials
  stand 1.54 cents (median, A0 to B2) off the best stiff-string fit,
  2.10.0's 0.40. 2.10.0 drew that small stray once for a key, so the
  strings of a unison stood one ratio apart at every partial, each partial
  beat at a rate in proportion to its frequency, and together they swept
  like a flanger. Each wound string's partials now stray 1.5 cents (one
  standard deviation) their own way from the second up; the plain strings
  keep the shared stray. Measured as the recording is
  (`Tools/measure_partial_stray.py`, every third key from A0 to B2 at two
  layers): the stray 1.31 cents; on the partials within 20 dB of the
  strongest, how far each one's beat rate lies off its neighbours' 0.25
  (2.10.0 0.12, the Salamander 0.20), and how deep they swing 2.7 dB
  (1.4; the Salamander 2.0).
- **Against the recordings**
  ([grand](Docs/validation/grand-wound-stray-benchmark-2026-11-12.md),
  [upright](Docs/validation/upright-wound-stray-benchmark-2026-11-12.md)):
  the grand's bass decay stands 2.46 dB/s from the Salamander's on the
  notes 1.0.0 fitted (2.66) and 2.28 on the others (2.42), and its tuning
  on the fitted notes 2.12 cents (2.15). Further off: the bass's envelope,
  3.62 dB on the fitted notes (3.26) and 3.04 on the others (2.78), its
  beats now landing where the recording's do not; 12 single-note scores,
  at C1, A1 and C2, the largest C1's rise on the notes 1.0.0 never fitted,
  12.0 ms (4.1), and C2's envelope, 7.8 dB (5.5). The upright's decay
  stands 4.70 dB/s from the Helsinki's on the notes 1.0.0 never fitted
  (5.24) and its tuning 3.44 cents (3.67); 6 single-note scores are worse,
  at A1, A2 and C3, the largest A2's envelope and noise by 1.0 dB. The
  strays are drawn when the piano is designed and cost no CPU while it
  plays.
- **Tried and left out.** A smaller stray: at 1.0 and 0.75 cents the
  strong partials swing 2.4 and 2.3 dB, nearly as deep, so how deep they
  swing is not the stray's size (`Docs/decisions.md`).

### 2.10.0 — 2026-11-12 — a heavier bass, from the board beside its modes

The bass and the low middle are fuller, and how a note dies away comes from
the board and the bridge instead of a curve fitted to one recorded piano.
The panel and the saved state are 2.9.0's; a 2.9.0 session opens as saved,
and every piano sounds different.

- **What the board gives beside its modes.** The model's board is one
  smeared plate, whose few lowest modes take less from the strings than a
  ribbed board with its bridge does: between two of them a partial died as
  fast as its neighbours but reached the air a tenth as strong. That rest
  now radiates about the bridge through one filter per piano, from the
  board's lowest mode (50 Hz on the concert grand, 101 Hz on the baby
  grand) to where it falls past half (510 to 680 Hz), and only once the
  string's wave has reached the bridge. Against three reference grands (a
  commercial modelled piano's American, German and Japanese grands, the
  owner's renders) the concert grand's partials from 56 to 80 Hz stand
  2.7 dB under their median, where 2.9.0's stood 9.5 under, and from 112
  to 160 Hz 0.2 dB over (3.7 under); from 40 to 56 Hz they now stand
  5.2 dB over (0.6). The upright's bass rises by 5 to 10 dB and stays 7 to
  10 dB under those grands'.
- **The bridge between the strings and the board.** 2.9.0 held each key's
  pull on the board to a curve fitted to the Salamander's decay. That
  curve is gone: the strings meet the board through the bridge, a maple
  beam whose own impedance stands in their way, lighter from C5 to the top,
  and the board under it is evened as before to between 0.7 and 1.5 times
  an endless plate's. The strings' sideways motion, the aftersound, is set
  again for it.
- **Each piano's description** now holds its board (its mass and its two
  bending stiffnesses), its bridge (its mass and how it narrows) and where
  its hammers strike: what a piano from another maker would change. The
  five share one set today, typical values, since nothing measured tells
  one maker's board from another's.
- **The microphone pairs** were balanced on the board's modes alone, and the
  new sound beside them adds 0.2 dB to the concert grand's close pair and
  up to 1.3 dB to the others. The voicing now sets each pair's scale at the
  close pair's level without the room, averaged over the keys, and pulls a
  key down as far as up, 15 dB (the Studio Grand's G♯3 needed 14 in one
  mix).
- **Against the recordings**
  ([grand](Docs/validation/grand-board-beside-benchmark-2026-11-12.md),
  [upright](Docs/validation/upright-board-beside-benchmark-2026-11-12.md)):
  on the notes 1.0.0 never fitted, the grand's partials stand 7.4 dB from
  the Salamander's (7.7 in 2.9.0), its decay 3.3 dB/s (3.8), its first
  half second 6.0 dB (6.3), its envelope 3.9 (4.2) and its rise 11.9 ms
  (12.7); on the notes 1.0.0 fitted, its rise 13.2 ms (15.0). Further off:
  its level by register, 2.6 dB (2.1), because the top octave now plays
  about 3.2 dB louder beside the middle than the recording's (0.5 quieter
  in 2.9.0); the onset of A0 to C2, up to 60 ms later at some layers; its
  attack by 0.06 dB, and on the notes 1.0.0 fitted its tuning by
  0.08 cents. 108 single-note scores are worse. The upright's partials
  stand 7.6 dB from the Helsinki's (8.1), its sustain 10.0 dB (10.6) and its rise 9.1 ms (13.1); on the
  notes 1.0.0 fitted the bass's rise is 10.7 ms (22.4). Further off: its
  stereo balance, 6.2 dB (5.7), and on the notes 1.0.0 fitted its tuning,
  3.4 cents (3.3), and attack, 7.5 dB (7.3); 72 single-note scores are
  worse. The CPU is 2.9.0's within the development machine's noise.
- **Tried and left out.** A board of 1.0e3 kg/s, under half a measured
  board's impedance: whole notes from A1 to A3 died
  too fast (C3 at 12.3 dB/s, the Salamander's 7.1). Weighing each partial
  by what the board leaves out of it: a bass note then sounded before its
  string's wave had reached the bridge. A radiation rising to the treble,
  the ribs' stiffness above their spacing, and tuning a key by its first
  six partials: each put the recordings' notes further off on four layers
  (`Docs/decisions.md`).

### 2.9.0 — 2026-11-12 — a Studio Grand, and the pedal's whisper

A fifth piano, and the strings answer the pedal itself. The saved state is
2.8.0's with one more choice of Piano; a 2.8.0 session opens as saved, and
the four older pianos' notes are 2.8.0's sample for sample until the pedal
goes down.

- **Studio Grand**, 2.0 m: the size of the grand the benchmark's recordings
  are of. Its bass strings' length (1.60 m at A0) and the key where plain
  steel begins (B2) are set against those recordings' inharmonicity below
  C4, which the model's then stands within a factor of 0.75 to 1.54 of,
  note by note; the rest is typical of the size. It is the last choice of
  Piano, and the Studio Grand preset, which played the parlor grand, plays
  it. Against the recordings it is no nearer than the Concert Grand
  overall: on the notes 1.0.0 never fitted its partials stand as far
  (7.7 dB), its tuning, decay and envelope a little nearer (2.0 cents,
  3.7 dB/s, 3.9 dB against 2.2, 3.8 and 4.2), and its attack, sustain,
  stereo balance and rise further (the rise 20 ms against 13), with 221
  single-note scores worse
  ([benchmark](Docs/validation/studio-grand-benchmark-2026-11-12.md)).
- **The pedal's whisper.** A damper's felt lets its strings go as it
  lifts, and they ring: the sustain pedal alone now sets the open strings
  whispering, less for a pedal let down slowly, scaled by Sympathetic and
  silent at 0. It is set beside the engine's pedal knock as the
  Salamander's two pedal-down takes hold it from 300 Hz to 1 kHz; the
  takes' low ring, 25 to 35 dB stronger under 150 Hz, is not there. It
  costs nothing while notes sound; pressed on a silent piano the pedal
  wakes the model until the whisper has died.
- **Tried and left out.** A brighter radiation above 6 kHz, for the top
  end loud notes lack: on four layers the partials moved by 0.13 dB at
  most either way, the bass's noise on the fitted notes 1.0 dB further off
  and the middle's on the others 0.5 dB nearer.

### 2.8.0 — 2026-11-12 — how a grand's upper notes die away

On the three grands a note from middle C up falls away as the recorded
grand's does, where it held on too loud after its first second. The panel
and the saved state are 2.7.0's; a 2.7.0 session opens as saved and the
grands' notes from C4 up ring differently. The upright is 2.7.0's, sample
for sample.

- **The unisons** of a grand stand closer together up the keyboard: the
  spread Detune sets is whole up to B3 and narrows to half from C5 up. A
  tuner sets a unison by its beats, which the same cents make faster the
  higher the note. With the whole spread everywhere the first partial of
  the Salamander grand's notes from C5 up stood 7 to 8 dB over the
  recorded one 1 to 1.5 s after the blow; it stands 1.0 to 1.4 dB over.
  The upright keeps the whole spread: narrowed, its decay stood further
  from the Helsinki upright's.
- **Against the recordings**
  ([grand](Docs/validation/grand-unison-spread-benchmark-2026-11-12.md)):
  on the notes 1.0.0 never fitted, the grand's decay stands 3.8 dB/s from
  the Salamander's (4.2 in 2.7.0), its sustain 7.9 dB (8.2), its envelope
  4.2 (4.4) and its partials 7.7 (7.9); its tuning is 2.2 cents off (2.1).
  The other scores moved by less than 0.05. 23 single-note scores are
  worse, listed in the report.

### 2.7.0 — 2026-11-12 — a denser room, and a bridge with length

The room no longer rings like a spring after a short note, and a key's
colour stands closer to its neighbours'. The panel and the saved state are
2.6.0's; a 2.6.0 session opens as saved and every key sounds a little
different.

- **The room** is sixteen delay lines mixed by a Hadamard matrix where it
  was eight under a Householder reflection, and the case's knock passes
  three allpass sections before it enters. Its echoes grow dense in 130 to
  180 ms where they took 310, and its level is kept. Under a treble note
  the knock's tail from 280 to 710 Hz stands 19, 24 and 37 dB under its
  peak 100, 150 and 300 ms on, where the recording's stands 21, 24 and 36
  and 2.6.0's stood 21, 29 and 39.
- **The bridge** hands a plain string's force to the soundboard along its
  own length, half its bending wavelength at each board mode, where every
  string drove the board at a point. Every key is voiced again for it, and
  a key may now be pulled 15 dB onto the even scale (12 before).
- **The sustain pedal** stops a little higher (0.695 of its travel, was
  0.7): with the new bridge a chord let go under it rang longer than the
  owner chose, and this brings it back (60 dB in 11.1 s on the concert
  grand and 9.2 s on the upright, where 2.6.0 took 10.7 and 10.2).
- **Against the recordings**
  ([grand](Docs/validation/grand-room-bridge-benchmark-2026-11-12.md),
  [upright](Docs/validation/upright-room-bridge-benchmark-2026-11-12.md)):
  on the notes 1.0.0 never fitted, the grand's level difference between
  the channels stands 5.3 dB from the Salamander's (5.7 in 2.6.0), its
  level 2.1 (2.5), its first half second 6.3 (6.5), its noise 6.7 (7.0),
  its attack 6.3 (6.4) and its partials 7.9 (7.9): 7.0 (7.1) in the middle
  and 7.2 (7.5) from C6 up, but 9.9 (9.5) in the bass. Its rise is 12.7 ms
  off (12.2). The upright's partials stand 8.1 dB off (8.6) and its noise
  8.9 (9.2); its tuning 3.6 cents (3.1), its level difference between the
  channels 5.7 dB (5.1) and its sustain 10.6 (10.4) are further off. 71
  single-note scores of the grand and 29 of the upright are worse, listed
  in the reports.

### 2.6.0 — 2026-11-11 — what rings under a treble note

From A5 up something rings on under a note after the blow, as it does on the
recorded grand. The panel and the saved state are 2.5.0's; a 2.5.0 session
opens as saved and its top two and a half octaves sound different.

- **The case in the room**: the knock the blow gives the frame and the case
  (2.4.0) reached the microphones only through the board, and died away
  under a treble note twice as fast as on the Salamander grand. The room
  now hears it as well: from 280 to 710 Hz it stands 21 and 39 dB under its
  peak 100 and 300 ms on, where the recording's stands 21 and 36 and
  2.5.0's stood 28 and 47. Keys below A5 are as they were.
- **Against the recordings**
  ([grand](Docs/validation/grand-case-ring-benchmark-2026-11-11.md),
  [upright](Docs/validation/upright-case-ring-benchmark-2026-11-11.md)):
  on the notes 1.0.0 never fitted, the grand's first half second stands
  6.5 dB from the Salamander's in third octaves (7.0 in 2.5.0), its attack
  6.4 (6.6) and the noise between its partials 7.0 (7.5); from C6 up 7.9
  (9.6), 7.2 (7.8) and 7.5 (9.1). The upright's stand 9.0 (9.3), 7.4 (7.6)
  and 9.2 (9.5). The other scores moved by 0.1 or less. Two single-note
  scores of the grand and one of the upright are worse, listed in the
  reports.
- **The benchmark's noise score** counted a render's partial that stood off
  the recording's twice, as a missing partial and as noise; it is now left
  out of the noise. 2.5.0's noise reads 7.5 dB by it (7.6 before) and the
  upright's 9.5 (9.7).

### 2.5.0 — 2026-11-11 — the string scale

The strings are as stiff as the recorded pianos' are, so a note's upper
partials sit where a real piano's do. The panel and the saved state are
2.4.0's; a 2.4.0 session opens as saved and sounds different.

- **Strings of the measured stiffness**: the plain strings were 10 to 100 %
  stiffer than the Salamander grand's and the Helsinki upright's, which put
  middle C's twentieth partial 18 cents sharp of the recorded note's and
  C3's thirtieth 37 cents. The plain strings now keep their length down to
  the break and the wound strings have their own run to A0; the concert
  grand's inharmonicity stands within 8 % of the Salamander's from C3 to
  F♯6. The tuner's stretch follows the new partials.
- **Against the recordings**
  ([grand](Docs/validation/grand-string-scale-benchmark-2026-11-11.md),
  [upright](Docs/validation/upright-string-scale-benchmark-2026-11-11.md)):
  on the notes 1.0.0 never fitted, the grand's partials stand 7.9 dB from
  the Salamander's (8.2 in 2.4.0, their first move since 2.0.0) and its
  tuning 2.1 cents (3.2); the upright's 8.4 dB (9.6) and 3.2 cents (4.3).
  The other scores moved by 0.2 or less. 13 single-note scores of the grand
  and 11 of the upright are worse, all listed in the reports.
- Keys re-voiced and each piano's typical playing re-pinned to −9 VU.

### 2.4.0 — 2026-11-11 — the key presses

No two presses of a key sound alike, the thump under a note is the action
catching the hammer, and the top octave is set against the recordings. The
panel and the saved state are 2.3.0's; a 2.3.0 session opens as saved and
sounds different.

- **Key noises that vary**: a key landing or coming back, a damper and the
  pedal were the same sound every time. Each knock now draws its own level,
  each of its body modes a level and a phase, and its click a rise and a
  level in each band: two returns of one key differ by 1.4 to 1.9 dB and
  are 0.60 to 0.75 alike, where the Salamander grand's neighbouring keys
  differ by 1.5 dB and are 0.56 alike.
- **Two knocks under a note**, where one thump came with the blow. Recorded
  notes hold a thump under 180 Hz that comes 14.5 to 22 ms after the onset,
  later the softer the note: the action catching the hammer on its way
  back. The model's arrives within 4 ms of the Salamander's at seven
  velocity layers and stands within 4 dB of it in the median from C4 to C8
  (single keys up to 14 dB off), and no two catches are alike. Above 180 Hz
  a knock comes with the blow, from A5 up only, where the strings end on the
  frame's capo d'astro bar: 2 to 4 dB over the recording's from A6 to C8.
  Nothing precedes a bass note any more.
- **The top octave**: the hammers above C5 are harder (by three quarters of
  a decade at C8), the bridge holds the top strings in full, and they lose
  more on their own. The fundamentals of C7, F♯7 and C8 fall 28 to 35 dB in
  their first 300 ms, where the Salamander's fall 21 to 36 and 2.3.0's fell
  8 to 15; a soft note's stands 9 to 17 dB under a mezzo-forte one's, where
  the Salamander's stands 8 and 2.3.0's stood 12 to 20.
- **The room in the close pair**: what a treble note leaves from 280 to
  710 Hz, 300 ms after the knock under it, stood 67 dB down; it stands 47,
  the Salamander's 36. Room still sets how much.
- **The upright's thump** is set against a recorded upright (MAPS,
  ENSTDkCl): within 3.1 dB of it in three bands at three velocities.
- **Level**: each piano's typical playing stays at −9 VU.
- **Against the recordings**: on the Salamander grand's notes 1.0.0 never
  fitted, the attack is closer (7.8 to 6.6 dB), the first half second (8.1
  to 7.0), the noise between the partials (9.3 to 7.8), the sustain (8.7 to
  8.4) and the rise (15 to 13 ms); from C6 up the first half second moves
  from 12.7 to 9.6 dB and the partials from 9.0 to 7.5. Further off: the
  tuning (2.8 to 3.2 cents), the decay (3.7 to 4.1 dB/s; from C6 up 5.3 to
  7.0), the envelope (4.2 to 4.6 dB) and the bass's partials (8.6 to
  9.7 dB), the price of the room in the close pair. 106 single-note scores
  are worse, where 2.3.0 had six: the furthest F♯3's rise (41 to 51 ms),
  C8's decay (7.8 to 15.4 dB/s) and sustain (18.8 to 22.4 dB) and A3's
  noise (7.4 to 10.6 dB)
  ([report](Docs/validation/grand-key-presses-benchmark-2026-11-11.md)). On
  the Helsinki upright's the attack (8.5 to 7.5 dB), the first half second
  (10.2 to 9.1) and the noise (11.2 to 9.8) are closer and the partials
  further off (8.6 to 9.6 dB); 39 single-note scores are worse, the furthest
  D♯1's rise (38 to 50 ms) and E7's decay (3.6 to 11.6 dB/s)
  ([report](Docs/validation/upright-key-presses-benchmark-2026-11-11.md)).

### 2.3.0 — 2026-11-11 — the open strings

The strings whose dampers are off answer a blow as recorded pianos' do. The
panel and the saved state are 2.2.0's; a 2.2.0 session opens as saved and
sounds different.

- **Under the pedal**: a blow now moves the iron frame the strings end on,
  and that sets every open string ringing. Between a note's partials the
  parlor grand held 25 dB less than the Yamaha C3's pedal-down takes; it
  holds 6 to 8 dB less.
- **The top strings**, which have no dampers, ring under every note: 40 dB
  too quietly before, within 3 dB of the Salamander grand's under a forte
  note from C5 to F♯7. They ring longer too (about 28 dB/s where they died
  at 35 to 80; the recording's take 8 to 35), since a unison out of tune
  loads the bridge once, not once a string.
- **Level**: each piano's typical playing stays at −9 VU.
- **Against the recordings**: on the Salamander grand's notes 1.0.0 never
  fitted, the first half second is closer (8.9 to 8.1 dB, from C6 up 15.4 to
  12.7), the noise between the partials (9.9 to 9.3), the sustain (9.1 to
  8.7) and the attack (8.1 to 7.8); the partials are 0.04 dB further off.
  Six single-note scores are worse, five of them the channels' likeness at
  C8, F♯7 and D♯7
  ([report](Docs/validation/grand-open-strings-benchmark-2026-11-11.md)). On
  the Helsinki upright the attack, the first half second and the noise are
  closer by 0.1 to 0.3 dB; on the notes 1.0.0 never fitted the partials (8.5
  to 8.6 dB) and the decay (5.6 to 5.7 dB/s) are further off, and two
  single-note scores are worse
  ([report](Docs/validation/upright-open-strings-benchmark-2026-11-11.md)).

### 2.2.0 — 2026-11-11 — an even scale

The keys are voiced. The panel and the saved state are 2.1.0's; a 2.1.0
session opens as saved and sounds different.

- **Even keys**: a board answers each frequency in its own way, so 2.1.0's
  keys came out of the microphones 2.2 to 2.8 dB apart from one to the next
  on average, single keys 7 to 11 dB off the line through the keyboard. Each
  key's strings now pull on the board by what puts the key on that line in
  the microphone mix that is set: neighbours stand 0.3 to 0.4 dB apart at
  the default Lid and Soundboard, in single pairs and in mixes, and 0.9 to
  1.6 dB at other Lid and Soundboard settings (2.0 to 2.8 dB before).
- **Level**: each piano's typical playing is pinned to −9 VU again.
- **Against the recordings**: the loudness error across the Salamander
  grand's notes falls from 3.4 to 2.5 dB on the notes 1.0.0 never fitted
  (3.7 to 2.7 dB on the fitted ones) and the noise between the partials from
  10.1 to 9.9 dB; no other score moves by more than 0.2. 21 single-note
  scores are worse, the furthest F♯4's rise (16 to 22 ms) and noise (5.7 to
  7.4 dB) and the levels of D♯7 and A5 (by 1.6 to 1.7 dB)
  ([report](Docs/validation/grand-even-scale-benchmark-2026-11-11.md)). On
  the Helsinki upright the level error falls from 5.0 to 4.3 dB on the
  fitted notes; on the 21 notes 1.0.0 never fitted the noise is further off
  (11.0 to 11.4 dB) and the rise (12.6 to 13.0 ms), and 15 single-note
  scores are worse, the furthest F♯4's rise (1.7 to 8.5 ms)
  ([report](Docs/validation/upright-even-scale-benchmark-2026-11-11.md)).

### 2.1.0 — 2026-11-11 — velocity, the stereo image and a closer fit

The physical model fitted closer to the recordings. The panel and the saved
state are 2.0.0's; a 2.0.0 session opens as saved and sounds different.

- **Velocity**: the hammer's speed now follows the velocity, so that at
  Dynamics 0.5 the notes' levels stand within 2 dB of the Salamander grand's
  sixteen layers from velocity 31 up and 2.6 dB under them below it.
  2.0.0's speeds were even in dB, which left its soft and medium notes
  2.5 dB too quiet and its hardest 4.5 dB too loud against those layers.
  Dynamics spans 10 dB at 0, 25 dB at 0.5 and 40 dB at 1.
- **Felt**: the felt stiffens more steeply under a harder blow, fitted to
  the same layers, so soft notes are darker and hard ones brighter. Hammer
  and the practice felt cover half as many decades again, which keeps what
  each did to the tone.
- **Stereo image**: wider. A microphone pair's channels may now be up to a
  quarter turn out of step at each mode of the board, where 2.0.0 held them
  within 70°: on the first demo's phrase the channels' correlation is 0.33
  where it was 0.49, and each pair still sums to mono (Close 0.33, XY 0.67,
  Live 0.31, Distant 0.06).
- **Top end**: the board radiates fully up to 6 kHz, where 2.0.0's began to
  fall at 3 kHz. On the first demo's phrase the concert grand holds 3.6 dB
  more in the 2 kHz octave, 3.7 dB at 4 kHz and 7.1 dB at 8 kHz.
- **Treble sustain**: the bridge takes less from the strings between D♯3 and
  D6, so the upper keys ring longer.
- **Level**: each piano's typical playing is pinned to −9 VU again.
- **Against the recordings**: closer to the Salamander grand than 2.0.0 on
  ten of the benchmark's twelve scores, on the notes 1.0.0 never fitted
  (partial levels 11.7 to 8.2 dB, decay 5.5 to 3.7 dB/s, sustain 10.9 to
  9.1 dB). Its two stereo scores did not improve (the channels' level
  difference 5.4 to 5.6 dB, their correlation 0.21 as before), and 97
  single-note scores are worse, C3's rise the furthest (19 to 57 ms)
  ([report](Docs/validation/grand-velocity-stereo-benchmark-2026-11-11.md)).
  The upright is benchmarked against the Helsinki recordings for the first
  time, and there the change is mixed: on the notes 1.0.0 never fitted the
  partials (8.8 to 8.4 dB), the tuning (6.1 to 4.7 cents) and the envelope
  are closer, and the attack (7.7 to 8.5 dB), the first half second, the
  sustain (9.9 to 10.8 dB), the decay, the noise between the partials and
  the rise are further off
  ([report](Docs/validation/upright-velocity-stereo-benchmark-2026-11-11.md)).

### 2.0.0 — 2026-11-11 — a physical piano

The strings, hammers, soundboard and microphones are a new engine, written
from nothing: a physical model in place of 1.x's partials fitted from
recordings of five pianos. The action's noises, the pedals, the keyswitches
and the output stage are 1.0.0's.

- **Four pianos**: Concert Grand (2.74 m), Parlor Grand (1.86 m), Baby Grand
  (1.50 m) and Upright (1.25 m), each a string scale, hammers, soundboard and
  case of its size. The five measured pianos and their part-by-part builds
  are gone.
- **The piano's controls**: Hammer (soft to hard felt), String age, Detune
  (the unisons), Stretch (the tuner's), Dynamics (the span from the softest
  to the hardest blow), Lid, Soundboard, Sympathetic, Duplex and a Practice
  felt. Brightness, Resonance, Stiffness, Unisons, Ring, Quality and Tube Mic
  are gone.
- **Four microphone pairs**, each with its own level: Close (over the
  hammers), XY (at the lid), Live (in the room) and Distant (across it), and
  a Room control for the pairs that hear the room.
- **Twelve factory presets** for the new pianos in the old ones' program
  slots, six under the names they had; four demo phrases are renamed for
  them.
- **A full sustain pedal** rings about as long as the one chosen by ear on
  2026-10-30: a chord let go under it falls 60 dB in 9.6 s on the concert
  grand and 10.4 s on the upright.
- **Sessions**: a 1.x session opens with its Output, Width, Tuning, Felt
  mute, Mechanics and pedals as saved, its Brightness as Hammer and its
  Resonance as Sympathetic, on the Concert Grand (the Upright where its
  strings were mostly the Helsinki upright's) with the other new controls at
  their defaults. It does not sound as it did. The plug-in's identifiers are
  unchanged.
- **CPU**: the eight demos take 6 to 13 % of one core on a development
  machine; there is no Quality setting.
- **Against the recordings**: further from the Salamander grand than 1.0.0 on
  every score, since 1.0.0 was fitted to it and 2.0.0 is fitted to no one
  recording ([report](Docs/validation/grand-recording-benchmark-2026-11-11.md)).
  The upright is not yet benchmarked against its recordings.

### 1.0.0 — 2026-11-10 — the first release, and the last of the modal engine

0.4.38's engine, unchanged: partials fitted from recordings of five pianos.
Its forty versions from 0.2.0 are in the
[release history of 1.x](Docs/release/release-history-1.x.md), and
[how that engine worked](Docs/research/modal-engine-1.0.0.md) is kept beside
it.

## Downloads

<!-- build-download-begin -->
**[Download main build 245](https://github.com/protocodus/virtual-instrument-keyra/actions/runs/50262067571/artifacts/17215248440)**, built from [`f118fee6a4c3`](https://github.com/protocodus/virtual-instrument-keyra/commit/f118fee6a4c3e66321213023c1055ab1cddce50d). It holds the macOS, Windows and Linux packages, `SHA256SUMS` and `BUILD.txt`.
<!-- build-download-end -->

---

## How it works

### The piano model

`Source/DSP/PianoModel.cpp` is the piano. Nothing in it is a recording or a
table fitted note by note: a piano is a description (its `Design`, a string
scale and the constants beside it) and the controls. The papers each part
follows are cited beside the code.

**Strings.** Each string is the modes of a stiff, lossy string hinged at both
ends, partial k at k f0 √(1 + B k²) (Fletcher 1964), up to 160 partials in
the bass and three at C8. The scale is built from each piano's size: speaking
lengths that double a little less than every octave down from C8's 51.5 mm,
no plain string longer than 0.87 of A0's, the wound strings running from
there to A0's length on a bridge of their own (set against the
inharmonicity the Salamander grand's and the Helsinki upright's partials
give), plain steel wire from 0.775 mm at the top to
1.125 mm at the break, copper-wound strings below it, one string a key at
the bottom, then two, then three. Tension, mass and inharmonicity follow from
those (B is 0.00028 at the concert grand's middle C and 0.00031 at the baby
grand's). Every partial loses by the string's own damping, which rises with
frequency, and by what the bridge takes from it.

**Hammers.** A hammer is a mass on felt that stiffens as it is compressed and
gives way while it is held: Stulov's hysteretic felt, whose memory of its
compression lasts, on a grand, 90 microseconds at middle C and less up the
scale (2.28.0 gave it 260, which left the treble harsh; 2.29.1; the upright
keeps 260, which its recordings favour), its hammers given at C2, C4 and C7 as
Chaigne and Askenfelt's three are and carried across the keys (Stulov's own
measured hammers were tried and left: their soft layers stood 20 dB too
bright). The blow is solved against the motion it gives the string at the
strike point with four-times oversampled Velocity-Verlet integration (`2×` at `88.2–96 kHz`)
for as long as they touch, the string giving under the felt by the modes the
engine keeps and, as a spring, by those above them (3.7.0), plus flexural hammer-shank modes and a deterministic
felt-on-wire impact noise burst at string contact, so a hard blow is brighter because the felt is stiffer under it. A key
struck again meets its string as it moves: the contact starts from the mean
of the unison's motion at the strike point, and the felt's force is added to
what rings. The hammers' stiffness and
the strings' losses are fitted to notes of one recorded grand (Jon Meyer's
"Steinway Grand" for Decent Sampler, from the owner's reference set); the
upright's stiffness to eleven forte notes of a recorded upright (MAPS,
ENSTDkCl). How steeply the felt stiffens is fitted to the Salamander grand's
sixteen velocity layers, with the force kept where the felt is 1 mm in.

**Velocity.** The hammer's speed is 5 m/s times the velocity to a power
that Dynamics sets: 1 at 0.5, where the notes' levels stand within 2 dB of
the Salamander's layers from velocity 31 up (2.6 dB under them below it) and
within 2 dB of a Disklavier's notes (MAPS, ENSTDkCl). The softest key still
strikes: the law's speed adds, as an energy, to a slowest blow of 0.2 m/s on
a grand's bass (what a hammer needs to rise the last 2 mm from the let-off,
an estimate from regulation practice) and 0.28 on the upright's, rising to
0.95 m/s at the top key, which holds velocity 1 some 21 to 23 dB under
velocity 64 on every key of every piano (measured on the model's own keys:
the treble's felt gives soft blows less than a voiced hammer does, Known
gaps). The top velocities fly faster than that, by the eighth
power of the velocity: 4 % at 96, 13 % at 112 and 35 % at 127, a blow of
6.75 m/s, from middle C up; below it the rise fades with the key to none at
A0 (5.7 m/s at C2, 5.0 at A0), which the owner chose by ear against the
recorded bass (2.22.0). That fortissimo is the owner's choice by ear and
harder than the recorded grand's hardest layer (Known gaps).

**Repeated strikes.** A player's touch varies around the intended velocity.
The spread starts at 2.17 dB of hammer speed and tapers to zero at MIDI 1
and 127. Each strike gets its own independent draw, even in a fast run on
one key. Resetting the engine restarts the same sequence of variations.

For strokes 4 to 180 ms apart, Keyra estimates how far the hammer has
returned since leaving the strings and how far the key has risen since the
last finger lifted. The key can rise while the pedal holds the damper up.
The model uses separate return times for a held and a released key, and
allows a grand's repetition lever to reset after partial lift. These are
[estimates from the action experiment](Experiments/docs/STRIKE_REPETITION.md).
The model keeps the player's note timing, even on overlapping notes.

A deeply compressed hammer can land a little differently on the next hard
strike. Its tilt changes how the unison strings share the blow. Its contact
point and baseline stiffness vary within the two ranges tried in the
[2.23.0 listening study](Docs/decisions.md#2026-11-16--2230-no-two-strikes-alike-chosen-by-ear).
[Fast, hard repeats](Docs/validation/fortissimo-2026-12-12.md) add a
change in stiffness coupled to the depth of the firmer felt and the
hammer's effective inertia. The model limits how far the contact point
can move on the shortest strings and tapers the extra stiffness variation
in the treble.

**Unisons.** The strings of a key, each in two polarisations, share the
bridge, whose admittance couples them (Weinreich 1977): that gives the
prompt sound, the slower aftersound and their beating. Strings tuned closer
than the bridge couples them lock to one pitch and ring as one string; the
upright's spread grows with what the board's panel couples (3.6.0), the
grands' is in cents. The first 48 partials
of each string are kept apart, the first 16 also across the bridge (a wound
string's first 64, each a hair off its partial down into the bridge); above
them the strings move together. From C5 down the strings' stretching as
they swing pulls the bridge at twice each partial's frequency (Conklin
1999), each string's by the square of its share of the blow (2.16.2), and
up to six longitudinal modes of each string ring with it (Bank
and Sujbert 2005), each tuned midway between the tones that drive it: the
phantom partials of a bass note. The same stretching raises the string's
tension, so a hard blow starts up to 0.4 cents sharp and settles as it
dies. Each wound string's partials stray on their own (3.2 cents on single
strings, 1.5 cents on wound pairs); a plain string's partials stray 0.45 cents
of their own up to C5, and the hammer meets a unison's strings up to a tenth
unevenly; the plain-string stray and hammer unevenness are estimates.

**Soundboard.** The bridge drives the modes of a two-dimensional finite-element
Kirchhoff plate (`Tools/solve_ribbed_boards.py` -> `Source/DSP/RibbedBoardData.h`)
modelling each piano's wing shape, thickness taper, and spruce ribs (`116–152` modes
under ~`2.6 kHz`, with modal point impedance around `1126–2075 kg/s`, matching
measured boards in Ege, Boutillon and Rebillat 2013; Giordano 1998). Above
`1.3 kHz`, where half a bending wave fits between two ribs, the bridge meets
the bare panel between them (`200 kg/s`; Ege and Boutillon 2013), so a treble
string gives the board its sound two to three times faster (3.6.0), and each
partial pulls on the bridge by the square root of what the panel takes more,
the power it radiates (3.7.0). The modes are followed
above crossover by a 4-zone × 4-line Hadamard FDN and a 3D `airDirect` / `airFloor` / `airLid`
near-field tap matrix. Modal radiation preserves authentic wood/rib formants
within a `±2.5 dB` envelope guard and `±4.5 dB` spaced-pair diffraction bound, so a string's
decay depends on where it crosses the bridge. The strings meet the board
through a 16-point split bridge (`0–11` treble, `12–15` cantilevered bass), a maple beam 33 mm high whose own impedance
stands in their way, lighter toward the treble (an assumed narrowing to
25 mm, 0.47 of its impedance at C8). What the lowest
modes leave out of that, between them a partial dying as fast but reaching
the air a tenth as strong, radiates about the bridge as the bridge's own
sound does above the modes: through one filter per piano, from the board's
lowest mode to a few hundred hertz, after the string's wave has arrived.
The long treble bridge is a beam: a plain string's force reaches each mode as the mean of the mode's shape along half
the bridge's bending wavelength at that frequency; the wound strings' cantilevered bass
bridge couples across points `12–15`. Above the modes the board moves and
radiates near the bridge only.

**The knocks under a note.** Recorded notes hold two knocks under their
fundamental, and so does the model. The thump, under about 350 Hz, is the
action catching the hammer as it comes back off the string: 14 ms and the
time the hammer takes over 11 mm at the speed it rebounds with, a grand's
falling under gravity as well, so later after a soft blow (by some 60 ms at
most), and at once on the upright. Its momentum goes through the
key into the keybed, and the case hands it to the board's edge, three
quarters of it along the whole edge and the rest at the key's own place. The
knock, above 180 Hz, comes with the blow: from A5 up directly onto the
capo d'astro bar and below key 60 through an agraffe (~2 kHz low-pass) lean
into the board's edge at the key's place, accompanied by flexural hammer-shank
vibration and felt-on-wire impact texture. Both
are fitted to the Salamander grand's notes, the upright's thump to a
recorded upright's (MAPS, ENSTDkCl); no catch is like the last, by 2 dB and
a fifth of its time.

**Voicing.** A board answers each frequency in its own way, so a key comes
out of the microphones stronger or weaker than its neighbours, as a piano's
keys do before a technician voices them: unvoiced, the model's neighbours
stand 3.7 to 4.5 dB apart and single keys up to 12 dB off.
`KeyraLevels --write-keys` measures what each key's strings alone give each
microphone pair, and every two pairs together, since pairs in a mix add as
waves, against a smooth line through the keys, and writes
`Source/DSP/KeyVoicing.h`. Each key's strings pull on the board by what
brings the key onto that line in the mix that is set. A 20 dB guard limits
compensation when microphones cancel, and the pull counts the room the mix
hears, which does not cancel with them (3.3.0). A single pickup can use its full
measured correction, including 16.6 dB at C7 on the upright Tube. Each pair's line is set at the close pair's level without the
room, averaged over the keys, which keeps the pairs balanced where the
board's modes alone do not. What the bridge hands the open strings is each
key's pull at the default mix, the close pair and the default Room, whatever the
mix that is set: the voicing evens what the microphones hear, not what the
strings do (2.16.1). Before the levels each key is tuned and its tone evened,
also as it is heard (3.5.0). A wound string's partials stray from the ideal
string's and the first is 10 to 40 dB down in the bass, so the tuner's move
brings the first eight partials, weighted by loudness over the five pairs, to
where the stretch sets them. A key whose spectrum leans off its neighbours'
gets a slope of up to 4 dB for each octave of partials, level from the eighth,
which leaves it as much scatter as a recorded piano's keys have. The table is measured at the default Lid and
Soundboard and at two blows: half velocity, which sets each key's pull, and
the softest, where a note is little but its fundamental and the board
answers it differently. What the softest blow still lacks of an even scale
comes on as the hammer slows from the one to the other, along the logarithm
of its speed (3.3.0); a harder blow still ringing keeps its own. The knocks
under a note are not voiced.

**Sympathetic strings and duplex scales.** Every string whose damper is
lifted, by its key, the sostenuto or the pedal, answers what is played:
ten speaking partials and two duplex-scale modes from `C5` upward on the
grands, twelve speaking partials on keys without duplex scales (`A0–B4`
on grands and all `88` keys on the upright), plus sixteen upper
speaking partials (`13–28`) where the twelfth design partial lies below
the body's modal crossover (`~A0–G3`). Two things drive it: the
bridge's motion, and the iron frame, which gives under a blow's lean and
moves the string's near end across eight keyboard places coupled by a
Hetényi beam-on-elastic-foundation distance kernel
$K(\Delta x) = e^{-\beta|\Delta x|}(\cos\beta\Delta x + \sin\beta\Delta x)$
at `1/beta = 0.25 m` (a provisional constant chosen by ear; the `1.2e-7 m/N`
below-500-Hz frame give was fitted at `beta = 0` to the Yamaha C3's
pedal-down takes and the Salamander grand's top strings and remains
provisional until a joint `beta` / `frameGive` fit). A
unison rings as one mode: in tune its strings load the bridge once each,
and further apart than the bridge couples them, once in all (Weinreich
1977). The top keys have no dampers (from F♯6 on the concert grand) and
always answer. On a grand the two duplex segments remain free when the
speaking string's damper is down. At a strike, sympathetic motion already on
the speaking string enters the hammer contact. Other strings keep driving it
through the bridge and frame while the key sounds. The upright has no duplex
scales.

At full velocity each blow still starts at full hammer speed. On a
rapid restrike the previous felt compression affects how much the next
contact can vary. A firmer part of the felt reaches the dense core
sooner. Keyra estimates how much of the flexible shank moves with the
hammer from the duration of contact. The effect tapers towards the
shortest strings and disappears when the action has recovered.

A damper touches a length of string. Local compression absorbs energy
across the felt. To model the pad rocking as a whole, Keyra averages the
string slope over that length before computing the energy lost to rocking.
Opposing slopes partly cancel. The first fibres to touch the string
follow the motion shared across the pad. The denser felt absorbs
more of the local motion as the pad seats. Key-up speed influences
this movement while the finger controls the damper. If the pedal
catches the note, the pedal controls the next fall.

### Five pianos

| Piano | A0's speaking length | Soundboard | First plain-steel key | First key without a damper |
| --- | --- | --- | --- | --- |
| Concert Grand, 2.74 m | 2.01 m | 1.45 × 1.55 m | F2 | F♯6 |
| Parlor Grand, 1.86 m | 1.40 m | 1.42 × 1.12 m | B2 | F♯6 |
| Baby Grand, 1.50 m | 1.14 m | 1.40 × 0.86 m | C♯3 | F6 |
| Upright, 1.25 m | 1.18 m | 1.40 × 0.95 m | D♯3 | D♯6 |
| Studio Grand, 2.0 m | 1.60 m | 1.43 × 1.22 m | B2 | F♯6 |

The dimensions are typical of each kind of piano, not one maker's
instrument. Each piano carries its own 2D ribbed FEM soundboard (`116–152`
modes, `1126–2075 kg/s` point impedance), 16-point split bridge, hammer felt
and mass curve, strike-point law, and wound/plain string scale.
The smaller pianos have shorter, stiffer bass strings (more inharmonic, so tuned with more stretch), lighter and harder hammers and a
smaller board. Changing the piano stops what sounds.

### Microphones and the room

Each mode's radiation to each microphone is Rayleigh's integral over the
plate, with the floor's reflection and, on a grand, the lid's at three
positions (closed, the short stick at 14°, open at 38°). Four pairs and a
valve microphone hear the piano, each with its own level, polarity and
output, and each the microphone an engineer would choose for its place:

- **Close**: a spaced pair of flat pressure omnis inside, 20 cm over the
  strings by the hammers (behind an upright's board). The pop sound.
- **XY**: a coincident pair of small cardioids at the open lid, about a
  metre off (behind an upright).
- **Live**: a spaced pair of valve omnis flush in spheres, in the room 2.3 m
  from a grand's side; over the player's head at an upright.
- **Distant**: a wide pair of omnis lifted for the diffuse field, across the
  room, 4 to 6 m off.
- **Tube**: one valve cardioid 45 cm over a grand's strings, toward the
  hammers and the treble (30 cm over an upright's open top), in mono.

What makes one kind of microphone sound unlike another is a small circuit
after what it hears: the lift a cardioid's gradient gives in the bass at
its distance from the board, the on-axis response its maker publishes
(fitted in at most four second-order sections, within 0.2 to 1 dB), and
its amplifier's curvature, set to the distortion its data sheet states and
acting at the pressure the microphone stands in. That stays far under
hearing except in the live pair's valves, which reach 0.5 % at 114 dB.
The sources are cited in `External/ProtocodusDSP/Source/ProtocodusDSP/Microphones/Microphone.h` (invoked from `PianoModel.cpp`).
A microphone that hears the board through the case hears it in the
opposite polarity; each is wired, as an engineer flips the ones on the far
side, so that the board's bass reaches all five alike and a mix of them
adds rather than cancels (on the upright, the pairs behind the board and
those in front stood -0.3 to -0.4 alike in the bass before). Each
microphone's own output is it after its circuit, at full level and in its
polarity, with both strings and physical action mechanics plus its share of
the room. Each dedicated output keeps its microphone's solo voicing as the
main faders move; `Width`, `Output`, and the output stage apply only to the
main mix. Connecting a direct output during a phrase starts its microphone
history at that point. Direct microphone outputs bypass the main limiter and can exceed 0 dBFS on loud notes or sustained chords. Leave headroom on the receiving mixer channels before recording to a fixed-point format.

At the same level every microphone plays the piano as loud as the close pair: a
level is a balance, and the distance is in the sound already. The room is the
shared `ConcertHall` algorithmic reverberator (32 prime-length delay lines in a
two-stage Hadamard feedback delay network after Jot and Chaigne 1991), which
hears the piano as the distant pair does. Every microphone hears it inside
its own sound, at its own share by its distance, the close pair least (set
against what the Salamander grand's treble notes leave after the knock under
them) and the distant pair most, so with every microphone down nothing
sounds (2.18.0). Each hears it from where it stands: under its own row of
signs across the lines, so no two microphones' rooms correlate and none in
the opposite polarity cancels another's; with up to 13 first reflections off
the room (5 primary walls, an overhead stage canopy above Room `0.25`, and 7
second-order bounces), timed and weighed from its position and its pattern,
shaped by dual high (`3913 Hz`, ~`3.9 kHz`) and low (`250 Hz`) decay shelves
plus a `42 Hz` sub-bass clarity shelf; its two channels as alike as their spacing
makes them in a diffuse field (about 0.855 for grand XY and 0.75 for upright XY,
alike only in the bass for a spaced pair); and darker inside the case, for the
close pair and the tube (an estimate). `Room` sets the size and decay time of
the room (0.34 s at `0`, 0.89 s at `0.5`, 1.08 s at the default `0.6`, and a
2.33 s concert hall at `1`, leaving the wet level balanced while keeping the
large hall's echo density full). A size reached while
the piano sounds glides there, the lines' lengths with it and each wall's
reflection, its delay and its strength together (2.18.1). The default 0.6
is a recital room's 1.08 s, heard in the close pair as a small hint. The
room also hears the case: the knock the blow gives the frame under the top
strings goes to it directly, through three allpass sections (Schroeder
1962), as well as through the board and its above-modes radiation (`> 2.6 kHz`),
where a 4-zone × 4-line (16-line) Hadamard network gives the scattered high-frequency board field
the decay implied by the soundboard's loss. Width at 0.75 is the pairs' own image and
0 is mono.

Each microphone hears a mode at the level Rayleigh's integral gives it, and
the two of a pair hear it in the phase the sound field at a pair gives in
the mean. Unlike an idealized unribbed plate where every second mode is symmetric
and strictly opposite across the board's midline even in the bass, the ribbed,
asymmetrical FEM board keeps natural inter-microphone phase variation. The cosine of the angle between the two microphones
is, for the board's own sound, sin(kr)/(kr), with k the wavenumber in air
and r the most that the two paths from one point of the board can differ
(the van Cittert–Zernike theorem: a pair close over a wide board hears it
from every side, a pair far off from one direction); for the room's share,
sin(kd)/(kd) across the pair's spacing d (Cook and others 1955) times what
the two patterns share of a diffuse field, (3 + the cosine of the angle
between them) / 4 for cardioids; and between the two by how much of each
the pair hears of that mode. The mode keeps the side its own phase fell
on, and what there is to turn is shared between the two microphones. So
the close pair is alike in the bass and unrelated from about 250 Hz up,
the coincident pair stays alike throughout, and the distant pair is the
room's. Nothing in it is fitted: over 150 notes the close pair's two
channels stand within 0.1 of the Salamander grand's in every octave from
125 Hz to 2 kHz but the one at 250 Hz (2.12.0 above, and Known gaps). The
recordings at hand show no steady lean of low keys to one side and high
keys to the other, so the model adds none: where a key sits in the image
is what the board and the microphones give it.

For the close pair, Keyra also checks how the board modes combine with
delayed sound at each string's fundamental from 400 Hz to the crossover.
At setup it adjusts the scattered part of the pickup where the sum would
leave a deep mono cancellation or a large difference between channels.
The microphones share these adjustments across all the notes exciting a
mode. The check assumes an open lid at 48 kHz.

### Controls

| Control | Range | What it changes |
| --- | --- | --- |
| Piano | five | The piano that plays (above) |
| Hammer | −1 to 1 | The felt's stiffness, a decade and a half from soft and worn-in to hard: ×10^(0.75 Hammer) |
| String age | 0 to 1 | Old strings lose their upper partials' sustain, wound ones most, and beat against themselves: at 1 the partials' loss is 60 times a new plain string's and 120 times a new wound one's |
| Detune | 0 to 1 | How far apart a unison's strings are tuned: pure at 0, 6 cents of spread at 1, a bar piano (on a grand, half that from C5 up). 0.3 by default |
| Stretch | 0 to 2 | The tuner's stretch. At 1, octaves are tuned on the strings' own partials (4:2 from A3 up; down a grand's bass 6:3 by C3 and 8:4 from D♯2, the baby grand's 6:3 only, the upright's 4:2 throughout; Railsback's curve); 0 is equal temperament |
| Dynamics | 0 to 1 | The span of hammer speeds from the softest to the hardest blow, and how the velocities between are spread over it. At middle C: 13 dB at 0, 26 dB at 0.5, 27 at the default 0.75 and 28 at 1 (32 dB at A0 and 15 at C8 by default). Above 0.5 the slowest blow bounds the span (How it works, Velocity) and Dynamics goes on taking the middle velocities down: velocity 64 strikes at 2.5 m/s at 0.5, 1.9 at 0.75 and 1.4 at 1 |
| Lid | 0 to 1 | Closed, the short stick at 0.5, open; an upright's top |
| Soundboard | 0 to 1 | How long the board rings: its loss halves from 0.5 to 1 and doubles to 0 |
| Sympathetic, Duplex | 0 to 1 | How strongly the open strings and the duplex scales answer |
| Close, XY, Live, Distant, Tube | 0 to 1 | Each microphone's level |
| Ø (each microphone) | off, on | Its polarity, in the mix and on its own output |
| Room | 0 to 1 | The size of the room every microphone hears, at its own share: 0.34 s at 0, 0.89 s at 0.5, 1.08 s at 0.6 (default), 2.33 s at 1 |
| Width | 0 to 1 | The stereo image |
| Practice felt | 0 to 1 | A felt strip between hammers and strings: up to four decades softer |
| Felt mute | 0 to 1 | Felt laid on every sounding string, held or not (the mod wheel) |
| A4 tuning | 415 to 466 Hz | Concert pitch |
| Temperament | eight | Equal, Pythagorean, Just, Meantone 1/4, Werckmeister III, Kirnberger III, Vallotti, or Kellner (Bach), anchored at A4 |
| Preparation | Off, Bolt, Plucked | Prepared piano modification coupled to the strings |
| Prep amount | 0 to 1 (`0.1%` min active) | `Bolt`: the bolt's mass, by equal ratios over three decades up to 1.8 times the string's. `Plucked`: from the hammer's blow to the plectrum's pluck at equal power, the whole pluck at 1 (`0.1%..100%` when `Bolt` or `Plucked` is active; `Off` stays dry bit-exact) |
| Prep position | 0.08 to 0.50 | Placement along the speaking length (`8%` near the bridge to `50%` midpoint) |
| Mechanics | 0 to 2 | How loud the action plays |
| Output | 0 to 1 | The output level |

The hammer, the practice felt, the dynamics and the strings' age are taken
by the next strike; everything else applies to what sounds.

### The action

Keybed landings, key returns, falling dampers, and sustain-pedal trapwork on all
five bodies (including the upright) are synthesized inside `Source/DSP/PianoModel.cpp`
(`triggerKeyDown`, `triggerKeyUp`, `triggerPedal`, and `ActionBurst`), with no
legacy `1.0.0` recorded action synthesis or separate room network. Each event
drives the soundboard rim and spatially localized `airEmit` sources according to
key position, latest strike velocity, hold duration (`2 dB/s` fade), and actual
damper contact (`firstUndampedKey` upward return key-only mechanics), projecting
through the same lid geometry, 3D near-field taps, all five microphone stems,
and the 32-line acoustic room as the strings. `Mechanics` scales their physical
amplitude (`0` silent, default `0.175` at 40% knob travel); with all five
microphone faders down (`0`), both strings and mechanics are exact silence.

### Pedals and keyswitches

Sustain lifts the dampers continuously, and the half pedal lies between
about 64 and 89 of CC64: two seconds after a chord of C3, C4, C5 and C6 is
let go it stands 87 dB under where it was at 64, 47 dB at 76, 22 dB at 86
and 18 dB from 89 up, against 95 dB with the pedal up. At the owner's
choice a full pedal stops
short of lifting the felt clear, so that it still grazes the strings: a
chord of C3, C4, C5 and C6 let go under it falls 60 dB in 11.1 s on the
concert grand, 8.6 s on the studio grand, 10.6 s on the parlor grand, 9.0 s
on the baby grand and 9.2 s on the upright (2.9.0, in 0.1 s windows), where clear of the strings the concert grand takes
17.4 s. Sostenuto captures the keys held as it crosses halfway down. Soft is
una corda on a grand: the hammers shift off each unison's last string and
strike with softer felt. On the upright it halves the hammers' run, so they
arrive √½ as fast. Each pedal takes the largest of its panel control, its
MIDI controller (CC64, CC66, CC67) and its momentary keyswitch (MIDI 14, 13,
12, below the piano's A0). The sustain pedal knocks within 0.08 of either
end of its travel, once each way.

### Presets, MIDI and saved state

The fifteen factory presets in `Source/DSP/KeyraPresets.h`, each piano as
built first and then the special versions, set the piano, its
controls from Hammer to Duplex, the five microphone levels, Room, Width,
the practice felt, Preparation, Prep amount and Prep position;
Output, Tuning, Temperament, Mechanics, microphone polarity switches (`Ø`),
the mod wheel's mute and the pedals keep their
values. Notes, pedals and pitch bend (two semitones each way) are dispatched
at their sample positions. Each MIDI channel owns its keys and pedals. CC1
controls the felt mute. CC120 silences the whole piano and preserves its
current pitch bend. CC121 resets the sending channel’s controllers and
recentres the strings if that channel last set their bend. CC123 releases the
sending channel’s keys and switches.
The plug-in saves 34 parameters; Piano (`body`) and `Temperament` are not
offered for automation. A
1.x session loads as the Version history describes. The
[user guide](Docs/guide/user-guide.md) describes every control.

### Playing level

`Tools/KeyraLevels.cpp` reads every piano and preset on Reason's channel
meter (the louder channel's RMS over 300 ms, 0 VU at −12 dBFS), playing
single notes every fourth semitone and eight chords at velocities 70, 90 and
110 for typical playing. Each piano's output scale puts its default sound's
typical playing at −9 VU at the default Output; a preset has no level of its
own, and its microphone levels keep it within 2 dB of −9 VU. The output stage after it is the portfolio's `OutputStage<2>` with the shifted
VU-guard compressor (retaining 1.0.0's half-drive compressor envelope at unity
gain) and `kTruePeakLimiter`: nothing passes −1.5 dBFS (including inter-sample
true peaks), and its 2 ms look-ahead is reported to the host.

### The full physical research

[`Experiments/`](Experiments/README.md) holds the earlier offline research:
a nonlinear reference solver and a full physical block API calibrated
against a full-range corpus. None of it is in the plug-in, and 2.0.0's model
is written independently of it.

## Known gaps

- **Late decay is a little less even than a recorded grand's.** From C4 up
  the slow beats of the aftersound make neighbouring keys fall at different
  rates; the Salamander's do the same, the model's about 1.3 times as widely
  (3.5.0, [measurements](Docs/validation/key-regulation-2026-12-16.md)).

- **A chord's first block is heavy.** The demos average 5 to 10 % of one core
  on the development machine, but the 5.33 ms block in which a chord lands
  takes up to 44 % of its time, over the portfolio's 10 % target
  (`Keyra.CpuBudget` warns).

- **The bass changes colour with velocity more than the recorded grand.**
  From A0 to B1, against the Salamander at the same MIDI velocity and each
  normalised to its own level, the Concert Grand stands 5.5, 9.8 and 9.0 dB
  over from 1 to 2, 2 to 4 and 4 to 8 kHz at the fifteenth layer (velocity
  117) and 17 and 24 dB under from 1 to 4 kHz at the sixth (velocity 49);
  from C2 up the fifteenth layer lies within 2.3 dB. A felt exponent up to
  1.2 lower in the bass moved the slope by 2 to 3 dB only, and a slower
  fortissimo took the forte with it, so neither was kept (3.1.0).

- **The treble's felt under a slow blow.** Under 0.8 m/s the fundamental of
  a key from A4 up falls 2 to 5 dB for each dB of hammer speed (A2's falls
  1.1), since the felt law, whose steepness is fitted to the Salamander's
  layers from the second up, has the hammer lie on the string for longer
  than its period: with a slowest blow of 0.2 m/s on every key, C6's and
  C7's fundamentals at the Salamander's softest layer stood 32 and 26 dB
  under the recorded ones, against the eighth layer's. A treble hammer's
  hardened crown is not modelled. Instead the slowest blow rises up the
  treble (How it works, Velocity), so the softest notes are even in level
  but struck faster than a player's, and from C6 up the lowest sixteen
  velocities lie within 4 dB (2.5 in the bass).

- **Soft blows are darker than the recording at the default Dynamics.** At
  Dynamics 0.75 the sixth layer stands 9 to 17 dB under the Salamander from
  1 to 2 kHz between A0 and B2; at 0.5 it is 3 to 4 dB under.

- **The treble's first drop: made, and fast at the grands' top.** Since
  3.6.0 a note from A5 up drops as recorded ones do (the fundamental's fall
  over the first 120 ms, the concert grand and the upright against the
  median of nine recorded pianos: A6 125 and 114 dB/s against 143). C6's
  is still slow (48 and 69 against 116), and from C7 up the concert grand's
  is faster than the medians (138 to 265 against 58 to 134; single recorded
  pianos span 39 to 186 at C7). Its top unisons lock: strings tuned closer
  than the bridge couples them ring as one (Weinreich 1977), the panel
  couples them within 1.1 to 1.6 cents at C7 to C8, and the default Detune
  spreads them 0.7. Recorded top unisons stand 0 to 18 cents apart. Wider
  by default scored better on the Helsinki upright, whose spread now grows
  with the coupling, and worse on the Salamander's middle and treble, so
  the grands keep their cents; whether a wider default is the better grand
  is the owner's to hear. The grand's aftersound stands 5 dB over the
  recorded pianos' 0.8 s after the peak and falls 12 dB/s slower from 0.3
  to 0.8 s. Under the top key the knock is still short beside the string:
  from 40 to 250 ms the recorded C8 holds as much from 80 to 1000 Hz as at
  its fundamental, the model's 8.5 dB less (11 through 3.5.2), while in
  the first 20 ms the knock stands within 3 dB of the recorded one at the
  soft and middle layers and 4 dB over at the hardest (A7's too): the
  recorded knock grows less with the blow than the model's.

- **The treble's balance after the panel.** The panel (3.6.0) radiates
  all it takes since 3.7.0, with nothing fitted again: the strings' own
  losses, the unisons' sideways coupling and the radiation above the
  crossover are still those set on the ribbed plate. The grand's partials
  stand as near its recording as 3.5.2's (9.03 dB on the fitted notes,
  3.5.2 9.01, 3.6.0 9.31); the upright's are still 0.2 dB further (7.51,
  3.5.2 7.35). Through the five-microphone mix A6's second partial stands
  11.6 dB under its fundamental from 50 to 350 ms (3.6.0: 12.1) where the
  median of 35 recorded notes is 18.3; through the close pair 18.7. 3.6.0
  measured the upright's top octave 2.4 dB under the Helsinki's beside
  the middle and 1.9 to 3.3 dB under three modelled uprights', and the
  concert grand's 1.2 dB over the Salamander's but 1.5 to 4.7 under three
  modelled grands'; those were not measured again, and the string's give
  under the hammer (3.7.0) takes the top octave 1 to 3 dB further down.

- **The strings' own loss.** It is a fitted law. The physical one (air,
  the wire's thermoelastic and viscoelastic loss, with the constants the
  string-model papers quote) was tried in 3.7.0 and both recorded pianos
  ring longer than it allows, most in the middle. The grand's treble
  alone scores better with more loss, as 3.6.0 had found: its aftersound
  stands 5 dB over nine recorded pianos' 0.8 s after the peak.

- **The upright's treble, key to key.** With its unisons free of the lock
  (3.6.0) the upright's fall from 0.1 to 0.6 s scatters 12.7 dB/s about
  the line through each key's neighbours (3.5.2: 7.9; the grands 7 to 9):
  its F6 falls 70 dB/s faster than the keys beside it and its G6 swells.
  The pitch that sounds scatters 0.75 cents (0.58). Kept in cents the
  spread gave 9.2 dB/s and stood further from the Helsinki recordings
  (notes outside the fitted split: decay 5.98 dB/s off against 4.08).

- **The softest blows on the top octave lose the string.** Velocity 1
  against 64 stands 36.1 dB under at the upright's C8 and 38.7 at the
  concert grand's where the scale holds 20 to 24 (3.6.0: 30.4 and 30.6).
  The string's give under the hammer, in since 3.7.0, is derived and
  makes it worse; the felt's law at the top was fitted without it, and
  neither a stiffer nor a flatter felt there mends it without standing
  further from the recorded partials.

- **The rates that are left.** From 9 to 16 kHz the top octave still
  stands 0.8 to 2.7 dB higher at 96 kHz than at 48 and 0.4 to 2.1 dB
  lower at 44.1: the high-frequency board's loss filter and the filters
  behind the distant pair are designed at the host's rate. The action's
  own taps are read at the nearest sample.

- **Found in the source and left (3.6.0's review).** Lid
  and the high-frequency taps reach ringing notes as one step. A key's
  tone trim is pinned at its bound of 4 dB on the upright's A♯3. Five
  keys, one on each piano from G6 to A♯7, carry an attack correction at
  the Tube microphone, which hears their fundamentals in a null (3.5.2:
  one).

- **The upright was not scored for 3.1.0.** The Helsinki 1967 recordings
  were not on the machine that built it. Its strings and hammers are
  unchanged since 3.0.7's successor; the harp cloud's damper law, the level
  tables and its output scale (0.55 dB lower) are new.

- **The top octave is brighter than 2.27.0's.** On the Salamander's C6 to
  C7 at five layers, the first 0.3 s stands 4.8 dB over the recordings
  from 8 to 16 kHz where 2.27.0 stood 2.0 dB under; at layers 9 to 13 F#6,
  A6 and C7 stand 10 to 13 dB over. The felt's memory and core no longer
  carry it: 2.29.0's finer contact solver adds about 2.3 dB of it, the high
  soundboard network and its radiation 1.4 to 2 dB each. A felt exponent
  0.15 steeper took it to 0.9 dB over and left every register's partials
  further off (7.97 and 7.62 dB against 7.09 and 6.86), so it was not kept.

- **Not fitted note by note.** The model is a description of a piano with a
  few constants set against recordings, and note by note it stands further
  from the Salamander grand than 1.0.0, which was fitted to those
  recordings, on every score of `Tools/benchmark_recordings.py`: on the
  notes 1.0.0 never fitted, the partials' levels differ by 7.7 dB where
  1.0.0's differed by 5.3, the tuning by 2.2 cents against 0.9, the decay by
  3.8 dB/s against 2.1 and the rise by 13 ms against 4.5
  ([2.0.0 against 1.0.0](Docs/validation/grand-recording-benchmark-2026-11-11.md),
  [2.1.0 against 2.0.0](Docs/validation/grand-velocity-stereo-benchmark-2026-11-11.md),
  [2.2.0 against 2.1.0](Docs/validation/grand-even-scale-benchmark-2026-11-11.md),
  [2.3.0 against 2.2.0](Docs/validation/grand-open-strings-benchmark-2026-11-11.md),
  [2.4.0 against 2.3.0](Docs/validation/grand-key-presses-benchmark-2026-11-11.md),
  [2.5.0 against 2.4.0](Docs/validation/grand-string-scale-benchmark-2026-11-11.md),
  [2.6.0 against 2.5.0](Docs/validation/grand-case-ring-benchmark-2026-11-11.md),
  [2.7.0 against 2.6.0](Docs/validation/grand-room-bridge-benchmark-2026-11-12.md),
  [2.8.0 against 2.7.0](Docs/validation/grand-unison-spread-benchmark-2026-11-12.md),
  [2.10.0 against 2.9.0](Docs/validation/grand-board-beside-benchmark-2026-11-12.md),
  [2.12.0 against 2.11.0](Docs/validation/grand-pair-image-benchmark-2026-11-13.md),
  [2.13.0 against 2.12.0](Docs/validation/grand-tuner-ladder-benchmark-2026-11-13.md)).
  2.7.0 put the bass's partials 0.3 to 0.4 dB and the rise 0.5 ms further
  off, and 71 single-note scores; 2.10.0 the level by register 0.5 dB, and
  108 single-note scores.
  The furthest are the treble's sustain (11 dB off in third octaves) and
  the bass's rise (23 ms on average). 2.4.0 moved the tuning, the decay and
  the bass's partials further off, and 106 single-note scores; 2.5.0 brought
  the tuning and the partials closer and left 13 single-note scores worse. Whether each sounds better
  is the owner's verdict by ear (`Docs/decisions.md`, 2026-11-11), not a
  measurement.
- **The upright against its recordings.** Against the Helsinki upright the
  partials' levels differ by 8.1 dB, the tuning by 3.6 cents, the decay by
  5.4 dB/s and the rise by 13 ms on the notes 1.0.0 never fitted; 2.1.0
  moved its attack, sustain and noise further off than 2.0.0's, 2.2.0 its
  noise a little further, 2.3.0 its partials and decay, and 2.4.0 its
  partials by another 1.0 dB
  ([2.1.0](Docs/validation/upright-velocity-stereo-benchmark-2026-11-11.md),
  [2.2.0](Docs/validation/upright-even-scale-benchmark-2026-11-11.md),
  [2.3.0](Docs/validation/upright-open-strings-benchmark-2026-11-11.md),
  [2.4.0](Docs/validation/upright-key-presses-benchmark-2026-11-11.md));
  2.5.0 took 1.2 dB off its partials and 1.1 cents off its tuning
  ([2.5.0](Docs/validation/upright-string-scale-benchmark-2026-11-11.md));
  2.6.0 its first half second by 0.3 dB and put its partials 0.1 dB further
  ([2.6.0](Docs/validation/upright-case-ring-benchmark-2026-11-11.md));
  2.7.0 took 0.5 dB off its partials there (five treble notes carry it; on
  the notes 1.0.0 fitted 0.1) and put its tuning 0.5 cents, its sustain
  0.2 dB and its bass's partials 0.4 dB further off
  ([2.7.0](Docs/validation/upright-room-bridge-benchmark-2026-11-12.md));
  2.10.0 took 0.4 dB off its partials and 4 ms off its rise and put its
  stereo balance 0.5 to 0.6 dB further off
  ([2.10.0](Docs/validation/upright-board-beside-benchmark-2026-11-12.md));
  2.12.0 took 0.2 dB off its stereo balance and put its attack 0.15 to
  0.35 dB and its noise 0.15 dB further off
  ([2.12.0](Docs/validation/upright-pair-image-benchmark-2026-11-13.md));
  2.13.0 put its bass's tuning 0.1 to 0.45 cents and its bass's partials
  0.2 to 0.3 dB further off
  ([2.13.0](Docs/validation/upright-tuner-ladder-benchmark-2026-11-13.md);
  [both against 2.11.0](Docs/validation/upright-since-shipping-benchmark-2026-11-13.md),
  62 single-note scores worse); 2.13.1 took 0.5 to 0.8 cents and 0.7 to
  1.1 dB off them, which leaves them under 2.12.0's
  ([2.13.1](Docs/validation/upright-bass-octaves-benchmark-2026-11-13.md);
  [against 2.11.0](Docs/validation/upright-bass-octaves-since-shipping-benchmark-2026-11-13.md),
  55 single-note scores worse); 3.6.0 took 0.95 dB/s off its decay and 0.2
  dB off its envelope and level on the notes outside the fitted split, and
  put its partials 0.2 dB, its tuning 0.1 cent and its fitted treble's
  decay 0.3 dB/s further off
  ([3.6.0](Docs/validation/upright-final-release-scan-benchmark-2026-12-19.md),
  30 single-note scores worse).
- **The bass strings' stiffness.** The concert grand's wound strings are 14
  to 53 % less stiff than the Salamander's, a grand 0.7 m shorter, so in
  the bass the benchmark still looks for upper partials where the model
  does not put them; the upright's are 6 to 41 % under the Helsinki's. No
  recorded concert grand's bass is in the reference set to say what the
  model's should be. 2.13.0's bass octaves follow the rule the
  Salamander's stretch follows, on the model's own less stiff strings, so
  the concert grand's A0 stands 9.7 cents under equal temperament where
  the Salamander's stands 16.5 under, and the benchmark's tuning score, a
  mean over thirty partials, reads the bass 0.2 cents further off than
  2.12.0's.
- **How a small piano's bass is tuned.** One recorded grand (the
  Salamander) and one recorded upright (the Helsinki) say how the bass
  octaves are tuned: the grand's on high partials (8:4 from D♯2 down), the
  upright's 4:2 throughout, by the stretch each octave type would give on
  the recording's own stiffness. The single recorded octaves scatter: the
  upright's read from 2:1 to 8:4 one by one, its lowest between 4:2 and
  6:3. No small grand is among the recordings. The baby grand's bass
  strings are as stiff as the model's upright's (A0's inharmonicity
  3.5e-4 beside 3.1e-4). Since 2.28.0 its bass stops at 6:3, between the
  two rules: its A0 stands 19.7 cents under equal temperament where the
  grands' 8:4 put it 29.9 under and the upright's 4:2 would put it 9.1
  under; which is right for it is not measured.
- **Steps in the stretch where the strings change.** Octaves tuned on the
  strings' own partials step where the scale passes from wound strings to
  plain ones or from one string to two (previously 4.2 cents between C3 and
  C♯3 on the baby grand, 2.6 between A♯2 and B2 on the parlor grand, 1.8
  between E2 and F2 on the concert grand and 1.5 on the studio grand, and
  about half as much an octave lower; 1.2 between D3 and D♯3 on the upright
  and 0.8 an octave and two below). The model now smooths each break and its
  octave-below echo inside the downward octave chain over an estimated
  three-semitone half-width, turning those steps into small local dips (0.21
  to 1.22 cents across the five pianos), with the smoothing width not yet
  measured against the recordings.
  Against a second recorded upright (MAPS, ENSTDkCl) the notes from C6 up
  stand 1 to 4 dB louder beside the middle ones than recorded, and the
  thump arrives up to 10 ms later.
  That library's five layers cover wide velocity ranges; the velocity each
  was played at is not documented.
- **Stereo placement varies by key.** The ribbed board, the microphones
  and the phases of scattered sound determine where a note sits. A single
  note can still lean to one side or lose level in mono. The 3.4.1
  [keyboard sweep](Docs/validation/keyboard-2026-12-12.md) found the
  largest remaining mono loss on the Baby Grand's soft F4. The open-lid
  check covers a range of fundamentals and cannot predict every partial,
  lid position or room. The Helsinki upright uses a coincident ribbon
  pair, so its balance is a limited reference for Keyra's spaced pair.
- **Less top end than 1.0.0.** On the first demo's phrase the concert grand
  holds 2 dB less in the 4 kHz octave and 7 dB less at 8 kHz than 1.0.0's
  grand; Hammer at +0.6 holds 4, 7 and 18 dB more in the 2, 4 and 8 kHz
  octaves than at −0.6. Against the Salamander's single notes, a note's
  share above its sixth partial is 4 to 8 dB less at every velocity, and the
  middle of the keyboard holds 13 to 15 dB less in the 2 kHz octave from
  mezzo-forte up.
- **The open strings, where they are still off.** Under the pedal a note
  leaves 6 to 8 dB less between its partials than the Yamaha C3's
  pedal-down takes (`Tools/benchmark_pedal_wash.py` on the parlor grand), 10
  to 12 dB less after three seconds, and in `2.25.0` a key from about C♯4 up
  rang the strings below its own pitch 8 to 13 dB too much. In `2.26.0` that
  C♯4+ excess is unmeasured (the Yamaha C3 recordings are missing locally):
  `2.26.0` replaces the global scalar frame travel with a provisional Hetényi
  spatial distance kernel (`1/beta = 0.25 m`, chosen by ear, cutting
  `C6`-to-`A0` frame bleed by `7.5 dB`), with `beta` and `frameGive` still to
  be scored jointly against `Tools/benchmark_pedal_wash.py` once the
  recordings are restored. In `2.27.0`, reclaimed
  non-duplex speaking slots (`11–12`) and `16` upper sympathetic partials
  (`13–28` where partial `12` lies below crossover) raise `C3`'s open-string
  answer at `0.5 s` by `+4.95 dB` (`−15.89` to `−10.94 dB`) in model tests,
  capped at `16` upper slots (`28` partials total);
  `Tools/benchmark_recordings.py` (grand and `--model upright`) and
  `Tools/benchmark_pedal_wash.py` remain unrun while `out/` recordings are
  missing. The top
  strings ring 7 to 10 dB too much under A7 and C8 and die about twice as
  fast as the Salamander's. The note itself does not gain under the pedal where
  the takes gain 3 to 7 dB between C3 and A4. The frame's give was fitted to two
  recordings that disagree by a few dB.
- **The knocks under a note.** Key by key the thump stands up to 14 dB
  from the Salamander's (within 4 dB in the median), and it rings on for a
  shorter time: the recording's peaks 24 to 42 ms after the onset, the
  model's 20 to 27. The knock with the blow is 2 to 12 dB weak from C6 to
  F♯6 and, since 3.6.0, within 3 dB of the recording from A6 to C8 at the
  soft and middle layers but for F♯7, 5 to 8 dB weak; from C5 to A5 the model holds something under 180 Hz with the
  blow that the recording does not. That the catch and the capo d'astro bar
  are their causes is the reading the timing and the keys suggest, not a
  measurement of a piano's action; the literature names the key meeting
  the key frame for the thump (Askenfelt and Jansson), which is not built
  or compared yet ([options](Docs/plans/realism-options-2026-11-11.md)). A Steinway's notes thump 8 to 10 dB
  harder than the Salamander's; the grands share one level.
- **The room against the recordings.** With the room in the close pair the
  bass's partials stand 1 dB further from the recordings than without it.
  What a treble note leaves under it now falls as the Salamander's does for
  300 ms (39 dB down against 36); after 400 ms that recording is at its own
  floor and says nothing (2.4.0 read its 47 dB at 600 ms as the piano).
  Between its partials a note from A5 to G♯6, where the knock itself is
  weak, still holds 4 to 11 dB less than the recording from 125 Hz to 2 kHz
  after its first 50 ms; the softest notes from A7 up hold 3 to 7 dB more
  from 250 Hz to 2.5 kHz; and from A4 up a loud note holds 10 to 40 dB less
  above 5 kHz.
- **The softest treble and the bass's level.** At the softest layer the
  keys from F♯6 up stand 5 to 13 dB quiet beside the middle of the keyboard
  against the Salamander's, and at the hardest up to 6 dB loud; the keys
  from C1 to F♯2 stand 1 to 8 dB quiet from a soft layer up, as in 2.3.0.
  Read again on 2.12.0, layer by layer beside each run's median: the
  octaves from C2 to B6 follow the recording's dynamics within 1 to 2 dB
  from the second layer to the fifteenth, A0 to B1 stands 3 to 4 dB low at
  every layer, and C7 to C8 goes from 0.5 dB loud at the second layer to
  5.5 at the twelfth.
- **Rough partials.** Within a note a partial stands 6 to 10 dB from the
  mean of its neighbours where the Salamander's stand 2.5 to 5 dB: the
  model's board answers single frequencies more unevenly than a real one.
  The voicing evens the keys, not the partials within a key.
- **Evenness away from the default panel.** The voicing is measured at the
  default Lid and Soundboard, so at other settings neighbouring keys stand
  0.9 to 1.6 dB apart, and with the unisons' Detune at 1, 0.7 dB. At the
  default panel the furthest key stands 1.1 dB off (the concert grand's C8,
  where the frame's knock is part of the sound), the others within 1.0 dB.
  The softest blows are voiced at the default Dynamics and from two
  measured blows, with a line in the hammer speed's logarithm between them
  (3.3.0): between the two, at velocity 32 to 40, the keys stand 0.4 to
  0.8 dB (rms) from their neighbours (3.2.0: 0.6 to 1.0), a little further
  than at either measured blow (0.4 to 0.6), and the Studio
  Grand's G♯5 through all five pairs at once stands 2.6 dB from the softest
  blows' even scale, the furthest of any key in any preset's mix.
- **Deep beats in single treble unisons.** Some fifteen of the 440 keys,
  most above C5, die through a beat 20 to 29 dB deep in the aftersound (the
  upright's G♯5 and the concert grand's A♯6, 28 dB), where a unison's slow
  modes and its strings' sideways motions happen to cancel. By register the
  median beat is the Salamander's (C5 to B5: 3 to 7 dB against 5 to 9; C6
  to C7: 8 to 10 against 9 to 12), whose deepest is 17.7 dB among some
  thirteen notes measured above C5, too few to tell its tail from the
  model's. Breaking a symmetric trichord harder moved the nulls to other
  keys, and unequal sideways amplitudes took the medians from the
  recording's, so neither was kept (3.3.0). The keys named are 3.5.2's:
  the 3.6.0 board moves which keys cancel, and they are not counted again
  (key against neighbours, the beat's depth scatters as before, 0.9 to 1.5
  dB on each piano).
- **Live and Distant alone are less even.** With their room, single keys
  stand 1.1 to 1.8 dB (rms) from their neighbours and up to 4 to 6 dB at
  velocity 64, where Close, XY and the Tube stand 0.4 to 0.9: most of what
  those pairs hear is the room, which is not voiced.
- **Single treble keys in a mix of pairs.** Above 500 Hz two pairs hear a
  key's partials unrelated in phase, and a treble key of one strong partial
  comes out of two pairs at unity up to 5 to 17 dB under their powers (the
  worst key of each two pairs), as it does between spaced microphones. The
  mix's voicing brings the key back to its neighbours' level, counting the
  room by one figure for all keys (3.3.0), where a room answers single keys
  ten times apart in power: with all five pairs up a piano's keys stand 0.96
  to 1.27 dB (rms) from their neighbours and single keys 3 to 5 dB, and such
  a key is more room and less string than its neighbours. Invert moves the
  cancelling to other keys.
- **Half-plucked single keys.** Between a quarter and three quarters of
  Plucked's Amount a key's blow and its pluck are about equally strong, some
  5 ms apart, and add as waves: a register keeps its level within 3 to 4 dB
  over the pot, and single keys stand up to 6 dB under and 6 dB over their
  blow (30 keys of the concert grand and the upright at velocities 80 and
  120). A whole pluck stands 1 to 7 dB over the softest blows and 2 dB under
  to 4 over the loudest, by register: a plectrum's pull follows the hammer's
  speed, and a soft hammer gives a string less than its speed.
- **Slow bass onsets.** The lowest octaves take longer to rise than recorded
  grands do, and 2.10.0's sound beside the board's modes made the grand's
  A0 to C2 slower still: against the Salamander their rise is off by 25 to
  60 ms more at some layers.
- **A5 to C6 loud, the middle long.** From 2.10.0 through 3.5.2 the grand's
  notes from C7 up played 3 to 6 dB louder beside the middle of the keyboard
  than the Salamander's; since 3.6.0 1.2 dB on average (the panel's
  radiation, above). A5 and C6 still stand 4.5 and 4.7 dB over it, and the
  upright's F♯5 8 dB over the Helsinki's. From 0.4 to 2.6 s after the blow
  middle C and C5 die at 5.6 and 6.0 dB a second, where the Salamander's
  die at 9.2 and 10.5 and the three reference grands' at 6.2 to 8.6 and
  7.7 to 9.1 (2.9.0: 6.2 and 7.2). The concert grand's partials from 40 to
  56 Hz stand 5.2 dB over those grands'.
- **Uneven keys on the close pair.** Two keys lean to one side of the image
  on the Close pair.
- **Action coupling and pedal whisper below 150 Hz.** Physical action
  mechanics (`triggerKeyDown`, `triggerKeyUp`, `triggerPedal`, and `ActionBurst`
  in `Source/DSP/PianoModel.cpp`) drive the soundboard rim and near-field air
  on all five bodies, rather than directly plucking idle strings. The pedal's
  whisper (`whisper()`) is the felt letting the strings go and holds, under
  150 Hz, 25 to 35 dB less than the Salamander's pedal-down takes ring there;
  its level against the notes rests on the engine's pedal knock, not on a
  measurement of its own.
- **The microphones are their makers' typical curves.** Each circuit is
  fitted to a published on-axis response and data-sheet distortion, not to
  a measured microphone, and only on axis. The valve cardioid's maker
  publishes no curve: its two presence peaks (2.5 and 3 dB at 5 and 12 kHz)
  and its bass corner are set inside its rated ±3 dB from its brochure's
  description. Every dedicated microphone output carries both strings and
  physical action mechanics through the same board/air/lid/room path.
- **The Reason device has five microphones only once its pin advances.**
  Until then it plays 2.14.0's four pairs, without polarity switches or
  their own outputs.
- **The Studio Grand is not fitted further.** Only its bass scale is set
  against the recordings; its microphones, hammers and voicing are the
  other grands' ways at its size, and the benchmark still scores the
  Concert Grand by default (`-- --body studio` scores this one).
- **Changing the piano cuts what sounds.** A new body starts silent.
- **One hammer for a unison's strings.** The blow is solved against one
  string that moves as the mean of the unison's strings, each then taking
  its share of the force: a hammer does not meet three strings that stand
  apart each on its own.
- **The scale's two ends are trimmed, not explained.** The lowest octave is
  raised 2.5 dB (fading out by F♯2) and the grands' upper keys lowered 1.4
  dB from D♯5 up, to meet the recorded grand's curve of level across the
  keyboard (2.24.0, the owner's choice by ear; the amounts are 3.0.6's).
  That is a voicing of the keys' levels, the same for every microphone.
  What left the top high is found (3.6.0: the board kept its ribs'
  stiffness to the top, and the upright's 1.2 dB trim from F6 up is gone
  with it); what leaves the bottom octave low is not, and the grands'
  treble trim stays until the panel's radiation is set again.
- **The tenor lacks bite at fortissimo.** From A2 to middle C the hardest
  blows hold 6 to 12 dB less from 2 to 4 kHz in their first half second than
  the Salamander's sixteenth layer, and 3 to 12 dB less strike noise;
  the commercial physical-modeling reference is brighter still. It is so with and without the
  fortissimo's rise, so it is the hammers' fit, which is not done again.
- **How unlike two strikes are is chosen by ear.** A strike's level spreads
  2.2 dB, twice what the upright library's twelve genuine second strikes
  give, and the hammer's play (its tilt across the unison, where it lands
  and the felt it meets) has no measurement of its size: the recordings'
  second strikes differ in their partials' balance by no more than the
  measurement's own scatter, which gives a ceiling of about 2 dB and no
  more (2.23.0, the owner's choice among five renders).
- **The fortissimo is harder than the recorded grand's.** Velocity 127
  throws the hammer at 6.75 m/s by the owner's choice by ear (2.21.0); a
  top of 6.0 m/s met the Salamander grand's step from its eighth layer to
  its sixteenth in the middle of the keyboard. Below middle C the rise
  fades to none at A0, also by ear (2.22.0), which is a straight line and
  no fit of each key: from A0 to A2 the step stands 0.6 dB from the
  recording's on average, and the noise between the partials of the bass's
  two hardest layers reads 10.1 dB where 2.20.0, without the rise, read 8.6
  ([report](Docs/validation/grand-fortissimo-bass-benchmark-2026-11-16.md));
  on the Helsinki upright's two hardest it reads 14.8 where 2.20.0 read 13.3
  ([report](Docs/validation/upright-fortissimo-bass-benchmark-2026-11-16.md)).
  Loud middle notes still hold 3 to 4 dB less than the recording in the
  octave about 4 kHz in their first 100 ms, which is the felt's fit on
  every layer, and from C6 up the hardest notes hold 12 to 16 dB less
  between their partials in the octaves about 4 and 8 kHz in their first
  50 ms than the recording does: the strike's own noise there is not
  modelled.
- **String age's and the practice felt's ranges are voiced.** No
  measurement of how fast an old string's partials die or of what a
  practice strip takes was found; both ranges are the owner's choices by
  ear (2.21.0).
- **Duplex is hard to hear.** From 0 to 1 it changes a treble phrase by a
  difference 36 dB under the phrase. Stronger settings were heard and the
  owner kept this one (2.21.0). Single keys ring by how near a duplex
  length's tuning lies to one of their partials: after release the grands'
  D5 and D♯5 ring about 20 dB over their neighbours (3.5.2 too).
- **The bass hammers are fitted without the strings' bending.** Since
  2.20.0 a stiff string pulls the bridge by its bending as well as its
  slope. The hammers' felt and the strings' losses were fitted before it,
  and with it seven bass notes of the Salamander grand, A0 to F#2, score
  0.5 to 3.4 dB worse on the noise between their partials
  ([report](Docs/validation/grand-bending-pull-benchmark-2026-11-16.md)),
  and nine notes of the Helsinki upright, C1 to E3, 0.7 to 2.3 dB worse on
  it, three of them 0.5 to 1.0 dB worse on the third-octave levels of the
  first half second as well
  ([report](Docs/validation/upright-bending-pull-benchmark-2026-11-16.md)).
  Tried on 2.18.1, the bending added to what several loud bass notes
  already had over the recording in the octave about 8 kHz (A0 at velocity
  117 from 3 to 11 dB over, C1 from 6 to 14, F#2 from 12 to 14) while it
  closed 0.4 to 1.6 dB of the model's shortfall there from C3 to C6. The
  bass hammers have not been fitted again with it in. The lengths behind
  the bridge (the duplex scales) are still ideal strings.
- **CPU.** On the development machine (`3.0.1`, Apple M1 Max, Release ARM64),
  the eight curated demos take `4.7%` to `8.4%` of one core (`0.047–0.084` of
  real time) with heaviest 256-frame blocks at `14.7%` to `35.8%`, and the
  16-note pedal-held stress phrases take `7.2%` to `8.8%` of one core (`24.5%`
  to `39.9%` worst 256-frame block). On `Keyra.CpuRouting` (`64`-frame
  callbacks), `48 kHz` and `96 kHz` run within budget on calling-thread mean
  (`~0.112–0.213 ms`, `0` calling-thread misses at `48 kHz` and stereo `96 kHz`,
  and `0–3/7500` transient blocks on 6-bus `96 kHz` with `~0.38 ms` p99 vs a
  `0.667 ms` budget), while `192 kHz` (`~0.113–0.221 ms` calling-thread mean)
  still sees deadline overruns on dense attack chords (`~0.35 ms` clean 6-bus
  p99 vs a `0.333 ms` callback budget). `Keyra.CpuBudget` fails above `0.33` of
  real time and warns where a 256-frame block exceeds `0.10` (10%); there is no
  Quality setting to lighten it. CI and Reason/DAW targets have their own
  performance characteristics.
- **Typical dimensions.** The five pianos are typical of their kinds, not
  one maker's instruments, though from `2.29.0` each has its own 2D
  tapered, ribbed, wing-shaped FEM soundboard, 16-point split bridge,
  felt properties, and winding parameters (`Tools/solve_ribbed_boards.py`),
  with only modes above ~`2.6 kHz` handled by a 4-zone × 4-line spatial FDN
  and near-field taps.
- **The room** is an algorithmic 32-line `ConcertHall` reverberator, not a
  measured hall.
- **1.x sessions do not sound as they did.** They load mapped to the nearest
  piano (Version history).
- **Host acceptance.** Automated validation passes in CI on macOS, Linux, and
  Windows (`pluginval` at strictness `10` for VST3, `clap-validator` for CLAP,
  and `auval -strict` on macOS for AU). Manual DAW host workflows and the Reason
  Rack Extension runtime remain unverified (the Rack Extension adapter's
  source pins Keyra, and compiled/linked under Reason's SDK as of `2.12.0`).

## Build

Initialize the shared DSP dependency with `git submodule update --init --recursive` before building.

The JUCE-free engine, tests and demo renderer (`build-dsp`):

```bash
cmake -S . -B build-dsp -DCMAKE_BUILD_TYPE=Release -DKEYRA_BUILD_PLUGIN=OFF -DBUILD_TESTING=ON
cmake --build build-dsp --parallel && ctest --test-dir build-dsp --output-on-failure
./build-dsp/RenderKeyraPresetDemos Docs/audio/midi build-dsp/demos   # WAVs + demos.json
```

The full plug-in (`build-plugin`). JUCE 8.0.14 and clap-juce-extensions are
fetched pinned at configure time; pass `-DKEYRA_JUCE_PATH=/path/to/JUCE` or
`-DKEYRA_CLAP_JUCE_EXTENSIONS_PATH=/path/to/clap-juce-extensions` to use local
checkouts, or `-DKEYRA_BUILD_CLAP=OFF` to skip CLAP:

```bash
cmake -S . -B build-plugin -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-plugin --parallel && ctest --test-dir build-plugin --output-on-failure
```

Every test carries one tier label, so `ctest -L unit`, `-L audio`, `-L render`,
`-L fuzz` or `-L perf` selects a tier. `unit` holds `Keyra.PianoModel` (the
model's tuning, partials, hammer, decay, coupling and controls),
`Keyra.Engine` (MIDI, pedals, the action, block invariance),
`Keyra.DspFuzzReplay`, the fuzz harness replaying `Tests/Fixtures/fuzz/` and
seeded inputs, and in the plug-in build `Keyra.ParameterReach`, which moves
every control under held notes and before new ones and fails where the sound
does not follow; `audio` is `Keyra.AudioDemos` and `Keyra.Levels`; and `perf`
is `Keyra.CpuBudget`, the demos timed in a Release build, which fails above
0.33 of real time, three times the slowest demo's median on the CI runner,
and warns where a block of a demo or of its stress phrase takes more than a
tenth of a core. `Keyra.CpuRouting` times 64-frame callbacks at 48, 96 and
192 kHz with stereo alone and with all five microphone pairs. Its JSON
records mean, 99th-percentile and worst wall time, the callback deadline
and missed blocks. Timing overruns generate warnings. Non-finite output,
silent connected channels or a main peak above the limiter ceiling fail
the test.
`KeyraDSPCxx17` compiles the engine as C++17, the Rack Extension toolchain's
standard. `-DKEYRA_ENABLE_SANITIZERS=ON` builds everything under ASan and
UBSan, and `-DKEYRA_BUILD_FUZZER=ON` (Clang) makes `KeyraDspFuzz` a libFuzzer
target. `scripts/validate-plugins.sh build-plugin Keyra aumu Kyra Ptoc
0x4b455952` runs pluginval, clap-validator and, on macOS, auval on a plug-in
build.

`build-dsp/keyra_render --events score.events --output out.wav` plays an
event score through the engine with any control set from the command line,
and `render_model --report --body upright` prints what each key of a piano
is built as: its strings, partials, length, tension, inharmonicity, stretch
and hammer.

On macOS, `./scripts/build-macos.sh` drives the same build through Xcode as a
universal binary and `./scripts/sign-and-package-macos.sh` packages it. On
Linux and Windows, `scripts/package-linux.py` and `scripts/package-windows.py`
package a `build-plugin` tree.

Three workflows run in CI: `ci.yml` on every push to any branch (tiers per
platform, sanitizers and the experiments), `main-build.yml` on every push to
`main` and nightly (pluginval, clap-validator and auval, the collected
download, and the committed screenshot, demos and README blocks), and
`release.yml` on `v*` tags.

The research in `Experiments/` is configured on its own:
`cmake -S Experiments -B Experiments/build`.

## Licensing

Keyra's source is available under the [PolyForm Noncommercial License
1.0.0](LICENSE), with an additional permission to use official builds for any
purpose, commercial music included. The piano model holds no recording and no
table fitted from one note by note; its hammers, strings, and benchmarks were calibrated against
notes of Jon Meyer's "Steinway Grand" for Decent Sampler, the MAPS
database's ENSTDkCl upright, Salamander Grand Piano V3 by Alexander Holm under CC BY 3.0, and
Helsinki 1967 Tube-Ribbon Edition by Mikko Patama (whose author permits
fitting numbers from them provided the recordings are not distributed; historical
1.0.0 action fits also used Salamander and Helsinki). JUCE,
CLAP, and `External/ProtocodusDSP` (including `fdlibm` and Cephes notices) keep
their own licences.
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) lists them, with the licence
texts in `ThirdParty/` and `External/ProtocodusDSP/`. The licensed Reason Jukebox SDK is not part of this
repository.
