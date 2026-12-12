# Keyra

Keyra is an 88-key piano made by a physical model: hammers, strings, a
soundboard and microphones are computed as you play, and no samples are
loaded. You choose one of five pianos, set its temperament or prepared-piano
modifications, keep it as you like it, and place the microphones. The keys',
dampers' and pedals' physical mechanics excite the soundboard and near-field
air directly. What is not yet verified is listed in the README's Known gaps.

## Playing

Play A0 to C8 (MIDI 21 to 108). A faster hammer gives a louder, brighter
sound. Touch varies slightly between strikes. Velocity 1 always gives the
softest blow and 127 the hardest. A note-on at zero releases the key.
Each MIDI channel controls its own keys and pedals. All channels play
the same strings.

Try eight short A2 notes (MIDI 45) at velocity 127, 125 ms apart. Listen
to how the attack changes. The key and hammer have less time to return,
and the next strike can land on firmer or softer felt. The notes keep
their MIDI timing. Spread them out to hear the action recover.

The panel has four views, Piano, Body, Mics and Prep, and the tables below
follow them.

## The piano

| Control | Behavior |
| --- | --- |
| Piano | Concert Grand (2.74 m), Studio Grand (2.0 m), Parlor Grand (1.86 m), Baby Grand (1.50 m) or Upright (1.25 m). Smaller pianos have shorter bass strings, a smaller soundboard and lighter, harder hammers. Changing the piano stops what sounds. Not offered for automation |
| Temperament | Equal, Pythagorean, Just, Meantone 1/4, Werckmeister III, Kirnberger III, Vallotti, or Kellner (Bach), anchored at A4. Not offered for automation |
| Hammer | The felt, from soft and worn-in at −1 to hard and bright at +1; 0 is the piano as built. Applies from the next strike |
| String age | 0 is new strings. Towards 1 the strings lose their upper partials' sustain, the wound bass strings most, and beat against themselves. Applies from the next strike |
| Detune | How far apart the two or three strings of a note are tuned: pure at 0, a well-kept piano at the default 0.3, a bar piano at 1 |
| Stretch | The tuner's stretch. At 1 the octaves are tuned to the strings' own slightly sharp overtones, as a tuner does; 0 is equal temperament, 2 twice the stretch |
| Dynamics | How far apart the softest and the hardest blow are, in loudness and in tone: a narrow, even touch at 0, the widest at 1. Applies from the next strike |
| Practice felt | A felt strip between hammers and strings: a soft, muffled attack. Applies from the next strike |
| Felt mute | Felt laid on the sounding strings, held notes included. The mod wheel moves it |

## The body

