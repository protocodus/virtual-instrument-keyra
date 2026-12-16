#pragma once
#include "MechanicsControl.h"
#include <cstdint>
#include <memory>

// Keyra's physical piano: hammers thrown at stiff strings, the strings of a
// unison coupled at the bridge in two polarisations, a soundboard of modes
// radiating to microphones, and the open strings and duplex scales ringing
// with them. Nothing here is fitted to a recording note by note; a piano is
// a description (PianoModel.cpp, Design) and the controls below.
namespace keyra { namespace model {
constexpr int keyCount=88;   // A0 (key 0) to C8 (key 87)
// The pianos designed at prepare(): each a string scale, hammers, soundboard
// and case of its size. A new piano goes last: sessions keep the number.
enum class Body {concertGrand,parlorGrand,babyGrand,upright,studioGrand};
constexpr int bodyCount=5;
enum class Preparation {none,bolt,plucked};
constexpr int preparationCount=3;
// Minimum effective depth when a preparation mode is active (0.1%), so
// switching from Off to any prepared mode always produces a subtle prepared
// sound even at minimum knob travel, while Preparation::none stays dry bit-exact.
constexpr float minimumPrepAmount=.001f;
constexpr float effectivePrepAmount(Preparation preparation,float amount) noexcept {
  if(preparation==Preparation::none)return 0.f;
  const float clamped=amount<0.f?0.f:(amount>1.f?1.f:amount);
  return minimumPrepAmount+(1.f-minimumPrepAmount)*clamped;
}
// Historical keyboard temperaments, anchored at A = 0 cents so A4 stays at
// Controls::tuning. New temperaments go last: sessions and patches store the index.
enum class Temperament {
  equal,
  pythagorean,
  just,
  meantone,
  werckmeister3,
  kirnberger3,
  vallotti,
  kellner
};
constexpr int temperamentCount=8;
// The microphone pairs, each mixed at its own level:
// close    a spaced pair inside, over the hammers (behind an upright's board)
// xy       a coincident cardioid pair at the open lid, a metre off
// live     a spaced pair in the room at 2.3 m, the player's side of an upright
// distant  a wide pair across the room
// tube     one valve condenser over the strings, mono (its two channels alike)
// Each microphone has its own circuit (ProtocodusDSP/Microphones/Microphone.h) after
// what it hears; the mix sums them at their levels and polarities.
enum Mic {micClose,micXY,micLive,micDistant,micTube};
constexpr int micCount=5;

struct Controls {
  Body body=Body::concertGrand;
  // The hammers' felt, from soft and worn-in (-1) to hard and bright (1).
  float hammer=0;
  // The strings' age: 0 new, 1 old strings that have lost their upper
  // partials' sustain and beat against themselves.
  float age=0;
  // How far apart the strings of a unison are tuned: 0 pure, 1 a bar piano.
  float detune=.3f;
  // The tuner's stretch: 0 equal temperament, 1 octaves tuned to the
  // strings' own inharmonic partials, 2 twice that.
  float stretch=1;
  // How far apart the softest and the hardest blow are: 0 a narrow, even
  // touch, 1 the widest.
  float dynamics=.75f;
  // The lid (an upright's top): 0 closed, .5 the short stick, 1 open.
  float lid=1;
  // How long the soundboard rings: 0 heavily damped, 1 lively.
  float soundboard=.5f;
  // How strongly the open strings and the duplex scales answer.
  float sympathetic=.5f,duplex=.5f;
  // Each microphone pair's level as an amplitude, by Mic.
  float mic[micCount]{1,0,0,0,0};
  // Each microphone's polarity inverted, in the mix and on its own output.
  bool invert[micCount]{};
  // The size of the room every microphone hears, each at its own share by
  // where it stands (the owner, 2026-11-16: "one knob to impact size of the
  // room"): scaled in golden-ratio powers (phi^2 span): 0.34 s at 0, 0.89 s
  // at 0.5, 1.08 s at 0.6 (default), 2.33 s concert hall at 1.
  float room=.6f;
  // Whether the microphones hear the room at all: for the tools' and tests'
  // dry measures; no front end turns it off.
  bool roomHeard=true;
  // A4 in Hz.
  float tuning=440;
  Temperament temperament=Temperament::equal;
  // A practice felt between hammers and strings, 0 off to 1 down.
  float felt=0;
  // Felt laid on every string, held or not: 0 off, 1 as a damper rests.
  float mute=0;
  // Physical keybed, damper-return, and pedal-trapwork mechanical sound gain.
  float mechanics=defaultMechanicsGain;
  // Prepared piano modifications (Preparation::none is dry bit-exact; active
  // modes map prepAmount [0, 1] onto [minimumPrepAmount, 1], i.e. 0.1%..100%).
  Preparation preparation=Preparation::none;
  float prepAmount=0;
  float prepPosition=.30f;
};

// The technician's voicing trim at each end of the scale, in dB.
double scaleTrimDb(int key,bool upright) noexcept;
// The two blows the scale is voiced at (KeyraLevels, KeyVoicing.h): every
// key's pull is measured at voicedVelocity, and what the softest blow, at
// softVoicedVelocity, still lacks of an even scale comes on as the hammer
// slows from the one to the other (PianoModel.cpp, softnessOf).
constexpr float voicedVelocity=.5f,softVoicedVelocity=1/127.f;
// The most the softest blow's voicing adds to or takes from a key's pull, a
// guard for a pair or mix that hardly hears a key's fundamental.
constexpr double softVoicingMostDb=10;
// The even scale through `keyCount` keys' levels, dB in and out: the median
// of five, then a line fitted about each key with weights falling off over
// evenSpread keys. A scale is voiced onto it.
constexpr double evenSpread=4;
void evenScale(const double* level,double* curve) noexcept;

// How much longer the room's decay time is at this Room than at 0.5:
// phi^-2 = 0.382 at 0, phi^2 = 2.618 at 1 (PianoModel.cpp, roomScaleSpan).
double roomScale(float room) noexcept;

// Pitch offset in cents from equal temperament for `key` (0 = A0..87 = C8),
// anchored at A = 0 cents.
double temperamentCents(Temperament temperament,int key) noexcept;

// The velocity whose blow is `decibels` harder than `velocity`'s at these
// Dynamics: a player's uneven touch is so many dB of hammer speed.
float touched(float velocity,float decibels,float dynamics) noexcept;
// The softest and hardest velocities a strike is given (MIDI 1 and 127).
constexpr float softestVelocity=1/127.f,hardestVelocity=1.f;
// How many dB an uneven touch moves a blow of `velocity` at these Dynamics,
// for `draw` from -1 to 1 of its widest move, `widestDb`. The widest move
// narrows smoothly as the blow nears the softest or hardest blow, the same
// both ways: touched() then never leaves that range, nothing is clipped, and
// a draw symmetric about 0 leaves every velocity's blow where it was on
// average (in dB of hammer speed).
float touchDb(float velocity,float dynamics,float widestDb,float draw) noexcept;

// Allocation-free, bounded and C++17 after prepare().
class Piano {
public:
  Piano();
  ~Piano();
  Piano(const Piano&)=delete;
  Piano& operator=(const Piano&)=delete;
  // Designs every body; not real-time.
  void prepare(double sampleRate);
  void reset() noexcept;
  // Applies at once to what sounds, except what only a strike can set (the
  // hammer, the felt, the dynamics and the strings' age), which the next
  // strike takes.
  void setControls(const Controls&) noexcept;
  // The hammer of `key` thrown at `velocity` (0..1); `soft` is the soft
  // pedal's travel (una corda on a grand, half-blow on an upright). `chance`
  // is a random word for what no two strikes share, when and how hard the
  // action catches the hammer; 0 catches it as the middle strike is caught.
  void strike(int key,float velocity,float soft=0,std::uint32_t chance=0) noexcept;
  // Whether a key or the sostenuto holds this key's damper off its strings.
  void holdDamper(int key,bool held) noexcept;
  // The first undamped key of this body, and the target contact weight of
  // a fitted damper (0 lifted, 1 resting), excluding the independent mute.
  int firstUndampedKey() const noexcept;
  float damperWeight(int key) const noexcept;
  // Full pedal travel sets the speed of contact at the stops. maxLift limits
  // the travel transmitted to the dampers once the linkage is fully raised.
  void setPedal(float travel,float maxLift=1.f) noexcept;
  // Send key-up when the last finger leaves the key. It starts the key return
  // even with the damper held up by a pedal or Mechanics silent.
  // The pedal, keybed and key-up triggers are routed through the
  // soundboard rim and spatial near-field air projection into all 5 mics and room.
  void triggerKeyDown(int key,float velocity,std::uint32_t chance=0) noexcept;
  void triggerKeyUp(int key,float strikeVelocity,float heldSeconds,float damperContact,std::uint32_t chance=0,float releaseVelocity=.5f) noexcept;
  void triggerPedal(bool down,std::uint32_t chance=0) noexcept;
  // Pitch bend of everything sounding, in semitones.
  void setBend(float semitones) noexcept;
  // Enables or disables the dedicated dry mechanics-only stereo output.
  void setMechanicsOutputEnabled(bool enabled) noexcept;
  // Writes the microphones' mix, in pascals.
  void process(float* left,float* right,int frames) noexcept;
  // The same, and each microphone on its own: `mics` holds 2 * micCount
  // channels (left and right by Mic; the tube's two are alike), each null
  // where it is not wanted. A microphone's own output is at full level, in
  // its polarity and through its circuit, the room it hears included.
  void process(float* left,float* right,float* const* mics,int frames) noexcept;
  // Optional dry Close-mic mechanics-only stereo output (`mechOut` holds 2
  // channels, knob-independent) and optional stereo soundboard/sympathetic
  // resonator input (`extIn` holds 2 channels, control-free).
  void process(float* left,float* right,float* const* mics,float* const* mechOut,const float* const* extIn,int frames) noexcept;
  bool silent() const noexcept;
  Body soundingBody() const noexcept;
  int fadeRemaining() const noexcept;
  // Offline diagnostics for Tools/: an impulse on the bridge where `key`'s
  // strings cross it, a key's pull on the board in place of its voicing's
  // (negative: the voicing's again; KeyraLevels voices the scale with it),
  // and what a key is built as.
  void knockBridge(int key,float newtonSeconds) noexcept;
  void knockCase(int key,float newtonSeconds,bool pedalHeave=false) noexcept;
  void pullKey(int key,float gain) noexcept;
  // Measure the same new-strike transition as the voiced instrument, with
  // explicit first and settled pulls independent of the installed voicing.
  void pullKey(int key,float gain,float onsetRatio) noexcept;
  // The same with the pull the open strings feel of the key given apart, as
  // the voiced instrument keeps it apart (the close pair's, whatever pairs
  // are up); negative, `gain`.
  void pullKey(int key,float gain,float onsetRatio,float openStrings) noexcept;
  // A key's tuning in cents off the stretch and its tone in dB an octave, in
  // place of KeyVoicing.h's; its next strike takes them.
  void regulateKey(Body body,int key,float cents,float tone) noexcept;
  struct KeyReport {int strings,partials;double hertz,length,tension,inharmonicity,stretchCents,hammerMass,tunedCents;};
  KeyReport report(Body body,int key) const noexcept;
private:
  struct Impl;
  std::unique_ptr<Impl> impl;
};
}}