| Control | Behavior |
| --- | --- |
| Lid | Closed at 0, the short stick at 0.5, open at 1 (an upright's top). A closed lid keeps the high frequencies from the microphones outside the piano |
| Soundboard | How long the soundboard rings: heavily damped at 0, lively at 1 |
| Sympathetic | How strongly the strings whose dampers are off answer the notes you play: held keys, everything under the sustain pedal, and the top keys, which have no dampers. It also sets how loud the strings whisper when the pedal lifts their dampers |
| Duplex | How strongly the short lengths of string beyond the bridge ring. The upright has none |
| Mechanics | How loud the action plays: the keys landing and coming back, the dampers falling and the sustain pedal's knocks. Silent at 0%; the default is 40%. Double-click to reset |
| Output | Master output level. At its default, typical playing reads about −9 VU on Reason's channel meter; the output stage keeps every sample and inter-sample true peak under −1.5 dBFS and delays the sound by 2 ms, which the plug-in reports to the host |

## The microphones

Four pairs and one valve microphone hear the piano, each with its own level.
At the same level each plays the piano as loud as the close pair, so the
levels are a balance. Each is a different kind of microphone, through its
own circuit: its published response, the lift a cardioid gives in the bass
close to the piano, and the little distortion its amplifier adds. The microphones
start with matching bass polarity. Each Ø switch reverses that microphone
in the mix and on its own output.

Check a passage in mono with Width at zero. Sound takes different paths
to the microphones, so a note can recede when you combine them. Listen
to Close and XY separately, then blend them. The Baby Grand preset uses
99% Close, 31% XY and 65% Width. This keeps A5 more audible when
you sum the channels to mono.

| Control | Behavior |
| --- | --- |
| Close | A spaced pair of flat pressure omnis inside the piano over the strings by the hammers (behind an upright's soundboard): the direct, percussive pop sound |
| XY | A coincident pair of small cardioids near a grand’s open lid or behind an upright. The grand’s capsules tilt down together and hear more of the same room sound |
| Live | A spaced pair of valve omnis in the room beside a grand, or over the player's head at an upright, their top rising a little: the piano with some of its room |
| Distant | A wide pair of omnis across the room, lifted for the diffuse field: mostly room |
| Tube | One valve cardioid over the strings, toward the hammers, in mono: a broad presence and a rounded top |
| Room | The size of the room every microphone hears, each from where it stands and at its own share by its distance: a small room ringing 0.34 s at 0, 0.89 s at 0.5, a hall's 2.33 s at 1. A larger room rings longer, not louder. 0.6 by default, a recital room's 1.08 s |
| Width | The stereo image: the microphones' own at 0.75, mono at 0 |

## Preparation

| Control | Behavior |
| --- | --- |
| Preparation | Choose Off, Bolt (mass coupled between unison strings), or Plucked (plectrum pull) |
| Prep amount | How strongly the preparation couples to or plucks the strings (0–100%) |
| Prep position | Where along the speaking length the preparation sits (8% near the bridge to 50% at the string midpoint) |

Each microphone also has its own output, after its circuit, at full level
and in its polarity, with the room as it hears it: the pairs stereo, the
tube mono. In the plug-in they are extra output buses the host turns on; in
Reason, sockets on the back. Every microphone output carries both strings and
physical action mechanics through the same board, air, lid and room path; only
the main output's Width, Output and output stage apply to the main mix only.

Piano, Temperament, Preset and Tuning (concert A from 415 to 466 Hz) sit in
the header of every view.

## Pedals

| Control | Behavior |
| --- | --- |
| Sustain | Lifts the dampers continuously. The half pedal is the upper middle of the travel, about 64 to 89 on CC64: the strings ring on, shortened. A full pedal leaves the felt grazing the strings, so a chord let go under it falls 60 dB in about 10 s rather than ringing on for 20 |
| Sostenuto | Holds only the keys that are down when the pedal crosses halfway; later notes release normally |
| Soft | On a grand, una corda: the hammers shift off one string of each note and strike with softer felt. On the upright the hammers start closer to the strings and arrive slower |

Three brass pedal controls show the effective soft, sostenuto and sustain
positions, in the piano's left-to-right order. Hold a pedal to press it and
release to lift it; the continuous travel controls remain available for half
pedalling. The display also follows MIDI pedals and keyswitches. The on-screen
keyboard is playable. Pitch bend spans two semitones each way.

If your keyboard sends release velocity, a fast key release seats the
damper sooner. Try playing a short note twice, letting the key rise
slowly the second time. With sustain fully down, the note rings until
you lift the pedal. The earlier speed of your finger release no longer
affects that pedal release. Half pedalling gives an intermediate response.

## Presets

The fifteen factory presets set the piano, its controls, the five microphone
levels, Room (the size of a room that piano would be played in), Width, the
practice felt, Preparation, Prep amount and Prep position; Output, Tuning,
Temperament, Mechanics, microphone polarity switches (`Ø`), the felt mute and
the pedals keep their settings. Every preset plays at about the same level. The
five pianos as built come first, then the special versions, piano by piano.

| Preset | What it is |
| --- | --- |
| Concert Grand | The concert grand as built, close pair, lid open, in a recital room |
| Studio Grand | The studio grand, close and XY, in a studio's live room |
| Parlor Grand | The parlor grand as built, close pair, lid open, in a parlor |
| Baby Grand | The baby grand, close and XY, in a living room |
| Upright | The upright as kept at home: slightly aged strings, a little more detune |
| Felt Nocturne | The concert grand under the practice felt |
| Open Strings | The concert grand with the soundboard, sympathetic strings and duplex scales turned up, mostly from the room |
| Distant Hall | The concert grand from across a large hall |
| Warm Walnut | The parlor grand with soft hammers on the short stick, three pairs |
| Old Parlor | The parlor grand with old strings and wide unisons |
| Felt Upright | The upright under the practice felt, top half open |
| Pop Upright | The upright with hard hammers, close and dry |
| Bar Piano | The upright with old strings, hard hammers and unisons far apart |
| Prepared Bolt | Concert grand with a bolt prepared at 27% of the string |
| Plucked Grand | Concert grand plucked by plectrum at 14% near the bridge |

## Pedal keyswitches

These three MIDI notes sit below the lowest playable piano key, A0 (MIDI 21).
They operate pedals without sounding a string:

| MIDI note | Name when middle C is C4 | Pedal |
| --- | --- | --- |
| 12 | C0 | Soft / left |
| 13 | C♯0 | Sostenuto / middle |
| 14 | D0 | Sustain / right |

Hold the keyswitch to press the pedal; note-off or zero-velocity note-on lifts
that keyswitch. They are momentary, not toggles. DAWs differ in octave naming,
so use MIDI note numbers when assigning them. Send a sostenuto keyswitch after
the notes to capture them; sending it first captures no later notes.

Keyswitches, hardware controller travel and saved panel travel are independent
sources combined by their maximum. Releasing a keyswitch therefore leaves a
hardware or panel pedal engaged. Each MIDI channel owns its switches. All Notes
Off releases held keys and switches while other pedal sources continue to
apply; resetting MIDI controllers does not synthesize a new sostenuto press.

## Pedals and modulation by MIDI

| MIDI controller | Meaning |
| --- | --- |
| CC1 | Smooth felt muting |
| CC64 | Sustain / damper pedal, continuous 0–127 |
| CC66 | Sostenuto, captured on the upward midpoint crossing |
| CC67 | Soft pedal, continuous 0–127 |
| CC120 | Silence the whole piano immediately and release the sending channel’s held keys and switches. The current pitch bend is preserved. |
| CC121 | Reset the sending channel’s controllers. This centres the shared pitch bend if that channel last moved the wheel. |
| CC123 | Release channel keys; active pedals still apply |

A physical controller and its corresponding panel control combine by maximum
travel. A panel pedal left raised can therefore keep the pedal active after a
hardware pedal is released. Return the panel control to zero when using only
the physical controller. Repeated sostenuto messages above its midpoint do
not capture new notes; release and press it again to capture a new set.

Sustain can catch a still-decaying released note. It cannot restore energy
already lost to damping. The top keys have no dampers (from F♯6 on the
concert grand, D♯6 on the upright); the felt mute damps them as well.

## Save and recall

The host's state stores the 34 saved parameters. Held notes and MIDI
controller positions are performance state. Malformed, incomplete or
unsupported state is rejected.

A session saved with Keyra 1.x opens, but does not sound as it did: that
version played pianos fitted from recordings, which 2.0.0 does not have. It
keeps its Output, Width, Tuning, Felt mute, Mechanics and pedals, its
Brightness becomes Hammer and its Resonance becomes Sympathetic, and it loads
the Concert Grand, or the Upright where its strings were mostly the Helsinki
upright's. In the host's generic parameter view Mechanics uses a raw 0–2
scale; the panel shows a tapered 0–100% knob.

## Scope of the sound model

The strings, hammers, soundboard and microphones are computed from a
description of each piano; none of it is fitted to a recording note by note,
and the five pianos are typical of their kinds, not one maker's instruments.
Key, damper, and pedal mechanics are physically synthesized inside the model and
excite the soundboard rim and near-field air along with the strings; pressing
the sustain pedal triggers the damper-lift string whisper. The room is an
algorithmic `ConcertHall` reverberator, not a measured hall. The README's How it
works and Known gaps say more.
