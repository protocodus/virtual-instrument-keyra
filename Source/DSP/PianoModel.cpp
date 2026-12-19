#include "PianoModel.h"
#if defined(KEYRA_FORCE_SCALAR) && !defined(PROTOCODUSDSP_SCALAR_LANES)
#define PROTOCODUSDSP_SCALAR_LANES 1
#endif
#include "ProtocodusDSP/Math/Simd.h"
#include "KeyVoicing.h"
#include "ClosePickup.h"
#include "RibbedBoardData.h"
#include "ProtocodusDSP/Control/Temperament.h"
#include "ProtocodusDSP/Filters/Biquad.h"
#include "ProtocodusDSP/Filters/OnePole.h"
#include "ProtocodusDSP/Math/Builtins.h"
#include "ProtocodusDSP/Math/Complex.h"
#include "ProtocodusDSP/Math/FastMath.h"
#include "ProtocodusDSP/Math/Random.h"
#include "ProtocodusDSP/Math/RandomBits.h"
#include "ProtocodusDSP/Math/SignBalance.h"
#include "ProtocodusDSP/Modal/SympatheticBank.h"
#include "ProtocodusDSP/Physics/HertzContact.h"
#include "ProtocodusDSP/Reverbs/ConcertHall.h"
#include "ProtocodusDSP/Reverbs/ParaunitaryScatter.h"
#include "ProtocodusDSP/Microphones/Microphone.h"
#include "ProtocodusDSP/Spatial/RoomGeometry.h"
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <iterator>
#include <limits>
#include <type_traits>

// The model, block by block (README, How it works):
//
// Strings   Each string is the modes of a stiff, lossy string hinged at both
//           ends: partial k at k f0 sqrt(1 + B k^2) (H. Fletcher, "Normal
//           vibration frequencies of a stiff piano string", JASA 36, 1964),
//           kept as one complex number turning at that frequency. Modal
//           synthesis of the piano is B. Bank and S. Zambon's (B. Bank,
//           S. Zambon and F. Fontana, "A modal-based real-time piano
//           synthesizer", IEEE TASLP 18(4), 2010).
// Hammer    A mass on felt that stiffens as it is compressed and gives way
//           while it is held: F = K (x^p + t0 d(x^p)/dt), A. Stulov's
//           hysteretic felt ("Hysteretic model of the grand piano hammer
//           felt", JASA 97, 1995) in the limit of a memory far shorter than
//           the contact, with hammers fitted to recordings (designStrings;
//           his own measured hammers were tried and left), solved against
//           the motion the blow gives its string at the strike point while
//           they touch (A. Chaigne and A. Askenfelt, "Numerical simulations
//           of piano strings", JASA 95, 1994).
// Unisons   The strings of a key, each in two polarisations, share the
//           bridge: its admittance couples them, which gives the prompt
//           sound, the aftersound and their beating (G. Weinreich, "Coupled
//           piano strings", JASA 62, 1977).
// Board     An orthotropic plate's modes driven at the bridge, their
//           radiation to each microphone summed over the plate (Rayleigh's
//           integral) with the lid's and the floor's reflections; above the
//           modes, the board moves and radiates near the bridge only
//           (K. Ege, X. Boutillon and M. Rebillat, "Vibroacoustics of the
//           piano soundboard", J. Sound Vib. 332, 2013).
// Resonance Every string whose damper is off, and the duplex scales, are
//           driven by the bridge's motion.
namespace keyra { namespace model {
namespace {
namespace math=protocodus::dsp::math;
namespace filters=protocodus::dsp::filters;
namespace control=protocodus::dsp::control;
namespace modal=protocodus::dsp::modal;
namespace physics=protocodus::dsp::physics;
namespace reverbs=protocodus::dsp::reverbs;
namespace spatial=protocodus::dsp::spatial;
using math::Float4;
using math::Double2;
inline Float4 flushBelow(Float4 x,Float4 thr) noexcept {
  const Float4 clean=math::Sanitize(x,std::numeric_limits<float>::max());
  return Float4::Of(
    math::FlushTiny(clean[0],thr[0]),
    math::FlushTiny(clean[1],thr[1]),
    math::FlushTiny(clean[2],thr[2]),
    math::FlushTiny(clean[3],thr[3]));
}
using filters::Biquad;
using filters::Shape;
constexpr double pi=math::kPi;
using HallC=protocodus::dsp::reverbs::ConcertHallConstants;
using HallG=protocodus::dsp::reverbs::ConcertHallGeometry;
using HallDesign=protocodus::dsp::reverbs::ConcertHallDesign;
using HallTank=protocodus::dsp::reverbs::ConcertHallTankState<4>;
constexpr double phi=HallC::kPhi;
constexpr double invPhi=HallC::kInvPhi;
constexpr double invPhi2=HallC::kInvPhi2;
constexpr double soundSpeed=HallC::kSoundSpeed;
constexpr double steelYoung=2.0e11,steelDensity=7850;

constexpr int maxK=160;      // partials of a string
constexpr int maxKv=48;      // partials whose unison strings are kept apart
constexpr int maxKh=64;      // partials with a second polarisation: a wound string's
constexpr int plainKh=32;    // and a plain string's
constexpr int maxKl=40;      // partials that drive the longitudinal force
constexpr int maxLong=6;     // a string's longitudinal modes
constexpr int planeStart[6]{0,maxK,maxK+maxKv,maxK+2*maxKv,maxK+2*maxKv+maxKh,maxK+2*maxKv+2*maxKh};
constexpr int planeFloats=maxK+2*maxKv+3*maxKh;
constexpr int points=ribbed::kPoints; // 16 bridge points (0..11 treble, 12..15 cantilevered bass)
constexpr int maxModes=224;  // soundboard modes
constexpr int lidStops=3;
constexpr double lidAngles[lidStops]{0,14*pi/180,38*pi/180};
constexpr int bankPartials=10,duplexModes=2,bankSlots=bankPartials+duplexModes;
constexpr int duplexFrom=51; // C5: lowest grand key with duplex scales
constexpr int bankUpperSlots=16; // partials 13..28 (4 Four vectors) for non-duplex keys whose 12th design partial lies below t.crossover
static_assert(bankUpperSlots==16,"the upper open strings' modes fill four vectors");
constexpr int chunk=32;
constexpr int hfTapsPerPoint=4,hfDiffuseTaps=6,compactClosePoints=5;
constexpr int tapReads=4; // samples a tap between two of the host's reads (Impl::TapRead)
constexpr int roomLines=32,roomSpreads=3;
// Four spatial bridge zones feed a Hadamard network above modesTop.
// The lines decay with T60 = 2.2 / (f eta) up to about 4 kHz.
// Use each line's prime length at the 48 kHz voicing rate to preserve
// its travel time. Finding fresh primes at each rate moves treble nulls
// by changing the phase of the late reflections against the direct sound.
constexpr int hfZones=4,hfLinesPerZone=4,hfLines=hfZones*hfLinesPerZone,hfRingSize=2048;
constexpr int hfFrames48k[hfLines]{
  47,79,137,223,  // treble
  53,97,151,251,  // upper midrange
  59,103,173,269, // tenor
  67,127,197,307  // bass bridge
};
// Hetenyi beam-on-elastic-foundation decay constant across the keybed front rail
// (1/beta = 0.25 m chosen by ear on listening set 2; pending joint fit of beta and
// frameGive on Tools/benchmark_pedal_wash.py once out/ recordings are restored).
constexpr double frameBeta=1/.25;

struct Rng {
  std::uint32_t s;
  double uniform() noexcept {s=math::Lcg32(s);return (s>>8)*(1./16777216.);}
  double symmetric() noexcept {return 2*uniform()-1;}
  // Four uniforms summed: unit variance, within 3.5 deviations.
  double normal() noexcept {
    double total=0;
    for(int i=0;i<4;++i)total+=uniform();
    return (total-2)*1.7320508;
  }
};
Rng seeded(int a,int b,int c=0) noexcept {
  Rng r{static_cast<std::uint32_t>(2166136261u^(a*16777619u)^(b*374761393u)^(c*668265263u))};
  for(int i=0;i<4;++i)r.uniform();
  return r;
}
double clamp(double x,double lo,double hi) noexcept {return x!=x?lo:x<lo?lo:x>hi?hi:x;}
float clampf(float x,float lo,float hi) noexcept {return x!=x?lo:x<lo?lo:x>hi?hi:x;}
double mix(double a,double b,double t) noexcept {return a+(b-a)*t;}
double cosineRamp(double x) noexcept {const double u=clamp(x,0.,1.);return .5-.5*math::Cos(pi*u);}
#if defined(__clang__) || defined(__GNUC__)
#define KEYRA_FORCE_INLINE __attribute__((always_inline)) inline
#else
#define KEYRA_FORCE_INLINE inline
#endif
KEYRA_FORCE_INLINE double fastAbs(double x) noexcept {return math::Abs(x);}
KEYRA_FORCE_INLINE float fastAbsf(float x) noexcept {return math::Abs(x);}
KEYRA_FORCE_INLINE double fastSqrt(double x) noexcept {return math::Sqrt(x);}
#if defined(__clang__) || defined(__GNUC__)
#define KEYRA_NOINLINE __attribute__((noinline))
#elif defined(_MSC_VER)
#define KEYRA_NOINLINE __declspec(noinline)
#else
#define KEYRA_NOINLINE
#endif
// Bitwise IEEE-754 magnitude check: catches NaN, +/-Inf, and |x| > limit in one
// integer compare (works even under -ffast-math / -fno-builtin).
KEYRA_FORCE_INLINE std::uint32_t floatMagBits(float x) noexcept {
  return math::BitsOf(x)&0x7fffffffu;
}
KEYRA_FORCE_INLINE bool chunkMagBitsExceed(const float* data,int count,std::uint32_t limitBits) noexcept {
  int s=0;
  for(;s+4<=count;s+=4){
    if(math::AnyMagBitsExceed(Float4::Load(data+s),limitBits))return true;
  }
  for(;s<count;++s){
    if(floatMagBits(data[s])>limitBits)return true;
  }
  return false;
}
constexpr std::uint32_t maxVoiceForceBits=0x49742400u;  // 1.0e6f N (>50x fff peak)
constexpr std::uint32_t maxBusPressureBits=0x47c35000u; // 1.0e5f Pa (~194 dB SPL)
// The width of felt on the string, metres (the keys' shape, below).
double feltWidth(int key) noexcept {return mix(.008,.003,key/87.);}
// The most modes above the kept count whose give under the hammer is summed.
constexpr int restModes=512;
// cos and sin of an angle in radians via FastMath::SinCos (0.8 ulp across all
// angles, keeping unit-circle length without renormalization); every partial
// sounding is retuned through here while the pitch bends.
void turnOf(double angle,float& cosine,float& sine) noexcept {
  double s=0.0,c=0.0;
  math::SinCos(angle,s,c);
  cosine=static_cast<float>(c);sine=static_cast<float>(s);
}
// A value given at keys C2, C4 and C7 (15, 39 and 75), as Chaigne and
// Askenfelt's three hammers are, carried in straight lines beyond them.
double throughThree(int key,double c2,double c4,double c7) noexcept {
  return key<39?mix(c2,c4,(key-15)/24.):mix(c4,c7,(key-39)/36.);
}
// Strike-time mechanical gain (hammer felt impact, shank knock, backcheck
// catch, capo/agraffe knock): 0 at Mechanics 0%, 1.0 (exact calibrated real
// piano) at defaultMechanicsGain (40% knob), rising smoothly to 3.0x
// (+9.5 dB) at maximumMechanicsGain (100% knob).
inline float strikeMechanicsGain(float mechanics) noexcept {
  if(!(mechanics>0.f))return 0.f;
  if(mechanics==defaultMechanicsGain)return 1.f;
  const double pos=mechanicsPositionFromGain(mechanics);
  return static_cast<float>(math::Pow(pos/static_cast<double>(defaultMechanicsPosition),1.19897785));
}

using Vec=spatial::Vec3;
double dot(Vec a,Vec b) noexcept {return spatial::Dot(a,b);}
double norm(Vec a) noexcept {return spatial::Length(a);}
Vec unit(Vec a) noexcept {return spatial::Unit(a);}
// A reflecting plane n.p = d, and a point's or a direction's image in it
// (delegated to ProtocodusDSP/Spatial/RoomGeometry.h).
struct Plane {Vec n;double d;};
Vec mirror(Vec p,Plane m) noexcept {
  return spatial::Plane{m.d*m.n,m.n}.MirrorPoint(p);
}
Vec mirrorDirection(Vec a,Plane m) noexcept {
  return spatial::Plane{m.d*m.n,m.n}.MirrorDirection(a);
}

// A microphone pair. The board lies in z = 0, its strings on the z > 0 side
// of a grand; `side` is the face of the board the pair hears.
struct MicSpec {
  Vec position[2],axis[2];
  double cardioid;   // 0 omnidirectional, 1 cardioid
  double side;       // 1 the strings' side, -1 through the case
  double shade;      // how much a closed lid keeps from it
  double floor;      // the floor's reflection, signed
  double lid;        // the lid's reflection
  double room;       // how much of the room it hears
  double diffuse;    // the room's first answer against the board's own sound

  // Angular average of the two first-order patterns in an isotropic field,
  // divided by each capsule's mean-square response.
  double diffuseCoherence() const noexcept {
    const double g=0.5*cardioid;
    return spatial::FirstOrderMicPair{{},{},axis[0],axis[1],g,g}.DiffuseCoherence(0.0);
  }
};
// A piano as built. The dimensions are typical of each kind of piano, not
// one maker's instrument.
struct Design {
  bool upright;
  double bassLength;      // A0's speaking length, m
  int monochords;         // keys with one string
  int trichords;          // the first key with three
  int plain;              // the first key with plain steel strings
  double boardX,boardY;   // the soundboard, m
  int undamped;           // the first key without a damper
  bool duplex;
  double hammerMass,hammerStiffness; // against the reference hammers
  double dipoleHertz;     // under it the two faces cancel
  double firstModeScale;  // the first board mode against the levelled envelope, under 1 where it lies below dipoleHertz (designBoard)
  double catchSeconds,catchRun; // the action catches the hammer catchSeconds + catchRun / its speed after the blow
  double caseArm;         // m: the moment on the board's edge for each newton of the catch
  double bridgeMass;      // the bridge at its bass end, kg/m
  double bridgeTaper;     // its treble end's impedance against the bass end's
  double strike;          // where the hammers strike from the bass to middle C, as a share of the string (nearer the end above it, 1/16 at C7)
  int bassOctave;         // the lower note's partial the lowest octaves are tuned on (designStrings)
  double hammerTauScale;  // felt relaxation time multiplier (>1 warmer/softer, <1 crisper)
  double hammerExpDelta;  // felt compression exponent shift
  double woundCoreScale;  // effective wound-string core/winding bending stiffness scale
  double stringLossScale; // wire/pin internal loss multiplier
  double acrossScale;     // across-the-bridge horizontal polarization coupling multiplier
  double contour[3];      // the board's voicing, dB: about 225 Hz, about 420 Hz and from 1.2 kHz up (designBoard)
};
// One board geometry/plate per piano keeps the five modal boards stable while
// letting bridge mass/taper, strike point, hammer felt relaxation/stiffness/
// exponent, wound core stiffness, string loss, across-bridge coupling, and
// bass octave tuning give each body its own physical character.
constexpr Design designs[]{
  // 2.74 m concert grand (deep, singing, wide dynamic bloom)
  {false,2.01,8,20,20,1.45,1.55,69,true,1.,1.,50,1.,.014,.011,.25,.64,.47,.120,8, 1.00, 0.00,1.00,0.96,1.04,{-1.8,1.2,.5}},
  // 1.86 m parlor grand (warm, woody, intimate singing)
  {false,1.40,8,26,26,1.42,1.12,69,true,.98,.66,65,.55,.014,.011,.25,.60,.52,.121,8, 1.22,-0.08,1.01,0.98,1.08,{0,0,0}},
  // 1.50 m baby grand (crisp, percussive, quicker sustain, musical 6:3 bass tuning)
  {false,1.14,10,28,28,1.40,.86,68,true,.90,1.16,80,1.,.014,.011,.25,.56,.42,.114,6, 0.92, 0.03,1.01,1.12,0.88,{0,0,0}},
  // 1.25 m upright (warm soft felt, thicker less-tapered bridge, realistic wound bass B,
  // realistic ~10-16 ms backcheck catch and grand-comparable caseArm to avoid instant treble thump)
  {true,1.18,10,30,30,1.40,.95,66,false,.90,.38,90,1.,.010,.008,.24,.70,.55,.122,4, 1.16,-0.04,1.03,1.02,0.98,{0,0,0}},
  // 2.00 m studio grand (balanced clarity & Salamander-matched wound bass B)
  {false,1.60,8,26,26,1.43,1.22,69,true,.95,1.38,62,1.,.014,.011,.25,.68,.43,.115,8, 0.84, 0.05,1.00,1.02,0.94,{0,0,0}},
};
static_assert(std::size(designs)==bodyCount,"designs table must match bodyCount");
static_assert(ribbed::kBodies==bodyCount,"RibbedBoardData body count must match bodyCount");
// The width of damper felt along the string, metres: an estimate from typical
// grand wedge/flat dampers and upright strips, not a measurement.
double damperWidth(const Design& d,int key) noexcept {
  const double t=clamp(key/static_cast<double>(std::max(1,d.undamped)),0,1);
  return d.upright?mix(.040,.018,t):mix(.055,.022,t);
}
// Store both weights in the original eight bytes per partial. The same
// contact footprint acts on a struck string and on the sympathetic bank.
struct DamperMode {float loss,nap;};
// A wedge seated at 0.115 L absorbs displacement locally. Flexing it
// also takes energy even if the centre is at a displacement node. The
// k^4 term keeps the fundamental free of the added slope loss while
// damping the 7th to 9th partials. See Docs/validation/keyboard-2026-12-12.md.
DamperMode damperFelt(const Design& d,int key,double length,int partialNumber) noexcept {
  const double a=partialNumber*pi*damperWidth(d,key)/length;
  const double sinc=math::Abs(a)<1e-6?1-a*a/6:math::Sin(a)/a;
  const double centre=partialNumber*pi*.115;
  const double c=math::Cos(2*centre)*sinc;
  const double disp=.5*(1-c);
  const double u2=(1.7*a)*(1.7*a),u4=u2*u2;
  // A felt pad can follow the mean slope across its footprint. Opposite
  // slopes rock it in opposite directions, even though each still loses
  // energy to local compression. Average cos(kx) before squaring it.
  const double half=.5*a;
  const double footprint=half<1.e-6?1.-half*half/6.:math::Sin(half)/half;
  const double tilt=math::Cos(centre)*footprint;
  const double bend=(u4/(1+u4))*tilt*tilt;
  // Estimate the combined loss by applying rocking to the share left
  // after local compression. This still catches a node under the pad.
  const double loss=.2+.8*std::min(1.,disp+(1.-disp)*bend);
  // At first contact the nap moves as a patch. Coherent displacement
  // loads the surface directly. Let coherent tilt engage up to half
  // the residual .2 loss as the fibres slide. The backing carries
  // the rest as it seats. This is a voicing estimate. Since mean^2
  // <= disp and tilt^2 <= 1, the nap never takes more than total loss.
  // See Docs/validation/dampers-2026-12-12.md.
  const double mean=math::Sin(centre)*footprint;
  const double surface=.8*mean*mean+.1*tilt*tilt;
  return {static_cast<float>(loss),static_cast<float>(surface/loss)};
}
// Interpolate between nap and core engagement. Both have exact endpoints
// of zero for a free string and one for a fully seated damper.
constexpr float damperCoreCurve=2.0f,damperNapBoost=.15f;
KEYRA_FORCE_INLINE void damperEngageTerms(float d,float& core,float& span) noexcept {
  if(d<=0.f){core=0.f;span=0.f;return;}
  if(d>=1.f){core=1.f;span=0.f;return;}
  const float u=1.f-d;
  core=d-damperCoreCurve*d*d*u;
  const float graze=d+damperNapBoost*d*u;
  span=graze-core;
}
// The bridge's bending waves are bridgeWave / sqrt(f) m long (maple 33 mm
// high).
constexpr double bridgeWave=16.3;
// The soundboard between two ribs. A piano's ribs cross the grain 11 to 14
// cm apart; where half a bending wavelength along the grain fits between two
// of them the waves no longer feel the ribs as stiffness spread over the
// board but stay in the bays between them (K. Ege and X. Boutillon, "Vibro-
// acoustics of the piano soundboard: reduced models, mobility synthesis and
// acoustical radiation regime", J. Sound Vib. 332, 2013: one plate to 1.1
// kHz on their upright, waveguides between the ribs above, and the point
// mobility rising there; N. Giordano, "Mechanical impedance of a piano
// soundboard", JASA 103, 1998, measured the same fall of the impedance as a
// step). For an 8.5 mm spruce panel (E 12 GPa along the grain and 0.8 GPa
// across, 430 kg/m3) with ribs 12.5 cm apart that is
//   ribHertz = (pi / 2) sqrt(D_L / (rho h)) / pitch^2 = 1.3 kHz,
// D_L = E_L h^3 / 12 = 614 N m, and the bare panel's point impedance is
//   panelImpedance = 8 sqrt(sqrt(D_L D_R) rho h) = 193 kg/s
// (170 to 215 from 8 to 9 mm; 200, the round figure, is used), against the
// 1 450 to 2 075 kg/s of the ribbed
// plates the solver builds. Typical figures, like the rest of each Design,
// not one maker's board; nothing here is fitted. What they were checked
// against: over the first 120 ms the fundamentals of A5 to A6 fall 60 to 143
// dB/s on nine real pianos (the MAPS Disklavier upright close and far, its
// Steingraeber, Bechstein, Boesendorfer and concert grand samples,
// bitKlavier's grand, the Salamander and the Helsinki upright; medians of
// eight or nine at A5, C6, D#6, F#6 and A6: 60, 116, 78, 106, 143). 3.5.2's
// concert grand gave 27, 30, 52, 61 and 64 and its upright 31, 37, 55, 48
// and 59; with the panel 45, 48, 85, 101 and 125, and 52, 69, 121, 171 and
// 114, and the level they stand at after 150 ms, 4 and 2 dB over the real
// pianos' from C4 to C8 before, is within 1 dB of it on average. From C7 up
// the concert grand's first fall is steeper than the medians (138 to 265
// dB/s against 58 to 134), the upright's scatters about them (70 to 222),
// and C6's is still slower (48 and 69 against 116): README, Known gaps;
// Tools/measure_decay_stages.py is the measure
// (Docs/validation/final-release-scan-2026-12-19.md).
constexpr double ribHertz=1300.,panelImpedance=200.;
constexpr double hfLoss=.017;           // HF FDN loss factor at Soundboard = .5
// Modal levelling envelope (Hz). At 3 kHz (2.0.0) the
// middle of the keyboard held 5 to 9 dB less in the 4 kHz octave than the
// Salamander grand's forte notes; at 12 kHz the bass held more between its
// partials than they do.
constexpr double radiationCorner=7200;
constexpr double patchRadius=.5;        // m: what radiates about the bridge above the modes
// A note holds two knocks under its fundamental, read on the Salamander
// grand where the fundamental leaves room for them.
// The thump, from 60 to about 350 Hz, is not the blow: it arrives 22 ms
// after the softest notes' onsets and 14.5 after the hardest (the median
// from C#4 to C8 of when what a note holds from 60 to 180 Hz comes within
// 6 dB of its peak), which is when the action catches the hammer coming back
// off the string, taken here as its cause: catchSeconds and catchRun metres
// at the speed the model's hammer comes back with, after it leaves (the
// model's thump then arrives within 4 ms of the recorded one, by the same
// median, at each of seven layers). The hammer's momentum then goes through the key into the keybed, and the case
// hands it, four-pole smoothed at caseHertz (~174 Hz -3 dB corner, -24 dB/oct
// asymptote: vs the old 2-pole @ 300 Hz, +0.53 ms LF group delay and -0.53 dB
// at 180 Hz [within 0.2 dB up to ~120 Hz], while cutting 1.5/2.0/2.6 kHz an
// extra 18.8/23.5/27.8 dB to stop ribbed-board rim leaks), to the edge of the board the action
// is hung along: a moment of caseArm metres for each newton, keybedShare of
// it on the whole edge alike, where it also heaves the board by rimHeave of
// each mode's mean shape for each metre of the arm, and the rest at the
// key's own place, so that no two keys thump alike. The four were originally fitted
// (on the 2-pole @ 300 Hz filter, staying within 0.53 dB across 60-180 Hz) to
// the same notes: from C4 to C8 at three layers, what a key holds from 60 to
// 110 and from 110 to 180 Hz stands within 4 dB of the recording's in the
// median and within 14 on single keys, each against its piano's middle
// notes, and the 40 to 70 Hz the top keys ring on with for a quarter of a
// second within a few dB. (Through 2.3.0 the blow itself knocked every point
// of the bridge alike, which rang one mode, the same on every key, 13 to
// 17 dB over these notes from 110 to 180 Hz. A Steinway's notes thump 8 to
// 10 dB harder than the Salamander's: the level is one piano's.) The
// upright's are set against a recorded upright's notes from C4 up (MAPS,
// ENSTDkCl), a Disklavier, whose thump comes with the blow: caught at once,
// the model's stood within 3.1 dB of it in every band on the original 2-pole filter.
constexpr double caseHertz=400,keybedShare=.75,rimHeave=15;
// The knock, from 180 Hz up, comes with the blow, within 5 ms of the onset
// at every layer, and only at the top: from C6 up it is as loud as the note
// itself at a middle layer, at A5 it is not there, and under a bass note
// nothing precedes the strings (15 ms before a note from C1 to D#3 the
// recording holds 20 to 30 dB less from 400 to 1200 Hz than a knock on every
// key gave). The top strings end on the capo d'astro bar, a bar of the
// frame itself, where the others end on agraffes over the pin block: the
// blow's lean on that bar is taken as the cause. From capoFrom up (faded in
// over six keys) it reaches the board's edge at the key's place, above
// knockHertz, as a moment of knockArm metres for each newton. Fitted: from
// A6 to C8 what a key holds from 350 to 700 and from 700 to 1100 Hz stands
// 2 to 4 dB over the recording's in the median and within 8 on single keys;
// from C6 to F#6 it is 2 to 12 dB short. The strings' own pull on the bridge
// is 15 to 25 dB short of it.
constexpr double knockArm=.017,knockHertz=180;
constexpr double whisperTravel=1.9e-6;   // m: see whisper()
// The case sounds too. The pairs hear the board from near it, but what the
// blow's knock shakes in the frame and the case reaches them mostly by the
// room: caseSound of what the knock gives the board's edge goes to the room
// as well, in other signs than the board's sound, so that the two channels
// stay as far apart as they were. Fitted to what the Salamander's notes
// from C6 to C8 leave from 280 to 710 Hz after the knock: 15, 21, 24, 28
// and 36 dB under its peak 60, 100, 150, 200 and 300 ms after it (from
// 400 ms on that recording is at its own floor), where the model without it
// stood 19, 28, 32, 38 and 47 dB under and with it stands 15, 21, 29, 29
// and 39; from 180 to 280 Hz the recording's 14, 19, 22, 27 and 34 against
// 11, 16, 21, 27 and 34. The board at half its loss rang as long, but took
// the bass and the middle twice as long to reach their level (the
// benchmark's rise, 14 to 26 ms). The caught hammer's thump is left out:
// from 60 to 110 Hz the model's stands within 2 dB of the recorded one to
// 200 ms without the room, and with it in the room the bass's partials
// stood 0.2 to 0.3 dB further from the recording's.
constexpr float caseSound=.6f;
// Baffled action/pedal cavity noises (ActionBurst and DamperWoosh) have far
// less diffuse power into the hall than open-string hammer impact (ShankVoice
// and FeltBurst); scale their room-tank send (-16.5 dB) via roomAirRing while
// keeping struck hammer-on-string impact and direct mic pickup unchanged.
constexpr float actionRoomAirScale=.15f;
// Dedicated dry Close-mic mechanics-only bus multiplier (knob-independent,
// driven at full maximumMechanicsGain reference and scaled just below digital
// full scale under worst-case multi-finger ff playing + pedal stomp).
constexpr float pureMechOutGain=2.0f;
// Control-free acoustic coupling gains for external stereo audio entering the
// piano's open soundboard / sympathetic bridge (`extIn`).
constexpr float extBridgeGain=15.0f,extBoardGain=.45f;
// Sixteen lines gave an impulse back 1.4 dB louder than the eight of 2.6.0
// did, and .85 kept the room's level. The thirty-two of 2.17.0 keep the
// level the owner chose them at by ear: the room 2.2 dB under 2.16's at the
// same Room, as the listening set played it (Docs/decisions.md, 2026-11-16);
// at .85 they would stand 1.5 dB over it.
constexpr float roomLevel=HallC::kRoomLevel;
constexpr bool isPrime(int n){return HallC::IsPrime(n);}
static_assert([]{
  for(int k=0;k<hfLines;++k){
    const int n=hfFrames48k[k];
    if(!isPrime(n)||n<6||4*n>hfRingSize-3)return false;
    for(int j=0;j<k;++j)if(n>hfFrames48k[j]-6&&n<hfFrames48k[j]+6)return false;
  }
  return true;
}(),"HF delays must fit and stay distinct from 8 through 192 kHz");
constexpr int roomRow[micCount]{2,6,4,8,15};
static_assert([]{for(int r:roomRow)if(r==1||r==3)return false;return true;}(),"no microphone on the strings' or the knock's row");
constexpr int earlyWalls=HallC::kEarlyReflections;
static_assert(roomLines==HallC::kLines);
constexpr int capoFrom=60;
// One catch is not the next. Over the sixteen layers of a Salamander key the
// thump stands 2.7 dB (60 to 110 Hz) and 2.6 dB (110 to 180 Hz) off a line
// in the note's level; these spreads of its strength (dB) and of its time (a
// factor's logarithm) give 2.5 and 2.2.
constexpr double catchSpreadDb=2,catchSpreadTime=.2;
// Nor does the hammer land the same twice: its shank flexes and its centre
// has play, so the felt's face tilts across the unison (one end string takes
// more of the blow and the other less), lands a little along the string
// either way (metres), and meets felt a little softer or harder beside the
// grooves the strings have cut (decades of stiffness). These spreads are
// estimates from an action's tolerances, not measurements, chosen by ear
// (the owner, 2026-11-16, 2.23.0). The recordings only bound them: new
// second strikes of a key differ in their partials' balance by no more than
// the measurement's scatter, 2 dB (Docs/research/realism-candidates-2026-11-04.md),
// and with these middle C's first eight partials spread 0.5 dB from strike
// to strike.
constexpr double strikeTiltSpread=.05,strikeShiftSpread=.0003,strikeFeltSpread=.02;
// The outer nap reaches the firmer felt at this share of the core depth.
constexpr double napKnee=.45;
constexpr double keyboardWidth=1.23;    // m, centred on the board's edge
// A string struck at an eighth of its length leans seven eighths of the blow
// on its near end, in the iron frame. That lean moves the iron the strings
// end on, and with it the near end of every string whose damper is off:
// frameGive metres a newton, the iron
// under the string ends taken as one damped resonance at frameCorner (a
// Butterworth pair), above which its mass holds it still. Both are fitted:
// to what the Yamaha C3's pedalled takes hold between a note's partials
// from 150 Hz to 2.4 kHz (Tools/benchmark_pedal_wash.py), and to the top
// strings of the Salamander grand, the median of which rings at its own
// pitch 72 to 89 dB under the peak of a forte note struck from C6 to F#7.
// The bridge's own travel left the first 25 dB short in the median and the
// second 40. The two disagree by a few dB: at this give the first is still
// 6 to 8 dB short and the second within 3 dB. frameCorner and frameEndCorner
// model cast-iron pinblock mass loading so low-mid pedalled bloom stays warm
// without broadband hammer impulses plucking unrelated midrange chromatic strings.
constexpr double frameGive=1.20e-7,frameCorner=300,frameEndCorner=260;
constexpr double bankBridgeShare=.92;
// Low-band cross-bridge sympathetic coupling: FEM real transfer mobility from
// mode 0 up to lowCrossTop, beam-loaded by lowCrossShare, combined in a two-band
// passive split with the local plate mobility high-passed at lowCrossTop.
constexpr double lowCrossTop=250,lowCrossShare=.8;

// The blow: 5 m/s at full velocity before the top's rise below, and under
// it the velocity to a power: 1 at Dynamics 0.5, where the notes' levels
// stand within 2 dB of the Salamander grand's sixteen layers from velocity
// 31 up and 2.6 dB under them below it (2.0.0's speeds, even in dB, were 2.5 dB under in the soft
// and medium layers and 4.4 dB over at the hardest) and within 2 dB of a
// Disklavier's notes (MAPS, ENSTDkCl), and 0.4 to 1.6 from Dynamics 0 to 1:
// 10, 25 and 40 dB between the softest and the hardest blow. `softest`
// keeps the lowest velocity a blow, 0.28 m/s at Dynamics 0.5.
// The top velocities fly faster than that power, to 6.75 m/s at 127
// (2.21.0, the owner's choice by ear of a fortissimo, 2026-11-16):
// `topRise` more by the eighth power of the velocity, 4 % at 96 and 13 % at
// 112. Without it the middle of the keyboard (C3 to B5) rose 6.6 dB from
// the Salamander's eighth layer (velocity 61) to its sixteenth (124) where
// the recording rises 8.2, and held 3 to 5 dB less than it from 1.4 to
// 11 kHz at the sixteenth; with it 9.0 dB, and 0.5 to 3.5 dB less. A rise
// of 0.2 met the recording's step (8.1 dB); the owner chose the harder
// top. That put the bass over the recording, 7.8 dB against 6.2 (5.6
// before), so below middle C the rise fades with the key to none at A0
// (2.22.0, the owner's choice by ear against the Salamander's hardest
// takes; a key's `topRise`): 5.0 m/s at A0, 5.7 at C2, 6.75 from middle C
// up. On the eight recorded keys from A0 to A2 the step from the eighth
// layer to the sixteenth then stands 0.6 dB from the recording's on
// average where it stood 1.6. The treble from C6 stays over it, 13.9 dB
// against 9.7 (10.5 before): README, Known gaps.
// Calibrated hammer speed curve (3.0.6): velocity floor 0.04 and exponent 1.12
// at default Dynamics=0.5 widen bass/tenor/mid dynamic span to ~19.5-22 dB
// (matching Salamander's 16 layers, Helsinki, MAESTRO and Piano V3) while a
// smooth u^4 high-velocity flare replaces the sharp u^8 surge so intermediate
// velocity steps stay even across the entire compass.
// What the code below does today, which the figures above (2.21.0 and
// 2.22.0) no longer give: 5.25 m/s at full velocity before the rise; the
// rise by the fourth power of the velocity, 0.22 at middle C; under middle
// C it keeps 82 % of that at A0 (the upright 70 %) instead of fading to
// none, and from D#6 it fades to none at B7 (KeyData::topRise). At velocity
// 127 that is 6.2 m/s at A0, 6.3 at C2, 6.4 from middle C to D#6 and 5.25
// from B7 up.
constexpr double softest=.04,topRise=.22;
// The softest blow. The power above knows no slowest hammer: with the wider
// exponents of 3.0.6 and after, the default Dynamics put velocity 1 at
// 0.009 m/s and velocity 8 at 0.05. A grand's hammer needs sqrt(2 g h) =
// 0.2 m/s at the let-off only to rise the last h = 2 mm to its string (the
// usual regulation: an estimate from practice, not a measurement), and one
// leaving at 0.25 m/s still arrives at 0.15, so no key places a blow far
// under that. Velocity 1 stood 82 dB under velocity 64 on the strings and
// velocity 8 some 55, the catch came over a second after the blow, and the
// softest recorded layers, the Salamander's first (velocity 14) and the
// Helsinki upright's first (15), stood 19 dB under their pianos' others.
//
// softestBlow is the grands' slowest blow, velocity 1, added to the law's
// speed as an energy (a blow of 0.6 m/s gains 0.5 dB, one of 2 m/s 0.04).
// At it the grands' keys from A0 to C4 stand 20 to 24 dB under their own
// velocity 64. That span is then held for every key, measured on the model's
// own keys through Close (88 keys by 17 velocities of each piano):
//   - up the treble the same speed leaves less and less on the string, as
//     the felt's contact outlasts the string's period: under 0.8 m/s C6's
//     and C7's fundamentals fall 4 to 5 dB for each dB of hammer speed where
//     A2's falls 1.1, and with 0.2 m/s on every key they stood 32 and 26 dB
//     under the Salamander's first layer against its eighth (that layer's
//     fundamental lies 7 to 20 dB under the eighth's on every key from A1
//     to C8, so a real grand's softest notes are even up the scale; a
//     voicer hardens a treble hammer's crown for it, which the felt law
//     here, fitted to the louder layers, does not hold: README, Known
//     gaps). softestTreble is the speed the top keys need for the bass's
//     22 dB, and the curve between is the keys' own (within 1.0 dB of speed
//     rms over the five pianos);
//   - the upright's keys need 0.28 m/s for it in the bass.
// The Salamander's first layer then lies 7 dB from the recorded level where
// its second lies 4.5 (19 and 8 before), the Helsinki upright's first 3.5
// (19): Docs/validation/grand- and upright-softest-blow-benchmark-2026-12-11.
// From C7 up the soft layers now stand as far over the recorded grand's as
// the loud ones always did (5 to 8 dB: the keys are voiced even here, and
// the recorded top octave is quieter), which the same reports list.
constexpr double softestBlow=.2,softestUpright=.28,softestTreble=.95,gravity=9.81;
double softestSpeed(int key,bool upright) noexcept {
  const double treble=softestTreble*math::Pow(cosineRamp(key/90.),1.5);
  return math::Hypot(upright?softestUpright:softestBlow,treble);
}
double dynamicsPower(double dynamics) noexcept {return .44+1.36*dynamics;}
// A plectrum's pull at a tension of 700 N, for each m/s of the blow the
// velocity would have given (startContact).
constexpr double pluckNewtons=3.8;
// Where a note's partials stop carrying its level as a blow goes over to a
// pluck: a partial counts by its number's inverse, and half as much here.
constexpr double pluckReachHertz=2000;
// How far under its heaviest the bolt is at Amount 0, in decades (boltScale):
// the minimum depth of an active preparation (minimumPrepAmount).
constexpr double boltDecades=3;
// The room's power in the distant pair against the strings', on a held mezzo
// forte note: the Concert Grand's median through the keys, the other four
// pianos' being 0.9 to 1.0. The lower, since a room answers single keys ten
// times apart (a tenth of the keys under 0.1 to 0.3, a tenth over 2.3 to
// 4.7), and a key taken down for more room than it has sounds thin (mixMics).
constexpr double roomOfDistant=.7;
double hammerSpeed(double velocity,double dynamics,double rise,double floor=softest) noexcept {
  const double u=(velocity+floor)/(1+floor),u2=u*u,u4=u2*u2;
  return 5.25*math::Pow(u,dynamicsPower(dynamics))*(1+rise*u4);
}

MicSpec micSpec(const Design& d,int mic) noexcept {
  const double X=d.boardX,Y=d.boardY;
  const auto toward=[](Vec from,Vec to,double turn){ // the axis toward `to`, turned about the vertical
    const Vec a=unit(to-from);const double c=math::Cos(turn),s=math::Sin(turn);
    return Vec{a.x*c-a.y*s,a.x*s+a.y*c,a.z};};
  // The close pair's share of the room is set against what the Salamander's
  // treble notes leave from 280 to 710 Hz once the knock under them is over:
  // 24 and 36 dB down 150 and 300 ms after its peak. At 0.03 (2.3.0) the
  // model's stood 41 and 67 dB down, at 0.45 it stood 32 and 47, and with
  // the case's own sound in the room (caseSound) 29 and 39. It is not free:
  // the bass partials stand 0.9 dB further from the recording's than without
  // it. (2.4.0 also read 47 dB at 600 ms, which is that recording's floor.)
  if(!d.upright)switch(mic){
    case micClose: return {{{.30*X,.22,.20},{.72*X,.20,.20}},{{0,0,-1},{0,0,-1}},0,1,.25,0,.5,.50,.42};
    case micXY: {const Vec at{X+.8,.45*Y,1.3},aim{.5*X,.4*Y,0};
      return {{at,at},{toward(at,aim,-pi/4),toward(at,aim,pi/4)},1,1,.8,-.3,.6,.18,.7};}
    case micLive: return {{{X+2.3,.5*Y-.6,1.6},{X+2.3,.5*Y+.6,1.6}},{{-1,0,0},{-1,0,0}},0,1,.85,-.3,.6,.45,1.2};
    case micDistant: return {{{X+6,.5*Y-1.5,2.5},{X+6,.5*Y+1.5,2.5}},{{-1,0,0},{-1,0,0}},0,1,.9,-.3,.6,1.,2.};
    // One cardioid 0.45 m over the strings, aimed down, a little toward the
    // treble from the middle and toward the hammers, where a single
    // microphone is commonly set to take the whole compass. Over the middle
    // of the board it left a parlor grand's top keys 19 dB under the even
    // scale, more than voicing pulls (KeyraLevels).
    default: return {{{.6*X,.3*Y,.45},{.6*X,.3*Y,.45}},{{0,0,-1},{0,0,-1}},1,1,.5,0,.45,.3,.5};
  }
  // An upright: x across, y up, the open back on the z > 0 side.
  switch(mic){
    case micClose: return {{{.30*X,.55*Y,.30},{.70*X,.55*Y,.30}},{{0,0,-1},{0,0,-1}},0,1,.45,.3,0,.45,.35};
    case micXY: {const Vec at{.5*X,.6*Y,1.};
      return {{at,at},{unit(Vec{-1,0,-1}),unit(Vec{1,0,-1})},1,1,.55,.4,0,.18,.7};}
    case micLive: return {{{.25*X,Y+.45,-.45},{.75*X,Y+.45,-.45}},{{0,-1,0},{0,-1,0}},0,-1,.9,0,0,.4,1.};
    case micDistant: return {{{.5*X-1.5,1.3,-4.},{.5*X+1.5,1.3,-4.}},{{0,0,1},{0,0,1}},0,-1,.6,.4,0,1.,2.};
    // One cardioid 0.3 m over the open top, at the middle, aimed down at the
    // strings' side.
    default: return {{{.5*X,Y+.3,-.1},{.5*X,Y+.3,-.1}},{{0,-1,0},{0,-1,0}},1,-1,.3,0,0,.3,.5};
  }
}
struct MicMechSpec {
  double rimGain;   // mechanical soundboard-rim pickup relative to Close
  double airGain;   // airborne mechanics pickup relative to Close-normalized board
  double cutoffHz;  // air-absorption + baffle/occlusion 1-pole LP corner on mechanics (0 = bypassed)
};
MicMechSpec micMechSpec(bool upright,int mic) noexcept {
  if(!upright)switch(mic){
    case micClose:   return {1.00,1.00,0.};     // 20 cm over hammers/dampers: calibrated reference
    case micTube:    return {.76, .72, 3800.};  // 45 cm mono valve cardioid over strings: warm & intimate
    case micXY:      return {.54, .46, 2400.};  // ~1.5 m at open lid lip: clean concert-close
    case micLive:    return {.38, .28, 1400.};  // 2.3 m room omnis: recessed & warm
    default:         return {.28, .18, 950.};   // 6 m hall omnis (Distant): softest & darkest
  }
  // Upright: Close (0.3 m) and XY (1.0 m) sit behind the solid spruce soundboard,
  // Tube sits 0.3 m directly over the open top, Live sits on the player's side
  // above the keyboard, and Distant sits 4 m out in front.
  switch(mic){
    case micClose:   return {.72, .58, 1500.};  // behind soundboard: baffled HF, warm woody body
    case micXY:      return {.48, .36, 1150.};  // 1 m behind soundboard: clean, dark action
    case micLive:    return {1.32,1.40,0.};     // player's side above keyboard: loudest & brightest
    case micDistant: return {.30, .20, 900.};   // 4 m out in room: soft & dark
    default:         return {1.10,1.15,4500.};  // Tube over open top: crisp hammer/damper detail
  }
}
inline double micHfLidScale(bool upright,int mic,int p) noexcept {
  if(upright||mic!=micClose)return 1.;
  return mix(.18,1.,cosineRamp((p-3.)/3.));
}
Plane floorPlane(const Design& d) noexcept {return d.upright?Plane{{0,1,0},-.25}:Plane{{0,0,1},-.7};}
// A grand's lid, hinged along the bass side .28 m over the board.
Plane lidPlane(int stop) noexcept {
  const double a=lidAngles[stop];return {{-math::Sin(a),0,math::Cos(a)},.28*math::Cos(a)};
}

struct KeyData {
  int strings=1,partials=1;
  bool wound=false;
  double hertz=0,length=0,tension=0,density=0,inharmonicity=0,impedance=0,strike=0;
  double hammerMass=0,hammerStiffness=0,hammerExponent=0,hammerTau=0,hammerEps=0,hammerCore=0,feltCore=0;
  double topRise=0;            // the top velocities' extra speed on this key (hammerSpeed)
  double stretchCents=0;
  double tunedCents=0,tone=0;  // the tuner's and the technician's last touch by ear (KeyVoicing.h, keyRegulation)
  double loss1=0,loss2=0,loss3=0,acrossLossScale=1.; // the string's own losses: loss1 + loss2 f/kHz + loss3 w^2, 1/s
  double damper=0;             // the damper's loss on the strings, 1/s
  double bridge=0;             // where on the bridge, 0..points-1
  double young=0;              // E S of the core, N
  float ratio[maxK]{},shape[maxK]{};
  float couplingRe[maxK]{},couplingIm[maxK]{}; // 2 f0 Z0 Y(w), 1/s
  // How many times what the ribbed plate alone would take of each partial
  // the bridge takes on the panel (ribHertz): 1 below the ribs' frequency.
  float panelTakes[maxK]{};
  float detune[3]{},polarisation[3]{},share[3]{},across[3]{},acrossDrive[3]{};
  float stray[3][maxKv]{};     // each string's partial against the ratio, wound strings only
  float polar[3][maxKh]{};     // and its partial along the bridge against the one down into it
  float duplexRatio[duplexModes]{};
  DamperMode damperFelt[maxK]{};
};
struct HfTap {float gain,seconds;};
// What a key's tone does to its partial n's pull on the bridge: dB for each
// octave of n, up to the eighth partial and level from there, so that it
// leaves the top of the spectrum as it stands beside the middle.
inline double toneGain(double tone,int n) noexcept {
  return tone==0?1.:math::Pow(10.,tone*math::Log2(static_cast<double>(std::min(n,8)))/20.);
}
struct Tables {
  Design design{};
  KeyData keys[keyCount];
  int modes=0;
  double crossover=0;          // Hz, the modes' top
  double besideGain=0,besideLow=0,besideHigh=0; // what radiates beside the modes: its level, and Hz
  double infinite=0;           // the plate's point impedance, kg/s
  float bridgeX[points]{},bridgeY[points]{};
  float hfZoneWeight[points][hfZones]{};
  float frameKernel[points][points]{},frameSelf[keyCount]{};
  int bankFramePlace[keyCount]{};float bankFrameMix[keyCount]{};
  float modeHertz[maxModes]{},modeLoss[maxModes]{};
  float modeIn[points][maxModes]{};         // shape at the point / (modal mass w)
  float modeHeave[maxModes]{};              // mean shape / (modal mass w)
  float modeEdge[points][maxModes]{};       // slope across the action's edge at a place / (modal mass w)
  double bridgeCross[points][points]{};     // the board's low-band transfer mobility between bridge points, s/kg (designBoard)
  // Each mode's radiation to a microphone, as acceleration to pascals:
  // directly, by the floor and by the lid at each stop.
  float direct[micCount][2][2][maxModes]{};
  float floor[micCount][2][2][maxModes]{};
  float lid[lidStops][micCount][2][2][maxModes]{};
  float diffuse[micCount][2][2][maxModes]{};
  // Each pair's level in the mix, and unsigned per-channel LF FEM transfer
  // ratios for direct bass-bridge onset coupling.
  float micLevel[micCount]{};
  float lfPointGain[micCount][2][points]{};
  // Each microphone's mean distance to the board, m: where its pattern's
  // gradient part lifts the bass (MicCircuit).
  float micDistance[micCount]{};
  HfTap hfDirect[micCount][2][points]{},hfFloor[micCount][2][points]{},hfLid[lidStops][micCount][2][points]{};
  HfTap hfDiffuse[micCount][2][points][hfDiffuseTaps]{};
  HfTap airDirect[micCount][2][points]{},airFloor[micCount][2][points]{},airLid[lidStops][micCount][2][points]{};
  MicSpec mic[micCount]{};
};

// Map a key's continuous bridge coordinate onto its bridge segment without
// interpolating across the treble (0..11) to cantilevered bass (12..15) gap.
inline void bridgeSegment(const KeyData& key,int& point,float& mix) noexcept {
  const int lo=key.wound?ribbed::kTreblePoints:0;
  const int hi=key.wound?(points-2):(ribbed::kTreblePoints-2);
  point=std::max(lo,std::min(hi,static_cast<int>(key.bridge)));
  mix=static_cast<float>(clamp(key.bridge-point,0.,1.));
}
// Smooth bridge weight for upper-treble keys (>= D#6): softly concentrates
// near bridge points to reduce multi-mic HF delay combing without the sharp
// 7-12 dB ILD/HF jumps of a hard pmix < 0.5 step snap. Applied uniformly across
// designBoard, struck, attack and open-bank paths so energy remains passive.
inline float trebleBridgeMix(int key,float m) noexcept {
  if(key<66)return m;
  const double blend=cosineRamp((key-65.)/6.);
  const double shaped=cosineRamp((static_cast<double>(m)-.40)/.20);
  return static_cast<float>(mix(static_cast<double>(m),shaped,blend));
}

// --- the scale -----------------------------------------------------------
void designStrings(Tables& t,int body) noexcept {
  const Design& d=t.design;
  // The plain strings' speaking length doubles a little less than every
  // octave down from C8's 51.5 mm, until the case's length bends it over: no
  // plain string is longer than 0.87 of A0's. The wound strings have a bridge
  // of their own: from the lowest plain string's length at the break to A0's.
  // Set against the strings' stiffness as the recorded pianos' partials give
  // it: the concert grand's inharmonicity stands within 8 % of the
  // Salamander grand's from C3 to F#6 and the upright's within 38 % of the
  // Helsinki upright's plain strings (22 % low to 38 % high). Through 2.4.0
  // the rule bent every string from the bass up, which left the plain
  // strings 10 to 100 % stiffer than the recorded ones: C4's twentieth
  // partial 18 cents and C3's thirtieth 37 cents sharp of the Salamander's.
  const auto ideal=[](int key){return .0515*math::Pow(2.,(87-key)/12.*.93);};
  constexpr double bend=8;
  const double longest=.87*d.bassLength;
  const auto plainLength=[&](int key){return math::Pow(math::Pow(ideal(key),-bend)+math::Pow(longest,-bend),-1/bend);};
  for(int i=0;i<keyCount;++i){
    KeyData& k=t.keys[i];
    k.hertz=440*math::Pow(2.,(i-48)/12.);
    k.strings=i<d.monochords?1:i<d.trichords?2:3;
    k.wound=i<d.plain;
    double core;
    const double fBreak=440*math::Pow(2.,(d.plain-48)/12.);
    const double lBreak=plainLength(d.plain);
    constexpr double coreBreak=1.125e-3;
    const double muBreak=steelDensity*pi*coreBreak*coreBreak/4;
    const double tBreak=4*lBreak*lBreak*fBreak*fBreak*muBreak;
    // [estimate] 645 N matches Concert (651.8 N) and Parlor (648.6 N) break tension
    // so only short-scale Baby Grand (565.3 N) receives core scaling, capped at 1.10x.
    const double breakBoost=tBreak<645.?std::min(1.10,math::Sqrt(645./tBreak)):1.;
    if(!k.wound){
      // Plain wire from 0.775 mm at the top to ~1.125 mm at the break (scaled up
      // gently on short-scale pianos so break tension stays >= ~645 N).
      const double u=(87-i)/(87.-d.plain);
      core=(.775+.35*u)*1e-3*mix(1.,breakBoost,math::Pow(u,2.5));
      k.length=plainLength(i);
      k.density=steelDensity*pi*core*core/4;
      k.tension=4*k.length*k.length*k.hertz*k.hertz*k.density;
      k.inharmonicity=pi*pi*pi*steelYoung*math::Pow(core,4)/(64*k.tension*k.length*k.length);
    }else{
      // Copper-wound strings: the winding sets the mass for the tension the
      // scale asks, the steel core the stiffness. The cores and tensions
      // are set with the lengths above. The upright's wound strings stand
      // 6 to 41 % under the Helsinki's stiffness; the concert grand's 14 to
      // 53 % under the Salamander's, a grand 0.7 m shorter.
      const double deep=(d.plain-i)/static_cast<double>(d.plain),top=plainLength(d.plain);
      k.length=top*math::Pow(d.bassLength/top,(d.plain-1-i)/(d.plain-1.));
      k.tension=1000+300*deep;
      k.density=k.tension/(4*k.length*k.length*k.hertz*k.hertz);
      core=d.woundCoreScale*(1.035+.52*deep)*1e-3;
      k.inharmonicity=pi*pi*pi*steelYoung*math::Pow(core,4)/(64*k.tension*k.length*k.length);
    }
    k.young=steelYoung*pi*core*core/4;
    k.impedance=math::Sqrt(k.tension*k.density);
    // The hammers are a mass on felt that stiffens as it is compressed,
    // F = K x^p, less what the felt's memory of its compression holds back
    // (the felt's hysteresis: A. Stulov, "Hysteretic model of the grand
    // piano hammer felt", JASA 97, 1995). The masses, 4.9, 2.97 and 2.2 g at C2, C4 and C7, and
    // the exponents and stiffnesses the fit starts from (2.3, 2.5 and 3.0;
    // 4.0e8, 4.5e9 and 1.0e12 N/m^p) are the set A. Chaigne and
    // A. Askenfelt give ("Numerical simulations of piano strings II",
    // JASA 95, 1994), quoted from memory. Theirs is the hammer one string
    // meets: three times 2.97 g is a middle hammer's weight, so each string
    // of a unison is struck by that much. A third of it left the Steinway
    // notes' fundamentals 10 to 20 dB under their second partials, the
    // contact being too short. The rest is fitted to the Steinway notes of
    // Tools/compare_model_notes.py, their first 0.3 s in third octaves from
    // the fundamental to 10 kHz and the levels of their four dynamic layers:
    // felt 0.3 as stiff at middle C, softer than their line towards the
    // treble and stiffer towards the bass, the exponent 0.05 higher and
    // falling a little down the bass, and, in the limit of a memory far
    // shorter than the contact, which the felt had until 2.28.0, a
    // hysteresis time of 65 microseconds at middle C, shorter up the scale,
    // where a longer one lets a soft blow's felt lie on the string and damp
    // it (the memory's own time is below). A fit to the
    // first twenty partials alone left the loud bass 15 to 25 dB short above
    // 2 kHz.
    // Stulov's own measured hammers, as published, left the soft layers'
    // upper partials 20 dB above the recordings'.
    // The felt stiffens faster than that fit's as it is compressed: the
    // exponent is `steeper` higher with the force at `kept` of compression
    // unchanged, fitted to the Salamander grand's sixteen layers under the
    // blow's speeds above (hammerSpeed). With the first fit's exponent its
    // soft layers were brighter than the recordings and its loud ones
    // duller; keeping the force at 0.4 mm instead left the soft bass with
    // more between its partials than the recordings hold.
    constexpr double eps=.44,steeper=1.0,kept=1e-3;
    const double fromMiddle=i-39;
    // Dense, heavily pressed treble hammers have lower compression exponent p
    // (~2.90-3.20 across C7-C8) extending smoothly through C8 on both grands and
    // upright (no G#7-C8 turn-off), preventing pp contact-time blowup (t_c/T)
    // and restoring natural C7-C8 H1/H2/H3 across pp..ff without glare.
    const double tenorFocus=d.upright?0.:(cosineRamp((i-9.)/6.)*mix(1.,0.,cosineRamp((i-30.)/8.)));
    const double c6a6=d.upright?0.:(cosineRamp((i-57.)/6.)*mix(1.,0.,cosineRamp((i-68.)/5.)));
    const double dampedC6=d.upright?0.:(cosineRamp((i-57.)/6.)*mix(1.,0.,cosineRamp((i-65.)/4.)));
    const double trebleExpDelta=d.upright
      ?(-.38*cosineRamp((i-46.)/18.)-.86*cosineRamp((i-63.)/24.))
      :(-.42*cosineRamp((i-46.)/18.)-.88*cosineRamp((i-63.)/24.));
    k.hammerExponent=throughThree(i,2.3,2.5,3.0)+.047-.0033*std::max(0.,-fromMiddle)+steeper+d.hammerExpDelta+trebleExpDelta-.16*tenorFocus;
    // Top-octave treble hammers lighten smoothly above C6 toward ~1.36 g/string
    // (~4.08 g total on concert grand, ~3.67 g on baby/upright) at C8, keeping
    // contact time t_c/T and peak capo force realistic through C8.
    const double topMassTaper=mix(1.,.70,cosineRamp((i-63.)/24.));
    k.hammerMass=d.hammerMass*1e-3*throughThree(i,4.9,2.97,2.2)*topMassTaper*(1.-.04*tenorFocus);
    // Anchor xMatch^(-trebleExpDelta) at 0.94 mm so reducing p in C5-C8 firms
    // small-compression treble contact without over-brightening C7-C8 pp/mf.
    const double xMatch=.94e-3;
    const double uprightBass=d.upright?clamp((12-i)/12.,0.,1.):0.;
    const double trebleStiff=d.upright?1.08:1.02;
    const double topStiffLift=d.upright
      ?(.24*cosineRamp((i-51.)/18.)+.18*cosineRamp((i-63.)/24.))
      :.20*cosineRamp((i-63.)/24.);
    k.hammerStiffness=d.hammerStiffness*(1.+.22*uprightBass)*.084*math::Exp(throughThree(i,math::Log(4.0e8),math::Log(4.5e9),math::Log(1.0e12))
      +2.302585*(fromMiddle>0?-.0075:.0065)*fromMiddle)*math::Pow(kept,-(steeper+d.hammerExpDelta))
      *math::Pow(10.,trebleStiff*clamp((i-51)/36.,0,1)+topStiffLift+.45*tenorFocus)*math::Pow(xMatch,-(trebleExpDelta-.16*tenorFocus));
    // The grand's felt remembers its compression for 90 microseconds at
    // middle C, less up the scale and tapering past C5 down to a 10 us floor
    // (cutting C6-C8 pp/mf 8-16 kHz glare while keeping velocity brightness
    // opening intact), and from C2 down what 2.28.0 gave it (0.42 ms at C2,
    // 0.57 ms at A0). The upright keeps 2.28.0's longer memory through C5
    // (where Helsinki scores best) and tapers smoothly above C5 toward a
    // ~16 us floor (14 us * hammerTauScale) in C7-C8 to eliminate the Stulov
    // unloading-corner 8-16 kHz glare and restore velocity timbral opening.
    const double belowMiddle=std::max(fromMiddle,-24.);
    // Upper-mid relaxation hump around C#5 softens 2-8 kHz attack glare while preserving attack bite and tapering out past C5 toward the treble floor.
    // (The grand's: the upright's own memory below has no such hump.)
    const double dMidWarm=(i-50.)/10.;
    const double midWarm=1.+.22*math::Exp(-.5*dMidWarm*dMidWarm)*clamp((62.-i)/12.,0.,1.);
    const double aboveC5=std::max(0.,i-51.);
    const double uprightBassTau=d.upright?1.-.03*clamp((12-i)/12.,0.,1.):1.;
    const double uprightTau=fromMiddle>0
      ?std::max(14e-6,2.6e-4*math::Exp(-.045*std::min(fromMiddle,12.)-.115*aboveC5))
      :2.6e-4*math::Exp(-.020*fromMiddle);
    k.hammerTau=d.hammerTauScale*uprightBassTau*(1.-.62*tenorFocus)*(d.upright?uprightTau
      :fromMiddle>0?std::max(10e-6,.90e-4*midWarm*math::Exp(-.043*std::min(fromMiddle,12.)-.075*aboveC5))
      :.90e-4*midWarm*math::Exp(-.064*belowMiddle-.020*(fromMiddle-belowMiddle)));
    k.hammerEps=eps;
    // The compression at which the felt begins to stiffen onto its wooden
    // core: thinner felt up the scale, so sooner. 2.28.0's, which the
    // upright and the practice felt keep, is 0.68 mm at middle C and 0.75 mm
    // at C7, which a loud blow passes (0.8 to 0.9 mm). The grand's is 0.96 mm
    // at middle C and 0.88 mm at C7, and 1.24 mm at C2.
    k.feltCore=throughThree(i,1.45e-3,.68e-3,.75e-3);
    k.hammerCore=(d.upright?k.feltCore:throughThree(i,1.24e-3,.96e-3,.88e-3))*(1.-.15*tenorFocus);
    k.strike=clamp(throughThree(i,d.strike,d.strike,.0625)*(1.-.06*tenorFocus),.05,.125);
    // Gentle high-velocity flare across the compass, tapering out in the top octave.
    k.topRise=topRise*mix(d.upright?.70:.82,1.,cosineRamp(i/39.))*mix(1.,0.,cosineRamp((i-63.)/20.));
    // The string's own losses, without the bridge's: the fundamental's,
    // slow at the bottom and faster up the keyboard; what each kHz above the
    // fundamental adds, hardly anything in the long bass strings; and a
    // term with the square of frequency, which only the top partials feel.
    // The first two were fitted, with the bridge as it was to 2.9.0, to how
    // twelve grand notes die away over six seconds, whole and at their
    // fundamental (Tools/compare_model_notes.py).
    // The top strings lose ~0.65/s more by C8 (faded in from E6), keeping
    // C7-C8 early/late decay matched to Salamander instead of over-damping.
    const double trebleCurve=clamp((i-64)/23.,0,1);
    const double uprightMid=d.upright?clamp((i-26)/10.,0.,1.)*clamp((62-i)/10.,0.,1.):0.;
    const double undampedTrebleLoss=d.upright?0.:.30*cosineRamp((i-67.)/3.)*mix(1.,0.,cosineRamp((i-79.)/6.));
    k.loss1=d.stringLossScale*(1.+.06*uprightMid+.02*tenorFocus)*(.12*math::Exp(.013*i)+1.22*math::Pow(trebleCurve,1.45)+undampedTrebleLoss);
    k.loss2=d.stringLossScale*.72*(1.+.06*uprightMid)*(.08+.42*clamp((i-12)/40.,0,1));
    // The grands' strings from C5 to F#6 lose more with the square of
    // frequency, 3.3 times at F#6 and nothing more from A#6: without it
    // F#6's second partial stands 4 to 7 dB over the Salamander's (-12.4 dB
    // under its fundamental at the fifteenth layer against -16.9 recorded).
    // Held on through E7, as it was on the way to 3.1.0, it took A6's and
    // C7's second partials 10 and 15 dB under the recorded ones.
    k.loss3=1.2e-9*(d.upright?1.:mix(1.,3.50,cosineRamp((i-54.)/18.))*mix(1.,1./3.50,cosineRamp((i-69.)/4.)));
    k.acrossLossScale=1.-.40*dampedC6;
    // The top keys have no dampers: theirs is what Mute's felt takes.
    k.damper=mix(22,150,std::min(1.,i/static_cast<double>(d.undamped)));
    for(int m=0;m<maxK;++m)k.damperFelt[m]=damperFelt(d,i,k.length,m+1);
    // Treble plain strings sit on bridge points 0..11; wound strings sit on the
    // cantilevered bass bridge points 12..15.
    if(!k.wound)k.bridge=(87-i)/std::max(1.,87.-d.plain)*(ribbed::kTreblePoints-1);
    else k.bridge=ribbed::kTreblePoints+(d.plain-1-i)/std::max(1.,d.plain-1.)*(ribbed::kBassPoints-1);
    Rng r=seeded(body,i,1);
    for(int j=0;j<3;++j){
      k.detune[j]=static_cast<float>(r.normal());
      // Draw magnitude before sign, so the same seed builds the same string
      // with compilers that evaluate multiplication operands in either order.
      const float polarisation=static_cast<float>(.6+.8*r.uniform());
      k.polarisation[j]=polarisation*(r.uniform()<.5?-1.f:1.f);
      // A hammer's face is not level across its unison, so its strings take
      // unequal shares of the blow: up to a tenth either way. An estimate,
      // not a measurement (the owner asked for it built, 2026-11-14); it was
      // a twenty-fifth through 2.13.1.
      k.share[j]=static_cast<float>(1+.1*r.symmetric());
      // A string also moves sideways, along the soundboard, which the
      // bridge hardly follows: that motion takes a share of the blow, loses
      // little to the board and is the aftersound left once the first, loud
      // decay is over (Weinreich, JASA 62, 1977). Set against how the
      // fundamentals of three reference grands fall in their first 2.7 s,
      // key by key (a commercial modelled piano's American, German and
      // Japanese grands at velocity 80, the owner's renders), on a softer
      // board than this one, and kept on this board, where 2.9.0's sideways
      // motion put the Salamander's notes further off on four layers. From
      // A0 to B6, octave by octave over 0.03 to 2.7 s, the model's
      // fundamentals stand 3.9 dB from the median of the three on average
      // (2.9.0: 4.1). The top octave does not: its fundamentals hold up 14 dB
      // more than theirs.
      // Preserve grand treble Weinreich two-stage bell knee (richer horizontal aftersound drive + lighter bridge coupling).
      const double topEnd=clamp((i-51)/36.,0,1);
      k.across[j]=static_cast<float>((d.upright?mix(.30,.48,topEnd)+.14*r.uniform():mix(.30,.25,topEnd)+.08*r.uniform())*(1.-.18*dampedC6));
      const double acrossDrive=d.acrossScale*(d.upright?mix(.46,.16,topEnd):mix(.46,.42,topEnd))*(1.+.65*dampedC6+1.25*c6a6)*(.75+.25*r.uniform());
      const double signDraw=r.uniform()<.5?-1.:1.;
      k.acrossDrive[j]=static_cast<float>(acrossDrive*signDraw);
    }
    // Soft-cap extreme random unison detuning outliers above a natural knee
    // (preventing 3.5-5 sigma spikes that cause 20-30 dB mid-decay rebounds
    // while leaving normal draws untouched) and break exact symmetric (-a,0,+a)
    // 3-string total-cancellation nulls. Keep net horizontal excitation
    // non-inverting (sum >= 0) relative to vertical bridge drive so that no
    // key's two motions cancel at the bridge, which moves its pitch and
    // hollows its tone. Wound keys and keys from C5 up have kept to it since
    // 3.0.6; every key has since 3.5.0: plain keys between with all three
    // strings drawn against stood out of the scale (Concert C#4; Parlor B2
    // and E3, up to an octave duller and 5 cents off their neighbours).
    if(k.strings==1){
      if(k.acrossDrive[0]<0.f)k.acrossDrive[0]=-k.acrossDrive[0];
      k.detune[0]=k.detune[1]=k.detune[2]=0.f;
    }else if(k.strings==2){
      if(k.acrossDrive[0]+k.acrossDrive[1]<0.f){
        k.acrossDrive[0]=-k.acrossDrive[0];
        k.acrossDrive[1]=-k.acrossDrive[1];
      }
      double d0=k.detune[0],d1=k.detune[1];
      const double mean=.5*(d0+d1);
      d0-=mean;d1-=mean;
      const double span=std::abs(d1-d0);
      if(span>1.20){
        const double capped=1.20+.45*math::Tanh((span-1.20)/.45);
        const double scale=capped/span;
        d0*=scale;d1*=scale;
      }
      k.detune[0]=static_cast<float>(d0);
      k.detune[1]=static_cast<float>(d1);
      k.detune[2]=0.f;
    }else{
      double d[3]{k.detune[0],k.detune[1],k.detune[2]};
      const double mean=(d[0]+d[1]+d[2])/3.;
      for(int j=0;j<3;++j)d[j]-=mean;
      int lo=0,hi=0;
      for(int j=1;j<3;++j){if(d[j]<d[lo])lo=j;if(d[j]>d[hi])hi=j;}
      const int mid=3-lo-hi;
      const double span=d[hi]-d[lo];
      if(span>2.35){
        const double capped=2.35+.50*math::Tanh((span-2.35)/.50);
        const double scale=capped/span;
        for(int j=0;j<3;++j)d[j]*=scale;
      }
      const double half=.5*(d[hi]-d[lo]),center=.5*(d[hi]+d[lo]);
      if(half>.25&&std::abs(d[mid]-center)<.20*half){
        const double dir=(d[mid]>=center)?1.:-1.;
        d[mid]=center+dir*.20*half;
        const double m2=(d[0]+d[1]+d[2])/3.;
        for(int j=0;j<3;++j)d[j]-=m2;
      }
      for(int j=0;j<3;++j)k.detune[j]=static_cast<float>(d[j]);
      if(k.acrossDrive[0]+k.acrossDrive[1]+k.acrossDrive[2]<0.f)
        for(int j=0;j<3;++j)k.acrossDrive[j]=-k.acrossDrive[j];
    }
    // The length behind the bridge, regulated tightly near the octave and the twelfth.
    k.duplexRatio[0]=static_cast<float>(2*(1+.0025*r.symmetric()));
    k.duplexRatio[1]=static_cast<float>(3*(1+.0025*r.symmetric()));
    int count=0;
    for(int n=1;n<=maxK;++n){
      const double ratio=n*math::Sqrt(1+k.inharmonicity*n*n);
      if(k.hertz*ratio>19500)break;
      // A plain string strays a little from the ideal stiff string, the
      // same for its unison; a wound one strays on its own, below.
      const double shared=r.symmetric();
      k.ratio[count]=static_cast<float>(ratio*(1+(k.wound?0:2e-4)*shared*std::min(1.,n/8.)));
      // The felt meets the string over a width, not at a point: a force
      // spread evenly over it drives mode n by sin(a)/a less, a = n pi
      // width / (2 L). The width, 8 mm at A0 to 3 mm at C8, is an estimate
      // from the hammers' size, not a measurement (the owner asked for it
      // built, 2026-11-14). It takes under 1 dB from any partial below
      // 10 kHz.
      const double felt=n*pi*feltWidth(i)/(2*k.length);
      k.shape[count]=static_cast<float>(math::Sin(n*pi*k.strike)*math::Sin(felt)/felt);
      ++count;
    }
    k.partials=count;
    // A wound string's winding is not even along its length, so each
    // string's partials stray from the ideal stiff string's n sqrt(1 + B n^2)
    // its own way: 3.2 cents on monochord wound strings (expected to read about
    // 2.8 cents under Tools/measure_partial_stray.py at 2.11.0's 0.87x ratio,
    // not yet measured; Salamander reads about 3 cents on A0 to D#1) and
    // 1.5 cents on wound pairs (2.11.0's renders read 1.31 cents; Salamander
    // reads 1.0 to 1.9 cents on F#1 to D#2 and 1.54 cents median over A0 to
    // B2; Docs/decisions.md, 2026-11-12), from the second partial up.
    // Shared by a unison's strings, as through 2.10.0, a stray left them one
    // ratio apart at every partial, each partial beat at a rate in proportion
    // to its frequency, and a held bass chord swept like a flanger.
    // A plain string strays less, 0.45 cents, and only as far as Detune
    // leaves its unison out of tune (tune), so a unison tuned pure stays
    // pure; above C5 it fades and is gone by C6, where it put the treble's
    // decay 0.5 dB/s further from the recordings. Set against the
    // Salamander's partials from C3 to B4, which stand 0.59 cents from the
    // stiff string's (the concert grand's 0.27 without this, 0.63 with).
    const double plainStray=.45*(1-clamp((i-51)/12.,0,1));
    const double baseWoundStray=k.strings==1?3.2:1.5;
    const double keyStray=k.wound?mix(plainStray,baseWoundStray,cosineRamp((d.plain-i)/4.)):plainStray;
    for(int j=0;j<3;++j){Rng q=seeded(body,i,57+j);
      k.stray[j][0]=1;
      for(int n=2;n<=maxKv;++n)k.stray[j][n-1]=static_cast<float>(math::Pow(2.,keyStray*q.normal()/1200));}
    // Nor does a wound string sit the same on its bridge pins along the
    // bridge as down into it: each partial's two polarisations stand a hair
    // apart, 0.5 cents for one deviation, and beat. With one split for all
    // of a string's partials (tune) the concert grand's partials from A0 to
    // A2 died as straight lines, within 0.1 dB of a smooth fall from 0.3 to
    // 5 s where the Salamander's swing 0.7 to 2 dB about theirs
    // (partials 3 to 40, layer 13); with this 0.9 to 1.8, and with 0.8 and
    // 1.5 cents, under a bridge that took more, up to 3.6 and 4.0.
    for(int j=0;j<3;++j){Rng q=seeded(body,i,91+j);
      for(int n=0;n<maxKh;++n)k.polar[j][n]=static_cast<float>(k.wound?math::Pow(2.,.5*q.normal()/1200):1.);}
  }
  // The tuner's stretch: A4 at pitch, the octave under it and every octave
  // above tuned 4:2 (the upper note's second partial on the lower's fourth),
  // each on the strings' own partials (O. L. Railsback, "Scale temperament as
  // applied to piano tuning", JASA 9, 1938). Down a grand's bass the octave
  // is heard on higher partials, as its tuner hears it: 6:3 at C3 and 8:4
  // from D#2 down (A2 and A1 through 2.27.0; 2.28.0 shortened the ladder to
  // nine keys a step, which moves no key more than 1.2 cents), passing from
  // one to the next key by key. The baby grand stops at 6:3
  // (Design::bassOctave). On the Salamander
  // grand's own stiffness, 8:4 leaves its stretch from A0 to A2 within 1.4
  // cents rms and this ladder within 2.2, where 6:3 throughout, as through
  // 2.12.0, stood 3.6 cents sharp of it (7.6 at A0) and stepped a cent at
  // every A, G#3 being tuned 6:3 beside an A3 tuned 4:2; its octave A0-A1
  // stands 4 cents wide at 8:4 and 4 narrow at 10:5.
  // The upright's bass is tuned 4:2 throughout (Design::bassOctave). The Helsinki
  // upright, whose bass strings are three times as stiff as that grand's, reads
  // so: 4:2 leaves its stretch from C1 to A2 within 2.4 cents rms, 6:3
  // within 9.1 and the grands' ladder, which 2.13.0 gave every piano, 14.9
  // flat of it (30 at C1); its octave C1-C2 stands 0.8 cents narrow at 4:2
  // and 18 at 8:4. No small grand is among the recordings: the baby grand,
  // whose bass strings are as stiff as the upright's here, keeps the
  // grands' ladder until one is heard (README, Known gaps).
  // (Tools/measure_tuner_octaves.py, with --model upright.)
  // A pitch here is the ideal string's, which its stiffness raises to its
  // first partial: that partial is what is tuned.
  double pitch[keyCount];
  const auto partial=[&](int key,int n){return n*math::Sqrt(1+t.keys[key].inharmonicity*n*n);};
  const auto octaveUnder=[&](int key,int n){return pitch[key+12]*partial(key+12,n/2)/partial(key,n);};
  pitch[48]=440/partial(48,1);
  pitch[36]=pitch[48]*partial(48,2)/partial(36,4);
  for(int i=37;i<48;++i)pitch[i]=pitch[36]*math::Pow(pitch[48]/pitch[36],(i-36)/12.);
  // Above A5/C6, tuners blend smoothly from 4:2 toward 2:1 octaves as the 4th
  // partial rises above the pitch-fusion ceiling (stronger on Upright to match
  // Helsinki +14..+20c at C7-G7; moderate on Grands to land C7/F#7/A7/C8 near
  // +16/+27/+36/+44c matching Salamander & Piano V3 instead of +54..+58c).
  for(int i=49;i<keyCount;++i){
    const double p42=pitch[i-12]*partial(i-12,4)/partial(i,2);
    const double p21=pitch[i-12]*partial(i-12,2)/partial(i,1);
    const double w21=d.upright?.90*cosineRamp((i-59.)/18.):.42*cosineRamp((i-60.)/20.);
    pitch[i]=p42*math::Pow(p21/p42,w21);
  }
  // Collect distinct scale-transition breaks (plain/wound, string-count changes,
  // and the octave-below echo of the plain/wound stiffness jump) so the tuner
  // smooths each step inside the downward octave chain before lower octaves
  // read pitch[lo..hi]. Including monochords is harmless when B is continuous
  // there and protects any future design where monochord winding changes B.
  // Window width (breakHalf = 3) is an estimate pending measurement with
  // Tools/measure_tuner_octaves.py.
  const int rawBreaks[4]{t.design.plain,t.design.plain>=12?t.design.plain-12:0,t.design.trichords,t.design.monochords};
  int breaks[4]{},breakCount=0;
  for(int raw:rawBreaks){
    if(raw<=0||raw>35)continue;
    bool seen=false;
    for(int c=0;c<breakCount;++c)if(breaks[c]==raw)seen=true;
    if(!seen)breaks[breakCount++]=raw;
  }
  constexpr int smoothHalf=3;
  constexpr int smoothPasses=3;
  for(int i=35;i>=0;--i){
    const double steps=std::min((t.design.bassOctave-4)/2.,(36-i)/9.); // octave types past 4:2
    const int lower=4+2*static_cast<int>(steps);
    pitch[i]=steps>=2?octaveUnder(i,8):octaveUnder(i,lower)*math::Pow(octaveUnder(i,lower+2)/octaveUnder(i,lower),steps-math::Floor(steps));
    for(int bIdx=0;bIdx<breakCount;++bIdx){
      const int b=breaks[bIdx];
      const int lo=std::max(0,b-smoothHalf),hi=std::min(35,b+smoothHalf-1);
      if(i!=std::max(0,lo-1)||lo>hi)continue;
      const int left=std::max(0,lo-1),right=std::min(keyCount-1,hi+1);
      double s[keyCount]{};
      for(int k=left;k<=right;++k)s[k]=1200*math::Log2(pitch[k]*partial(k,1)/t.keys[k].hertz);
      for(int pass=0;pass<smoothPasses;++pass){
        double next[keyCount]{};
        for(int k=lo;k<=hi;++k)next[k]=.25*s[std::max(left,k-1)]+.5*s[k]+.25*s[std::min(right,k+1)];
        for(int k=lo;k<=hi;++k)s[k]=next[k];
      }
      for(int k=lo;k<=hi;++k)pitch[k]=t.keys[k].hertz*math::Pow(2.,s[k]/1200.)/partial(k,1);
    }
  }
  for(int i=0;i<keyCount;++i)t.keys[i].stretchCents=1200*math::Log2(pitch[i]*partial(i,1)/t.keys[i].hertz);
}

// --- the soundboard --------------------------------------------------------
double shade(double amount,double hertz) noexcept {
  return 1-amount+.7*amount/math::Sqrt(1+hertz*hertz/(500.*500.));
}
// A mode with reasonable L/R levels can still cancel a delayed arrival.
// Check the *sum* heard by the close pair at the strings' fundamentals.
// Only the uncertain scattered pressure is adjusted. The bridge admittance,
// strings, direct rays and other microphones retain their own designs.
// Reference geometry is the open lid at 48 kHz, as in KeyraLevels.
// See Docs/validation/keyboard-2026-12-12.md for assumptions and limits.
void calibrateClosePair(Tables& t) noexcept {
  using math::Complex;
  constexpr double rate=48000.;
  const auto& spec=t.mic[micClose];
  auto& scatter=t.diffuse[micClose];
  // Use the existing modal phase limit and allow the single-mode 1.68
  // level tolerance on each side of the combined field (about 9 dB).
  constexpr double maxApart=130.*pi/180.,maxRatio=1.68*1.68;
  const auto hp0=filters::Design(Shape::HighPass,t.crossover,.5412,0.,rate);
  const auto hp1=filters::Design(Shape::HighPass,t.crossover,1.3066,0.,rate);
  const auto lp=filters::Design(Shape::LowPass,8000.,.54,0.,rate);
  const auto bhp=filters::Design(Shape::HighPass,t.besideLow,.7071067811865476,0.,rate);
  const double pole=math::Exp(-2*pi*t.besideHigh/rate);
  // A mode can meet neighbouring strings. Recheck them once after the
  // first projection. This runs when building the board, never on a strike.
  for(int pass=0;pass<2;++pass)for(int i=0;i<keyCount;++i){
    const auto& key=t.keys[i];
    const double hz=key.hertz*math::Pow(2.,key.stretchCents/1200.);
    if(hz<400.||hz>t.crossover)continue;
    int at=0;float fraction=0;
    bridgeSegment(key,at,fraction);
    fraction=trebleBridgeMix(i,fraction);
    const double w=2*pi*hz;
    const Complex z=math::Polar(1.,-w/rate),one(1.,0.);
    const auto response=[&](const Biquad& f){
      return (Complex(f.b0,0.)+z*(Complex(f.b1,0.)+z*f.b2))/(one+z*(Complex(f.a1,0.)+z*f.a2));
    };
    // Same crossover, adjacent radiation and rounded delays as boardPressure.
    const auto high=response(hp0)*response(hp1)*response(lp);
    const auto beside=response(bhp)*(t.besideGain*(1.-pole))/(one-z*pole);
    Complex h[2]{},row[2][maxModes];
    const auto tap=[&](HfTap a){
      return math::Polar(a.gain,-w*math::Round(a.seconds*rate)/rate);
    };
    for(int ch=0;ch<2;++ch)for(int p=at;p<=at+1;++p){
      const auto main=tap(t.hfDirect[micClose][ch][p])+tap(t.hfFloor[micClose][ch][p])*spec.floor+
         tap(t.hfLid[lidStops-1][micClose][ch][p])*(spec.lid*micHfLidScale(t.design.upright,micClose,p));
      Complex side{};
      for(const auto& ray:t.hfDiffuse[micClose][ch][p])side+=tap(ray)*.45;
      h[ch]+=((high+beside)*main+beside*side)*(p==at?1.-fraction:fraction);
    }
    double aa=0,ab=0,bb=0,weight[maxModes];
    for(int k=0;k<t.modes;++k){
      // Resolve the two components of a damped modal rotation driven
      // at this bridge position. Use the board's nominal modal losses.
      const double omega=2*pi*t.modeHertz[k],s=.5*omega*t.modeLoss[k];
      const double force=mix(t.modeIn[at][k],t.modeIn[at+1][k],fraction);
      const Complex delay=z*math::Exp(-s/rate);
      const Complex a=one-delay*math::Cos(omega/rate),b=delay*math::Sin(omega/rate);
      const Complex g=Complex(force/rate,0.)/(a*a+b*b);
      row[0][k]=g*a;row[1][k]=g*b;
      // Minimise fractional changes to scattering, weighted by how much
      // this mode contributes. A remote or inaudible mode gets little say.
      double power=0;
      for(int ch=0;ch<2;++ch)power+=.5*math::Norm(Complex(scatter[ch][0][k],scatter[ch][1][k]));
      weight[k]=power*power*(math::Norm(row[0][k])+math::Norm(row[1][k]));
      for(int part=0;part<2;++part){
        const auto x=row[part][k];
        aa+=weight[k]*x.Real()*x.Real();
        ab+=weight[k]*x.Real()*x.Imag();
        bb+=weight[k]*x.Imag()*x.Imag();
        for(int ch=0;ch<2;++ch)
          h[ch]+=x*(t.direct[micClose][ch][part][k]+spec.floor*t.floor[micClose][ch][part][k]+
                    spec.lid*t.lid[lidStops-1][micClose][ch][part][k]+scatter[ch][part][k]);
      }
    }
    const double l=math::Abs(h[0]),r=math::Abs(h[1]),det=aa*bb-ab*ab;
    if(!(l>0.&&r>0.&&det>1.e-12*aa*bb))continue;
    const double phase=math::Arg(h[1]*math::Conj(h[0]));
    const double turn=.5*(clamp(phase,-maxApart,maxApart)-phase);
    const double ratio=clamp(r/l,1./maxRatio,maxRatio);
    if(turn==0.&&ratio==r/l)continue;
    // Keep total L/R power and mean phase at this frequency. Solve the
    // two real constraints (in-phase and quadrature) by weighted projection.
    const double mag=math::Sqrt((l*l+r*r)/(1.+ratio*ratio));
    for(int ch=0;ch<2;++ch){
      const Complex error=h[ch]*(math::Polar(ch?ratio*mag/r:mag/l,ch?turn:-turn)-one);
      const double a=(bb*error.Real()-ab*error.Imag())/det,b=(aa*error.Imag()-ab*error.Real())/det;
      for(int part=0;part<2;++part)for(int k=0;k<t.modes;++k){
        const auto x=row[part][k];
        scatter[ch][part][k]+=static_cast<float>(weight[k]*(a*x.Real()+b*x.Imag()));
      }
    }
  }
}
// Lift deep single-key cancellation nulls smoothly onto each microphone's own
// curve across [400 Hz, 1.04*crossover] using a local mode window
// (fk >= 350 Hz and fk in [0.75*hz, 1.35*hz]) and zero inter-mic phase rotation
// (turn = 0), touching only keys deeper than the floor:
//   - micClose: -10.5 dB extreme-null-only floor [estimate] leaves healthy Close
//     keys (including Concert Grand, worst dip -5.3 dB) bit-identical to
//     ClosePickup.h + calibrateClosePair while lifting Studio C5/G5/A#6 & Baby G#6;
//   - auxiliary mics (XY, Live, Distant, Tube): -4.5 dB floor [estimate],
//     2.15 stereo balance cap (~6.6 dB) and 0.55 direct-scatter floor [estimate].
void calibrateMicNulls(Tables& t) noexcept {
  using math::Complex;
  constexpr double rate=48000.;
  const auto hp0=filters::Design(Shape::HighPass,t.crossover,.5412,0.,rate);
  const auto hp1=filters::Design(Shape::HighPass,t.crossover,1.3066,0.,rate);
  const auto lp=filters::Design(Shape::LowPass,8000.,.54,0.,rate);
  const auto bhp=filters::Design(Shape::HighPass,t.besideLow,.7071067811865476,0.,rate);
  const double pole=math::Exp(-2*pi*t.besideHigh/rate);
  double omegaTab[maxModes],sTab[maxModes],cosTab[maxModes],sinTab[maxModes],expTab[maxModes];
  for(int k=0;k<t.modes;++k){
    const double omega=2*pi*t.modeHertz[k],s=.5*omega*t.modeLoss[k];
    omegaTab[k]=omega;sTab[k]=s;
    cosTab[k]=math::Cos(omega/rate);sinTab[k]=math::Sin(omega/rate);
    expTab[k]=math::Exp(-s/rate);
  }
  for(int mic=micClose;mic<micCount;++mic){
    const auto& spec=t.mic[mic];
    auto& scatter=t.diffuse[mic];
    const bool isMono=(mic==micTube);
    const double maxRatio=isMono?1.:2.15;
    double maxScatterMag[maxModes]{};
    for(int k=0;k<t.modes;++k){
      double pSc=0.,pDir=0.;
      for(int ch=0;ch<(isMono?1:2);++ch){
        pSc+=static_cast<double>(scatter[ch][0][k])*scatter[ch][0][k]+static_cast<double>(scatter[ch][1][k])*scatter[ch][1][k];
        const double d0=t.direct[mic][ch][0][k]+spec.floor*t.floor[mic][ch][0][k]+spec.lid*t.lid[lidStops-1][mic][ch][0][k];
        const double d1=t.direct[mic][ch][1][k]+spec.floor*t.floor[mic][ch][1][k]+spec.lid*t.lid[lidStops-1][mic][ch][1][k];
        pDir+=d0*d0+d1*d1;
      }
      const double denom=isMono?1.:2.;
      maxScatterMag[k]=2.5*std::max(math::Sqrt(pSc/denom),.55*math::Sqrt(pDir/denom));
    }
    double baseWeight[maxModes]{};
    for(int k=0;k<t.modes;++k)baseWeight[k]=maxScatterMag[k]*maxScatterMag[k];
    const auto keyTransfer=[&](int i,Complex& h0Out,Complex& h1Out,Complex* row0,Complex* row1){
      const auto& key=t.keys[i];
      const double hz=key.hertz*math::Pow(2.,key.stretchCents/1200.);
      int at=0;float fraction=0;
      bridgeSegment(key,at,fraction);
      fraction=trebleBridgeMix(i,fraction);
      const double w=2*pi*hz;
      const Complex z=math::Polar(1.,-w/rate),one(1.,0.);
      const auto response=[&](const Biquad& f){
        return (Complex(f.b0,0.)+z*(Complex(f.b1,0.)+z*f.b2))/(one+z*(Complex(f.a1,0.)+z*f.a2));
      };
      const auto high=response(hp0)*response(hp1)*response(lp);
      const auto beside=response(bhp)*(t.besideGain*(1.-pole))/(one-z*pole);
      const auto tap=[&](HfTap a){return math::Polar(a.gain,-w*math::Round(a.seconds*rate)/rate);};
      Complex h[2]{};
      for(int ch=0;ch<(isMono?1:2);++ch)for(int p=at;p<=at+1;++p){
        const auto main=tap(t.hfDirect[mic][ch][p])+tap(t.hfFloor[mic][ch][p])*spec.floor+
           tap(t.hfLid[lidStops-1][mic][ch][p])*(spec.lid*micHfLidScale(t.design.upright,mic,p));
        Complex side{};
        for(const auto& ray:t.hfDiffuse[mic][ch][p])side+=tap(ray)*.45;
        h[ch]+=((high+beside)*main+beside*side)*(p==at?1.-fraction:fraction);
      }
      for(int k=0;k<t.modes;++k){
        const double force=mix(t.modeIn[at][k],t.modeIn[at+1][k],fraction);
        const Complex delay=z*expTab[k];
        const Complex a=one-delay*cosTab[k],b=delay*sinTab[k];
        const Complex g=Complex(force/rate,0.)/(a*a+b*b);
        const Complex r0=g*a,r1=g*b;
        if(row0)row0[k]=r0;
        if(row1)row1[k]=r1;
        for(int ch=0;ch<(isMono?1:2);++ch)
          h[ch]+=r0*(t.direct[mic][ch][0][k]+spec.floor*t.floor[mic][ch][0][k]+spec.lid*t.lid[lidStops-1][mic][ch][0][k]+scatter[ch][0][k])
                +r1*(t.direct[mic][ch][1][k]+spec.floor*t.floor[mic][ch][1][k]+spec.lid*t.lid[lidStops-1][mic][ch][1][k]+scatter[ch][1][k]);
      }
      if(isMono)h[1]=h[0];
      h0Out=h[0];h1Out=h[1];
    };
    double levelDb[keyCount]{},refDb[keyCount]{};
    for(int i=0;i<keyCount;++i){
      Complex h0,h1;
      keyTransfer(i,h0,h1,nullptr,nullptr);
      levelDb[i]=10.*math::Log10(std::max(math::Norm(h0)+math::Norm(h1),1e-30));
    }
    evenScale(levelDb,refDb);
    for(int pass=0;pass<4;++pass){
      constexpr double stepGain=.55;
      for(int i=0;i<keyCount;++i){
        const auto& key=t.keys[i];
        const double hz=key.hertz*math::Pow(2.,key.stretchCents/1200.);
        if(hz<400.||hz>1.04*t.crossover)continue;
        Complex h[2]{},row[2][maxModes];
        keyTransfer(i,h[0],h[1],row[0],row[1]);
        double aa=0,ab=0,bb=0,weight[maxModes];
        for(int k=0;k<t.modes;++k){
          const double fk=t.modeHertz[k];
          if(fk<350.||fk<.75*hz||fk>1.35*hz){weight[k]=0.;continue;}
          weight[k]=baseWeight[k]*(math::Norm(row[0][k])+math::Norm(row[1][k]));
          for(int part=0;part<2;++part){
            const auto x=row[part][k];
            aa+=weight[k]*x.Real()*x.Real();
            ab+=weight[k]*x.Real()*x.Imag();
            bb+=weight[k]*x.Imag()*x.Imag();
          }
        }
        const double reg=1.e-5*(aa+bb);
        const double aaR=aa+reg,bbR=bb+reg,det=aaR*bbR-ab*ab;
        if(!(aaR>0.&&bbR>0.&&det>1.e-12*aaR*bbR))continue;
        const double l=math::Abs(h[0]),r=math::Abs(h[1]);
        const double curTot=l*l+r*r;
        if(!(curTot>1e-24))continue;
        const double nullFloorDb=(mic==micClose)?10.5:4.5;
        const double minTot=math::Pow(10.,(refDb[i]-nullFloorDb)/10.);
        if(curTot>=minTot)continue;
        const double tgtTot=minTot;
        const double rawRatio=isMono?1.:((mic==micClose)?(l>1e-15?r/l:1.):clamp(l>1e-15?r/l:maxRatio,1./maxRatio,maxRatio));
        const double magL=math::Sqrt(tgtTot/(1.+rawRatio*rawRatio)),magR=rawRatio*magL;
        const Complex one(1.,0.);
        const Complex uL=l>1e-15?h[0]/l:(r>1e-15?h[1]/r:one);
        const Complex uR=r>1e-15?h[1]/r:(l>1e-15?h[0]/l:one);
        const Complex target[2]{uL*magL,uR*magR};
        const int chEnd=isMono?1:2;
        for(int ch=0;ch<chEnd;++ch){
          const Complex error=(target[ch]-h[ch])*stepGain;
          const double a=(bbR*error.Real()-ab*error.Imag())/det,b=(aaR*error.Imag()-ab*error.Real())/det;
          for(int part=0;part<2;++part)for(int k=0;k<t.modes;++k){
            const auto x=row[part][k];
            scatter[ch][part][k]+=static_cast<float>(weight[k]*(a*x.Real()+b*x.Imag()));
          }
          for(int k=0;k<t.modes;++k){
            const double mag=math::Hypot(scatter[ch][0][k],scatter[ch][1][k]);
            if(mag>maxScatterMag[k]&&mag>0.){
              const float sc=static_cast<float>(maxScatterMag[k]/mag);
              scatter[ch][0][k]*=sc;scatter[ch][1][k]*=sc;
            }
          }
        }
        if(isMono)for(int part=0;part<2;++part)for(int k=0;k<t.modes;++k)scatter[1][part][k]=scatter[0][part][k];
      }
    }
  }
}


// Where the bass bridge's low fill ends (designBoard sizes it, renderChunk
// filters it).
constexpr double lfFillTopHertz=122.;
void designBoard(Tables& t,int body){
  const Design& d=t.design;
  const ribbed::BoardData& rb=ribbed::board(body);
  t.modes=rb.modes;
  t.crossover=rb.crossover;
  t.infinite=rb.infinite;
  for(int p=0;p<points;++p){
    t.bridgeX[p]=rb.bridgeX[p];
    t.bridgeY[p]=rb.bridgeY[p];
    if(p<ribbed::kTreblePoints){
      const double u=2.*p/(ribbed::kTreblePoints-1.);
      if(u<=1.){
        t.hfZoneWeight[p][0]=static_cast<float>(math::Cos(.5*pi*u));
        t.hfZoneWeight[p][1]=static_cast<float>(math::Sin(.5*pi*u));
        t.hfZoneWeight[p][2]=t.hfZoneWeight[p][3]=0.f;
      }else{
        t.hfZoneWeight[p][0]=0.f;
        t.hfZoneWeight[p][1]=static_cast<float>(math::Cos(.5*pi*(u-1.)));
        t.hfZoneWeight[p][2]=static_cast<float>(math::Sin(.5*pi*(u-1.)));
        t.hfZoneWeight[p][3]=0.f;
      }
    }else{
      t.hfZoneWeight[p][0]=t.hfZoneWeight[p][1]=t.hfZoneWeight[p][2]=0.f;
      t.hfZoneWeight[p][3]=1.f;
    }
  }
  double wm[maxModes],wm2[maxModes],sm[maxModes],twoSm[maxModes];
  double modeInT[maxModes][points]{};
  for(int k=0;k<t.modes;++k){
    t.modeHertz[k]=rb.hertz[k];
    t.modeLoss[k]=rb.loss[k];
    t.modeHeave[k]=rb.modeHeave[k];
    const double w=2*pi*t.modeHertz[k],s=pi*t.modeHertz[k]*t.modeLoss[k];
    wm[k]=w;wm2[k]=w*w;sm[k]=s;twoSm[k]=2.*s;
    for(int p=0;p<points;++p){
      t.modeIn[p][k]=rb.modeIn[p][k];
      modeInT[k][p]=static_cast<double>(rb.modeIn[p][k]);
      t.modeEdge[p][k]=rb.modeEdge[p][k];
    }
    for(int mic=0;mic<micCount;++mic)for(int ch=0;ch<2;++ch)for(int part=0;part<2;++part){
      t.direct[mic][ch][part][k]=rb.direct[mic][ch][part][k];
      t.floor[mic][ch][part][k]=rb.floor[mic][ch][part][k];
      for(int stop=0;stop<lidStops;++stop)t.lid[stop][mic][ch][part][k]=rb.lid[stop][mic][ch][part][k];
    }
  }
  {
    const double top=lowCrossTop,f0=t.modeHertz[0];
    constexpr int steps=200;
    double crossW[maxModes]{};
    for(int step=0;step<steps;++step){
      const double w=2*pi*f0*math::Pow(top/f0,step/(steps-1.)),w2=w*w;
      for(int k=0;k<t.modes;++k){
        const double d=wm2[k]-w2,b=twoSm[k]*w;
        crossW[k]+=twoSm[k]*w2/(d*d+b*b);
      }
    }
    double sum[points][points]{};
    for(int k=0;k<t.modes;++k){
      const double weight=crossW[k]*wm2[k]/steps;
      for(int q=0;q<points;++q){
        const double mq=weight*modeInT[k][q];
        for(int r=0;r<=q;++r)sum[q][r]+=mq*modeInT[k][r];
      }
    }
    for(int q=0;q<points;++q)for(int r=0;r<=q;++r)t.bridgeCross[q][r]=t.bridgeCross[r][q]=sum[q][r];
  }
  // The bridge's admittance at each key, computed directly from the 2D
  // ribbed-wing FEM eigenmodes (unit modal mass).
  struct Met {math::Complex plate,met;};
  const auto meets=[&](int i,const KeyData& key,double hertz,math::Complex Y,bool panel=true){
    const double above=hertz*hertz/(hertz*hertz+t.crossover*t.crossover);
    // The plate under the bridge. Up to ribHertz the ribs and the panel
    // move as one plate, the solver's (t.infinite); above it half a bending
    // wave fits between two ribs, each bay moves on its own, and the bridge
    // stands on the bare panel (panelImpedance), several times softer. Kept
    // at the ribbed plate's impedance to the top, as through 3.5.2, the
    // treble strings met about 3 000 kg/s at the bridge and gave it their
    // fundamentals two to three times too slowly (ribHertz).
    const double bays=math::Pow(hertz/ribHertz,4.);
    const double plate=panel?1./mix(1./t.infinite,1./panelImpedance,bays/(1.+bays)):t.infinite;
    Y+=above/plate;
    const double unit=2*key.hertz*key.impedance/plate;
    const math::Complex c=2*key.hertz*key.impedance*Y;
    const bool under=hertz<t.modeHertz[0];
    // Bound reactive bridge pitch pull both before and after bridge-mass loading.
    // In tune(), couplingIm has units of rad/s (df/f = strings * couplingIm / (2*pi*hertz)),
    // so 9.0e-4 * (2*pi*hertz) / strings caps the coupled unison's pitch pull at
    // (1200 / ln 2) * 9.0e-4 ~= 1.56 cents. Above-mode 0.4 * unit already stays near
    // 1.0-1.5 cents from B1 up on Concert Grand; 9.0e-4 catches only sub-mode-0 stiffness
    // and lone-mode beam reactance (fixing Studio F#1 -18.7c -> -2.6..+1.4c and Parlor A1
    // +10.6c -> +3.1c) while keeping Helsinki Upright tuning flat apart from MIDI 27 +0.60c.
    const double maxReact=9.0e-4*(2*pi*hertz)/std::max(1,key.strings);
    const double give=std::min(under?unit:.4*unit,maxReact);
    // Cap board resistive admittance uniformly at 1.8 * unit across all bodies
    // (including Studio/Parlor mode 0) so a bass fundamental sitting near mode 0
    // (Studio F#1, Parlor A1) does not collapse its vertical polarization and
    // pull pitch +13..+23c sharp onto the board mode.
    const math::Complex board(clamp(c.Real(),under?0:.6*unit,1.8*unit),clamp(c.Imag(),-give,give));
    const double beam=under?0:mix(1,d.bridgeTaper,clamp((i-51)/36.,0,1))*2*d.bridgeMass*bridgeWave*math::Sqrt(hertz)/(2*key.hertz*key.impedance);
    const double gives=under?1:key.wound?1.08:mix(1.08,1,clamp((i-51)/12.,0,1));
    const double bx=board.Real(),by=board.Imag();
    const double bRe=1.+(bx-by)*beam,bIm=(bx+by)*beam,den=bRe*bRe+bIm*bIm;
    const double inv=(den>0.&&math::IsFinite(den))?(gives/den):0.;
    return Met{c,{(bx*bRe+by*bIm)*inv,clamp((by*bRe-bx*bIm)*inv,-maxReact,maxReact)}};
  };
  constexpr int restSteps=97;
  const auto restHertz=[](int step){return 20*math::Pow(2.,step/12.);};
  const std::unique_ptr<double[][maxModes]> mobRe(new double[restSteps][maxModes]),mobIm(new double[restSteps][maxModes]);
  for(int step=0;step<restSteps;++step){
    const double w=2*pi*restHertz(step),w2=w*w;
    for(int k=0;k<t.modes;++k){
      const double d=wm2[k]-w2,b=twoSm[k]*w,inv=1./(d*d+b*b);
      mobRe[step][k]=b*inv;mobIm[step][k]=d*inv;
    }
  }
  const std::unique_ptr<double[][restSteps]> rest(new double[keyCount][restSteps]);
  for(int i=0;i<keyCount;++i){KeyData& key=t.keys[i];
    int p0=0;float pmix=0;bridgeSegment(key,p0,pmix);
    pmix=trebleBridgeMix(i,pmix);
    double shape2[maxModes];
    for(int k=0;k<t.modes;++k){
      const double phi=(t.modeIn[p0][k]+pmix*(t.modeIn[p0+1][k]-t.modeIn[p0][k]))*(2*pi*t.modeHertz[k]);
      shape2[k]=phi*phi;
    }
    for(int n=0;n<key.partials;++n){
      const double hertz=key.hertz*key.ratio[n],w=2*pi*hertz,w2=w*w;
      double yRe=0,yIm=0;
      for(int k=0;k<t.modes;++k){
        const double d=wm2[k]-w2,b=twoSm[k]*w,inv=shape2[k]/(d*d+b*b);
        yRe+=b*inv;yIm+=d*inv;
      }
      const Met m=meets(i,key,hertz,math::Complex(w*yRe,w*yIm));
      const double stiff=1+key.inharmonicity*(n+1)*(n+1);
      key.couplingRe[n]=static_cast<float>(stiff*m.met.Real());key.couplingIm[n]=static_cast<float>(stiff*m.met.Imag());
      const double ribbed=meets(i,key,hertz,math::Complex(w*yRe,w*yIm),false).met.Real();
      key.panelTakes[n]=static_cast<float>(ribbed>0?std::max(1.,m.met.Real()/ribbed):1.);
    }
    const double unit=2*key.hertz*key.impedance/t.infinite;
    for(int step=0;step<restSteps;++step){
      const double hertz=restHertz(step),w=2*pi*hertz;
      double yRe=0,yIm=0;
      for(int k=0;k<t.modes;++k){yRe+=shape2[k]*mobRe[step][k];yIm+=shape2[k]*mobIm[step][k];}
      const Met m=meets(i,key,hertz,math::Complex(w*yRe,w*yIm));
      const double below=t.crossover*t.crossover/(hertz*hertz+t.crossover*t.crossover);
      rest[i][step]=below*below*std::max(0.,m.met.Real()-m.plate.Real())/unit;
    }
  }
  const Plane ground=floorPlane(d);
  for(int mic=0;mic<micCount;++mic){
    const MicSpec spec=micSpec(d,mic);t.mic[mic]=spec;
    {double sum=0;
      for(int a=0;a<16;++a)for(int b=0;b<16;++b)sum+=norm(spec.position[0]-Vec{d.boardX*(a+.5)/16,d.boardY*(b+.5)/16,0});
      t.micDistance[mic]=static_cast<float>(sum/256);}
    double nearest=1e9,nearestAir=1e9;
    for(int p=0;p<points;++p){
      const double fx=clamp(.06*d.boardX+.88*d.boardX*p/(points-1.),.06*d.boardX,.94*d.boardX);
      const Vec airSrc{fx,d.upright?.55*d.boardY:.08,d.upright?-.05:.06};
      for(int ch=0;ch<2;++ch){
        nearest=std::min(nearest,norm(spec.position[ch]-Vec{t.bridgeX[p],t.bridgeY[p],0}));
        nearestAir=std::min(nearestAir,norm(spec.position[ch]-airSrc));
      }
    }
    struct Receiver {Vec at,axis;bool on;};
    Receiver receivers[2][2+lidStops];
    for(int ch=0;ch<2;++ch){
      receivers[ch][0]={spec.position[ch],spec.axis[ch],true};
      receivers[ch][1]={mirror(spec.position[ch],ground),mirrorDirection(spec.axis[ch],ground),spec.floor!=0};
      for(int stop=0;stop<lidStops;++stop){const Plane lid=lidPlane(stop);
        const bool under=!d.upright&&spec.lid!=0&&dot(lid.n,spec.position[ch])<lid.d;
        receivers[ch][2+stop]={mirror(spec.position[ch],lid),mirrorDirection(spec.axis[ch],lid),under};}
    }
    Rng taps=seeded(body,mic,31);
    constexpr double hfTapMin[hfDiffuseTaps]{.0045,.0080,.0125,.0180,.0285,.0355};
    constexpr double hfTapSpan[hfDiffuseTaps]{.0025,.0035,.0040,.0050,.0035,.0040};
    constexpr float hfTapAmp[hfDiffuseTaps]{.28f,.18f,.10f,.06f,.032f,.020f};
    double diffBaseSec[points][hfDiffuseTaps]{};
    double diffChOffset[2][points][hfDiffuseTaps]{};
    int diffSign[2][points][hfDiffuseTaps]{};
    for(int p=0;p<points;++p){
      for(int e=0;e<4;++e){
        diffBaseSec[p][e]=hfTapMin[e]+hfTapSpan[e]*taps.uniform();
        const int s0=taps.uniform()<.5?-1:1;
        const int s1=(e<2)?s0:(e==2?-s0:(taps.uniform()<.5?-1:1));
        diffSign[0][p][e]=s0;
        // Alternate L/R on tap e==3 for mid/bass bridge points (p>=5) to widen HF diffuse; keep p<5 dry field aligned.
        diffSign[1][p][e]=(!d.upright&&mic==micClose)?((p>=5&&e==3)?-s0:s0):s1;
        const double jitterScale=(e<2)?.00025:.00055;
        diffChOffset[0][p][e]=jitterScale*taps.uniform();
        diffChOffset[1][p][e]=jitterScale*taps.uniform();
      }
    }
    for(int p=0;p<points;++p){
      for(int e=4;e<hfDiffuseTaps;++e){
        diffBaseSec[p][e]=hfTapMin[e]+hfTapSpan[e]*taps.uniform();
        const int s0=taps.uniform()<.5?-1:1;
        const int s1=taps.uniform()<.5?-1:1;
        diffSign[0][p][e]=s0;
        diffSign[1][p][e]=(!d.upright&&mic==micClose)?(e==4?-s0:s0):s1;
        diffChOffset[0][p][e]=.00055*taps.uniform();
        diffChOffset[1][p][e]=.00055*taps.uniform();
      }
      // On auxiliary microphones (leaving Close HF diffuse rays bit-identical to
      // the offline ClosePickup.h fit), balance the 6 diffuse ray polarities per
      // bridge point across both L and R channels via minimax spectral balancing
      // (SignBalance) so diffuse taps do not stack into crest/comb peaks.
      if(mic!=micClose){
        constexpr int balanceBins=32;
        float rows[hfDiffuseTaps][4*balanceBins]{};
        float balSum[4*balanceBins]{};
        std::int8_t balSigns[hfDiffuseTaps]{};
        float ch1Rel[hfDiffuseTaps]{};
        for(int e=0;e<hfDiffuseTaps;++e){
          ch1Rel[e]=(e<2)?1.f:((e==2)?-1.f:((diffSign[1][p][e]==-diffSign[0][p][e])?-1.f:1.f));
          const double sec0=diffBaseSec[p][e]+diffChOffset[0][p][e];
          const double sec1=diffBaseSec[p][e]+diffChOffset[1][p][e];
          for(int b=0;b<balanceBins;++b){
            const double w=2.*pi*(250.*math::Pow(16.,b/(balanceBins-1.)));
            rows[e][2*b]=hfTapAmp[e]*static_cast<float>(math::Cos(w*sec0));
            rows[e][2*b+1]=hfTapAmp[e]*static_cast<float>(math::Sin(w*sec0));
            rows[e][2*balanceBins+2*b]=ch1Rel[e]*hfTapAmp[e]*static_cast<float>(math::Cos(w*sec1));
            rows[e][2*balanceBins+2*b+1]=ch1Rel[e]*hfTapAmp[e]*static_cast<float>(math::Sin(w*sec1));
          }
        }
        math::BalanceSigns(&rows[0][0],hfDiffuseTaps,4*balanceBins,balSigns,balSum,4);
        const int pointFlip=diffSign[0][p][0];
        for(int e=0;e<hfDiffuseTaps;++e){
          const int sb=pointFlip*static_cast<int>(balSigns[e]);
          diffSign[0][p][e]=sb;
          diffSign[1][p][e]=(ch1Rel[e]<0.f)?-sb:sb;
        }
      }
    }
    for(int ch=0;ch<2;++ch)for(int p=0;p<points;++p){
      const Vec source{t.bridgeX[p],t.bridgeY[p],0};
      const double fx=clamp(.06*d.boardX+.88*d.boardX*p/(points-1.),.06*d.boardX,.94*d.boardX);
      const Vec airSource{fx,d.upright?.55*d.boardY:.08,d.upright?-.05:.06};
      const auto tapAt=[&](const Receiver& rec,const Vec& src,double rMin)->HfTap{
        if(!rec.on)return {0,0};
        const Vec path=src-rec.at;const double R=norm(path);
        const double heard=1-spec.cardioid+spec.cardioid*.5*(1+dot(path,rec.axis)/std::max(R,1e-6));
        return {static_cast<float>(spec.side*heard/math::Hypot(R,patchRadius)),static_cast<float>(std::max(0.,R-rMin)/soundSpeed)};};
      t.hfDirect[mic][ch][p]=tapAt(receivers[ch][0],source,nearest);
      t.hfFloor[mic][ch][p]=tapAt(receivers[ch][1],source,nearest);
      for(int stop=0;stop<lidStops;++stop)t.hfLid[stop][mic][ch][p]=tapAt(receivers[ch][2+stop],source,nearest);
      t.airDirect[mic][ch][p]=tapAt(receivers[ch][0],airSource,nearestAir);
      t.airFloor[mic][ch][p]=tapAt(receivers[ch][1],airSource,nearestAir);
      for(int stop=0;stop<lidStops;++stop)t.airLid[stop][mic][ch][p]=tapAt(receivers[ch][2+stop],airSource,nearestAir);
      for(int e=0;e<hfDiffuseTaps;++e){const HfTap first=t.hfDirect[mic][ch][p];
        if(mic==micTube&&ch==1)t.hfDiffuse[mic][ch][p][e]=t.hfDiffuse[mic][0][p][e];
        else{
          const float tapScale=(!d.upright&&mic==micClose&&e>=4)?static_cast<float>(mix(1.,1.55,cosineRamp((p-3.)/3.))):1.f;
          t.hfDiffuse[mic][ch][p][e]={first.gain*hfTapAmp[e]*tapScale*static_cast<float>(diffSign[ch][p][e]),
                                      first.seconds+static_cast<float>(diffBaseSec[p][e]+diffChOffset[ch][p][e])};
        }}
    }
    if(mic==micClose){
      // Finite-aperture board radiation aligns Close-mic HF L/R arrival time and
      // bounds extreme near-field L/R gain skew so treble keys (p < 5) stay free of comb nulls.
      const auto compactTap=[](HfTap& a,HfTap& b){
        if(a.gain==0||b.gain==0)return;
        const float mid=.5f*(a.seconds+b.seconds);
        a.seconds=mid;
        b.seconds=mid;
        const double gA=a.gain,gB=b.gain,tot=gA*gA+gB*gB;
        constexpr double maxR=1.45;
        if(tot>0.&&std::max(gA,gB)>maxR*std::min(gA,gB)){
          const double lo=math::Sqrt(tot/(1.+maxR*maxR)),hi=maxR*lo;
          a.gain=static_cast<float>(gA>=gB?hi:lo);
          b.gain=static_cast<float>(gB>gA?hi:lo);
        }
      };
      for(int p=0;p<compactClosePoints;++p){
        compactTap(t.hfDirect[mic][0][p],t.hfDirect[mic][1][p]);
        compactTap(t.hfFloor[mic][0][p],t.hfFloor[mic][1][p]);
        for(int stop=0;stop<lidStops;++stop)
          compactTap(t.hfLid[stop][mic][0][p],t.hfLid[stop][mic][1][p]);
        for(int e=0;e<hfDiffuseTaps;++e){
          for(int ch=0;ch<2;++ch)t.hfDiffuse[mic][ch][p][e].gain*=.25f;
          const float midSec=.5f*(t.hfDiffuse[mic][0][p][e].seconds+t.hfDiffuse[mic][1][p][e].seconds);
          const float dOff=std::max(0.0050f,midSec-t.hfDirect[mic][0][p].seconds);
          t.hfDiffuse[mic][0][p][e].seconds=t.hfDirect[mic][0][p].seconds+dOff;
          t.hfDiffuse[mic][1][p][e].seconds=t.hfDirect[mic][1][p].seconds+dOff;
        }
      }
    }
  }
  const auto radiated=[&](double hertz){
    return hertz*hertz/(hertz*hertz+d.dipoleHertz*d.dipoleHertz)/(1+hertz*hertz/(radiationCorner*radiationCorner));};
  constexpr int bins=360,octave=48;
  double hertzAt[bins],smoothing[bins];
  for(int bin=0;bin<bins;++bin){
    hertzAt[bin]=20*math::Pow(2.,bin/static_cast<double>(octave));
    const double octaves=bin/static_cast<double>(octave);smoothing[bin]=math::Exp(-octaves*octaves/(2*.3*.3));}
  const auto binHertz=[&](int bin){return hertzAt[bin];};
  double anchor[micCount]{},hiAnchor[micCount]{};
  const std::unique_ptr<double[][maxModes]> ansRe(new double[bins][maxModes]),ansIm(new double[bins][maxModes]);
  for(int bin=0;bin<bins&&binHertz(bin)<1.1*t.crossover;++bin){
    const double w=2*pi*binHertz(bin),w2=w*w;
    for(int k=0;k<t.modes;++k){
      const double ar=sm[k]*sm[k]+wm2[k]-w2,ai=twoSm[k]*w,inv=1./(ar*ar+ai*ai);
      ansRe[bin][k]=ar*inv;ansIm[bin][k]=-ai*inv;
    }
  }
  const auto response=[&](const double (*c)[2][maxModes],double* level,bool mono) noexcept {
    double raw[bins]{};
    const int chCount=mono?1:2;
    double zRe[2][maxModes];
    for(int ch=0;ch<chCount;++ch)
      for(int k=0;k<t.modes;++k)
        zRe[ch][k]=c[ch][0][k]*sm[k]+c[ch][1][k]*wm[k];
    for(int bin=0;bin<bins&&binHertz(bin)<1.1*t.crossover;++bin){
      const double w=2*pi*binHertz(bin);
      const double* aRe=ansRe[bin],*aIm=ansIm[bin];
      for(int ch=0;ch<chCount;++ch){
        Double2 HRe[points/2]{},HIm[points/2]{};
        const double* c0=c[ch][0],*zr=zRe[ch];
        for(int k=0;k<t.modes;++k){
          const double zIm=c0[k]*w;
          const double heardRe=zr[k]*aRe[k]-zIm*aIm[k],heardIm=zr[k]*aIm[k]+zIm*aRe[k];
          const Double2 hR=Double2::Splat(heardRe),hI=Double2::Splat(heardIm);
          const double* mk=modeInT[k];
          for(int p=0;p<points/2;++p){
            const Double2 mv=Double2::Load(mk+2*p);
            HRe[p]=math::MulAdd(HRe[p],mv,hR);
            HIm[p]=math::MulAdd(HIm[p],mv,hI);
          }
        }
        double binPow=0;
        for(int p=0;p<points/2;++p)
          binPow+=(HRe[p][0]*HRe[p][0]+HIm[p][0]*HIm[p][0])+(HRe[p][1]*HRe[p][1]+HIm[p][1]*HIm[p][1]);
        raw[bin]+=binPow/(mono?points:2*points);
      }
    }
    double sum=0;int count=0;
    for(int bin=0;bin<bins;++bin){double total=0,weight=0;
      for(int other=0;other<bins&&binHertz(other)<.9*t.crossover;++other){
        const double w=smoothing[other>bin?other-bin:bin-other];total+=w*raw[other];weight+=w;}
      level[bin]=total/std::max(weight,1e-9);
      if(binHertz(bin)>200&&binHertz(bin)<800){sum+=math::Log(level[bin]/radiated(binHertz(bin)));++count;}}
    return math::Exp(sum/count);
  };
  double patchMean[micCount]{};
  for(int mic=0;mic<micCount;++mic){const MicSpec& spec=t.mic[mic];
    for(int p=0;p<points;++p)for(int ch=0;ch<2;++ch){
      const auto add=[&](HfTap tap,double g){patchMean[mic]+=g*g*tap.gain*tap.gain/(2*points);};
      add(t.hfDirect[mic][ch][p],1);add(t.hfFloor[mic][ch][p],spec.floor);add(t.hfLid[lidStops-1][mic][ch][p],spec.lid*micHfLidScale(d.upright,mic,p));
      for(int e=0;e<hfDiffuseTaps;++e)add(t.hfDiffuse[mic][ch][p][e],1);}
  }
  double heard[2][2][maxModes]{},direct[2][2][maxModes]{},level[bins]{};
  for(int mic=0;mic<micCount;++mic){const MicSpec& spec=t.mic[mic];
    Rng room=seeded(body,mic,53);
    for(int ch=0;ch<2;++ch)for(int k=0;k<t.modes;++k){
      for(int part=0;part<2;++part)direct[ch][part][k]=t.direct[mic][ch][part][k]+spec.floor*t.floor[mic][ch][part][k]
                                                       +spec.lid*t.lid[lidStops-1][mic][ch][part][k];
      if(mic==micTube&&ch==1){
        heard[ch][0][k]=heard[0][0][k];heard[ch][1][k]=heard[0][1][k];
      }else{
        const double phase=2*pi*room.uniform(),size=math::Sqrt(static_cast<double>(rb.power[k]));
        heard[ch][0][k]=size*math::Cos(phase);heard[ch][1][k]=size*math::Sin(phase);
      }}
    anchor[mic]=response(direct,level,mic==micTube);
    const double diffuse=spec.diffuse*math::Sqrt(anchor[mic]/response(heard,level,mic==micTube));
    for(int ch=0;ch<2;++ch)for(int part=0;part<2;++part)for(int k=0;k<t.modes;++k){
      t.diffuse[mic][ch][part][k]=static_cast<float>(diffuse*heard[ch][part][k]);
      heard[ch][part][k]=direct[ch][part][k]+t.diffuse[mic][ch][part][k];}
    anchor[mic]*=1+spec.diffuse*spec.diffuse;
    // Asymmetric ribbed-wing modes naturally avoid rectangular odd/even cancellations
    // across mid/high frequencies; only guard bass modes (<160 Hz) against out-of-phase
    // cancellation on spaced pairs, keeping genuine 2D Rayleigh stereo phases above.
    const double spacing=norm(spec.position[0]-spec.position[1]);
    double reach=0;
    for(int a=0;a<=16;++a)for(int b=0;b<=16;++b){const Vec source{d.boardX*a/16,d.boardY*b/16,0};
      reach=std::max(reach,math::Abs(norm(source-spec.position[0])-norm(source-spec.position[1])));}
    const double shared=spec.diffuseCoherence();
    const auto alike=[](double turns){return turns>1e-6?math::Sin(turns)/turns:1.;};
    for(int k=0;k<t.modes;++k){
      const double wLow=clamp((160.-t.modeHertz[k])/100.,0.,1.);
      if(wLow<=0.)continue;
      const double wave=2*pi*t.modeHertz[k]/soundSpeed;
      double own=1,rooms=1;
      for(int ch=0;ch<2;++ch){const auto& room=t.diffuse[mic][ch];
        own*=math::Hypot(heard[ch][0][k]-room[0][k],heard[ch][1][k]-room[1][k]);rooms*=math::Hypot(room[0][k],room[1][k]);}
      const double cosine=(own*alike(wave*reach)+rooms*shared*alike(wave*spacing))/std::max(own+rooms,1e-300);
      const math::Complex l(heard[0][0][k],-heard[0][1][k]),r(heard[1][0][k],-heard[1][1][k]);
      const double apart=math::Arg(r*math::Conj(l)),held=math::Acos(clamp(cosine,-1,1));
      const double whole=(apart<0?-held:held)-apart,halves=math::Round(whole/pi),least=whole-pi*halves;
      for(int ch=0;ch<2;++ch){
        const double turn=wLow*(ch?least/2+pi*halves:-least/2),c=math::Cos(turn),sn=math::Sin(turn);
        const auto rotate=[&](float (*gain)[maxModes]){const float a=gain[0][k],b=gain[1][k];
          gain[0][k]=static_cast<float>(a*c+b*sn);gain[1][k]=static_cast<float>(b*c-a*sn);};
        rotate(t.direct[mic][ch]);rotate(t.floor[mic][ch]);rotate(t.diffuse[mic][ch]);
        for(int stop=0;stop<lidStops;++stop)rotate(t.lid[stop][mic][ch]);
      }
    }
    // Keep single-mode stereo L/R diffraction within +/-4.5 dB on spaced mics,
    // conserving |L|^2 + |R|^2 modal power and L/R phase.
    if(mic!=micTube){
      for(int k=0;k<t.modes;++k){
        const double maxLrRatio=(mic==micClose&&t.modeHertz[k]>=400.&&t.modeHertz[k]<1350.)?1.45:1.68;
        const math::Complex l(direct[0][0][k],direct[0][1][k]),r(direct[1][0][k],direct[1][1][k]);
        const double mL=math::Abs(l),mR=math::Abs(r),hi=std::max(mL,mR),lo=std::min(mL,mR);
        if(hi<=maxLrRatio*lo||hi<=1e-12)continue;
        const double total2=mL*mL+mR*mR;
        const double targetLo=math::Sqrt(total2/(1.+maxLrRatio*maxLrRatio)),targetHi=maxLrRatio*targetLo;
        const double g[2]={mL>=mR?targetHi/std::max(mL,1e-12):targetLo/std::max(mL,1e-12),
                           mR>mL?targetHi/std::max(mR,1e-12):targetLo/std::max(mR,1e-12)};
        for(int ch=0;ch<2;++ch)for(int part=0;part<2;++part){
          t.direct[mic][ch][part][k]*=static_cast<float>(g[ch]);
          t.floor[mic][ch][part][k]*=static_cast<float>(g[ch]);
          for(int stop=0;stop<lidStops;++stop)t.lid[stop][mic][ch][part][k]*=static_cast<float>(g[ch]);
        }
      }
    }
    // Preserve authentic wood/rib formants from the 2D FEM radiation integral
    // within +/-1.0 dB of the Suzuki radiation envelope across the modal band
    // (2.24.4 levelled full-band; +/-2.5 dB let bodies/mics tilt +/-5..10 dB).
    const float firstModeScale=static_cast<float>(d.firstModeScale);
    for(int pass=0;pass<3;++pass){
      for(int ch=0;ch<2;++ch)for(int part=0;part<2;++part)for(int k=0;k<t.modes;++k)
        heard[ch][part][k]=t.direct[mic][ch][part][k]+spec.floor*t.floor[mic][ch][part][k]
                           +spec.lid*t.lid[lidStops-1][mic][ch][part][k]+t.diffuse[mic][ch][part][k];
      response(heard,level,mic==micTube);
      for(int k=0;k<t.modes;++k){
        const double at=clamp(octave*math::Log2(t.modeHertz[k]/20),0,bins-1.001);const int bin=static_cast<int>(at);
        const double excess=mix(math::Log(level[bin]),math::Log(level[bin+1]),at-bin)-math::Log(anchor[mic]);
        const double ratio=math::Sqrt(radiated(t.modeHertz[k])/math::Exp(excess));
        const double rawTrim=ratio<.891?ratio/.891:ratio>1.122?ratio/1.122:1.;
        if(rawTrim==1.)continue;
        const float trim=static_cast<float>(pass<2?math::Pow(rawTrim,.8):rawTrim);
        for(int ch=0;ch<2;++ch)for(int part=0;part<2;++part){
          t.direct[mic][ch][part][k]*=trim;t.floor[mic][ch][part][k]*=trim;t.diffuse[mic][ch][part][k]*=trim;
          for(int stop=0;stop<lidStops;++stop)t.lid[stop][mic][ch][part][k]*=trim;}
      }
    }
    // The Parlor's (55.6 Hz) first mode lies under its dipoleHertz (65 Hz),
    // where a smaller board's two faces cancel, yet the levelling above holds
    // it up to the envelope. Its firstModeScale (0.55) keeps <60 Hz
    // balanced against 2.24.0 (whose first mode was 69.7 Hz) and MAESTRO.
    // Applied after levelling, which would undo it, and to every path so all
    // mics, room and KeyVoicing match.
    if(firstModeScale!=1.f)for(int ch=0;ch<2;++ch)for(int part=0;part<2;++part){
      t.direct[mic][ch][part][0]*=firstModeScale;t.floor[mic][ch][part][0]*=firstModeScale;t.diffuse[mic][ch][part][0]*=firstModeScale;
      for(int stop=0;stop<lidStops;++stop)t.lid[stop][mic][ch][part][0]*=firstModeScale;}
    // A piano's own voicing of its board (Design::contour). The Concert
    // Grand's eases 180-280 Hz boxiness, restores 420 Hz warmth and opens
    // the partials above 1.2 kHz; the others have none.
    if(d.contour[0]!=0||d.contour[1]!=0||d.contour[2]!=0){
      for(int k=0;k<t.modes;++k){
        const double f=t.modeHertz[k];
        const double l2=math::Log2(std::max(f,20.)/225.)/.38;
        const double l4=math::Log2(std::max(f,20.)/420.)/.40;
        const double hi=cosineRamp((f-1200.)/1400.);
        const double db=d.contour[0]*math::Exp(-.5*l2*l2)+d.contour[1]*math::Exp(-.5*l4*l4)+d.contour[2]*hi;
        const float s=static_cast<float>(math::Pow(10.,db/20.));
        for(int ch=0;ch<2;++ch)for(int part=0;part<2;++part){
          t.direct[mic][ch][part][k]*=s;t.floor[mic][ch][part][k]*=s;t.diffuse[mic][ch][part][k]*=s;
          for(int stop=0;stop<lidStops;++stop)t.lid[stop][mic][ch][part][k]*=s;
        }
      }
    }
    for(int ch=0;ch<2;++ch)for(int part=0;part<2;++part)for(int k=0;k<t.modes;++k)
      heard[ch][part][k]=t.direct[mic][ch][part][k]+spec.floor*t.floor[mic][ch][part][k]
                         +spec.lid*t.lid[lidStops-1][mic][ch][part][k]+t.diffuse[mic][ch][part][k];
    if(mic==micClose){
      constexpr double maxCloseLrRatio=1.45;
      for(int k=0;k<t.modes;++k){
        if(t.modeHertz[k]<400.||t.modeHertz[k]>=1350.)continue;
        const double mL=math::Hypot(heard[0][0][k],heard[0][1][k]);
        const double mR=math::Hypot(heard[1][0][k],heard[1][1][k]);
        const double hi=std::max(mL,mR),lo=std::min(mL,mR);
        if(hi<=maxCloseLrRatio*lo||hi<=1e-12)continue;
        const double total2=mL*mL+mR*mR;
        const double targetLo=math::Sqrt(total2/(1.+maxCloseLrRatio*maxCloseLrRatio)),targetHi=maxCloseLrRatio*targetLo;
        const double g[2]={mL>=mR?targetHi/std::max(mL,1e-12):targetLo/std::max(mL,1e-12),
                           mR>mL?targetHi/std::max(mR,1e-12):targetLo/std::max(mR,1e-12)};
        for(int ch=0;ch<2;++ch)for(int part=0;part<2;++part){
          const float gf=static_cast<float>(g[ch]);
          t.direct[mic][ch][part][k]*=gf;
          t.floor[mic][ch][part][k]*=gf;
          t.diffuse[mic][ch][part][k]*=gf;
          for(int stop=0;stop<lidStops;++stop)t.lid[stop][mic][ch][part][k]*=gf;
          heard[ch][part][k]*=g[ch];
        }
      }
    }
    anchor[mic]=response(heard,level,mic==micTube);
    double hiSum=0;int hiCount=0;
    for(int bin=0;bin<bins;++bin){
      const double f=binHertz(bin);
      if(f>=.5*t.crossover&&f<=.95*t.crossover){hiSum+=math::Log(std::max(level[bin],1e-30)/radiated(f));++hiCount;}
    }
    const double hiRaw=hiCount>0?math::Exp(hiSum/hiCount):anchor[mic];
    hiAnchor[mic]=anchor[mic]*clamp(hiRaw/std::max(anchor[mic],1e-30),math::Pow(10.,-.1),math::Pow(10.,.1));
    {
      constexpr double refSr=48000.;
      const double lfLo=std::max(64.,d.dipoleHertz); // match runtime lfHp cutoff (e.g. 80 Hz Baby, 90 Hz Upright)
      // Scale LF bypass energy by soundboard width (boardY: Concert 1.55->1.00, Studio 1.22->0.80, Parlor 1.12->0.65, Baby 0.86->0.45).
      const double lfBodyScale=d.upright?0.55:clamp((d.boardY-0.70)/0.65,0.45,1.0);
      const double lfBodyEnergy=lfBodyScale*lfBodyScale;
      for(int p=0;p<points;++p)for(int ch=0;ch<2;++ch){
        double e=0;
        if(p>=ribbed::kTreblePoints){
          // [estimate] 1.5-point cosine taper avoids a hard LF bypass step at the bass bridge break.
          const double bassBlend=cosineRamp((p-(ribbed::kTreblePoints-.5))/1.5);
          // Each mode counts by what the fill's band (renderChunk's lfHp and
          // lfLp, second-order Butterworth at lfLo and lfHiHz) passes at its
          // frequency. Through 3.5.2 a mode counted whole inside [lfLo, 122)
          // Hz and not at all outside, which left the upright (modes at 80.5,
          // 124.2 and 126.9 Hz around its 90 to 122 Hz band) with no fill and
          // the parlor and baby grands with one mode each.
          for(int k=0;k<t.modes;++k){
            const double fk=t.modeHertz[k];
            const double up=math::Pow(fk/lfLo,4.),down=math::Pow(fk/lfFillTopHertz,4.);
            const double band=up/(1.+up)/(1.+down);
            const double gk=math::Exp(-pi*fk*t.modeLoss[k]/refSr);
            const double in=t.modeIn[p][k]/refSr;
            const double h2=static_cast<double>(heard[ch][0][k])*heard[ch][0][k]+static_cast<double>(heard[ch][1][k])*heard[ch][1][k];
            e+=band*.5*(in*in)*h2/std::max(1.-gk*gk,1e-9);
          }
          e*=lfBodyEnergy*bassBlend;
        }
        t.lfPointGain[mic][ch][p]=static_cast<float>(e);
      }
      for(int p=ribbed::kTreblePoints;p<points;++p){
        const float avg=.5f*(t.lfPointGain[mic][0][p]+t.lfPointGain[mic][1][p]);
        t.lfPointGain[mic][0][p]=t.lfPointGain[mic][1][p]=avg;
      }
    }
    t.micLevel[mic]=static_cast<float>(anchor[mic]);
    // Flip anti-phase combined modal gains on R together (direct+floor+lid+diffuse)
    // using a pure sign flip (sn=0 -> zero velocity-to-displacement DC leak into
    // <120 Hz thump, bit-exact |L| and |R| per mode, and intact direct/diffuse
    // balance on Live/Distant).
    if(mic!=micTube){
      constexpr double maxApart=130.*pi/180.,maxCloseMidApart=130.*pi/180.,maxCloseApart=20.*pi/180.;
      for(int k=0;k<t.modes;++k){
        if(t.modeHertz[k]<400.)continue;
        const math::Complex l(heard[0][0][k],-heard[0][1][k]),r(heard[1][0][k],-heard[1][1][k]);
        const double apart=math::Arg(r*math::Conj(l));
        if(mic==micClose&&t.modeHertz[k]>=1350.){
          if(math::Abs(apart)>maxCloseApart){
            const double excess=apart>0?(apart-maxCloseApart):(apart+maxCloseApart);
            const double cs=math::Cos(excess),ss=math::Sin(excess);
            const auto rotR=[&](float (*gain)[maxModes]){
              const float a=gain[0][k],b=gain[1][k];
              gain[0][k]=static_cast<float>(a*cs-b*ss);
              gain[1][k]=static_cast<float>(b*cs+a*ss);
            };
            rotR(t.direct[mic][1]);
            rotR(t.floor[mic][1]);
            rotR(t.diffuse[mic][1]);
            for(int stop=0;stop<lidStops;++stop)rotR(t.lid[stop][mic][1]);
          }
          continue;
        }
        const double limit=(mic==micClose)?maxCloseMidApart:maxApart;
        if(math::Abs(apart)<=limit)continue;
        for(int part=0;part<2;++part){
          t.direct[mic][1][part][k]=-t.direct[mic][1][part][k];
          t.floor[mic][1][part][k]=-t.floor[mic][1][part][k];
          t.diffuse[mic][1][part][k]=-t.diffuse[mic][1][part][k];
          for(int stop=0;stop<lidStops;++stop)t.lid[stop][mic][1][part][k]=-t.lid[stop][mic][1][part][k];
        }
      }
    }
  }
  for(int mic=0;mic<micCount;++mic){
    const float join=static_cast<float>(math::Sqrt(hiAnchor[mic]/patchMean[mic]));
    const MicSpec& spec=t.mic[mic];
    for(int ch=0;ch<2;++ch)for(int p=0;p<points;++p){
      t.hfDirect[mic][ch][p].gain*=join;t.hfFloor[mic][ch][p].gain*=join;
      for(int stop=0;stop<lidStops;++stop)t.hfLid[stop][mic][ch][p].gain*=join;
      for(int e=0;e<hfDiffuseTaps;++e)t.hfDiffuse[mic][ch][p][e].gain*=join;
    }
    for(int p=ribbed::kTreblePoints;p<points;++p){
      for(int ch=0;ch<2;++ch){
        constexpr int midBins=16;
        double tapPow=0;
        for(int bi=0;bi<midBins;++bi){
          const double w=2*pi*(250.*math::Pow(1350./250.,bi/(midBins-1.)));
          const auto term=[&](HfTap tap,double g){
            return math::Polar(g*tap.gain,-w*tap.seconds);
          };
          const math::Complex h=term(t.hfDirect[mic][ch][p],1.)+term(t.hfFloor[mic][ch][p],spec.floor)
                                +term(t.hfLid[lidStops-1][mic][ch][p],spec.lid*micHfLidScale(d.upright,mic,p));
          tapPow+=math::Norm(h)/midBins;
        }
        t.lfPointGain[mic][ch][p]=static_cast<float>(math::Sqrt(t.lfPointGain[mic][ch][p]/std::max(tapPow,1e-30)));
      }
    }
  }
  {
    double shaped[restSteps],restMean[restSteps]{},most=0;int last=0;
    constexpr double wide=.33;
    for(int i=0;i<keyCount;++i)for(int step=0;step<restSteps;++step)restMean[step]+=rest[i][step]/keyCount;
    for(int step=0;step<restSteps;++step){double total=0,sum=0;
      for(int other=0;other<restSteps;++other){const double octaves=(other-step)/12.,w=math::Exp(-octaves*octaves/(2*wide*wide));
        total+=w*restMean[other];sum+=w;}
      shaped[step]=total/sum*radiated(restHertz(step));most=std::max(most,shaped[step]);}
    for(int step=0;step<restSteps;++step)if(shaped[step]>=.5*most)last=step;
    t.besideLow=t.modeHertz[0];t.besideHigh=restHertz(last);
    double passed=0;
    for(int step=0;step<restSteps;++step){const double low=math::Pow(restHertz(step)/t.besideLow,4),high=math::Pow(restHertz(step)/t.besideHigh,2);
      passed=std::max(passed,low/(1+low)/(1+high));}
    t.besideGain=most>0&&passed>0?math::Sqrt(most/passed):0.;
  }
  calibrateClosePair(t);
  // A single frequency misses the phase of a ringing unison and its
  // neighbours. Correct the scattered pressure over the whole band at
  // setup. This fits one fixed pickup per board, shared by every strike
  // and by the Close outputs. See Docs/validation/pickup-2026-12-12.md.
  static_assert(maxModes==224&&bodyCount==5,"regenerate the Close field for this board design");
  for(int ch=0;ch<2;++ch)for(int part=0;part<2;++part)
    for(int k=0;k<t.modes;++k)
      t.diffuse[micClose][ch][part][k]+=closeScatterChange[body][ch][part][k];
  calibrateMicNulls(t);
  for(int p=0;p<points;++p)for(int q=0;q<points;++q){
    const double d=math::Abs(static_cast<double>(p-q))*keyboardWidth/(points-1.);
    const double bd=frameBeta*d;
    t.frameKernel[p][q]=bd<=0?1.f:static_cast<float>(math::Exp(-bd)*(math::Cos(bd)+math::Sin(bd)));
  }
  for(int i=0;i<keyCount;++i){
    const double at=i/(keyCount-1.)*(points-1);
    const int pl=std::min(points-2,static_cast<int>(at));
    const double sh=at-pl,r0=1-sh,r1=sh;
    t.bankFramePlace[i]=pl;t.bankFrameMix[i]=static_cast<float>(sh);
    t.frameSelf[i]=static_cast<float>(r0*r0*t.frameKernel[pl][pl]+2*r0*r1*t.frameKernel[pl][pl+1]+r1*r1*t.frameKernel[pl+1][pl+1]);
  }
}

// --- what sounds -----------------------------------------------------------
// The pitch glide (Voice::glidePerEnergy): the share of the swing's stretch
// the speaking length keeps, the most a blow may raise the pitch (2 cents)
// and the change that is worth new steps (0.003 cents).
constexpr double stretchKept=.25;
constexpr float glideMost=1.2e-3f,glideStep=2e-6f;
// A key's strings. Plane 0 is the first string's vertical polarisation and,
// for the partials above maxKv, all the strings' moving together; planes 1
// and 2 the other strings' vertical motion, 3 to 5 each string's motion
// along the bridge. Every mode is a complex number z turning by its
// frequency and loss each sample; the string's displacement is Im z.
struct StringMotion {
  float re[planeFloats]{},im[planeFloats]{};
  float longY1[maxLong]{},longY2[maxLong]{};
  bool twoPole=false;
};
struct Voice : StringMotion {
  bool active=false,forcing=false,strikeDesignReady=false;
  int strings=1,partials=0,sounding=0,apart=0,across=0,longitudinal=0;
  int twoPole0=0,twoPoleAcross=0;
  int point=0;float pointMix=0,pointMixHf=0; // pointMixHf: trebleBridgeMix's share of it
  float damper=0;            // 0 off the strings, 1 on them
  float appliedDamper=-1;
  float softness=0;          // 1 at the softest blow, 0 from the voiced blow up (Impl::softnessOf)
  float glide=0,appliedGlide=0; // how far the swing's stretch raises the pitch, as a ratio less one
  float glidePerEnergy=0;
  float u[6]{};              // each plane's hold on the bridge
  float turnRe[planeFloats]{},turnIm[planeFloats]{}; // the step: rotation times loss
  float cosine[planeFloats]{},sine[planeFloats]{};
  float drive[planeFloats]{};   // displacement per newton of hammer force, per sample
  float couplingRe[maxK]{},couplingIm[maxK]{}; // per sample
  float boltCouplingRe[2][maxKv]{},boltCouplingIm[2][maxKv]{};
  float bridge[maxK]{};         // newtons on the bridge per metre
  float open[maxK]{},damped[maxK]{},acrossOpen[maxK]{}; // the loss per sample, damper off, on, and horizontal open
  float napWeight[maxK]{};
  float acrossDamper=1;         // grazing damper share on across-the-bridge planes
  float tension[maxK]{};        // the longitudinal force's share
  float lift[maxK]{};           // radians a sample a partial gains per unit of glide
  // The string's longitudinal modes: two poles each, and what they hold.
  int longModes=0;
  float slope[maxKl]{},longForce=0;
  // The longitudinal force is read off plane 0's partials below `apart`,
  // string 0's alone: each string stretches as the square of its own
  // share of the blow, so the force is string 0's times the sum of the
  // strings' squared shares over string 0's, set at each blow (setDrive).
  float longScale=1;
  float longA1[maxLong]{},longA2[maxLong]{},longGain[maxLong]{};
  float force[4][chunk]{};
  float floor2=0;            // the squared bridge force under which a partial is let go
  float a1[planeFloats]{},a2[planeFloats]{}; // real 2-pole coefficients for uncoupled free decay
  double bloomLp=0,bloomBandLp=0,bloomHpState=0;
  float bloomEnv=0;
  float subCosHi[maxK]{},subSinHi[maxK]{};
  double subDriveBase[maxK]{};
  float subCosS[3][maxKv]{},subSinS[3][maxKv]{};
  bool boltActive=false;
  float boltThresh=1.f,boltAtt=0.f,boltRel=0.f,boltB0=0.f,boltA1=0.f,boltA2=0.f,boltGain=0.f;
  float boltEnv=0.f,boltX1=0.f,boltX2=0.f,boltY1=0.f,boltY2=0.f;
  int pluckMuteLeft=0;
  float pluckMuteGain=1.f;
  float strikeVel=0.f;
};
// A hammer against its string, from contact until it has left.
struct Contact {
  bool active=false;
  // A separately calibrated first arrival uses just this blow's motion.
  // Repeated blows keep the earlier motion and its phase.
  int attackLeft=0;
  bool attackDriven=false;
  StringMotion attack;
  float attackForce[4][chunk]{};
  int key=0,partials=0,apart=0,strings=1,age=0,shankSlot=-1,feltSlot=-1;
  physics::StulovUnisonContact unison{};
  double invCore=0;
  double start=0;            // where the hammer met the string, m
  double late=1,strength=1,catchMass=0; // this blow's catch against the middle one's
  float reS[3][maxKv]{},imS[3][maxKv]{},turnReS[3][maxKv]{},turnImS[3][maxKv]{};
  float reHi[maxK]{},imHi[maxK]{},turnReHi[maxK]{},turnImHi[maxK]{};
  float drive[maxK]{},shape[maxK]{};
  bool pluckMode=false,pluckActive=false,hammerActive=true;
  int pluckAge=0,pluckMuteEnd=0,pluckSamples[3]{},pluckMaxSamples=0;
  double pluckPeak[3]{};
  float hammerWeight=1.f,hammerForce=1.f,pluckFeltWeight=0.f;
  float pendingForce[3]{},pendingFHi=0.f;
};
struct BiquadCoeffs {
  double b0=1,b1=0,b2=0,a1=0,a2=0;
  void set(const Biquad& c) noexcept {b0=c.b0;b1=c.b1;b2=c.b2;a1=c.a1;a2=c.a2;}
};
struct BiquadState {
  double z1=0,z2=0;
};
// Kept instead of BiquadPair so filter coefficients live once on Impl rather
// than being duplicated across every Radiation path, and hot loops flush at
// chunk boundaries (Radiation::flushTiny / boundary) instead of per sample.
struct BiquadCoeffsTwo {
  Double2 b0,b1,b2,a1,a2;
  explicit BiquadCoeffsTwo(const BiquadCoeffs& c) noexcept
    :b0(Double2::Splat(c.b0)),b1(Double2::Splat(c.b1)),b2(Double2::Splat(c.b2)),a1(Double2::Splat(c.a1)),a2(Double2::Splat(c.a2)){}
  BiquadCoeffsTwo(const Biquad& a,const Biquad& b) noexcept
    :b0(Double2::Of(a.b0,b.b0)),b1(Double2::Of(a.b1,b.b1)),b2(Double2::Of(a.b2,b.b2)),a1(Double2::Of(a.a1,b.a1)),a2(Double2::Of(a.a2,b.a2)){}
};
struct BiquadStateTwo {
  Double2 z1,z2;
  static BiquadStateTwo pack(const BiquadState& a,const BiquadState& b) noexcept {
    return {Double2::Of(a.z1,b.z1),Double2::Of(a.z2,b.z2)};
  }
  static BiquadStateTwo pack(const Biquad& a,const Biquad& b) noexcept {
    return {Double2::Of(a.z1,b.z1),Double2::Of(a.z2,b.z2)};
  }
  void unpack(BiquadState& a,BiquadState& b) const noexcept {
    a.z1=z1[0];a.z2=z2[0];b.z1=z1[1];b.z2=z2[1];
  }
  void unpack(Biquad& a,Biquad& b) const noexcept {
    a.z1=z1[0];a.z2=z2[0];b.z1=z1[1];b.z2=z2[1];
  }
};
inline double runBiquad(Biquad& f,double x) noexcept {
  const double y=f.b0*x+f.z1;f.z1=f.b1*x-f.a1*y+f.z2;f.z2=f.b2*x-f.a2*y;return y;
}
KEYRA_FORCE_INLINE Double2 runBiquadTwo(const BiquadCoeffsTwo& c,BiquadStateTwo& s,Double2 x) noexcept {
  const Double2 y=math::MulAdd(s.z1,c.b0,x);
  s.z1=math::MulSub(math::MulAdd(s.z2,c.b1,x),c.a1,y);
  s.z2=math::MulSub(c.b2*x,c.a2,y);
  return y;
}
// A microphone's own circuit after what its capsule hears, one a channel.
// The model's radiation is the far field's, and its pairs are levelled flat
// against the board's radiation (designBoard), so what makes one microphone
// sound unlike another comes here: the gradient's near-field lift in the bass
// at the board's mean distance (a point source's 1 + c / (j w r), for the
// share of the pattern that is gradient), the on-axis response its maker
// publishes, and its amplifier's curvature, which at a piano's levels stays
// far under audibility except in the valve omni of the live pair.
inline const protocodus::dsp::microphones::MicrophoneParameters& micPreset(int mic) noexcept {
  namespace mics=protocodus::dsp::microphones;
  switch(mic){
    case micClose: return mics::kDpa4006A;
    case micXY: return mics::kSchoepsMk4;
    case micLive: return mics::kNeumannM150;
    case micDistant: return mics::kSchoepsMk2S;
    default: return mics::kTelefunkenElaM251E;
  }
}
void designCircuit(protocodus::dsp::microphones::Microphone& m,int mic,double distance,double,double even,double sampleRate) noexcept {
  m.Prepare(micPreset(mic),sampleRate);
  m.SetInputScale(even);
  m.SetNearField(std::max(distance,.05),soundSpeed);
  m.SetAngle(1.0);
}
}

struct Piano::Impl {
  double sampleRate=48000;
  std::unique_ptr<Tables[]> tables;
  Controls controls{};
  const Tables* table=nullptr;
  float pedal=0,bend=0;
  bool held[keyCount]{};
  bool quiet=true;
  int quietChunks=0;
  int phase=0;               // samples into the chunk
  int bankFlushPhase=0;      // 5-chunk amortized SIMD denormal flush for openStates
  float loud=0;              // the chunk's peak
  bool retuneVoices=false,retuneBank=false; // pending boundary updates
  float knocks[points]{};    // impulses waiting for the bridge, newton-samples

  Voice voices[keyCount];
  Contact contacts[keyCount];
  int contactSpan=0; // one past the last occupied slot; zero between blows
  int substeps=4;

  // The open strings and duplex scales: bankSlots modes a key.
  float bankRe[keyCount*bankSlots]{},bankIm[keyCount*bankSlots]{};
  float bankTurnRe[keyCount*bankSlots]{},bankTurnIm[keyCount*bankSlots]{};
  float bankCos[keyCount*bankSlots]{},bankSin[keyCount*bankSlots]{};
  float bankIn[keyCount*bankSlots]{},bankOut[keyCount*bankSlots]{};
  float bankOpen[keyCount*bankSlots]{},bankDamped[keyCount*bankSlots]{};
  float bankNap[keyCount*bankSlots]{};
  float bankEnd[keyCount*bankSlots]{}; // a mode's drive from its string's near end
  // What each mode's pull gives back to the bridge.
  float bankBack[keyCount*bankSlots]{},bankUpBack[keyCount*bankUpperSlots]{};
  // What a step of a string's end leaves of its modes about where they then
  // stand, t/(1-t) of their drive, t a mode's turn (renderChunk).
  float bankLagRe[keyCount*bankSlots]{},bankLagIm[keyCount*bankSlots]{};
  float bankUpLagRe[keyCount*bankUpperSlots]{},bankUpLagIm[keyCount*bankUpperSlots]{};
  // The same give-back unbent times the bridge's answer there (bridgeAnswer).
  double bankHeld[keyCount*bankSlots]{},bankUpHeld[keyCount*bankUpperSlots]{};
  float bankDamper[keyCount]{},bankApplied[keyCount]{};
  int bankSpeaking[keyCount]{};
  bool bankHasDuplex[keyCount]{};
  // Upper open-string partials (13..28) for non-duplex keys whose 12th partial
  // lies below the body's modal crossover (`table->crossover`).
  float bankUpRe[keyCount*bankUpperSlots]{},bankUpIm[keyCount*bankUpperSlots]{};
  float bankUpTurnRe[keyCount*bankUpperSlots]{},bankUpTurnIm[keyCount*bankUpperSlots]{};
  float bankUpCos[keyCount*bankUpperSlots]{},bankUpSin[keyCount*bankUpperSlots]{};
  float bankUpIn[keyCount*bankUpperSlots]{},bankUpOut[keyCount*bankUpperSlots]{};
  float bankUpOpen[keyCount*bankUpperSlots]{},bankUpDamped[keyCount*bankUpperSlots]{};
  float bankUpNap[keyCount*bankUpperSlots]{};
  float bankUpEnd[keyCount*bankUpperSlots]{};
  bool bankUpperActive[keyCount]{};
  float damperOn[keyCount]{};   // each damper's own weight on its strings, 0 off to 1
  float seatStepKey[keyCount]{},liftStepVal=0.f;
  bool bankAwake[keyCount]{},bankSpeakNonZero[keyCount]{};double bankEnergy[keyCount]{};
  float releaseVel[keyCount]{};
  // A finger sets the descent speed only while its own key-up is
  // seating the felt. A pedal taking over ends that descent. Keep
  // releaseVel independently for a hammer returning under the pedal.
  float releaseContact[keyCount]{};
  double lastPedalVal=0.;
  std::uint64_t pedalClock=0,lastPedalMoveSample=0;
  float pedalSpeedScale=1.f;
  bool pedalKnown=false;     // setPedal() has said where the pedal stands since reset()
  // This strike's share of the hammer's play (strikeTiltSpread).
  double strikeTilt=0,strikeFelt=0,strikeAt=0;float strikeShape[maxK]{}; // strikeAt: where this blow meets the string, as a share of its length
  // Plucked, the hammer still meets the string by its own shape (blowShape),
  // and each force keeps its fundamental's strength through the shape the two
  // enter by (Piano::strike).
  float blowShape[maxK]{};double blowEnters=1,pluckEnters=1;
  std::uint32_t lifts=0;     // dampers lifted since silence, which draws each whisper
  int bankPoint[keyCount]{};float bankMix[keyCount]{},bankMixHf[keyCount]{};
  double travel[points]{};   // the integral of the force on the bridge at each point
  double travelLeak=1,mobility=0;
  // The board's low band under the bridge: the same travel leaked under the
  // board's first mode instead, less the plate's, moves every point.
  double crossTravel[points]{},crossLeak=1,crossIn=0,crossOut=0,duplexTravel[points]{},duplexLeak=1;
  float cross[points][points]{};
  double bankCross[keyCount]{};
  double frameAt[points]{};  // where the string ends' travel on the frame stood
  // Sympathetic, eased to over 5 ms: twice the control.
  double answering=1,answerStep=1;
  double railRe=0,railIm=0,railTurnRe=1,railTurnIm=0; // pedal-down damper-rail thump on treble/bass bridge junction (points 11..14)
  // External stereo resonator input (DC-blocked, sanitized, lid-shaded).
  filters::OnePoleSectionPair extDc;
  double bridgeBack[points]{}; // the open strings' force on the bridge, one sample old
  // Sympathetic halo tilt + 2-stage micro-allpass (on `answered` before `boardPressure`).
  static constexpr int sympApStages=2,sympApSize=1024,sympApMask=sympApSize-1;
  static constexpr double sympApSeconds[sympApStages]{.0023,.0041};
  static constexpr float sympApCoeff=.40f;
  float sympTiltG=0,sympTiltState[points]{};
  float sympApBuf[points][sympApStages][sympApSize]{};
  int sympApAt=0,sympApDelay[points][sympApStages]{},sympHaloTail=0,sympHaloMaxTail=0;
  // Continuous velocity-tracked damper-felt lift/drop noise synthesizer.
  float pedalSmooth=0,pedalSmoothAlpha=0,wooshEnv=0,wooshTarget=0,wooshChord=0.f,wooshAttack=0,wooshRelease=0,wooshGain=0;
  Biquad wooshLo,wooshHi;
  math::Random wooshRng{0x243f6a88u};
  // Main-only damper-swish open-string micro-excitation (independent of mechBusEnabled).
  float mainWooshEnv=0,mainWooshTarget=0,mainWooshChord=0.f,mainSwishGain=0;
  Biquad mainWooshBp;
  math::Random mainWooshRng{0x13579bdfu};
  // Pedal-gated 8-line paraunitary-scattered open-harp cloud (~180 Hz - 4.2 kHz).
  static constexpr int harpLines=8,harpRingSize=8192,harpRingMask=harpRingSize-1;
  static constexpr std::size_t harpScatterStages=2,harpScatterCap=4096;
  // Actual prime lengths at the voicing rate. A new search for primes at
  // each rate moves narrow peaks across the partials under sustain.
  static constexpr int harpFrames48k[harpLines]{257,379,547,757,1013,1361,1697,2011};
  static_assert([]{
    for(int k=0;k<harpLines;++k){
      const int n=harpFrames48k[k];
      if(!isPrime(n)||n/6<=chunk||4*n>harpRingSize-chunk-2)return false;
      if(k>0&&n-harpFrames48k[k-1]<6)return false;
    }
    return true;
  }(),"open harp delays must fit and stay distinct at 8 through 192 kHz");
  int harpDelay[harpLines]{},harpAt=0;
  bool harpActive=false;
  static constexpr float harpStill=1e-10f;
  int harpQuiet=0;              // samples, in whole chunks, since a line last took in anything above harpStill
  bool harpHeard=false,harpWild=false; // since the last boundary: a line took in something above harpStill; something not finite or beyond 1e12
  float harpRing[harpLines][harpRingSize]{};
  Float4 harpLpState[2]{},harpGainNow[2]{},harpGainTarget[2]{};
  Float4 harpLoopLpA[2]{},harpLoopLpB[2]{},harpLoopLpC[2]{};
  float harpGainSlew=0.f,harpDrive=0.f,harpSympMix=0.f;
  double harpLossOpen=0.,harpLossDamp=0.;
  double harpScatterMeanDelay=0.;
  filters::BiquadCascade2 harpIn;
  reverbs::ParaunitaryScatter<harpLines,harpScatterStages> harpScatter;
  static_assert(alignof(reverbs::ParaunitaryScatter<harpLines,harpScatterStages>)<=8,
                "ParaunitaryScatter must not require >8-byte alignment (phdsp64)");
  float harpScatterStorage[harpScatterCap]{};
  float bassInertia[keyCount]{};
  // Key motion is independent of the damper and the optional action audio.
  // Only the newest contact can start this return.
  struct KeyReturn {
    const Contact* contact=nullptr;
    std::uint64_t down=0,up=0;
    int contactFrames=0;
    float compression=0;
    bool released=false;
    void lift(std::uint64_t now) noexcept {up=now;released=true;}
  };
  KeyReturn returns[keyCount]{};
  // A chunk's open strings, four keys abreast: a lane for each key, a row for
  // each mode, so that a key's pulls add up without crossing lanes.
  using OpenState=modal::SympatheticBank<1,1>::RowState;
  using OpenCoeff=modal::SympatheticBank<1,1>::RowCoeff;
  static_assert(sizeof(OpenCoeff)==80&&alignof(OpenCoeff)==4,"OpenCoeff layout");
  using OpenRowEnd=modal::SympatheticBank<1,1>::RowEndCoeff;
  struct BankGroup {int laneKey[4]{-1,-1,-1,-1};int lanes=0,rows=0,row=0,speakRows=0;bool upper=false,hasDuplex=false,duplexRows=false,allDuplex=false;};
  static constexpr int openGroups=(keyCount+3)/4+1,openRowsMost=openGroups*(bankSlots+bankUpperSlots);
  OpenState openStates[openRowsMost]{};
  OpenCoeff openCoeffs[openRowsMost]{};
  OpenRowEnd openRowEnd[openRowsMost]{};
  Float4 openFlushMin[openRowsMost]{};
  BankGroup bankGroups[openGroups]{};
  int bankGroupCount=0,bankRowCount=0;
  int keyBankGroup[keyCount]{},keyBankLane[keyCount]{};
  // Separate a sounding key's own excitation from the total. Its voice
  // already takes its own bridge loading; its speaking bank takes only the
  // other sources. Its duplex takes the whole bridge, including this key.
  struct OwnMotion {
    double travel=0,crossTravel=0;
    Biquad frame;
    double near=0;
    float bridge[chunk]{},nearEnd[chunk]{}; // how far each moves in a sample
    double moveNear(double to) noexcept {const double step=to-near;near=to;return step;}
  };
  OwnMotion ownMotion[keyCount];

  // The soundboard.
  static_assert(maxModes%8==0,"soundboard modes capacity must be divisible by 8");
  int modes=0,modesUp8=0;
  BiquadCoeffs hpCoeffs[3]{},besideHpCoeffs{},lfHpCoeffs{},lfLpCoeffs{};
  double besideLpB0=0,besideLpTop=0;
  float boardTurnRe[maxModes]{},boardTurnIm[maxModes]{};
  // Packed 8-mode-group force->mode couplings: 0..points-1 bridge, points..2*points rim.
  float boardPushK[maxModes/8][2*points+1][8]{};
  // Each microphone's left and right at full level, then what the room
  // hears (as the distant pair does), left and right.
  static constexpr int outs=2*micCount+2,roomOut=2*micCount;
  float outNow[outs][2][maxModes]{},outGoal[outs][2][maxModes]{};
  // Each microphone's level in the mix, signed by its polarity, gliding as
  // the mix did; its share of the room; and its circuit.
  float levelNow[micCount]{},levelGoal[micCount]{},roomShare[micCount]{},polarity[micCount]{1,1,1,1,1};
  bool outMoving=false;
  // How far the mix glides to its goal in a chunk: a quarter at 48 kHz, the
  // same 2.3 ms at every rate (it took a quarter a chunk at any rate, four
  // times as fast at 192 kHz).
  float slew=.25f;
  // Above the modes: each point's force, high-passed, delayed to each
  // microphone.
  struct Tap {int point,pointOffset,delay;float gain;};
  // The most taps one point holds for one output: the direct arrival, the
  // floor's, two lid stops' and the rib scatter, each read at tapReads samples.
  static constexpr int pointTaps=(hfTapsPerPoint+hfDiffuseTaps)*tapReads;
  // Where a tap is read. Its delay was set, and everything heard through it
  // fitted, on the 48 kHz grid, so that grid's delay is the tap's. At 48, 96
  // and 192 kHz it is a whole number of the host's samples. At 44.1, 88.2
  // and 176.4 kHz it falls between two, and is read there by the cubic
  // through the four samples around it (Lagrange): within 0.8 dB to 10 kHz
  // at 44.1 kHz. To 3.6.0 every tap went to the host's nearest sample, a
  // different comb of arrivals at every rate: from 9 to 16 kHz single top
  // keys stood up to 9.5 dB apart in a channel between 44.1 and 48 kHz
  // (the concert grand's distant pair; 2.6 now).
  struct TapRead {int count=0,delay[tapReads]{};double weight[tapReads]{};};
  static TapRead tapRead(double seconds,double sampleRate,int maxDelay) noexcept {
    const int grid=static_cast<int>(seconds*48000.+.5);
    const double frames=grid*sampleRate/48000.;
    const int whole=static_cast<int>(frames);
    const double part=frames-whole;
    TapRead r;
    if(part<1e-9||part>1-1e-9||whole<1||whole+2>maxDelay){
      r.count=1;r.delay[0]=std::min(maxDelay,static_cast<int>(frames+.5));r.weight[0]=1;
      return r;
    }
    const double t=part+1;
    r.count=tapReads;
    for(int k=0;k<tapReads;++k)r.delay[k]=whole-1+k;
    r.weight[0]=-(t-1)*(t-2)*(t-3)/6;
    r.weight[1]=t*(t-2)*(t-3)/2;
    r.weight[2]=-t*(t-1)*(t-3)/2;
    r.weight[3]=t*(t-1)*(t-2)/6;
    return r;
  }
  struct SharedTap {int point,pointOffset,delay;float g0,g1;};
  struct DualAdjTap {int point,pointOffset,delayHi;float gHi0,gLo0,gHi1,gLo1;};
  struct AdjTap {int point,pointOffset,delayHi;float gHi,gLo;};
  static constexpr int lineSize=2048; // physical direct/floor/lid tap delays remain 0..2047 samples (max <= 1706 at 192 kHz)
  static constexpr int besideLineSize=8192; // 4-tap diffuse cabinet delays remain 0..8191 samples (up to 192 kHz)
  // Write one block ahead without overwriting the oldest tap it can still read.
  static constexpr int lineSpan=lineSize+chunk,lineStride=lineSpan+chunk;
  static constexpr int besideMaxSpan=besideLineSize+chunk,besideMaxStride=besideMaxSpan+chunk;
  int lineAt=0,besideAt=0,besideSpan=lineSpan,besideStride=lineStride;
  Tap taps[outs][points*hfTapsPerPoint*tapReads]{};int tapCount[outs]{},tapTrebleCount[outs]{};
  // Beside the modes: each point's force through the board's filter, to
  // each microphone by the direct path, the floor, the lid and rib scatter.
  Tap tapsBeside[outs][points*hfDiffuseTaps*tapReads]{};int tapBesideCount[outs]{};
  bool pairSharedMainTaps[micCount+1]{};
  struct SinglePlan {
    static constexpr int maxMain=points*hfTapsPerPoint*tapReads;
    static constexpr int maxBeside=points*hfDiffuseTaps*tapReads;
    AdjTap adjMain[maxMain]{};int adjMainTreble=0,adjMainCount=0;
    Tap singleMain[maxMain]{};int singleMainTreble=0,singleMainCount=0;
    AdjTap adjBeside[maxBeside]{};int adjBesideCount=0;
    Tap singleBeside[maxBeside]{};int singleBesideCount=0;
  };
  struct PairPlan {
    static constexpr int maxMain=points*hfTapsPerPoint*tapReads;
    static constexpr int maxBeside=points*hfDiffuseTaps*tapReads;
    SharedTap sharedMain[maxMain]{};int sharedMainTreble=0,sharedMainCount=0;
    DualAdjTap dualAdjMain[maxMain]{};int dualAdjMainTreble=0,dualAdjMainCount=0;
    AdjTap adjMain0[maxMain]{};int adjMain0Treble=0,adjMain0Count=0;
    AdjTap adjMain1[maxMain]{};int adjMain1Treble=0,adjMain1Count=0;
    Tap singleMain0[maxMain]{};int singleMain0Treble=0,singleMain0Count=0;
    Tap singleMain1[maxMain]{};int singleMain1Treble=0,singleMain1Count=0;
    SharedTap sharedBeside[maxBeside]{};int sharedBesideCount=0;
    DualAdjTap dualAdjBeside[maxBeside]{};int dualAdjBesideCount=0;
    AdjTap adjBeside0[maxBeside]{};int adjBeside0Count=0;
    AdjTap adjBeside1[maxBeside]{};int adjBeside1Count=0;
    Tap singleBeside0[maxBeside]{};int singleBeside0Count=0;
    Tap singleBeside1[maxBeside]{};int singleBeside1Count=0;
  };
  // Direct LF piston/dipole bass-bridge onset bypass (<= 122 Hz, above dipole,
  // focused on bass bridge points p >= kTreblePoints across bodies.
  static constexpr double lfHiHz=lfFillTopHertz,lfBypassGain=.18;
  double lfBpEnergy=1.,boardHfA1=0.,boardExtra4kPower=1.;
  float lfPointNow[outs][points]{},lfPointGoal[outs][points]{};
  float pluckMuteGain=0.f;
  // High-frequency board modal-overlap decay above modesTop: 4 spatial bridge
  // zones x 4 prime Hadamard FDN lines (16 lines total).
  static_assert(ribbed::kTreblePoints==12&&points==16&&hfZones==4&&hfLinesPerZone==4,"hf zone/point layout mismatch");
  static_assert(hfRingSize>=2*chunk,"hfRing shadow region requires non-overlapping wrap and head");
  int hfAt=0,hfMinDelay=0,hfDelay[hfLines]{},hfDelayKz[hfLinesPerZone][hfZones]{};
  float hfB0Kz[hfLinesPerZone][hfZones]{},hfB1Kz[hfLinesPerZone][hfZones]{},hfPartKz[hfLinesPerZone][hfZones]{},hfA1=0,hfPowerNorm=0;
  float hfWeightedSignKz[outs][hfLinesPerZone][hfZones]{};
  static constexpr float hfSigns[outs][hfLines]{
    { 1,-1, 1,-1,  1, 1,-1,-1,  1,-1,-1, 1, -1, 1, 1,-1}, // Close L
    { 1, 1,-1,-1,  1,-1,-1, 1, -1, 1,-1, 1,  1,-1,-1, 1}, // Close R
    { 1,-1, 1,-1, -1, 1,-1, 1,  1, 1,-1,-1,  1,-1,-1, 1}, // XY L
    { 1, 1,-1,-1, -1,-1, 1, 1,  1,-1, 1,-1, -1, 1,-1, 1}, // XY R
    { 1,-1,-1, 1,  1,-1,-1, 1,  1, 1,-1,-1,  1,-1, 1,-1}, // Live L
    { 1, 1, 1, 1, -1,-1,-1,-1,  1,-1, 1,-1,  1, 1,-1,-1}, // Live R
    { 1, 1,-1,-1, -1, 1, 1,-1, -1, 1, 1,-1,  1,-1, 1,-1}, // Distant L
    {-1, 1,-1, 1, -1, 1,-1, 1,  1, 1,-1,-1,  1,-1,-1, 1}, // Distant R
    { 1, 1, 1, 1, -1,-1,-1,-1,  1,-1, 1,-1,  1, 1,-1,-1}, // Tube L
    { 1, 1, 1, 1, -1,-1,-1,-1,  1,-1, 1,-1,  1, 1,-1,-1}, // Tube R
    {-1, 1,-1, 1,  1,-1, 1,-1, -1, 1,-1, 1,  1, 1,-1,-1}, // Room L
    { 1, 1,-1,-1, -1, 1, 1,-1,  1, 1,-1,-1, -1, 1,-1, 1}, // Room R
  };
  static constexpr float hfInSign[hfLinesPerZone]{1,-1,-1,1};
  float voicing[keyCount]{};   // each key's pull on the board, evened for the mix
  float standardVoicing[keyCount]{};  // the same at the default mix, for the open strings' drive
  float pull[keyCount];        // a tool's own pull in its place; negative, none
  float pullAttackChange[keyCount]{}; // explicit first pull less the tool's settled pull
  float pullOpen[keyCount];    // with a tool's pull, its own for the open strings' drive; negative, the pull

  // The room: a feedback delay network (J.-M. Jot and A. Chaigne, "Digital
  // delay networks for designing artificial reverberators", AES 90th
  // Convention, 1991) of 32 lines mixed by a Hadamard matrix. Eight
  // lines under a Householder reflection, as 2.6.0 had, took 310 ms to grow
  // dense (normalized echo density 0.9, Abel and Huang 2006) and a knock rang
  // in them as in a spring; sixteen take 180 ms, and 130 behind three allpass
  // sections (M. R. Schroeder, "Natural sounding artificial reverberation",
  // JAES 10, 1962). Only the case's knock goes through those: with the board
  // through them too, the upright's bass partials stood 0.4 dB further from
  // the recorded ones (11.13 against 10.73 dB). 2.17.0 doubles the lines,
  // on lengths no two of which share a factor, the owner's choice by ear (D
  // of an A-D set, Docs/decisions.md): fed an impulse where the strings go
  // in, 679 of the first 50 ms' samples carry an echo where 156 did, and the
  // echoes grow dense in 140 ms where they took 210 (a replica of the
  // network, the lines' losses as 2.16's).
  static constexpr int spreadSize=4096;
  // Shared Golden-Ratio / Fibonacci concert hall parameters & glide state.
  HallDesign roomDesign{};
  // Each microphone channel's first reflections off the walls (sizeRoom): what
  // it heard directly, and each wall's delay and gain, each gliding to its
  // target with the lines.
  static constexpr int earlySize=32768;
  static_assert(earlySize==HallC::kEarlyCapacity48k*4);
  double earlyDelay[2*micCount][earlyWalls]{},earlyStep[2*micCount][earlyWalls]{},earlyGain[2*micCount][earlyWalls]{};
  double earlyTarget[2*micCount][earlyWalls]{},earlyGainStep[2*micCount][earlyWalls]{},earlyGainTarget[2*micCount][earlyWalls]{};
  struct EarlyWallTap {
    int wh;
    float w0a,w0b,w1a,w1b;
  };
  EarlyWallTap earlyTaps[2*micCount][earlyWalls]{};
  int earlyUnblendedCount[2*micCount]{},earlyTapCount[2*micCount]{},earlyMaxWhole[2*micCount]{};
  bool earlyCacheDirty=true;
  static constexpr int earlyDiffSize=1024;
  static_assert(earlyDiffSize==HallC::kEarlyDiffCapacity48k*4);
  // Each microphone's room as it stands: a coincident pair's mix of its two
  // sides, a spaced pair's pole under which its sides are alike, the case's
  // pole over its room, and their states.
  float roomOwn[micCount]{},roomCross[micCount]{},roomBond[micCount]{};
  double roomTop[micCount]{},roomTopTarget[micCount]{},roomTopStep[micCount]{};
  int roomTopGliding=0;
  enum class FadeState{idle,fadeOut};
  FadeState fadeState=FadeState::idle;
  int fadeAt=0,fadeLength=0;
  Controls pendingControls{};
  struct PendingStrike {
    bool struck=false,keyDown=false,keyUp=false,awaitStrike=false;
    float velocity=0,soft=0,downVel=0,releaseVelocity=.5f;
    float upStrikeVel=0,upHeldSec=0,upDamperContact=0;
    int refFadeAt=0,upFadeAt=0;
    std::uint32_t chance=0,downChance=0,upChance=0;
  };
  PendingStrike pendingStrikes[keyCount]{};
  bool hasPendingStrikes=false;
  struct PendingRelease {
    bool active=false;
    std::uint64_t at=0,minAt=0,releaseAt=0;
    float strikeVel=0,heldSec=0,damperContact=0,releaseVel=.5f;
    std::uint32_t chance=0;
  };
  PendingRelease scheduledReleases[keyCount]{};
  int pendingReleaseCount=0;
  bool fadeTimingActive[keyCount]{};
  std::uint64_t fadeLag=0,fadeBaseLag=0;
  float cachedMechanics=-1.f,cachedStrikeMechanicsGain=0.f;
  void syncStrikeMechanicsGain() noexcept {
    if(controls.mechanics!=cachedMechanics){
      cachedMechanics=controls.mechanics;
      cachedStrikeMechanicsGain=strikeMechanicsGain(controls.mechanics);
    }
  }
  void clearPendingStrikes() noexcept {
    if(!hasPendingStrikes)return;
    for(auto& ps:pendingStrikes)ps=PendingStrike{};
    hasPendingStrikes=false;
  }
  void clearFadeTiming() noexcept {
    std::fill_n(fadeTimingActive,keyCount,false);
    fadeLag=0;fadeBaseLag=0;
  }
  void maybeResetFadeLag() noexcept {
    if(pendingReleaseCount!=0)return;
    for(bool active:fadeTimingActive)if(active)return;
    if(hasPendingStrikes)return;
    fadeLag=0;fadeBaseLag=0;
  }
  void clearScheduledRelease(int key) noexcept {
    if(scheduledReleases[key].active){scheduledReleases[key].active=false;--pendingReleaseCount;}
    fadeTimingActive[key]=false;
  }
  void raiseFadeLag(std::uint64_t neededLag) noexcept {
    if(neededLag<=fadeLag)return;
    fadeLag=neededLag;
    for(auto& sr:scheduledReleases)
      if(sr.active){sr.at=std::max(sr.at,sr.releaseAt+fadeLag);sr.minAt=std::max(sr.minAt,sr.at);}
  }
  void recomputeFadeOutLag() noexcept {
    std::uint64_t lag=fadeBaseLag;
    const std::uint64_t finishClock=pedalClock+static_cast<std::uint64_t>(std::max(0,fadeLength-fadeAt));
    const std::uint64_t fadeBaseClock=pedalClock>=static_cast<std::uint64_t>(fadeAt)
        ?pedalClock-static_cast<std::uint64_t>(fadeAt):0;
    for(int k=0;k<keyCount;++k){
      const auto& ps=pendingStrikes[k];
      if(!ps.keyUp||!(ps.struck||ps.keyDown))continue;
      const std::uint64_t relClock=fadeBaseClock+static_cast<std::uint64_t>(ps.upFadeAt);
      const std::uint64_t downDelay=ps.keyDown?static_cast<std::uint64_t>(keyDownDelaySamples(ps.downVel,sampleRate)):0;
      const std::uint64_t floorAt=finishClock+downDelay+1;
      if(floorAt>relClock)lag=std::max(lag,floorAt-relClock);
    }
    for(const auto& sr:scheduledReleases)
      if(sr.active&&sr.minAt>sr.releaseAt)lag=std::max(lag,sr.minAt-sr.releaseAt);
    fadeLag=lag;
    for(auto& sr:scheduledReleases)
      if(sr.active)sr.at=std::max(sr.minAt,sr.releaseAt+fadeLag);
  }
  bool mechBusEnabled=false;
  void scheduleRelease(int key,std::uint64_t releaseClock,std::uint64_t floorClock,std::uint64_t targetClock,
                       float strikeVel,float heldSec,float damperContact,std::uint32_t chance,float rv) noexcept {
    auto& sr=scheduledReleases[key];
    if(!sr.active){sr.active=true;++pendingReleaseCount;}
    sr.releaseAt=releaseClock;sr.minAt=floorClock;sr.at=targetClock;sr.strikeVel=strikeVel;sr.heldSec=heldSec;
    sr.damperContact=damperContact;sr.chance=chance;sr.releaseVel=rv;
    if(controls.mechanics>0.f||mechBusEnabled)wake();
  }
  static double sum4XorShift32(std::uint32_t& state) noexcept {
    double sum=0;
    for(int k=0;k<4;++k){state=math::XorShift32(state);sum+=state*(1./4294967296.)-.5;}
    return sum;
  }
  static double actionSpread(std::uint32_t chance) noexcept {
    if(!chance)return 1.;
    return math::Pow(10.,(1.5*sum4XorShift32(chance))/20.);
  }
  static int keyDownDelaySamples(double velocity,double sampleRate) noexcept {
    return static_cast<int>(math::Lround(mix(.010,.002,clamp(velocity,0.,1.))*sampleRate));
  }
  void emitKeyUp(int key,float strikeVelocity,float heldSeconds,float damperContact,
                 std::uint32_t chance,float rv) noexcept {
    // A body change can delay both the hammer and the key-up. Start return
    // on that same timeline. A cancelled release never lifts this key.
    returns[key].lift(pedalClock);
    if(!(controls.mechanics>0.f||mechBusEnabled))return;
    const double v=clamp(static_cast<double>(strikeVelocity),0.,1.);
    const double dc=clamp(static_cast<double>(damperContact),0.,1.);
    // 2 dB per second held (ln(10)/10 = 0.2302585).
    const double fade=math::Exp(-.2302585*clamp(static_cast<double>(heldSeconds),0.,8.));
    const double m=actionSpread(chance);
    const bool damped=dc>0.&&key<table->design.undamped;
    int place;float share;placeOfKey(key,place,share);
    const double releaseGain=mix(.65,1.35,rv);
    const double velTrack=.20+.80*v*v;
    const double rimImp=damped?-m*releaseGain*.0049*dc*velTrack*fade*sampleRate:0.;
    const double keyRet=(.15+.85*v*v)*fade;
    const double damperWeight=damped?dc*(1.-.45*clamp(key/66.,0.,1.))*velTrack*fade:0.;
    const double airAmp=m*releaseGain*(.0336*keyRet+.0392*damperWeight)*(table->design.upright?1.1:1.);
    const double thumpHz=damped?mix(95.,155.,clamp(key/66.,0.,1.)):220.;
    const double woodHz=damped?mix(240.,480.,key/(keyCount-1.)):mix(460.,680.,key/(keyCount-1.));
    const double feltHz=damped?1200.:2500.;
    const std::uint32_t seed=chance^(static_cast<std::uint32_t>(key+1)*2246822519u)^0x9e3779b9u;
    spawnAction(place,share,.20f,0,rimImp,thumpHz,woodHz,1.5,.9,feltHz,1.2,damped?.95:.75,airAmp,.008,seed);
    if(damped){
      const double liveRms=liveStringRms(voices[key]);
      if(liveRms>1e-2){
        const double u=key/(keyCount-1.);
        const double brush=m*dc*mix(.75,1.25,rv)*clamp(liveRms/25.,0.,1.)*.063*(table->design.upright?1.1:1.);
        spawnAction(place,share,.20f,0,0.,thumpHz,woodHz,1.5,.25,mix(650.,2200.,u),1.6,1.,brush,mix(.030,.012,u),seed^0x632be5abu);
      }
    }
  }
  // Each receiver path needs its own history: piano voicing precedes the
  // board, its radiation and reflections, and each microphone's nonlinear
  // circuit. The hammer, strings, sympathetic bank and case are shared.
  using EarlyHistory=float[2*micCount][earlySize+chunk+1];
  EarlyHistory mixEarly{},stemEarly{};
  struct Radiation {
    float boardRe[maxModes]{},boardIm[maxModes]{};
    BiquadState highpass[points][3]{},besideHp[points]{};
    double besideLp[points]{};
    float line[points*lineStride]{},lineBeside[points*besideMaxStride]{},lineStruck[ribbed::kBassPoints*lineStride]{};
    float* lineRow(int p) noexcept {return line+p*lineStride;}
    const float* lineRow(int p) const noexcept {return line+p*lineStride;}
    float* lineBesideRow(int p,int stride) noexcept {return lineBeside+p*stride;}
    const float* lineBesideRow(int p,int stride) const noexcept {return lineBeside+p*stride;}
    float* lineStruckRow(int b) noexcept {return lineStruck+b*lineStride;}
    const float* lineStruckRow(int b) const noexcept {return lineStruck+b*lineStride;}
    float pressure[outs][chunk]{},roomPressure[2*micCount][chunk]{};
    HallTank roomTank{};
    float earlyDiffBuf[2*micCount][earlyDiffSize]{};
    float roomBondState[micCount][3]{},roomTopState[micCount][2]{};
    float earlyShelfIn[2*micCount]{},earlyShelfState[2*micCount]{};
    float hfRing[hfLinesPerZone][hfZones][hfRingSize+chunk]{},hfIn[hfLinesPerZone][hfZones]{},hfState[hfLinesPerZone][hfZones]{};
    float hfPartIn[hfLinesPerZone][hfZones]{},hfPartOut[hfLinesPerZone][hfZones]{}; // each line's part of a sample: its allpass's last input and output
    BiquadState hfInputHp[hfZones][2]{};
    BiquadState lfHp[outs]{},lfLp[outs]{};
    protocodus::dsp::microphones::Microphone circuit[micCount][2]{};
    bool computed[micCount]{};
    int bassHistory=0;
    void clear(int besideFloats=points*besideMaxStride) noexcept {
      math::MemSet(boardRe,0,sizeof(boardRe));math::MemSet(boardIm,0,sizeof(boardIm));
      math::MemSet(line,0,sizeof(line));
      math::MemSet(lineBeside,0,static_cast<std::size_t>(besideFloats)*sizeof(float));
      math::MemSet(lineStruck,0,sizeof(lineStruck));bassHistory=0;
      roomTank.Clear();
      math::MemSet(roomBondState,0,sizeof(roomBondState));math::MemSet(roomTopState,0,sizeof(roomTopState));
      math::MemSet(earlyShelfIn,0,sizeof(earlyShelfIn));math::MemSet(earlyShelfState,0,sizeof(earlyShelfState));
      math::MemSet(earlyDiffBuf,0,sizeof(earlyDiffBuf));
      math::MemSet(hfRing,0,sizeof(hfRing));math::MemSet(hfIn,0,sizeof(hfIn));math::MemSet(hfState,0,sizeof(hfState));
      math::MemSet(hfPartIn,0,sizeof(hfPartIn));math::MemSet(hfPartOut,0,sizeof(hfPartOut));
      math::MemSet(highpass,0,sizeof(highpass));
      math::MemSet(hfInputHp,0,sizeof(hfInputHp));
      math::MemSet(besideHp,0,sizeof(besideHp));
      math::MemSet(besideLp,0,sizeof(besideLp));
      math::MemSet(lfHp,0,sizeof(lfHp));
      math::MemSet(lfLp,0,sizeof(lfLp));
      for(auto& pair:circuit)for(auto& c:pair)c.Clear();
      for(bool& was:computed)was=false;
    }
    void flushTiny(int modes,float still,int firstMic,int endMic) noexcept {
      for(int k=0;k<modes;++k)if(fastAbsf(boardRe[k])+fastAbsf(boardIm[k])<still)boardRe[k]=boardIm[k]=0;
      for(auto& point:highpass)for(auto& stage:point){if(fastAbs(stage.z1)<still)stage.z1=0;if(fastAbs(stage.z2)<still)stage.z2=0;}
      for(auto& zone:hfInputHp)for(auto& stage:zone){if(fastAbs(stage.z1)<still)stage.z1=0;if(fastAbs(stage.z2)<still)stage.z2=0;}
      for(auto& stage:besideHp){if(fastAbs(stage.z1)<still)stage.z1=0;if(fastAbs(stage.z2)<still)stage.z2=0;}
      for(double& x:besideLp)if(fastAbs(x)<still)x=0;
      for(int m=firstMic;m<endMic;++m){
        if(!computed[m])continue;
        for(float& x:roomBondState[m])if(fastAbsf(x)<still)x=0;
        for(float& x:roomTopState[m])if(fastAbsf(x)<still)x=0;
        for(int ch=0;ch<2;++ch){
          const int c=2*m+ch;
          if(fastAbsf(earlyShelfIn[c])<still)earlyShelfIn[c]=0;
          if(fastAbsf(earlyShelfState[c])<still)earlyShelfState[c]=0;
          if(fastAbs(lfHp[c].z1)<still)lfHp[c].z1=0;
          if(fastAbs(lfHp[c].z2)<still)lfHp[c].z2=0;
          if(fastAbs(lfLp[c].z1)<still)lfLp[c].z1=0;
          if(fastAbs(lfLp[c].z2)<still)lfLp[c].z2=0;
        }
        circuit[m][0].FlushTiny(still);
        if(m!=micTube)circuit[m][1].FlushTiny(still);
      }
      for(int c=roomOut;c<outs;++c){
        if(fastAbs(lfHp[c].z1)<still)lfHp[c].z1=0;
        if(fastAbs(lfHp[c].z2)<still)lfHp[c].z2=0;
        if(fastAbs(lfLp[c].z1)<still)lfLp[c].z1=0;
        if(fastAbs(lfLp[c].z2)<still)lfLp[c].z2=0;
      }
      roomTank.FlushTiny(still);
      for(auto& row:hfIn)for(float& x:row)if(fastAbsf(x)<still)x=0;
      for(auto& row:hfState)for(float& x:row)if(fastAbsf(x)<still)x=0;
      for(auto& row:hfPartIn)for(float& x:row)if(fastAbsf(x)<still)x=0;
      for(auto& row:hfPartOut)for(float& x:row)if(fastAbsf(x)<still)x=0;
    }
  };
  // Each direct pair has its own solo-calibrated force, board and room.
  // Only receivers that have been connected since silence need advancing.
  static constexpr int mainReceiver=micCount;
  Radiation radiation[micCount+1];
  // A stem can follow the mix until the first different bridge input or
  // first missed block. Only clearing both receivers restores that history.
  bool sameBoard[micCount]{};
  float stemVoicing[micCount][keyCount]{};
  // What the softest blow's voicing adds to a key's pull, less one, in the
  // mix and in each pair alone (mixMics).
  float softVoicing[keyCount]{},stemSoftVoicing[micCount][keyCount]{};
  int softVoicedBody=-1;       // the piano stemSoftVoicing stands for
  struct AttackCalibration {float change,unshapedPower;};
  AttackCalibration attackVoicing[micCount][keyCount]{};
  float mixAttackChange[keyCount]{};
  bool hasAttack[keyCount]{};
  int attackFrames=0;
  float spreadLine[roomSpreads][spreadSize]{};
  int spreadDelay[roomSpreads]{};
  Float4 rimModalIn[maxModes/8][2][chunk]{};
  float casePulse[points+1]{},caseLow[points+1]{},caseLowPole=0;
  int catchIn[keyCount]{},catches=0;  // samples until a key's hammer is caught (-1: none), and how many wait
  float catchPush[keyCount]{};        // newtons for one sample
  double catchAt[keyCount][4]{};      // each catch's push, four-pole smoothed, newtons
  double casePole=0;
  static constexpr int airLineSize=2048,airSpan=airLineSize+chunk,airStride=airSpan+chunk;
  static_assert(lineSpan>=2*chunk&&airSpan>=2*chunk,"shadow rings require non-overlapping wrap and head regions");
  struct AirTap {int pointOffset=0,delay=0;float gain=0;};
  AirTap airTaps[outs][points*4]{};
  int airTapCount[outs]{};
  float airRing[points*airStride]{},roomAirRing[points*airStride]{},pureMechAirRing[points*airStride]{};
  float* airRow(int p) noexcept {return airRing+p*airStride;}
  const float* airRow(int p) const noexcept {return airRing+p*airStride;}
  float* roomAirRow(int p) noexcept {return roomAirRing+p*airStride;}
  const float* roomAirRow(int p) const noexcept {return roomAirRing+p*airStride;}
  float* pureMechAirRow(int p) noexcept {return pureMechAirRing+p*airStride;}
  const float* pureMechAirRow(int p) const noexcept {return pureMechAirRing+p*airStride;}
  int airAt=0,airTail=0,pureMechAirTail=0;
  bool airActive=false,pureMechAirActive=false;
  float mechBoardRe[maxModes]{},mechBoardIm[maxModes]{};
  float pureMechBoardRe[maxModes]{},pureMechBoardIm[maxModes]{};
  float mechLpState[2*micCount]{},pureMechLpState[2]{},mechLpAlpha[micCount]{};
  bool mechBoardActive=false,pureMechBoardActive=false;
  float agraffeLp[points]{};
  double agraffePole=0;
  double bloomLpG=0,bloomBandG=0,bloomHpG=0;
  float bloomAtt=0,bloomAttA=0,bloomRel=0,bloomRelA=0;
  static constexpr int actionSlots=24;
  struct ShankVoice {
    bool active=false;int key=0,age=0,place=0;float share=0;
    float in1=0,in2=0,out1=0,out2=0,rimScale=0,airScale=0;
    double re1=0,im1=0,tr1=1,ti1=0,re2=0,im2=0,tr2=1,ti2=0;
    float pending[chunk]{};
  };
  struct FeltBurst {
    bool active=false;int key=0,age=0,place=0;float share=0;
    float loGain=0,hiGain=0,rimScale=0,airScale=0,pluckRimScale=0,pluckAirScale=0,env=0,envDecay=0;
    Biquad bpLo,bpHi;math::Random rng{1};
    float drive[chunk]{};
  };
  struct ActionBurst {
    bool active=false,fired=false;int age=0,place=0,delay=0;float share=0,wholeShare=0;
    float woodGain=0,feltGain=0,airScale=0,env=0,envDecay=0;
    double thump1=0,thump2=0,thumpPole=0,rimImpulse=0;
    Biquad woodBp,feltBp;math::Random rng{1};
  };
  ShankVoice shankPool[keyCount];
  FeltBurst feltPool[keyCount];
  ActionBurst actionPool[actionSlots];
  static void placeOfKey(int key,int& place,float& share) noexcept {
    const double at=clamp(key/(keyCount-1.),0.,1.)*(points-1);
    place=std::min(points-2,static_cast<int>(at));
    share=static_cast<float>(at-place);
  }
  ActionBurst& claimAction() noexcept {
    int best=-1;
    for(int i=0;i<actionSlots;++i){
      if(!actionPool[i].active)return actionPool[i];
      if(best<0||(actionPool[i].fired&&!actionPool[best].fired)
         ||(actionPool[i].fired==actionPool[best].fired&&actionPool[i].age>actionPool[best].age))
        best=i;
    }
    return actionPool[best];
  }
  void spawnAction(int place,float share,float wholeShare,int delaySamples,double rimImpulse,double thumpHz,
                   double woodHz,double woodQ,double woodGain,double feltHz,double feltQ,double feltGain,
                   double airScale,double decaySec,std::uint32_t seed) noexcept {
    ActionBurst& ab=claimAction();
    ab=ActionBurst{};
    ab.active=true;ab.fired=false;ab.age=0;ab.delay=std::max(0,delaySamples);
    ab.place=place;ab.share=share;ab.wholeShare=wholeShare;
    ab.rimImpulse=rimImpulse;ab.thumpPole=1.-math::Exp(-2*pi*thumpHz/sampleRate);
    ab.woodBp=filters::Design(Shape::BandPass,woodHz,woodQ,0.,sampleRate);
    ab.feltBp=filters::Design(Shape::BandPass,feltHz,feltQ,0.,sampleRate);
    ab.woodGain=static_cast<float>(woodGain);ab.feltGain=static_cast<float>(feltGain);
    // White noise through a band fixed in hertz carries power in proportion
    // to the band over the rate, so the noise's gains (here and the felt's)
    // take sqrt(rate/48 kHz): without it the bursts fell 2 to 3 dB at 96 kHz
    // and 4.5 to 5.3 dB at 192 kHz.
    ab.airScale=static_cast<float>(airScale*math::Sqrt(sampleRate/48000.));
    ab.envDecay=static_cast<float>(math::Exp(-1./(std::max(decaySec,5e-4)*sampleRate)));
    if(!seed)seed=0x6d2b79f5u;
    ab.rng=math::Random(seed);
    wake();
  }
  bool frameRings=false;              // through this chunk: decided at its boundary, or by a blow in it
  Biquad frameTravel[points];    // the blow to the string ends' travel at each keyboard place, metres
  filters::BiquadCascade2 frameKnock[points];  // the blow's lean on the capo bar to the edge's places, above knockHertz
  filters::BiquadCascade2 trebleWood; // 65-320 Hz grand treble capo-to-soundboard wood impulse
  filters::BiquadCascade2 capoWood; // 280-900 Hz top-octave woody case/capo body

  // The ideal string's pitch against the key's in equal temperament: the
  // string's stiffness raises its first partial, which is the one tuned.
  // A bend or a sample rate that would put a key's first partial past what
  // the rate can carry holds it there: a string turning more than half a
  // circle a step has no stable contact with its hammer.
  double tuningRatio(const KeyData& key,int index,double bend) const noexcept {
    const double cents=controls.stretch*key.stretchCents+key.tunedCents+temperamentCents(controls.temperament,index);
    const double ratio=controls.tuning/440.*math::Pow(2.,cents/1200.+bend/12.)/math::Sqrt(1+key.inharmonicity);
    return std::min(ratio,.45*sampleRate/(key.hertz*key.ratio[0]));
  }
  double tuningRatio(const KeyData& key,int index) const noexcept {return tuningRatio(key,index,bend);}
  // How far a unison's strings stand apart, in cents for one deviation: at
  // Detune 1, 6 cents up to B3, narrowing to half that from C5 up. A tuner
  // sets a unison by its beats, which the same cents make faster up the
  // keyboard. With the full spread everywhere the Salamander grand's first
  // partials from C5 up stood 7 to 8 dB over the recorded ones 1 to 1.5 s
  // after the blow (1.0 and 1.4 with this), and on four layers its partials'
  // decay stood 3.89 dB/s from the recorded on the unfitted notes, 3.36 with
  // this; narrowed on to 0.3 or all the way as 250/f, 3.52 and 3.36 with the
  // top octaves' sustain 0.8 dB further off. The upright keeps the full
  // spread: narrowed like the grand's, the decay of the notes it is fitted
  // on stood 4.95 dB/s from the Helsinki upright's where it stands 4.54.
  double unisonSpread(const KeyData& key) const noexcept {
    // Grands add gentle Detune-scaled treble unison shimmer above C5 without disturbing
    // Detune=0 intonation. Pinned to 2.0 against Salamander Grand C5-C8 decay/sustain
    // (train/dev decay_db_s 4.45/4.09 -> 4.00/3.68 dB/s, sustain_db 7.98/7.34 -> 7.84/7.18 dB
    // at +0.12/+0.17c tuning_cents) and C7..C8 peak scans: 3.2x produced 3.5-5.7c double
    // peaks while 1.35-1.6x starved MIDI 90/105 sustain; 2.0x holds 1.4-2.2c at Detune=0.3.
    const double det=6*controls.detune*controls.detune;
    const double scale=table->design.upright?1:clamp(250/key.hertz,.5,1);
    const double trebleShimmer=table->design.upright?1.:mix(1.,2.0,cosineRamp((key.hertz-520.)/2000.));
    // Strings tuned closer than the bridge couples them lock to one pitch and
    // give it their sound together (Weinreich 1977), and the panel couples a
    // treble unison up to three times as strongly as the ribbed plate did
    // (ribHertz, panelTakes): at the same cents the upright's treble unisons
    // locked. Its spread was set on the Helsinki upright on the ribbed plate
    // (above), so it keeps its width against what the bridge couples and
    // grows as the panel takes the first partial faster. With the cents kept
    // (3.6.0 before this) the Helsinki's notes outside the fitted ones stood
    // 5.98 dB/s from the recorded decay, 10.03 dB in sustain and 6.02 in
    // envelope (3.5.2: 5.03, 9.32, 5.03); with this 4.08, 9.31 and 4.86, the
    // fitted notes within 0.1 of where they were but for the treble's decay
    // (4.79 to 5.34 dB/s; 3.5.2 5.08) and tuning (1.90 to 1.54 cents). The
    // grands keep their cents: with the same growth the Salamander's treble
    // stood 6.85 dB/s from the recorded decay where it stands 5.19, and
    // 13.39 dB in sustain for 12.19.
    const double locked=table->design.upright?std::max(1.f,key.panelTakes[0]):1.;
    return (det*scale*trebleShimmer+.15*scale)*locked;
  }
  // The strings' own loss for a partial at w rad/s, 1/s. Old strings lose
  // their upper partials, wound ones most: at full Age the loss that grows
  // with frequency is 60 times a new plain string's and 120 times a new
  // wound one's, a voiced range and no measurement (2.21.0, the owner's
  // choice by ear, 2026-11-16). At 6 and 11 times (to 2.20.0) a note's first
  // quarter second lost 2 dB at 2 kHz and the control was heard only on
  // notes held longer; now it loses 6 to 19 dB there.
  double keyAgeLossScale(const KeyData& key) const noexcept {
    const double age=controls.age;
    return age==0.?1.:math::Pow(key.wound?120.:60.,age);
  }
  double stringLoss(const KeyData& key,double w,double ageScale) const noexcept {
    const double age=controls.age;
    const double over=std::max(0.,w/(2000*pi)-key.hertz/1000);
    return key.loss1*(1+.8*age)+(key.loss2*over+key.loss3*w*w)*ageScale;
  }
  static int planeLength(const Voice& v,int plane) noexcept {
    if(plane==0)return v.sounding;
    if(plane<3)return plane<v.strings?std::min(v.sounding,v.apart):0;
    return plane-3<v.strings?std::min(v.sounding,v.across):0;
  }
  static int twoPoleStart0(const Voice& v) noexcept {
    return std::min(v.sounding,v.twoPole0);
  }
  static int twoPoleStartAcross(const Voice& v,int across) noexcept {
    return std::min(across,v.twoPoleAcross);
  }
  static void enterTwoPole(const Voice& v,StringMotion& motion) noexcept {
    if(motion.twoPole)return;
    const int n=v.sounding,s0=twoPoleStart0(v);
    const int across=std::min(n,v.across),sa=twoPoleStartAcross(v,across);
    const auto enterRange=[&](int o,int k0,int k1) noexcept {
      const Float4 half=Float4::Splat(.5f);
      int k=k0;
      for(;k+4<=k1;k+=4){
        const Float4 ti=o==0?(Float4::Load(v.turnIm+k)-Float4::Load(v.couplingIm+k)):Float4::Load(v.turnIm+o+k);
        const Float4 br=Float4::Load(v.bridge+k);
        const Float4 re=Float4::Load(motion.re+o+k),im=Float4::Load(motion.im+o+k);
        (br*math::MulAdd(ti*re,half*Float4::Load(v.a1+o+k),im)).Store(motion.re+o+k);
        (br*im).Store(motion.im+o+k);
      }
      for(;k<k1;++k){
        const float ti=o==0?v.turnIm[k]-v.couplingIm[k]:v.turnIm[o+k];
        const float br=v.bridge[k];
        motion.re[o+k]=br*(ti*motion.re[o+k]+.5f*v.a1[o+k]*motion.im[o+k]);
        motion.im[o+k]=br*motion.im[o+k];
      }
    };
    enterRange(0,s0,n);
    for(int plane=3;plane<3+v.strings;++plane)enterRange(planeStart[plane],sa,across);
    motion.twoPole=true;
  }
  static void exitTwoPole(const Voice& v,StringMotion& motion) noexcept {
    if(!motion.twoPole)return;
    const int n=v.sounding,s0=twoPoleStart0(v);
    const int across=std::min(n,v.across),sa=twoPoleStartAcross(v,across);
    const auto exitRange=[&](int o,int k0,int k1) noexcept {
      const Float4 one=Float4::Splat(1.f),half=Float4::Splat(.5f);
      int k=k0;
      for(;k+4<=k1;k+=4){
        const Float4 br=Float4::Load(v.bridge+k);
        const Float4 ti=o==0?(Float4::Load(v.turnIm+k)-Float4::Load(v.couplingIm+k)):Float4::Load(v.turnIm+o+k);
        if(fastAbsf(br[0])>1e-12f&&fastAbsf(br[1])>1e-12f&&fastAbsf(br[2])>1e-12f&&fastAbsf(br[3])>1e-12f
           &&fastAbsf(ti[0])>1e-12f&&fastAbsf(ti[1])>1e-12f&&fastAbsf(ti[2])>1e-12f&&fastAbsf(ti[3])>1e-12f){
          const Float4 invBr=one/br;
          const Float4 im=Float4::Load(motion.im+o+k)*invBr,reNext=Float4::Load(motion.re+o+k)*invBr;
          im.Store(motion.im+o+k);
          ((reNext-half*Float4::Load(v.a1+o+k)*im)/ti).Store(motion.re+o+k);
        }else{
          for(int j=k;j<k+4;++j){
            const float brj=v.bridge[j],invBr=fastAbsf(brj)>1e-12f?1.f/brj:0.f;
            const float im=motion.im[o+j]*invBr,reNext=motion.re[o+j]*invBr;
            motion.im[o+j]=im;
            const float tij=o==0?v.turnIm[j]-v.couplingIm[j]:v.turnIm[o+j];
            motion.re[o+j]=fastAbsf(tij)>1e-12f?(reNext-.5f*v.a1[o+j]*im)/tij:0.f;
          }
        }
      }
      for(;k<k1;++k){
        const float br=v.bridge[k],invBr=fastAbsf(br)>1e-12f?1.f/br:0.f;
        const float im=motion.im[o+k]*invBr,reNext=motion.re[o+k]*invBr;
        motion.im[o+k]=im;
        const float ti=o==0?v.turnIm[k]-v.couplingIm[k]:v.turnIm[o+k];
        motion.re[o+k]=fastAbsf(ti)>1e-12f?(reNext-.5f*v.a1[o+k]*im)/ti:0.f;
      }
    };
    exitRange(0,s0,n);
    for(int plane=3;plane<3+v.strings;++plane)exitRange(planeStart[plane],sa,across);
    motion.twoPole=false;
  }
  void leaveTwoPole(int key) noexcept {
    Voice& v=voices[key];
    if(v.twoPole)exitTwoPole(v,v);
    for(int j=0;j<contactSpan;++j){
      auto& contact=contacts[j];
      if(contact.key==key&&contact.attackLeft&&contact.attack.twoPole)exitTwoPole(v,contact.attack);
    }
  }
  // One string's stretch over its swing, as the rise in pitch it gives.
  static float glideOf(const Voice& v) noexcept {
    float sum=0,together=0;
    const int own=v.strings>1?std::min(v.sounding,v.apart):v.sounding;
    const int s0=v.twoPole?twoPoleStart0(v):v.sounding;
    const int ownCplx=std::min(own,s0);
    for(int k=0;k<ownCplx;++k)sum+=(k+1)*(k+1)*(v.re[k]*v.re[k]+v.im[k]*v.im[k]);
    for(int k=ownCplx;k<own;++k){
      const float br=v.bridge[k],invBr=fastAbsf(br)>1e-12f?1.f/br:0.f;
      const float im=v.im[k]*invBr,reNext=v.re[k]*invBr;
      const float ti=v.turnIm[k]-v.couplingIm[k];
      const float re=fastAbsf(ti)>1e-12f?(reNext-.5f*v.a1[k]*im)/ti:0.f;
      sum+=(k+1)*(k+1)*(re*re+im*im);
    }
    // Above `apart` plane 0 is the strings' sum: one string swings a
    // strings' share of it. Taken whole, those partials counted four times
    // on a pair and nine times on three strings.
    for(int k=own;k<s0;++k)together+=(k+1)*(k+1)*(v.re[k]*v.re[k]+v.im[k]*v.im[k]);
    for(int k=std::max(own,s0);k<v.sounding;++k){
      const float br=v.bridge[k],invBr=fastAbsf(br)>1e-12f?1.f/br:0.f;
      const float im=v.im[k]*invBr,reNext=v.re[k]*invBr;
      const float ti=v.turnIm[k]-v.couplingIm[k];
      const float re=fastAbsf(ti)>1e-12f?(reNext-.5f*v.a1[k]*im)/ti:0.f;
      together+=(k+1)*(k+1)*(re*re+im*im);
    }
    return std::min(glideMost,v.glidePerEnergy*(sum+together/(v.strings*v.strings)));
  }
  void applyDamper(Voice& v,int index) noexcept {
    leaveTwoPole(index);
    const KeyData& key=table->keys[index];
    const float d=v.damper;
    // The damper felt presses perpendicular to the vertical plane and
    // grazes the across-the-bridge polarization, leaving an aftersound.
    const float acrossDamper=v.acrossDamper;
    const int nVert=v.sounding,nAcross=std::min(nVert,v.across);
    alignas(16) float gVertBuf[maxK],gAcrossBuf[maxKh],liftBuf[maxK];
    const float* gVert=nullptr;
    if(d<=0.f)gVert=v.open;
    else if(d>=1.f)gVert=v.damped;
    else{
      float dCore=0.f,dSpan=0.f;damperEngageTerms(d,dCore,dSpan);
      const Float4 vCore=Float4::Splat(dCore),vSpan=Float4::Splat(dSpan);
      int k=0;
      for(;k+4<=nVert;k+=4){
        const Float4 op=Float4::Load(v.open+k),dm=Float4::Load(v.damped+k);
        math::MulAdd(op,dm-op,math::MulAdd(vCore,vSpan,Float4::Load(v.napWeight+k))).Store(gVertBuf+k);
      }
      for(;k<nVert;++k)gVertBuf[k]=v.open[k]+(v.damped[k]-v.open[k])*(dCore+dSpan*v.napWeight[k]);
      gVert=gVertBuf;
    }
    const float* gAcross=nullptr;
    if(d<=0.f)gAcross=v.acrossOpen;
    else if(acrossDamper==1.f&&d>=1.f)gAcross=v.damped;
    else if(acrossDamper==1.f&&key.acrossLossScale==1.)gAcross=gVert;
    else if(acrossDamper==1.f){
      float dCore=0.f,dSpan=0.f;damperEngageTerms(d,dCore,dSpan);
      const Float4 vCore=Float4::Splat(dCore),vSpan=Float4::Splat(dSpan);
      int k=0;
      for(;k+4<=nAcross;k+=4){
        const Float4 op=Float4::Load(v.acrossOpen+k),dm=Float4::Load(v.damped+k);
        math::MulAdd(op,dm-op,math::MulAdd(vCore,vSpan,Float4::Load(v.napWeight+k))).Store(gAcrossBuf+k);
      }
      for(;k<nAcross;++k)gAcrossBuf[k]=v.acrossOpen[k]+(v.damped[k]-v.acrossOpen[k])*(dCore+dSpan*v.napWeight[k]);
      gAcross=gAcrossBuf;
    }else{
      const float dA=d*acrossDamper;
      if(dA>=1.f)gAcross=v.damped;
      else{
        float aCore=0.f,aSpan=0.f;damperEngageTerms(dA,aCore,aSpan);
        const Float4 vCore=Float4::Splat(aCore),vSpan=Float4::Splat(aSpan);
        int k=0;
        for(;k+4<=nAcross;k+=4){
          const Float4 op=Float4::Load(v.acrossOpen+k),dm=Float4::Load(v.damped+k);
          math::MulAdd(op,dm-op,math::MulAdd(vCore,vSpan,Float4::Load(v.napWeight+k))).Store(gAcrossBuf+k);
        }
        for(;k<nAcross;++k)gAcrossBuf[k]=v.acrossOpen[k]+(v.damped[k]-v.acrossOpen[k])*(aCore+aSpan*v.napWeight[k]);
        gAcross=gAcrossBuf;
      }
    }
    const bool hasGlide=v.glide!=0.f;
    if(hasGlide){
      const Float4 vGlide=Float4::Splat(v.glide);
      int k=0;
      for(;k+4<=nVert;k+=4)(vGlide*Float4::Load(v.lift+k)).Store(liftBuf+k);
      for(;k<nVert;++k)liftBuf[k]=v.glide*v.lift[k];
    }
    const auto fillPlane=[&](auto hasGlideTag,auto computeTwoPoleTag,auto hasSelfTag,auto plane0Tag,
                             int o,int k0,int k1,const float* gArr,float selfScale) noexcept {
      constexpr bool useGlide=decltype(hasGlideTag)::value;
      constexpr bool doTwoPole=decltype(computeTwoPoleTag)::value;
      constexpr bool useSelf=decltype(hasSelfTag)::value;
      constexpr bool isPlane0=decltype(plane0Tag)::value;
      [[maybe_unused]] const Float4 vSelf=Float4::Splat(selfScale),vTwo=Float4::Splat(2.f);
      int k=k0;
      for(;k+4<=k1;k+=4){
        const Float4 cs=Float4::Load(v.cosine+o+k),sn=Float4::Load(v.sine+o+k),g=Float4::Load(gArr+k);
        Float4 tr,ti;
        if constexpr(useSelf){
          const Float4 cRe=vSelf*Float4::Load(v.couplingRe+k),cIm=vSelf*Float4::Load(v.couplingIm+k);
          if constexpr(useGlide){
            const Float4 lft=Float4::Load(liftBuf+k);
            tr=math::MulAdd(Float4::Splat(0.f)-cRe,math::MulSub(cs,lft,sn),g);
            ti=math::MulAdd(Float4::Splat(0.f)-cIm,math::MulAdd(sn,lft,cs),g);
          }else{
            tr=math::MulAdd(Float4::Splat(0.f)-cRe,cs,g);
            ti=math::MulAdd(Float4::Splat(0.f)-cIm,sn,g);
          }
        }else if constexpr(useGlide){
          const Float4 lft=Float4::Load(liftBuf+k);
          tr=math::MulSub(cs,lft,sn)*g;ti=math::MulAdd(sn,lft,cs)*g;
        }else{
          tr=cs*g;ti=sn*g;
        }
        tr.Store(v.turnRe+o+k);ti.Store(v.turnIm+o+k);
        if constexpr(doTwoPole){
          const Float4 etr=isPlane0?(tr-Float4::Load(v.couplingRe+k)):tr;
          const Float4 eti=isPlane0?(ti-Float4::Load(v.couplingIm+k)):ti;
          (vTwo*etr).Store(v.a1+o+k);
          (Float4::Splat(0.f)-math::MulAdd(etr*etr,eti,eti)).Store(v.a2+o+k);
        }
      }
      for(;k<k1;++k){
        const float cs=v.cosine[o+k],sn=v.sine[o+k],g=gArr[k];
        float tr,ti;
        if constexpr(useSelf){
          const float cRe=selfScale*v.couplingRe[k],cIm=selfScale*v.couplingIm[k];
          if constexpr(useGlide){const float lft=liftBuf[k];tr=(cs-lft*sn)*g-cRe;ti=(sn+lft*cs)*g-cIm;}
          else{tr=cs*g-cRe;ti=sn*g-cIm;}
        }else{
          if constexpr(useGlide){const float lft=liftBuf[k];tr=(cs-lft*sn)*g;ti=(sn+lft*cs)*g;}
          else{tr=cs*g;ti=sn*g;}
        }
        v.turnRe[o+k]=tr;v.turnIm[o+k]=ti;
        if constexpr(doTwoPole){
          const float etr=isPlane0?tr-v.couplingRe[k]:tr;
          const float eti=isPlane0?ti-v.couplingIm[k]:ti;
          v.a1[o+k]=2.f*etr;v.a2[o+k]=-(etr*etr+eti*eti);
        }
      }
    };
    const auto dispatchPlanes=[&](auto glideTag) noexcept {
      fillPlane(glideTag,std::true_type{},std::false_type{},std::true_type{},0,0,nVert,gVert,0.f);
      const int n12=std::min(nVert,v.apart);
      for(int plane=1;plane<v.strings;++plane)
        fillPlane(glideTag,std::false_type{},std::false_type{},std::false_type{},planeStart[plane],0,n12,gVert,0.f);
      const float alone=v.strings>1?1.f/v.strings:1.f;
      const int ap=std::min(nAcross,v.apart);
      const double invSr=1./sampleRate;
      for(int plane=3;plane<3+v.strings;++plane){
        const int o=planeStart[plane];
        const float own=v.u[plane]*v.u[plane];
        if(!v.boltActive){
          fillPlane(glideTag,std::true_type{},std::true_type{},std::false_type{},o,0,ap,gAcross,own);
          fillPlane(glideTag,std::true_type{},std::true_type{},std::false_type{},o,ap,nAcross,gAcross,own*alone);
        }else{
          for(int k=0;k<nAcross;++k){
            const float g=gAcross[k],lift=decltype(glideTag)::value?liftBuf[k]:0.f;
            const double re1=key.couplingRe[k]*invSr,im1=key.couplingIm[k]*invSr;
            const float cRe=own*static_cast<float>(re1*v.cosine[o+k]-im1*v.sine[o+k]);
            const float cIm=own*static_cast<float>(re1*v.sine[o+k]+im1*v.cosine[o+k]);
            const float tr=(v.cosine[o+k]-lift*v.sine[o+k])*g-cRe;
            const float ti=(v.sine[o+k]+lift*v.cosine[o+k])*g-cIm;
            v.turnRe[o+k]=tr;v.turnIm[o+k]=ti;
            v.a1[o+k]=2.f*tr;v.a2[o+k]=-(tr*tr+ti*ti);
          }
        }
      }
    };
    if(hasGlide)dispatchPlanes(std::true_type{});else dispatchPlanes(std::false_type{});
    // Keep twoPole0 >= max(apart, longitudinal) (rounded up to 8) so runUnisonComplex2 always reads unscaled complex state.
    const int base0=std::max(v.strings>1?v.apart:0,v.longitudinal);
    int s0=(base0+7)&~7;
    while(s0<v.partials&&(v.turnIm[s0]-v.couplingIm[s0])<.30f&&v.a1[s0]>0.f)s0+=8;
    v.twoPole0=std::min(s0,(v.partials+7)&~7);
    const int nA=planeLength(v,3);
    int sA=0;
    while(sA<nA&&v.turnIm[planeStart[3]+sA]<.22f&&v.a1[planeStart[3]+sA]>0.f)sA+=8;
    v.twoPoleAcross=std::min(sA,(nA+7)&~7);
    v.appliedDamper=d;v.appliedGlide=v.glide;
  }
  // The corresponding transient must give up a partial whenever its
  // parent voice does, including during a bend out of the playable band.
  void retireAttackPartials(int key,int first) noexcept {
    // A blend's first arrival can still be active after its faders move.
    for(int j=0;j<contactSpan;++j){auto& contact=contacts[j];
      if(contact.key!=key||!contact.attackLeft)continue;
      if(first==0){contact.attackLeft=0;continue;}
      for(int plane=0;plane<6;++plane){const int begin=planeStart[plane]+first,end=plane<5?planeStart[plane+1]:planeFloats;
        if(begin>=end)continue;
        std::fill(contact.attack.re+begin,contact.attack.re+end,0.f);
        std::fill(contact.attack.im+begin,contact.attack.im+end,0.f);
      }
    }
  }
  double boltScale(int string,int partialNumber) const noexcept {
    if(controls.preparation!=Preparation::bolt)return 1.;
    const double xb0=clamp(static_cast<double>(controls.prepPosition),.08,.50);
    const double xb1=clamp(xb0+.015,.08,.50);
    // The bolt's mass against the string's, 2 m / (rho L): 1.8 at Amount 1,
    // a bolt as heavy as the string between its ends, and each step of the
    // pot multiplies it, over three decades (boltDecades). With the
    // mass in proportion to Amount (3.2.0) a partial at the bolt fell 143
    // cents in the pot's first tenth, and the note's spectrum stood 16 dB
    // (rms over semitone bands) from the unprepared string's there, of the
    // 20 it ever reaches: that distance grows by some 3 dB for each doubling
    // of the mass from 0.01 to 0.3.
    const double mu=1.8*math::Pow(10.,-boltDecades*(1.-clamp(static_cast<double>(controls.prepAmount),0.,1.)));
    const double muS=string==2?0.:(string<0?.65*mu:mu);
    if(muS<=0.)return 1.;
    const double xb=string==1?xb1:xb0;
    const double s=math::Sin(partialNumber*pi*xb);
    return 1./math::Sqrt(1.+muS*s*s);
  }
  // A voice's partials and their frequencies from its key as the controls
  // and the bend stand.
  void tune(Voice& v,int index) noexcept {
    leaveTwoPole(index);
    const KeyData& key=table->keys[index];
    // The bridge gives under the strings and so moves their pitch where a
    // mode of the board lies near (each step turns a partial by its angle
    // and by the unison's coupling, renderChunk). A tuner tunes what sounds:
    // the key's first partial is set where it is heard.
    const double ideal=key.hertz*tuningRatio(key,index);
    const double f0=ideal/(1-key.strings*key.couplingIm[0]/(2*pi*ideal*key.ratio[0]));
    int count=key.partials;
    while(count>1&&f0*key.ratio[count-1]>.45*sampleRate)--count;
    // Once a mode leaves the playable band it no longer advances. Retire its
    // displacement and velocity before changing the lengths of these planes,
    // so another strike cannot bring a frozen partial back into the room.
    if(count<v.sounding)retireAttackPartials(index,count);
    if(count<v.sounding)for(int plane=0;plane<6;++plane){
      const int end=planeLength(v,plane),o=planeStart[plane];
      if(end>count){
        std::fill(v.re+o+count,v.re+o+end,0.f);
        std::fill(v.im+o+count,v.im+o+end,0.f);
      }
    }
    v.strings=key.strings;
    v.partials=count;
    v.apart=key.strings>1?std::min(count,maxKv):0;
    const int acrossLimit=key.wound?static_cast<int>(mix(plainKh,maxKh,cosineRamp((table->design.plain-index)/4.))):plainKh;
    v.across=std::min(count,acrossLimit);
    v.longitudinal=index<52?std::min(count,maxKl):0;
    bridgeSegment(key,v.point,v.pointMix);v.pointMixHf=trebleBridgeMix(index,v.pointMix);
    // False beats grow with the strings' age; grands add Detune-gated treble bridge anisotropy.
    // Pinned to 4.5e-4 alongside asymmetric stratified detuning so C7-C8 keeps
    // 0.7-2.2c shimmer within -6 dB at Detune=0.3 while preventing 3.5-5.7c
    // over-splitting and keeping Detune=0 intonation pure.
    const double trebleSplit=table->design.upright?0.:4.5e-4*clamp(controls.detune/.3,0.,1.)*cosineRamp((index-51.)/24.);
    const double spread=unisonSpread(key),split=1e-4*(1+7*controls.age)+trebleSplit;
    // A plain string's own stray goes with Detune (KeyData::stray).
    const double strays=key.wound?1:std::min(2.,controls.detune/.3);
    const double rate=sampleRate*substeps;
    const bool bolted=controls.preparation==Preparation::bolt;
    for(int plane=0;plane<6;++plane){
      const int string=plane%3;const bool isAcross=plane>=3;
      const int n=plane==0?count:isAcross?(string<v.strings?v.across:0):(string<v.strings?v.apart:0);
      const double cents=spread*key.detune[string];
      const double apart=math::Pow(2.,cents/1200.)*(isAcross?1+split*key.polarisation[string]:1);
      v.u[plane]=isAcross?key.across[string]:1;
      const int o=planeStart[plane];
      for(int k=0;k<n;++k){
        // The partials the strings play together sit at the unison's pitch.
        const double bShift=bolted?boltScale(plane==0&&k>=v.apart&&v.strings>1?-1:string,k+1):1.;
        const double tuned=(plane==0&&k>=v.apart&&v.strings>1?1:apart*(k<maxKv?1+strays*(key.stray[string][k]-1):1)*(isAcross?key.polar[string][k]:1))*bShift;
        turnOf(2*pi*f0*key.ratio[k]*tuned/sampleRate,v.cosine[o+k],v.sine[o+k]);
        if(!isAcross&&k<v.apart){
          const double wSub=2*pi*ideal*key.ratio[k]*tuned;
          turnOf(wSub/rate,v.subCosS[string][k],v.subSinS[string][k]);
        }
      }
    }
    if(bolted){
      v.boltActive=true;
      const double eff=static_cast<double>(effectivePrepAmount(controls.preparation,controls.prepAmount));
      const double tensionScale=clamp(key.tension/700.,.4,2.5);
      v.boltThresh=static_cast<float>(mix(6.5,2.2,eff)*tensionScale);
      v.boltAtt=static_cast<float>(1.-math::Exp(-1./(.002*sampleRate)));
      v.boltRel=static_cast<float>(1.-math::Exp(-1./(.018*sampleRate)));
      const Biquad bp=filters::Design(Shape::BandPass,3800.,6.,0.,sampleRate);
      v.boltB0=static_cast<float>(bp.b0);v.boltA1=static_cast<float>(bp.a1);v.boltA2=static_cast<float>(bp.a2);
      v.boltGain=static_cast<float>(4.5*eff);
    }else{
      v.boltActive=false;
      v.boltEnv=v.boltX1=v.boltX2=v.boltY1=v.boltY2=0.f;
    }
    for(int k=0;k<count;++k){
      // Above `apart` plane 0 is the strings' sum: together they load the
      // bridge once each.
      const double together=k>=v.apart&&v.strings>1?v.strings:1;
      // The coupling acts with the partial's turn, as the string's own loss
      // does. Taken before the turn it met the string a step late, and
      // where a step is a quarter of the partial's period or more the
      // bridge's springiness came out as a gain.
      const double re=key.couplingRe[k]*together/sampleRate,im=key.couplingIm[k]*together/sampleRate;
      v.couplingRe[k]=static_cast<float>(re*v.cosine[k]-im*v.sine[k]);
      v.couplingIm[k]=static_cast<float>(re*v.sine[k]+im*v.cosine[k]);
      if(bolted&&v.strings>1&&k<v.apart){
        for(int j=1;j<v.strings;++j){
          const int o=planeStart[j]+k;
          v.boltCouplingRe[j-1][k]=static_cast<float>(re*v.cosine[o]-im*v.sine[o]);
          v.boltCouplingIm[j-1][k]=static_cast<float>(re*v.sine[o]+im*v.cosine[o]);
        }
      }
      // More tension raises a partial by the share of its frequency the
      // tension gives, the rest being the string's stiffness.
      v.lift[k]=static_cast<float>(2*pi*f0*key.ratio[k]/sampleRate/(1+key.inharmonicity*(k+1)*(k+1)));
      const double wSub=2*pi*ideal*key.ratio[k];
      const double boltHi=bolted?boltScale(v.strings>1?-1:0,k+1):1.;
      const double wSubShifted=wSub*boltHi;
      turnOf(wSubShifted/rate,v.subCosHi[k],v.subSinHi[k]);
      v.subDriveBase[k]=2.*boltHi/(key.density*key.length*wSub)/rate;
    }
  }
  // A voice's losses, coupling and pull on the bridge from its key as the
  // controls stand.
  void build(Voice& v,int index) noexcept {
    const KeyData& key=table->keys[index];
    const double f0=key.hertz*tuningRatio(key,index);
    tune(v,index);
    // Upright felt strips damp heavy wound bass strings' horizontal motion more
    // gently than plain mid/treble trichords, rising smoothly to full grip by A4.
    const double acrossU=clamp(index/48.,0.,1.);
    v.acrossDamper=table->design.upright
      ?static_cast<float>(mix(.55,1.,acrossU*acrossU))
      :1.f;
    const int count=v.partials;
    // The share of the strings' pull along their length that bends the
    // board (below): a fifth, and a tenth on the upright. With a fifth the
    // upright's shorter bass strings put a tone between the partials 14.5 dB
    // under the strongest partial in a hard blow's first third of a second
    // (884 Hz on A1) and 20 under as the note rang, where the Salamander
    // grand's stand 20 and 22 under at worst and the concert grand's 27 and
    // 26. No upright recording here says an upright's are stronger than a
    // grand's, so the upright is held to the recorded grand's.
    const double along=table->design.upright?.1:.2;
    const double ageScale=keyAgeLossScale(key);
    constexpr double log2e=1.4426950408889634;
    const double invSr=1./sampleRate,negLog2eInvSr=-log2e*invSr,invLen=1./key.length;
    const double bridgeC=key.tension*pi*invLen,tensC=-along*key.young*(pi*pi/8.)*invLen*invLen;
    for(int k=0;k<count;++k){
      const double hertz=f0*key.ratio[k],w=2*pi*hertz;
      const double loss=stringLoss(key,w,ageScale);
      // Dampers hold a partial the less the nearer one of its nodes lies to
      // the felt, averaged across the damper's physical width along the string.
      const double felt=key.damperFelt[k].loss;
      v.napWeight[k]=key.damperFelt[k].nap;
      const Double2 decays=math::Exp2(Double2::Of(loss*negLog2eInvSr,(loss+key.damper*felt)*negLog2eInvSr));
      v.open[k]=static_cast<float>(decays[0]);
      v.damped[k]=static_cast<float>(decays[1]);
      v.acrossOpen[k]=key.acrossLossScale==1.?v.open[k]:static_cast<float>(math::Exp2(loss*key.acrossLossScale*negLog2eInvSr));
      // The string's pull on the bridge is its tension times its slope
      // there, T k pi / L per metre of mode k, alternating, and a hinged
      // stiff string's bending adds E I (k pi / L)^3: 1 + B k^2 times the
      // slope's (and as much on what the bridge takes, couplingRe), 1.4 dB
      // at 1.2 kHz and 6 dB at 4 kHz on the concert grand's A0, 1 dB at
      // 7 kHz on A4. In since 2.20.0, the owner's choice by ear
      // (2026-11-16). The Salamander's partials score the same with it
      // (7.89 to 7.88 dB on the fitted notes, 7.35 to 7.32 on the others);
      // seven bass notes' noise between the partials is 0.5 to 3.4 dB
      // worse, their hammers and losses being fitted without it (README,
      // Known gaps).
      // What the panel takes of a partial it radiates. The paths from the
      // bridge to the microphones were set, and the hammers and the strings'
      // losses fitted on the recordings, with the bridge on the ribbed plate
      // at every frequency. Above the ribs' frequency the panel takes a
      // partial several times as fast (ribHertz, panelTakes), and a board
      // that takes a string's energy faster sounds it louder for a shorter
      // time: left at the ribbed plate's level, every key from C6 up played
      // 3 to 8 dB quieter beside the middle of the keyboard (50 to 750 ms
      // after the blow) than 3.5.2 and than three reference grands and three
      // reference uprights, which 3.5.2 stood within 2 dB of. The power a
      // partial gives the bridge is panelTakes times the ribbed plate's at
      // the same swing, so it pulls by the square root of that, whatever
      // the string itself loses: up to 11.8 dB above 3 kHz. 3.6.0 gave only
      // as much as kept a partial's energy over its life what it was on the
      // ribbed plate, which is nothing where the string's own loss is most
      // of a partial's, the upper partials of every key under C6: those
      // stood 1 to 2.5 dB low from 1 to 6 kHz on the grands (README, 3.7.0).
      const double panelGain=math::Sqrt(std::max(1.f,key.panelTakes[k]));
      v.bridge[k]=static_cast<float>(panelGain*bridgeC*(k+1)*(1+key.inharmonicity*(k+1)*(k+1))*((k&1)?-1:1)*toneGain(key.tone,k+1));
      // The longitudinal force: stretching raises the tension by
      // E S pi^2 / (4 L^2) * sum of k^2 y_k^2, whose part at twice each
      // partial pulls the bridge along the string (H. A. Conklin, "Generation
      // of partials due to nonlinear mixing in a stringed instrument", JASA
      // 105, 1999). About a fifth of it bends the board, by the bridge's
      // height over it.
      v.tension[k]=k<v.longitudinal?static_cast<float>(tensC*(k+1)*(k+1)):0;
    }
    // The same stretch, taken over the swing, also raises the tension while
    // the string is wide, and every partial's pitch with it: by
    // E S pi^2 / (8 L^2) * sum of k^2 |y_k|^2 over twice the tension.
    // Between rigid ends that put the concert grand's first twelve partials
    // 1.2 to 2.7 cents sharp from 80 to 300 ms after the hardest blow
    // against 2 to 3 s on, where the Salamander's stand 0.2 to 0.5 cents
    // sharper than after a soft blow: a piano's string ends give, and the
    // lengths beyond the bridge and the agraffe share the stretch.
    // `stretchKept` is the share the speaking length keeps, set against
    // that recorded glide (the owner's instruction, 2026-11-14), not derived.
    v.glidePerEnergy=static_cast<float>(stretchKept*key.young*pi*pi/(8*key.length*key.length)/(2*key.tension));
    // A string also rings along its length, at m sqrt(E S / mu) / (2 L):
    // where the stretch is uneven along the string it drives those modes,
    // which pull the bridge with the uniform stretch above. The stretch
    // 1/2 y'^2 of the partials y_k sin(k pi x / L) has, on cos(m pi x / L),
    //   a_m = 1/2 sum of c_k c_(k+m) + 1/4 sum over j + k = m of c_j c_k,
    // c_k = y_k k pi / L, and mode m, eta'' + 2 s eta' + w_m^2 eta =
    // -w_m^2 a_m, adds E S (-1)^m (a_m + eta_m) to the tension at the
    // bridge: nothing far under its own frequency, a_m far over it, and a
    // ring at it, which the sums of two partials an odd number apart cross
    // (B. Bank and L. Sujbert, "Generation of longitudinal vibrations in
    // piano strings: from physics to sound synthesis", JASA 117, 2005).
    // Their decay is the 0.1 s the same authors' model uses ("A piano model
    // including longitudinal string vibrations", DAFx 2004), not a
    // measurement of these strings. Modes above 10 kHz are left out.
    v.longModes=0;v.longForce=static_cast<float>(along*key.young);
    if(v.longitudinal>1){
      const double longHertz=math::Sqrt(key.young/key.density)/(2*key.length);
      if(longHertz<10000&&longHertz<.4*sampleRate){
        const double r=math::Exp(-10*invSr),a2=-r*r;
        for(int m=1;m<=maxLong&&v.longitudinal>m&&m*longHertz<10000&&m*longHertz<.4*sampleRate;++m){
          // A maker keeps a string's longitudinal modes off the tones that
          // drive them, and so does the same authors' model: a mode on one rings
          // as a whistle (at 1836 Hz on C2 struck hard, 5 dB under the note's
          // strongest partial, where the Salamander's strongest tone between
          // the partials of a bass note stands 22 dB under or more, 39 at the
          // median; with this the concert grand's stand 26 and 43). Mode m is
          // driven by the sums and differences of the partials m apart and of
          // those whose numbers add to m; it sits midway between the two of
          // those nearest its own frequency.
          double below=0,above=.5*sampleRate;const double own=m*longHertz;
          const auto mind=[&](double hertz){if(hertz<=own)below=std::max(below,hertz);else above=std::min(above,hertz);};
          for(int k=0;k+m<v.longitudinal;++k){const double a=f0*key.ratio[k],b=f0*key.ratio[k+m];mind(b+a);mind(b-a);}
          for(int j=0;j+2<=m;++j){const double a=f0*key.ratio[j],b=f0*key.ratio[m-2-j];mind(a+b);mind(math::Abs(a-b));}
          const double hertz=below>0&&above<.5*sampleRate?.5*(below+above):own;
          const double a1=2*r*math::Cos(2*pi*hertz*invSr);
          v.longA1[m-1]=static_cast<float>(a1);v.longA2[m-1]=static_cast<float>(a2);v.longGain[m-1]=static_cast<float>(1-a1-a2);
          v.longModes=m;}
      }
    }
    for(int k=0;k<maxKl;++k)v.slope[k]=static_cast<float>((k+1)*pi/key.length);
    v.floor2=static_cast<float>(3e-6*3e-6);
    v.strikeDesignReady=true;
  }
  double stringShare(const KeyData& key,int strings,float soft,int j) const noexcept {
    // Una corda: a grand's hammers shift off each unison's last string.
    const double shifted=table->design.upright?0:soft;
    const double tilted=key.share[j]*(1+(strings>1?strikeTilt*(2.*j/(strings-1)-1):0.));
    return tilted*(strings>1&&j==strings-1?1-.92*shifted:1);
  }
  void setDrive(Voice& v,int index,float soft) noexcept {
    const KeyData& key=table->keys[index];
    // Every string's stretch pulls the bridge along it, each as the square
    // of its share (longScale).
    double squared=0,first=0;
    for(int j=0;j<v.strings;++j){const double s=stringShare(key,v.strings,soft,j);if(j==0)first=s;squared+=s*s;}
    v.longScale=static_cast<float>(squared/(first*first));
    const bool bolted=controls.preparation==Preparation::bolt;
    if(!bolted){
      const double sub=static_cast<double>(substeps);
      for(int k=0;k<v.partials;++k)v.drive[k]=static_cast<float>(static_cast<double>(strikeShape[k])*(v.subDriveBase[k]*sub));
      for(int string=1;string<v.strings;++string)
        std::copy_n(v.drive,v.apart,v.drive+planeStart[string]);
      for(int string=0;string<v.strings;++string){
        const double struckBy=key.acrossDrive[string];
        const int o=planeStart[3+string];
        for(int k=0;k<v.across;++k)
          v.drive[o+k]=static_cast<float>(struckBy*static_cast<double>(strikeShape[k])*(v.subDriveBase[k]*sub));
      }
      return;
    }
    const double f0=key.hertz*tuningRatio(key,index);
    double base2Shape[maxK],denom[maxK];
    for(int k=0;k<v.partials;++k){
      const double w=2*pi*f0*key.ratio[k];
      base2Shape[k]=2*strikeShape[k];
      denom[k]=key.density*key.length*w;
    }
    for(int plane=0;plane<6;++plane){
      const int string=plane%3;const bool isAcross=plane>=3;
      const int n=plane==0?v.partials:isAcross?(string<v.strings?v.across:0):(string<v.strings?v.apart:0);
      const double struckBy=isAcross?key.acrossDrive[string]:1.;
      const int o=planeStart[plane];
      for(int k=0;k<n;++k){
        const double bShift=boltScale(plane==0&&k>=v.apart&&v.strings>1?-1:string,k+1);
        // A string's mode k takes 2 / (mu L w) sin(k pi x0 / L) metres per
        // newton-second of its contact force.
        v.drive[o+k]=static_cast<float>(struckBy*base2Shape[k]*bShift/denom[k]/sampleRate);
      }
    }
  }
  Contact& claimContact(int key) noexcept {
    for(int i=0;i<contactSpan;++i)if(!contacts[i].active&&!contacts[i].attackLeft)return contacts[i];
    if(contactSpan<keyCount)return contacts[contactSpan++];
    // A departed hammer can always make room for a real contact. Prefer
    // the shortest remaining calibration window, whose weight tends to zero.
    Contact* departed=nullptr;
    for(auto& contact:contacts)if(!contact.active&&(!departed||contact.attackLeft<departed->attackLeft))departed=&contact;
    if(departed)return *departed;
    // All 88 slots are in flight. Replace the oldest overlapping blow, or
    // the incoming key's own: every other key must retain its last hammer.
    // If the incoming key is absent, at least one other key has two slots.
    int count[keyCount]{};
    for(const auto& contact:contacts)++count[contact.key];
    Contact* oldest=nullptr;
    for(auto& contact:contacts)if(contact.key==key||count[contact.key]>1){
      if(!oldest||contact.age>oldest->age)oldest=&contact;
    }
    return *oldest;
  }
  // The speed a key's hammer meets its strings at.
  double blowSpeed(int index,double velocity,double dynamics) const noexcept {
    const bool upright=table->design.upright;
    // Above C5, contact-time sinc(f1*t_c) adds mild extra velocity sensitivity on
    // top of hammer momentum m*v; smoothly lift the velocity floor and ease the
    // dynamics exponent slightly in the upper register so every octave A0..C8
    // shares a consistent ~20-24 dB dynamic span across all five bodies.
    const double hiReg=cosineRamp((index-51.)/27.);
    const double dynAboveHalf=cosineRamp((dynamics-.5)/.5);
    const double floor=std::max(.005,softest-.016*dynAboveHalf*(1.-hiReg)+.062*hiReg);
    const double dynEase=(upright?.14:.10)*hiReg*clamp(dynamics/.5,0.,1.);
    const double lowMidReg=1.-cosineRamp((index-24.)/22.);
    const double dynMid=clamp(dynamics/.5,0.,1.);
    const double dynWide=(upright?.17:.25)*lowMidReg*dynMid;
    const double dynExtra=(upright?.24:.32)*dynAboveHalf*(1.-.65*hiReg);
    const double dynEff=std::max(0.,dynamics-dynEase+dynWide+dynExtra);
    const double lawSpeed=hammerSpeed(velocity,dynEff,table->keys[index].topRise,floor)*math::Pow(.68,-1.36*(dynWide+dynExtra));
    return math::Hypot(lawSpeed,softestSpeed(index,upright));
  }
  // How far a blow lies from the one the scale is voiced at toward the
  // softest, 0 to 1. A key is voiced even at voicedVelocity; slower hammers
  // leave less and less but the fundamental, which the board and each pair
  // answer in their own way, so the softest blows came out less even: within
  // 0.4 dB of the curve through their neighbours (rms) from velocity 56 up
  // but 1.1 to 1.5 dB at velocity 16 and under, single keys 3.5 to 5.7 dB
  // off (3.2.0: 88 keys by 17 velocities of each piano through Close).
  // KeyVoicing.h's keySoft holds what each key lacks at the softest blow,
  // and it comes on with this. Between the two measured blows that unevenness
  // falls as a line in the hammer speed's logarithm, to 0.07 of it (the
  // same takes: 0.81, 0.60, 0.42, 0.29 and 0.18 of velocity 16's at 24 to 56).
  float softnessOf(int index,double velocity) const noexcept {
    const double measured=Controls{}.dynamics;
    const double voiced=blowSpeed(index,voicedVelocity,measured),slowest=blowSpeed(index,softVoicedVelocity,measured);
    return static_cast<float>(clamp(math::Log(voiced/blowSpeed(index,velocity,controls.dynamics))/math::Log(voiced/slowest),0.,1.));
  }
  struct Repetition {
    double compliance=0,shortRun=0,play=0,patchHardness=0;
  };
  Repetition repetition(int index,double velocity) const noexcept {
    const auto& last=returns[index];
    if(!last.contact)return {};
    const double interval=static_cast<double>(pedalClock-last.down)/sampleRate;
    if(interval<=.004||interval>=.18)return {};
    const double window=cosineRamp((.18-interval)/.15)*cosineRamp((interval-.004)/.016);
    // Keep the 3.3.3 window and its soft grand response for overlapping
    // note-ons. Without a physical key-up there is no measured lift interval.
    const double soft=cosineRamp((.65-velocity)/.45);
    const bool upright=table->design.upright;
    double compliance=upright?0.:window*soft;
    if(last.released){
      // Analytic form of the return estimates in Experiments/docs/STRIKE_REPETITION.md.
      // The hammer starts back after contact. A lifted key frees it to
      // return faster. The two paths can recover at different times.
      const double gap=static_cast<double>(pedalClock-last.up)/sampleRate;
      const double returning=last.contactFrames>0?
          std::max(0.,interval-last.contactFrames/sampleRate):0.;
      const double free=std::min(returning,gap);
      const double hammerLeft=math::Exp(-(returning-free)/.035-free/.012);
      // Estimate key travel from the same release-speed grade as the key
      // return sound. A grand's lever lets the jack reset at partial lift.
      // Full lift for the upright is a voicing assumption, not a gate.
      const double lift=1.-math::Exp(-gap*mix(.65,1.35,releaseVel[index])/.018);
      const double jack=cosineRamp(lift/(upright?1.:.20));
      compliance=window*(1.-jack*(1.-hammerLeft));
    }
    const double shortRun=last.released?compliance*soft:compliance;
    // Let a deep first impression widen the next hard blow's range of
    // contact. Use the actual compression at the last impact, including
    // any motion already in the strings. The window weights variance.
    const double play=controls.preparation==Preparation::plucked?0.:
        math::Sqrt(window)*last.compression*(1.-soft);
    return {compliance,shortRun,play};
  }
  // The blend correction covers the spread of direct arrival times
  // (about 10 ms). Keep the measured 40 ms ramp on individual pairs.
  int arrivalFrames(int index,bool measured) const noexcept {
    return measured||hasAttack[index]?attackFrames:attackFrames/4;
  }
  void startContact(int index,float velocity,float soft,double late,double strength,std::uint32_t chance,
                    Repetition repeat) noexcept {
    const KeyData& key=table->keys[index];
    Contact& c=claimContact(index);
    const Voice& v=voices[index];
    const double rate=sampleRate*substeps;
    const float* meets=controls.preparation==Preparation::plucked?blowShape:strikeShape;
    const bool measured=pull[index]>=0;
    const bool shapeStrike=measured?pullAttackChange[index]!=0:hasAttack[index]||mixAttackChange[index]!=0;
    c.attackLeft=shapeStrike?arrivalFrames(index,measured):0;
    if(c.attackLeft)c.attack={};
    c.active=true;c.key=index;c.age=0;c.partials=v.partials;c.strings=v.strings;
    c.apart=v.strings>1?std::min(v.partials,v.apart):0;
    double giveLo=0,giveHi=0;
    c.late=late;c.strength=strength;
    c.pendingForce[0]=c.pendingForce[1]=c.pendingForce[2]=c.pendingFHi=0.f;
    static_assert((maxKv&7)==0&&(maxK&7)==0,"Contact SIMD padding requires 8-aligned capacities");
    const double invRate=1./rate;
    float dCore=0.f,dSpan=0.f;
    damperEngageTerms(v.damper,dCore,dSpan);
    const bool zeroDamper=v.damper<=0.f;
    const auto bankOf=[&](int k,float& bre,float& bim){
      bankComplexAt(index,k,bre,bim);
    };
    const auto subGain=[&](int k) noexcept {
      const double gSamp=zeroDamper?v.open[k]:v.open[k]+(v.damped[k]-v.open[k])*(dCore+dSpan*v.napWeight[k]);
      return gSamp>0
        ?(substeps==4?fastSqrt(fastSqrt(gSamp)):substeps==2?fastSqrt(gSamp):substeps==1?gSamp:math::Pow(gSamp,1./substeps))
        :0.;
    };
    const auto bridgeTurnWithGain=[&](int k,double together,double gSub,float cosSub,float sinSub,float& outRe,float& outIm) noexcept {
      const double reC=key.couplingRe[k]*together*invRate,imC=key.couplingIm[k]*together*invRate;
      const double cr=reC*cosSub-imC*sinSub,ci=reC*sinSub+imC*cosSub;
      outRe=static_cast<float>(cosSub*gSub-cr);
      outIm=static_cast<float>(sinSub*gSub-ci);
    };
    double gSubLo[maxKv]{};
    float bankReLo[maxKv]{},bankImLo[maxKv]{};
    for(int k=0;k<c.apart;++k){gSubLo[k]=subGain(k);bankOf(k,bankReLo[k],bankImLo[k]);}
    double metHi=0.;
    for(int k=0;k<c.partials;++k){
      const float cSub=v.subCosHi[k],sSub=v.subSinHi[k];
      c.shape[k]=meets[k];
      c.drive[k]=static_cast<float>(static_cast<double>(meets[k])*v.subDriveBase[k]);
      const double term=static_cast<double>(c.shape[k])*sSub*c.drive[k];
      if(k<c.apart)giveLo+=term;
      else{
        const double together=c.strings>1?c.strings:1.;
        bridgeTurnWithGain(k,together,subGain(k),cSub,sSub,c.turnReHi[k],c.turnImHi[k]);
        float bre,bim;bankOf(k,bre,bim);
        c.reHi[k]=v.re[k]/v.strings+bre;c.imHi[k]=v.im[k]/v.strings+bim;
        metHi+=static_cast<double>(c.shape[k])*c.imHi[k];
        giveHi+=term;
      }
    }
    // A string gives under its hammer by all of its modes, and those above
    // the kept count were left out to 3.6.0, so the hammer met a string
    // stiffer than the one it is on: by 0.67 um/N at C8, whose kept modes
    // hold 1.25, by 0.90 at A7, 0.77 at C7, 0.46 at C6 and 0.23 at C4. The
    // modes left out lie above 19.5 kHz, over anything a blow holds, so each
    // answers the force as a spring, 2 shape^2 / (density length w^2) metres
    // per newton, by the shape the kept modes are met with. Summed from the
    // first mode left out until the felt's width has taken the shape away
    // (the fourth zero of sin(a)/a, past which under a thousandth is left).
    // Each string gives under its own share of the blow. It tells where
    // the felt is as stiff as that, at the top: C7's fundamental stands
    // 1 dB lower at velocity 64 and C8's 3, the softest blows 2 dB at C7
    // and 11 at C8 (README, 3.7.0 and Known gaps).
    {
      const double w1=2*pi*key.hertz*tuningRatio(key,index);
      const double dA=pi*strikeAt,dB=pi*feltWidth(index)/(2*key.length);
      const double ca=math::Cos(dA),sa=math::Sin(dA),cb=math::Cos(dB),sb=math::Sin(dB);
      double sinA=0,cosA=1,sinB=0,cosB=1;
      math::SinCos(c.partials*dA,sinA,cosA);math::SinCos(c.partials*dB,sinB,cosB);
      double sum=0;
      for(int n=c.partials+1;n<=c.partials+restModes;++n){
        const double nSinA=sinA*ca+cosA*sa,nCosA=cosA*ca-sinA*sa;
        const double nSinB=sinB*cb+cosB*sb,nCosB=cosB*cb-sinB*sb;
        sinA=nSinA;cosA=nCosA;sinB=nSinB;cosB=nCosB;
        const double felt=n*dB;
        if(felt>4*pi)break;
        const double shape=sinA*sinB/felt,nn=static_cast<double>(n)*n;
        sum+=shape*shape/(nn*(1+key.inharmonicity*nn));
      }
      giveLo+=2*sum/(key.density*key.length*w1*w1);
    }
    const int nUp8=(c.partials+7)&~7,apartUp8=(c.apart+7)&~7;
    for(int k=c.partials;k<nUp8;++k){
      c.shape[k]=c.drive[k]=c.reHi[k]=c.imHi[k]=c.turnReHi[k]=c.turnImHi[k]=0.f;
    }
    double met[3]{};
    for(int j=0;j<c.strings;++j){
      const int o=planeStart[j];
      double m=metHi;
      for(int k=0;k<c.apart;++k){
        bridgeTurnWithGain(k,1.,gSubLo[k],v.subCosS[j][k],v.subSinS[j][k],c.turnReS[j][k],c.turnImS[j][k]);
        c.reS[j][k]=v.re[o+k]+bankReLo[k];c.imS[j][k]=v.im[o+k]+bankImLo[k];
        m+=static_cast<double>(c.shape[k])*c.imS[j][k];
      }
      for(int k=c.apart;k<apartUp8;++k){
        c.reS[j][k]=c.imS[j][k]=c.turnReS[j][k]=c.turnImS[j][k]=0.f;
      }
      met[j]=m;
    }
    double minMet=met[0];for(int j=1;j<c.strings;++j)minMet=std::min(minMet,met[j]);
    const bool upright=table->design.upright;
    // An upright's soft pedal halves hammer run; a grand shifts onto ungrooved
    // side felt with slightly more lateral compliance (shank flex). Practice
    // felt adds inelastic impact absorption before the string.
    // At wide Dynamics the lowest hammer speeds are almost equal. A loss
    // applied to the total speed could make a harder blow slower than MIDI 1.
    // Shorten only the throw above that floor. At forte shortRun is zero.
    double strikeSpeed=blowSpeed(index,velocity,controls.dynamics);
    if(repeat.shortRun>0.){
      const double floor=blowSpeed(index,softestVelocity,controls.dynamics);
      strikeSpeed-=.05*repeat.shortRun*std::max(0.,strikeSpeed-floor);
    }
    const double restrikeComp=repeat.compliance;
    const double initVelocity=strikeSpeed*(upright?math::Sqrt(1-.5*soft):(1-.18*soft))*(1-.15*controls.felt);
    // Start just touching the closest string of the unison so no string begins embedded.
    c.start=minMet;
    physics::StulovUnisonContact::Setup contactSetup{};
    contactSetup.stringCount=c.strings;
    contactSetup.mass=key.hammerMass*c.strings;
    // A short, stiff impact couples less of the flexible shank to
    // the head. For F = K x^p at fixed speed the contact time scales
    // as K^(-1/(p+1)). Using that ratio for effective impact inertia
    // is an estimate. Launch speed and the mass at the catch are fixed.
    if(repeat.patchHardness!=0.)contactSetup.mass*=math::Pow(10.,-repeat.patchHardness/(1.+key.hammerExponent));
    c.catchMass=key.hammerMass;
    // Stulov finite-memory hereditary felt:
    // F(t) = K_inst * [ x(t)^p - (eps/tau) int_0^t x(xi)^p exp(-(t-xi)/tau) dxi ]
    const double eps=clamp(key.hammerEps,0.,.95);
    const double ageKeyJitter=(seeded(static_cast<int>(controls.body),index,137).uniform()*2.-1.)*.18*controls.age;
    const double kRel=key.hammerStiffness*math::Pow(10.,strikeFelt+repeat.patchHardness+1.0*controls.hammer-4.15*controls.felt-(upright?0:.4*soft)-.14*restrikeComp+ageKeyJitter);
    const double kInst=kRel/(1-eps);
    const double tau=key.hammerTau*(upright?1.:1.+.22*soft)*(1.+.18*restrikeComp);
    contactSetup.alpha=tau>0?math::Exp(-1/(rate*tau)):0.;
    const double instScale=1-eps*(1-contactSetup.alpha),memScale=eps*contactSetup.alpha;
    const double core=std::max(key.hammerCore,key.feltCore*math::Pow(10.,1.2*controls.felt))
      *math::Pow(10.,-.40*(controls.hammer+repeat.patchHardness)+(upright?0:.15*soft));
    c.invCore=core>0?1/core:0.;
    contactSetup.invCore=c.invCore;
    contactSetup.exponent=key.hammerExponent;
    contactSetup.givePerString=giveLo;
    contactSetup.giveCommon=giveHi;
    contactSetup.dt=1./rate;
    for(int j=0;j<c.strings;++j){
      const double share=std::max(1e-4,stringShare(key,c.strings,soft,j));
      contactSetup.instant[j]=kInst*instScale*share;
      contactSetup.memory[j]=kInst*memScale*share;
    }
    c.unison.Start(contactSetup,minMet,initVelocity);
    c.pluckMode=false;c.pluckActive=false;c.hammerActive=true;
    c.hammerWeight=c.hammerForce=1.f;c.pluckFeltWeight=0.f;
    c.pluckAge=c.pluckMuteEnd=c.pluckMaxSamples=0;
    for(int j=0;j<3;++j){c.pluckSamples[j]=0;c.pluckPeak[j]=0.;}
    if(controls.preparation==Preparation::plucked){
      // Amount turns the blow into the pluck at equal power over the whole
      // pot: the hammer's force by the cosine, the plectrum's by the sine.
      // (3.2.0 crossed them over the first half, where the note first fell
      // 8 to 12 dB as the mute took the blow, and only raised the pluck's
      // force over the second.) What already rings is stopped by Amount's
      // sixth power: the mute falls on the blow it shares the string with, and
      // by the cube it took a treble blow 6 dB down at half Amount.
      const double eff=static_cast<double>(effectivePrepAmount(controls.preparation,controls.prepAmount));
      const double plucked=math::Sin(.5*pi*eff),struck=eff<1.?math::Cos(.5*pi*eff):0.;
      c.pluckMode=true;c.pluckActive=true;c.hammerActive=eff<1.;
      c.hammerWeight=static_cast<float>(struck);
      c.hammerForce=static_cast<float>(struck*blowEnters);
      c.pluckFeltWeight=static_cast<float>(plucked);
      const double vNorm=clamp(static_cast<double>(velocity),0.,1.);
      const double tMute=mix(.0035,.0022,vNorm),tPull=mix(.0045,.0018,vNorm);
      c.pluckMuteEnd=std::max(1,static_cast<int>(math::Lround(tMute*sampleRate)));
      voices[index].pluckMuteLeft=c.pluckMuteEnd;
      voices[index].pluckMuteGain=eff>=1.?pluckMuteGain:static_cast<float>(math::Exp(-2400.*math::Pow(eff,6.)/sampleRate));
      // The plectrum pulls in proportion to the speed the hammer would have
      // had, so a pluck follows the velocity as a blow does.
      const double fBase=pluckNewtons*clamp(key.tension/700.,.5,2.)*blowSpeed(index,velocity,controls.dynamics)*plucked*pluckEnters;
      // The plectrum leaves a unison's strings one after another, within a
      // twelfth of their period: at a fixed 0.4 ms either way the strings of
      // a treble key left it up to a whole period apart, and neighbouring
      // keys stood 4 to 7 dB apart by how their three strings then added.
      const double apartSeconds=std::min(.0004,1./(12.*key.hertz));
      for(int j=0;j<c.strings;++j){
        const double stagger=c.strings>1?(apartSeconds*(2.*j/(c.strings-1)-1)):0.;
        const double share=std::max(1e-4,stringShare(key,c.strings,soft,j));
        c.pluckSamples[j]=c.pluckMuteEnd+std::max(2,static_cast<int>(math::Lround((tPull+stagger)*sampleRate)));
        c.pluckMaxSamples=std::max(c.pluckMaxSamples,c.pluckSamples[j]);
        c.pluckPeak[j]=fBase*share;
      }
    }
    returns[index]=c.hammerActive?KeyReturn{&c,pedalClock}:KeyReturn{};
    const double placeAt=index/(keyCount-1.)*(points-1);
    const int kPlace=std::min(points-2,static_cast<int>(placeAt));
    const float kShare=static_cast<float>(placeAt-kPlace);
    const double u=index/87.;
    const float mStrike=cachedStrikeMechanicsGain;
    const bool needStrikeMech=mStrike>0.f||mechBusEnabled;
    // Allocate per-key flexural hammer-shank voice (220->520 Hz & 1.05->2.1 kHz).
    if(needStrikeMech){
      c.shankSlot=index;
      ShankVoice& sv=shankPool[c.shankSlot];
      sv=ShankVoice{};
      sv.active=true;sv.key=index;sv.place=kPlace;sv.share=kShare;
      const double f1=mix(220.,520.,u),f2=mix(1050.,2100.,u);
      const double w1=2*pi*f1,w2=2*pi*f2,g1=math::Exp(-pi*f1/(18.*sampleRate)),g2=math::Exp(-pi*f2/(12.*sampleRate));
      sv.tr1=math::Cos(w1/sampleRate)*g1;sv.ti1=math::Sin(w1/sampleRate)*g1;
      sv.tr2=math::Cos(w2/sampleRate)*g2;sv.ti2=math::Sin(w2/sampleRate)*g2;
      sv.in1=static_cast<float>(1./(sampleRate*f1));
      sv.in2=static_cast<float>(.45/(sampleRate*f2));
      sv.out1=static_cast<float>(w1);sv.out2=static_cast<float>(w2);
      const double bassRamp=.12+.88*clamp((index-18)/36.,0.,1.);
      sv.rimScale=static_cast<float>(3.5e-4*bassRamp);
      sv.airScale=static_cast<float>(7.0e-5*bassRamp);
    }else c.shankSlot=-1;
    // Allocate per-key deterministic felt-on-wire impact noise burst.
    if(c.pluckMode||needStrikeMech){
      c.feltSlot=index;
      FeltBurst& fb=feltPool[c.feltSlot];
      fb=FeltBurst{};
      fb.active=true;fb.key=index;fb.place=kPlace;fb.share=kShare;
      // Smoothly crossfade felt-on-wire impact noise across F#5..D#6 (keys 57..66)
      // with parallel two-band BPs extending into 5.0-6.8 kHz in the top octave
      // (no hard boolean flip at MIDI 81 and no 4 kHz brickwall cutting >4 kHz attack air).
      const double topW=cosineRamp((index-57.)/9.);
      const double topU=clamp((index-60.)/27.,0.,1.);
      const double vNorm=clamp(static_cast<double>(velocity),0.,1.);
      const double topVel=mix(1.,.004+.996*vNorm*vNorm,topW);
      const double softScale=math::Pow(10.,.65*controls.hammer-mix(1.2,4.0,topW)*controls.felt-(upright?0:.35*soft));
      const double compassScale=(.25+.75*clamp((index-8)/40.,0.,1.))*clamp((index-2)/6.,0.,1.);
      const double rateNorm=math::Sqrt(sampleRate/48000.);
      // The blow's burst goes over to the plectrum's tick with Amount
      // (c.pluckFeltWeight, 0 unprepared), so the pot's last step is no jump.
      const double tick=c.pluckFeltWeight;
      const double topVelHi=mix(1.,.002+.998*vNorm*vNorm*vNorm,topW);
      const double fcLo=mix(mix(mix(1200.,2400.,u),mix(2800.,3800.,topU),topW),2500.,tick);
      const double fcHi=mix(mix(mix(2800.,4600.,u),mix(5000.,6800.,topU),topW),mix(4200.,6000.,u),tick);
      fb.bpLo=filters::Design(Shape::BandPass,std::min(.44*sampleRate,fcLo),mix(mix(1.3,1.2,topW),1.5,tick),0.,sampleRate);
      fb.bpHi=filters::Design(Shape::BandPass,std::min(.44*sampleRate,fcHi),mix(mix(1.2,1.5,topW),1.5,tick),0.,sampleRate);
      // Scale pp felt-on-wire burst with vNorm^2 below topW to avoid soft-chord attack puff.
      fb.loGain=static_cast<float>(mix(mix(.22+.78*vNorm*vNorm,.55*topVel,topW)*softScale*compassScale,.75,tick)*rateNorm);
      fb.hiGain=static_cast<float>(mix(mix(.55*(.08+.72*vNorm*vNorm),.65*topVelHi,topW)*softScale*compassScale,.90,tick)*rateNorm);
      fb.rimScale=static_cast<float>(mix(4.5e-5,7.5e-5,topW)*c.hammerWeight);
      fb.airScale=static_cast<float>(mix(9.0e-5,4.8e-4,topW)*c.hammerWeight);
      fb.pluckRimScale=static_cast<float>(5.0e-5*tick);fb.pluckAirScale=static_cast<float>(2.6e-4*tick);
      fb.envDecay=static_cast<float>(math::Exp(-1./(mix(mix(.003,.0042,topW),.0025,tick)*sampleRate)));
      std::uint32_t seed=chance^(static_cast<std::uint32_t>(index+1)*2654435761u);
      if(!seed)seed=0x9e3779b9u;
      fb.rng=math::Random(seed);
    }else c.feltSlot=-1;
  }
  // Contacts run one at a time through the whole span. Several blows
  // on one key can leave the strings in the opposite order. The first
  // departure cancels a pending backcheck, the last sets the next one.
  struct CatchChange {int first=chunk,last=-1,delay;float push;};
  // One step of the hammer and all 1..3 strings of the unison together using
  // Sherman-Morrison on the rank-1 hammer-coupling system (D + a 1 dF^T) dx = r.
  KEYRA_NOINLINE void runContact(Contact& c,int frames,CatchChange& change) noexcept {
    Voice& v=voices[c.key];
    if(c.pluckActive){
      const int sCount=c.strings;
      for(int s=0;s<frames;++s){
        double sumAvg=0;
        for(int j=0;j<sCount;++j){
          double fj=0;
          if(c.pluckAge>=c.pluckMuteEnd&&c.pluckAge<c.pluckSamples[j]){
            const int span=std::max(1,c.pluckSamples[j]-c.pluckMuteEnd);
            fj=c.pluckPeak[j]*static_cast<double>(c.pluckAge-c.pluckMuteEnd+1)/span;
          }else if(c.pluckAge==c.pluckSamples[j]&&c.feltSlot>=0){
            feltPool[c.feltSlot].drive[s]+=static_cast<float>(c.pluckFeltWeight*fastSqrt(c.pluckPeak[j]));
          }
          const float f=static_cast<float>(fj);
          v.force[j][s]+=f;
          if(c.attackLeft)c.attackForce[j][s]+=f;
          sumAvg+=fj;
        }
        const float sAll=static_cast<float>(sumAvg);
        v.force[3][s]+=sAll;
        if(c.attackLeft)c.attackForce[3][s]+=sAll;
        ++c.pluckAge;
        if(!c.hammerActive)++c.age;
        if(c.pluckAge>c.pluckMaxSamples){c.pluckActive=false;break;}
      }
    }
    if(!c.hammerActive){c.active=c.pluckActive;return;}
    const double dt=1./(sampleRate*substeps),halfDt=.5*dt;
    const int sCount=c.strings,apart=c.apart,n=c.partials;
    const int apartUp8=(apart+7)&~7;
    const int hiEnd=(apart<n&&(apart&7)==0)?((n+7)&~7):n;
    const double invSCount=1./sCount,invSubsteps=1./substeps;
    for(int s=0;s<frames;++s){
      double total[3]{},compRate=0;
      for(int sub=0;sub<substeps;++sub){
        const auto rotateAndSum1=[&](auto hasForceTag,float* r,float* im,const float* tr,const float* ti,int k0,int k1,float pf) noexcept {
          constexpr bool hasForce=decltype(hasForceTag)::value;
          [[maybe_unused]] const Float4 fv=Float4::Splat(pf);
          Float4 low=Float4::Splat(0),high=Float4::Splat(0);
          int k=k0;
          for(;k+8<=k1;k+=8){
            {
              Float4 ra=Float4::Load(r+k),ia=Float4::Load(im+k);
              const Float4 tra=Float4::Load(tr+k),tia=Float4::Load(ti+k);
              if constexpr(hasForce){
                const Float4 d=Float4::Load(c.drive+k)*fv;
                ra=math::MulAdd(ra,tra,d);ia=math::MulAdd(ia,tia,d);
              }
              const Float4 nr=math::MulSub(tra*ra,tia,ia),ni=math::MulAdd(tra*ia,tia,ra);
              nr.Store(r+k);ni.Store(im+k);
              low=math::MulAdd(low,Float4::Load(c.shape+k),ni);
            }
            {
              Float4 rb=Float4::Load(r+k+4),ib=Float4::Load(im+k+4);
              const Float4 trb=Float4::Load(tr+k+4),tib=Float4::Load(ti+k+4);
              if constexpr(hasForce){
                const Float4 d=Float4::Load(c.drive+k+4)*fv;
                rb=math::MulAdd(rb,trb,d);ib=math::MulAdd(ib,tib,d);
              }
              const Float4 nr=math::MulSub(trb*rb,tib,ib),ni=math::MulAdd(trb*ib,tib,rb);
              nr.Store(r+k+4);ni.Store(im+k+4);
              high=math::MulAdd(high,Float4::Load(c.shape+k+4),ni);
            }
          }
          float rest=0;
          if(k+4<=k1){
            Float4 ra=Float4::Load(r+k),ia=Float4::Load(im+k);
            const Float4 tra=Float4::Load(tr+k),tia=Float4::Load(ti+k);
            if constexpr(hasForce){
              const Float4 d=Float4::Load(c.drive+k)*fv;
              ra=math::MulAdd(ra,tra,d);ia=math::MulAdd(ia,tia,d);
            }
            const Float4 nr=math::MulSub(tra*ra,tia,ia),ni=math::MulAdd(tra*ia,tia,ra);
            nr.Store(r+k);ni.Store(im+k);
            const Float4 pr=Float4::Load(c.shape+k)*ni;
            rest+=(pr[0]+pr[1])+(pr[2]+pr[3]);
            k+=4;
          }
          for(;k<k1;++k){
            float rk=r[k],ik=im[k];
            if constexpr(hasForce){
              const float d=c.drive[k]*pf;
              rk+=tr[k]*d;ik+=ti[k]*d;
            }
            const float nr=tr[k]*rk-ti[k]*ik;
            im[k]=ti[k]*rk+tr[k]*ik;r[k]=nr;
            rest+=c.shape[k]*im[k];
          }
          return ((low[0]+low[1])+(low[2]+low[3]))+((high[0]+high[1])+(high[2]+high[3]))+rest;
        };
        float yLo[3]{};
        if(sCount==3&&apart>0){
          const auto runS3=[&](auto hasForceTag) noexcept {
            constexpr bool hasForce=decltype(hasForceTag)::value;
            const Float4 pf0=Float4::Splat(c.pendingForce[0]),pf1=Float4::Splat(c.pendingForce[1]),pf2=Float4::Splat(c.pendingForce[2]);
            Float4 low0=Float4::Splat(0),high0=Float4::Splat(0),low1=Float4::Splat(0),high1=Float4::Splat(0),low2=Float4::Splat(0),high2=Float4::Splat(0);
            const auto step3=[&](int idx,Float4& a0,Float4& a1,Float4& a2) noexcept {
              const Float4 sh=Float4::Load(c.shape+idx);
              [[maybe_unused]] const Float4 drv=hasForce?Float4::Load(c.drive+idx):Float4::Splat(0.f);
              const auto one=[&](int j,Float4 pf,Float4& acc) noexcept {
                Float4 r=Float4::Load(c.reS[j]+idx),im=Float4::Load(c.imS[j]+idx);
                const Float4 tr=Float4::Load(c.turnReS[j]+idx),ti=Float4::Load(c.turnImS[j]+idx);
                if constexpr(hasForce){
                  const Float4 d=drv*pf;
                  r=math::MulAdd(r,tr,d);im=math::MulAdd(im,ti,d);
                }
                const Float4 nr=math::MulSub(tr*r,ti,im),ni=math::MulAdd(tr*im,ti,r);
                nr.Store(c.reS[j]+idx);ni.Store(c.imS[j]+idx);
                acc=math::MulAdd(acc,sh,ni);
              };
              one(0,pf0,a0);one(1,pf1,a1);one(2,pf2,a2);
            };
            for(int k=0;k<apartUp8;k+=8){step3(k,low0,low1,low2);step3(k+4,high0,high1,high2);}
            yLo[0]=((low0[0]+low0[1])+(low0[2]+low0[3]))+((high0[0]+high0[1])+(high0[2]+high0[3]));
            yLo[1]=((low1[0]+low1[1])+(low1[2]+low1[3]))+((high1[0]+high1[1])+(high1[2]+high1[3]));
            yLo[2]=((low2[0]+low2[1])+(low2[2]+low2[3]))+((high2[0]+high2[1])+(high2[2]+high2[3]));
          };
          if(c.pendingForce[0]>0.f||c.pendingForce[1]>0.f||c.pendingForce[2]>0.f)runS3(std::true_type{});
          else runS3(std::false_type{});
        }else if(sCount==2&&apart>0){
          const auto runS2=[&](auto hasForceTag) noexcept {
            constexpr bool hasForce=decltype(hasForceTag)::value;
            const Float4 pf0=Float4::Splat(c.pendingForce[0]),pf1=Float4::Splat(c.pendingForce[1]);
            Float4 low0=Float4::Splat(0),high0=Float4::Splat(0),low1=Float4::Splat(0),high1=Float4::Splat(0);
            const auto step2=[&](int idx,Float4& a0,Float4& a1) noexcept {
              const Float4 sh=Float4::Load(c.shape+idx);
              [[maybe_unused]] const Float4 drv=hasForce?Float4::Load(c.drive+idx):Float4::Splat(0.f);
              const auto one=[&](int j,Float4 pf,Float4& acc) noexcept {
                Float4 r=Float4::Load(c.reS[j]+idx),im=Float4::Load(c.imS[j]+idx);
                const Float4 tr=Float4::Load(c.turnReS[j]+idx),ti=Float4::Load(c.turnImS[j]+idx);
                if constexpr(hasForce){
                  const Float4 d=drv*pf;
                  r=math::MulAdd(r,tr,d);im=math::MulAdd(im,ti,d);
                }
                const Float4 nr=math::MulSub(tr*r,ti,im),ni=math::MulAdd(tr*im,ti,r);
                nr.Store(c.reS[j]+idx);ni.Store(c.imS[j]+idx);
                acc=math::MulAdd(acc,sh,ni);
              };
              one(0,pf0,a0);one(1,pf1,a1);
            };
            for(int k=0;k<apartUp8;k+=8){step2(k,low0,low1);step2(k+4,high0,high1);}
            yLo[0]=((low0[0]+low0[1])+(low0[2]+low0[3]))+((high0[0]+high0[1])+(high0[2]+high0[3]));
            yLo[1]=((low1[0]+low1[1])+(low1[2]+low1[3]))+((high1[0]+high1[1])+(high1[2]+high1[3]));
          };
          if(c.pendingForce[0]>0.f||c.pendingForce[1]>0.f)runS2(std::true_type{});
          else runS2(std::false_type{});
        }else if(apart>0){
          for(int j=0;j<sCount;++j){
            const float pf=c.pendingForce[j];
            yLo[j]=pf>0.f?rotateAndSum1(std::true_type{},c.reS[j],c.imS[j],c.turnReS[j],c.turnImS[j],0,apartUp8,pf)
                         :rotateAndSum1(std::false_type{},c.reS[j],c.imS[j],c.turnReS[j],c.turnImS[j],0,apartUp8,0.f);
          }
        }
        float yHi=0.f;
        if(apart<n){
          yHi=c.pendingFHi>0.f
            ?rotateAndSum1(std::true_type{},c.reHi,c.imHi,c.turnReHi,c.turnImHi,apart,hiEnd,c.pendingFHi)
            :rotateAndSum1(std::false_type{},c.reHi,c.imHi,c.turnReHi,c.turnImHi,apart,hiEnd,0.f);
        }
        const double freeDisp[physics::StulovUnisonContact::kMaxStrings]{
          yLo[0]+yHi,
          sCount>1?yLo[1]+yHi:0.,
          sCount>2?yLo[2]+yHi:0.
        };
        const auto step=c.unison.Step(freeDisp);
        total[0]+=step.force[0];
        total[1]+=step.force[1];
        total[2]+=step.force[2];
        if(step.totalForce>0.){
          const double vHalf=c.unison.Velocity()-halfDt*c.unison.LastAcceleration();
          if(vHalf>0.)compRate=std::max(compRate,vHalf);
        }
        c.pendingForce[0]=static_cast<float>(step.force[0]);
        c.pendingForce[1]=static_cast<float>(step.force[1]);
        c.pendingForce[2]=static_cast<float>(step.force[2]);
        c.pendingFHi=static_cast<float>(step.totalForce*invSCount);
      }
      float sumAvg=0;
      for(int j=0;j<sCount;++j){
        const float avg=static_cast<float>(total[j]*invSubsteps)*c.hammerForce;
        v.force[j][s]+=avg;
        if(c.attackLeft)c.attackForce[j][s]+=avg;
        sumAvg+=avg;
      }
      v.force[3][s]+=sumAvg;
      if(c.attackLeft)c.attackForce[3][s]+=sumAvg;
      if(sumAvg>0){
        if(c.shankSlot>=0)shankPool[c.shankSlot].pending[s]+=sumAvg;
        if(c.feltSlot>=0)
          feltPool[c.feltSlot].drive[s]+=static_cast<float>(fastSqrt(sumAvg)*(.2+fastSqrt(compRate)));
      }
      ++c.age;
      // The hammer has left once it is falling back clear of the strings.
      const double vel=c.unison.Velocity();
      const double deepest=c.unison.DeepestCompression();
      const bool departed=vel<0&&c.unison.Position()-c.start<-2*deepest-1e-5;
      if(departed||c.age>sampleRate*.08){
        c.hammerActive=false;
        auto& last=returns[c.key];
        if(last.contact==&c){
          last.contactFrames=c.age;
          last.compression=static_cast<float>(clamp(deepest*c.invCore/napKnee,0.,1.))*c.hammerWeight;
        }
        if(departed){
          const float mCatch=cachedStrikeMechanicsGain;
          const Design& d=table->design;const double back=-vel;
          // A grand's hammer falls to the backcheck: catchRun at the speed it
          // left with and under gravity, which tells only on slow blows (at
          // 1.4 m/s 7.7 ms for 7.9, at 0.1 m/s 38 ms for 110). An upright's
          // comes back sideways on its spring, left at its own speed.
          const double run=d.upright?d.catchRun/back:(math::Sqrt(back*back+2*gravity*d.catchRun)-back)/gravity;
          const double delay=sampleRate*(d.catchSeconds+run)*c.late;
          if((mCatch>0.f||mechBusEnabled)&&delay<=std::numeric_limits<int>::max()){
            if(change.last<0&&catchIn[c.key]<0&&catchAt[c.key][0]==0&&catchAt[c.key][1]==0&&catchAt[c.key][2]==0&&catchAt[c.key][3]==0)++catches;
            change.first=std::min(change.first,s);
            if(s>=change.last){
              change.last=s;change.delay=static_cast<int>(delay);
              change.push=static_cast<float>(c.catchMass*back*c.strength*sampleRate*c.hammerWeight);
            }
          }
        }
        break;
      }
    }
    c.active=c.hammerActive||c.pluckActive;
  }
  // Register-resident mode-outer 2-pole free-decay inner loop (16 modes/group):
  // `bridge[k]` is pre-folded into (y0, y1) at enterTwoPole so each mode stays in
  // SIMD registers across the chunk with zero per-sample output multiplies.
  static void runTwoPole(const Voice& v,StringMotion& motion,int offset,int kStart,int kEnd,float planeGain,float* out,int frames) noexcept {
    if(kStart>=kEnd||frames<=0)return;
    const float* a1=v.a1+offset;
    const float* a2=v.a2+offset;
    float* y0Ptr=motion.im+offset;
    float* y1Ptr=motion.re+offset;
    if(kEnd-kStart<4){
      float scalarAcc[chunk]{};
      for(int k=kStart;k<kEnd;++k){
        const float c1=a1[k],c2=a2[k];
        float y0=y0Ptr[k],y1=y1Ptr[k];
        int s=0;
        for(;s+1<frames;s+=2){
          scalarAcc[s]+=y0;scalarAcc[s+1]+=y1;
          y0=c2*y0+c1*y1;y1=c2*y1+c1*y0;
        }
        if(s<frames){
          scalarAcc[s]+=y0;
          const float n=c2*y0+c1*y1;y0=y1;y1=n;
        }
        y0Ptr[k]=y0;y1Ptr[k]=y1;
      }
      for(int s=0;s<frames;++s)out[s]+=planeGain*scalarAcc[s];
      return;
    }
    alignas(16) Float4 acc[chunk]{};
    int k=kStart;
    for(;k+16<=kEnd;k+=16){
      const Float4 c1_0=Float4::Load(a1+k),c2_0=Float4::Load(a2+k);
      const Float4 c1_1=Float4::Load(a1+k+4),c2_1=Float4::Load(a2+k+4);
      const Float4 c1_2=Float4::Load(a1+k+8),c2_2=Float4::Load(a2+k+8);
      const Float4 c1_3=Float4::Load(a1+k+12),c2_3=Float4::Load(a2+k+12);
      Float4 y0_0=Float4::Load(y0Ptr+k),y1_0=Float4::Load(y1Ptr+k);
      Float4 y0_1=Float4::Load(y0Ptr+k+4),y1_1=Float4::Load(y1Ptr+k+4);
      Float4 y0_2=Float4::Load(y0Ptr+k+8),y1_2=Float4::Load(y1Ptr+k+8);
      Float4 y0_3=Float4::Load(y0Ptr+k+12),y1_3=Float4::Load(y1Ptr+k+12);
      int s=0;
      for(;s+1<frames;s+=2){
        acc[s]+=(y0_0+y0_1)+(y0_2+y0_3);
        acc[s+1]+=(y1_0+y1_1)+(y1_2+y1_3);
        y0_0=math::MulAdd(c2_0*y0_0,c1_0,y1_0);
        y0_1=math::MulAdd(c2_1*y0_1,c1_1,y1_1);
        y0_2=math::MulAdd(c2_2*y0_2,c1_2,y1_2);
        y0_3=math::MulAdd(c2_3*y0_3,c1_3,y1_3);
        y1_0=math::MulAdd(c2_0*y1_0,c1_0,y0_0);
        y1_1=math::MulAdd(c2_1*y1_1,c1_1,y0_1);
        y1_2=math::MulAdd(c2_2*y1_2,c1_2,y0_2);
        y1_3=math::MulAdd(c2_3*y1_3,c1_3,y0_3);
      }
      if(s<frames){
        acc[s]+=(y0_0+y0_1)+(y0_2+y0_3);
        const Float4 n0=math::MulAdd(c2_0*y0_0,c1_0,y1_0);y0_0=y1_0;y1_0=n0;
        const Float4 n1=math::MulAdd(c2_1*y0_1,c1_1,y1_1);y0_1=y1_1;y1_1=n1;
        const Float4 n2=math::MulAdd(c2_2*y0_2,c1_2,y1_2);y0_2=y1_2;y1_2=n2;
        const Float4 n3=math::MulAdd(c2_3*y0_3,c1_3,y1_3);y0_3=y1_3;y1_3=n3;
      }
      y0_0.Store(y0Ptr+k);y1_0.Store(y1Ptr+k);
      y0_1.Store(y0Ptr+k+4);y1_1.Store(y1Ptr+k+4);
      y0_2.Store(y0Ptr+k+8);y1_2.Store(y1Ptr+k+8);
      y0_3.Store(y0Ptr+k+12);y1_3.Store(y1Ptr+k+12);
    }
    if(k+8<=kEnd){
      const Float4 c1_0=Float4::Load(a1+k),c2_0=Float4::Load(a2+k);
      const Float4 c1_1=Float4::Load(a1+k+4),c2_1=Float4::Load(a2+k+4);
      Float4 y0_0=Float4::Load(y0Ptr+k),y1_0=Float4::Load(y1Ptr+k);
      Float4 y0_1=Float4::Load(y0Ptr+k+4),y1_1=Float4::Load(y1Ptr+k+4);
      int s=0;
      for(;s+1<frames;s+=2){
        acc[s]+=y0_0+y0_1;acc[s+1]+=y1_0+y1_1;
        y0_0=math::MulAdd(c2_0*y0_0,c1_0,y1_0);
        y0_1=math::MulAdd(c2_1*y0_1,c1_1,y1_1);
        y1_0=math::MulAdd(c2_0*y1_0,c1_0,y0_0);
        y1_1=math::MulAdd(c2_1*y1_1,c1_1,y0_1);
      }
      if(s<frames){
        acc[s]+=y0_0+y0_1;
        const Float4 n0=math::MulAdd(c2_0*y0_0,c1_0,y1_0);y0_0=y1_0;y1_0=n0;
        const Float4 n1=math::MulAdd(c2_1*y0_1,c1_1,y1_1);y0_1=y1_1;y1_1=n1;
      }
      y0_0.Store(y0Ptr+k);y1_0.Store(y1Ptr+k);
      y0_1.Store(y0Ptr+k+4);y1_1.Store(y1Ptr+k+4);
      k+=8;
    }
    for(;k+4<=kEnd;k+=4){
      const Float4 c1=Float4::Load(a1+k),c2=Float4::Load(a2+k);
      Float4 y0=Float4::Load(y0Ptr+k),y1=Float4::Load(y1Ptr+k);
      int s=0;
      for(;s+1<frames;s+=2){
        acc[s]+=y0;acc[s+1]+=y1;
        y0=math::MulAdd(c2*y0,c1,y1);y1=math::MulAdd(c2*y1,c1,y0);
      }
      if(s<frames){
        acc[s]+=y0;
        const Float4 n=math::MulAdd(c2*y0,c1,y1);y0=y1;y1=n;
      }
      y0.Store(y0Ptr+k);y1.Store(y1Ptr+k);
    }
    if(k<kEnd){
      float scalarAcc[chunk]{};
      for(;k<kEnd;++k){
        const float c1=a1[k],c2=a2[k];
        float y0=y0Ptr[k],y1=y1Ptr[k];
        int s=0;
        for(;s+1<frames;s+=2){
          scalarAcc[s]+=y0;scalarAcc[s+1]+=y1;
          y0=c2*y0+c1*y1;y1=c2*y1+c1*y0;
        }
        if(s<frames){
          scalarAcc[s]+=y0;
          const float n=c2*y0+c1*y1;y0=y1;y1=n;
        }
        y0Ptr[k]=y0;y1Ptr[k]=y1;
      }
      for(int s=0;s<frames;++s)
        out[s]+=planeGain*(((acc[s][0]+acc[s][1])+(acc[s][2]+acc[s][3]))+scalarAcc[s]);
    }else{
      for(int s=0;s<frames;++s)
        out[s]+=planeGain*((acc[s][0]+acc[s][1])+(acc[s][2]+acc[s][3]));
    }
  }
  template<bool hasCoupling,bool forcing=false>
  static void runComplex1(const Voice& v,StringMotion& motion,int offset,int kStart,int kEnd,float planeGain,const float* forcePtr,float* out,int frames) noexcept {
    if(kStart>=kEnd||frames<=0)return;
    const float* trPtr=v.turnRe+offset;
    const float* tiPtr=v.turnIm+offset;
    [[maybe_unused]] const float* drvPtr=v.drive+offset;
    float* rePtr=motion.re+offset;
    float* imPtr=motion.im+offset;
    alignas(16) Float4 acc[chunk];
    std::fill_n(acc,frames,Float4::Splat(0));
    int k=kStart;
    const auto stepVec=[&](Float4& re,Float4& im,Float4 tr,Float4 ti,[[maybe_unused]] Float4 cr,[[maybe_unused]] Float4 ci,[[maybe_unused]] Float4 drv,[[maybe_unused]] Float4 fv) noexcept {
      Float4 nr=math::MulSub(tr*re,ti,im),ni=math::MulAdd(tr*im,ti,re);
      if constexpr(hasCoupling){
        nr=nr-math::MulSub(cr*re,ci,im);
        ni=ni-math::MulAdd(cr*im,ci,re);
      }
      if constexpr(forcing)nr=math::MulAdd(nr,drv,fv);
      re=nr;im=ni;
    };
#if defined(__aarch64__) || defined(_M_ARM64)
    if constexpr(!hasCoupling&&!forcing){
      for(;k+16<=kEnd;k+=16){
        const Float4 tr0=Float4::Load(trPtr+k),ti0=Float4::Load(tiPtr+k),br0=Float4::Load(v.bridge+k);
        const Float4 tr1=Float4::Load(trPtr+k+4),ti1=Float4::Load(tiPtr+k+4),br1=Float4::Load(v.bridge+k+4);
        const Float4 tr2=Float4::Load(trPtr+k+8),ti2=Float4::Load(tiPtr+k+8),br2=Float4::Load(v.bridge+k+8);
        const Float4 tr3=Float4::Load(trPtr+k+12),ti3=Float4::Load(tiPtr+k+12),br3=Float4::Load(v.bridge+k+12);
        Float4 re0=Float4::Load(rePtr+k),im0=Float4::Load(imPtr+k);
        Float4 re1=Float4::Load(rePtr+k+4),im1=Float4::Load(imPtr+k+4);
        Float4 re2=Float4::Load(rePtr+k+8),im2=Float4::Load(imPtr+k+8);
        Float4 re3=Float4::Load(rePtr+k+12),im3=Float4::Load(imPtr+k+12);
        const Float4 zero{};
        for(int s=0;s<frames;++s){
          Float4 a=acc[s];
          a=math::MulAdd(a,br0,im0);
          a=math::MulAdd(a,br1,im1);
          a=math::MulAdd(a,br2,im2);
          acc[s]=math::MulAdd(a,br3,im3);
          stepVec(re0,im0,tr0,ti0,zero,zero,zero,zero);
          stepVec(re1,im1,tr1,ti1,zero,zero,zero,zero);
          stepVec(re2,im2,tr2,ti2,zero,zero,zero,zero);
          stepVec(re3,im3,tr3,ti3,zero,zero,zero,zero);
        }
        re0.Store(rePtr+k);im0.Store(imPtr+k);
        re1.Store(rePtr+k+4);im1.Store(imPtr+k+4);
        re2.Store(rePtr+k+8);im2.Store(imPtr+k+8);
        re3.Store(rePtr+k+12);im3.Store(imPtr+k+12);
      }
    }else if constexpr(!hasCoupling&&forcing){
      for(;k+12<=kEnd;k+=12){
        const Float4 tr0=Float4::Load(trPtr+k),ti0=Float4::Load(tiPtr+k),br0=Float4::Load(v.bridge+k),d0=Float4::Load(drvPtr+k);
        const Float4 tr1=Float4::Load(trPtr+k+4),ti1=Float4::Load(tiPtr+k+4),br1=Float4::Load(v.bridge+k+4),d1=Float4::Load(drvPtr+k+4);
        const Float4 tr2=Float4::Load(trPtr+k+8),ti2=Float4::Load(tiPtr+k+8),br2=Float4::Load(v.bridge+k+8),d2=Float4::Load(drvPtr+k+8);
        Float4 re0=Float4::Load(rePtr+k),im0=Float4::Load(imPtr+k);
        Float4 re1=Float4::Load(rePtr+k+4),im1=Float4::Load(imPtr+k+4);
        Float4 re2=Float4::Load(rePtr+k+8),im2=Float4::Load(imPtr+k+8);
        const Float4 zero{};
        for(int s=0;s<frames;++s){
          const Float4 fv=Float4::Splat(forcePtr[s]);
          acc[s]=math::MulAdd(math::MulAdd(math::MulAdd(acc[s],br0,im0),br1,im1),br2,im2);
          stepVec(re0,im0,tr0,ti0,zero,zero,d0,fv);
          stepVec(re1,im1,tr1,ti1,zero,zero,d1,fv);
          stepVec(re2,im2,tr2,ti2,zero,zero,d2,fv);
        }
        re0.Store(rePtr+k);im0.Store(imPtr+k);
        re1.Store(rePtr+k+4);im1.Store(imPtr+k+4);
        re2.Store(rePtr+k+8);im2.Store(imPtr+k+8);
      }
    }else if constexpr(hasCoupling&&!forcing){
      for(;k+12<=kEnd;k+=12){
        const Float4 tr0=Float4::Load(trPtr+k),ti0=Float4::Load(tiPtr+k),br0=Float4::Load(v.bridge+k);
        const Float4 tr1=Float4::Load(trPtr+k+4),ti1=Float4::Load(tiPtr+k+4),br1=Float4::Load(v.bridge+k+4);
        const Float4 tr2=Float4::Load(trPtr+k+8),ti2=Float4::Load(tiPtr+k+8),br2=Float4::Load(v.bridge+k+8);
        const Float4 cr0=Float4::Load(v.couplingRe+k),ci0=Float4::Load(v.couplingIm+k);
        const Float4 cr1=Float4::Load(v.couplingRe+k+4),ci1=Float4::Load(v.couplingIm+k+4);
        const Float4 cr2=Float4::Load(v.couplingRe+k+8),ci2=Float4::Load(v.couplingIm+k+8);
        Float4 re0=Float4::Load(rePtr+k),im0=Float4::Load(imPtr+k);
        Float4 re1=Float4::Load(rePtr+k+4),im1=Float4::Load(imPtr+k+4);
        Float4 re2=Float4::Load(rePtr+k+8),im2=Float4::Load(imPtr+k+8);
        const Float4 zero{};
        for(int s=0;s<frames;++s){
          acc[s]=math::MulAdd(math::MulAdd(math::MulAdd(acc[s],br0,im0),br1,im1),br2,im2);
          stepVec(re0,im0,tr0,ti0,cr0,ci0,zero,zero);
          stepVec(re1,im1,tr1,ti1,cr1,ci1,zero,zero);
          stepVec(re2,im2,tr2,ti2,cr2,ci2,zero,zero);
        }
        re0.Store(rePtr+k);im0.Store(imPtr+k);
        re1.Store(rePtr+k+4);im1.Store(imPtr+k+4);
        re2.Store(rePtr+k+8);im2.Store(imPtr+k+8);
      }
    }
#endif
    {
      for(;k+8<=kEnd;k+=8){
        const Float4 tr0=Float4::Load(trPtr+k),ti0=Float4::Load(tiPtr+k),br0=Float4::Load(v.bridge+k);
        const Float4 tr1=Float4::Load(trPtr+k+4),ti1=Float4::Load(tiPtr+k+4),br1=Float4::Load(v.bridge+k+4);
        [[maybe_unused]] Float4 cr0{},ci0{},cr1{},ci1{};
        if constexpr(hasCoupling){
          cr0=Float4::Load(v.couplingRe+k);ci0=Float4::Load(v.couplingIm+k);
          cr1=Float4::Load(v.couplingRe+k+4);ci1=Float4::Load(v.couplingIm+k+4);
        }
        [[maybe_unused]] Float4 d0{},d1{};
        if constexpr(forcing){d0=Float4::Load(drvPtr+k);d1=Float4::Load(drvPtr+k+4);}
        Float4 re0=Float4::Load(rePtr+k),im0=Float4::Load(imPtr+k);
        Float4 re1=Float4::Load(rePtr+k+4),im1=Float4::Load(imPtr+k+4);
        for(int s=0;s<frames;++s){
          [[maybe_unused]] const Float4 fv=forcing?Float4::Splat(forcePtr[s]):Float4::Splat(0.f);
          acc[s]=math::MulAdd(math::MulAdd(acc[s],br0,im0),br1,im1);
          stepVec(re0,im0,tr0,ti0,cr0,ci0,d0,fv);
          stepVec(re1,im1,tr1,ti1,cr1,ci1,d1,fv);
        }
        re0.Store(rePtr+k);im0.Store(imPtr+k);
        re1.Store(rePtr+k+4);im1.Store(imPtr+k+4);
      }
    }
    for(;k+4<=kEnd;k+=4){
      const Float4 tr=Float4::Load(trPtr+k),ti=Float4::Load(tiPtr+k),br=Float4::Load(v.bridge+k);
      [[maybe_unused]] Float4 cr{},ci{};
      if constexpr(hasCoupling){cr=Float4::Load(v.couplingRe+k);ci=Float4::Load(v.couplingIm+k);}
      [[maybe_unused]] const Float4 d=forcing?Float4::Load(drvPtr+k):Float4::Splat(0.f);
      Float4 re=Float4::Load(rePtr+k),im=Float4::Load(imPtr+k);
      for(int s=0;s<frames;++s){
        [[maybe_unused]] const Float4 fv=forcing?Float4::Splat(forcePtr[s]):Float4::Splat(0.f);
        acc[s]=math::MulAdd(acc[s],br,im);
        stepVec(re,im,tr,ti,cr,ci,d,fv);
      }
      re.Store(rePtr+k);im.Store(imPtr+k);
    }
    if(k<kEnd){
      float tailAcc[chunk];
      std::fill_n(tailAcc,frames,0.f);
      for(;k<kEnd;++k){
        const float tr=trPtr[k],ti=tiPtr[k],br=v.bridge[k];
        const float cr=hasCoupling?v.couplingRe[k]:0.f,ci=hasCoupling?v.couplingIm[k]:0.f;
        [[maybe_unused]] const float drv=forcing?drvPtr[k]:0.f;
        float re=rePtr[k],im=imPtr[k];
        for(int s=0;s<frames;++s){
          tailAcc[s]+=br*im;
          float nr=tr*re-ti*im,ni=ti*re+tr*im;
          if constexpr(hasCoupling){
            nr-=cr*re-ci*im;ni-=cr*im+ci*re;
          }
          if constexpr(forcing)nr+=drv*forcePtr[s];
          re=nr;im=ni;
        }
        rePtr[k]=re;imPtr[k]=im;
      }
      for(int s=0;s<frames;++s)
        out[s]+=planeGain*(((acc[s][0]+acc[s][1])+(acc[s][2]+acc[s][3]))+tailAcc[s]);
    }else{
      for(int s=0;s<frames;++s)
        out[s]+=planeGain*((acc[s][0]+acc[s][1])+(acc[s][2]+acc[s][3]));
    }
  }
  template<int strings>
  static void runAcrossComplex1(const Voice& v,StringMotion& motion,int kEnd,float* out,int frames) noexcept {
    if(kEnd<=0||frames<=0)return;
    const bool hasAcc=(kEnd>=4);
    alignas(16) Float4 acc[strings][chunk];
    float tailAcc[strings][chunk];
    const auto runEight=[&](auto firstTag,int kIdx) noexcept {
      constexpr bool firstBlock=decltype(firstTag)::value;
      const Float4 br0=Float4::Load(v.bridge+kIdx),br1=Float4::Load(v.bridge+kIdx+4);
      Float4 re0[strings],im0[strings],tr0[strings],ti0[strings];
      Float4 re1[strings],im1[strings],tr1[strings],ti1[strings];
#if defined(__clang__)
#pragma unroll
#endif
      for(int j=0;j<strings;++j){
        const int at=planeStart[3+j]+kIdx;
        re0[j]=Float4::Load(motion.re+at);im0[j]=Float4::Load(motion.im+at);
        tr0[j]=Float4::Load(v.turnRe+at);ti0[j]=Float4::Load(v.turnIm+at);
        re1[j]=Float4::Load(motion.re+at+4);im1[j]=Float4::Load(motion.im+at+4);
        tr1[j]=Float4::Load(v.turnRe+at+4);ti1[j]=Float4::Load(v.turnIm+at+4);
      }
      for(int s=0;s<frames;++s){
#if defined(__clang__)
#pragma unroll
#endif
        for(int j=0;j<strings;++j){
          const Float4 a=firstBlock?(br0*im0[j]):math::MulAdd(acc[j][s],br0,im0[j]);
          acc[j][s]=math::MulAdd(a,br1,im1[j]);
          const Float4 nr0=math::MulSub(tr0[j]*re0[j],ti0[j],im0[j]),ni0=math::MulAdd(tr0[j]*im0[j],ti0[j],re0[j]);
          re0[j]=nr0;im0[j]=ni0;
          const Float4 nr1=math::MulSub(tr1[j]*re1[j],ti1[j],im1[j]),ni1=math::MulAdd(tr1[j]*im1[j],ti1[j],re1[j]);
          re1[j]=nr1;im1[j]=ni1;
        }
      }
#if defined(__clang__)
#pragma unroll
#endif
      for(int j=0;j<strings;++j){
        const int at=planeStart[3+j]+kIdx;
        re0[j].Store(motion.re+at);im0[j].Store(motion.im+at);
        re1[j].Store(motion.re+at+4);im1[j].Store(motion.im+at+4);
      }
    };
    const auto runFour=[&](auto firstTag,int kIdx) noexcept {
      constexpr bool firstBlock=decltype(firstTag)::value;
      const Float4 br=Float4::Load(v.bridge+kIdx);
      Float4 re[strings],im[strings],tr[strings],ti[strings];
      for(int j=0;j<strings;++j){
        const int at=planeStart[3+j]+kIdx;
        re[j]=Float4::Load(motion.re+at);im[j]=Float4::Load(motion.im+at);
        tr[j]=Float4::Load(v.turnRe+at);ti[j]=Float4::Load(v.turnIm+at);
      }
      for(int s=0;s<frames;++s){
        for(int j=0;j<strings;++j){
          acc[j][s]=firstBlock?(br*im[j]):math::MulAdd(acc[j][s],br,im[j]);
          const Float4 nr=math::MulSub(tr[j]*re[j],ti[j],im[j]),ni=math::MulAdd(tr[j]*im[j],ti[j],re[j]);
          re[j]=nr;im[j]=ni;
        }
      }
      for(int j=0;j<strings;++j){
        const int at=planeStart[3+j]+kIdx;
        re[j].Store(motion.re+at);im[j].Store(motion.im+at);
      }
    };
    constexpr bool useEight=
#if defined(__aarch64__) || defined(_M_ARM64)
      (strings==2||strings==3);
#else
      false;
#endif
    int k=0;
    if constexpr(useEight){
      if(k+8<=kEnd){
        runEight(std::true_type{},0);k=8;
        for(;k+8<=kEnd;k+=8)runEight(std::false_type{},k);
      }
    }
    if(k+4<=kEnd){
      if(k==0){runFour(std::true_type{},0);k=4;}
      for(;k+4<=kEnd;k+=4)runFour(std::false_type{},k);
    }
    const bool hasTail=k<kEnd;
    if(hasTail){
      for(int j=0;j<strings;++j)std::fill_n(tailAcc[j],frames,0.f);
      for(;k<kEnd;++k){
        const float br=v.bridge[k];
        float re[strings],im[strings],tr[strings],ti[strings];
        for(int j=0;j<strings;++j){
          const int at=planeStart[3+j]+k;
          re[j]=motion.re[at];im[j]=motion.im[at];
          tr[j]=v.turnRe[at];ti[j]=v.turnIm[at];
        }
        for(int s=0;s<frames;++s){
          for(int j=0;j<strings;++j){
            tailAcc[j][s]+=br*im[j];
            const float nr=tr[j]*re[j]-ti[j]*im[j],ni=ti[j]*re[j]+tr[j]*im[j];
            re[j]=nr;im[j]=ni;
          }
        }
        for(int j=0;j<strings;++j){
          const int at=planeStart[3+j]+k;
          motion.re[at]=re[j];motion.im[at]=im[j];
        }
      }
    }
    for(int j=0;j<strings;++j){
      const float g=v.u[3+j];
      if(hasAcc&&hasTail)
        for(int s=0;s<frames;++s)out[s]+=g*(((acc[j][s][0]+acc[j][s][1])+(acc[j][s][2]+acc[j][s][3]))+tailAcc[j][s]);
      else if(hasAcc)
        for(int s=0;s<frames;++s)out[s]+=g*((acc[j][s][0]+acc[j][s][1])+(acc[j][s][2]+acc[j][s][3]));
      else if(hasTail)
        for(int s=0;s<frames;++s)out[s]+=g*tailAcc[j][s];
    }
  }
  template<int size,bool hasLong,bool hasLongModes,bool bolt=false,bool forcing=false>
  static void runUnisonComplex2Impl(const Voice& v,StringMotion& motion,int kEnd,int longitudinal,[[maybe_unused]] const float (*forceIn)[chunk],float* out,int frames) noexcept {
    if(kEnd<=0){std::fill_n(out,frames,0.f);return;}
    const int longEnd=hasLong?std::min(kEnd,longitudinal):0;
    const bool hasAcc=(kEnd>=4);
    const bool hasTenVec=hasLong&&(longEnd>=4);
    const bool hasLongTail=hasLong&&((longEnd&3)!=0);
    const bool hasTenAcc=hasLong&&(hasLongModes||hasLongTail);
    // Zeroed where declared, so that no read depends on which block below
    // happened to write a buffer first: that follows from kEnd and longEnd
    // in ways GCC 13 cannot trace (-Wmaybe-uninitialized at -O3).
    alignas(16) Float4 acc[chunk]{},tenVec[chunk]{};
    float tailAcc[chunk]{},tenAcc[chunk]{};
    struct Empty{};
    alignas(16) typename std::conditional<hasLongModes,float[maxKl][chunk],Empty>::type slopeBuf;
    const auto runFourBlock=[&](auto longModeTag,auto firstTag,int kIdx) noexcept {
      constexpr int longMode=decltype(longModeTag)::value; // 0: none, 1: partial (1..3), 2: full (4)
      constexpr bool firstBlock=decltype(firstTag)::value;
      Float4 re[size],im[size],tr[size],ti[size];
#if defined(__clang__)
#pragma unroll
#endif
      for(int j=0;j<size;++j){
        const int at=planeStart[j]+kIdx;
        re[j]=Float4::Load(motion.re+at);im[j]=Float4::Load(motion.im+at);
        tr[j]=Float4::Load(v.turnRe+at);ti[j]=Float4::Load(v.turnIm+at);
      }
      const Float4 br=Float4::Load(v.bridge+kIdx);
      const Float4 cr=Float4::Load(v.couplingRe+kIdx),ci=Float4::Load(v.couplingIm+kIdx);
      [[maybe_unused]] const Float4 drv=forcing?Float4::Load(v.drive+kIdx):Float4::Splat(0.f);
      [[maybe_unused]] Float4 bDrv[size];
      if constexpr(forcing&&bolt&&size>1){
        for(int j=0;j<size;++j)bDrv[j]=Float4::Load(v.drive+planeStart[j]+kIdx);
      }
      [[maybe_unused]] Float4 bCr[size],bCi[size];
      if constexpr(bolt&&size>1){
        bCr[0]=cr;bCi[0]=ci;
        for(int j=1;j<size;++j){
          bCr[j]=Float4::Load(v.boltCouplingRe[j-1]+kIdx);
          bCi[j]=Float4::Load(v.boltCouplingIm[j-1]+kIdx);
        }
      }
      [[maybe_unused]] const int longLim=longMode==1?(longEnd-kIdx):0;
      [[maybe_unused]] const Float4 tenW=(longMode!=0)?Float4::Load(v.tension+kIdx):Float4::Splat(0);
      [[maybe_unused]] const Float4 slpW=(hasLongModes&&longMode!=0)?Float4::Load(v.slope+kIdx):Float4::Splat(0);
      for(int s=0;s<frames;++s){
        if constexpr(longMode!=0){
          if constexpr(longMode==2){
            const Float4 d=math::MulSub(re[0]*re[0],im[0],im[0]);
            tenVec[s]=firstBlock?(tenW*d):math::MulAdd(tenVec[s],tenW,d);
          }else{
            const Float4 st=tenW*math::MulSub(re[0]*re[0],im[0],im[0]);
            for(int l=0;l<longLim;++l)tenAcc[s]+=st[l];
          }
          if constexpr(hasLongModes){
            const Float4 sl=slpW*im[0];
            if constexpr(longMode==2){
              slopeBuf[kIdx][s]=sl[0];slopeBuf[kIdx+1][s]=sl[1];slopeBuf[kIdx+2][s]=sl[2];slopeBuf[kIdx+3][s]=sl[3];
            }else{
              for(int l=0;l<longLim;++l)slopeBuf[kIdx+l][s]=sl[l];
            }
          }
        }
        Float4 sumRe=re[0],sumIm=im[0];
#if defined(__clang__)
#pragma unroll
#endif
        for(int j=1;j<size;++j){sumRe+=re[j];sumIm+=im[j];}
        acc[s]=firstBlock?(br*sumIm):math::MulAdd(acc[s],br,sumIm);
        if constexpr(bolt&&size>1){
#if defined(__clang__)
#pragma unroll
#endif
          for(int j=0;j<size;++j){
            const Float4 bRe=math::MulSub(bCr[j]*sumRe,bCi[j],sumIm),bIm=math::MulAdd(bCr[j]*sumIm,bCi[j],sumRe);
            Float4 nr=math::MulSub(tr[j]*re[j],ti[j],im[j])-bRe;
            if constexpr(forcing)nr=math::MulAdd(nr,bDrv[j],Float4::Splat(forceIn[j][s]));
            const Float4 ni=math::MulAdd(tr[j]*im[j],ti[j],re[j])-bIm;
            re[j]=nr;im[j]=ni;
          }
        }else{
          const Float4 bRe=math::MulSub(cr*sumRe,ci,sumIm),bIm=math::MulAdd(cr*sumIm,ci,sumRe);
#if defined(__clang__)
#pragma unroll
#endif
          for(int j=0;j<size;++j){
            Float4 nr=math::MulSub(tr[j]*re[j],ti[j],im[j])-bRe;
            if constexpr(forcing)nr=math::MulAdd(nr,drv,Float4::Splat(size==1?forceIn[3][s]:forceIn[j][s]));
            const Float4 ni=math::MulAdd(tr[j]*im[j],ti[j],re[j])-bIm;
            re[j]=nr;im[j]=ni;
          }
        }
      }
#if defined(__clang__)
#pragma unroll
#endif
      for(int j=0;j<size;++j){
        const int at=planeStart[j]+kIdx;
        re[j].Store(motion.re+at);im[j].Store(motion.im+at);
      }
    };
    const auto runScalarOne=[&](auto hasTenTag,int kIdx) noexcept {
      constexpr bool doTen=decltype(hasTenTag)::value;
      float re[size],im[size],tr[size],ti[size];
      for(int j=0;j<size;++j){
        const int at=planeStart[j]+kIdx;
        re[j]=motion.re[at];im[j]=motion.im[at];
        tr[j]=v.turnRe[at];ti[j]=v.turnIm[at];
      }
      const float br=v.bridge[kIdx],cr=v.couplingRe[kIdx],ci=v.couplingIm[kIdx];
      [[maybe_unused]] float bCr[size],bCi[size];
      if constexpr(bolt&&size>1){
        bCr[0]=cr;bCi[0]=ci;
        for(int j=1;j<size;++j){
          bCr[j]=v.boltCouplingRe[j-1][kIdx];
          bCi[j]=v.boltCouplingIm[j-1][kIdx];
        }
      }
      [[maybe_unused]] const float tenW=doTen?v.tension[kIdx]:0.f,slpW=(hasLongModes&&doTen)?v.slope[kIdx]:0.f;
      for(int s=0;s<frames;++s){
        if constexpr(doTen){
          tenAcc[s]+=tenW*(re[0]*re[0]-im[0]*im[0]);
          if constexpr(hasLongModes)slopeBuf[kIdx][s]=slpW*im[0];
        }
        float sumRe=re[0],sumIm=im[0];
        for(int j=1;j<size;++j){sumRe+=re[j];sumIm+=im[j];}
        tailAcc[s]+=br*sumIm;
        if constexpr(bolt&&size>1){
          for(int j=0;j<size;++j){
            const float bRe=bCr[j]*sumRe-bCi[j]*sumIm,bIm=bCr[j]*sumIm+bCi[j]*sumRe;
            float nr=(tr[j]*re[j]-ti[j]*im[j])-bRe;
            if constexpr(forcing)nr+=v.drive[planeStart[j]+kIdx]*forceIn[j][s];
            const float ni=(ti[j]*re[j]+tr[j]*im[j])-bIm;
            re[j]=nr;im[j]=ni;
          }
        }else{
          const float bRe=cr*sumRe-ci*sumIm,bIm=cr*sumIm+ci*sumRe;
          for(int j=0;j<size;++j){
            float nr=(tr[j]*re[j]-ti[j]*im[j])-bRe;
            if constexpr(forcing)nr+=v.drive[planeStart[j]+kIdx]*(size==1?forceIn[3][s]:forceIn[j][s]);
            const float ni=(ti[j]*re[j]+tr[j]*im[j])-bIm;
            re[j]=nr;im[j]=ni;
          }
        }
      }
      for(int j=0;j<size;++j){
        const int at=planeStart[j]+kIdx;
        motion.re[at]=re[j];motion.im[at]=im[j];
      }
    };
#if defined(__aarch64__) || defined(_M_ARM64)
    const auto runEightBlock=[&](auto longModeTag,auto firstTag,int kIdx) noexcept {
      constexpr int longMode=decltype(longModeTag)::value; // 0: none, 2: full (8)
      constexpr bool firstBlock=decltype(firstTag)::value;
      constexpr bool hoistCoeffs=(size==2);
      Float4 re0[size],im0[size],tr0[size],ti0[size];
      Float4 re1[size],im1[size],tr1[size],ti1[size];
#if defined(__clang__)
#pragma unroll
#endif
      for(int j=0;j<size;++j){
        const int at=planeStart[j]+kIdx;
        re0[j]=Float4::Load(motion.re+at);im0[j]=Float4::Load(motion.im+at);
        tr0[j]=Float4::Load(v.turnRe+at);ti0[j]=Float4::Load(v.turnIm+at);
        re1[j]=Float4::Load(motion.re+at+4);im1[j]=Float4::Load(motion.im+at+4);
        tr1[j]=Float4::Load(v.turnRe+at+4);ti1[j]=Float4::Load(v.turnIm+at+4);
      }
      [[maybe_unused]] const Float4 hBr0=hoistCoeffs?Float4::Load(v.bridge+kIdx):Float4::Splat(0.f);
      [[maybe_unused]] const Float4 hBr1=hoistCoeffs?Float4::Load(v.bridge+kIdx+4):Float4::Splat(0.f);
      [[maybe_unused]] const Float4 hCr0=hoistCoeffs?Float4::Load(v.couplingRe+kIdx):Float4::Splat(0.f);
      [[maybe_unused]] const Float4 hCi0=hoistCoeffs?Float4::Load(v.couplingIm+kIdx):Float4::Splat(0.f);
      [[maybe_unused]] const Float4 hCr1=hoistCoeffs?Float4::Load(v.couplingRe+kIdx+4):Float4::Splat(0.f);
      [[maybe_unused]] const Float4 hCi1=hoistCoeffs?Float4::Load(v.couplingIm+kIdx+4):Float4::Splat(0.f);
      [[maybe_unused]] const Float4 hTen0=(hoistCoeffs&&longMode==2)?Float4::Load(v.tension+kIdx):Float4::Splat(0.f);
      [[maybe_unused]] const Float4 hTen1=(hoistCoeffs&&longMode==2)?Float4::Load(v.tension+kIdx+4):Float4::Splat(0.f);
      [[maybe_unused]] const Float4 hSlp0=(hoistCoeffs&&hasLongModes&&longMode==2)?Float4::Load(v.slope+kIdx):Float4::Splat(0.f);
      [[maybe_unused]] const Float4 hSlp1=(hoistCoeffs&&hasLongModes&&longMode==2)?Float4::Load(v.slope+kIdx+4):Float4::Splat(0.f);
      [[maybe_unused]] const Float4 hDrv0=(hoistCoeffs&&forcing)?Float4::Load(v.drive+kIdx):Float4::Splat(0.f);
      [[maybe_unused]] const Float4 hDrv1=(hoistCoeffs&&forcing)?Float4::Load(v.drive+kIdx+4):Float4::Splat(0.f);
      for(int s=0;s<frames;++s){
        if constexpr(longMode==2){
          const Float4 ten0=hoistCoeffs?hTen0:Float4::Load(v.tension+kIdx);
          const Float4 ten1=hoistCoeffs?hTen1:Float4::Load(v.tension+kIdx+4);
          const Float4 d0=math::MulSub(re0[0]*re0[0],im0[0],im0[0]);
          const Float4 d1=math::MulSub(re1[0]*re1[0],im1[0],im1[0]);
          const Float4 tBase=firstBlock?(ten0*d0):math::MulAdd(tenVec[s],ten0,d0);
          tenVec[s]=math::MulAdd(tBase,ten1,d1);
          if constexpr(hasLongModes){
            const Float4 sl0=(hoistCoeffs?hSlp0:Float4::Load(v.slope+kIdx))*im0[0];
            const Float4 sl1=(hoistCoeffs?hSlp1:Float4::Load(v.slope+kIdx+4))*im1[0];
            slopeBuf[kIdx][s]=sl0[0];slopeBuf[kIdx+1][s]=sl0[1];slopeBuf[kIdx+2][s]=sl0[2];slopeBuf[kIdx+3][s]=sl0[3];
            slopeBuf[kIdx+4][s]=sl1[0];slopeBuf[kIdx+5][s]=sl1[1];slopeBuf[kIdx+6][s]=sl1[2];slopeBuf[kIdx+7][s]=sl1[3];
          }
        }
        Float4 sumRe0=re0[0],sumIm0=im0[0];
        Float4 sumRe1=re1[0],sumIm1=im1[0];
#if defined(__clang__)
#pragma unroll
#endif
        for(int j=1;j<size;++j){sumRe0+=re0[j];sumIm0+=im0[j];sumRe1+=re1[j];sumIm1+=im1[j];}
        const Float4 br0=hoistCoeffs?hBr0:Float4::Load(v.bridge+kIdx);
        const Float4 br1=hoistCoeffs?hBr1:Float4::Load(v.bridge+kIdx+4);
        const Float4 aBase=firstBlock?(br0*sumIm0):math::MulAdd(acc[s],br0,sumIm0);
        acc[s]=math::MulAdd(aBase,br1,sumIm1);
        const Float4 cr0=hoistCoeffs?hCr0:Float4::Load(v.couplingRe+kIdx),ci0=hoistCoeffs?hCi0:Float4::Load(v.couplingIm+kIdx);
        const Float4 bRe0=math::MulSub(cr0*sumRe0,ci0,sumIm0),bIm0=math::MulAdd(cr0*sumIm0,ci0,sumRe0);
        [[maybe_unused]] const Float4 drv0=forcing?(hoistCoeffs?hDrv0:Float4::Load(v.drive+kIdx)):Float4::Splat(0.f);
#if defined(__clang__)
#pragma unroll
#endif
        for(int j=0;j<size;++j){
          Float4 nr=math::MulSub(tr0[j]*re0[j],ti0[j],im0[j])-bRe0;
          if constexpr(forcing)nr=math::MulAdd(nr,drv0,Float4::Splat(forceIn[j][s]));
          const Float4 ni=math::MulAdd(tr0[j]*im0[j],ti0[j],re0[j])-bIm0;
          re0[j]=nr;im0[j]=ni;
        }
        const Float4 cr1=hoistCoeffs?hCr1:Float4::Load(v.couplingRe+kIdx+4),ci1=hoistCoeffs?hCi1:Float4::Load(v.couplingIm+kIdx+4);
        const Float4 bRe1=math::MulSub(cr1*sumRe1,ci1,sumIm1),bIm1=math::MulAdd(cr1*sumIm1,ci1,sumRe1);
        [[maybe_unused]] const Float4 drv1=forcing?(hoistCoeffs?hDrv1:Float4::Load(v.drive+kIdx+4)):Float4::Splat(0.f);
#if defined(__clang__)
#pragma unroll
#endif
        for(int j=0;j<size;++j){
          Float4 nr=math::MulSub(tr1[j]*re1[j],ti1[j],im1[j])-bRe1;
          if constexpr(forcing)nr=math::MulAdd(nr,drv1,Float4::Splat(forceIn[j][s]));
          const Float4 ni=math::MulAdd(tr1[j]*im1[j],ti1[j],re1[j])-bIm1;
          re1[j]=nr;im1[j]=ni;
        }
      }
#if defined(__clang__)
#pragma unroll
#endif
      for(int j=0;j<size;++j){
        const int at=planeStart[j]+kIdx;
        re0[j].Store(motion.re+at);im0[j].Store(motion.im+at);
        re1[j].Store(motion.re+at+4);im1[j].Store(motion.im+at+4);
      }
    };
#endif
    constexpr bool useEight=
#if defined(__aarch64__) || defined(_M_ARM64)
      !bolt&&(size==2||size==3);
#else
      false;
#endif
    int k=0;
    if constexpr(hasLong){
#if defined(__aarch64__) || defined(_M_ARM64)
      if constexpr(useEight){
        if(k+8<=longEnd){
          runEightBlock(std::integral_constant<int,2>{},std::true_type{},k);k+=8;
          for(;k+8<=longEnd;k+=8)runEightBlock(std::integral_constant<int,2>{},std::false_type{},k);
        }
      }
#endif
      if(k+4<=longEnd){
        if constexpr(!useEight){
          if(k==0){runFourBlock(std::integral_constant<int,2>{},std::true_type{},k);k+=4;}
        }else if(k==0){
          std::fill_n(acc,frames,Float4::Splat(0.f));
          std::fill_n(tenVec,frames,Float4::Splat(0.f));
        }
        for(;k+4<=longEnd;k+=4)runFourBlock(std::integral_constant<int,2>{},std::false_type{},k);
      }
      if(k+4<=kEnd&&k<longEnd){
        if(k==0)std::fill_n(acc,frames,Float4::Splat(0.f));
        runFourBlock(std::integral_constant<int,1>{},std::false_type{},k);k+=4;
      }
    }
#if defined(__aarch64__) || defined(_M_ARM64)
    if constexpr(useEight){
      if(k+8<=kEnd){
        if constexpr(!hasLong){
          if(k==0){runEightBlock(std::integral_constant<int,0>{},std::true_type{},k);k+=8;}
        }else if(k==0){
          std::fill_n(acc,frames,Float4::Splat(0.f));
        }
        for(;k+8<=kEnd;k+=8)runEightBlock(std::integral_constant<int,0>{},std::false_type{},k);
      }
    }
#endif
    if(k+4<=kEnd){
      if constexpr(!hasLong&&!useEight){
        if(k==0){runFourBlock(std::integral_constant<int,0>{},std::true_type{},k);k+=4;}
      }else if(k==0){
        std::fill_n(acc,frames,Float4::Splat(0.f));
      }
      for(;k+4<=kEnd;k+=4)runFourBlock(std::integral_constant<int,0>{},std::false_type{},k);
    }
    const bool hasTail=k<kEnd;
    if(hasTail){
      if constexpr(hasLong)for(;k<longEnd;++k)runScalarOne(std::true_type{},k);
      for(;k<kEnd;++k)runScalarOne(std::false_type{},k);
    }
    if constexpr(hasLongModes){
      const float longForce=v.longForce;
      for(int m=1;m<=v.longModes;++m){
        float y1=motion.longY1[m-1],y2=motion.longY2[m-1];
        const float a1=v.longA1[m-1],a2=v.longA2[m-1],gain=v.longGain[m-1];
        const float signForce=(m&1)?longForce:-longForce;
        const int len=longEnd-m;
        const int jLo=std::max(0,m-1-longEnd),jHi=std::min(m-2,longEnd-1);
        const int jMid=(m-2)/2;
        const bool hasMid=((m&1)==0)&&(jLo<=jMid)&&(jMid<=jHi);
        float aBuf[chunk];
        int s=0;
        for(;s+16<=frames;s+=16){
          Float4 h0=Float4::Splat(0.f),h1=Float4::Splat(0.f),h2=Float4::Splat(0.f),h3=Float4::Splat(0.f);
          for(int j=0;j<len;++j){
            const float* pA=slopeBuf[j]+s,*pB=slopeBuf[j+m]+s;
            h0=math::MulAdd(h0,Float4::Load(pA),Float4::Load(pB));
            h1=math::MulAdd(h1,Float4::Load(pA+4),Float4::Load(pB+4));
            h2=math::MulAdd(h2,Float4::Load(pA+8),Float4::Load(pB+8));
            h3=math::MulAdd(h3,Float4::Load(pA+12),Float4::Load(pB+12));
          }
          for(int j=jLo;j<m-2-j;++j){
            const float* pA=slopeBuf[j]+s,*pB=slopeBuf[m-2-j]+s;
            h0=math::MulAdd(h0,Float4::Load(pA),Float4::Load(pB));
            h1=math::MulAdd(h1,Float4::Load(pA+4),Float4::Load(pB+4));
            h2=math::MulAdd(h2,Float4::Load(pA+8),Float4::Load(pB+8));
            h3=math::MulAdd(h3,Float4::Load(pA+12),Float4::Load(pB+12));
          }
          const Float4 half=Float4::Splat(.5f);
          Float4 a0=half*h0,a1=half*h1,a2=half*h2,a3=half*h3;
          if(hasMid){
            const float* pM=slopeBuf[jMid]+s;
            const Float4 q=Float4::Splat(.25f);
            const Float4 m0=Float4::Load(pM),m1=Float4::Load(pM+4),m2=Float4::Load(pM+8),m3=Float4::Load(pM+12);
            a0=math::MulAdd(a0,q,m0*m0);a1=math::MulAdd(a1,q,m1*m1);
            a2=math::MulAdd(a2,q,m2*m2);a3=math::MulAdd(a3,q,m3*m3);
          }
          a0.Store(aBuf+s);a1.Store(aBuf+s+4);a2.Store(aBuf+s+8);a3.Store(aBuf+s+12);
        }
        for(;s+4<=frames;s+=4){
          Float4 halfSum=Float4::Splat(0.f);
          for(int j=0;j<len;++j)
            halfSum=math::MulAdd(halfSum,Float4::Load(slopeBuf[j]+s),Float4::Load(slopeBuf[j+m]+s));
          for(int j=jLo;j<m-2-j;++j)
            halfSum=math::MulAdd(halfSum,Float4::Load(slopeBuf[j]+s),Float4::Load(slopeBuf[m-2-j]+s));
          Float4 a4=Float4::Splat(.5f)*halfSum;
          if(hasMid){
            const Float4 mid=Float4::Load(slopeBuf[jMid]+s);
            a4=math::MulAdd(a4,Float4::Splat(.25f),mid*mid);
          }
          a4.Store(aBuf+s);
        }
        for(;s<frames;++s){
          float halfSum=0.f;
          for(int j=0;j<len;++j)halfSum+=slopeBuf[j][s]*slopeBuf[j+m][s];
          for(int j=jLo;j<m-2-j;++j)halfSum+=slopeBuf[j][s]*slopeBuf[m-2-j][s];
          float a=.5f*halfSum;
          if(hasMid){const float mid=slopeBuf[jMid][s];a+=.25f*(mid*mid);}
          aBuf[s]=a;
        }
        const bool overwriteTen=(m==1&&!hasLongTail);
        if(overwriteTen){
          for(int t=0;t<frames;++t){
            const float a=aBuf[t];
            const float y=a1*y1+a2*y2+gain*a;
            y2=y1;y1=y;
            tenAcc[t]=signForce*(y-a);
          }
        }else{
          for(int t=0;t<frames;++t){
            const float a=aBuf[t];
            const float y=a1*y1+a2*y2+gain*a;
            y2=y1;y1=y;
            tenAcc[t]+=signForce*(y-a);
          }
        }
        motion.longY1[m-1]=y1;motion.longY2[m-1]=y2;
      }
    }
    if(hasAcc&&hasTail)
      for(int s=0;s<frames;++s)out[s]=((acc[s][0]+acc[s][1])+(acc[s][2]+acc[s][3]))+tailAcc[s];
    else if(hasAcc)
      for(int s=0;s<frames;++s)out[s]=(acc[s][0]+acc[s][1])+(acc[s][2]+acc[s][3]);
    else
      for(int s=0;s<frames;++s)out[s]=tailAcc[s];
    if constexpr(hasLong){
      if(hasTenVec&&hasTenAcc)
        for(int s=0;s<frames;++s)out[s]+=v.longScale*(((tenVec[s][0]+tenVec[s][1])+(tenVec[s][2]+tenVec[s][3]))+tenAcc[s]);
      else if(hasTenVec)
        for(int s=0;s<frames;++s)out[s]+=v.longScale*((tenVec[s][0]+tenVec[s][1])+(tenVec[s][2]+tenVec[s][3]));
      else if(hasTenAcc)
        for(int s=0;s<frames;++s)out[s]+=v.longScale*tenAcc[s];
    }
  }
  template<int size,bool forcing=false>
  static void runUnisonComplex2(const Voice& v,StringMotion& motion,int kEnd,int longitudinal,const float (*forceIn)[chunk],float* out,int frames) noexcept {
    if(v.boltActive&&size>1){
      if(longitudinal<=0)runUnisonComplex2Impl<size,false,false,true,forcing>(v,motion,kEnd,0,forceIn,out,frames);
      else if(v.longModes<=0)runUnisonComplex2Impl<size,true,false,true,forcing>(v,motion,kEnd,longitudinal,forceIn,out,frames);
      else runUnisonComplex2Impl<size,true,true,true,forcing>(v,motion,kEnd,longitudinal,forceIn,out,frames);
      return;
    }
    if(longitudinal<=0)runUnisonComplex2Impl<size,false,false,false,forcing>(v,motion,kEnd,0,forceIn,out,frames);
    else if(v.longModes<=0)runUnisonComplex2Impl<size,true,false,false,forcing>(v,motion,kEnd,longitudinal,forceIn,out,frames);
    else runUnisonComplex2Impl<size,true,true,false,forcing>(v,motion,kEnd,longitudinal,forceIn,out,frames);
  }
  template<bool forcing,int strings> void play(const Voice& v,StringMotion& motion,const float (*forceIn)[chunk],float* out,int frames) noexcept {
    const int n=v.sounding,apart=std::min(n,v.apart),across=std::min(n,v.across);
    static_assert(maxKv%8==0,"the unison boundary must fall between dot-product groups");
    static_assert(maxKv>=maxKl&&maxKl%4==0,"longitudinal modes must fit inside the 4-aligned unison prefix");
    const int longitudinal=std::min(n,v.longitudinal);
    if constexpr(!forcing){
      if(motion.twoPole){
        const int start0=twoPoleStart0(v),startA=twoPoleStartAcross(v,across);
        const int cplxEnd=strings>1?apart:std::min(start0,longitudinal);
        constexpr int size=strings>1?strings:1;
        runUnisonComplex2<size>(v,motion,cplxEnd,longitudinal,nullptr,out,frames);
        runComplex1<true>(v,motion,0,cplxEnd,start0,1.f,nullptr,out,frames);
        runTwoPole(v,motion,0,start0,n,1.f,out,frames);
        if constexpr(strings>1){
          if(startA>0)runAcrossComplex1<strings>(v,motion,startA,out,frames);
          for(int plane=3;plane<3+strings;++plane)
            runTwoPole(v,motion,planeStart[plane],startA,across,v.u[plane],out,frames);
        }else{
          runComplex1<false>(v,motion,planeStart[3],0,startA,v.u[3],nullptr,out,frames);
          runTwoPole(v,motion,planeStart[3],startA,across,v.u[3],out,frames);
        }
        return;
      }
    }
    const int cplxEnd=strings>1?apart:std::min(n,longitudinal);
    constexpr int size=strings>1?strings:1;
    runUnisonComplex2<size,forcing>(v,motion,cplxEnd,longitudinal,forceIn,out,frames);
    runComplex1<true,forcing>(v,motion,0,cplxEnd,n,1.f,forcing?forceIn[3]:nullptr,out,frames);
    if constexpr(!forcing&&strings>1){
      if(across>0)runAcrossComplex1<strings>(v,motion,across,out,frames);
    }else{
      for(int plane=3;plane<3+strings;++plane)
        runComplex1<false,forcing>(v,motion,planeStart[plane],0,across,v.u[plane],forcing?forceIn[plane-3]:nullptr,out,frames);
    }
  }
  template<bool forced> void playUnison(const Voice& v,StringMotion& motion,const float (*force)[chunk],float* out,int frames) noexcept {
    if(v.strings==3)play<forced,3>(v,motion,force,out,frames);
    else if(v.strings==2)play<forced,2>(v,motion,force,out,frames);
    else play<forced,1>(v,motion,force,out,frames);
  }
  // Two-pole storage holds bridge-scaled current and previous displacement.
  // Recover the missing quadrature when measuring pruning or felt contact.
  static float modeEnergy(const Voice& v,int plane,int k,bool twoPole) noexcept {
    const int o=planeStart[plane];
    const float re=v.re[o+k],im=v.im[o+k];
    if(!twoPole)return re*re+im*im;
    const float ti=plane==0?v.turnIm[k]-v.couplingIm[k]:v.turnIm[o+k];
    const float u=fastAbsf(ti)>1e-12f?(re-.5f*v.a1[o+k]*im)/ti:0.f;
    return u*u+im*im;
  }
  static double liveStringRms(const Voice& v) noexcept {
    const int limit=std::min(16,v.sounding),across=std::min(v.across,v.sounding);
    double sum=0.;
    for(int plane=0;plane<3+v.strings;++plane){
      if(plane==1||plane==2)continue;
      const int count=plane==0?limit:std::min(limit,across);
      const int scaledFrom=!v.twoPole?count:plane==0?twoPoleStart0(v):twoPoleStartAcross(v,across);
      const double weight=plane==0?1.:v.u[plane]*v.u[plane];
      for(int k=0;k<count;++k){
        const bool scaled=k>=scaledFrom;
        sum+=weight*modeEnergy(v,plane,k,scaled)*(scaled?1.:v.bridge[k]*v.bridge[k]);
      }
    }
    return math::Sqrt(sum);
  }
  // Lets go of the highest partials once the bridge no longer feels them.
  void prune(Voice& v,int key) noexcept {
    const int before=v.sounding;
    const int s0=v.twoPole?twoPoleStart0(v):v.sounding;
    const int across=std::min(v.sounding,v.across);
    const int sa=v.twoPole?twoPoleStartAcross(v,across):across;
    for(int tries=0;tries<6&&v.sounding>0;++tries){
      const int k=v.sounding-1;
      float rawEnergy=0,scaledEnergy=0;
      for(int plane=0;plane<6;++plane){if(k>=planeLength(v,plane))continue;
        const bool is2p=v.twoPole&&((plane==0&&k>=s0)||(plane>=3&&k>=sa));
        if(is2p)scaledEnergy+=modeEnergy(v,plane,k,true);
        else rawEnergy+=modeEnergy(v,plane,k,false);}
      if(rawEnergy*v.bridge[k]*v.bridge[k]+scaledEnergy>v.floor2)break;
      for(int plane=0;plane<6;++plane){if(k>=planeLength(v,plane))continue;const int o=planeStart[plane];v.re[o+k]=v.im[o+k]=0;}
      --v.sounding;
    }
    if(v.sounding<before)retireAttackPartials(key,v.sounding);
    if(v.sounding==0){v.active=false;v.twoPole=false;v.bloomLp=v.bloomBandLp=v.bloomHpState=0;v.bloomEnv=0;for(int m=0;m<maxLong;++m)v.longY1[m]=v.longY2[m]=0;}
  }
  // Mute lays felt on every string, held or not, lightly at first.
  float muted() const noexcept {return controls.mute*controls.mute;}
  float bankDamperGoal(int index) const noexcept {
    const float felt=muted();
    if(index>=table->design.undamped||held[index])return felt;
    // Open sympathetic strings clear the felt slightly sooner than struck keys
    // while retaining enough grazing felt at full pedal that a released chord
    // still decays smoothly within 12 s.
    const double on=1-clamp((pedal-.2)/.52,0,1);
    return std::max(felt,static_cast<float>(on*on));
  }
  float damperGoal(int index) const noexcept {
    if(index>=table->design.undamped||held[index])return 0.f;
    // The dampers start to clear the strings a fifth of the way down and
    // are off them at three quarters. Felt presses harder the further it is
    // let down, so its loss grows as the square of the way: the last third
    // of the lift is the half pedal, where the strings ring on, shortened.
    const double on=1-clamp((pedal-.2)/.55,0,1);
    return static_cast<float>(on*on);
  }
  // A damper's felt, pressed into its strings, lets them go as it lifts: each
  // string is left a hair off its rest and rings, so that the pedal alone
  // sets the whole piano whispering. A pluck of `whisperTravel` metres where
  // the damper sat, less for a pedal let down slowly (`speed`, 1 for a lift
  // as fast as the dampers move), its size and sign the felt's chance.
  // whisperTravel is fitted to the Salamander's two pedal-down takes, beside
  // the engine's pedal knock at a Mechanics gain of 1: from 0.5 to 2.5 s
  // after the knock the takes hold, under its peak, 46, 47 and 51 dB and
  // 40, 38 and 45 dB from 300 to 450 Hz, to 700 Hz and to 1 kHz; the
  // concert grand's whisper 44, 42 and 47. Under 150 Hz the takes ring 25
  // to 35 dB more than that, on the strings from D2 to F2, which this does
  // not give.
  void syncBankStateToFlat() noexcept {
    for(int gIdx=0;gIdx<bankGroupCount;++gIdx){
      const BankGroup& g=bankGroups[gIdx];
      for(int lane=0;lane<g.lanes;++lane){
        const int i=g.laneKey[lane];
        for(int r=0;r<bankSlots;++r){const int at=i*bankSlots+r;const float out=bankOut[at];
          const float invOut=out!=0.f?1.f/out:0.f;
          bankRe[at]=openStates[g.row+r].re[lane]*invOut;
          bankIm[at]=openStates[g.row+r].im[lane]*invOut;}
        if(g.upper){
          for(int r=0;r<bankUpperSlots;++r){const int at=i*bankUpperSlots+r;const float out=bankUpOut[at];
            const float invOut=out!=0.f?1.f/out:0.f;
            bankUpRe[at]=openStates[g.row+bankSlots+r].re[lane]*invOut;
            bankUpIm[at]=openStates[g.row+bankSlots+r].im[lane]*invOut;}
        }
      }
    }
  }
  void rebuildBankGroups() noexcept {
    bankGroupCount=0;bankRowCount=0;
    const auto slotLive=[](float re,float im,float in,float end,float out,float back) noexcept {
      return re!=0.f||im!=0.f||in!=0.f||end!=0.f||out!=0.f||back!=0.f;
    };
    int i=0;
    while(i<keyCount){
      const bool up=bankUpperActive[i];
      BankGroup& g=bankGroups[bankGroupCount];
      g=BankGroup{};g.upper=up;g.rows=bankSlots+(up?bankUpperSlots:0);g.row=bankRowCount;g.allDuplex=true;
      while(i<keyCount&&g.lanes<4&&bankUpperActive[i]==up){
        keyBankGroup[i]=bankGroupCount;keyBankLane[i]=g.lanes;
        if(bankHasDuplex[i])g.hasDuplex=true;else g.allDuplex=false;
        g.laneKey[g.lanes++]=i++;
      }
      math::MemSet(static_cast<void*>(openStates+g.row),0,g.rows*sizeof(OpenState));
      math::MemSet(static_cast<void*>(openCoeffs+g.row),0,g.rows*sizeof(OpenCoeff));
      math::MemSet(static_cast<void*>(openRowEnd+g.row),0,g.rows*sizeof(OpenRowEnd));
      math::MemSet(static_cast<void*>(openFlushMin+g.row),0,g.rows*sizeof(Float4));
      int maxSpeak=-1;
      for(int lane=0;lane<g.lanes;++lane){
        const int k=g.laneKey[lane];
        const int speakCap=g.hasDuplex?bankPartials:bankSlots;
        bool speakNonZero=false;
        for(int r=0;r<bankSlots;++r){const int at=k*bankSlots+r;const int rowAt=g.row+r;
          OpenState& st=openStates[rowAt];OpenCoeff& cf=openCoeffs[rowAt];OpenRowEnd& erow=openRowEnd[rowAt];
          const float out=bankOut[at];
          st.re.v[lane]=bankRe[at]*out;st.im.v[lane]=bankIm[at]*out;
          cf.turnRe.v[lane]=bankTurnRe[at];cf.turnIm.v[lane]=bankTurnIm[at];
          cf.backRatio.v[lane]=out!=0.f?bankBack[at]/out:0.f;
          cf.lagInRe.v[lane]=bankLagRe[at]*bankIn[at]*out;cf.lagInIm.v[lane]=bankLagIm[at]*bankIn[at]*out;
          erow.re.v[lane]=bankLagRe[at]*bankEnd[at]*out;erow.im.v[lane]=bankLagIm[at]*bankEnd[at]*out;
          openFlushMin[rowAt].v[lane]=1e-18f*fastAbsf(out);
          if(r<bankSpeaking[k]&&(bankRe[at]!=0.f||bankIm[at]!=0.f))speakNonZero=true;
          if(slotLive(bankRe[at],bankIm[at],bankIn[at],bankEnd[at],out,bankBack[at])){
            if(r<speakCap)maxSpeak=std::max(maxSpeak,r);else g.duplexRows=true;
          }
        }
        if(up){
          for(int r=0;r<bankUpperSlots;++r){const int at=k*bankUpperSlots+r;const int rowAt=g.row+bankSlots+r;
            OpenState& st=openStates[rowAt];OpenCoeff& cf=openCoeffs[rowAt];OpenRowEnd& erow=openRowEnd[rowAt];
            const float out=bankUpOut[at];
            st.re.v[lane]=bankUpRe[at]*out;st.im.v[lane]=bankUpIm[at]*out;
            cf.turnRe.v[lane]=bankUpTurnRe[at];cf.turnIm.v[lane]=bankUpTurnIm[at];
            cf.backRatio.v[lane]=out!=0.f?bankUpBack[at]/out:0.f;
            cf.lagInRe.v[lane]=bankUpLagRe[at]*bankUpIn[at]*out;cf.lagInIm.v[lane]=bankUpLagIm[at]*bankUpIn[at]*out;
            erow.re.v[lane]=bankUpLagRe[at]*bankUpEnd[at]*out;erow.im.v[lane]=bankUpLagIm[at]*bankUpEnd[at]*out;
            openFlushMin[rowAt].v[lane]=1e-18f*fastAbsf(out);
            if(bankUpRe[at]!=0.f||bankUpIm[at]!=0.f)speakNonZero=true;
            if(slotLive(bankUpRe[at],bankUpIm[at],bankUpIn[at],bankUpEnd[at],out,bankUpBack[at]))
              maxSpeak=std::max(maxSpeak,bankSlots+r);
          }
        }
        bankSpeakNonZero[k]=speakNonZero;
      }
      g.speakRows=maxSpeak<0?0:((maxSpeak+2)&~1);
      bankRowCount+=g.rows;++bankGroupCount;
    }
  }
  void syncBankKeyCoeffs(int i) noexcept {
    const BankGroup& g=bankGroups[keyBankGroup[i]];
    const int lane=keyBankLane[i];
    for(int r=0;r<bankSlots;++r){const int at=i*bankSlots+r;const int rowAt=g.row+r;
      OpenCoeff& cf=openCoeffs[rowAt];OpenRowEnd& erow=openRowEnd[rowAt];
      const float out=bankOut[at];
      cf.turnRe.v[lane]=bankTurnRe[at];cf.turnIm.v[lane]=bankTurnIm[at];
      cf.lagInRe.v[lane]=bankLagRe[at]*bankIn[at]*out;cf.lagInIm.v[lane]=bankLagIm[at]*bankIn[at]*out;
      erow.re.v[lane]=bankLagRe[at]*bankEnd[at]*out;erow.im.v[lane]=bankLagIm[at]*bankEnd[at]*out;}
    if(g.upper){
      for(int r=0;r<bankUpperSlots;++r){const int at=i*bankUpperSlots+r;const int rowAt=g.row+bankSlots+r;
        OpenCoeff& cf=openCoeffs[rowAt];OpenRowEnd& erow=openRowEnd[rowAt];
        const float out=bankUpOut[at];
        cf.turnRe.v[lane]=bankUpTurnRe[at];cf.turnIm.v[lane]=bankUpTurnIm[at];
        cf.lagInRe.v[lane]=bankUpLagRe[at]*bankUpIn[at]*out;cf.lagInIm.v[lane]=bankUpLagIm[at]*bankUpIn[at]*out;
        erow.re.v[lane]=bankUpLagRe[at]*bankUpEnd[at]*out;erow.im.v[lane]=bankUpLagIm[at]*bankUpEnd[at]*out;}
    }
  }
  void syncBankGroupCoeffs(const BankGroup& g) noexcept {
    const int k0=g.laneKey[0],k1=g.laneKey[1],k2=g.laneKey[2],k3=g.laneKey[3];
    for(int r=0;r<bankSlots;++r){
      const int a0=k0*bankSlots+r,a1=k1*bankSlots+r,a2=k2*bankSlots+r,a3=k3*bankSlots+r;
      const int rowAt=g.row+r;
      OpenCoeff& cf=openCoeffs[rowAt];OpenRowEnd& erow=openRowEnd[rowAt];
      const float out0=bankOut[a0],out1=bankOut[a1],out2=bankOut[a2],out3=bankOut[a3];
      cf.turnRe=Float4::Of(bankTurnRe[a0],bankTurnRe[a1],bankTurnRe[a2],bankTurnRe[a3]);
      cf.turnIm=Float4::Of(bankTurnIm[a0],bankTurnIm[a1],bankTurnIm[a2],bankTurnIm[a3]);
      cf.lagInRe=Float4::Of(bankLagRe[a0]*bankIn[a0]*out0,bankLagRe[a1]*bankIn[a1]*out1,
                            bankLagRe[a2]*bankIn[a2]*out2,bankLagRe[a3]*bankIn[a3]*out3);
      cf.lagInIm=Float4::Of(bankLagIm[a0]*bankIn[a0]*out0,bankLagIm[a1]*bankIn[a1]*out1,
                            bankLagIm[a2]*bankIn[a2]*out2,bankLagIm[a3]*bankIn[a3]*out3);
      erow.re=Float4::Of(bankLagRe[a0]*bankEnd[a0]*out0,bankLagRe[a1]*bankEnd[a1]*out1,
                         bankLagRe[a2]*bankEnd[a2]*out2,bankLagRe[a3]*bankEnd[a3]*out3);
      erow.im=Float4::Of(bankLagIm[a0]*bankEnd[a0]*out0,bankLagIm[a1]*bankEnd[a1]*out1,
                         bankLagIm[a2]*bankEnd[a2]*out2,bankLagIm[a3]*bankEnd[a3]*out3);
    }
    if(g.upper){
      for(int r=0;r<bankUpperSlots;++r){
        const int a0=k0*bankUpperSlots+r,a1=k1*bankUpperSlots+r,a2=k2*bankUpperSlots+r,a3=k3*bankUpperSlots+r;
        const int rowAt=g.row+bankSlots+r;
        OpenCoeff& cf=openCoeffs[rowAt];OpenRowEnd& erow=openRowEnd[rowAt];
        const float out0=bankUpOut[a0],out1=bankUpOut[a1],out2=bankUpOut[a2],out3=bankUpOut[a3];
        cf.turnRe=Float4::Of(bankUpTurnRe[a0],bankUpTurnRe[a1],bankUpTurnRe[a2],bankUpTurnRe[a3]);
        cf.turnIm=Float4::Of(bankUpTurnIm[a0],bankUpTurnIm[a1],bankUpTurnIm[a2],bankUpTurnIm[a3]);
        cf.lagInRe=Float4::Of(bankUpLagRe[a0]*bankUpIn[a0]*out0,bankUpLagRe[a1]*bankUpIn[a1]*out1,
                              bankUpLagRe[a2]*bankUpIn[a2]*out2,bankUpLagRe[a3]*bankUpIn[a3]*out3);
        cf.lagInIm=Float4::Of(bankUpLagIm[a0]*bankUpIn[a0]*out0,bankUpLagIm[a1]*bankUpIn[a1]*out1,
                              bankUpLagIm[a2]*bankUpIn[a2]*out2,bankUpLagIm[a3]*bankUpIn[a3]*out3);
        erow.re=Float4::Of(bankUpLagRe[a0]*bankUpEnd[a0]*out0,bankUpLagRe[a1]*bankUpEnd[a1]*out1,
                           bankUpLagRe[a2]*bankUpEnd[a2]*out2,bankUpLagRe[a3]*bankUpEnd[a3]*out3);
        erow.im=Float4::Of(bankUpLagIm[a0]*bankUpEnd[a0]*out0,bankUpLagIm[a1]*bankUpEnd[a1]*out1,
                           bankUpLagIm[a2]*bankUpEnd[a2]*out2,bankUpLagIm[a3]*bankUpEnd[a3]*out3);
      }
    }
  }
  void zeroBankKeyState(int i,int speakEnd,bool clearUpper) noexcept {
    const BankGroup& g=bankGroups[keyBankGroup[i]];
    const int lane=keyBankLane[i];
    for(int r=0;r<speakEnd;++r){openStates[g.row+r].re.v[lane]=0.f;openStates[g.row+r].im.v[lane]=0.f;}
    if(clearUpper){
      for(int r=0;r<bankUpperSlots;++r){openStates[g.row+bankSlots+r].re.v[lane]=0.f;openStates[g.row+bankSlots+r].im.v[lane]=0.f;}
    }
    if(speakEnd>=bankSpeaking[i]&&(clearUpper||!bankUpperActive[i]))bankSpeakNonZero[i]=false;
  }
  void zeroAllBankState() noexcept {
    math::MemSet(bankRe,0,sizeof(bankRe));math::MemSet(bankIm,0,sizeof(bankIm));
    math::MemSet(bankUpRe,0,sizeof(bankUpRe));math::MemSet(bankUpIm,0,sizeof(bankUpIm));
    math::MemSet(bankSpeakNonZero,0,sizeof(bankSpeakNonZero));
    for(int r=0;r<bankRowCount;++r){openStates[r].re=Float4::Splat(0);openStates[r].im=Float4::Splat(0);}
  }
  void bankComplexAt(int i,int k,float& bre,float& bim) const noexcept {
    bre=bim=0;
    const BankGroup& g=bankGroups[keyBankGroup[i]];
    const int lane=keyBankLane[i];
    if(k<bankSpeaking[i]){const float out=bankOut[i*bankSlots+k];
      if(out!=0.f){const OpenState& st=openStates[g.row+k];const float invOut=1.f/out;bre=st.re[lane]*invOut;bim=st.im[lane]*invOut;}}
    else if(bankUpperActive[i]&&k>=bankSlots&&k<bankSlots+bankUpperSlots){
      const int u=k-bankSlots;const float out=bankUpOut[i*bankUpperSlots+u];
      if(out!=0.f){const OpenState& st=openStates[g.row+bankSlots+u];const float invOut=1.f/out;bre=st.re[lane]*invOut;bim=st.im[lane]*invOut;}}
  }
  void whisper(int i,float speed) noexcept {
    const float size=static_cast<float>(whisperTravel*controls.sympathetic*2*speed);
    if(size==0)return;
    Rng r=seeded(i,static_cast<int>(lifts++),91);
    const float pluck=size*static_cast<float>(r.normal());
    const BankGroup& g=bankGroups[keyBankGroup[i]];
    const int lane=keyBankLane[i];
    bool touched=false;
    for(int k=0;k<bankSpeaking[i];++k){const int at=i*bankSlots+k;
      const float out=bankOut[at];
      if(out==0)continue;
      OpenState& st=openStates[g.row+k];
      st.im.v[lane]=st.im[lane]+out*pluck*static_cast<float>(math::Sin((k+1)*pi*.115)/((k+1)*(k+1)));
      touched=true;}
    if(bankUpperActive[i]){
      for(int u=0;u<bankUpperSlots;++u){const int at=i*bankUpperSlots+u,n=bankSlots+u+1;
        const float out=bankUpOut[at];
        if(out==0)continue;
        OpenState& st=openStates[g.row+bankSlots+u];
        st.im.v[lane]=st.im[lane]+out*pluck*static_cast<float>(math::Sin(n*pi*.115)/(n*n));
        touched=true;}
    }
    if(touched)bankSpeakNonZero[i]=true;
  }
  // How far the bridge gives under a key's strings for what they pull there.
  double bridgeGive(float share) const noexcept {
    const double b=share,a=1-b;
    return mobility*(a*a+b*b);
  }
  // The real part of the bridge's answer to a push, over a step, at a mode's
  // turn, with a sample's delay: what its loss to the loop goes with.
  double bridgeAnswer(float cosine,float sine) const noexcept {
    const double apart=cosine-travelLeak;
    return sine/(apart*apart+static_cast<double>(sine)*sine);
  }
  double crossGive(int point,float share) const noexcept {
    const double b=share,a=1-b;
    return a*a*cross[point][point]+2*a*b*cross[point][point+1]+b*b*cross[point+1][point+1];
  }
  double crossAnswer(float cosine,float sine) const noexcept {
    const double s2=static_cast<double>(sine)*sine,a=cosine-crossLeak;
    return crossIn*sine/(a*a+s2)-crossOut*bridgeAnswer(cosine,sine);
  }
  // All the bridge gives under key i's strings.
  double keyAnswer(int i,float cosine,float sine) const noexcept {
    return bridgeGive(bankMix[i])*bridgeAnswer(cosine,sine)+bankCross[i]*crossAnswer(cosine,sine);
  }
  // The open strings' and duplex scales' modes for the controls as they are;
  // under a bend (`pitchOnly`) their frequencies alone.
  void tuneBank(bool pitchOnly=false,bool invalidateVoices=true) noexcept {
    if(bankGroupCount>0)syncBankStateToFlat();
    for(int i=0;i<keyCount;++i){const KeyData& key=table->keys[i];
      if(invalidateVoices)voices[i].strikeDesignReady=false;
      const double f0=key.hertz*tuningRatio(key,i);
      bankApplied[i]=-1;
      if(pitchOnly){
        for(int slot=0;slot<bankSlots;++slot){const int at=i*bankSlots+slot;
          if(bankOut[at]==0)continue;
          const bool isDuplex=bankHasDuplex[i]&&slot>=bankPartials;
          const double hertz=f0*(isDuplex?key.duplexRatio[slot-bankPartials]:key.ratio[slot]);
          turnOf(2*pi*std::min(hertz,.45*sampleRate)/sampleRate,bankCos[at],bankSin[at]);
          if(!isDuplex)bankBack[at]=static_cast<float>(bankHeld[at]/keyAnswer(i,bankCos[at],bankSin[at]));}
        if(bankUpperActive[i]){
          for(int u=0;u<bankUpperSlots;++u){const int at=i*bankUpperSlots+u;
            if(bankUpOut[at]==0)continue;
            const double hertz=f0*key.ratio[bankSlots+u];
            turnOf(2*pi*std::min(hertz,.45*sampleRate)/sampleRate,bankUpCos[at],bankUpSin[at]);
            bankUpBack[at]=static_cast<float>(bankUpHeld[at]/keyAnswer(i,bankUpCos[at],bankUpSin[at]));}
        }
        continue;
      }
      // What a string is, it is unbent: a bend moves its pitch alone, so
      // that it comes back from one as it was.
      const double ageScale=keyAgeLossScale(key);
      const double still=key.hertz*tuningRatio(key,i,0),bent=f0/still;
      bridgeSegment(key,bankPoint[i],bankMix[i]);bankMixHf[i]=trebleBridgeMix(i,bankMix[i]);
      bankCross[i]=crossGive(bankPoint[i],bankMix[i]);
      // Keys without duplex scales use slots 10-11 as speaking partials 11-12;
      // low keys whose 12th design partial lies below the body crossover extend
      // into bankUp (partials 13-28), keeping the gate invariant to Tuning/Stretch.
      const bool hasDuplex=table->design.duplex&&i>=duplexFrom;
      bankHasDuplex[i]=hasDuplex;bankSpeaking[i]=hasDuplex?bankPartials:bankSlots;
      // [estimate] 5-semitone onset ramp (C5..E5) avoids a +15.7 dB Studio Grand C5 release-ring step.
      const double duplexRamp=hasDuplex?cosineRamp((i-(duplexFrom-1))/5.):0.;
      const bool hasUpper=!hasDuplex&&key.partials>bankSlots&&key.hertz*key.ratio[bankSlots-1]<3.5*table->crossover;
      bankUpperActive[i]=hasUpper;
      const auto clearSlot=[](float& re,float& im,float& in,float& out,float& cs,float& sn,float& op,float& dp,float& nap){
        re=im=in=out=0;cs=1;sn=0;op=dp=nap=0;
      };
      const auto fillSpeaking=[&](int slot,float& re,float& im,float& in,float& out,float& cs,float& sn,float& op,float& dp,float& nap,float& end,float& back,double& held){
        if(slot>=key.partials||still*key.ratio[slot]>.45*sampleRate){
          clearSlot(re,im,in,out,cs,sn,op,dp,nap);return;
        }
        const double hertz=still*key.ratio[slot],w=2*pi*hertz;
        // Sympathetic strings ring on as Weinreich horizontal/anti-symmetric
        // aftersound modes whose bridge loss is a gentle share of prompt load.
        const double bridgeLoss=bankBridgeShare*key.couplingRe[slot];
        const double damper=key.damper*key.damperFelt[slot].loss;
        const double pullOne=key.tension*(slot+1)*pi/key.length*(1+key.inharmonicity*(slot+1)*(slot+1))*((slot&1)?-1:1);
        const double drive=2/(key.density*key.length*w)*pullOne;
        const double pull=pullOne*key.strings,driven=drive/sampleRate;
        // What a mode gives the bridge is what it loses there. Its whole pull
        // moving the bridge, a sample late, would take `selfLoss` a second
        // from it (the loop's pole to first order: half in * pull times the
        // real part of the bridge's answer to a push, over the step). `share`
        // of its pull gives back no more than bridgeLoss, which the loop then
        // takes in its place, so that alone it fades as before and what it
        // loses reaches the other strings. The drive and what comes back keep
        // one sign in each mode: scaled by their ratio the modes' coupling at
        // resonance is a Gram matrix in the bridge's two-band positive-real
        // mobility, which can only take from them.
        turnOf(w/sampleRate,cs,sn);
        const double answer=keyAnswer(i,cs,sn),whole=.5*driven*pull*answer,selfLoss=2*controls.sympathetic*whole;
        const double share=selfLoss>0?clamp(bridgeLoss/selfLoss,0.,1.):0.;
        const double loss=stringLoss(key,w,ageScale)+bridgeLoss-share*selfLoss;
        // A bend moves the mode along the bridge's answer. What it gives back
        // is scaled against that, so that the loop takes as much from it.
        held=share*pull*answer;
        if(bent!=1){
          turnOf(2*pi*std::min(hertz*bent,.45*sampleRate)/sampleRate,cs,sn);
          back=static_cast<float>(held/keyAnswer(i,cs,sn));
        }else back=static_cast<float>(held/answer);
        op=static_cast<float>(math::Exp(-loss/sampleRate));
        dp=static_cast<float>(math::Exp(-(loss+damper)/sampleRate));
        nap=key.damperFelt[slot].nap;
        in=static_cast<float>(driven);
        out=static_cast<float>(pull);
        const double endMass=1./(1.+(hertz/frameEndCorner)*(hertz/frameEndCorner));
        end=static_cast<float>(math::Abs(driven)*endMass); // pinblock mass rolls off high-frequency near-end plucking
      };
      for(int slot=0;slot<bankSlots;++slot){const int at=i*bankSlots+slot;
        bankEnd[at]=bankBack[at]=0;bankHeld[at]=0;
        const bool isDuplex=hasDuplex&&slot>=bankPartials;
        if(!isDuplex){
          fillSpeaking(slot,bankRe[at],bankIm[at],bankIn[at],bankOut[at],bankCos[at],bankSin[at],bankOpen[at],bankDamped[at],bankNap[at],bankEnd[at],bankBack[at],bankHeld[at]);
          continue;
        }
        // The length behind the bridge as a short string of its own.
        const double ratio=key.duplexRatio[slot-bankPartials],hertz=still*ratio;
        if(hertz>.45*sampleRate){
          clearSlot(bankRe[at],bankIm[at],bankIn[at],bankOut[at],bankCos[at],bankSin[at],bankOpen[at],bankDamped[at],bankNap[at]);continue;
        }
        const double w=2*pi*hertz,length=key.length/ratio;
        const double loss=5.+stringLoss(key,w,ageScale),pull=key.tension*pi/length*key.strings,drive=2/(key.density*length*w)*(key.tension*pi/length);
        turnOf(2*pi*std::min(hertz*bent,.45*sampleRate)/sampleRate,bankCos[at],bankSin[at]);
        bankOpen[at]=static_cast<float>(math::Exp(-loss/sampleRate));
        bankDamped[at]=bankOpen[at];
        bankNap[at]=0.f;
        const double amount=4.2*controls.duplex*duplexRamp;
        if(amount==0&&bankIn[at]!=0&&(bankRe[at]!=0||bankIm[at]!=0)){
          // A kick first changes velocity. Stopping its drive before the
          // next boundary must let it coast even if it has yet to pull on
          // the board or wake its key. Use both quadratures of bridge force.
          const float re=bankOut[at]*bankRe[at],im=bankOut[at]*bankIm[at];
          bankAwake[i]=true;
          bankEnergy[i]+=chunk*(re*re+im*im);
        }
        bankIn[at]=static_cast<float>(amount*drive/sampleRate);bankOut[at]=static_cast<float>(pull);
        bankLagRe[at]=-1.f;bankLagIm[at]=0.f;
      }
      for(int u=0;u<bankUpperSlots;++u){const int at=i*bankUpperSlots+u;
        bankUpEnd[at]=bankUpBack[at]=0;bankUpHeld[at]=0;
        if(!hasUpper){
          clearSlot(bankUpRe[at],bankUpIm[at],bankUpIn[at],bankUpOut[at],bankUpCos[at],bankUpSin[at],bankUpOpen[at],bankUpDamped[at],bankUpNap[at]);continue;
        }
        fillSpeaking(bankSlots+u,bankUpRe[at],bankUpIm[at],bankUpIn[at],bankUpOut[at],bankUpCos[at],bankUpSin[at],bankUpOpen[at],bankUpDamped[at],bankUpNap[at],bankUpEnd[at],bankUpBack[at],bankUpHeld[at]);
      }
    }
    rebuildBankGroups();
  }
  void prepareBoardForBody() noexcept {
    const Tables& t=*table;modes=t.modes;modesUp8=(modes+7)&~7;
    for(int k=modes;k<modesUp8;++k){
      boardTurnRe[k]=boardTurnIm[k]=0.f;
      for(int p=0;p<2*points+1;++p)boardPushK[k/8][p][k&7]=0.f;
      for(int out=0;out<outs;++out){outNow[out][0][k]=outNow[out][1][k]=0.f;}
      for(Radiation& path:radiation){path.boardRe[k]=path.boardIm[k]=0.f;}
      mechBoardRe[k]=mechBoardIm[k]=0.f;
      pureMechBoardRe[k]=pureMechBoardIm[k]=0.f;
    }
    // Second 4th-order Butterworth HPF at t.crossover (2600 Hz < 0.45 * 8000 Hz)
    // on each spatial zone FDN feed isolates sub-crossover modal frequencies from FDN resonances.
    for(int stage=0;stage<2;++stage)
      hpCoeffs[stage].set(filters::Design(Shape::HighPass,t.crossover,stage?1.3066:.5412,0.,sampleRate));
    // A critically damped two-pole roll-off at 8.0 kHz lets C7-C8 H2/H3 breathe
    // naturally (instead of brickwalling 8-14 kHz at 5.6 kHz) while keeping
    // C4-F#6 and pp >10 kHz radiation balanced against Salamander and Piano V3.
    hpCoeffs[2].set(radiationLowPass(sampleRate));
    {besideHpCoeffs.set(filters::Design(Shape::HighPass,t.besideLow,.7071067811865476,0.,sampleRate));
      const double top=math::Exp(-2*pi*std::min(.45*sampleRate,t.besideHigh)/sampleRate);
      besideLpB0=t.besideGain*(1-top);besideLpTop=top;}
    for(int m=0;m<micCount;++m){
      const double fc=micMechSpec(t.design.upright,m).cutoffHz;
      mechLpAlpha[m]=fc>0.?static_cast<float>(1.-math::Exp(-2*pi*std::min(fc,.45*sampleRate)/sampleRate)):1.f;
    }
    const double lfLoHz=std::max(64.,t.design.dipoleHertz);
    const Biquad lHp=filters::Design(Shape::HighPass,lfLoHz,.70710678,0.,sampleRate);
    const Biquad lLp=filters::Design(Shape::LowPass,lfHiHz,.70710678,0.,sampleRate);
    lfHpCoeffs.set(lHp);lfLpCoeffs.set(lLp);
    {
      constexpr double refSr=48000.;
      double eLf=0;
      Biquad blHp=filters::Design(Shape::HighPass,lfLoHz,.70710678,0.,refSr);
      Biquad blLp=filters::Design(Shape::LowPass,lfHiHz,.70710678,0.,refSr);
      for(int s=0;s<2048;++s){
        const double imp=s==0?1.:0.;
        const double yl=blLp.Process(blHp.Process(imp));
        eLf+=yl*yl;
      }
      lfBpEnergy=std::max(eLf,1e-30);
    }
    {
      constexpr double fMid=5200.;
      const double w=math::Tan(pi*std::min(fMid,.45*sampleRate)/sampleRate);
      boardHfA1=(w-1)/(w+1);
      hfA1=static_cast<float>(boardHfA1);
      assert(t.crossover>0.);
      hfMinDelay=hfRingSize;
      for(int k=0;k<hfLines;++k){
        // A line keeps its travel time at every rate: whole samples from
        // the ring and the rest, from half a sample to one and a half, from
        // a first-order allpass (Thiran's, flat in level, so the line's
        // loss stays its own). To 3.6.0 the length was cut to whole samples
        // and the rest leaned on the loss filter, which was right at the
        // lowest frequencies only: the lines' comb moved with the host's
        // rate. At 48 kHz the lengths are whole, the allpass is one
        // sample's delay and nothing has moved.
        const double length=hfFrames48k[k]*sampleRate/48000.;
        const int delay=std::max(1,static_cast<int>(length-.5));
        const double part=length-delay;
        const int z=k/hfLinesPerZone,lk=k&3;
        hfDelay[k]=delay;hfDelayKz[lk][z]=delay;
        hfPartKz[lk][z]=static_cast<float>((1-part)/(1+part));
        hfMinDelay=std::min(hfMinDelay,delay);
      }
      const double w4=2*pi*4000./sampleRate,cw=math::Cos(w4),sw=math::Sin(w4),c2w=math::Cos(2*w4),s2w=math::Sin(2*w4);
      double extra4kPower=1;
      for(int stage=0;stage<2;++stage){
        const BiquadCoeffs& c=hpCoeffs[stage];
        const double nr=c.b0+c.b1*cw+c.b2*c2w,ni=-c.b1*sw-c.b2*s2w;
        const double dr=1+c.a1*cw+c.a2*c2w,di=-c.a1*sw-c.a2*s2w;
        extra4kPower*=(nr*nr+ni*ni)/std::max(1e-12,dr*dr+di*di);
      }
      boardExtra4kPower=extra4kPower;
    }
    updateDiffuserWeights(true);
  }
  void tuneBoard() noexcept {
    const Tables& t=*table;
    const double lossScale=math::Pow(2.,1-2*controls.soundboard);
    for(int k=0;k<modes;++k){const double hertz=t.modeHertz[k],w=2*pi*hertz/sampleRate;
      const double gOrig=math::Exp(-pi*hertz*t.modeLoss[k]*lossScale/sampleRate);
      // Parseval-compensated modal overlap refinement on horizontal grand boards:
      // accelerate 60-135 Hz LF onset build-up, smooth sparse 100-210 Hz valleys,
      // and gently broaden the 420-1050 Hz transition band while tapering above
      // 1.05 kHz, conserving per-mode impulse energy.
      const double f2=hertz*hertz,f4=f2*f2,bodyScale=t.design.upright?0.:1.;
      const double qScale=t.design.upright?0.:(t.modeLoss[0]<.0285?1.:.55);
      const double lfBoost=bodyScale*.23*(f4/(f4+60.*60.*60.*60.))/(1.+f4/(135.*135.*135.*135.));
      const double lowMidSmooth=qScale*.48*(f4/(f4+135.*135.*135.*135.))/(1.+f4/(450.*450.*450.*450.));
      const double midSmooth=qScale*.18*(f4/(f4+420.*420.*420.*420.))/(1.+f4/(950.*950.*950.*950.));
      // Estimate the grand rim's contribution to damping by bounding
      // the free board's T60 to one second at neutral Soundboard. A
      // slowly decaying first mode can otherwise dominate well after
      // the dampers land. Retain the control range and modal energy.
      const double ribLoss=pi*hertz*t.modeLoss[k]*lossScale*(1.+lfBoost+lowMidSmooth+midSmooth);
      const double rimFloor=bodyScale*6.90775527898*lossScale;
      const double g=math::Exp(-std::max(ribLoss,rimFloor)/sampleRate);
      const double denom=1.-gOrig*gOrig;
      const double energyNorm=denom>1e-12?math::Sqrt((1.-g*g)/denom):1.;
      boardTurnRe[k]=static_cast<float>(math::Cos(w)*g);boardTurnIm[k]=static_cast<float>(math::Sin(w)*g);
      const int kg=k/8,kl=k&7;
      for(int p=0;p<points;++p){boardPushK[kg][p][kl]=static_cast<float>(energyNorm*t.modeIn[p][k]/sampleRate);
        boardPushK[kg][points+p][kl]=static_cast<float>(energyNorm*t.modeEdge[p][k]/sampleRate);}
      double all=0;
      for(int p=0;p<points;++p)all+=t.modeEdge[p][k];
      boardPushK[kg][2*points][kl]=static_cast<float>(energyNorm*(all/points+rimHeave*t.modeHeave[k])/sampleRate);}
    {
      const double a1=boardHfA1,hfEta=hfLoss*lossScale;
      double g4kSqSum=0;
      for(int k=0;k<hfLines;++k){
        const int z=k/hfLinesPerZone,lk=k&3;
        const double pass=hfFrames48k[k]/48000.;
        const double gLow=std::min(.999,math::Exp(-pi*t.crossover*hfEta*pass));
        const double gHigh=std::min(gLow,math::Exp(-pi*8000.*hfEta*pass));
        hfB0Kz[lk][z]=static_cast<float>(.5*(gLow*(1+a1)+gHigh*(1-a1)));
        hfB1Kz[lk][z]=static_cast<float>(.5*(gLow*(1+a1)-gHigh*(1-a1)));
        const double g4k=math::Exp(-pi*4000.*hfEta*pass);
        g4kSqSum+=g4k*g4k;
      }
      const double g4kSqMean=g4kSqSum/hfLines;
      // With the warmer radiation filter, a less lossy board puts a larger
      // share of its high-band energy into the diffuse decay.
      const double latePower=mix(.110,.155,controls.soundboard);
      hfPowerNorm=static_cast<float>(math::Sqrt(latePower*(1-g4kSqMean)/std::max(g4kSqMean*boardExtra4kPower,1e-6)));
    }
  }
  // The radiation's roll-off at 8 kHz as it stands at 48 kHz, where every
  // piano was voiced, at any rate. To 3.6.0 it was designed anew at each
  // rate by the bilinear transform, which bends the top of the band towards
  // the rate's own limit: against 48 kHz the filter stood 2.0 dB lower at
  // 16 kHz at 44.1 kHz and 5.1 dB higher at 96 kHz, and the top octave's
  // band from 9 to 16 kHz came 1 to 3 dB down and 2 to 4 dB up with it.
  // Now the 48 kHz filter's poles are kept, in hertz and in damping, and
  // the numerator is set so that the level is the 48 kHz filter's at 0, 8
  // and 16 kHz: within 0.2 dB of it to 16 kHz at 88.2 kHz and above, within
  // 0.6 dB at 44.1 kHz. At 48 kHz it is the filter it was. Under 40 kHz,
  // where 16 kHz is out of reach, the old design stands.
  static Biquad radiationLowPass(double sampleRate) noexcept {
    const Biquad at48=filters::Design(Shape::LowPass,8000.,.54,0.,48000.);
    if(sampleRate==48000.)return at48;
    const Biquad own=filters::Design(Shape::LowPass,std::min(.45*sampleRate,8000.),.54,0.,sampleRate);
    const double under=4*at48.a2-at48.a1*at48.a1;
    if(!(sampleRate>=40000.)||!(under>0))return own;
    const double stretch=48000./sampleRate;
    const double radius=math::Pow(at48.a2,.5*stretch),turn=stretch*math::Atan2(math::Sqrt(under),-at48.a1);
    if(!(turn<pi))return own;
    const double a1=-2*radius*math::Cos(turn),a2=radius*radius;
    const auto power=[](double b0,double b1,double b2,double w) noexcept {
      const double re=b0+b1*math::Cos(w)+b2*math::Cos(2*w),im=b1*math::Sin(w)+b2*math::Sin(2*w);
      return re*re+im*im;};
    const auto wanted=[&](double hertz) noexcept {
      const double w48=2*pi*hertz/48000.,w=2*pi*hertz/sampleRate;
      return power(at48.b0,at48.b1,at48.b2,w48)/power(1,at48.a1,at48.a2,w48)*power(1,a1,a2,w);};
    // |b0 + b1/z + b2/z^2|^2 = B0 cos^2(w/2) + B1 sin^2(w/2) + B2 sin^2(w),
    // with B0 = (b0+b1+b2)^2, B1 = (b0-b1+b2)^2 and B2 = -4 b0 b2.
    const double B0=wanted(0.);
    double row[2][2],need[2];
    const double at[2]{8000.,16000.};
    for(int i=0;i<2;++i){
      const double half=pi*at[i]/sampleRate,c=math::Cos(half),sn=math::Sin(half);
      row[i][0]=sn*sn;row[i][1]=4*c*c*sn*sn;need[i]=wanted(at[i])-B0*c*c;}
    const double det=row[0][0]*row[1][1]-row[0][1]*row[1][0];
    if(!(fastAbs(det)>1e-30))return own;
    const double B1=(need[0]*row[1][1]-row[0][1]*need[1])/det,B2=(row[0][0]*need[1]-need[0]*row[1][0])/det;
    const double sum=math::Sqrt(std::max(0.,B0)),difference=math::Sqrt(std::max(0.,B1)),outer=.5*(sum+difference);
    Biquad f;
    f.a1=a1;f.a2=a2;
    f.b0=.5*(outer+math::Sqrt(std::max(0.,outer*outer+B2)));
    f.b1=.5*(sum-difference);
    f.b2=f.b0>1e-30?-B2/(4*f.b0):0.;
    if(!(math::IsFinite(f.b0)&&math::IsFinite(f.b1)&&math::IsFinite(f.b2)&&math::IsFinite(a1)&&math::IsFinite(a2)))return own;
    return f;
  }
  void updateDiffuserWeights(bool snapNow) noexcept {
    if(!table)return;
    const Tables& t=*table;
    const double lfNorm=lfBypassGain/math::Sqrt(lfBpEnergy);
    for(int out=0;out<outs;++out){
      const int mic=out<roomOut?out/2:micDistant;
      const int ch=out&1;
      for(int p=0;p<points;++p){
        lfPointGoal[out][p]=p>=ribbed::kTreblePoints
          ?static_cast<float>(lfNorm*t.lfPointGain[mic][ch][p]):0.f;
      }
    }
    if(snapNow)math::MemCopy(lfPointNow,lfPointGoal,sizeof(lfPointNow));
  }
  // Each microphone's share of every mode and of the bridge's direct sound,
  // for the lid and the levels as they are.
  void mixMics() noexcept {
    const Tables& t=*table;
    const double lid=clamp(controls.lid,0,1);
    const double at=lid*(lidStops-1);const int stop=std::min(lidStops-2,static_cast<int>(at));const double between=at-stop;
    for(int out=0;out<outs;++out){math::MemSet(outGoal[out],0,sizeof(outGoal[out]));tapCount[out]=tapTrebleCount[out]=tapBesideCount[out]=airTapCount[out]=0;
      math::MemSet(hfWeightedSignKz[out],0,sizeof(hfWeightedSignKz[out]));}
    for(int mic=0;mic<micCount;++mic){
      const MicSpec& spec=t.mic[mic];
      // Every microphone hears the piano as loud as the close pair at the
      // same level: a fader is a balance, and the distance is in the sound
      // already. The room each one hears comes on top of that. Its level
      // and polarity apply after its circuit, in the mix.
      const double even=math::Sqrt(t.micLevel[micClose]/t.micLevel[mic]);
      // A microphone that hears the board through the case hears it in the
      // opposite polarity (MicSpec::side), and on an upright the pairs
      // behind the board and those in front would cancel each other's bass.
      // Each is wired, as an engineer flips the ones on the far side, so
      // that the board's bass reaches all of them alike; Invert comes on top.
      polarity[mic]=static_cast<float>(spec.side*(controls.invert[mic]?-1:1));
      levelGoal[mic]=static_cast<float>(polarity[mic]*clamp(controls.mic[mic],0,2));
      // Its share of the room, by where it stands (MicSpec::room), at the
      // level 2.15.0 gave it at its default Room; the room's size sets how
      // much and how long it rings (sizeRoom). Closing a grand's lid shields
      // inside microphones (Close and Tube) from the room.
      const double lidIsolation=(mic==micClose||mic==micTube)?mix(t.design.upright?.72:.58,1.,math::Pow(lid,.7)):1.;
      roomShare[mic]=static_cast<float>(controls.roomHeard?even*spec.room*lidIsolation:0);
    }
    updateRoomTop(!quiet);
    // The room hears the piano as the distant pair does.
    for(int mic=0;mic<micCount;++mic){
      const MicSpec& spec=t.mic[mic];
      const double even=math::Sqrt(t.micLevel[micClose]/t.micLevel[mic]);
      const double shut=spec.shade*math::Pow(1-lid,1.5);
      for(int feed=0;feed<2;++feed){
        if(feed==1&&mic!=micDistant)continue;
        const double gain=feed?1:even;
        for(int ch=0;ch<2;++ch){const int out=feed?roomOut+ch:2*mic+ch;
          for(int part=0;part<2;++part){
            const float* direct=t.direct[mic][ch][part];const float* floor=t.floor[mic][ch][part];const float* diffuse=t.diffuse[mic][ch][part];
            const float* lidA=t.lid[stop][mic][ch][part];const float* lidB=t.lid[stop+1][mic][ch][part];
            float* goal=outGoal[out][part];
            for(int k=0;k<t.modes;++k)
              goal[k]+=static_cast<float>(gain*(shade(shut,t.modeHertz[k])*(direct[k]+diffuse[k])+spec.floor*floor[k]
                                                +spec.lid*(lidA[k]+(lidB[k]-lidA[k])*between)));
          }
          double zoneDirectSq[hfZones]{},zoneWeightSq[hfZones]{};
          for(int p=0;p<points;++p){
            const auto add=[&](HfTap tap,double g){
              if(tap.gain==0||g==0)return;
              const TapRead read=tapRead(tap.seconds,sampleRate,lineSize-1);
              for(int k=0;k<read.count;++k)taps[out][tapCount[out]++]={p,p*lineStride,read.delay[k],static_cast<float>(g*tap.gain*read.weight[k])};};
            const auto addBesideOnly=[&](HfTap tap,double g){
              if(tap.gain==0||g==0)return;
              const TapRead read=tapRead(tap.seconds,sampleRate,besideSpan-chunk-1);
              for(int k=0;k<read.count;++k)tapsBeside[out][tapBesideCount[out]++]={p,p*besideStride,read.delay[k],static_cast<float>(g*tap.gain*read.weight[k])};};
            const double directGain=gain*(1-.85*shut);
            add(t.hfDirect[mic][ch][p],directGain);
            const double dg=directGain*t.hfDirect[mic][ch][p].gain,dg2=dg*dg;
            for(int z=0;z<hfZones;++z){const double wz=t.hfZoneWeight[p][z];zoneDirectSq[z]+=wz*wz*dg2;zoneWeightSq[z]+=wz*wz;}
            const double hfLidScale=micHfLidScale(t.design.upright,mic,p);
            add(t.hfFloor[mic][ch][p],gain*spec.floor);
            add(t.hfLid[stop][mic][ch][p],gain*spec.lid*hfLidScale*(1-between));
            add(t.hfLid[stop+1][mic][ch][p],gain*spec.lid*hfLidScale*between);
            for(int e=0;e<hfDiffuseTaps;++e)addBesideOnly(t.hfDiffuse[mic][ch][p][e],gain*(1-.6*shut)*.45);
            const int cIn=mic==micTube?0:ch;
            const auto addAir=[&](HfTap tap,double g){
              if(tap.gain==0||g==0)return;
              airTaps[out][airTapCount[out]++]={p*airStride,std::min(airLineSize-1,static_cast<int>(tap.seconds*sampleRate+.5)),static_cast<float>(g*tap.gain)};
            };
            const double airMicGain=feed?1.:micMechSpec(t.design.upright,mic).airGain;
            addAir(t.airDirect[mic][cIn][p],directGain*airMicGain);
            addAir(t.airFloor[mic][cIn][p],gain*spec.floor*airMicGain);
            addAir(t.airLid[stop][mic][cIn][p],gain*spec.lid*(1-between)*airMicGain);
            addAir(t.airLid[stop+1][mic][cIn][p],gain*spec.lid*between*airMicGain);
            if(p==ribbed::kTreblePoints-1)tapTrebleCount[out]=tapCount[out];
          }
          for(int z=0;z<hfZones;++z){
            const float zg=static_cast<float>(zoneWeightSq[z]>0?math::Sqrt(zoneDirectSq[z]/zoneWeightSq[z]):0.);
            for(int k=0;k<hfLinesPerZone;++k){
              const int lk=z*hfLinesPerZone+k;
              // Zone zero covers the top end of the plain bridge. Here
              // the Close capsules already share the direct arrival.
              // Opposite late returns can nearly null a sustained partial
              // in one channel. The 2/3 pressure ratio is a voicing
              // estimate. Keep the centre of the board diffuse.
              const bool opposing=mic==micClose&&z==0&&hfSigns[2*mic][lk]!=hfSigns[2*mic+1][lk];
              hfWeightedSignKz[out][k][z]=zg*hfSigns[out][lk]*(opposing?2.f/3.f:1.f);
            }
          }
        }
      }
    }
    for(int m=0;m<=micCount;++m){
      if(m==micTube){pairSharedMainTaps[m]=false;continue;}
      const int o0=m<micCount?2*m:roomOut,o1=o0+1;
      bool shared=(tapCount[o0]==tapCount[o1]&&tapTrebleCount[o0]==tapTrebleCount[o1]);
      if(shared){
        for(int k=0;k<tapCount[o0];++k){
          if(taps[o0][k].point!=taps[o1][k].point||taps[o0][k].delay!=taps[o1][k].delay){shared=false;break;}
        }
      }
      pairSharedMainTaps[m]=shared;
    }
    buildTapPlans();
    // A board answers each frequency in its own way, so a key comes out of
    // the microphones stronger or weaker than its neighbours, as a piano's
    // keys do before it is voiced. KeyVoicing.h holds what each key's strings
    // alone give every pair, and every two pairs together, since pairs in a
    // mix add as waves, against the even scale through the keys: each key
    // pulls on the board by what brings it there in this mix. Each pair's
    // scale is set at the close pair's level
    // without the room, which also keeps the balance above where the modes
    // alone do not.
    static_assert(std::size(keyHeard)==bodyCount,"KeyVoicing.h must cover all bodies");
    static_assert(std::size(keyEven)==bodyCount,"KeyVoicing.h keyEven must cover all bodies");
    static_assert(std::size(keySoft)==bodyCount,"KeyVoicing.h keySoft must cover all bodies");
    const int body=static_cast<int>(controls.body);
    // A key's pull for pairs at `level`, each signed as it is wired, so only
    // Invert signs it (KeyVoicing.h measures the microphones dry without the
    // room so voicing stays consistent across all Room sizes).
    double level[micCount];
    for(int a=0;a<micCount;++a)level[a]=levelGoal[a]*t.mic[a].side;
    // The softest blows: with the pulls above, what each pair alone and the
    // mix hear of them, in dB, and from it what brings each key onto the
    // even scale through its neighbours (softnessOf). It moves no level over
    // the keys, only a key against its neighbours.
    double softLevel[micCount+1][keyCount];
    const auto decibels=[](double power){return 10*math::Log10(std::max(power,1e-30));};
    // The room this mix hears against what the distant pair alone hears of
    // the strings, the room being fed what that pair hears (roomOfDistant).
    double roomUp=0;
    if(roomShare[micDistant]>0)
      for(int a=0;a<micCount;++a){const double share=level[a]*roomShare[a]/roomShare[micDistant];roomUp+=share*share;}
    roomUp*=roomOfDistant;
    for(int i=0;i<keyCount;++i){
      const float trim=static_cast<float>(math::Pow(10.,scaleTrimDb(i,t.design.upright)/20));
      // `bridged` drives open sympathetic strings, duplex scales, and the harp
      // at other frequencies (own.bridge cancels self-excitation). Use the
      // smooth scale voicing rather than inverting micClose's radiation nulls,
      // which otherwise over-drives duplex rings (e.g. Studio Grand C5).
      standardVoicing[i]=trim;
      const float* heard=keyHeard[body][i];
      const float* softHeard=keySoft[body][i];
      double got=0,even=0,individualPower=0,attackPowerChange=0,unshapedPower=0,gotSoft=0,individualSoft=0,distantHeard=0;
      for(int a=0;a<micCount;++a){
        // The diagonal is this microphone heard alone. Read it before
        // accumulating cross-products for the main mix.
        const double target=keyEven[body][i][a],measured=*heard;
        if(a==micDistant)distantHeard=measured;
        const float solo=static_cast<float>(math::Sqrt(target/measured));
        stemVoicing[a][i]=solo*trim;
        softLevel[a][i]=decibels(target/measured**softHeard);
        individualSoft+=level[a]*level[a]**softHeard;
        const auto& attack=attackVoicing[a][i];
        const double unshaped=attack.unshapedPower>0?attack.unshapedPower:measured;
        even+=level[a]*level[a]*target;
        const double power=level[a]*level[a]*measured;
        individualPower+=power;
        const double contribution=level[a]*level[a]*unshaped;
        unshapedPower+=contribution;
        attackPowerChange+=contribution*attack.change;
        for(int b=a;b<micCount;++b){
          got+=(a==b?1:2)*level[a]*level[b]**heard++;
          gotSoft+=(a==b?1:2)*level[a]*level[b]**softHeard++;
        }
      }
      // Guard against deep phase cancellation between faders (up to 20 dB,
      // covering genuine dry multi-mic cancellations like Studio Grand MIDI 94).
      // A measured solo pickup has no such cancellation: the individual powers
      // justify its range without amplifying an extreme near-null blend.
      constexpr double limitPower=10.*10.;
      const double low=std::min(even/limitPower,individualPower);
      const double high=std::max(even*limitPower,individualPower);
      // Where the pairs cancel each other on a key, the room they share does
      // not, and pulling the key up by all that was cancelled brought its
      // room up with it: by 2.5 to 3.3 dB on the worst key of four pianos
      // with all five pairs up, by 8.4 dB on the Studio Grand's F#6. The key
      // comes as loud as its neighbours with the room counted, and exactly
      // as before where nothing cancels: a pair alone, and without the room.
      const double held=clamp(got,low,high),room=roomUp*distantHeard;
      const double withRoom=room>0?(1+room/individualPower)/(1+room/held):1;
      voicing[i]=even>0?static_cast<float>(math::Sqrt(even/held*withRoom))*trim:trim;
      softLevel[micCount][i]=decibels(even/clamp(got,low,high)*std::max(gotSoft,individualSoft/limitPower));
      // Weight each receiver by the power it contributes. A quiet solo
      // with a deep null must not attenuate louder microphones in a blend.
      mixAttackChange[i]=unshapedPower>0?static_cast<float>(attackPowerChange/unshapedPower):0;
      // A sustained partial can cancel between microphones whose first
      // arrivals are still separate. Limit the pull from that cancellation
      // to twice the independent pressure on the first arrival. Leave
      // individual pair calibrations and the settled voicing alone.
      const double reference=std::min(even,individualPower)*withRoom;
      if(!hasAttack[i]&&held>0&&4*held<reference)
        mixAttackChange[i]=static_cast<float>(math::Sqrt(4*held/reference)-1.);
    }
    // A pair alone hears the same whatever the mix: only a new piano moves it.
    for(int a=body==softVoicedBody?micCount:0;a<=micCount;++a){
      double curve[keyCount];
      evenScale(softLevel[a],curve);
      float* voiced=a<micCount?stemSoftVoicing[a]:softVoicing;
      for(int i=0;i<keyCount;++i)
        voiced[i]=static_cast<float>(math::Pow(10.,clamp(curve[i]-softLevel[a][i],-softVoicingMostDb,softVoicingMostDb)/20)-1);
    }
    softVoicedBody=body;
    // What sounds glides to the new mix; silence takes it at once.
    updateDiffuserWeights(quiet);
    earlyCacheDirty=true;
    outMoving=!quiet;
    if(quiet)snapMix();
  }
  void settleRoomTop() noexcept {
    roomTopGliding=0;
    math::MemCopy(roomTop,roomTopTarget,sizeof(roomTop));
    math::MemSet(roomTopStep,0,sizeof(roomTopStep));
  }
  void updateRoomTop(bool glide) noexcept {
    if(!table)return;
    const double lid=clamp(controls.lid,0,1);
    const double lidOpen=math::Pow(lid,.7);
    const double roomAir=clamp(static_cast<double>(controls.room),0.,1.);
    const double closeTopHz=table->design.upright?mix(2000.,4200.,lidOpen*roomAir):mix(2000.,5500.,lidOpen*roomAir);
    const double tubeTopHz=mix(3200.,6000.,lidOpen);
    math::MemSet(roomTopTarget,0,sizeof(roomTopTarget));
    roomTopTarget[micClose]=1-math::Exp(-2*pi*std::min(closeTopHz,.45*sampleRate)/sampleRate);
    roomTopTarget[micTube]=1-math::Exp(-2*pi*std::min(tubeTopHz,.45*sampleRate)/sampleRate);
    if(!glide){
      settleRoomTop();
      return;
    }
    const int samples=roomDesign.gliding>0?roomDesign.gliding:std::max(1,static_cast<int>(math::Lround(.025*sampleRate)));
    const double invN=1./static_cast<double>(samples);
    for(int m=0;m<micCount;++m)roomTopStep[m]=(roomTopTarget[m]-roomTop[m])*invN;
    roomTopGliding=samples;
  }
  void prepareRoom() {
    // Fibonacci spreads scaled by sampleRate/48000 for Keyra's case knock spreader,
    // plus shared Golden-Ratio / Fibonacci concert hall preparation.
    const double rateScale=sampleRate/HallC::kReferenceRate;
    constexpr double spreads[roomSpreads]{.0034,.0055,.0089};
    for(int k=0;k<roomSpreads;++k){
      const int p48=HallDesign::NearestPrime(static_cast<int>(spreads[k]*HallC::kReferenceRate),3,spreadSize-4,[&](int){return false;});
      spreadDelay[k]=std::max(3,std::min(spreadSize-3,static_cast<int>(math::Lround(p48*rateScale))));
    }
    roomDesign.Prepare(sampleRate,4);
    for(auto& path:radiation)path.roomTank.Clear();
    if(table){roomDesign.sized=-1.f;sizeRoom(false);}
  }
  void sizeRoom(bool glide) noexcept {
    const float room=clampf(controls.room,0,1);
    if(room==roomDesign.sized)return;
    roomDesign.SetSize(room,glide);
    const double scale=HallC::DecayScale(room);
    const double lenScale=HallC::LengthScale(room);
    // Each microphone channel's reflections off the golden-ratio hall at this size:
    // 5 primary walls + 1 stage canopy + 7 second-order lateral/corner/balcony bounces.
    double early[2*micCount][earlyWalls]{},gain[2*micCount][earlyWalls]{};
    {const Design& d=table->design;
     const Vec up=d.upright?Vec{0,1,0}:Vec{0,0,1};
     const Vec board{.5*d.boardX,.5*d.boardY,0};
     const Vec along=d.upright?Vec{0,0,-1}:Vec{1,0,0},across=d.upright?Vec{1,0,0}:Vec{0,1,0};
     const double under=d.upright?.25:.7,length=d.upright?0:d.boardX,width=d.upright?d.boardX:d.boardY;
     double behind=3.4*scale,beyond=length+8.9*scale,side=3.7*scale,ceiling=5.5*scale-under,lowSide=-side,highSide=width+side;
     for(int m=0;m<micCount;++m)for(int ch=0;ch<2;++ch){const Vec at=table->mic[m].position[ch];
       behind=std::max(behind,1.5-dot(at,along));beyond=std::max(beyond,dot(at,along)+1.5);
       lowSide=std::min(lowSide,dot(at,across)-1.5);highSide=std::max(highSide,dot(at,across)+1.5);ceiling=std::max(ceiling,dot(at,up)+1.5);}
     const HallG::HallBox box{
       {along.x,along.y,along.z},{across.x,across.y,across.z},{up.x,up.y,up.z},
       behind,beyond,lowSide,highSide,ceiling,3.77*lenScale-under};
     const HallG::Vec3 source{board.x,board.y,board.z};
     for(int m=0;m<micCount;++m){const MicSpec& spec=table->mic[m];
       for(int ch=0;ch<2;++ch){const Vec at=spec.position[ch],aim=spec.axis[ch];
         const HallG::EarlyTapSet taps=HallG::ComputeReflections(
           box,source,{at.x,at.y,at.z},{aim.x,aim.y,aim.z},spec.cardioid,room,sampleRate,earlySize-3);
         for(int w=0;w<earlyWalls;++w){
           early[2*m+ch][w]=taps.delaySamples[static_cast<std::size_t>(w)];
           gain[2*m+ch][w]=taps.gain[static_cast<std::size_t>(w)];
         }
       }
       // A pair's two sides in a diffuse field.
       const double apart=norm(spec.position[1]-spec.position[0]);
       roomOwn[m]=1;roomCross[m]=0;roomBond[m]=0;
       if(m==micTube)continue;
       if(apart<.05){
         const double shared=clamp(spec.diffuseCoherence(),-1,1);
         const double mid=math::Sqrt(1+shared),sideMix=math::Sqrt(1-shared);
         roomOwn[m]=static_cast<float>((mid+sideMix)*.5);
         roomCross[m]=static_cast<float>((mid-sideMix)*.5);
       // The grand's Close pair bonds its two room channels lower (0.85 against 1.9), so the 100-400 Hz room tail keeps its stereo width.
       }else roomBond[m]=static_cast<float>(1-math::Exp(-2*pi*std::min(.45*sampleRate,((!table->design.upright&&m==micClose)?0.85:1.9)*343/(2*pi*apart))/sampleRate));}}
    const int samples=roomDesign.gliding;
    const double invN=samples>0?1./static_cast<double>(samples):0.;
    for(int c=0;c<2*micCount;++c)for(int w=0;w<earlyWalls;++w){earlyTarget[c][w]=early[c][w];earlyGainTarget[c][w]=gain[c][w];
      if(samples==0){earlyDelay[c][w]=early[c][w];earlyStep[c][w]=0;earlyGain[c][w]=gain[c][w];earlyGainStep[c][w]=0;}
      else{earlyStep[c][w]=(early[c][w]-earlyDelay[c][w])*invN;earlyGainStep[c][w]=(gain[c][w]-earlyGain[c][w])*invN;}}
    earlyCacheDirty=true;
    updateRoomTop(glide);
  }
  void updateEarlyCache() noexcept {
    if(!table)return;
    const float ceilingShade=table->design.upright?1.f:static_cast<float>(mix(.35,1.,clamp(controls.lid,0.,1.)));
    const float eCross=static_cast<float>(roomDesign.earlyCrossNow);
    for(int c=0;c<2*micCount;++c){
      const int m=c/2;
      const bool blendSides=m!=micTube&&m!=micXY;
      int count=0,maxWh=0;
      for(int pass=0;pass<2;++pass){
        for(int w=0;w<earlyWalls;++w){
          const bool isRoof=(w==4||w==5||w==8||w==9||w==12);
          const float g=static_cast<float>(earlyGain[c][w]);
          const float wg=isRoof?g*ceilingShade:g;
          if(wg==0.f)continue;
          const float cross=(blendSides&&(w==2||w==3||(w>=6&&w<=11)))?(w>=6?static_cast<float>(invPhi2):eCross):0.f;
          if((cross!=0.f)!=(pass==1))continue;
          const float at=static_cast<float>(earlyDelay[c][w]);
          const int wh=static_cast<int>(at);
          const float pt=at-wh;
          const float wgSelf=cross!=0.f?wg*(1.f-cross):wg;
          const float wgOther=cross!=0.f?wg*cross:0.f;
          earlyTaps[c][count++]={wh,wgSelf*(1.f-pt),wgSelf*pt,wgOther*(1.f-pt),wgOther*pt};
          maxWh=std::max(maxWh,wh);
        }
        if(pass==0)earlyUnblendedCount[c]=count;
      }
      earlyTapCount[c]=count;
      earlyMaxWhole[c]=maxWh;
    }
    earlyCacheDirty=false;
  }
  // A room with nothing in it takes its size at once: what is reset or put
  // to rest plays as a room set to it from the start.
  void settleRoom() noexcept {
    roomDesign.Settle();
    math::MemCopy(earlyDelay,earlyTarget,sizeof(earlyDelay));math::MemCopy(earlyGain,earlyGainTarget,sizeof(earlyGain));
    math::MemSet(earlyStep,0,sizeof(earlyStep));math::MemSet(earlyGainStep,0,sizeof(earlyGainStep));
    earlyCacheDirty=true;
  }
  void clearRadiation() noexcept {
    std::fill_n(sameBoard,micCount,true);
    const int clearBeside=points*besideStride;
    radiation[mainReceiver].clear(clearBeside);
    math::MemSet(mixEarly,0,sizeof(mixEarly));
    for(int m=0;m<micCount;++m)if(radiation[m].computed[m]){
      radiation[m].clear(clearBeside);
      math::MemSet(&stemEarly[2*m],0,2*sizeof(stemEarly[0]));
    }
    math::MemSet(mechBoardRe,0,sizeof(mechBoardRe));math::MemSet(mechBoardIm,0,sizeof(mechBoardIm));
    math::MemSet(pureMechBoardRe,0,sizeof(pureMechBoardRe));math::MemSet(pureMechBoardIm,0,sizeof(pureMechBoardIm));
    math::MemSet(mechLpState,0,sizeof(mechLpState));math::MemSet(pureMechLpState,0,sizeof(pureMechLpState));
    mechBoardActive=false;pureMechBoardActive=false;
    settleRoom();settleRoomTop();math::MemSet(spreadLine,0,sizeof(spreadLine));
  }
  void retireVoice(int i) noexcept {
    Voice& v=voices[i];
    v.active=false;v.forcing=false;v.twoPole=false;v.sounding=0;v.bloomLp=v.bloomBandLp=v.bloomHpState=0;v.bloomEnv=0;
    v.boltEnv=v.boltX1=v.boltX2=v.boltY1=v.boltY2=0;v.pluckMuteLeft=0;v.pluckMuteGain=1.f;v.strikeVel=0.f;
    for(int m=0;m<maxLong;++m)v.longY1[m]=v.longY2[m]=0;
    math::MemSet(v.re,0,sizeof(v.re));math::MemSet(v.im,0,sizeof(v.im));math::MemSet(v.force,0,sizeof(v.force));
    OwnMotion& own=ownMotion[i];
    own.travel=own.crossTravel=own.near=0;
    own.frame.z1=own.frame.z2=0;
    math::MemSet(own.bridge,0,sizeof(own.bridge));math::MemSet(own.nearEnd,0,sizeof(own.nearEnd));
    for(int j=0;j<contactSpan;++j)if(contacts[j].key==i){contacts[j].active=false;contacts[j].attackLeft=0;}
  }
  void silence(bool resetFadeQueue=true) noexcept {
    std::fill_n(releaseVel,keyCount,.5f);
    std::fill_n(releaseContact,keyCount,0.f);
    if(resetFadeQueue){
      clearFadeTiming();
      for(auto& sr:scheduledReleases)sr.active=false;
      pendingReleaseCount=0;
    }
    pedalSpeedScale=1.f;
    for(auto& v:voices){v.active=false;v.forcing=false;v.twoPole=false;v.sounding=0;v.damper=0;v.appliedDamper=-1;v.bloomLp=v.bloomBandLp=v.bloomHpState=0;v.bloomEnv=0;v.boltEnv=v.boltX1=v.boltX2=v.boltY1=v.boltY2=0;v.pluckMuteLeft=0;v.pluckMuteGain=1.f;v.strikeVel=0.f;for(int m=0;m<maxLong;++m)v.longY1[m]=v.longY2[m]=0;
      math::MemSet(v.re,0,sizeof(v.re));math::MemSet(v.im,0,sizeof(v.im));math::MemSet(v.force,0,sizeof(v.force));}
    contactSpan=0;
    zeroAllBankState();
    clearRadiation();
    for(double& x:travel)x=0;
    for(double& x:crossTravel)x=0;
    for(double& x:duplexTravel)x=0;
    railRe=railIm=0;
    for(double& x:bridgeBack)x=0;
    math::MemSet(sympTiltState,0,sizeof(sympTiltState));
    math::MemSet(sympApBuf,0,sizeof(sympApBuf));
    sympApAt=0;sympHaloTail=0;
    roomDesign.preAt=0;roomDesign.diffAt=0;roomDesign.innerDiffAt=0;roomDesign.earlyDiffAt=0;roomDesign.ResetPhase();
    pedalSmooth=pedal;wooshEnv=wooshTarget=wooshChord=0.f;
    wooshLo.z1=wooshLo.z2=0;wooshHi.z1=wooshHi.z2=0;
    wooshRng=math::Random(0x243f6a88u);
    mainWooshEnv=mainWooshTarget=mainWooshChord=0.f;
    mainWooshBp.z1=mainWooshBp.z2=0.;
    mainWooshRng=math::Random(0x13579bdfu);
    math::MemSet(harpRing,0,sizeof(harpRing));
    harpScatter.Reset();
    harpAt=0;harpActive=false;harpQuiet=0;harpHeard=harpWild=false;harpLpState[0]=harpLpState[1]=Float4::Splat(0.f);
    harpIn.Clear();
    harpGainNow[0]=harpGainNow[1]=harpGainTarget[0]=harpGainTarget[1]=Float4::Splat(0.f);harpSympMix=0.f;
    std::fill_n(returns,keyCount,KeyReturn{});
    for(float& x:knocks)x=0;
    for(float& x:casePulse)x=0;
    for(float& x:caseLow)x=0;
    for(auto& state:catchAt)state[0]=state[1]=state[2]=state[3]=0;
    for(int& in:catchIn)in=-1;
    catches=0;
    hfAt=0;
    math::MemSet(airRing,0,sizeof(airRing));math::MemSet(roomAirRing,0,sizeof(roomAirRing));math::MemSet(pureMechAirRing,0,sizeof(pureMechAirRing));
    airAt=0;airTail=0;pureMechAirTail=0;airActive=false;pureMechAirActive=false;
    extDc.Reset();
    for(float& x:agraffeLp)x=0;
    for(auto& sv:shankPool)sv.active=false;
    for(auto& fb:feltPool)fb.active=false;
    for(auto& ab:actionPool)ab.active=false;
    frameRings=false;for(auto& f:frameTravel)f.z1=f.z2=0;
    for(double& x:frameAt)x=0;
    for(auto& place:frameKnock)place.Clear();
    trebleWood.Clear();
    capoWood.Clear();
    for(int i=0;i<keyCount;++i){bankAwake[i]=false;bankEnergy[i]=0;}
    lifts=0;
    // Silence takes the microphones' mix at once.
    snapMix();
    rest();
  }
  void select() noexcept {
    syncStrikeMechanicsGain();
    table=&tables[static_cast<int>(controls.body)];
    math::MemSet(attackVoicing,0,sizeof(attackVoicing));
    std::fill_n(hasAttack,keyCount,false);
    for(const auto& entry:keyAttackPullRatios)if(entry.body==static_cast<int>(controls.body)){
      attackVoicing[entry.mic][entry.key]={entry.ratio-1,entry.unshapedPower};
      hasAttack[entry.key]=true;
    }
    // The bridge moves at about a third of the plate's point mobility where
    // another key's strings cross it.
    mobility=.3/table->infinite;
    travelLeak=math::Exp(-2*pi*lowCrossTop/sampleRate);
    crossLeak=math::Exp(-2*pi*table->modeHertz[0]/sampleRate);
    crossIn=(1-travelLeak)*crossLeak/(crossLeak-travelLeak);
    crossOut=(1-travelLeak)*travelLeak/(crossLeak-travelLeak);
    for(int p=0;p<points;++p)for(int q=0;q<points;++q)cross[p][q]=static_cast<float>(lowCrossShare*table->bridgeCross[p][q]);
    for(Radiation& path:radiation)for(int m=0;m<micCount;++m)for(auto& c:path.circuit[m])
      designCircuit(c,m,table->micDistance[m],table->mic[m].cardioid,math::Sqrt(table->micLevel[micClose]/table->micLevel[m]),sampleRate);
    prepareBoardForBody();tuneBoard();tuneBank();mixMics();snapMix();
    liftStepVal=static_cast<float>(std::min(1.,chunk/(.015*sampleRate)));
    for(int i=0;i<keyCount;++i){
      const double seatU=clamp(i/static_cast<double>(std::max(1,table->design.undamped)),0.,1.);
      const double inertia=cosineRamp((26.-i)/18.);
      bassInertia[i]=static_cast<float>(inertia);
      const double baseSeatSec=table->design.upright?mix(.044,.014,seatU):mix(.036,.010,seatU);
      const double seatSec=baseSeatSec+(table->design.upright?.026:.042)*inertia;
      seatStepKey[i]=static_cast<float>(std::min(1.,chunk/(seatSec*sampleRate)));
    }
    // Each piano stands with its microphones in its own place in the room.
    roomDesign.sized=-1;sizeRoom(false);
  }
  void snapMix() noexcept {
    for(int out=0;out<outs;++out)math::MemCopy(outNow[out],outGoal[out],sizeof(outNow[out]));
    math::MemCopy(lfPointNow,lfPointGoal,sizeof(lfPointNow));
    math::MemCopy(levelNow,levelGoal,sizeof(levelNow));
    outMoving=false;
  }

  // Asleep: nothing sounds and nothing is computed until wake().
  void rest() noexcept {answering=2*controls.sympathetic;quiet=true;quietChunks=0;phase=0;bankFlushPhase=0;loud=0;retuneVoices=retuneBank=false;}
  // The harp cloud is the undamped strings taken together, so its felt is
  // theirs: the open strings' own damper law (bankDamperGoal for a key that
  // is not held, on the smoothed pedal), Felt Mute included.
  float harpDamper() const noexcept {
    const double on=1-clamp((pedalSmooth-.2)/.52,0,1);
    return std::max(muted(),static_cast<float>(on*on));
  }
  void aimHarp(bool snap) noexcept {
    // Sympathetic only feeds the cloud. Turned to 0 under a held pedal, what
    // already rings is left to the dampers: a loss stepped by the knob would
    // be heard as a step, each line giving up a whole pass at once.
    const double d=harpDamper(),loss=mix(harpLossOpen,harpLossDamp,d);
    for(int k=0;k<harpLines;++k){
      harpGainTarget[k>>2].v[k&3]=static_cast<float>(math::Exp(-loss*(harpDelay[k]+harpScatterMeanDelay)/sampleRate));
      if(snap)harpGainNow[k>>2].v[k&3]=harpGainTarget[k>>2].v[k&3];
    }
  }
  // What moved while it slept is where it now stands.
  void wake() noexcept {
    quietChunks=0;
    if(!quiet)return;
    quiet=false;answering=2*controls.sympathetic;
    pedalSmooth=pedal;
    harpSympMix=controls.sympathetic*(1.f-harpDamper());
    aimHarp(true);
    for(int i=0;i<keyCount;++i){bankDamper[i]=bankDamperGoal(i);damperOn[i]=damperGoal(i);bankApplied[i]=-1;}
  }
  // Every `chunk` samples, the same samples however the host cuts its blocks:
  // the bend is taken up, the dampers and the mix move on, and what has
  // decayed away is put to rest.
  void boundary() noexcept {
    if(retuneVoices){
      for(int i=0;i<keyCount;++i){Voice& v=voices[i];if(!v.active)continue;
        const int sounding=v.sounding;tune(v,i);v.sounding=std::min(sounding,v.partials);v.appliedDamper=-1;}
      if(retuneBank)tuneBank(true);
      retuneVoices=retuneBank=false;
    }else if(retuneBank){
      tuneBank(true);retuneBank=false;
    }
    // Dampers lift briskly (~15 ms), while heavy bass strings settle under
    // falling felt slower than the treble.
    const float liftStep=liftStepVal;
    constexpr float still=1e-18f;
    bool sounding=false;
    for(int i=0;i<keyCount;++i){
      const float seatStep=seatStepKey[i];
      const float lifted=damperGoal(i);
      const float goal=std::max(lifted,muted());
      Voice& v=voices[i];
      if(v.active){
        auto& own=ownMotion[i];
        if(fastAbs(own.frame.z1)+fastAbs(own.frame.z2)<still)own.frame.z1=own.frame.z2=0;
        if(fastAbs(own.travel)<still)own.travel=0;
        if(fastAbs(own.crossTravel)<still)own.crossTravel=0;
        if(fastAbs(v.bloomLp)<still)v.bloomLp=0;
        if(fastAbsf(v.bloomEnv)<still)v.bloomEnv=0;
        if(fastAbs(v.bloomBandLp)<still)v.bloomBandLp=0;
        if(fastAbs(v.bloomHpState)<still)v.bloomHpState=0;
        if(fastAbsf(v.boltEnv)<still)v.boltEnv=0;
        if(fastAbsf(v.boltX1)+fastAbsf(v.boltX2)<still)v.boltX1=v.boltX2=0;
        if(fastAbsf(v.boltY1)+fastAbsf(v.boltY2)<still)v.boltY1=v.boltY2=0;
        // Only a physical key damper can follow the finger. Mute has
        // its own felt, including on the undamped top strings. A partial
        // pedal limits the remaining key travel and a catch ends it.
        auto& contact=releaseContact[i];
        contact=std::min(contact,lifted);
        if(v.damper>=contact||goal>lifted)contact=0.f;
        if(v.damper!=goal){
          const float velocity=contact==1.f?releaseVel[i]:.5f+(releaseVel[i]-.5f)*contact;
          const float velGrade=static_cast<float>(mix(.50,1.48,velocity))/(1.f+.42f*bassInertia[i]*v.strikeVel);
          const float step=goal>v.damper?seatStep*velGrade:liftStep;
          v.damper+=(goal-v.damper)*step;
          if(fastAbsf(v.damper-goal)<.002f)v.damper=goal;
        }
        v.glide=glideOf(v);
        if(v.damper!=v.appliedDamper||fastAbsf(v.glide-v.appliedGlide)>glideStep)applyDamper(v,i);
        if(!v.forcing){
          prune(v,i);
          if(v.active){
            if(!v.twoPole)enterTwoPole(v,v);
            else{
              // Two-pole state is bridge-scaled; comparing against `still` is safe because prune scales floor2 by bridge[k]^2.
              const auto flushRange=[&](int o,int k0,int k1){
                int k=k0;
                for(;k+4<=k1;k+=4){math::FlushTiny(Float4::Load(v.im+o+k)).Store(v.im+o+k);math::FlushTiny(Float4::Load(v.re+o+k)).Store(v.re+o+k);}
                for(;k<k1;++k){if(!(fastAbsf(v.im[o+k])>still))v.im[o+k]=0.f;if(!(fastAbsf(v.re[o+k])>still))v.re[o+k]=0.f;}
              };
              const int s0=twoPoleStart0(v),across=std::min(v.sounding,v.across),sa=twoPoleStartAcross(v,across);
              flushRange(0,s0,v.sounding);
              for(int plane=3;plane<3+v.strings;++plane)flushRange(planeStart[plane],sa,across);
            }
          }
        }
        sounding=sounding||v.active;
      }
      const float bGoal=bankDamperGoal(i);
      if(bankDamper[i]!=bGoal){bankDamper[i]+=(bGoal-bankDamper[i])*(bGoal>bankDamper[i]?seatStep:liftStep);if(fastAbsf(bankDamper[i]-bGoal)<.002f)bankDamper[i]=bGoal;}
      // The damper alone, without Mute's felt, which lets go of no string
      // at once. No two dampers leave their strings at the same height.
      if(damperOn[i]!=lifted){const float before=damperOn[i];
        damperOn[i]+=(lifted-before)*(lifted>before?seatStep:liftStep);if(fastAbsf(damperOn[i]-lifted)<.002f)damperOn[i]=lifted;
        const float leaves=.2f+.6f*static_cast<float>(seeded(i,17).uniform());
        if(before>=leaves&&damperOn[i]<leaves&&muted()<leaves&&!v.active)whisper(i,std::min(1.f,(before-lifted)/leaves));}
      const bool was=bankAwake[i];
      bankAwake[i]=bankEnergy[i]>chunk*1e-14;bankEnergy[i]=0;
      if((was||bankSpeakNonZero[i])&&!bankAwake[i]&&bankDamper[i]>=1){
        const int o=i*bankSlots;
        // The speaking damper can settle only its own modes. A quiet
        // duplex still driven by the bridge keeps its phase through a beat.
        const int end=bankHasDuplex[i]&&(bankIn[o+bankPartials]!=0||bankIn[o+bankSlots-1]!=0)?bankPartials:bankSlots;
        zeroBankKeyState(i,end,bankUpperActive[i]);
      }
    }
    for(int j=0;j<contactSpan;++j){
      const auto& c=contacts[j];
      if(c.attackLeft&&!c.active&&!c.attack.twoPole&&voices[c.key].active)enterTwoPole(voices[c.key],contacts[j].attack);
    }
    sounding=sounding||contactSpan!=0;
    // A catch is over once the case has handed all of it on. Counted here,
    // at the chunk's boundary, so that the host's blocks do not decide when.
    if(catches>0){catches=0;
      for(int i=0;i<keyCount;++i){double* state=catchAt[i];
        if(catchIn[i]<0&&fastAbs(state[0])+fastAbs(state[1])+fastAbs(state[2])+fastAbs(state[3])<=1e-9*catchPush[i])
          state[0]=state[1]=state[2]=state[3]=0;
        if(catchIn[i]>=0||state[0]!=0||state[1]!=0||state[2]!=0||state[3]!=0)++catches;}}
    sounding=sounding||catches>0;
    frameRings=false;for(const auto& f:frameTravel)frameRings=frameRings||fastAbs(f.z1)+fastAbs(f.z2)>still;
    for(const auto& place:frameKnock)
      frameRings=frameRings||fastAbs(place.z1[0])+fastAbs(place.z1[1])+fastAbs(place.z2[0])+fastAbs(place.z2[1])>still;
    frameRings=frameRings||fastAbs(trebleWood.z1[0])+fastAbs(trebleWood.z1[1])+fastAbs(trebleWood.z2[0])+fastAbs(trebleWood.z2[1])>still;
    frameRings=frameRings||fastAbs(capoWood.z1[0])+fastAbs(capoWood.z1[1])+fastAbs(capoWood.z2[0])+fastAbs(capoWood.z2[1])>still;
    for(float& x:agraffeLp){if(fastAbsf(x)<still)x=0;frameRings=frameRings||x!=0;sounding=sounding||x!=0;}
    for(auto& sv:shankPool){
      if(!sv.active)continue;
      bool busy=false;for(int c=0;c<contactSpan;++c)if(contacts[c].active&&contacts[c].key==sv.key){busy=true;break;}
      sv.age+=chunk;
      if(!busy&&fastAbs(sv.re1)+fastAbs(sv.im1)+fastAbs(sv.re2)+fastAbs(sv.im2)<still){sv.active=false;continue;}
      sounding=true;
    }
    for(auto& fb:feltPool){
      if(!fb.active)continue;
      bool busy=false;for(int c=0;c<contactSpan;++c)if(contacts[c].active&&contacts[c].key==fb.key){busy=true;break;}
      fb.age+=chunk;
      const double fSum=fastAbs(fb.bpLo.z1)+fastAbs(fb.bpLo.z2)+fastAbs(fb.bpHi.z1)+fastAbs(fb.bpHi.z2);
      if(!busy&&fb.env<still&&fSum<still){fb.active=false;continue;}
      sounding=true;
    }
    for(auto& ab:actionPool){
      if(!ab.active)continue;
      ab.age+=chunk;
      const double aSum=fastAbs(ab.thump1)+fastAbs(ab.thump2)+fastAbs(ab.woodBp.z1)+fastAbs(ab.woodBp.z2)
                       +fastAbs(ab.feltBp.z1)+fastAbs(ab.feltBp.z2);
      if(ab.fired&&ab.env<still&&aSum<still){ab.active=false;continue;}
      sounding=true;
    }
    bool mechRings=false;
    for(int k=0;k<modes;++k){
      if(fastAbsf(mechBoardRe[k])+fastAbsf(mechBoardIm[k])<still)
        mechBoardRe[k]=mechBoardIm[k]=0.f;
      else mechRings=true;
    }
    mechBoardActive=mechRings;
    for(int c=0;c<2*micCount;++c)
      if(fastAbsf(mechLpState[c])<still)mechLpState[c]=0.f;
    bool pureMechRings=false;
    for(int k=0;k<modes;++k){
      if(fastAbsf(pureMechBoardRe[k])+fastAbsf(pureMechBoardIm[k])<still)
        pureMechBoardRe[k]=pureMechBoardIm[k]=0.f;
      else pureMechRings=true;
    }
    pureMechBoardActive=pureMechRings;
    for(int c=0;c<2;++c)
      if(fastAbsf(pureMechLpState[c])<still)pureMechLpState[c]=0.f;
    if(airTail>0||(mechBusEnabled&&(pureMechAirTail>0||pureMechBoardActive))||pendingReleaseCount>0)sounding=true;
    if(outMoving){float furthest=0;
      for(int out=0;out<outs;++out){
        for(int part=0;part<2;++part)for(int k=0;k<modes;++k){
          float& now=outNow[out][part][k];const float step=(outGoal[out][part][k]-now)*slew;now+=step;furthest=std::max(furthest,fastAbsf(step));}
        for(int p=ribbed::kTreblePoints;p<points;++p){
          float& lp=lfPointNow[out][p];const float lStep=(lfPointGoal[out][p]-lp)*slew;lp+=lStep;furthest=std::max(furthest,fastAbsf(lStep));
        }
      }
      for(int m=0;m<micCount;++m){const float step=(levelGoal[m]-levelNow[m])*slew;levelNow[m]+=step;furthest=std::max(furthest,fastAbsf(step));}
      if(furthest<1e-9f)snapMix();}
    for(double& x:travel)if(fastAbs(x)<still)x=0;
    for(double& x:crossTravel)if(fastAbs(x)<still)x=0;
    for(double& x:duplexTravel)if(fastAbs(x)<still)x=0;
    if(fastAbs(railRe)+fastAbs(railIm)<still)railRe=railIm=0;else sounding=true;
    for(float& x:caseLow){if(fastAbsf(x)<still)x=0;sounding=sounding||x!=0;}
    for(float& x:casePulse)sounding=sounding||x!=0;
    for(double& x:bridgeBack)if(fastAbs(x)<still)x=0;
    for(float& x:sympTiltState)if(fastAbsf(x)<still)x=0;
    // The open strings hold the engine up while one of them answers above
    // the floor under which a damped string is let go, and no longer. To
    // 3.6.0 any answer at all did, down to the last bit a float holds, so a
    // held pedal kept every open string running for some 200 s after the
    // last sound, 120 of them with no string above that floor.
    if(sympHaloTail>0){bool answers=false;for(int i=0;i<keyCount;++i)answers=answers||bankAwake[i];sounding=sounding||answers;}
    {
      // Smooth step-wise MIDI pedal changes over ~20 ms before differentiating so continuous
      // brush amplitude scales with true physical pedal speed and stays block-size invariant.
      const float nextSmooth=pedalSmooth+pedalSmoothAlpha*(pedal-pedalSmooth);
      const float pVel=(nextSmooth-pedalSmooth)*static_cast<float>(sampleRate/chunk);
      pedalSmooth=nextSmooth;
      if(fastAbsf(pedal-pedalSmooth)<1e-5f)pedalSmooth=pedal;
      const bool wooshActive=pedalSmooth>.06f&&pedalSmooth<.66f&&(controls.mechanics>0.f||mechBusEnabled)&&controls.sympathetic>0.f;
      const bool mainWooshActive=pedalSmooth>.06f&&pedalSmooth<.66f&&controls.mechanics>0.f&&controls.sympathetic>0.f;
      wooshTarget=wooshActive&&fastAbsf(pVel)>.25f?std::min(1.f,fastAbsf(pVel)/6.f):0.f;
      mainWooshTarget=mainWooshActive&&fastAbsf(pVel)>.25f?std::min(1.f,fastAbsf(pVel)/6.f):0.f;
      if((wooshActive||mainWooshActive)&&pVel<-.25f){
        double sum2=0.;
        for(int i=0;i<table->design.undamped;++i)if(voices[i].active){
          const double r=liveStringRms(voices[i]);
          sum2+=r*r;
        }
        const float chord=clampf(static_cast<float>(math::Sqrt(sum2)/35.),0.f,1.f);
        if(wooshActive){wooshChord=chord;wooshTarget=std::min(1.5f,wooshTarget*(1.f+.75f*wooshChord));}
        else wooshChord=0.f;
        if(mainWooshActive){mainWooshChord=chord;mainWooshTarget=std::min(1.5f,mainWooshTarget*(1.f+.75f*mainWooshChord));}
        else mainWooshChord=0.f;
      }else{wooshChord=0.f;mainWooshChord=0.f;}
      if(fastAbsf(wooshEnv)<still)wooshEnv=0.f;
      if(fastAbs(wooshLo.z1)<still)wooshLo.z1=0.;
      if(fastAbs(wooshLo.z2)<still)wooshLo.z2=0.;
      if(fastAbs(wooshHi.z1)<still)wooshHi.z1=0.;
      if(fastAbs(wooshHi.z2)<still)wooshHi.z2=0.;
      if(fastAbsf(mainWooshEnv)<still)mainWooshEnv=0.f;
      if(fastAbs(mainWooshBp.z1)<still)mainWooshBp.z1=0.;
      if(fastAbs(mainWooshBp.z2)<still)mainWooshBp.z2=0.;
      aimHarp(false);
      if(harpActive){
        harpIn.z1=math::FlushTiny(harpIn.z1,static_cast<double>(harpStill));
        harpIn.z2=math::FlushTiny(harpIn.z2,static_cast<double>(harpStill));
        harpLpState[0]=math::FlushTiny(harpLpState[0]);
        harpLpState[1]=math::FlushTiny(harpLpState[1]);
        // A mix on its way to nothing stops there, not among the denormals.
        if(harpSympMix<1e-6f&&controls.sympathetic*(1.f-harpDamper())<=0.f)harpSympMix=0.f;
        // Counted here, in whole chunks, so that the host's blocks do not
        // decide when the cloud sleeps. Every line is longer than a chunk, so
        // a value beyond anything a bridge gives is cleared before it is read.
        harpQuiet=harpWild?harpRingSize+1:harpHeard?0:harpQuiet+chunk;
        harpHeard=harpWild=false;
        // Asleep once nothing above harpStill has entered a line for longer
        // than the longest line holds: no sample still in a ring can be heard.
        if(harpQuiet>harpRingSize){
          math::MemSet(harpRing,0,sizeof(harpRing));harpScatter.Reset();harpLpState[0]=harpLpState[1]=Float4::Splat(0.f);
          harpIn.Clear();harpSympMix=0.f;harpQuiet=0;harpActive=false;
        }
      }
      sounding=sounding||harpActive||wooshEnv>0.f||wooshTarget>0.f||mainWooshEnv>0.f||mainWooshTarget>0.f||fastAbsf(pedal-pedalSmooth)>1e-5f;
    }
    radiation[mainReceiver].flushTiny(modes,still,0,micCount);
    for(int m=0;m<micCount;++m)if(radiation[m].computed[m])radiation[m].flushTiny(modes,still,m,m+1);
    for(int i=0;i<HallC::kModulatedLines;++i){
      const std::size_t is=static_cast<std::size_t>(i);
      const double r2=roomDesign.lfoRe[is]*roomDesign.lfoRe[is]+roomDesign.lfoIm[is]*roomDesign.lfoIm[is];
      if(r2>0.){const double inv=.5*(3.-r2);roomDesign.lfoRe[is]*=inv;roomDesign.lfoIm[is]*=inv;}
      else{const double ph=2*pi*i*invPhi2;roomDesign.lfoRe[is]=math::Cos(ph);roomDesign.lfoIm[is]=math::Sin(ph);}
    }
    if(++bankFlushPhase>=5){
      bankFlushPhase=0;
      for(int r=0;r<bankRowCount;++r){
        const Float4 thr=openFlushMin[r];
        openStates[r].re=flushBelow(openStates[r].re,thr);
        openStates[r].im=flushBelow(openStates[r].im,thr);
      }
    }
    quietChunks=sounding||loud>1e-9f?0:quietChunks+1;loud=0;
    // Two seconds of nothing: everything left is put to rest.
    if(fadeState!=FadeState::fadeOut&&quietChunks*chunk>2*sampleRate){
      clearRadiation();
      zeroAllBankState();
      for(double& x:travel)x=0;
      for(double& x:crossTravel)x=0;
      for(double& x:duplexTravel)x=0;
      railRe=railIm=0;
      for(double& x:bridgeBack)x=0;
      for(int i=0;i<keyCount;++i){bankAwake[i]=false;bankEnergy[i]=0;}
      sympHaloTail=0;math::MemSet(sympTiltState,0,sizeof(sympTiltState));math::MemSet(sympApBuf,0,sizeof(sympApBuf));
      math::MemSet(airRing,0,sizeof(airRing));math::MemSet(roomAirRing,0,sizeof(roomAirRing));math::MemSet(pureMechAirRing,0,sizeof(pureMechAirRing));
      airAt=0;airTail=0;pureMechAirTail=0;airActive=false;pureMechAirActive=false;
      extDc.Reset();
      mainWooshEnv=mainWooshTarget=mainWooshChord=0.f;mainWooshBp.z1=mainWooshBp.z2=0.;
      math::MemSet(harpRing,0,sizeof(harpRing));harpScatter.Reset();harpAt=0;harpActive=false;harpQuiet=0;harpHeard=harpWild=false;harpLpState[0]=harpLpState[1]=Float4::Splat(0.f);
      harpIn.Clear();
      std::fill_n(returns,keyCount,KeyReturn{});
      rest();}
  }
  // `mics` as Piano::process has it, already at this chunk's first sample.
  bool renderChunk(float* left,float* right,float* const* mics,float* const* mechOut,const float* const* extIn,int frames) noexcept {
    auto& mixRadiation=radiation[mainReceiver];
    bool mixHeard[micCount],stemHeard[micCount];
    int activeStems[micCount],stemCount=0;
    for(int m=0;m<micCount;++m){
      mixHeard[m]=levelNow[m]!=0||levelGoal[m]!=0;
      // Once a stem has been heard, keep its early reflections and circuit
      // warm until silence. Reconnecting it resumes the ongoing room after
      // the output look-ahead has filled. A first connection starts from
      // the sounding strings with an empty receiver history.
      auto& stem=radiation[m];
      stemHeard[m]=stem.computed[m]||(mics&&(mics[2*m]||mics[2*m+1]));
      if(stemHeard[m])activeStems[stemCount++]=m;
      if(mixRadiation.computed[m]&&!mixHeard[m]){
        for(auto& c:mixRadiation.circuit[m])c.Clear();
        std::fill_n(mixRadiation.roomBondState[m],3,0.f);
        std::fill_n(mixRadiation.roomTopState[m],2,0.f);
        for(int ch=0;ch<2;++ch){
          const int out=2*m+ch;
          mixRadiation.earlyShelfIn[out]=0;mixRadiation.earlyShelfState[out]=0;
          std::fill_n(mixRadiation.earlyDiffBuf[out],earlyDiffSize,0.f);
          mixRadiation.lfHp[out]={};
          mixRadiation.lfLp[out]={};
        }
      }
      mixRadiation.computed[m]=mixHeard[m];stem.computed[m]=stemHeard[m];
    }
    // `bridged` is `struck` with each key at its pull at the default mix: what
    // moves the bridge under the open strings (mixMics, standardVoicing).
    alignas(32) float stemStruck[micCount][points][chunk],struck[points][chunk],bridged[points][chunk],answered[points][chunk],each[chunk];
    alignas(32) float answeredHf[points][chunk];
    math::MemSet(struck,0,sizeof(struck));math::MemSet(bridged,0,sizeof(bridged));math::MemSet(answered,0,sizeof(answered));
    bool contactRemains[keyCount]{};
    CatchChange catchChanges[keyCount];
    for(int i=0;i<contactSpan;++i){
      auto& c=contacts[i];
      c.attackDriven=c.attackLeft&&c.active;
      if(c.attackDriven)std::fill_n(&c.attackForce[0][0],4*chunk,0.f);
      if(c.active){runContact(c,frames,catchChanges[c.key]);if(c.active)contactRemains[c.key]=true;}
    }
    while(contactSpan>0&&!contacts[contactSpan-1].active&&!contacts[contactSpan-1].attackLeft)--contactSpan;
    for(int p=0;p<points;++p){struck[p][0]=bridged[p][0]=knocks[p];knocks[p]=0;}
    // Unplugging Resonator In is a transition to silence. Drain the
    // input high-pass now, so reconnecting a silent cable cannot replay
    // the previous source's DC offset through the soundboard.
    const bool connected=extIn&&(extIn[0]||extIn[1]);
    if(connected||extDc.z1[0]!=0.||extDc.z1[1]!=0.){
      const float zero[chunk]{};
      const float* inL=connected?(extIn[0]?extIn[0]:extIn[1]):zero;
      const float* inR=connected?(extIn[1]?extIn[1]:extIn[0]):zero;
      float cleanL[chunk],cleanR[chunk],sanL[chunk],sanR[chunk],yL[chunk],yR[chunk];
      bool extAny=false;
      const Float4 loF=Float4::Splat(-16.f),hiF=Float4::Splat(16.f),zeroF=Float4::Splat(0.f);
      const math::UInt4 infMask=math::UInt4::Splat(0x7f800000u);
      int s=0;
      for(;s+4<=frames;s+=4){
        const Float4 vl=Float4::Load(inL+s),vr=Float4::Load(inR+s);
        const math::Int4 finL=(math::BitsOf(vl)&infMask)<infMask;
        const math::Int4 finR=(math::BitsOf(vr)&infMask)<infMask;
        math::Select(finL,math::Min(math::Max(vl,loF),hiF),zeroF).Store(sanL+s);
        math::Select(finR,math::Min(math::Max(vr,loF),hiF),zeroF).Store(sanR+s);
      }
      for(;s<frames;++s){
        sanL[s]=math::IsFinite(inL[s])?static_cast<float>(clamp(static_cast<double>(inL[s]),-16.,16.)):0.f;
        sanR[s]=math::IsFinite(inR[s])?static_cast<float>(clamp(static_cast<double>(inR[s]),-16.,16.)):0.f;
      }
      const Double2 vInv15=Double2::Splat(1./1.5);
      for(int i=0;i<frames;++i){
        const Double2 in=Double2::Of(static_cast<double>(sanL[i]),static_cast<double>(sanR[i]));
        const Double2 u=extDc.ProcessNoFlush(in)*vInv15;
        extDc.Flush(1e-18);
        yL[i]=static_cast<float>(u[0]);yR[i]=static_cast<float>(u[1]);
      }
      s=0;
      const Float4 scaleF=Float4::Splat(1.5f);
      math::Int4 anyMask=math::Int4::Splat(0);
      for(;s+4<=frames;s+=4){
        const Float4 l=scaleF*math::Tanh(Float4::Load(yL+s));
        const Float4 r=scaleF*math::Tanh(Float4::Load(yR+s));
        l.Store(cleanL+s);r.Store(cleanR+s);
        anyMask=anyMask|(l!=zeroF)|(r!=zeroF);
      }
      if(math::AnyTrue(anyMask))extAny=true;
      for(;s<frames;++s){
        const Double2 sat=Double2::Splat(1.5)*math::Tanh(Double2::Of(static_cast<double>(yL[s]),static_cast<double>(yR[s])));
        cleanL[s]=static_cast<float>(sat[0]);
        cleanR[s]=static_cast<float>(sat[1]);
        extAny=extAny||cleanL[s]!=0.f||cleanR[s]!=0.f;
      }
      if(extAny){
        const float extLid=table->design.upright?1.f:static_cast<float>(mix(.38,1.,math::Pow(clamp(controls.lid,0.,1.),.7)));
        const float brScale=extBridgeGain*extLid,bdScale=extBoardGain*extLid;
        for(int p=0;p<points;++p){
          const float u=static_cast<float>(p)/(points-1);
          const float wL=(1.f-.65f*u)/1.35f,wR=(.35f+.65f*u)/1.35f;
          for(int s=0;s<frames;++s){
            const float sp=wL*cleanL[s]+wR*cleanR[s];
            bridged[p][s]+=brScale*sp;
            struck[p][s]+=bdScale*sp;
          }
        }
      }
    }
    bool stemDiverged[micCount]{};
    for(int j=0;j<stemCount;++j){const int m=activeStems[j];
      stemDiverged[m]=!sameBoard[m]||!mixHeard[m];
      if(stemDiverged[m])math::MemCopy(stemStruck[m],struck,sizeof(struck));
    }
    double blowAt[points][chunk],trebleWoodIn[chunk],capoWoodIn[chunk];
    // What reaches the board's edge at each of its places, and last at all
    // of them alike: the blows' lean on the capo bar (rim) and the mechanics
    // (mechRim, projected through the shared 2-channel mechBoard).
    alignas(32) float rim[points+1][chunk],mechRim[points+1][chunk],leans[points][chunk],agraffeLeans[points][chunk];
    bool rimmed=false,mechRimmed=false,leaned=false,ended=false;
    const auto placeOf=[](int key,int& place,float& share){const double at=key/(keyCount-1.)*(points-1);
      place=std::min(points-2,static_cast<int>(at));share=static_cast<float>(at-place);};
    for(int i=0;i<keyCount;++i){Voice& v=voices[i];
      if(!v.active)continue;
      OwnMotion& own=ownMotion[i];
      if(v.forcing){const float near=static_cast<float>(1-table->keys[i].strike);
        if(!leaned){math::MemSet(blowAt,0,sizeof(blowAt));math::MemSet(trebleWoodIn,0,sizeof(trebleWoodIn));math::MemSet(capoWoodIn,0,sizeof(capoWoodIn));math::MemSet(leans,0,sizeof(leans));math::MemSet(agraffeLeans,0,sizeof(agraffeLeans));leaned=true;}
        int place;float share;placeOf(i,place,share);
        const double capoW=cosineRamp((i-capoFrom+3)/6.),agraffeW=1-capoW;
        const double capoTaper=mix(1.,.82,cosineRamp((i-77.)/10.));
        const double woodKeyW=cosineRamp((i-54.)/12.);
        // The capo bar's knock belongs to the last keys, and its share is
        // set on the Salamander's C8: with .37 what its first 20 ms hold
        // from 180 to 1200 Hz against the fundamental's stands +1.5, -3.0
        // and -0.4 dB off the recording's at layers 4, 8 and 12 and 4 dB
        // over at the sixteenth (the A7's +1.6, -1.6, -0.3 and +4.2: the
        // recorded knock grows less with the blow than this one). Through
        // 3.5.2 the law was .18 rising from E6 to C7 plus .25 rising from
        // F#7 to C8. The lower ramp had no recording behind it: by the same
        // measure 3.5.2's A6 to A7 held up to 10 dB more than the
        // Salamander's at layers 4 to 12 (C7 8 to 10, A7 6 to 8) and stand
        // -8 to +3 dB off without it (F#7 5 to 8 under, the others within
        // 3), on the blow's own wood and frame. The .25 was set on the
        // stiff board. On the panel board (ribHertz) C8's fundamental falls
        // inside those 20 ms and pulls on the bridge by as much more as the
        // panel takes it faster (panelGain), so the share is set again by
        // the same measure: .215 stood 1.1, 6.1 and 4.0 dB under at layers
        // 4, 8 and 12 and .30 0.4 over, 4.3 and 1.9 under. 3.1.0's 1.00
        // stood 6 to 13 dB over on C8 and 18 to 26 on A7, and single notes
        // from A7 up reached the output's ceiling at velocity 127 where
        // every other key peaks 3 dB and more under it.
        const double capoWoodKeyW=.37*cosineRamp((i-83.)/4.);
        const double sv=clamp(static_cast<double>(v.strikeVel),0.,1.);
        const double woodVelW=.04+.10*sv+1.06*sv*sv;
        const double capoWoodVelW=.18+.67*sv*sv;
        const double capoBodyScale=clamp(math::Pow(table->design.boardY/1.55,1.6),.35,1.);
        const double woodBase=knockArm*capoW*woodKeyW*woodVelW;
        const double capoWoodBase=knockArm*capoW*capoWoodKeyW*capoWoodVelW*capoBodyScale;
        // The wood answers the blow, not the strings: a key's voicing pull
        // evens what its strings give the microphones and leaves the knock
        // alone, as KeyraLevels measures it (a key's sound less the blow's).
        // Through 3.1.0 the pull scaled the wood too, so a key whose strings
        // lie in a microphone's null had its knock raised with them: the
        // concert grand's A7 through the close pair held 18 to 26 dB more
        // knock against its fundamental than the Salamander's.
        const double woodArm=woodBase,capoWoodArm=capoWoodBase;
        const bool addWoodBody=!table->design.upright&&(woodBase>0.||capoWoodBase>0.);
        const float capoArm=static_cast<float>(knockArm*capoW*capoTaper),agraffeArm=static_cast<float>(clamp((i-4)/24.,.25,1.)*.13*knockArm*agraffeW);
        for(int s=0;s<frames;++s){const float lean=near*v.force[3][s];
          const double s64=share,lean64=lean;
          blowAt[place][s]+=(1.-s64)*lean64;blowAt[place+1][s]+=s64*lean64;
          if(addWoodBody){
            trebleWoodIn[s]+=woodArm*lean64;
            capoWoodIn[s]+=capoWoodArm*lean64;
          }
          own.nearEnd[s]=static_cast<float>(own.moveNear(runBiquad(own.frame,frameGive*lean)));
          leans[place][s]+=capoArm*(1-share)*lean;leans[place+1][s]+=capoArm*share*lean;
          agraffeLeans[place][s]+=agraffeArm*(1-share)*lean;agraffeLeans[place+1][s]+=agraffeArm*share*lean;}
        frameRings=ended=true;}
      else if(own.frame.z1!=0||own.frame.z2!=0){
        ended=true;
        for(int s=0;s<frames;++s)own.nearEnd[s]=static_cast<float>(own.moveNear(runBiquad(own.frame,0)));
      }else{own.near=0;std::fill_n(own.nearEnd,frames,0.f);}
      if(v.pluckMuteLeft>0){
        const float mg1=v.pluckMuteGain;
        float f1[4][chunk]{};
        for(int s=0;s<frames;++s){
          if(v.pluckMuteLeft>0){
            for(int plane=0;plane<6;++plane){
              const int len=planeLength(v,plane),o=planeStart[plane];
              for(int k=0;k<len;++k){v.re[o+k]*=mg1;v.im[o+k]*=mg1;}
            }
            --v.pluckMuteLeft;
          }
          if(v.forcing){
            for(int j=0;j<4;++j)f1[j][0]=v.force[j][s];
            playUnison<true>(v,v,f1,each+s,1);
          }else{
            playUnison<false>(v,v,nullptr,each+s,1);
          }
        }
      }else if(v.forcing)playUnison<true>(v,v,v.force,each,frames);
      else playUnison<false>(v,v,nullptr,each,frames);
      if(v.boltActive){
        float env=v.boltEnv,x1=v.boltX1,x2=v.boltX2,y1=v.boltY1,y2=v.boltY2;
        const float att=v.boltAtt,rel=v.boltRel,thresh=v.boltThresh;
        const float b0=v.boltB0,a1=v.boltA1,a2=v.boltA2,gain=v.boltGain;
        const float invThresh=thresh>1e-6f?1.f/thresh:0.f;
        for(int s=0;s<frames;++s){
          const float mag=fastAbsf(each[s]);
          env+=(mag>env?att:rel)*(mag-env);
          const float excess=env>thresh?std::min(2.f,(env-thresh)*invThresh):0.f;
          const float x0=excess*mag;
          const float y0=b0*(x0-x2)-a1*y1-a2*y2;
          x2=x1;x1=x0;y2=y1;y1=y0;
          const float raw=gain*y0;
          const float limit=env;
          if(limit>1e-12f)each[s]+=raw/(1.f+fastAbsf(raw)/limit);
        }
        v.boltEnv=env;v.boltX1=x1;v.boltX2=x2;v.boltY1=y1;v.boltY2=y2;
      }
      // Inertia-controlled odd-order rational harmonic bloom (G1-G5 on grands):
      // 35 ms / 180 ms envelope of the <450 Hz drive gates an odd rational
      // saturation xb*((1+u^2)/(1+u^2/1.65)-1) so ff sustains bloom warmly above
      // 650 Hz while pp stays transparent, mf stays within ~0.2 dB, and DC is unchanged.
      if(!table->design.upright&&i>=10&&i<=58){
        const float w=static_cast<float>(clamp((i-9)/6.,0.,1.)*clamp((59-i)/8.,0.,1.));
        const double lpG=bloomLpG,bG=bloomBandG,hpG=bloomHpG;
        const float att=bloomAtt,attA=bloomAttA,rel=bloomRel,relA=bloomRelA;
        const float invDrive=1.f/45.f,invEnv=1.f/28.f,gain=.08f*w;
        double lpS=v.bloomLp,xbS=v.bloomBandLp,hpS=v.bloomHpState;
        float env=v.bloomEnv;
        float envBuf[chunk],xbBuf[chunk];
        for(int s=0;s<frames;++s){
          const double x=static_cast<double>(each[s]);
          const float lp=static_cast<float>(filters::OnePole::StepLow(x,lpG,lpS));
          const float mag=fastAbsf(lp);
          const bool rise=mag>env;
          env=(rise?attA:relA)*env+(rise?att:rel)*mag;
          const float xb=static_cast<float>(filters::OnePole::StepLow(x,bG,xbS));
          envBuf[s]=env;xbBuf[s]=xb;
        }
        int s=0;
        if(frames>=4){
          const Float4 invEnv4=Float4::Splat(invEnv),invDrive4=Float4::Splat(invDrive);
          const Float4 one4=Float4::Splat(1.f),c65=Float4::Splat(.65f),c165=Float4::Splat(1.65f),gain4=Float4::Splat(gain);
          for(;s+4<=frames;s+=4){
            const Float4 e=Float4::Load(envBuf+s)*invEnv4,e2=e*e,gate=e2/(one4+e2);
            const Float4 xb=Float4::Load(xbBuf+s),u=xb*invDrive4,u2=u*u,nl=(c65*u2)/(c165+u2);
            (gain4*gate*xb*nl).Store(envBuf+s);
          }
        }
        for(;s<frames;++s){
          const float e=envBuf[s]*invEnv,e2=e*e,gate=e2/(1.f+e2);
          const float xb=xbBuf[s],u=xb*invDrive,u2=u*u,nl=.65f*u2/(1.65f+u2);
          envBuf[s]=gain*gate*xb*nl;
        }
        for(int t=0;t<frames;++t){
          const double hp=filters::OnePole::StepHigh(static_cast<double>(envBuf[t]),hpG,hpS);
          each[t]+=static_cast<float>(hp);
        }
        v.bloomLp=lpS;v.bloomEnv=env;v.bloomBandLp=xbS;v.bloomHpState=hpS;
      }
      if(chunkMagBitsExceed(each,frames,maxVoiceForceBits)){
        std::fill_n(each,frames,0.f);
        retireVoice(i);
        continue;
      }
      const float hfMix=v.pointMixHf;
      const float pulled=pull[i]<0?voicing[i]*(1+v.softness*softVoicing[i]):pull[i],b=hfMix*pulled,a=pulled-b;
      for(int j=0;j<stemCount;++j){
        const int mic=activeStems[j];
        const float fixed=pull[i]<0?stemVoicing[mic][i]*(1+v.softness*stemSoftVoicing[mic][i]):pull[i];
        if(!stemDiverged[mic]&&fixed==pulled)continue;
        if(!stemDiverged[mic]){
          math::MemCopy(stemStruck[mic],struck,sizeof(struck));
          stemDiverged[mic]=true;
        }
        const float high=hfMix*fixed,low=fixed-high;
        auto& force=stemStruck[mic];
        for(int s=0;s<frames;++s){force[v.point][s]+=low*each[s];force[v.point+1][s]+=high*each[s];}
      }
      for(int s=0;s<frames;++s){struck[v.point][s]+=a*each[s];struck[v.point+1][s]+=b*each[s];}
      const float standing=pull[i]<0?standardVoicing[i]:pullOpen[i]<0?pull[i]:pullOpen[i],bs=v.pointMix*standing,as=standing-bs;
      const double give=bridgeGive(v.pointMix);
      const double crossed=crossGive(v.point,v.pointMix),plate=give-crossed*crossOut,lows=crossed*crossIn;
      const double invSr=1./sampleRate,standScale=standing*invSr;
      for(int s=0;s<frames;++s){
        const float first=as*each[s],second=bs*each[s];
        bridged[v.point][s]+=first;bridged[v.point+1][s]+=second;
        const double push=standScale*each[s],before=own.travel,lowBefore=own.crossTravel;
        own.travel=before*travelLeak+push;own.crossTravel=lowBefore*crossLeak+push;
        own.bridge[s]=static_cast<float>(plate*(own.travel-before)+lows*(own.crossTravel-lowBefore));
      }
      if(v.forcing){math::MemSet(v.force,0,sizeof(v.force));v.forcing=contactRemains[i];}
    }
    // The calibration measures the first 20 ms and the body separately.
    // Their pulls meet smoothly over the first 40 ms. Project only this
    // hammer's contribution into the pickup correction. The older strings,
    // bridge feedback, frame and case keep the pressures they already had.
    for(int i=0;i<contactSpan;++i){auto& c=contacts[i];
      if(c.attackLeft==0)continue;
      const Voice& v=voices[c.key];
      const bool measured=pull[c.key]>=0;
      if(!v.active||(measured&&pullAttackChange[c.key]==0)){c.attackLeft=0;continue;}
      const int count=std::min(frames,c.attackLeft);
      if(c.attackDriven)playUnison<true>(v,c.attack,c.attackForce,each,count);
      else playUnison<false>(v,c.attack,nullptr,each,count);
      const int span=arrivalFrames(c.key,measured);
      for(int s=0;s<count;++s){
        const float left=static_cast<float>(c.attackLeft-s)/span;
        each[s]*=left*left*(3-2*left);
      }
      c.attackLeft-=count;
      const float hfMix=v.pointMixHf;
      const auto add=[&](float (&force)[points][chunk],float change){
        if(change==0)return;
        const float high=hfMix*change,low=change-high;
        for(int s=0;s<count;++s){force[v.point][s]+=low*each[s];force[v.point+1][s]+=high*each[s];}
      };
      // The softest blows have their own measured mix correction.
      const float weight=hasAttack[c.key]?1.f:1.f-v.softness;
      const float mixChange=measured?pullAttackChange[c.key]:voicing[c.key]*(1+v.softness*softVoicing[c.key])*mixAttackChange[c.key]*weight;
      for(int j=0;j<stemCount;++j){const int mic=activeStems[j];
        const float stemChange=measured?pullAttackChange[c.key]:stemVoicing[mic][c.key]*(1+v.softness*stemSoftVoicing[mic][c.key])*attackVoicing[mic][c.key].change;
        if(!stemDiverged[mic]&&stemChange==mixChange)continue;
        if(!stemDiverged[mic]){
          math::MemCopy(stemStruck[mic],struck,sizeof(struck));
          stemDiverged[mic]=true;
        }
        add(stemStruck[mic],stemChange);
      }
      add(struck,mixChange);
    }
    if(frameRings){math::MemSet(rim,0,sizeof(rim));rimmed=true;
      if(!leaned){math::MemSet(trebleWoodIn,0,sizeof(trebleWoodIn));math::MemSet(capoWoodIn,0,sizeof(capoWoodIn));math::MemSet(leans,0,sizeof(leans));math::MemSet(agraffeLeans,0,sizeof(agraffeLeans));}
      const float aLp=static_cast<float>(agraffePole),aDrive=1.f-aLp;
      for(int p=0;p<points;++p){
        float alp=agraffeLp[p];
        double leanBuf[chunk],rkBuf[chunk];
        for(int s=0;s<frames;++s)leanBuf[s]=leans[p][s];
        frameKnock[p].ProcessBlock(leanBuf,rkBuf,static_cast<std::size_t>(frames));
        for(int s=0;s<frames;++s){
          alp=alp*aLp+agraffeLeans[p][s]*aDrive;
          rim[p][s]=static_cast<float>(rkBuf[s])+alp;
        }
        agraffeLp[p]=alp;
      }
      if(!table->design.upright){
        // Coherent 65-320 Hz grand treble capo-to-soundboard wood impulse into p=2
        // plus 280-900 Hz top-octave woody case/bridge body into p=0..1, the same
        // for the mix and for each direct stem.
        constexpr float trebleWoodGain=36.0f,capoWoodGain=350.0f;
        trebleWood.ProcessBlock(trebleWoodIn,trebleWoodIn,static_cast<std::size_t>(frames));
        capoWood.ProcessBlock(capoWoodIn,capoWoodIn,static_cast<std::size_t>(frames));
        float mainWf[chunk],mainCwf[chunk];
        for(int s=0;s<frames;++s){
          mainWf[s]=trebleWoodGain*static_cast<float>(trebleWoodIn[s]);
          mainCwf[s]=capoWoodGain*static_cast<float>(capoWoodIn[s]);
        }
        for(int j=0;j<stemCount;++j){
          const int mic=activeStems[j];
          if(stemDiverged[mic])
            for(int s=0;s<frames;++s){
              stemStruck[mic][2][s]+=mainWf[s];
              stemStruck[mic][0][s]+=.55f*mainCwf[s];
              stemStruck[mic][1][s]+=.45f*mainCwf[s];
            }
        }
        for(int s=0;s<frames;++s){
          struck[2][s]+=mainWf[s];
          struck[0][s]+=.55f*mainCwf[s];
          struck[1][s]+=.45f*mainCwf[s];
        }
      }}
    else{for(auto& place:frameKnock)place.Clear();trebleWood.Clear();capoWood.Clear();}
    // What the case gives the room of the knock.
    alignas(32) float cased[chunk]{};
    if(rimmed)for(int p=0;p<points;++p)for(int s=0;s<frames;++s)cased[s]+=caseSound*rim[p][s];
    // 16-slot hammer-shank flexural modes and deterministic felt-on-wire impact noise bursts.
    alignas(32) float airEmit[points][chunk],roomAirEmit[points][chunk];
    alignas(32) float pureMechRim[points+1][chunk],pureAirEmit[points][chunk];
    bool airEmitted=false,pureMechRimmed=false,pureAirEmitted=false;
    const auto ensureAir=[&]() noexcept {if(!airEmitted){math::MemSet(airEmit,0,sizeof(airEmit));math::MemSet(roomAirEmit,0,sizeof(roomAirEmit));airEmitted=true;}};
    const auto ensurePureRim=[&]() noexcept {if(!pureMechRimmed){math::MemSet(pureMechRim,0,sizeof(pureMechRim));pureMechRimmed=true;}};
    const auto ensurePureAir=[&]() noexcept {if(!pureAirEmitted){math::MemSet(pureAirEmit,0,sizeof(pureAirEmit));pureAirEmitted=true;}};
    int lastAirEmit=-1,lastPureAirEmit=-1;
    const float mAct=controls.mechanics,mStr=cachedStrikeMechanicsGain;
    const float refAct=maximumMechanicsGain;
    constexpr float refStr=3.0f; // strikeMechanicsGain(maximumMechanicsGain)
    const bool needPure=mechBusEnabled;
    for(ShankVoice& sv:shankPool){
      if(!sv.active)continue;
      const float a=1.f-sv.share,b=sv.share;
      for(int s=0;s<frames;++s){
        const float drv=sv.pending[s];sv.pending[s]=0;
        const double nr1=sv.tr1*sv.re1-sv.ti1*sv.im1+sv.in1*drv;sv.im1=sv.ti1*sv.re1+sv.tr1*sv.im1;sv.re1=nr1;
        const double nr2=sv.tr2*sv.re2-sv.ti2*sv.im2+sv.in2*drv;sv.im2=sv.ti2*sv.re2+sv.tr2*sv.im2;sv.re2=nr2;
        const float y=static_cast<float>(sv.out1*sv.im1+sv.out2*sv.im2);
        if(y==0.f)continue;
        if(mStr>0.f){
          if(!mechRimmed){math::MemSet(mechRim,0,sizeof(mechRim));mechRimmed=true;}
          ensureAir();
          const float rY=mStr*sv.rimScale*y,aY=mStr*sv.airScale*y;
          mechRim[sv.place][s]+=a*rY;mechRim[sv.place+1][s]+=b*rY;cased[s]+=caseSound*rY;
          airEmit[sv.place][s]+=a*aY;airEmit[sv.place+1][s]+=b*aY;
          roomAirEmit[sv.place][s]+=a*aY;roomAirEmit[sv.place+1][s]+=b*aY;
          lastAirEmit=std::max(lastAirEmit,s);
        }
        if(needPure){
          ensurePureRim();ensurePureAir();
          const float rP=refStr*sv.rimScale*y,aP=refStr*sv.airScale*y;
          pureMechRim[sv.place][s]+=a*rP;pureMechRim[sv.place+1][s]+=b*rP;
          pureAirEmit[sv.place][s]+=a*aP;pureAirEmit[sv.place+1][s]+=b*aP;
          lastPureAirEmit=std::max(lastPureAirEmit,s);
        }
      }
    }
    for(FeltBurst& fb:feltPool){
      if(!fb.active)continue;
      const float a=1.f-fb.share,b=fb.share;
      for(int s=0;s<frames;++s){
        const float drv=fb.drive[s];fb.drive[s]=0;
        if(drv>0.f)fb.env=std::max(fb.env*fb.envDecay,drv);else fb.env*=fb.envDecay;
        if(fb.env!=0.f||fastAbs(fb.bpLo.z1)+fastAbs(fb.bpLo.z2)+fastAbs(fb.bpHi.z1)+fastAbs(fb.bpHi.z2)!=0.){
          const double w=fb.rng.Bipolar()*fb.env;
          const float y=static_cast<float>(fb.loGain*runBiquad(fb.bpLo,w)+fb.hiGain*runBiquad(fb.bpHi,w));
          if(y!=0.f){
            const float rMain=(mStr*fb.rimScale+fb.pluckRimScale)*y;
            const float aMain=(mStr*fb.airScale+fb.pluckAirScale)*y;
            if(rMain!=0.f||aMain!=0.f){
              if(!mechRimmed){math::MemSet(mechRim,0,sizeof(mechRim));mechRimmed=true;}
              ensureAir();
              mechRim[fb.place][s]+=a*rMain;mechRim[fb.place+1][s]+=b*rMain;cased[s]+=caseSound*rMain;
              airEmit[fb.place][s]+=a*aMain;airEmit[fb.place+1][s]+=b*aMain;
              roomAirEmit[fb.place][s]+=a*aMain;roomAirEmit[fb.place+1][s]+=b*aMain;
              lastAirEmit=std::max(lastAirEmit,s);
            }
            if(needPure&&(fb.rimScale!=0.f||fb.airScale!=0.f)){
              ensurePureRim();ensurePureAir();
              const float rP=refStr*fb.rimScale*y,aP=refStr*fb.airScale*y;
              pureMechRim[fb.place][s]+=a*rP;pureMechRim[fb.place+1][s]+=b*rP;
              pureAirEmit[fb.place][s]+=a*aP;pureAirEmit[fb.place+1][s]+=b*aP;
              lastPureAirEmit=std::max(lastPureAirEmit,s);
            }
          }
        }
      }
    }
    for(ActionBurst& ab:actionPool){
      if(!ab.active)continue;
      if(ab.delay>=frames){ab.delay-=frames;continue;}
      const int s0=ab.delay;
      ab.delay=0;
      const float a=1.f-ab.share,b=ab.share;
      const float local=1.f-ab.wholeShare,whole=ab.wholeShare;
      const BiquadCoeffsTwo bpC(ab.woodBp,ab.feltBp);
      BiquadStateTwo bpS=BiquadStateTwo::pack(ab.woodBp,ab.feltBp);
      for(int s=s0;s<frames;++s){
        double imp=0;
        if(!ab.fired){ab.fired=true;ab.env=1.f;imp=ab.rimImpulse;ab.rimImpulse=0;}
        else ab.env*=ab.envDecay;
        ab.thump1+=ab.thumpPole*(imp-ab.thump1);
        ab.thump2+=ab.thumpPole*(ab.thump1-ab.thump2);
        const float thump=static_cast<float>(ab.thump2);
        float airY=0;
        if(ab.env>0.f||fastAbs(bpS.z1[0])+fastAbs(bpS.z2[0])+fastAbs(bpS.z1[1])+fastAbs(bpS.z2[1])>0.){
          const double w=ab.rng.Bipolar()*ab.env;
          const Double2 y=runBiquadTwo(bpC,bpS,Double2::Splat(w));
          airY=ab.airScale*static_cast<float>(ab.woodGain*y[0]+ab.feltGain*y[1]);
        }
        if(thump!=0.f){
          if(mAct>0.f){
            if(!mechRimmed){math::MemSet(mechRim,0,sizeof(mechRim));mechRimmed=true;}
            ensureAir();
            const float th=mAct*thump;
            mechRim[points][s]+=whole*th;
            mechRim[ab.place][s]+=local*a*th;
            mechRim[ab.place+1][s]+=local*b*th;
            // Mechanical ActionBurst thumps (like catchAt below) couple into the
            // room only via the soundboard rim and attenuated roomAir, without
            // bypassing the board via cased[s] into roomTank.
            const float rimAir=4.e-4f*th,roomRimAir=actionRoomAirScale*rimAir;
            airEmit[ab.place][s]+=a*rimAir;airEmit[ab.place+1][s]+=b*rimAir;
            roomAirEmit[ab.place][s]+=a*roomRimAir;roomAirEmit[ab.place+1][s]+=b*roomRimAir;
            lastAirEmit=std::max(lastAirEmit,s);
          }
          if(needPure){
            ensurePureRim();ensurePureAir();
            const float thP=refAct*thump;
            pureMechRim[points][s]+=whole*thP;
            pureMechRim[ab.place][s]+=local*a*thP;
            pureMechRim[ab.place+1][s]+=local*b*thP;
            const float rimAirP=4.e-4f*thP;
            pureAirEmit[ab.place][s]+=a*rimAirP;pureAirEmit[ab.place+1][s]+=b*rimAirP;
            lastPureAirEmit=std::max(lastPureAirEmit,s);
          }
        }
        if(airY!=0.f){
          if(mAct>0.f){
            ensureAir();
            const float ay=mAct*airY,roomAirY=actionRoomAirScale*ay;
            airEmit[ab.place][s]+=a*ay;airEmit[ab.place+1][s]+=b*ay;
            roomAirEmit[ab.place][s]+=a*roomAirY;roomAirEmit[ab.place+1][s]+=b*roomAirY;
            lastAirEmit=std::max(lastAirEmit,s);
          }
          if(needPure){
            ensurePureAir();
            const float ayP=refAct*airY;
            pureAirEmit[ab.place][s]+=a*ayP;pureAirEmit[ab.place+1][s]+=b*ayP;
            lastPureAirEmit=std::max(lastPureAirEmit,s);
          }
        }
      }
      bpS.unpack(ab.woodBp,ab.feltBp);
    }
    if(wooshEnv>0.f||wooshTarget>0.f||fastAbs(wooshLo.z1)+fastAbs(wooshLo.z2)+fastAbs(wooshHi.z1)+fastAbs(wooshHi.z2)>0.){
      for(int s=0;s<frames;++s){
        wooshEnv+=(wooshTarget>wooshEnv?wooshAttack:wooshRelease)*(wooshTarget-wooshEnv);
        const double n=wooshRng.Bipolar()*wooshEnv;
        const float y=wooshGain*static_cast<float>(.75*runBiquad(wooshLo,n)+(.45+.35*wooshChord)*runBiquad(wooshHi,n));
        if(y!=0.f){
          if(mAct>0.f){
            ensureAir();
            const float spread=.1f*mAct*y,roomSpread=actionRoomAirScale*spread;
            for(int p=2;p<=11;++p){airEmit[p][s]+=spread;roomAirEmit[p][s]+=roomSpread;}
            lastAirEmit=std::max(lastAirEmit,s);
          }
          if(needPure){
            ensurePureAir();
            const float spreadP=.1f*refAct*y;
            for(int p=2;p<=11;++p)pureAirEmit[p][s]+=spreadP;
            lastPureAirEmit=std::max(lastPureAirEmit,s);
          }
        }
      }
    }
    if(mainWooshEnv>0.f||mainWooshTarget>0.f||fastAbs(mainWooshBp.z1)+fastAbs(mainWooshBp.z2)>0.){
      const float swishScale=mainSwishGain*controls.mechanics*controls.sympathetic;
      for(int s=0;s<frames;++s){
        mainWooshEnv+=(mainWooshTarget>mainWooshEnv?wooshAttack:wooshRelease)*(mainWooshTarget-mainWooshEnv);
        const double n=mainWooshRng.Bipolar()*mainWooshEnv;
        const float y=swishScale*(1.f+.5f*mainWooshChord)*static_cast<float>(runBiquad(mainWooshBp,n));
        if(y!=0.f){
          for(int p=2;p<=11;++p)bridged[p][s]+=(p&1)?y:-y;
        }
      }
    }
    // Action keybed, damper return, and sustain-pedal case/lyre impulses.
    {
      bool hasCase=false;
      for(int p=0;p<=points;++p)if(casePulse[p]!=0||caseLow[p]!=0){hasCase=true;break;}
      if(hasCase){
        if(!rimmed){math::MemSet(rim,0,sizeof(rim));rimmed=true;}
        const float lp=caseLowPole,drive=1-lp;
        for(int p=0;p<=points;++p){
          float low=caseLow[p],pulse=casePulse[p];casePulse[p]=0;
          if(low==0&&pulse==0)continue;
          for(int s=0;s<frames;++s){
            low=low*lp+(s==0?pulse:0.f)*drive;
            rim[p][s]+=low;
            cased[s]+=.35f*caseSound*low;
          }
          caseLow[p]=low;
        }
      }
    }
    // The hammers the action catches in this chunk, and what the case hands
    // on of them.
    if(catches>0){
      for(int i=0;i<keyCount;++i){double* state=catchAt[i];
        int lands=frames;
        const auto& change=catchChanges[i];
        const float pushAtLanding=catchPush[i];
        if(change.last>=0){
          // Keep an old catch only if it already landed before the first
          // departure here. A fresh catch is always beyond this span
          // (>= 10 ms * exp(-.2 * 2*sqrt(3)) at >= 8 kHz, chunk = 32).
          if(catchIn[i]>=0&&catchIn[i]<change.first)lands=catchIn[i];
          catchIn[i]=change.delay-(frames-change.last);
          catchPush[i]=change.push;
        }else if(catchIn[i]>=frames)catchIn[i]-=frames;
        else if(catchIn[i]>=0){lands=catchIn[i];catchIn[i]=-1;}
        if(lands==frames&&state[0]==0&&state[1]==0&&state[2]==0&&state[3]==0)continue;
        const double pole=casePole;int place;float share;placeOf(i,place,share);
        const float trebleCatch=static_cast<float>(mix(1.,.62,clamp((i-48.)/36.,0.,1.)));
        const float whole=trebleCatch*static_cast<float>(keybedShare*table->design.caseArm),own=static_cast<float>(table->design.caseArm)-whole;
        const float b=share*own,a=own-b;
        if(mStr>0.f&&!mechRimmed){math::MemSet(mechRim,0,sizeof(mechRim));mechRimmed=true;}
        if(needPure)ensurePureRim();
        for(int s=0;s<frames;++s){
          state[0]+=pole*((s==lands?pushAtLanding:0)-state[0]);
          state[1]+=pole*(state[0]-state[1]);
          state[2]+=pole*(state[1]-state[2]);
          state[3]+=pole*(state[2]-state[3]);
          const float push=static_cast<float>(state[3]);
          if(mStr>0.f){
            const float pm=mStr*push;
            mechRim[points][s]+=whole*pm;mechRim[place][s]+=a*pm;mechRim[place+1][s]+=b*pm;
          }
          if(needPure){
            const float pp=refStr*push;
            pureMechRim[points][s]+=whole*pp;pureMechRim[place][s]+=a*pp;pureMechRim[place+1][s]+=b*pp;
          }
        }
      }
    }
    // The string ends' travel on the frame under the blow (Hetenyi spatial kernel).
    // As a step from the sample before, taken before it is rounded.
    alignas(32) float pushedAt[points][chunk];
    if(frameRings){
      static_assert(points%2==0,"frameTravel pairs points");
      const BiquadCoeffsTwo ftC(frameTravel[0],frameTravel[1]);
      if(leaned){
        for(int p=0;p<points;p+=2){
          const float* row0=table->frameKernel[p],*row1=table->frameKernel[p+1];
          BiquadStateTwo st=BiquadStateTwo::pack(frameTravel[p],frameTravel[p+1]);
          Double2 at=Double2::Of(frameAt[p],frameAt[p+1]);
          for(int s=0;s<frames;++s){
            double m0=0,m1=0;
            for(int q=0;q<points;++q){const double b=blowAt[q][s];m0+=row0[q]*b;m1+=row1[q]*b;}
            const Double2 to=runBiquadTwo(ftC,st,Double2::Of(frameGive*m0,frameGive*m1));
            const Double2 step=to-at;at=to;
            pushedAt[p][s]=static_cast<float>(step[0]);
            pushedAt[p+1][s]=static_cast<float>(step[1]);
          }
          st.unpack(frameTravel[p],frameTravel[p+1]);
          frameAt[p]=at[0];frameAt[p+1]=at[1];
        }
      }else{
        for(int p=0;p<points;p+=2){
          BiquadStateTwo st=BiquadStateTwo::pack(frameTravel[p],frameTravel[p+1]);
          Double2 at=Double2::Of(frameAt[p],frameAt[p+1]);
          const Double2 zero=Double2::Splat(0.);
          for(int s=0;s<frames;++s){
            const Double2 to=runBiquadTwo(ftC,st,zero);
            const Double2 step=to-at;at=to;
            pushedAt[p][s]=static_cast<float>(step[0]);
            pushedAt[p+1][s]=static_cast<float>(step[1]);
          }
          st.unpack(frameTravel[p],frameTravel[p+1]);
          frameAt[p]=at[0];frameAt[p+1]=at[1];
        }
      }
    }else{
      for(int p=0;p<points;++p){frameTravel[p].z1=frameTravel[p].z2=0;frameAt[p]=0;}
      if(ended)math::MemSet(pushedAt,0,sizeof(pushedAt));
    }
    // The bridge's steps under what was struck and what the open
    // strings pulled a sample ago, driving every open string. Key by key
    // within each sample, so that the strings answer each other within one.
    static_assert(bankSlots==12&&bankPartials==10&&bankUpperSlots==16,"bank SIMD slot counts");
    static_assert(openRowsMost<=65535&&bankSlots+bankUpperSlots<=255&&keyCount<=255&&points<=255,"compact ActiveGroup bounds");
    // Only a blow's push on the frame reaches a string's near end.
    const bool ends=frameRings||ended;
    struct OpenKey {
      int key,point;
      float aHf,bHf;
    } openKeys[keyCount];
    constexpr std::uint8_t flagDuplexRows=1,flagAllDuplex=2,flagAnySpeak=4,flagAnyOwn=8,flagFullOpen=16;
    struct ActiveGroup {
      std::uint16_t row;
      std::uint8_t speakRows,lanes,activeMask,openMask,duplexMask,flags;
      std::uint8_t keyPos[4],point[4];
      float a[4],b[4];
    };
    static_assert(sizeof(ActiveGroup)==48,"ActiveGroup fits within one 64-byte cache line");
    struct ActiveGroupEnds {
      std::uint8_t framePlace[4];
      float frameMix[4],frameOwn[4];
    };
    static constexpr float zeroChunk[chunk]{};
    ActiveGroup activeGroups[openGroups];
    const OwnMotion* activeOwn[openGroups][4]{};
    const float* activeOwnBridge[openGroups][4]{};
    const float* activeOwnNear[openGroups][4]{};
    ActiveGroupEnds activeEnds[openGroups]{};
    int openCount=0,activeGroupCount=0;
    for(int gIdx=0;gIdx<bankGroupCount;++gIdx){
      const BankGroup& g=bankGroups[gIdx];
      ActiveGroup ag{static_cast<std::uint16_t>(g.row),static_cast<std::uint8_t>(g.speakRows),static_cast<std::uint8_t>(g.lanes),
                     0,0,0,static_cast<std::uint8_t>((g.hasDuplex&&g.duplexRows?flagDuplexRows:0)|(g.allDuplex?flagAllDuplex:0)),
                     {},{},{},{}};
      const OwnMotion* ownRow[4]{};
      ActiveGroupEnds endRow{};
      int dirtyMask=0;
      for(int lane=0;lane<g.lanes;++lane){
        const int i=g.laneKey[lane];
        const int o=i*bankSlots,uo=i*bankUpperSlots;
        const bool open=bankDamper[i]<1,keyHasDuplex=bankHasDuplex[i],keyHasUpper=bankUpperActive[i];
        const bool hasDuplex=keyHasDuplex&&(bankIn[o+bankPartials]!=0||bankIn[o+bankPartials+1]!=0);
        if(!open&&!hasDuplex&&!bankAwake[i])continue;
        if(bankDamper[i]!=bankApplied[i]){const float d=bankDamper[i];
          float dCore=0.f,dSpan=0.f;damperEngageTerms(d,dCore,dSpan);
          const Float4 vCore=Float4::Splat(dCore),vSpan=Float4::Splat(dSpan);
          for(int k=0;k<8;k+=4){
            const Float4 op=Float4::Load(bankOpen+o+k),dm=Float4::Load(bankDamped+o+k);
            const Float4 gp=math::MulAdd(op,dm-op,math::MulAdd(vCore,vSpan,Float4::Load(bankNap+o+k)));
            (Float4::Load(bankCos+o+k)*gp).Store(bankTurnRe+o+k);
            (Float4::Load(bankSin+o+k)*gp).Store(bankTurnIm+o+k);
          }
          if(!keyHasDuplex){
            const Float4 op=Float4::Load(bankOpen+o+8),dm=Float4::Load(bankDamped+o+8);
            const Float4 gp=math::MulAdd(op,dm-op,math::MulAdd(vCore,vSpan,Float4::Load(bankNap+o+8)));
            (Float4::Load(bankCos+o+8)*gp).Store(bankTurnRe+o+8);
            (Float4::Load(bankSin+o+8)*gp).Store(bankTurnIm+o+8);
          }else{
            for(int k=8;k<bankPartials;++k){
              const float gp=bankOpen[o+k]+(bankDamped[o+k]-bankOpen[o+k])*(dCore+dSpan*bankNap[o+k]);
              bankTurnRe[o+k]=bankCos[o+k]*gp;bankTurnIm[o+k]=bankSin[o+k]*gp;
            }
            for(int k=bankPartials;k<bankSlots;++k){
              const float gp=bankOpen[o+k];
              bankTurnRe[o+k]=bankCos[o+k]*gp;bankTurnIm[o+k]=bankSin[o+k]*gp;
            }
          }
          const auto lag2=[](const float* tr,const float* ti,float* lr,float* li) noexcept {
            const Double2 r=Double2::Of(static_cast<double>(tr[0]),static_cast<double>(tr[1]));
            const Double2 y=Double2::Of(static_cast<double>(ti[0]),static_cast<double>(ti[1]));
            const Double2 off=Double2::Splat(1.)-r;
            const Double2 rawSize=math::MulAdd(off*off,y,y);
            const Double2 size=Double2::Of(std::max(1e-30,rawSize[0]),std::max(1e-30,rawSize[1]));
            const Double2 outRe=math::MulSub(r*off,y,y)/size;
            const Double2 outIm=y/size;
            lr[0]=static_cast<float>(outRe[0]);lr[1]=static_cast<float>(outRe[1]);
            li[0]=static_cast<float>(outIm[0]);li[1]=static_cast<float>(outIm[1]);
          };
          const int lagSlots=keyHasDuplex?bankPartials:bankSlots;
          for(int k=0;k<lagSlots;k+=2)lag2(bankTurnRe+o+k,bankTurnIm+o+k,bankLagRe+o+k,bankLagIm+o+k);
          if(keyHasUpper){
            for(int u=0;u<bankUpperSlots;u+=4){
              const Float4 op=Float4::Load(bankUpOpen+uo+u),dm=Float4::Load(bankUpDamped+uo+u);
              const Float4 gp=math::MulAdd(op,dm-op,math::MulAdd(vCore,vSpan,Float4::Load(bankUpNap+uo+u)));
              (Float4::Load(bankUpCos+uo+u)*gp).Store(bankUpTurnRe+uo+u);
              (Float4::Load(bankUpSin+uo+u)*gp).Store(bankUpTurnIm+uo+u);
            }
            for(int u=0;u<bankUpperSlots;u+=2)lag2(bankUpTurnRe+uo+u,bankUpTurnIm+uo+u,bankUpLagRe+uo+u,bankUpLagIm+uo+u);
          }
          bankApplied[i]=d;dirtyMask|=(1<<lane);}
        const float b=bankMix[i],bHf=bankMixHf[i];
        const OwnMotion* ownP=voices[i].active?&ownMotion[i]:nullptr;
        const int pt=bankPoint[i];
        const float a=1-b;
        ag.activeMask|=(1<<lane);
        if(open)ag.openMask|=(1<<lane);
        if(keyHasDuplex)ag.duplexMask|=(1<<lane);
        ag.keyPos[lane]=static_cast<std::uint8_t>(openCount);
        ag.point[lane]=static_cast<std::uint8_t>(pt);
        ownRow[lane]=ownP;
        if(ownP)ag.flags|=flagAnyOwn;
        ag.a[lane]=a;ag.b[lane]=b;
        if(ends){
          endRow.framePlace[lane]=static_cast<std::uint8_t>(table->bankFramePlace[i]);
          endRow.frameMix[lane]=table->bankFrameMix[i];
          endRow.frameOwn[lane]=table->frameSelf[i];
        }
        if(open||bankSpeakNonZero[i]){
          ag.flags|=flagAnySpeak;
          if(open)bankSpeakNonZero[i]=true;
        }
        openKeys[openCount++]={i,pt,1-bHf,bHf};
      }
      if(dirtyMask==0xF)syncBankGroupCoeffs(g);
      else if(dirtyMask)for(int lane=0;lane<g.lanes;++lane)if(dirtyMask&(1<<lane))syncBankKeyCoeffs(g.laneKey[lane]);
      if(ag.activeMask){
        if(ag.activeMask==0xF&&ag.openMask==0xF)ag.flags|=flagFullOpen;
        activeGroups[activeGroupCount]=ag;
        for(int lane=0;lane<4;++lane){
          activeOwn[activeGroupCount][lane]=ownRow[lane];
          activeOwnBridge[activeGroupCount][lane]=ownRow[lane]?ownRow[lane]->bridge:zeroChunk;
          if(ends)activeOwnNear[activeGroupCount][lane]=ownRow[lane]?ownRow[lane]->nearEnd:zeroChunk;
        }
        if(ends)activeEnds[activeGroupCount]=endRow;
        ++activeGroupCount;
      }
    }
    if(railRe!=0||railIm!=0){
      for(int s=0;s<frames;++s){
        const double nextRe=railTurnRe*railRe-railTurnIm*railIm;
        const double nextIm=railTurnIm*railRe+railTurnRe*railIm;
        railRe=nextRe;railIm=nextIm;
        const float push=static_cast<float>(nextIm);
        bridged[11][s]+=.55f*push;bridged[12][s]+=push;bridged[13][s]+=push;bridged[14][s]+=.45f*push;
      }
    }
    alignas(32) float heard[keyCount][chunk];
    const auto runBankSamples=[&](auto endsTag){
      constexpr bool hasEnds=decltype(endsTag)::value;
      const double invSr=1./sampleRate,tLeak=travelLeak,cLeak=crossLeak,dLeak=duplexLeak,mob=mobility,cIn=crossIn,cOut=crossOut;
      for(int s=0;s<frames;++s){
        alignas(16) float moved[points],duplexMoved[points];
        Float4 sums[points/4];
        {float low[points];
        for(int p=0;p<points;++p){
          const double push=(bridged[p][s]+bridgeBack[p])*invSr,before=travel[p],lowBefore=crossTravel[p];
          const double nextT=before*tLeak+push,nextC=lowBefore*cLeak+push,nextD=duplexTravel[p]*dLeak+push;
          travel[p]=nextT;crossTravel[p]=nextC;duplexTravel[p]=nextD;
          const double stepT=nextT-before;
          moved[p]=static_cast<float>(mob*stepT);
          duplexMoved[p]=static_cast<float>(mob*nextD);
          low[p]=static_cast<float>(cIn*(nextC-lowBefore)-cOut*stepT);
        }
        for(int j=0;j<points/4;++j)sums[j]=Float4::Load(moved+4*j);
        for(int q=0;q<points;++q){const Float4 by=Float4::Splat(low[q]);
#if defined(__clang__)
#pragma unroll
#endif
          for(int j=0;j<points/4;++j)sums[j]=math::MulAdd(sums[j],Float4::Load(cross[q]+4*j),by);}
        for(int j=0;j<points/4;++j)sums[j].Store(moved+4*j);}
        const double more=2*controls.sympathetic-answering;
        answering=fastAbs(more)<1e-4?2*controls.sympathetic:answering+more*answerStep;
        const float answers=static_cast<float>(answering);
        alignas(16) float returned[points]{};
        for(int n=0;n<activeGroupCount;++n){const ActiveGroup& ag=activeGroups[n];
          // A key's drive, and for its last two modes the bridge's whole
          // travel when they are its duplex, beyond both the hammer and the
          // damper.
          const std::uint8_t flags=ag.flags;
          const bool fullOpen=(flags&flagFullOpen)!=0;
          const bool duplexRows=(flags&flagDuplexRows)!=0;
          const bool allDuplex=(flags&flagAllDuplex)!=0;
          const bool anySpeak=(flags&flagAnySpeak)!=0;
          Float4 moving{},last{},pushing{};
          if(fullOpen){
            const Float4 ans4=Float4::Splat(answers);
            const Float4 a=Float4::Load(ag.a),b=Float4::Load(ag.b);
            const Float4 m0=Float4::Of(moved[ag.point[0]],moved[ag.point[1]],moved[ag.point[2]],moved[ag.point[3]]);
            const Float4 m1=Float4::Of(moved[ag.point[0]+1],moved[ag.point[1]+1],moved[ag.point[2]+1],moved[ag.point[3]+1]);
            Float4 bridge=math::MulAdd(b*m1,a,m0);
            if(flags&flagAnyOwn){
              const float* const* ob=activeOwnBridge[n];
              bridge=bridge-Float4::Of(ob[0][s],ob[1][s],ob[2][s],ob[3][s]);
            }
            moving=ans4*bridge;
            if(duplexRows){
              const Float4 dm0=Float4::Of(duplexMoved[ag.point[0]],duplexMoved[ag.point[1]],duplexMoved[ag.point[2]],duplexMoved[ag.point[3]]);
              const Float4 dm1=Float4::Of(duplexMoved[ag.point[0]+1],duplexMoved[ag.point[1]+1],duplexMoved[ag.point[2]+1],duplexMoved[ag.point[3]+1]);
              const Float4 dm=math::MulAdd(b*dm1,a,dm0);
              if(allDuplex)last=dm;
              else{
                float lasts[4];
                for(int lane=0;lane<4;++lane)lasts[lane]=(ag.duplexMask&(1<<lane))?dm[lane]:moving[lane];
                last=Float4::Load(lasts);
              }
            }
            if constexpr(hasEnds){
              const ActiveGroupEnds& ae=activeEnds[n];
              const Float4 p0=Float4::Of(pushedAt[ae.framePlace[0]][s],pushedAt[ae.framePlace[1]][s],pushedAt[ae.framePlace[2]][s],pushedAt[ae.framePlace[3]][s]);
              const Float4 p1=Float4::Of(pushedAt[ae.framePlace[0]+1][s],pushedAt[ae.framePlace[1]+1][s],pushedAt[ae.framePlace[2]+1][s],pushedAt[ae.framePlace[3]+1][s]);
              Float4 pushed=math::MulAdd(p0,Float4::Load(ae.frameMix),p1-p0);
              if(flags&flagAnyOwn){
                const float* const* on=activeOwnNear[n];
                pushed=math::MulSub(pushed,Float4::Load(ae.frameOwn),Float4::Of(on[0][s],on[1][s],on[2][s],on[3][s]));
              }
              pushing=ans4*pushed;
            }
          }else{
            float xs[4]{},lasts[4]{},ys[4]{};
            const OwnMotion* const* ownRow=activeOwn[n];
            if constexpr(!hasEnds){
              if(anySpeak){
                for(int lane=0;lane<ag.lanes;++lane){
                  if(!(ag.activeMask&(1<<lane)))continue;
                  const int p=ag.point[lane];
                  const float bridge=ag.a[lane]*moved[p]+ag.b[lane]*moved[p+1];
                  const bool isOpen=(ag.openMask&(1<<lane))!=0;
                  const OwnMotion* ownP=ownRow[lane];
                  const float x=isOpen?answers*(bridge-(ownP?ownP->bridge[s]:0.f)):0.f;
                  xs[lane]=x;
                  if(duplexRows)lasts[lane]=(ag.duplexMask&(1<<lane))?(ag.a[lane]*duplexMoved[p]+ag.b[lane]*duplexMoved[p+1]):x;
                }
              }else if(duplexRows){
                for(int lane=0;lane<ag.lanes;++lane){
                  if(!(ag.activeMask&(1<<lane)))continue;
                  if(ag.duplexMask&(1<<lane)){
                    const int p=ag.point[lane];
                    lasts[lane]=ag.a[lane]*duplexMoved[p]+ag.b[lane]*duplexMoved[p+1];
                  }
                }
              }
            }else{
              const ActiveGroupEnds& ae=activeEnds[n];
              if(anySpeak){
                for(int lane=0;lane<ag.lanes;++lane){
                  if(!(ag.activeMask&(1<<lane)))continue;
                  const int p=ag.point[lane];
                  const float bridge=ag.a[lane]*moved[p]+ag.b[lane]*moved[p+1];
                  const bool isOpen=(ag.openMask&(1<<lane))!=0;
                  const OwnMotion* ownP=ownRow[lane];
                  const float x=isOpen?answers*(bridge-(ownP?ownP->bridge[s]:0.f)):0.f;
                  xs[lane]=x;
                  if(duplexRows)lasts[lane]=(ag.duplexMask&(1<<lane))?(ag.a[lane]*duplexMoved[p]+ag.b[lane]*duplexMoved[p+1]):x;
                  if(isOpen){
                    const int fp=ae.framePlace[lane];
                    const float pushed=pushedAt[fp][s]+ae.frameMix[lane]*(pushedAt[fp+1][s]-pushedAt[fp][s]);
                    ys[lane]=answers*(pushed-(ownP?ownP->nearEnd[s]*ae.frameOwn[lane]:0.f));
                  }
                }
              }else if(duplexRows){
                for(int lane=0;lane<ag.lanes;++lane){
                  if(!(ag.activeMask&(1<<lane)))continue;
                  if(ag.duplexMask&(1<<lane)){
                    const int p=ag.point[lane];
                    lasts[lane]=ag.a[lane]*duplexMoved[p]+ag.b[lane]*duplexMoved[p+1];
                  }
                }
              }
            }
            moving=Float4::Load(xs);
            last=Float4::Load(lasts);
            if constexpr(hasEnds)pushing=Float4::Load(ys);
          }
          OpenState* stRow=openStates+ag.row;
          const OpenCoeff* cfRow=openCoeffs+ag.row;
          const OpenRowEnd* endRow=openRowEnd+ag.row;
          Float4 sum[2]{Float4::Splat(0),Float4::Splat(0)},gives[2]{Float4::Splat(0),Float4::Splat(0)};
          const auto step=[&](int r,Float4 drive,int strand) noexcept {
            OpenState& m=stRow[r];
            const OpenCoeff& c=cfRow[r];
            Float4 re=math::MulSub(math::MulSub(c.turnRe*m.re,c.turnIm,m.im),c.lagInRe,drive);
            Float4 im=math::MulSub(math::MulAdd(c.turnIm*m.re,c.turnRe,m.im),c.lagInIm,drive);
            if constexpr(hasEnds){
              const OpenRowEnd& e=endRow[r];
              re=math::MulSub(re,e.re,pushing);im=math::MulSub(im,e.im,pushing);
            }
            m.re=re;m.im=im;
            sum[strand]+=im;gives[strand]=math::MulAdd(gives[strand],c.backRatio,im);};
          const auto stepCoast=[&](int r,int strand) noexcept {
            OpenState& m=stRow[r];
            const OpenCoeff& c=cfRow[r];
            const Float4 re=math::MulSub(c.turnRe*m.re,c.turnIm,m.im);
            const Float4 im=math::MulAdd(c.turnIm*m.re,c.turnRe,m.im);
            m.re=re;m.im=im;
            sum[strand]+=im;gives[strand]=math::MulAdd(gives[strand],c.backRatio,im);};
          const auto stepDuplex=[&](int r,int strand) noexcept {
            OpenState& m=stRow[r];
            const OpenCoeff& c=cfRow[r];
            const Float4 re=math::MulSub(math::MulSub(c.turnRe*m.re,c.turnIm,m.im),c.lagInRe,last);
            const Float4 im=math::MulAdd(c.turnIm*m.re,c.turnRe,m.im);
            m.re=re;m.im=im;
            sum[strand]+=im;};
          const int speakRows=ag.speakRows;
          if(anySpeak){
            int r=0;
            if(ag.openMask==0){
              for(;r+3<speakRows;r+=4){stepCoast(r,0);stepCoast(r+1,1);stepCoast(r+2,0);stepCoast(r+3,1);}
              if(r+1<speakRows){stepCoast(r,0);stepCoast(r+1,1);}
            }else{
              for(;r+3<speakRows;r+=4){step(r,moving,0);step(r+1,moving,1);step(r+2,moving,0);step(r+3,moving,1);}
              if(r+1<speakRows){step(r,moving,0);step(r+1,moving,1);}
            }
          }
          if(duplexRows){
            if(allDuplex){stepDuplex(bankPartials,0);stepDuplex(bankPartials+1,1);}
            else{step(bankPartials,last,0);step(bankPartials+1,last,1);}
          }
          const Float4 totalPull=sum[0]+sum[1];
          const bool emitGives=anySpeak||!allDuplex;
          if(ag.activeMask==0xF){
            heard[ag.keyPos[0]][s]=totalPull[0];heard[ag.keyPos[1]][s]=totalPull[1];
            heard[ag.keyPos[2]][s]=totalPull[2];heard[ag.keyPos[3]][s]=totalPull[3];
            if(emitGives){
              const Float4 totalGive=gives[0]+gives[1];
              for(int lane=0;lane<4;++lane){
                const int p=ag.point[lane];
                const float given=totalGive[lane];
                returned[p]+=ag.a[lane]*given;returned[p+1]+=ag.b[lane]*given;
              }
            }
          }else{
            const Float4 totalGive=emitGives?(gives[0]+gives[1]):Float4::Splat(0.f);
            for(int lane=0;lane<ag.lanes;++lane){
              if(!(ag.activeMask&(1<<lane)))continue;
              heard[ag.keyPos[lane]][s]=totalPull[lane];
              if(emitGives){
                const int p=ag.point[lane];
                const float given=totalGive[lane];
                returned[p]+=ag.a[lane]*given;returned[p+1]+=ag.b[lane]*given;
              }
            }
          }
        }
        static_assert(points==16,"SIMD returned watchdog assumes 16 points");
        if(!math::AnyMagBitsExceed(Float4::Load(returned),Float4::Load(returned+4),Float4::Load(returned+8),Float4::Load(returned+12),maxVoiceForceBits)){
          for(int p=0;p<points;++p)bridgeBack[p]=returned[p];
        }else{
          for(int p=0;p<points;++p){
            if(floatMagBits(returned[p])>maxVoiceForceBits){
              bridgeBack[p]=0;travel[p]=crossTravel[p]=duplexTravel[p]=0;
            }else bridgeBack[p]=returned[p];
          }
        }
      }
    };
    if(ends)runBankSamples(std::true_type{});else runBankSamples(std::false_type{});
    bool hasAnswered=false;
    for(int n=0;n<openCount;++n){const OpenKey& k=openKeys[n];
      const float* from=heard[n];const int p=k.point;
      if(frames==chunk){
        static_assert(chunk==32,"heard[n] fast path unrolls 32 samples");
        const Float4 f0=Float4::Load(from),f1=Float4::Load(from+4),f2=Float4::Load(from+8),f3=Float4::Load(from+12);
        const Float4 f4=Float4::Load(from+16),f5=Float4::Load(from+20),f6=Float4::Load(from+24),f7=Float4::Load(from+28);
        if(math::AnyMagBitsExceed(f0,f1,f2,f3,maxVoiceForceBits)||
           math::AnyMagBitsExceed(f4,f5,f6,f7,maxVoiceForceBits)){
          zeroBankKeyState(k.key,bankSlots,bankUpperActive[k.key]);
          bankAwake[k.key]=false;bankEnergy[k.key]=0;
          continue;
        }
        const Float4 aHf4=Float4::Splat(k.aHf),bHf4=Float4::Splat(k.bHf);
        float* ap0=answered[p];float* ap1=answered[p+1];
        const Float4 fs[8]{f0,f1,f2,f3,f4,f5,f6,f7};
        Double2 e=Double2::Splat(0.);
        for(int i=0;i<8;++i){
          const Float4 fi=fs[i];
          math::MulAdd(Float4::Load(ap0+4*i),aHf4,fi).Store(ap0+4*i);
          math::MulAdd(Float4::Load(ap1+4*i),bHf4,fi).Store(ap1+4*i);
          const Double2 p0=Double2::Of(static_cast<double>(fi[0]),static_cast<double>(fi[1]));
          const Double2 p1=Double2::Of(static_cast<double>(fi[2]),static_cast<double>(fi[3]));
          e=math::MulAdd(math::MulAdd(e,p0,p0),p1,p1);
        }
        const double energy=e[0]+e[1];
        if(energy>0.)hasAnswered=true;
        bankEnergy[k.key]+=energy;
      }else{
        if(chunkMagBitsExceed(from,frames,maxVoiceForceBits)){
          zeroBankKeyState(k.key,bankSlots,bankUpperActive[k.key]);
          bankAwake[k.key]=false;bankEnergy[k.key]=0;
          continue;
        }
        double energy=0.;
        for(int s=0;s<frames;++s){
          answered[p][s]+=k.aHf*from[s];answered[p+1][s]+=k.bHf*from[s];
          const double fs=static_cast<double>(from[s]);
          energy+=fs*fs;
        }
        if(energy>0.)hasAnswered=true;
        bankEnergy[k.key]+=energy;
      }
    }
    if(hasAnswered)sympHaloTail=sympHaloMaxTail;
    const bool runHalo=sympHaloTail>0;
    if(runHalo){
      static_assert(points%4==0,"sympHalo tilt processes 4 points in SIMD");
      const Float4 sympC=Float4::Splat(sympApCoeff);
      const Float4 c841=Float4::Splat(.841f),c309=Float4::Splat(.309f),tiltG4=Float4::Splat(sympTiltG);
      for(int pBase=0;pBase<points;pBase+=4){
        Float4 lp=Float4::Load(sympTiltState+pBase);
        float xBuf[4][chunk];
        int s=0;
        for(;s+4<=frames;s+=4){
          Float4 a0=Float4::Load(answered[pBase]+s),a1=Float4::Load(answered[pBase+1]+s),
               a2=Float4::Load(answered[pBase+2]+s),a3=Float4::Load(answered[pBase+3]+s);
          (c841*a0).Store(answeredHf[pBase]+s);
          (c841*a1).Store(answeredHf[pBase+1]+s);
          (c841*a2).Store(answeredHf[pBase+2]+s);
          (c841*a3).Store(answeredHf[pBase+3]+s);
          math::Transpose4x4(a0,a1,a2,a3);
          lp=math::MulAdd(lp,tiltG4,a0-lp);a0=math::MulAdd(c841*a0,c309,lp);
          lp=math::MulAdd(lp,tiltG4,a1-lp);a1=math::MulAdd(c841*a1,c309,lp);
          lp=math::MulAdd(lp,tiltG4,a2-lp);a2=math::MulAdd(c841*a2,c309,lp);
          lp=math::MulAdd(lp,tiltG4,a3-lp);a3=math::MulAdd(c841*a3,c309,lp);
          math::Transpose4x4(a0,a1,a2,a3);
          a0.Store(xBuf[0]+s);a1.Store(xBuf[1]+s);a2.Store(xBuf[2]+s);a3.Store(xBuf[3]+s);
        }
        for(;s<frames;++s){
          const Float4 a=Float4::Of(answered[pBase][s],answered[pBase+1][s],answered[pBase+2][s],answered[pBase+3][s]);
          const Float4 ah=c841*a;
          answeredHf[pBase][s]=ah[0];answeredHf[pBase+1][s]=ah[1];
          answeredHf[pBase+2][s]=ah[2];answeredHf[pBase+3][s]=ah[3];
          lp=math::MulAdd(lp,tiltG4,a-lp);
          const Float4 x=math::MulAdd(ah,c309,lp);
          xBuf[0][s]=x[0];xBuf[1][s]=x[1];xBuf[2][s]=x[2];xBuf[3][s]=x[3];
        }
        lp.Store(sympTiltState+pBase);
        for(int q=0;q<4;++q){
          const int p=pBase+q;
          for(int st=0;st<sympApStages;++st){
            float* buf=sympApBuf[p][st];
            const int delay=sympApDelay[p][st];
            if(delay>=frames){
              const int readAt=(sympApAt-delay)&sympApMask;
              const int wAt=sympApAt&sympApMask;
              if(delay<=sympApSize-frames&&readAt+frames<=sympApSize&&wAt+frames<=sympApSize){
                const float* src=buf+readAt;
                float* dst=buf+wAt;
                int si=0;
                for(;si+4<=frames;si+=4){
                  const Float4 x4=Float4::Load(xBuf[q]+si),d4=Float4::Load(src+si);
                  const Float4 wRaw=math::MulAdd(x4,sympC,d4);
                  math::FlushTiny(wRaw).Store(dst+si);
                  math::MulSub(d4,sympC,wRaw).Store(xBuf[q]+si);
                }
                for(;si<frames;++si){
                  const float d=src[si];
                  const float w=xBuf[q][si]+sympApCoeff*d;
                  dst[si]=fastAbsf(w)<1e-18f?0.f:w;
                  xBuf[q][si]=d-sympApCoeff*w;
                }
              }else{
                float dBuf[chunk],wBuf[chunk];
                const int rFirst=std::min(frames,sympApSize-readAt);
                std::copy_n(buf+readAt,rFirst,dBuf);
                if(rFirst<frames)std::copy_n(buf,frames-rFirst,dBuf+rFirst);
                int si=0;
                for(;si+4<=frames;si+=4){
                  const Float4 x4=Float4::Load(xBuf[q]+si),d4=Float4::Load(dBuf+si);
                  const Float4 wRaw=math::MulAdd(x4,sympC,d4);
                  math::FlushTiny(wRaw).Store(wBuf+si);
                  math::MulSub(d4,sympC,wRaw).Store(xBuf[q]+si);
                }
                for(;si<frames;++si){
                  const float d=dBuf[si];
                  const float w=xBuf[q][si]+sympApCoeff*d;
                  wBuf[si]=fastAbsf(w)<1e-18f?0.f:w;
                  xBuf[q][si]=d-sympApCoeff*w;
                }
                const int wFirst=std::min(frames,sympApSize-wAt);
                std::copy_n(wBuf,wFirst,buf+wAt);
                if(wFirst<frames)std::copy_n(wBuf+wFirst,frames-wFirst,buf);
              }
            }else{
              for(int si=0;si<frames;++si){
                const int idx=(sympApAt+si)&sympApMask;
                const float d=buf[(idx-delay)&sympApMask];
                const float w=xBuf[q][si]+sympApCoeff*d;
                buf[idx]=fastAbsf(w)<1e-18f?0.f:w;
                xBuf[q][si]=d-sympApCoeff*w;
              }
            }
          }
          std::copy_n(xBuf[q],frames,answered[p]);
        }
      }
      sympApAt=(sympApAt+frames)&sympApMask;
      sympHaloTail=std::max(0,sympHaloTail-frames);
      if(sympHaloTail==0){
        math::MemSet(sympTiltState,0,sizeof(sympTiltState));
        math::MemSet(sympApBuf,0,sizeof(sympApBuf));
      }
    }
    if(controls.sympathetic>0.f||harpActive){
      const float harpOpen=1.f-harpDamper();
      int harpStart=harpActive?0:frames;
      if(!harpActive&&harpOpen>0.f){
        for(int p=0;p<points;++p)
          for(int s=0;s<harpStart;++s)if(bridged[p][s]!=0.f){harpStart=s;break;}
      }
      if(harpStart<frames){
        if(!harpActive){harpActive=true;harpQuiet=0;}
        const float sympTgt=controls.sympathetic*harpOpen;
        Float4 wrote=Float4::Splat(0.f);
        const Float4 slew4=Float4::Splat(harpGainSlew);
        Float4 gNow0=harpGainNow[0],gNow1=harpGainNow[1],lpS0=harpLpState[0],lpS1=harpLpState[1];
        float sMix=harpSympMix;
        const Float4 gTgt0=harpGainTarget[0],gTgt1=harpGainTarget[1];
        const int d0=harpDelay[0],d1=harpDelay[1],d2=harpDelay[2],d3=harpDelay[3];
        const int d4=harpDelay[4],d5=harpDelay[5],d6=harpDelay[6],d7=harpDelay[7];
        double harpInBuf[chunk];
        for(int s=harpStart;s<frames;++s){
          double sumB=0.;
          for(int p=0;p<points;++p)sumB+=static_cast<double>(bridged[p][s]);
          harpInBuf[s-harpStart]=sumB;
        }
        harpIn.ProcessBlock(harpInBuf,harpInBuf,static_cast<std::size_t>(frames-harpStart));
        for(int s=harpStart;s<frames;++s){
          sMix+=harpGainSlew*(sympTgt-sMix);
          const float inH=harpDrive*sMix*static_cast<float>(harpInBuf[s-harpStart]);
          gNow0=math::MulAdd(gNow0,slew4,gTgt0-gNow0);
          gNow1=math::MulAdd(gNow1,slew4,gTgt1-gNow1);
          const int pos=harpAt+s,wIdx=pos&harpRingMask;
          const Float4 del0=Float4::Of(
            harpRing[0][(pos+harpRingSize-d0)&harpRingMask],harpRing[1][(pos+harpRingSize-d1)&harpRingMask],
            harpRing[2][(pos+harpRingSize-d2)&harpRingMask],harpRing[3][(pos+harpRingSize-d3)&harpRingMask]);
          const Float4 del1=Float4::Of(
            harpRing[4][(pos+harpRingSize-d4)&harpRingMask],harpRing[5][(pos+harpRingSize-d5)&harpRingMask],
            harpRing[6][(pos+harpRingSize-d6)&harpRingMask],harpRing[7][(pos+harpRingSize-d7)&harpRingMask]);
          // Store low + C*x so the next output is A*x + B*low_old +
          // B*C*x_old. At 48 kHz C vanishes, keeping the original rounding.
          const Float4 low0=math::MulAdd(harpLoopLpA[0]*del0,harpLoopLpB[0],lpS0);
          const Float4 low1=math::MulAdd(harpLoopLpA[1]*del1,harpLoopLpB[1],lpS1);
          lpS0=math::MulAdd(low0,harpLoopLpC[0],del0);
          lpS1=math::MulAdd(low1,harpLoopLpC[1],del1);
          const Float4 damped0=low0*gNow0,damped1=low1*gNow1;
          float scatterVec[harpLines];
          damped0.Store(scatterVec);
          damped1.Store(scatterVec+4);
          harpScatter.Process(scatterVec,scatterVec);
          const Float4 h0=Float4::Load(scatterVec),h1=Float4::Load(scatterVec+4);
          const Float4 in8=Float4::Splat(.35355339f*inH);
          const Float4 wr0=math::FlushTiny(h0+in8);
          const Float4 wr1=math::FlushTiny(h1+in8);
          for(int k=0;k<4;++k){harpRing[k][wIdx]=wr0[k];harpRing[k+4][wIdx]=wr1[k];}
          wrote=math::Max(wrote,math::Max(math::Abs(wr0),math::Abs(wr1)));
          const Float4 harpOutGain=Float4::Splat(.70710678f);
          const Float4 out0=damped0*harpOutGain,out1=damped1*harpOutGain;
          answered[1][s]+=out0[0];answered[3][s]+=out0[1];answered[5][s]+=out0[2];answered[7][s]+=out0[3];
          answered[9][s]+=out1[0];answered[11][s]+=out1[1];answered[13][s]+=out1[2];answered[15][s]+=out1[3];
          if(runHalo){
            answeredHf[1][s]+=out0[0];answeredHf[3][s]+=out0[1];answeredHf[5][s]+=out0[2];answeredHf[7][s]+=out0[3];
            answeredHf[9][s]+=out1[0];answeredHf[11][s]+=out1[1];answeredHf[13][s]+=out1[2];answeredHf[15][s]+=out1[3];
          }
        }
        harpGainNow[0]=gNow0;harpGainNow[1]=gNow1;
        harpLpState[0]=lpS0;harpLpState[1]=lpS1;
        harpSympMix=sMix;
        const float wroteMax=std::max(std::max(wrote[0],wrote[1]),std::max(wrote[2],wrote[3]));
        // boundary() puts the cloud to sleep, and to rest at once if a line
        // took in an infinity or more than any bridge gives it (FlushTiny
        // has already written a NaN as nothing).
        if(!(wroteMax<1e12f))harpWild=true;
        else if(wroteMax>harpStill)harpHeard=true;
      }
    }
    // Zero the whole ring, not just the delay line's length: its last
    // chunk's samples would otherwise wait there and sound when it wakes.
    const bool runAir=(lastAirEmit>=0)||(airTail>0);
    airActive=runAir;
    if(runAir){
      if(lastAirEmit>=0){
        for(int p=0;p<points;++p){
          std::copy_n(airEmit[p],frames,airRow(p)+airAt);
          syncRingShadow(airRow(p),airAt,frames,airSpan);
          std::copy_n(roomAirEmit[p],frames,roomAirRow(p)+airAt);
          syncRingShadow(roomAirRow(p),airAt,frames,airSpan);
        }
        airTail=std::max(0,airSpan-(frames-1-lastAirEmit));
      }else{
        for(int p=0;p<points;++p){
          std::fill_n(airRow(p)+airAt,frames,0.f);
          syncRingShadow(airRow(p),airAt,frames,airSpan);
          std::fill_n(roomAirRow(p)+airAt,frames,0.f);
          syncRingShadow(roomAirRow(p),airAt,frames,airSpan);
        }
        airTail=std::max(0,airTail-frames);
      }
    }
    float roomAir[2][chunk]{};
    const float (*roomAirPtr)[chunk]=nullptr;
    if(airActive){
      addAirArrivalsTo(roomAir[0],roomOut,frames,roomAirRing);
      addAirArrivalsTo(roomAir[1],roomOut+1,frames,roomAirRing);
      roomAirPtr=roomAir;
    }
    const auto& ansHfRef=runHalo?answeredHf:answered;
    bool anyDivergedBoard=false;
    for(int m=0;m<micCount;++m){
      sameBoard[m]=sameBoard[m]&&stemHeard[m]&&mixHeard[m]&&!stemDiverged[m];
      if(stemHeard[m]&&!sameBoard[m])anyDivergedBoard=true;
    }
    bool rimHasIn=false;
    Float4 (*saveRim)[2][chunk]=(anyDivergedBoard&&rimmed)?rimModalIn:nullptr;
    boardPressure(mixRadiation,0,micCount,struck,answered,ansHfRef,rim,rimmed,mixHeard,roomAirPtr,frames,
                  saveRim,saveRim?&rimHasIn:nullptr,nullptr,false);
    for(int m=0;m<micCount;++m){
      if(stemHeard[m]&&!sameBoard[m])
        boardPressure(radiation[m],m,m+1,stemStruck[m],answered,ansHfRef,rim,rimmed,stemHeard,roomAirPtr,frames,
                      nullptr,nullptr,saveRim?rimModalIn:nullptr,rimHasIn);
    }
    {
      alignas(32) float mechL[chunk],mechR[chunk];
      const bool hasMechBoard=runMechBoard(mechRim,mechRimmed,mechL,mechR,frames);
      const bool upright=table->design.upright;
      const double lidClosed=math::Pow(1.-clamp(controls.lid,0.,1.),1.5);
      if(hasMechBoard||airActive||mechLpState[0]!=0.f||mechLpState[1]!=0.f||mechLpState[2]!=0.f
         ||mechLpState[3]!=0.f||mechLpState[4]!=0.f||mechLpState[5]!=0.f||mechLpState[6]!=0.f
         ||mechLpState[7]!=0.f||mechLpState[8]!=0.f||mechLpState[9]!=0.f){
        for(int m=0;m<micCount;++m){
          const bool needStem=stemHeard[m]&&!sameBoard[m];
          if(!mixHeard[m]&&!needStem)continue;
          const MicMechSpec ms=micMechSpec(upright,m);
          const float side=static_cast<float>(table->mic[m].side);
          const float lidAtten=m==micClose?1.f:static_cast<float>(1.-.55*table->mic[m].shade*lidClosed);
          const float rg=side*static_cast<float>(ms.rimGain)*lidAtten;
          const float alpha=mechLpAlpha[m];
          if(m==micTube){
            alignas(32) float mBuf[chunk]{};
            if(hasMechBoard)for(int s=0;s<frames;++s)mBuf[s]=rg*.5f*(mechL[s]+mechR[s]);
            if(airActive)addAirArrivalsTo(mBuf,2*m,frames,airRing);
            if(alpha<1.f){
              float st=mechLpState[2*m];
              for(int s=0;s<frames;++s){
                st+=alpha*(mBuf[s]-st);
                if(fastAbsf(st)<1e-18f)st=0.f;
                mBuf[s]=st;
              }
              mechLpState[2*m]=st;
            }
            if(mixHeard[m]){
              for(int s=0;s<frames;++s){
                mixRadiation.pressure[2*m][s]+=mBuf[s];
                mixRadiation.pressure[2*m+1][s]+=mBuf[s];
              }
            }
            if(needStem){
              for(int s=0;s<frames;++s){
                radiation[m].pressure[2*m][s]+=mBuf[s];
                radiation[m].pressure[2*m+1][s]+=mBuf[s];
              }
            }
          }else{
            alignas(32) float mBuf[2][chunk]{};
            if(hasMechBoard){
              if(m==micXY){
                for(int s=0;s<frames;++s){
                  mBuf[0][s]=rg*(.75f*mechL[s]+.25f*mechR[s]);
                  mBuf[1][s]=rg*(.25f*mechL[s]+.75f*mechR[s]);
                }
              }else{
                for(int s=0;s<frames;++s){
                  mBuf[0][s]=rg*mechL[s];
                  mBuf[1][s]=rg*mechR[s];
                }
              }
            }
            if(airActive){
              addAirArrivalsTo(mBuf[0],2*m,frames,airRing);
              addAirArrivalsTo(mBuf[1],2*m+1,frames,airRing);
            }
            if(alpha<1.f){
              for(int ch=0;ch<2;++ch){
                float st=mechLpState[2*m+ch];
                for(int s=0;s<frames;++s){
                  st+=alpha*(mBuf[ch][s]-st);
                  if(fastAbsf(st)<1e-18f)st=0.f;
                  mBuf[ch][s]=st;
                }
                mechLpState[2*m+ch]=st;
              }
            }
            if(mixHeard[m]){
              for(int s=0;s<frames;++s){
                mixRadiation.pressure[2*m][s]+=mBuf[0][s];
                mixRadiation.pressure[2*m+1][s]+=mBuf[1][s];
              }
            }
            if(needStem){
              for(int s=0;s<frames;++s){
                radiation[m].pressure[2*m][s]+=mBuf[0][s];
                radiation[m].pressure[2*m+1][s]+=mBuf[1][s];
              }
            }
          }
        }
        if(hasMechBoard){
          const float roomSide=static_cast<float>(table->mic[micDistant].side);
          const float roomLid=static_cast<float>(1.-.55*table->mic[micDistant].shade*lidClosed);
          const float roomRg=actionRoomAirScale*roomSide*static_cast<float>(micMechSpec(upright,micDistant).rimGain)*roomLid;
          for(int s=0;s<frames;++s){
            mixRadiation.pressure[roomOut][s]+=roomRg*mechL[s];
            mixRadiation.pressure[roomOut+1][s]+=roomRg*mechR[s];
          }
          for(int m=0;m<micCount;++m){
            if(stemHeard[m]&&!sameBoard[m]){
              for(int s=0;s<frames;++s){
                radiation[m].pressure[roomOut][s]+=roomRg*mechL[s];
                radiation[m].pressure[roomOut+1][s]+=roomRg*mechR[s];
              }
            }
          }
        }
      }
    }
    const bool runPureAir=needPure&&((lastPureAirEmit>=0)||(pureMechAirTail>0));
    pureMechAirActive=runPureAir;
    if(runPureAir){
      if(lastPureAirEmit>=0){
        for(int p=0;p<points;++p){
          std::copy_n(pureAirEmit[p],frames,pureMechAirRow(p)+airAt);
          syncRingShadow(pureMechAirRow(p),airAt,frames,airSpan);
        }
        pureMechAirTail=std::max(0,airSpan-(frames-1-lastPureAirEmit));
      }else{
        for(int p=0;p<points;++p){
          std::fill_n(pureMechAirRow(p)+airAt,frames,0.f);
          syncRingShadow(pureMechAirRow(p),airAt,frames,airSpan);
        }
        pureMechAirTail=std::max(0,pureMechAirTail-frames);
      }
    }
    airActive=airTail>0;
    float* pmOutL=mechOut?mechOut[0]:nullptr,*pmOutR=mechOut?mechOut[1]:nullptr;
    if(pmOutL)std::fill_n(pmOutL,frames,0.f);
    if(pmOutR)std::fill_n(pmOutR,frames,0.f);
    if(needPure){
      alignas(32) float pmL[chunk],pmR[chunk];
      const bool hasPureBoard=runMechBoardState(pureMechRim,pureMechRimmed,pureMechBoardRe,pureMechBoardIm,pureMechBoardActive,pmL,pmR,frames);
      if(hasPureBoard||pureMechAirActive||pureMechLpState[0]!=0.f||pureMechLpState[1]!=0.f){
        const bool upright=table->design.upright;
        const MicMechSpec ms=micMechSpec(upright,micClose);
        const float side=static_cast<float>(table->mic[micClose].side);
        const float rg=side*static_cast<float>(ms.rimGain);
        const float alpha=mechLpAlpha[micClose];
        alignas(32) float pmBuf[2][chunk]{};
        if(hasPureBoard){
          for(int s=0;s<frames;++s){pmBuf[0][s]=rg*pmL[s];pmBuf[1][s]=rg*pmR[s];}
        }
        if(pureMechAirActive){
          addAirArrivalsTo(pmBuf[0],0,frames,pureMechAirRing);
          addAirArrivalsTo(pmBuf[1],1,frames,pureMechAirRing);
        }
        if(alpha<1.f){
          for(int ch=0;ch<2;++ch){
            float st=pureMechLpState[ch];
            for(int s=0;s<frames;++s){
              st+=alpha*(pmBuf[ch][s]-st);
              if(fastAbsf(st)<1e-18f)st=0.f;
              pmBuf[ch][s]=st;
            }
            pureMechLpState[ch]=st;
          }
        }
        for(int s=0;s<frames;++s){
          const float out0=pureMechOutGain*pmBuf[0][s],out1=pureMechOutGain*pmBuf[1][s];
          loud=std::max(loud,std::max(fastAbsf(out0),fastAbsf(out1)));
          if(pmOutL)pmOutL[s]=out0;
          if(pmOutR)pmOutR[s]=out1;
        }
      }
      pureMechAirActive=pureMechAirTail>0;
    }
    float spreadKnock[chunk];
    constexpr float spreadCoeff=static_cast<float>(invPhi);
    for(int s=0;s<frames;++s){
      const int pos=roomDesign.ringAt+s;
      float knock=cased[s];
      for(int k=0;k<roomSpreads;++k){
        float* held=spreadLine[k];
        const float old=held[(pos-spreadDelay[k])&(spreadSize-1)],in=knock+spreadCoeff*old;
        float fb=in;if(fastAbsf(fb)<1e-18f)fb=0.f;
        held[pos&(spreadSize-1)]=fb;knock=old-spreadCoeff*in;}
      spreadKnock[s]=knock;
    }
    diffuseBlock(mixRadiation,0,micCount,mixHeard,spreadKnock,frames);
    for(int j=0;j<stemCount;++j){
      const int m=activeStems[j];
      if(sameBoard[m])mirrorReceiver(radiation[m],mixRadiation,m,frames);
      else diffuseBlock(radiation[m],m,m+1,stemHeard,spreadKnock,frames);
    }
    bool stemExceeded=false;
    if(roomDesign.gliding>0||roomTopGliding>0){
      roomDesign.preAt=(roomDesign.preAt+frames)&roomDesign.preMask;
      roomDesign.diffAt=(roomDesign.diffAt+frames)&roomDesign.diffMask;
      roomDesign.innerDiffAt=(roomDesign.innerDiffAt+frames)&roomDesign.innerDiffMask;
      for(int i=0;i<HallC::kModulatedLines;++i){
        const std::size_t is=static_cast<std::size_t>(i);
        double re=roomDesign.lfoRe[is],im=roomDesign.lfoIm[is];
        const double sr=roomDesign.lfoStepRe[is],si=roomDesign.lfoStepIm[is];
        for(int s=0;s<frames;++s){const double nr=re*sr-im*si;im=re*si+im*sr;re=nr;}
        roomDesign.lfoRe[is]=re;roomDesign.lfoIm[is]=im;
      }
      for(int s=0;s<frames;++s){
        const bool gliding=roomDesign.gliding>0,topGliding=roomTopGliding>0;
        if(gliding){
          for(int k=0;k<roomLines;++k){
            const std::size_t ks=static_cast<std::size_t>(k);
            roomDesign.glideAt[ks]+=roomDesign.glideStep[ks];
            roomDesign.b0[ks]+=roomDesign.b0Step[ks];roomDesign.b1[ks]+=roomDesign.b1Step[ks];
            roomDesign.loB0[ks]+=roomDesign.loB0Step[ks];roomDesign.loB1[ks]+=roomDesign.loB1Step[ks];
          }
          roomDesign.preDelay+=roomDesign.preStep;roomDesign.diffGNow+=roomDesign.diffGStep;roomDesign.diffRotNow+=roomDesign.diffRotStep;
          roomDesign.innerGNow+=roomDesign.innerGStep;roomDesign.earlyDiffGNow+=roomDesign.earlyDiffGStep;roomDesign.earlyCrossNow+=roomDesign.earlyCrossStep;
          roomDesign.modDepthNow+=roomDesign.modDepthStep;roomDesign.feedScaleNow+=roomDesign.feedScaleStep;
          for(int c=0;c<2*micCount;++c)for(int w=0;w<earlyWalls;++w){
            earlyDelay[c][w]+=earlyStep[c][w];earlyGain[c][w]+=earlyGainStep[c][w];}
          earlyCacheDirty=true;}
        if(topGliding)for(int m=0;m<micCount;++m)roomTop[m]+=roomTopStep[m];
        radiate(mixRadiation,mixEarly,0,micCount,mixHeard,left,right,nullptr,s);
        for(int j=0;j<stemCount;++j){
          const int m=activeStems[j];
          stemExceeded|=radiate(radiation[m],stemEarly,m,m+1,stemHeard,nullptr,nullptr,mics,s);
        }
        roomDesign.ringAt=(roomDesign.ringAt+1)&roomDesign.longestRingMask;
        roomDesign.earlyAt=(roomDesign.earlyAt+1)&roomDesign.earlyMask;
        roomDesign.earlyDiffAt=(roomDesign.earlyDiffAt+1)&roomDesign.earlyDiffMask;
        if(gliding&&--roomDesign.gliding==0)settleRoom();
        if(topGliding&&--roomTopGliding==0)settleRoomTop();
      }
    }else{
      stemExceeded|=radiateBlock(mixRadiation,mixEarly,0,micCount,mixHeard,left,right,mics,sameBoard,frames);
      for(int j=0;j<stemCount;++j){
        const int m=activeStems[j];
        if(sameBoard[m])mirrorMicPost(radiation[m],mixRadiation,stemEarly,mixEarly,m,frames);
        else stemExceeded|=radiateBlock(radiation[m],stemEarly,m,m+1,stemHeard,nullptr,nullptr,mics,nullptr,frames);
      }
      roomDesign.AdvanceBlock(frames);
    }
    bool busExceeded=stemExceeded||chunkMagBitsExceed(left,frames,maxBusPressureBits)||chunkMagBitsExceed(right,frames,maxBusPressureBits);
    if(!busExceeded&&mics){
      for(int c=0;c<2*micCount;++c)if(mics[c]&&chunkMagBitsExceed(mics[c],frames,maxBusPressureBits)){busExceeded=true;break;}
    }
    if(!busExceeded&&mechOut){
      for(int c=0;c<2;++c)if(mechOut[c]&&chunkMagBitsExceed(mechOut[c],frames,maxBusPressureBits)){busExceeded=true;break;}
    }
    if(busExceeded){
      std::fill_n(left,frames,0.f);std::fill_n(right,frames,0.f);
      if(mics)for(int c=0;c<2*micCount;++c)if(mics[c])std::fill_n(mics[c],frames,0.f);
      if(mechOut)for(int c=0;c<2;++c)if(mechOut[c])std::fill_n(mechOut[c],frames,0.f);
      silence();
      return false;
    }
    lineAt+=frames;
    if(lineAt>=lineSpan)lineAt-=lineSpan;
    besideAt+=frames;
    if(besideAt>=besideSpan)besideAt-=besideSpan;
    airAt+=frames;
    if(airAt>=airSpan)airAt-=airSpan;
    hfAt=(hfAt+frames)&(hfRingSize-1);
    harpAt=(harpAt+frames)&harpRingMask;
    return true;
  }
  // When a solo and its stem have received identical forces since silence,
  // reuse the mix's board and room. Copy only this block's writes so a
  // fader move or new strike can split the receivers on the very next sample.
  // Their microphone circuits and early reflections continue independently.
  static KEYRA_FORCE_INLINE void syncRingShadow(float* buf,int at,int frames,int span) noexcept {
    if(at+frames>span){
      const int over=at+frames-span;
      for(int i=0;i<over;++i)buf[i]=buf[span+i];
    }else if(at<chunk){
      const int end=std::min(chunk,at+frames);
      for(int i=at;i<end;++i)buf[span+i]=buf[i];
    }
  }
  template<int zone>
  static KEYRA_FORCE_INLINE void runStage1aZone(
      const BiquadCoeffsTwo& hp0,const BiquadCoeffsTwo& hp1,const BiquadCoeffsTwo& hp2,const BiquadCoeffsTwo& bhp,
      Double2 lpB0,Double2 lpTop,BiquadStateTwo& s0Ref,BiquadStateTwo& s1Ref,BiquadStateTwo& s2Ref,BiquadStateTwo& sbRef,Double2& lpRef,
      const float* inP,const float* inQ,const float* stP,const float* stQ,const float* ahP,const float* ahQ,
      float* lnP,float* lnQ,float* lbP,float* lbQ,float* lsP,float* lsQ,
      double (&hfZoneSum)[hfZones][chunk],double w0a,double w0b,double w1a,double w1b,double w2a,double w2b,int frames) noexcept {
    BiquadStateTwo s0=s0Ref,s1=s1Ref,s2=s2Ref,sb=sbRef;
    Double2 lp=lpRef;
    for(int s=0;s<frames;++s){
      const float st0=stP[s],st1=stQ[s];
      const Double2 hfIn=Double2::Of(static_cast<double>(st0+ahP[s]),static_cast<double>(st1+ahQ[s]));
      const Double2 hf=runBiquadTwo(hp2,s2,runBiquadTwo(hp1,s1,runBiquadTwo(hp0,s0,hfIn)));
      const Double2 bo=math::MulAdd(lp,runBiquadTwo(bhp,sb,Double2::Of(static_cast<double>(inP[s]),static_cast<double>(inQ[s]))),lpB0);
      lp=bo*lpTop;
      const float ho0=static_cast<float>(hf[0]),ho1=static_cast<float>(hf[1]);
      const float bOut0=static_cast<float>(bo[0]),bOut1=static_cast<float>(bo[1]);
      lnP[s]=ho0+bOut0;lnQ[s]=ho1+bOut1;
      lbP[s]=bOut0;lbQ[s]=bOut1;
      const double hc0=ho0,hc1=ho1;
      if constexpr(zone==0){
        hfZoneSum[0][s]+=w0a*hc0+w0b*hc1;
        hfZoneSum[1][s]+=w1a*hc0+w1b*hc1;
      }else if constexpr(zone==1){
        hfZoneSum[1][s]+=w1a*hc0+w1b*hc1;
        hfZoneSum[2][s]+=w2a*hc0+w2b*hc1;
      }else{
        hfZoneSum[3][s]+=hc0+hc1;
        lsP[s]=st0;lsQ[s]=st1;
      }
    }
    s0Ref=s0;s1Ref=s1;s2Ref=s2;sbRef=sb;lpRef=lp;
  }
  void mirrorReceiver(Radiation& dst,const Radiation& src,int mic,int frames) const noexcept {
    std::copy_n(src.boardRe,modes,dst.boardRe);
    std::copy_n(src.boardIm,modes,dst.boardIm);
    dst.bassHistory=src.bassHistory;
    const auto copyShadowRing=[frames](float* to,const float* from,int at,int span){
      std::copy_n(from+at,frames,to+at);
      syncRingShadow(to,at,frames,span);
    };
    const auto copyFilterStates=[](auto& to,const auto& from){
      for(std::size_t k=0;k<std::size(to);++k){
        to[k].z1=from[k].z1;to[k].z2=from[k].z2;
      }
    };
    for(int p=0;p<points;++p){
      copyFilterStates(dst.highpass[p],src.highpass[p]);
      dst.besideHp[p]=src.besideHp[p];
      dst.besideLp[p]=src.besideLp[p];
      copyShadowRing(dst.lineRow(p),src.lineRow(p),lineAt,lineSpan);
      copyShadowRing(dst.lineBesideRow(p,besideStride),src.lineBesideRow(p,besideStride),besideAt,besideSpan);
      if(p>=ribbed::kTreblePoints)
        copyShadowRing(dst.lineStruckRow(p-ribbed::kTreblePoints),src.lineStruckRow(p-ribbed::kTreblePoints),lineAt,lineSpan);
    }
    const auto copyOutState=[&](int c){
      dst.lfHp[c]=src.lfHp[c];
      dst.lfLp[c]=src.lfLp[c];
    };
    copyOutState(2*mic);
    if(mic!=micTube)copyOutState(2*mic+1);
    copyOutState(roomOut);copyOutState(roomOut+1);
    dst.roomTank.CopyBlockFrom(src.roomTank,roomDesign,frames);
    for(int z=0;z<hfZones;++z)copyFilterStates(dst.hfInputHp[z],src.hfInputHp[z]);
    for(int k=0;k<hfLinesPerZone;++k)
      for(int z=0;z<hfZones;++z)
        copyShadowRing(dst.hfRing[k][z],src.hfRing[k][z],hfAt,hfRingSize);
    math::MemCopy(dst.hfIn,src.hfIn,sizeof(dst.hfIn));
    math::MemCopy(dst.hfState,src.hfState,sizeof(dst.hfState));
    math::MemCopy(dst.hfPartIn,src.hfPartIn,sizeof(dst.hfPartIn));
    math::MemCopy(dst.hfPartOut,src.hfPartOut,sizeof(dst.hfPartOut));
    for(int c=2*mic;c<2*mic+2;++c){
      std::copy_n(src.pressure[c],frames,dst.pressure[c]);
      std::copy_n(src.roomPressure[c],frames,dst.roomPressure[c]);
    }
  }
  void mirrorMicPost(Radiation& dst,const Radiation& src,EarlyHistory& dstEarly,const EarlyHistory& srcEarly,
                     int m,int frames) const noexcept {
    const int c0=2*m,chs=m==micTube?1:2;
    const int e0=roomDesign.earlyAt&(earlySize-1),eFirst=std::min(frames,earlySize-e0);
    const int ed0=roomDesign.earlyDiffAt&(earlyDiffSize-1),edFirst=std::min(frames,earlyDiffSize-ed0);
    for(int ch=0;ch<chs;++ch){
      const int c=c0+ch;
      std::copy_n(srcEarly[c]+e0,eFirst,dstEarly[c]+e0);
      if(eFirst<frames)std::copy_n(srcEarly[c],frames-eFirst,dstEarly[c]);
      if(e0<chunk+1||eFirst<frames)std::copy_n(dstEarly[c],chunk+1,dstEarly[c]+earlySize);
      std::copy_n(src.earlyDiffBuf[c]+ed0,edFirst,dst.earlyDiffBuf[c]+ed0);
      if(edFirst<frames)std::copy_n(src.earlyDiffBuf[c],frames-edFirst,dst.earlyDiffBuf[c]);
      dst.earlyShelfIn[c]=src.earlyShelfIn[c];
      dst.earlyShelfState[c]=src.earlyShelfState[c];
      dst.circuit[m][ch]=src.circuit[m][ch];
    }
    std::copy_n(src.roomBondState[m],3,dst.roomBondState[m]);
    std::copy_n(src.roomTopState[m],2,dst.roomTopState[m]);
  }
  // Give each receiver its own calibrated bridge force while sharing the
  // hammer, sympathetic strings and case. The projection samples are then
  // contiguous for each delayed arrival and each room line.
  static inline void gemmPush(
      const float (*wGroup)[8],const int* idx,const float* const* val,int count,int frames,
      const Float4* base0,const Float4* base1,Float4* dst0,Float4* dst1) noexcept {
    const bool useBase=base0!=nullptr;
    const int jStart=useBase?0:1;
    int s=0;
#if (defined(__aarch64__) || defined(_M_ARM64)) && !defined(KEYRA_FORCE_SCALAR)
    for(;s+12<=frames;s+=12){
      Float4 a0,a1,a2,a3,a4,a5,a6,a7,a8,a9,a10,a11,b0,b1,b2,b3,b4,b5,b6,b7,b8,b9,b10,b11;
      if(useBase){
        a0=base0[s];a1=base0[s+1];a2=base0[s+2];a3=base0[s+3];
        a4=base0[s+4];a5=base0[s+5];a6=base0[s+6];a7=base0[s+7];
        a8=base0[s+8];a9=base0[s+9];a10=base0[s+10];a11=base0[s+11];
        b0=base1[s];b1=base1[s+1];b2=base1[s+2];b3=base1[s+3];
        b4=base1[s+4];b5=base1[s+5];b6=base1[s+6];b7=base1[s+7];
        b8=base1[s+8];b9=base1[s+9];b10=base1[s+10];b11=base1[s+11];
      }else{
        const float* wp=wGroup[idx[0]];
        const Float4 w0=Float4::Load(wp),w1=Float4::Load(wp+4);
        const Float4 v0=Float4::Load(val[0]+s);
        a0=w0*Float4::Splat(v0[0]);b0=w1*Float4::Splat(v0[0]);
        a1=w0*Float4::Splat(v0[1]);b1=w1*Float4::Splat(v0[1]);
        a2=w0*Float4::Splat(v0[2]);b2=w1*Float4::Splat(v0[2]);
        a3=w0*Float4::Splat(v0[3]);b3=w1*Float4::Splat(v0[3]);
        const Float4 v1=Float4::Load(val[0]+s+4);
        a4=w0*Float4::Splat(v1[0]);b4=w1*Float4::Splat(v1[0]);
        a5=w0*Float4::Splat(v1[1]);b5=w1*Float4::Splat(v1[1]);
        a6=w0*Float4::Splat(v1[2]);b6=w1*Float4::Splat(v1[2]);
        a7=w0*Float4::Splat(v1[3]);b7=w1*Float4::Splat(v1[3]);
        const Float4 v2=Float4::Load(val[0]+s+8);
        a8=w0*Float4::Splat(v2[0]);b8=w1*Float4::Splat(v2[0]);
        a9=w0*Float4::Splat(v2[1]);b9=w1*Float4::Splat(v2[1]);
        a10=w0*Float4::Splat(v2[2]);b10=w1*Float4::Splat(v2[2]);
        a11=w0*Float4::Splat(v2[3]);b11=w1*Float4::Splat(v2[3]);
      }
      for(int j=jStart;j<count;++j){
        const float* wp=wGroup[idx[j]];
        const Float4 w0=Float4::Load(wp),w1=Float4::Load(wp+4);
        const Float4 v0=Float4::Load(val[j]+s);
        a0=math::MulAdd(a0,w0,Float4::Splat(v0[0]));b0=math::MulAdd(b0,w1,Float4::Splat(v0[0]));
        a1=math::MulAdd(a1,w0,Float4::Splat(v0[1]));b1=math::MulAdd(b1,w1,Float4::Splat(v0[1]));
        a2=math::MulAdd(a2,w0,Float4::Splat(v0[2]));b2=math::MulAdd(b2,w1,Float4::Splat(v0[2]));
        a3=math::MulAdd(a3,w0,Float4::Splat(v0[3]));b3=math::MulAdd(b3,w1,Float4::Splat(v0[3]));
        const Float4 v1=Float4::Load(val[j]+s+4);
        a4=math::MulAdd(a4,w0,Float4::Splat(v1[0]));b4=math::MulAdd(b4,w1,Float4::Splat(v1[0]));
        a5=math::MulAdd(a5,w0,Float4::Splat(v1[1]));b5=math::MulAdd(b5,w1,Float4::Splat(v1[1]));
        a6=math::MulAdd(a6,w0,Float4::Splat(v1[2]));b6=math::MulAdd(b6,w1,Float4::Splat(v1[2]));
        a7=math::MulAdd(a7,w0,Float4::Splat(v1[3]));b7=math::MulAdd(b7,w1,Float4::Splat(v1[3]));
        const Float4 v2=Float4::Load(val[j]+s+8);
        a8=math::MulAdd(a8,w0,Float4::Splat(v2[0]));b8=math::MulAdd(b8,w1,Float4::Splat(v2[0]));
        a9=math::MulAdd(a9,w0,Float4::Splat(v2[1]));b9=math::MulAdd(b9,w1,Float4::Splat(v2[1]));
        a10=math::MulAdd(a10,w0,Float4::Splat(v2[2]));b10=math::MulAdd(b10,w1,Float4::Splat(v2[2]));
        a11=math::MulAdd(a11,w0,Float4::Splat(v2[3]));b11=math::MulAdd(b11,w1,Float4::Splat(v2[3]));
      }
      dst0[s]=a0;dst0[s+1]=a1;dst0[s+2]=a2;dst0[s+3]=a3;
      dst0[s+4]=a4;dst0[s+5]=a5;dst0[s+6]=a6;dst0[s+7]=a7;
      dst0[s+8]=a8;dst0[s+9]=a9;dst0[s+10]=a10;dst0[s+11]=a11;
      dst1[s]=b0;dst1[s+1]=b1;dst1[s+2]=b2;dst1[s+3]=b3;
      dst1[s+4]=b4;dst1[s+5]=b5;dst1[s+6]=b6;dst1[s+7]=b7;
      dst1[s+8]=b8;dst1[s+9]=b9;dst1[s+10]=b10;dst1[s+11]=b11;
    }
    for(;s+8<=frames;s+=8){
      Float4 a0,a1,a2,a3,a4,a5,a6,a7,b0,b1,b2,b3,b4,b5,b6,b7;
      if(useBase){
        a0=base0[s];a1=base0[s+1];a2=base0[s+2];a3=base0[s+3];
        a4=base0[s+4];a5=base0[s+5];a6=base0[s+6];a7=base0[s+7];
        b0=base1[s];b1=base1[s+1];b2=base1[s+2];b3=base1[s+3];
        b4=base1[s+4];b5=base1[s+5];b6=base1[s+6];b7=base1[s+7];
      }else{
        const float* wp=wGroup[idx[0]];
        const Float4 w0=Float4::Load(wp),w1=Float4::Load(wp+4);
        const Float4 v0=Float4::Load(val[0]+s),v1=Float4::Load(val[0]+s+4);
        a0=w0*Float4::Splat(v0[0]);b0=w1*Float4::Splat(v0[0]);
        a1=w0*Float4::Splat(v0[1]);b1=w1*Float4::Splat(v0[1]);
        a2=w0*Float4::Splat(v0[2]);b2=w1*Float4::Splat(v0[2]);
        a3=w0*Float4::Splat(v0[3]);b3=w1*Float4::Splat(v0[3]);
        a4=w0*Float4::Splat(v1[0]);b4=w1*Float4::Splat(v1[0]);
        a5=w0*Float4::Splat(v1[1]);b5=w1*Float4::Splat(v1[1]);
        a6=w0*Float4::Splat(v1[2]);b6=w1*Float4::Splat(v1[2]);
        a7=w0*Float4::Splat(v1[3]);b7=w1*Float4::Splat(v1[3]);
      }
      for(int j=jStart;j<count;++j){
        const float* wp=wGroup[idx[j]];
        const Float4 w0=Float4::Load(wp),w1=Float4::Load(wp+4);
        const Float4 v0=Float4::Load(val[j]+s),v1=Float4::Load(val[j]+s+4);
        a0=math::MulAdd(a0,w0,Float4::Splat(v0[0]));b0=math::MulAdd(b0,w1,Float4::Splat(v0[0]));
        a1=math::MulAdd(a1,w0,Float4::Splat(v0[1]));b1=math::MulAdd(b1,w1,Float4::Splat(v0[1]));
        a2=math::MulAdd(a2,w0,Float4::Splat(v0[2]));b2=math::MulAdd(b2,w1,Float4::Splat(v0[2]));
        a3=math::MulAdd(a3,w0,Float4::Splat(v0[3]));b3=math::MulAdd(b3,w1,Float4::Splat(v0[3]));
        a4=math::MulAdd(a4,w0,Float4::Splat(v1[0]));b4=math::MulAdd(b4,w1,Float4::Splat(v1[0]));
        a5=math::MulAdd(a5,w0,Float4::Splat(v1[1]));b5=math::MulAdd(b5,w1,Float4::Splat(v1[1]));
        a6=math::MulAdd(a6,w0,Float4::Splat(v1[2]));b6=math::MulAdd(b6,w1,Float4::Splat(v1[2]));
        a7=math::MulAdd(a7,w0,Float4::Splat(v1[3]));b7=math::MulAdd(b7,w1,Float4::Splat(v1[3]));
      }
      dst0[s]=a0;dst0[s+1]=a1;dst0[s+2]=a2;dst0[s+3]=a3;
      dst0[s+4]=a4;dst0[s+5]=a5;dst0[s+6]=a6;dst0[s+7]=a7;
      dst1[s]=b0;dst1[s+1]=b1;dst1[s+2]=b2;dst1[s+3]=b3;
      dst1[s+4]=b4;dst1[s+5]=b5;dst1[s+6]=b6;dst1[s+7]=b7;
    }
#endif
    for(;s+4<=frames;s+=4){
      Float4 a0,a1,a2,a3,b0,b1,b2,b3;
      if(useBase){
        a0=base0[s];a1=base0[s+1];a2=base0[s+2];a3=base0[s+3];
        b0=base1[s];b1=base1[s+1];b2=base1[s+2];b3=base1[s+3];
      }else{
        const float* wp=wGroup[idx[0]];
        const Float4 w0=Float4::Load(wp),w1=Float4::Load(wp+4);
        const Float4 v=Float4::Load(val[0]+s);
        a0=w0*Float4::Splat(v[0]);b0=w1*Float4::Splat(v[0]);
        a1=w0*Float4::Splat(v[1]);b1=w1*Float4::Splat(v[1]);
        a2=w0*Float4::Splat(v[2]);b2=w1*Float4::Splat(v[2]);
        a3=w0*Float4::Splat(v[3]);b3=w1*Float4::Splat(v[3]);
      }
      for(int j=jStart;j<count;++j){
        const float* wp=wGroup[idx[j]];
        const Float4 w0=Float4::Load(wp),w1=Float4::Load(wp+4);
        const Float4 v=Float4::Load(val[j]+s);
        a0=math::MulAdd(a0,w0,Float4::Splat(v[0]));b0=math::MulAdd(b0,w1,Float4::Splat(v[0]));
        a1=math::MulAdd(a1,w0,Float4::Splat(v[1]));b1=math::MulAdd(b1,w1,Float4::Splat(v[1]));
        a2=math::MulAdd(a2,w0,Float4::Splat(v[2]));b2=math::MulAdd(b2,w1,Float4::Splat(v[2]));
        a3=math::MulAdd(a3,w0,Float4::Splat(v[3]));b3=math::MulAdd(b3,w1,Float4::Splat(v[3]));
      }
      dst0[s]=a0;dst0[s+1]=a1;dst0[s+2]=a2;dst0[s+3]=a3;
      dst1[s]=b0;dst1[s+1]=b1;dst1[s+2]=b2;dst1[s+3]=b3;
    }
    for(;s<frames;++s){
      Float4 a,b;
      if(useBase){
        a=base0[s];b=base1[s];
      }else{
        const float* wp=wGroup[idx[0]];
        const Float4 fv=Float4::Splat(val[0][s]);
        a=Float4::Load(wp)*fv;b=Float4::Load(wp+4)*fv;
      }
      for(int j=jStart;j<count;++j){
        const float* wp=wGroup[idx[j]];
        const Float4 fv=Float4::Splat(val[j][s]);
        a=math::MulAdd(a,Float4::Load(wp),fv);b=math::MulAdd(b,Float4::Load(wp+4),fv);
      }
      dst0[s]=a;dst1[s]=b;
    }
  }
  static inline void gemmPushAllBridge(
      const float (*wGroup)[8],const float (&pushBuf)[points][chunk],int frames,
      const Float4* base0,const Float4* base1,Float4* dst0,Float4* dst1) noexcept {
    const bool useBase=base0!=nullptr;
    const int jStart=useBase?0:1;
    int s=0;
#if (defined(__aarch64__) || defined(_M_ARM64)) && !defined(KEYRA_FORCE_SCALAR)
    for(;s+12<=frames;s+=12){
      Float4 a0,a1,a2,a3,a4,a5,a6,a7,a8,a9,a10,a11,b0,b1,b2,b3,b4,b5,b6,b7,b8,b9,b10,b11;
      if(useBase){
        a0=base0[s];a1=base0[s+1];a2=base0[s+2];a3=base0[s+3];
        a4=base0[s+4];a5=base0[s+5];a6=base0[s+6];a7=base0[s+7];
        a8=base0[s+8];a9=base0[s+9];a10=base0[s+10];a11=base0[s+11];
        b0=base1[s];b1=base1[s+1];b2=base1[s+2];b3=base1[s+3];
        b4=base1[s+4];b5=base1[s+5];b6=base1[s+6];b7=base1[s+7];
        b8=base1[s+8];b9=base1[s+9];b10=base1[s+10];b11=base1[s+11];
      }else{
        const float* wp=wGroup[0];
        const Float4 w0=Float4::Load(wp),w1=Float4::Load(wp+4);
        const Float4 v0=Float4::Load(pushBuf[0]+s);
        a0=w0*Float4::Splat(v0[0]);b0=w1*Float4::Splat(v0[0]);
        a1=w0*Float4::Splat(v0[1]);b1=w1*Float4::Splat(v0[1]);
        a2=w0*Float4::Splat(v0[2]);b2=w1*Float4::Splat(v0[2]);
        a3=w0*Float4::Splat(v0[3]);b3=w1*Float4::Splat(v0[3]);
        const Float4 v1=Float4::Load(pushBuf[0]+s+4);
        a4=w0*Float4::Splat(v1[0]);b4=w1*Float4::Splat(v1[0]);
        a5=w0*Float4::Splat(v1[1]);b5=w1*Float4::Splat(v1[1]);
        a6=w0*Float4::Splat(v1[2]);b6=w1*Float4::Splat(v1[2]);
        a7=w0*Float4::Splat(v1[3]);b7=w1*Float4::Splat(v1[3]);
        const Float4 v2=Float4::Load(pushBuf[0]+s+8);
        a8=w0*Float4::Splat(v2[0]);b8=w1*Float4::Splat(v2[0]);
        a9=w0*Float4::Splat(v2[1]);b9=w1*Float4::Splat(v2[1]);
        a10=w0*Float4::Splat(v2[2]);b10=w1*Float4::Splat(v2[2]);
        a11=w0*Float4::Splat(v2[3]);b11=w1*Float4::Splat(v2[3]);
      }
#if defined(__clang__)
#pragma clang loop unroll(disable)
#endif
      for(int j=jStart;j<points;++j){
        const float* wp=wGroup[j];
        const Float4 w0=Float4::Load(wp),w1=Float4::Load(wp+4);
        const Float4 v0=Float4::Load(pushBuf[j]+s);
        a0=math::MulAdd(a0,w0,Float4::Splat(v0[0]));b0=math::MulAdd(b0,w1,Float4::Splat(v0[0]));
        a1=math::MulAdd(a1,w0,Float4::Splat(v0[1]));b1=math::MulAdd(b1,w1,Float4::Splat(v0[1]));
        a2=math::MulAdd(a2,w0,Float4::Splat(v0[2]));b2=math::MulAdd(b2,w1,Float4::Splat(v0[2]));
        a3=math::MulAdd(a3,w0,Float4::Splat(v0[3]));b3=math::MulAdd(b3,w1,Float4::Splat(v0[3]));
        const Float4 v1=Float4::Load(pushBuf[j]+s+4);
        a4=math::MulAdd(a4,w0,Float4::Splat(v1[0]));b4=math::MulAdd(b4,w1,Float4::Splat(v1[0]));
        a5=math::MulAdd(a5,w0,Float4::Splat(v1[1]));b5=math::MulAdd(b5,w1,Float4::Splat(v1[1]));
        a6=math::MulAdd(a6,w0,Float4::Splat(v1[2]));b6=math::MulAdd(b6,w1,Float4::Splat(v1[2]));
        a7=math::MulAdd(a7,w0,Float4::Splat(v1[3]));b7=math::MulAdd(b7,w1,Float4::Splat(v1[3]));
        const Float4 v2=Float4::Load(pushBuf[j]+s+8);
        a8=math::MulAdd(a8,w0,Float4::Splat(v2[0]));b8=math::MulAdd(b8,w1,Float4::Splat(v2[0]));
        a9=math::MulAdd(a9,w0,Float4::Splat(v2[1]));b9=math::MulAdd(b9,w1,Float4::Splat(v2[1]));
        a10=math::MulAdd(a10,w0,Float4::Splat(v2[2]));b10=math::MulAdd(b10,w1,Float4::Splat(v2[2]));
        a11=math::MulAdd(a11,w0,Float4::Splat(v2[3]));b11=math::MulAdd(b11,w1,Float4::Splat(v2[3]));
      }
      dst0[s]=a0;dst0[s+1]=a1;dst0[s+2]=a2;dst0[s+3]=a3;
      dst0[s+4]=a4;dst0[s+5]=a5;dst0[s+6]=a6;dst0[s+7]=a7;
      dst0[s+8]=a8;dst0[s+9]=a9;dst0[s+10]=a10;dst0[s+11]=a11;
      dst1[s]=b0;dst1[s+1]=b1;dst1[s+2]=b2;dst1[s+3]=b3;
      dst1[s+4]=b4;dst1[s+5]=b5;dst1[s+6]=b6;dst1[s+7]=b7;
      dst1[s+8]=b8;dst1[s+9]=b9;dst1[s+10]=b10;dst1[s+11]=b11;
    }
    for(;s+8<=frames;s+=8){
      Float4 a0,a1,a2,a3,a4,a5,a6,a7,b0,b1,b2,b3,b4,b5,b6,b7;
      if(useBase){
        a0=base0[s];a1=base0[s+1];a2=base0[s+2];a3=base0[s+3];
        a4=base0[s+4];a5=base0[s+5];a6=base0[s+6];a7=base0[s+7];
        b0=base1[s];b1=base1[s+1];b2=base1[s+2];b3=base1[s+3];
        b4=base1[s+4];b5=base1[s+5];b6=base1[s+6];b7=base1[s+7];
      }else{
        const float* wp=wGroup[0];
        const Float4 w0=Float4::Load(wp),w1=Float4::Load(wp+4);
        const Float4 v0=Float4::Load(pushBuf[0]+s),v1=Float4::Load(pushBuf[0]+s+4);
        a0=w0*Float4::Splat(v0[0]);b0=w1*Float4::Splat(v0[0]);
        a1=w0*Float4::Splat(v0[1]);b1=w1*Float4::Splat(v0[1]);
        a2=w0*Float4::Splat(v0[2]);b2=w1*Float4::Splat(v0[2]);
        a3=w0*Float4::Splat(v0[3]);b3=w1*Float4::Splat(v0[3]);
        a4=w0*Float4::Splat(v1[0]);b4=w1*Float4::Splat(v1[0]);
        a5=w0*Float4::Splat(v1[1]);b5=w1*Float4::Splat(v1[1]);
        a6=w0*Float4::Splat(v1[2]);b6=w1*Float4::Splat(v1[2]);
        a7=w0*Float4::Splat(v1[3]);b7=w1*Float4::Splat(v1[3]);
      }
#if defined(__clang__)
#pragma clang loop unroll(disable)
#endif
      for(int j=jStart;j<points;++j){
        const float* wp=wGroup[j];
        const Float4 w0=Float4::Load(wp),w1=Float4::Load(wp+4);
        const Float4 v0=Float4::Load(pushBuf[j]+s),v1=Float4::Load(pushBuf[j]+s+4);
        a0=math::MulAdd(a0,w0,Float4::Splat(v0[0]));b0=math::MulAdd(b0,w1,Float4::Splat(v0[0]));
        a1=math::MulAdd(a1,w0,Float4::Splat(v0[1]));b1=math::MulAdd(b1,w1,Float4::Splat(v0[1]));
        a2=math::MulAdd(a2,w0,Float4::Splat(v0[2]));b2=math::MulAdd(b2,w1,Float4::Splat(v0[2]));
        a3=math::MulAdd(a3,w0,Float4::Splat(v0[3]));b3=math::MulAdd(b3,w1,Float4::Splat(v0[3]));
        a4=math::MulAdd(a4,w0,Float4::Splat(v1[0]));b4=math::MulAdd(b4,w1,Float4::Splat(v1[0]));
        a5=math::MulAdd(a5,w0,Float4::Splat(v1[1]));b5=math::MulAdd(b5,w1,Float4::Splat(v1[1]));
        a6=math::MulAdd(a6,w0,Float4::Splat(v1[2]));b6=math::MulAdd(b6,w1,Float4::Splat(v1[2]));
        a7=math::MulAdd(a7,w0,Float4::Splat(v1[3]));b7=math::MulAdd(b7,w1,Float4::Splat(v1[3]));
      }
      dst0[s]=a0;dst0[s+1]=a1;dst0[s+2]=a2;dst0[s+3]=a3;
      dst0[s+4]=a4;dst0[s+5]=a5;dst0[s+6]=a6;dst0[s+7]=a7;
      dst1[s]=b0;dst1[s+1]=b1;dst1[s+2]=b2;dst1[s+3]=b3;
      dst1[s+4]=b4;dst1[s+5]=b5;dst1[s+6]=b6;dst1[s+7]=b7;
    }
#endif
    for(;s+4<=frames;s+=4){
      Float4 a0,a1,a2,a3,b0,b1,b2,b3;
      if(useBase){
        a0=base0[s];a1=base0[s+1];a2=base0[s+2];a3=base0[s+3];
        b0=base1[s];b1=base1[s+1];b2=base1[s+2];b3=base1[s+3];
      }else{
        const float* wp=wGroup[0];
        const Float4 w0=Float4::Load(wp),w1=Float4::Load(wp+4);
        const Float4 v=Float4::Load(pushBuf[0]+s);
        a0=w0*Float4::Splat(v[0]);b0=w1*Float4::Splat(v[0]);
        a1=w0*Float4::Splat(v[1]);b1=w1*Float4::Splat(v[1]);
        a2=w0*Float4::Splat(v[2]);b2=w1*Float4::Splat(v[2]);
        a3=w0*Float4::Splat(v[3]);b3=w1*Float4::Splat(v[3]);
      }
      for(int j=jStart;j<points;++j){
        const float* wp=wGroup[j];
        const Float4 w0=Float4::Load(wp),w1=Float4::Load(wp+4);
        const Float4 v=Float4::Load(pushBuf[j]+s);
        a0=math::MulAdd(a0,w0,Float4::Splat(v[0]));b0=math::MulAdd(b0,w1,Float4::Splat(v[0]));
        a1=math::MulAdd(a1,w0,Float4::Splat(v[1]));b1=math::MulAdd(b1,w1,Float4::Splat(v[1]));
        a2=math::MulAdd(a2,w0,Float4::Splat(v[2]));b2=math::MulAdd(b2,w1,Float4::Splat(v[2]));
        a3=math::MulAdd(a3,w0,Float4::Splat(v[3]));b3=math::MulAdd(b3,w1,Float4::Splat(v[3]));
      }
      dst0[s]=a0;dst0[s+1]=a1;dst0[s+2]=a2;dst0[s+3]=a3;
      dst1[s]=b0;dst1[s+1]=b1;dst1[s+2]=b2;dst1[s+3]=b3;
    }
    for(;s<frames;++s){
      Float4 a,b;
      if(useBase){
        a=base0[s];b=base1[s];
      }else{
        const float* wp=wGroup[0];
        const Float4 fv=Float4::Splat(pushBuf[0][s]);
        a=Float4::Load(wp)*fv;b=Float4::Load(wp+4)*fv;
      }
      for(int j=jStart;j<points;++j){
        const float* wp=wGroup[j];
        const Float4 fv=Float4::Splat(pushBuf[j][s]);
        a=math::MulAdd(a,Float4::Load(wp),fv);b=math::MulAdd(b,Float4::Load(wp+4),fv);
      }
      dst0[s]=a;dst1[s]=b;
    }
  }
#if (defined(__aarch64__) || defined(_M_ARM64)) && !defined(KEYRA_FORCE_SCALAR)
  template<bool first>
  static KEYRA_FORCE_INLINE void runBoardGroup4(
      Float4& re0Ref,Float4& im0Ref,Float4& re1Ref,Float4& im1Ref,
      Float4 tr0,Float4 ti0,Float4 tr1,Float4 ti1,const Float4* in0Src,const Float4* in1Src,bool hasIn,
      const float (&outNow)[outs][2][maxModes],const int (&activeOuts)[outs],int k,
      Float4 (&acc)[outs][chunk],int frames) noexcept {
    Float4 re0=re0Ref,im0=im0Ref,re1=re1Ref,im1=im1Ref;
    const int o0=activeOuts[0],o1=activeOuts[1],o2=activeOuts[2],o3=activeOuts[3];
    const Float4 r0_0=Float4::Load(outNow[o0][0]+k),i0_0=Float4::Load(outNow[o0][1]+k),r1_0=Float4::Load(outNow[o0][0]+k+4),i1_0=Float4::Load(outNow[o0][1]+k+4);
    const Float4 r0_1=Float4::Load(outNow[o1][0]+k),i0_1=Float4::Load(outNow[o1][1]+k),r1_1=Float4::Load(outNow[o1][0]+k+4),i1_1=Float4::Load(outNow[o1][1]+k+4);
    const Float4 r0_2=Float4::Load(outNow[o2][0]+k),i0_2=Float4::Load(outNow[o2][1]+k),r1_2=Float4::Load(outNow[o2][0]+k+4),i1_2=Float4::Load(outNow[o2][1]+k+4);
    const Float4 r0_3=Float4::Load(outNow[o3][0]+k),i0_3=Float4::Load(outNow[o3][1]+k),r1_3=Float4::Load(outNow[o3][0]+k+4),i1_3=Float4::Load(outNow[o3][1]+k+4);
    const auto project4=[&](int s) noexcept {
      Float4 a0=first?(r0_0*re0):math::MulAdd(acc[0][s],r0_0,re0);
      Float4 a1=first?(r0_1*re0):math::MulAdd(acc[1][s],r0_1,re0);
      Float4 a2=first?(r0_2*re0):math::MulAdd(acc[2][s],r0_2,re0);
      Float4 a3=first?(r0_3*re0):math::MulAdd(acc[3][s],r0_3,re0);
      a0=math::MulAdd(a0,i0_0,im0);a1=math::MulAdd(a1,i0_1,im0);
      a2=math::MulAdd(a2,i0_2,im0);a3=math::MulAdd(a3,i0_3,im0);
      a0=math::MulAdd(a0,r1_0,re1);a1=math::MulAdd(a1,r1_1,re1);
      a2=math::MulAdd(a2,r1_2,re1);a3=math::MulAdd(a3,r1_3,re1);
      acc[0][s]=math::MulAdd(a0,i1_0,im1);acc[1][s]=math::MulAdd(a1,i1_1,im1);
      acc[2][s]=math::MulAdd(a2,i1_2,im1);acc[3][s]=math::MulAdd(a3,i1_3,im1);
    };
    if(hasIn){
      for(int s=0;s<frames;++s){
        const Float4 nRe0=math::MulSub(math::MulAdd(in0Src[s],tr0,re0),ti0,im0);im0=math::MulAdd(tr0*im0,ti0,re0);re0=nRe0;
        const Float4 nRe1=math::MulSub(math::MulAdd(in1Src[s],tr1,re1),ti1,im1);im1=math::MulAdd(tr1*im1,ti1,re1);re1=nRe1;
        project4(s);
      }
    }else{
      for(int s=0;s<frames;++s){
        const Float4 nRe0=math::MulSub(tr0*re0,ti0,im0);im0=math::MulAdd(tr0*im0,ti0,re0);re0=nRe0;
        const Float4 nRe1=math::MulSub(tr1*re1,ti1,im1);im1=math::MulAdd(tr1*im1,ti1,re1);re1=nRe1;
        project4(s);
      }
    }
    re0Ref=re0;im0Ref=im0;re1Ref=re1;im1Ref=im1;
  }
  template<bool first>
  static KEYRA_FORCE_INLINE void runBoardGroup3(
      Float4& re0Ref,Float4& im0Ref,Float4& re1Ref,Float4& im1Ref,
      Float4 tr0,Float4 ti0,Float4 tr1,Float4 ti1,const Float4* in0Src,const Float4* in1Src,bool hasIn,
      const float (&outNow)[outs][2][maxModes],const int (&activeOuts)[outs],int k,
      Float4 (&acc)[outs][chunk],int frames) noexcept {
    Float4 re0=re0Ref,im0=im0Ref,re1=re1Ref,im1=im1Ref;
    const int o0=activeOuts[0],o1=activeOuts[1],o2=activeOuts[2];
    const Float4 r0_0=Float4::Load(outNow[o0][0]+k),i0_0=Float4::Load(outNow[o0][1]+k),r1_0=Float4::Load(outNow[o0][0]+k+4),i1_0=Float4::Load(outNow[o0][1]+k+4);
    const Float4 r0_1=Float4::Load(outNow[o1][0]+k),i0_1=Float4::Load(outNow[o1][1]+k),r1_1=Float4::Load(outNow[o1][0]+k+4),i1_1=Float4::Load(outNow[o1][1]+k+4);
    const Float4 r0_2=Float4::Load(outNow[o2][0]+k),i0_2=Float4::Load(outNow[o2][1]+k),r1_2=Float4::Load(outNow[o2][0]+k+4),i1_2=Float4::Load(outNow[o2][1]+k+4);
    const auto project3=[&](int s) noexcept {
      Float4 a0=first?(r0_0*re0):math::MulAdd(acc[0][s],r0_0,re0);
      Float4 a1=first?(r0_1*re0):math::MulAdd(acc[1][s],r0_1,re0);
      Float4 a2=first?(r0_2*re0):math::MulAdd(acc[2][s],r0_2,re0);
      a0=math::MulAdd(a0,i0_0,im0);a1=math::MulAdd(a1,i0_1,im0);a2=math::MulAdd(a2,i0_2,im0);
      a0=math::MulAdd(a0,r1_0,re1);a1=math::MulAdd(a1,r1_1,re1);a2=math::MulAdd(a2,r1_2,re1);
      acc[0][s]=math::MulAdd(a0,i1_0,im1);acc[1][s]=math::MulAdd(a1,i1_1,im1);acc[2][s]=math::MulAdd(a2,i1_2,im1);
    };
    if(hasIn){
      for(int s=0;s<frames;++s){
        const Float4 nRe0=math::MulSub(math::MulAdd(in0Src[s],tr0,re0),ti0,im0);im0=math::MulAdd(tr0*im0,ti0,re0);re0=nRe0;
        const Float4 nRe1=math::MulSub(math::MulAdd(in1Src[s],tr1,re1),ti1,im1);im1=math::MulAdd(tr1*im1,ti1,re1);re1=nRe1;
        project3(s);
      }
    }else{
      for(int s=0;s<frames;++s){
        const Float4 nRe0=math::MulSub(tr0*re0,ti0,im0);im0=math::MulAdd(tr0*im0,ti0,re0);re0=nRe0;
        const Float4 nRe1=math::MulSub(tr1*re1,ti1,im1);im1=math::MulAdd(tr1*im1,ti1,re1);re1=nRe1;
        project3(s);
      }
    }
    re0Ref=re0;im0Ref=im0;re1Ref=re1;im1Ref=im1;
  }
#endif
  template<bool first>
  static KEYRA_FORCE_INLINE void runBoardGroupFallback(
      Float4& re0Ref,Float4& im0Ref,Float4& re1Ref,Float4& im1Ref,
      Float4 tr0,Float4 ti0,Float4 tr1,Float4 ti1,const Float4* in0Src,const Float4* in1Src,bool hasIn,
      const float (&outNow)[outs][2][maxModes],const int (&activeOuts)[outs],int outCount,int k,
      Float4 (&acc)[outs][chunk],int frames) noexcept {
    Float4 re0=re0Ref,im0=im0Ref,re1=re1Ref,im1=im1Ref;
    Float4 re0Buf[chunk],im0Buf[chunk],re1Buf[chunk],im1Buf[chunk];
    if(hasIn){
      for(int s=0;s<frames;++s){
        const Float4 nRe0=math::MulSub(math::MulAdd(in0Src[s],tr0,re0),ti0,im0);im0=math::MulAdd(tr0*im0,ti0,re0);re0=nRe0;
        const Float4 nRe1=math::MulSub(math::MulAdd(in1Src[s],tr1,re1),ti1,im1);im1=math::MulAdd(tr1*im1,ti1,re1);re1=nRe1;
        re0Buf[s]=re0;im0Buf[s]=im0;re1Buf[s]=re1;im1Buf[s]=im1;
      }
    }else{
      for(int s=0;s<frames;++s){
        const Float4 nRe0=math::MulSub(tr0*re0,ti0,im0);im0=math::MulAdd(tr0*im0,ti0,re0);re0=nRe0;
        const Float4 nRe1=math::MulSub(tr1*re1,ti1,im1);im1=math::MulAdd(tr1*im1,ti1,re1);re1=nRe1;
        re0Buf[s]=re0;im0Buf[s]=im0;re1Buf[s]=re1;im1Buf[s]=im1;
      }
    }
    re0Ref=re0;im0Ref=im0;re1Ref=re1;im1Ref=im1;
    int oi=0;
#if (defined(__aarch64__) || defined(_M_ARM64)) && !defined(KEYRA_FORCE_SCALAR)
    for(;oi+3<outCount;oi+=4){
      const int o0=activeOuts[oi],o1=activeOuts[oi+1],o2=activeOuts[oi+2],o3=activeOuts[oi+3];
      const Float4 oRe0_0=Float4::Load(outNow[o0][0]+k),oIm0_0=Float4::Load(outNow[o0][1]+k);
      const Float4 oRe1_0=Float4::Load(outNow[o0][0]+k+4),oIm1_0=Float4::Load(outNow[o0][1]+k+4);
      const Float4 oRe0_1=Float4::Load(outNow[o1][0]+k),oIm0_1=Float4::Load(outNow[o1][1]+k);
      const Float4 oRe1_1=Float4::Load(outNow[o1][0]+k+4),oIm1_1=Float4::Load(outNow[o1][1]+k+4);
      const Float4 oRe0_2=Float4::Load(outNow[o2][0]+k),oIm0_2=Float4::Load(outNow[o2][1]+k);
      const Float4 oRe1_2=Float4::Load(outNow[o2][0]+k+4),oIm1_2=Float4::Load(outNow[o2][1]+k+4);
      const Float4 oRe0_3=Float4::Load(outNow[o3][0]+k),oIm0_3=Float4::Load(outNow[o3][1]+k);
      const Float4 oRe1_3=Float4::Load(outNow[o3][0]+k+4),oIm1_3=Float4::Load(outNow[o3][1]+k+4);
      for(int s=0;s<frames;++s){
        const Float4 r0=re0Buf[s],i0=im0Buf[s],r1=re1Buf[s],i1=im1Buf[s];
        Float4 a0=first?(oRe0_0*r0):math::MulAdd(acc[oi][s],oRe0_0,r0);
        Float4 a1=first?(oRe0_1*r0):math::MulAdd(acc[oi+1][s],oRe0_1,r0);
        Float4 a2=first?(oRe0_2*r0):math::MulAdd(acc[oi+2][s],oRe0_2,r0);
        Float4 a3=first?(oRe0_3*r0):math::MulAdd(acc[oi+3][s],oRe0_3,r0);
        a0=math::MulAdd(a0,oIm0_0,i0);a1=math::MulAdd(a1,oIm0_1,i0);
        a2=math::MulAdd(a2,oIm0_2,i0);a3=math::MulAdd(a3,oIm0_3,i0);
        a0=math::MulAdd(a0,oRe1_0,r1);a1=math::MulAdd(a1,oRe1_1,r1);
        a2=math::MulAdd(a2,oRe1_2,r1);a3=math::MulAdd(a3,oRe1_3,r1);
        acc[oi][s]=math::MulAdd(a0,oIm1_0,i1);acc[oi+1][s]=math::MulAdd(a1,oIm1_1,i1);
        acc[oi+2][s]=math::MulAdd(a2,oIm1_2,i1);acc[oi+3][s]=math::MulAdd(a3,oIm1_3,i1);
      }
    }
#endif
    for(;oi+1<outCount;oi+=2){
      const int o0=activeOuts[oi],o1=activeOuts[oi+1];
      const Float4 oRe0_0=Float4::Load(outNow[o0][0]+k),oIm0_0=Float4::Load(outNow[o0][1]+k);
      const Float4 oRe1_0=Float4::Load(outNow[o0][0]+k+4),oIm1_0=Float4::Load(outNow[o0][1]+k+4);
      const Float4 oRe0_1=Float4::Load(outNow[o1][0]+k),oIm0_1=Float4::Load(outNow[o1][1]+k);
      const Float4 oRe1_1=Float4::Load(outNow[o1][0]+k+4),oIm1_1=Float4::Load(outNow[o1][1]+k+4);
      for(int s=0;s<frames;++s){
        const Float4 r0=re0Buf[s],i0=im0Buf[s],r1=re1Buf[s],i1=im1Buf[s];
        Float4 a0=first?(oRe0_0*r0):math::MulAdd(acc[oi][s],oRe0_0,r0);
        Float4 a1=first?(oRe0_1*r0):math::MulAdd(acc[oi+1][s],oRe0_1,r0);
        a0=math::MulAdd(a0,oIm0_0,i0);a1=math::MulAdd(a1,oIm0_1,i0);
        a0=math::MulAdd(a0,oRe1_0,r1);a1=math::MulAdd(a1,oRe1_1,r1);
        acc[oi][s]=math::MulAdd(a0,oIm1_0,i1);acc[oi+1][s]=math::MulAdd(a1,oIm1_1,i1);
      }
    }
    if(oi<outCount){
      const int out=activeOuts[oi];
      const Float4 oRe0=Float4::Load(outNow[out][0]+k),oIm0=Float4::Load(outNow[out][1]+k);
      const Float4 oRe1=Float4::Load(outNow[out][0]+k+4),oIm1=Float4::Load(outNow[out][1]+k+4);
      for(int s=0;s<frames;++s){
        Float4 a=first?(oRe0*re0Buf[s]):math::MulAdd(acc[oi][s],oRe0,re0Buf[s]);
        a=math::MulAdd(a,oIm0,im0Buf[s]);
        a=math::MulAdd(a,oRe1,re1Buf[s]);
        acc[oi][s]=math::MulAdd(a,oIm1,im1Buf[s]);
      }
    }
  }
  void boardPressure(Radiation& path,int firstMic,int endMic,const float (&struck)[points][chunk],
                     const float (&answered)[points][chunk],const float (&answeredHf)[points][chunk],
                     const float (&rim)[points+1][chunk],bool rimmed,const bool (&heard)[micCount],const float (*roomAir)[chunk],int frames,
                     Float4 (*saveRimIn)[2][chunk]=nullptr,bool* saveRimHasIn=nullptr,
                     const Float4 (*baseRimIn)[2][chunk]=nullptr,bool baseRimHasIn=false) noexcept {
    // Stage 1 (per-sample): prepare shadow-padded delay rings, beside continuum,
    // 16-line HF FDN, and compact nonzero rim/bridge force streams across this chunk.
    // Rim forces are fader-independent and can be shared bit-exact across diverged stems
    // before adding each receiver's bridge forces in the exact same float32 order.
    float pushBuf[points][chunk];
    int pushIdx[2*points+1]{};
    const float* pushVal[2*points+1]{};
    int rimCount=0,totalCount=0;
    if(!baseRimIn&&rimmed){
      for(int p=0;p<=points;++p){
        bool any=false;
        for(int s=0;s<frames;++s){
          if(rim[p][s]!=0.f){any=true;break;}
        }
        if(any){pushIdx[totalCount]=points+p;pushVal[totalCount]=rim[p];++totalCount;}
      }
      rimCount=totalCount;
    }
    for(int p=0;p<points;++p){
      bool any=false;
      for(int s=0;s<frames;++s){
        const float f=struck[p][s]+answered[p][s];
        pushBuf[p][s]=f;
        if(f!=0.f)any=true;
      }
      if(any){pushIdx[totalCount]=p;pushVal[totalCount]=pushBuf[p];++totalCount;}
    }
    // Only the bass bridge feeds the extra LF path. If its dry input has
    // been zero for a whole delay ring, omit the zero tap products. The
    // LF filters below still run until their own states have cleared.
    path.bassHistory=std::max(0,path.bassHistory-frames);
    for(int p=ribbed::kTreblePoints;p<points;++p){
      if(chunkMagBitsExceed(struck[p],frames,0u)){path.bassHistory=lineSpan+chunk;break;}
    }
    const int bridgeCount=totalCount-rimCount;
    const int* bridgeIdx=pushIdx+rimCount;
    const float* const* bridgeVal=pushVal+rimCount;
    int activeOuts[outs]{},outCount=0;
    for(int m=firstMic;m<endMic;++m)if(heard[m]){
      activeOuts[outCount++]=2*m;
      if(m!=micTube)activeOuts[outCount++]=2*m+1;
    }
    activeOuts[outCount++]=roomOut;
    activeOuts[outCount++]=roomOut+1;
    static_assert(points%2==0,"Stage 1 unrolls points in pairs");
    {
      double hfZoneSum[hfZones][chunk]{};
      {
        const BiquadCoeffsTwo hp0(hpCoeffs[0]),hp1(hpCoeffs[1]),hp2(hpCoeffs[2]),bhp(besideHpCoeffs);
        const Double2 lpB0=Double2::Splat(besideLpB0),lpTop=Double2::Splat(besideLpTop);
        const float (*zw)[hfZones]=table->hfZoneWeight;
        for(int p=0;p<points;p+=2){
          BiquadStateTwo s0=BiquadStateTwo::pack(path.highpass[p][0],path.highpass[p+1][0]);
          BiquadStateTwo s1=BiquadStateTwo::pack(path.highpass[p][1],path.highpass[p+1][1]);
          BiquadStateTwo s2=BiquadStateTwo::pack(path.highpass[p][2],path.highpass[p+1][2]);
          BiquadStateTwo sb=BiquadStateTwo::pack(path.besideHp[p],path.besideHp[p+1]);
          Double2 lp=Double2::Of(path.besideLp[p],path.besideLp[p+1]);
          float* lnP=path.lineRow(p)+lineAt,*lnQ=path.lineRow(p+1)+lineAt;
          float* lbP=path.lineBesideRow(p,besideStride)+besideAt,*lbQ=path.lineBesideRow(p+1,besideStride)+besideAt;
          const double w0a=zw[p][0],w0b=zw[p+1][0];
          const double w1a=zw[p][1],w1b=zw[p+1][1];
          const double w2a=zw[p][2],w2b=zw[p+1][2];
          if(p<6){
            runStage1aZone<0>(hp0,hp1,hp2,bhp,lpB0,lpTop,s0,s1,s2,sb,lp,
                               pushBuf[p],pushBuf[p+1],struck[p],struck[p+1],answeredHf[p],answeredHf[p+1],
                               lnP,lnQ,lbP,lbQ,nullptr,nullptr,hfZoneSum,w0a,w0b,w1a,w1b,w2a,w2b,frames);
          }else if(p<12){
            runStage1aZone<1>(hp0,hp1,hp2,bhp,lpB0,lpTop,s0,s1,s2,sb,lp,
                               pushBuf[p],pushBuf[p+1],struck[p],struck[p+1],answeredHf[p],answeredHf[p+1],
                               lnP,lnQ,lbP,lbQ,nullptr,nullptr,hfZoneSum,w0a,w0b,w1a,w1b,w2a,w2b,frames);
          }else{
            float* lsP=path.lineStruckRow(p-ribbed::kTreblePoints)+lineAt;
            float* lsQ=path.lineStruckRow(p+1-ribbed::kTreblePoints)+lineAt;
            runStage1aZone<2>(hp0,hp1,hp2,bhp,lpB0,lpTop,s0,s1,s2,sb,lp,
                               pushBuf[p],pushBuf[p+1],struck[p],struck[p+1],answeredHf[p],answeredHf[p+1],
                               lnP,lnQ,lbP,lbQ,lsP,lsQ,hfZoneSum,w0a,w0b,w1a,w1b,w2a,w2b,frames);
            syncRingShadow(path.lineStruckRow(p-ribbed::kTreblePoints),lineAt,frames,lineSpan);
            syncRingShadow(path.lineStruckRow(p+1-ribbed::kTreblePoints),lineAt,frames,lineSpan);
          }
          syncRingShadow(path.lineRow(p),lineAt,frames,lineSpan);
          syncRingShadow(path.lineRow(p+1),lineAt,frames,lineSpan);
          syncRingShadow(path.lineBesideRow(p,besideStride),besideAt,frames,besideSpan);
          syncRingShadow(path.lineBesideRow(p+1,besideStride),besideAt,frames,besideSpan);
          s0.unpack(path.highpass[p][0],path.highpass[p+1][0]);
          s1.unpack(path.highpass[p][1],path.highpass[p+1][1]);
          s2.unpack(path.highpass[p][2],path.highpass[p+1][2]);
          sb.unpack(path.besideHp[p],path.besideHp[p+1]);
          path.besideLp[p]=lp[0];path.besideLp[p+1]=lp[1];
        }
      }
      Float4 hfFedBuf[chunk];
      {
        const BiquadCoeffsTwo hfi0(hpCoeffs[0]),hfi1(hpCoeffs[1]);
        BiquadStateTwo s01_0=BiquadStateTwo::pack(path.hfInputHp[0][0],path.hfInputHp[1][0]);
        BiquadStateTwo s01_1=BiquadStateTwo::pack(path.hfInputHp[0][1],path.hfInputHp[1][1]);
        BiquadStateTwo s23_0=BiquadStateTwo::pack(path.hfInputHp[2][0],path.hfInputHp[3][0]);
        BiquadStateTwo s23_1=BiquadStateTwo::pack(path.hfInputHp[2][1],path.hfInputHp[3][1]);
        for(int s=0;s<frames;++s){
          const Double2 f01=runBiquadTwo(hfi1,s01_1,runBiquadTwo(hfi0,s01_0,Double2::Of(hfZoneSum[0][s],hfZoneSum[1][s])));
          const Double2 f23=runBiquadTwo(hfi1,s23_1,runBiquadTwo(hfi0,s23_0,Double2::Of(hfZoneSum[2][s],hfZoneSum[3][s])));
          hfFedBuf[s]=Float4::Of(static_cast<float>(f01[0]),static_cast<float>(f01[1]),
                                 static_cast<float>(f23[0]),static_cast<float>(f23[1]));
        }
        s01_0.unpack(path.hfInputHp[0][0],path.hfInputHp[1][0]);
        s01_1.unpack(path.hfInputHp[0][1],path.hfInputHp[1][1]);
        s23_0.unpack(path.hfInputHp[2][0],path.hfInputHp[3][0]);
        s23_1.unpack(path.hfInputHp[2][1],path.hfInputHp[3][1]);
      }
      Float4 back4Buf[chunk][hfLinesPerZone];
      {
        const Float4 hfA1_4=Float4::Splat(hfA1),c92=Float4::Splat(.92f),c04=Float4::Splat(.04f);
        const Float4 inSign4[hfLinesPerZone]{
          Float4::Splat(.5f*hfInSign[0]),Float4::Splat(.5f*hfInSign[1]),
          Float4::Splat(.5f*hfInSign[2]),Float4::Splat(.5f*hfInSign[3])
        };
        constexpr int hfMask=hfRingSize-1;
        if(hfMinDelay>=frames){
          for(int k=0;k<hfLinesPerZone;++k){
            Float4 hIn=Float4::Load(path.hfIn[k]),hSt=Float4::Load(path.hfState[k]);
            Float4 pIn=Float4::Load(path.hfPartIn[k]),pOut=Float4::Load(path.hfPartOut[k]);
            const Float4 b0=Float4::Load(hfB0Kz[k]),b1=Float4::Load(hfB1Kz[k]),part=Float4::Load(hfPartKz[k]);
            // The line's part of a sample: y = last x + part (x - last y).
            const auto delayPart=[&](Float4 x) noexcept {const Float4 y=math::MulAdd(pIn,part,x-pOut);pIn=x;pOut=y;return y;};
            const float* r0=path.hfRing[k][0]+((hfAt-hfDelayKz[k][0])&hfMask);
            const float* r1=path.hfRing[k][1]+((hfAt-hfDelayKz[k][1])&hfMask);
            const float* r2=path.hfRing[k][2]+((hfAt-hfDelayKz[k][2])&hfMask);
            const float* r3=path.hfRing[k][3]+((hfAt-hfDelayKz[k][3])&hfMask);
            int s=0;
            for(;s+4<=frames;s+=4){
              Float4 x0=Float4::Load(r0+s),x1=Float4::Load(r1+s),x2=Float4::Load(r2+s),x3=Float4::Load(r3+s);
              math::Transpose4x4(x0,x1,x2,x3);
              x0=delayPart(x0);x1=delayPart(x1);x2=delayPart(x2);x3=delayPart(x3);
              const Float4 bk0=math::MulSub(math::MulAdd(b0*x0,b1,hIn),hfA1_4,hSt);hIn=x0;hSt=bk0;back4Buf[s][k]=bk0;
              const Float4 bk1=math::MulSub(math::MulAdd(b0*x1,b1,hIn),hfA1_4,hSt);hIn=x1;hSt=bk1;back4Buf[s+1][k]=bk1;
              const Float4 bk2=math::MulSub(math::MulAdd(b0*x2,b1,hIn),hfA1_4,hSt);hIn=x2;hSt=bk2;back4Buf[s+2][k]=bk2;
              const Float4 bk3=math::MulSub(math::MulAdd(b0*x3,b1,hIn),hfA1_4,hSt);hIn=x3;hSt=bk3;back4Buf[s+3][k]=bk3;
            }
            for(;s<frames;++s){
              const Float4 x=delayPart(Float4::Of(r0[s],r1[s],r2[s],r3[s]));
              const Float4 bk=math::MulSub(math::MulAdd(b0*x,b1,hIn),hfA1_4,hSt);
              hIn=x;hSt=bk;back4Buf[s][k]=bk;
            }
            hIn.Store(path.hfIn[k]);hSt.Store(path.hfState[k]);pIn.Store(path.hfPartIn[k]);pOut.Store(path.hfPartOut[k]);
          }
          int s=0;
          for(;s+4<=frames;s+=4){
            Float4 wr4[hfLinesPerZone][4];
            for(int i=0;i<4;++i){
              const Float4* bk=back4Buf[s+i];
              const Float4 hfFed4=hfFedBuf[s+i];
              Float4 h[hfLinesPerZone]{bk[0],bk[1],bk[2],bk[3]};
              math::Hadamard4(h[0],h[1],h[2],h[3]);
              for(int k=0;k<hfLinesPerZone;++k){
                const Float4 hk=h[k];
                const Float4 prev4=Float4::Of(hk[0],hk[0],hk[1],hk[2]);
                const Float4 next4=Float4::Of(hk[1],hk[2],hk[3],hk[3]);
                const Float4 mixed=math::MulAdd(math::MulAdd(hk*c92,c04,prev4),c04,next4);
                wr4[k][i]=math::MulAdd(mixed,hfFed4,inSign4[k]);
              }
            }
            for(int k=0;k<hfLinesPerZone;++k){
              math::Transpose4x4(wr4[k][0],wr4[k][1],wr4[k][2],wr4[k][3]);
              for(int z=0;z<hfZones;++z)wr4[k][z].Store(path.hfRing[k][z]+hfAt+s);
            }
          }
          for(;s<frames;++s){
            const Float4* bk=back4Buf[s];
            const Float4 hfFed4=hfFedBuf[s];
            Float4 h[hfLinesPerZone]{bk[0],bk[1],bk[2],bk[3]};
            math::Hadamard4(h[0],h[1],h[2],h[3]);
            for(int k=0;k<hfLinesPerZone;++k){
              const Float4 hk=h[k];
              const Float4 prev4=Float4::Of(hk[0],hk[0],hk[1],hk[2]);
              const Float4 next4=Float4::Of(hk[1],hk[2],hk[3],hk[3]);
              const Float4 mixed=math::MulAdd(math::MulAdd(hk*c92,c04,prev4),c04,next4);
              const Float4 wr=math::MulAdd(mixed,hfFed4,inSign4[k]);
              for(int z=0;z<hfZones;++z)path.hfRing[k][z][hfAt+s]=wr[z];
            }
          }
#if defined(__clang__)
#pragma clang loop unroll(disable)
#endif
          for(int k=0;k<hfLinesPerZone;++k)
            for(int z=0;z<hfZones;++z)
              syncRingShadow(path.hfRing[k][z],hfAt,frames,hfRingSize);
        }else{
          Float4 hfIn4[hfLinesPerZone]{Float4::Load(path.hfIn[0]),Float4::Load(path.hfIn[1]),Float4::Load(path.hfIn[2]),Float4::Load(path.hfIn[3])};
          Float4 hfSt4[hfLinesPerZone]{Float4::Load(path.hfState[0]),Float4::Load(path.hfState[1]),Float4::Load(path.hfState[2]),Float4::Load(path.hfState[3])};
          const Float4 hfB0_4[hfLinesPerZone]{Float4::Load(hfB0Kz[0]),Float4::Load(hfB0Kz[1]),Float4::Load(hfB0Kz[2]),Float4::Load(hfB0Kz[3])};
          const Float4 hfB1_4[hfLinesPerZone]{Float4::Load(hfB1Kz[0]),Float4::Load(hfB1Kz[1]),Float4::Load(hfB1Kz[2]),Float4::Load(hfB1Kz[3])};
          const Float4 hfPart4[hfLinesPerZone]{Float4::Load(hfPartKz[0]),Float4::Load(hfPartKz[1]),Float4::Load(hfPartKz[2]),Float4::Load(hfPartKz[3])};
          Float4 hfPartIn4[hfLinesPerZone]{Float4::Load(path.hfPartIn[0]),Float4::Load(path.hfPartIn[1]),Float4::Load(path.hfPartIn[2]),Float4::Load(path.hfPartIn[3])};
          Float4 hfPartOut4[hfLinesPerZone]{Float4::Load(path.hfPartOut[0]),Float4::Load(path.hfPartOut[1]),Float4::Load(path.hfPartOut[2]),Float4::Load(path.hfPartOut[3])};
          const auto delayPart=[&](int k,Float4 x) noexcept {const Float4 y=math::MulAdd(hfPartIn4[k],hfPart4[k],x-hfPartOut4[k]);hfPartIn4[k]=x;hfPartOut4[k]=y;return y;};
          const int d00=hfDelayKz[0][0],d01=hfDelayKz[0][1],d02=hfDelayKz[0][2],d03=hfDelayKz[0][3];
          const int d10=hfDelayKz[1][0],d11=hfDelayKz[1][1],d12=hfDelayKz[1][2],d13=hfDelayKz[1][3];
          const int d20=hfDelayKz[2][0],d21=hfDelayKz[2][1],d22=hfDelayKz[2][2],d23=hfDelayKz[2][3];
          const int d30=hfDelayKz[3][0],d31=hfDelayKz[3][1],d32=hfDelayKz[3][2],d33=hfDelayKz[3][3];
          for(int s=0;s<frames;++s){
            const int pos=hfAt+s,wPos=pos&hfMask;
            Float4 back4[hfLinesPerZone];
            {
              const Float4 x0=delayPart(0,Float4::Of(path.hfRing[0][0][(pos-d00)&hfMask],path.hfRing[0][1][(pos-d01)&hfMask],
                                       path.hfRing[0][2][(pos-d02)&hfMask],path.hfRing[0][3][(pos-d03)&hfMask]));
              back4[0]=math::MulSub(math::MulAdd(hfB0_4[0]*x0,hfB1_4[0],hfIn4[0]),hfA1_4,hfSt4[0]);
              hfIn4[0]=x0;hfSt4[0]=back4[0];
              const Float4 x1=delayPart(1,Float4::Of(path.hfRing[1][0][(pos-d10)&hfMask],path.hfRing[1][1][(pos-d11)&hfMask],
                                       path.hfRing[1][2][(pos-d12)&hfMask],path.hfRing[1][3][(pos-d13)&hfMask]));
              back4[1]=math::MulSub(math::MulAdd(hfB0_4[1]*x1,hfB1_4[1],hfIn4[1]),hfA1_4,hfSt4[1]);
              hfIn4[1]=x1;hfSt4[1]=back4[1];
              const Float4 x2=delayPart(2,Float4::Of(path.hfRing[2][0][(pos-d20)&hfMask],path.hfRing[2][1][(pos-d21)&hfMask],
                                       path.hfRing[2][2][(pos-d22)&hfMask],path.hfRing[2][3][(pos-d23)&hfMask]));
              back4[2]=math::MulSub(math::MulAdd(hfB0_4[2]*x2,hfB1_4[2],hfIn4[2]),hfA1_4,hfSt4[2]);
              hfIn4[2]=x2;hfSt4[2]=back4[2];
              const Float4 x3=delayPart(3,Float4::Of(path.hfRing[3][0][(pos-d30)&hfMask],path.hfRing[3][1][(pos-d31)&hfMask],
                                       path.hfRing[3][2][(pos-d32)&hfMask],path.hfRing[3][3][(pos-d33)&hfMask]));
              back4[3]=math::MulSub(math::MulAdd(hfB0_4[3]*x3,hfB1_4[3],hfIn4[3]),hfA1_4,hfSt4[3]);
              hfIn4[3]=x3;hfSt4[3]=back4[3];
            }
            back4Buf[s][0]=back4[0];back4Buf[s][1]=back4[1];back4Buf[s][2]=back4[2];back4Buf[s][3]=back4[3];
            const Float4 hfFed4=hfFedBuf[s];
            Float4 h[hfLinesPerZone]{back4[0],back4[1],back4[2],back4[3]};
            math::Hadamard4(h[0],h[1],h[2],h[3]);
            for(int k=0;k<hfLinesPerZone;++k){
              const Float4 hk=h[k];
              const Float4 prev4=Float4::Of(hk[0],hk[0],hk[1],hk[2]);
              const Float4 next4=Float4::Of(hk[1],hk[2],hk[3],hk[3]);
              const Float4 mixed=math::MulAdd(math::MulAdd(hk*c92,c04,prev4),c04,next4);
              const Float4 wr=math::MulAdd(mixed,hfFed4,inSign4[k]);
              for(int z=0;z<hfZones;++z)path.hfRing[k][z][wPos]=wr[z];
            }
          }
          for(int k=0;k<hfLinesPerZone;++k){hfIn4[k].Store(path.hfIn[k]);hfSt4[k].Store(path.hfState[k]);hfPartIn4[k].Store(path.hfPartIn[k]);hfPartOut4[k].Store(path.hfPartOut[k]);}
#if defined(__clang__)
#pragma clang loop unroll(disable)
#endif
          for(int k=0;k<hfLinesPerZone;++k){
            for(int z=0;z<hfZones;++z){
              float* ring=path.hfRing[k][z];
              if(hfAt+frames>hfRingSize){
                const int over=hfAt+frames-hfRingSize;
                std::copy_n(ring,over,ring+hfRingSize);
              }else if(hfAt<chunk){
                const int end=std::min(chunk,hfAt+frames);
                std::copy_n(ring+hfAt,end-hfAt,ring+hfRingSize+hfAt);
              }
            }
          }
        }
      }
      for(int oi=0;oi<outCount;++oi){
        const int out=activeOuts[oi];
        const Float4 w0=Float4::Load(hfWeightedSignKz[out][0]),w1=Float4::Load(hfWeightedSignKz[out][1]);
        const Float4 w2=Float4::Load(hfWeightedSignKz[out][2]),w3=Float4::Load(hfWeightedSignKz[out][3]);
        float* pr=path.pressure[out];
        for(int s=0;s<frames;++s){
          const Float4* b=back4Buf[s];
          Float4 tot4=math::MulAdd(math::MulAdd(w0*b[0],w1,b[1]),w2,b[2]);
          tot4=math::MulAdd(tot4,w3,b[3]);
          pr[s]=hfPowerNorm*((tot4[0]+tot4[1])+(tot4[2]+tot4[3]));
        }
      }
    }
    // Stage 2 (mode-outer SIMD): register-accumulated GEMM into
    // packed boardPushK[group][source][8] so inner mode recurrence stays branchless.
    if(saveRimHasIn)*saveRimHasIn=(rimCount>0);
    const bool useBaseRim=(baseRimIn!=nullptr)&&baseRimHasIn;
    const bool hasRim=useBaseRim||(!baseRimIn&&rimCount>0);
    const bool hasIn=(bridgeCount>0)||hasRim;
    Float4 acc[outs][chunk];
    const int groups=modesUp8/8;
    for(int g=0;g<groups;++g){
      const int k=8*g;
      Float4 in0Buf[chunk],in1Buf[chunk];
      const Float4* in0Src=nullptr,*in1Src=nullptr;
      const auto& wGroup=boardPushK[g];
      if(saveRimIn||baseRimIn){
        const Float4* rim0=nullptr,*rim1=nullptr;
        if(saveRimIn){
          if(rimCount>0){
            gemmPush(wGroup,pushIdx,pushVal,rimCount,frames,nullptr,nullptr,saveRimIn[g][0],saveRimIn[g][1]);
            rim0=saveRimIn[g][0];rim1=saveRimIn[g][1];
          }
        }else if(useBaseRim){
          rim0=baseRimIn[g][0];rim1=baseRimIn[g][1];
        }
        if(bridgeCount>0){
          if(bridgeCount==points)gemmPushAllBridge(wGroup,pushBuf,frames,rim0,rim1,in0Buf,in1Buf);
          else gemmPush(wGroup,bridgeIdx,bridgeVal,bridgeCount,frames,rim0,rim1,in0Buf,in1Buf);
          in0Src=in0Buf;in1Src=in1Buf;
        }else{
          in0Src=rim0;in1Src=rim1;
        }
      }else if(totalCount>0){
        if(rimCount==0&&bridgeCount==points)gemmPushAllBridge(wGroup,pushBuf,frames,nullptr,nullptr,in0Buf,in1Buf);
        else gemmPush(wGroup,pushIdx,pushVal,totalCount,frames,nullptr,nullptr,in0Buf,in1Buf);
        in0Src=in0Buf;in1Src=in1Buf;
      }
      Float4 re0=Float4::Load(path.boardRe+k),im0=Float4::Load(path.boardIm+k);
      Float4 re1=Float4::Load(path.boardRe+k+4),im1=Float4::Load(path.boardIm+k+4);
      const Float4 tr0=Float4::Load(boardTurnRe+k),ti0=Float4::Load(boardTurnIm+k);
      const Float4 tr1=Float4::Load(boardTurnRe+k+4),ti1=Float4::Load(boardTurnIm+k+4);
#if (defined(__aarch64__) || defined(_M_ARM64)) && !defined(KEYRA_FORCE_SCALAR)
      if(outCount==4){
        if(g==0)runBoardGroup4<true>(re0,im0,re1,im1,tr0,ti0,tr1,ti1,in0Src,in1Src,hasIn,outNow,activeOuts,k,acc,frames);
        else runBoardGroup4<false>(re0,im0,re1,im1,tr0,ti0,tr1,ti1,in0Src,in1Src,hasIn,outNow,activeOuts,k,acc,frames);
      }else if(outCount==3){
        if(g==0)runBoardGroup3<true>(re0,im0,re1,im1,tr0,ti0,tr1,ti1,in0Src,in1Src,hasIn,outNow,activeOuts,k,acc,frames);
        else runBoardGroup3<false>(re0,im0,re1,im1,tr0,ti0,tr1,ti1,in0Src,in1Src,hasIn,outNow,activeOuts,k,acc,frames);
      }else
#endif
      {
        if(g==0)runBoardGroupFallback<true>(re0,im0,re1,im1,tr0,ti0,tr1,ti1,in0Src,in1Src,hasIn,outNow,activeOuts,outCount,k,acc,frames);
        else runBoardGroupFallback<false>(re0,im0,re1,im1,tr0,ti0,tr1,ti1,in0Src,in1Src,hasIn,outNow,activeOuts,outCount,k,acc,frames);
      }
      re0.Store(path.boardRe+k);im0.Store(path.boardIm+k);
      re1.Store(path.boardRe+k+4);im1.Store(path.boardIm+k+4);
    }
    if(groups>0){
      for(int oi=0;oi<outCount;++oi){
        const int out=activeOuts[oi];
        for(int s=0;s<frames;++s){
          const Float4 a=acc[oi][s];
          path.pressure[out][s]+=((a[0]+a[1])+(a[2]+a[3]));
        }
      }
    }
    for(int m=firstMic;m<endMic;++m)if(heard[m]){
      if(m==micTube){
        addArrivals(path,2*m,frames);
        std::copy_n(path.pressure[2*m],frames,path.pressure[2*m+1]);
      }else{
        addArrivalsPair(path,2*m,2*m+1,frames);
      }
    }
    addArrivalsPair(path,roomOut,roomOut+1,frames);
    if(roomAir){
      for(int s=0;s<frames;++s){
        path.pressure[roomOut][s]+=roomAir[0][s];
        path.pressure[roomOut+1][s]+=roomAir[1][s];
      }
    }
  }
  bool runMechBoardState(const float (&mechRim)[points+1][chunk],bool mechRimmed,
                         float (&boardRe)[maxModes],float (&boardIm)[maxModes],bool& boardActive,
                         float (&outL)[chunk],float (&outR)[chunk],int frames) noexcept {
    std::fill_n(outL,frames,0.f);
    std::fill_n(outR,frames,0.f);
    if(!mechRimmed&&!boardActive)return false;
    if(mechRimmed)boardActive=true;
    int pushIdx[points+1]{};
    const float* pushVal[points+1]{};
    int rimCount=0;
    if(mechRimmed){
      for(int p=0;p<=points;++p){
        bool any=false;
        for(int s=0;s<frames;++s){if(mechRim[p][s]!=0.f){any=true;break;}}
        if(any){pushIdx[rimCount]=points+p;pushVal[rimCount]=mechRim[p];++rimCount;}
      }
    }
    const bool hasIn=rimCount>0;
    int activeOuts[outs]{};
    activeOuts[0]=0;activeOuts[1]=1;
    Float4 acc[outs][chunk];
    const int groups=modesUp8/8;
    for(int g=0;g<groups;++g){
      const int k=8*g;
      Float4 in0Buf[chunk],in1Buf[chunk];
      const Float4* in0Src=nullptr,*in1Src=nullptr;
      if(hasIn){
        gemmPush(boardPushK[g],pushIdx,pushVal,rimCount,frames,nullptr,nullptr,in0Buf,in1Buf);
        in0Src=in0Buf;in1Src=in1Buf;
      }
      Float4 re0=Float4::Load(boardRe+k),im0=Float4::Load(boardIm+k);
      Float4 re1=Float4::Load(boardRe+k+4),im1=Float4::Load(boardIm+k+4);
      const Float4 tr0=Float4::Load(boardTurnRe+k),ti0=Float4::Load(boardTurnIm+k);
      const Float4 tr1=Float4::Load(boardTurnRe+k+4),ti1=Float4::Load(boardTurnIm+k+4);
      if(g==0)runBoardGroupFallback<true>(re0,im0,re1,im1,tr0,ti0,tr1,ti1,in0Src,in1Src,hasIn,outNow,activeOuts,2,k,acc,frames);
      else runBoardGroupFallback<false>(re0,im0,re1,im1,tr0,ti0,tr1,ti1,in0Src,in1Src,hasIn,outNow,activeOuts,2,k,acc,frames);
      re0.Store(boardRe+k);im0.Store(boardIm+k);
      re1.Store(boardRe+k+4);im1.Store(boardIm+k+4);
    }
    if(groups>0){
      for(int s=0;s<frames;++s){
        const Float4 a=acc[0][s],b=acc[1][s];
        outL[s]=((a[0]+a[1])+(a[2]+a[3]));
        outR[s]=((b[0]+b[1])+(b[2]+b[3]));
      }
    }
    return true;
  }
  bool runMechBoard(const float (&mechRim)[points+1][chunk],bool mechRimmed,
                    float (&outL)[chunk],float (&outR)[chunk],int frames) noexcept {
    return runMechBoardState(mechRim,mechRimmed,mechBoardRe,mechBoardIm,mechBoardActive,outL,outR,frames);
  }
  static_assert(chunk%8==0,"half chunks must be a whole number of SIMD vectors");
  static KEYRA_FORCE_INLINE Float4 shift1(Float4 a,Float4 b) noexcept {
#if defined(PROTOCODUSDSP_VECTOR_LANES) && defined(__clang__)
    return {__builtin_shufflevector(a.v,b.v,1,2,3,4)};
#else
    return Float4::Of(a[1],a[2],a[3],b[0]);
#endif
  }
  template<int vectors>
  static KEYRA_FORCE_INLINE void mulAddChunk(Float4 (&dst)[vectors],const float* src,float g) noexcept {
    const Float4 gv=Float4::Splat(g);
    for(int i=0;i<vectors;++i)dst[i]=math::MulAdd(dst[i],gv,Float4::Load(src+4*i));
  }
  template<int vectors>
  static KEYRA_FORCE_INLINE void mulAddAdjChunk(Float4 (&dst)[vectors],const float* src,float gHi,float gLo) noexcept {
    const Float4 gh=Float4::Splat(gHi),gl=Float4::Splat(gLo);
    Float4 cur=Float4::Load(src);
    for(int i=0;i<vectors-1;++i){
      const Float4 nxt=Float4::Load(src+4*(i+1));
      const Float4 lo=shift1(cur,nxt);
      dst[i]=math::MulAdd(math::MulAdd(dst[i],gh,cur),gl,lo);
      cur=nxt;
    }
    const Float4 tail=Float4::Of(src[4*vectors],0.f,0.f,0.f);
    const Float4 lo=shift1(cur,tail);
    dst[vectors-1]=math::MulAdd(math::MulAdd(dst[vectors-1],gh,cur),gl,lo);
  }
  template<int vectors>
  static KEYRA_FORCE_INLINE void mulAddDualAdjChunk(
      Float4 (&dst0)[vectors],Float4 (&dst1)[vectors],const float* src,
      float gHi0,float gLo0,float gHi1,float gLo1) noexcept {
    const Float4 gh0=Float4::Splat(gHi0),gl0=Float4::Splat(gLo0);
    const Float4 gh1=Float4::Splat(gHi1),gl1=Float4::Splat(gLo1);
    Float4 cur=Float4::Load(src);
    for(int i=0;i<vectors-1;++i){
      const Float4 nxt=Float4::Load(src+4*(i+1));
      const Float4 lo=shift1(cur,nxt);
      dst0[i]=math::MulAdd(math::MulAdd(dst0[i],gh0,cur),gl0,lo);
      dst1[i]=math::MulAdd(math::MulAdd(dst1[i],gh1,cur),gl1,lo);
      cur=nxt;
    }
    const Float4 tail=Float4::Of(src[4*vectors],0.f,0.f,0.f);
    const Float4 lo=shift1(cur,tail);
    dst0[vectors-1]=math::MulAdd(math::MulAdd(dst0[vectors-1],gh0,cur),gl0,lo);
    dst1[vectors-1]=math::MulAdd(math::MulAdd(dst1[vectors-1],gh1,cur),gl1,lo);
  }
  static int collectPointTaps(const Tap* src,int n,int p,Tap (&dst)[pointTaps]) noexcept {
    int count=0;
    for(int i=0;i<n;++i)if(src[i].point==p)dst[count++]=src[i];
    std::sort(dst,dst+count,[](const Tap& a,const Tap& b){return a.delay<b.delay;});
    int write=0;
    for(int i=0;i<count;++i){
      if(write>0&&dst[write-1].delay==dst[i].delay)dst[write-1].gain+=dst[i].gain;
      else dst[write++]=dst[i];
    }
    int finalCount=0;
    for(int i=0;i<write;++i)if(dst[i].gain!=0.f)dst[finalCount++]=dst[i];
    return finalCount;
  }
  void buildTapPlans() noexcept {
    const int maxMainDelay=lineSize-1,maxBesideDelay=besideSpan-chunk-1;
    for(int out=0;out<outs;++out){
      SinglePlan& sp=singlePlans[out];
      sp.adjMainTreble=sp.adjMainCount=0;
      sp.singleMainTreble=sp.singleMainCount=0;
      sp.adjBesideCount=sp.singleBesideCount=0;
      for(int p=0;p<points;++p){
        Tap loc[pointTaps]{};
        const int n=collectPointTaps(taps[out],tapCount[out],p,loc);
        for(int i=0;i<n;){
          if(i+1<n&&loc[i+1].delay==loc[i].delay+1&&loc[i+1].delay<=maxMainDelay){
            sp.adjMain[sp.adjMainCount++]={p,loc[i+1].pointOffset,loc[i+1].delay,loc[i+1].gain,loc[i].gain};
            i+=2;
          }else{
            sp.singleMain[sp.singleMainCount++]=loc[i++];
          }
        }
        if(p==ribbed::kTreblePoints-1){
          sp.adjMainTreble=sp.adjMainCount;
          sp.singleMainTreble=sp.singleMainCount;
        }
        const int nb=collectPointTaps(tapsBeside[out],tapBesideCount[out],p,loc);
        for(int i=0;i<nb;){
          if(i+1<nb&&loc[i+1].delay==loc[i].delay+1&&loc[i+1].delay<=maxBesideDelay){
            sp.adjBeside[sp.adjBesideCount++]={p,loc[i+1].pointOffset,loc[i+1].delay,loc[i+1].gain,loc[i].gain};
            i+=2;
          }else{
            sp.singleBeside[sp.singleBesideCount++]=loc[i++];
          }
        }
      }
    }
    const auto buildPairList=[](
        const Tap* src0,int count0,const Tap* src1,int count1,int maxDelay,bool isMain,
        SharedTap* shared,int& sharedTreble,int& sharedCount,
        DualAdjTap* dualAdj,int& dualAdjTreble,int& dualAdjCount,
        AdjTap* adj0,int& adj0Treble,int& adj0Count,
        AdjTap* adj1,int& adj1Treble,int& adj1Count,
        Tap* single0,int& single0Treble,int& single0Count,
        Tap* single1,int& single1Treble,int& single1Count){
      sharedTreble=sharedCount=0;
      dualAdjTreble=dualAdjCount=0;
      adj0Treble=adj0Count=0;
      adj1Treble=adj1Count=0;
      single0Treble=single0Count=0;
      single1Treble=single1Count=0;
      const auto findUnused=[](const Tap* arr,int n,const bool* used,int d)->int {
        for(int i=0;i<n;++i)if(!used[i]&&arr[i].delay==d)return i;
        return -1;
      };
      for(int p=0;p<points;++p){
        Tap L[pointTaps]{},R[pointTaps]{};
        const int nL=collectPointTaps(src0,count0,p,L);
        const int nR=collectPointTaps(src1,count1,p,R);
        bool usedL[pointTaps]{},usedR[pointTaps]{};
        int minDelay=0;
        for(;;){
          int d=-1;
          for(int i=0;i<nL;++i)if(!usedL[i]&&L[i].delay>=minDelay&&(d<0||L[i].delay<d))d=L[i].delay;
          for(int i=0;i<nR;++i)if(!usedR[i]&&R[i].delay>=minDelay&&(d<0||R[i].delay<d))d=R[i].delay;
          if(d<0)break;
          const int l0=findUnused(L,nL,usedL,d),r0=findUnused(R,nR,usedR,d);
          const int l1=(d+1<=maxDelay)?findUnused(L,nL,usedL,d+1):-1;
          const int r1=(d+1<=maxDelay)?findUnused(R,nR,usedR,d+1):-1;
          if(l1>=0||r1>=0){
            const int offset=(l0>=0?L[l0].pointOffset:(r0>=0?R[r0].pointOffset:(l1>=0?L[l1].pointOffset:R[r1].pointOffset)));
            const float gLo0=(l0>=0)?L[l0].gain:0.f,gHi0=(l1>=0)?L[l1].gain:0.f;
            const float gLo1=(r0>=0)?R[r0].gain:0.f,gHi1=(r1>=0)?R[r1].gain:0.f;
            const bool hasL=(l0>=0||l1>=0),hasR=(r0>=0||r1>=0);
            if(hasL&&hasR){
              if(l0>=0)usedL[l0]=true;
              if(l1>=0)usedL[l1]=true;
              if(r0>=0)usedR[r0]=true;
              if(r1>=0)usedR[r1]=true;
              dualAdj[dualAdjCount++]={p,offset,d+1,gHi0,gLo0,gHi1,gLo1};
              minDelay=d+2;
            }else if(l0>=0&&l1>=0){
              usedL[l0]=true;usedL[l1]=true;
              adj0[adj0Count++]={p,offset,d+1,gHi0,gLo0};
              minDelay=d+2;
            }else if(r0>=0&&r1>=0){
              usedR[r0]=true;usedR[r1]=true;
              adj1[adj1Count++]={p,offset,d+1,gHi1,gLo1};
              minDelay=d+2;
            }else{
              minDelay=d+1;
            }
          }else if(l0>=0&&r0>=0){
            usedL[l0]=true;usedR[r0]=true;
            shared[sharedCount++]={p,L[l0].pointOffset,d,L[l0].gain,R[r0].gain};
            minDelay=d+1;
          }else{
            minDelay=d+1;
          }
        }
        for(int i=0;i<nL;++i)if(!usedL[i])single0[single0Count++]=L[i];
        for(int i=0;i<nR;++i)if(!usedR[i])single1[single1Count++]=R[i];
        if(isMain&&p==ribbed::kTreblePoints-1){
          sharedTreble=sharedCount;
          dualAdjTreble=dualAdjCount;
          adj0Treble=adj0Count;
          adj1Treble=adj1Count;
          single0Treble=single0Count;
          single1Treble=single1Count;
        }
      }
    };
    for(int m=0;m<=micCount;++m){
      if(m==micTube)continue;
      const int o0=m<micCount?2*m:roomOut,o1=o0+1;
      PairPlan& pp=pairPlans[m];
      buildPairList(taps[o0],tapCount[o0],taps[o1],tapCount[o1],maxMainDelay,true,
                    pp.sharedMain,pp.sharedMainTreble,pp.sharedMainCount,
                    pp.dualAdjMain,pp.dualAdjMainTreble,pp.dualAdjMainCount,
                    pp.adjMain0,pp.adjMain0Treble,pp.adjMain0Count,
                    pp.adjMain1,pp.adjMain1Treble,pp.adjMain1Count,
                    pp.singleMain0,pp.singleMain0Treble,pp.singleMain0Count,
                    pp.singleMain1,pp.singleMain1Treble,pp.singleMain1Count);
      int b0=0,b1=0,b2=0,b3=0,b4=0,b5=0;
      buildPairList(tapsBeside[o0],tapBesideCount[o0],tapsBeside[o1],tapBesideCount[o1],maxBesideDelay,false,
                    pp.sharedBeside,b0,pp.sharedBesideCount,
                    pp.dualAdjBeside,b1,pp.dualAdjBesideCount,
                    pp.adjBeside0,b2,pp.adjBeside0Count,
                    pp.adjBeside1,b3,pp.adjBeside1Count,
                    pp.singleBeside0,b4,pp.singleBeside0Count,
                    pp.singleBeside1,b5,pp.singleBeside1Count);
    }
  }
  // Every ring has a full chunk of shadow space. A short host fragment
  // can use the same contiguous reads and register accumulators as a full
  // chunk. Only the valid output samples reach a stateful filter.
  template<int vectors>
  void addAirArrivalsFixed(float (&pressure)[chunk],int out,const float* ring) const noexcept {
    const int nTaps=airTapCount[out];
    const AirTap* list=airTaps[out];
    Float4 acc[vectors];
    for(int i=0;i<vectors;++i)acc[i]=Float4::Load(pressure+4*i);
    for(int k=0;k<nTaps;++k){
      const AirTap& tap=list[k];
      int read=airAt-tap.delay;
      if(read<0)read+=airSpan;
      mulAddChunk(acc,ring+tap.pointOffset+read,tap.gain);
    }
    for(int i=0;i<vectors;++i)acc[i].Store(pressure+4*i);
  }
  void addAirArrivalsTo(float (&pressure)[chunk],int out,int frames,const float* ring) const noexcept {
    if(frames<=chunk/2)addAirArrivalsFixed<chunk/8>(pressure,out,ring);
    else addAirArrivalsFixed<chunk/4>(pressure,out,ring);
  }
  void addAirArrivals(Radiation& path,int out,int frames) const noexcept {
    addAirArrivalsTo(path.pressure[out],out,frames,airRing);
  }
  template<int vectors>
  KEYRA_FORCE_INLINE void accumArrivalsFixed(Radiation& path,int out,float (&lfBuf)[chunk],bool& anyLf) const noexcept {
    float* pressure=path.pressure[out];
    const SinglePlan& sp=singlePlans[out];
    const float* lfPt=lfPointNow[out];
    const int adjEnd=path.bassHistory?sp.adjMainCount:sp.adjMainTreble;
    const int singleEnd=path.bassHistory?sp.singleMainCount:sp.singleMainTreble;
    {
      Float4 acc[vectors];
      for(int i=0;i<vectors;++i)acc[i]=Float4::Load(pressure+4*i);
      for(int k=0;k<sp.adjMainCount;++k){
        const AdjTap& tap=sp.adjMain[k];
        int read=lineAt-tap.delayHi;
        if(read<0)read+=lineSpan;
        mulAddAdjChunk(acc,path.line+tap.pointOffset+read,tap.gHi,tap.gLo);
      }
      for(int k=0;k<sp.singleMainCount;++k){
        const Tap& tap=sp.singleMain[k];
        int read=lineAt-tap.delay;
        if(read<0)read+=lineSpan;
        mulAddChunk(acc,path.line+tap.pointOffset+read,tap.gain);
      }
      for(int k=0;k<sp.adjBesideCount;++k){
        const AdjTap& tap=sp.adjBeside[k];
        int read=besideAt-tap.delayHi;
        if(read<0)read+=besideSpan;
        mulAddAdjChunk(acc,path.lineBeside+tap.pointOffset+read,tap.gHi,tap.gLo);
      }
      for(int k=0;k<sp.singleBesideCount;++k){
        const Tap& tap=sp.singleBeside[k];
        int read=besideAt-tap.delay;
        if(read<0)read+=besideSpan;
        mulAddChunk(acc,path.lineBeside+tap.pointOffset+read,tap.gain);
      }
      for(int i=0;i<vectors;++i)acc[i].Store(pressure+4*i);
    }
    if(path.bassHistory){
      Float4 lfAcc[vectors]{};
      for(int k=sp.adjMainTreble;k<adjEnd;++k){
        const AdjTap& tap=sp.adjMain[k];
        const float lp=lfPt[tap.point];
        if(lp!=0.f){
          int read=lineAt-tap.delayHi;
          if(read<0)read+=lineSpan;
          mulAddAdjChunk(lfAcc,path.lineStruck+(tap.pointOffset-ribbed::kTreblePoints*lineStride)+read,tap.gHi*lp,tap.gLo*lp);
          anyLf=true;
        }
      }
      for(int k=sp.singleMainTreble;k<singleEnd;++k){
        const Tap& tap=sp.singleMain[k];
        const float lg=tap.gain*lfPt[tap.point];
        if(lg!=0.f){
          int read=lineAt-tap.delay;
          if(read<0)read+=lineSpan;
          mulAddChunk(lfAcc,path.lineStruck+(tap.pointOffset-ribbed::kTreblePoints*lineStride)+read,lg);
          anyLf=true;
        }
      }
      if(anyLf)for(int i=0;i<vectors;++i)lfAcc[i].Store(lfBuf+4*i);
    }
  }
  KEYRA_FORCE_INLINE void accumArrivalsChannel(Radiation& path,int out,int frames,float (&lfBuf)[chunk],bool& anyLf) const noexcept {
    // Air buffers start zeroed. Board pressure is reused, so initialize
    // the unused lanes here before loading the last vector.
    if(frames<chunk)std::fill_n(path.pressure[out]+frames,chunk-frames,0.f);
    if(frames<=chunk/2)accumArrivalsFixed<chunk/8>(path,out,lfBuf,anyLf);
    else accumArrivalsFixed<chunk/4>(path,out,lfBuf,anyLf);
  }
  void addArrivals(Radiation& path,int out,int frames) noexcept {
    float lfBuf[chunk]{};
    bool anyLf=false;
    accumArrivalsChannel(path,out,frames,lfBuf,anyLf);
    BiquadState& lHp=path.lfHp[out],&lLp=path.lfLp[out];
    bool hasLf=(lHp.z1!=0||lHp.z2!=0||lLp.z1!=0||lLp.z2!=0);
    if(!hasLf&&anyLf)for(int s=0;s<frames;++s)if(lfBuf[s]!=0.f){hasLf=true;break;}
    if(hasLf){
      double lfIn[chunk];
      for(int s=0;s<frames;++s)lfIn[s]=static_cast<double>(lfBuf[s]);
      filters::BiquadCascade2 lfStage;
      lfStage.b0=Double2::Of(lfHpCoeffs.b0,lfLpCoeffs.b0);
      lfStage.b1=Double2::Of(lfHpCoeffs.b1,lfLpCoeffs.b1);
      lfStage.b2=Double2::Of(lfHpCoeffs.b2,lfLpCoeffs.b2);
      lfStage.a1=Double2::Of(lfHpCoeffs.a1,lfLpCoeffs.a1);
      lfStage.a2=Double2::Of(lfHpCoeffs.a2,lfLpCoeffs.a2);
      lfStage.z1=Double2::Of(lHp.z1,lLp.z1);
      lfStage.z2=Double2::Of(lHp.z2,lLp.z2);
      lfStage.ProcessBlock(lfIn,lfIn,static_cast<std::size_t>(frames));
      lHp.z1=lfStage.z1[0];lHp.z2=lfStage.z2[0];
      lLp.z1=lfStage.z1[1];lLp.z2=lfStage.z2[1];
      float* pressure=path.pressure[out];
      for(int s=0;s<frames;++s)pressure[s]+=static_cast<float>(lfIn[s]);
    }
  }
  template<int vectors>
  static KEYRA_FORCE_INLINE void runPairRing(
      Float4 (&acc0)[vectors],Float4 (&acc1)[vectors],const float* ring,int at,int span,
      const SharedTap* shared,int sharedCount,
      const DualAdjTap* dualAdj,int dualAdjCount,
      const AdjTap* adj0,int adj0Count,
      const AdjTap* adj1,int adj1Count,
      const Tap* single0,int single0Count,
      const Tap* single1,int single1Count) noexcept {
    for(int k=0;k<sharedCount;++k){
      const SharedTap& tap=shared[k];
      int r=at-tap.delay;
      r=r<0?r+span:r;
      const float* src=ring+tap.pointOffset+r;
      const Float4 g0=Float4::Splat(tap.g0),g1=Float4::Splat(tap.g1);
      for(int i=0;i<vectors;++i){
        const Float4 v=Float4::Load(src+4*i);
        acc0[i]=math::MulAdd(acc0[i],g0,v);
        acc1[i]=math::MulAdd(acc1[i],g1,v);
      }
    }
    if(dualAdjCount>0){
      for(int k=0;k<dualAdjCount;++k){
        const DualAdjTap& tap=dualAdj[k];
        int r=at-tap.delayHi;
        r=r<0?r+span:r;
        mulAddDualAdjChunk(acc0,acc1,ring+tap.pointOffset+r,tap.gHi0,tap.gLo0,tap.gHi1,tap.gLo1);
      }
    }
    if(adj0Count>0){
      for(int k=0;k<adj0Count;++k){
        const AdjTap& tap=adj0[k];
        int r=at-tap.delayHi;
        r=r<0?r+span:r;
        mulAddAdjChunk(acc0,ring+tap.pointOffset+r,tap.gHi,tap.gLo);
      }
    }
    if(adj1Count>0){
      for(int k=0;k<adj1Count;++k){
        const AdjTap& tap=adj1[k];
        int r=at-tap.delayHi;
        r=r<0?r+span:r;
        mulAddAdjChunk(acc1,ring+tap.pointOffset+r,tap.gHi,tap.gLo);
      }
    }
    if(single0Count>0){
      for(int k=0;k<single0Count;++k){
        const Tap& tap=single0[k];
        int r=at-tap.delay;r=r<0?r+span:r;
        mulAddChunk(acc0,ring+tap.pointOffset+r,tap.gain);
      }
    }
    if(single1Count>0){
      for(int k=0;k<single1Count;++k){
        const Tap& tap=single1[k];
        int r=at-tap.delay;r=r<0?r+span:r;
        mulAddChunk(acc1,ring+tap.pointOffset+r,tap.gain);
      }
    }
  }
  template<int vectors>
  void addArrivalsPairFixed(Radiation& path,int pairIdx,int out0,int out1,
                            float (&lfBuf0)[chunk],bool& anyLf0,
                            float (&lfBuf1)[chunk],bool& anyLf1) const noexcept {
    const PairPlan& pp=pairPlans[pairIdx];
    float* p0=path.pressure[out0],*p1=path.pressure[out1];
    {
      Float4 acc0[vectors],acc1[vectors];
      for(int i=0;i<vectors;++i){
        acc0[i]=Float4::Load(p0+4*i);
        acc1[i]=Float4::Load(p1+4*i);
      }
      runPairRing(acc0,acc1,path.line,lineAt,lineSpan,
                  pp.sharedMain,pp.sharedMainCount,
                  pp.dualAdjMain,pp.dualAdjMainCount,
                  pp.adjMain0,pp.adjMain0Count,
                  pp.adjMain1,pp.adjMain1Count,
                  pp.singleMain0,pp.singleMain0Count,
                  pp.singleMain1,pp.singleMain1Count);
      runPairRing(acc0,acc1,path.lineBeside,besideAt,besideSpan,
                  pp.sharedBeside,pp.sharedBesideCount,
                  pp.dualAdjBeside,pp.dualAdjBesideCount,
                  pp.adjBeside0,pp.adjBeside0Count,
                  pp.adjBeside1,pp.adjBeside1Count,
                  pp.singleBeside0,pp.singleBeside0Count,
                  pp.singleBeside1,pp.singleBeside1Count);
      for(int i=0;i<vectors;++i){
        acc0[i].Store(p0+4*i);
        acc1[i].Store(p1+4*i);
      }
    }
    if(path.bassHistory){
      const float* lfPt0=lfPointNow[out0],*lfPt1=lfPointNow[out1];
      Float4 lfAcc0[vectors]{},lfAcc1[vectors]{};
      for(int k=pp.sharedMainTreble;k<pp.sharedMainCount;++k){
        const SharedTap& tap=pp.sharedMain[k];
        const float lg0=tap.g0*lfPt0[tap.point],lg1=tap.g1*lfPt1[tap.point];
        if(lg0!=0.f||lg1!=0.f){
          int read=lineAt-tap.delay;if(read<0)read+=lineSpan;
          const float* src=path.lineStruck+(tap.pointOffset-ribbed::kTreblePoints*lineStride)+read;
          if(lg0!=0.f&&lg1!=0.f){
            const Float4 g0=Float4::Splat(lg0),g1=Float4::Splat(lg1);
            for(int i=0;i<vectors;++i){
              const Float4 v=Float4::Load(src+4*i);
              lfAcc0[i]=math::MulAdd(lfAcc0[i],g0,v);
              lfAcc1[i]=math::MulAdd(lfAcc1[i],g1,v);
            }
            anyLf0=true;anyLf1=true;
          }else if(lg0!=0.f){mulAddChunk(lfAcc0,src,lg0);anyLf0=true;}
          else{mulAddChunk(lfAcc1,src,lg1);anyLf1=true;}
        }
      }
      for(int k=pp.dualAdjMainTreble;k<pp.dualAdjMainCount;++k){
        const DualAdjTap& tap=pp.dualAdjMain[k];
        const float lp0=lfPt0[tap.point],lp1=lfPt1[tap.point];
        if(lp0!=0.f||lp1!=0.f){
          int read=lineAt-tap.delayHi;if(read<0)read+=lineSpan;
          const float* src=path.lineStruck+(tap.pointOffset-ribbed::kTreblePoints*lineStride)+read;
          if(lp0!=0.f&&lp1!=0.f){
            mulAddDualAdjChunk(lfAcc0,lfAcc1,src,tap.gHi0*lp0,tap.gLo0*lp0,tap.gHi1*lp1,tap.gLo1*lp1);
            anyLf0=true;anyLf1=true;
          }else if(lp0!=0.f){
            mulAddAdjChunk(lfAcc0,src,tap.gHi0*lp0,tap.gLo0*lp0);anyLf0=true;
          }else{
            mulAddAdjChunk(lfAcc1,src,tap.gHi1*lp1,tap.gLo1*lp1);anyLf1=true;
          }
        }
      }
      for(int k=pp.adjMain0Treble;k<pp.adjMain0Count;++k){
        const AdjTap& tap=pp.adjMain0[k];
        const float lp0=lfPt0[tap.point];
        if(lp0!=0.f){
          int read=lineAt-tap.delayHi;if(read<0)read+=lineSpan;
          mulAddAdjChunk(lfAcc0,path.lineStruck+(tap.pointOffset-ribbed::kTreblePoints*lineStride)+read,tap.gHi*lp0,tap.gLo*lp0);
          anyLf0=true;
        }
      }
      for(int k=pp.adjMain1Treble;k<pp.adjMain1Count;++k){
        const AdjTap& tap=pp.adjMain1[k];
        const float lp1=lfPt1[tap.point];
        if(lp1!=0.f){
          int read=lineAt-tap.delayHi;if(read<0)read+=lineSpan;
          mulAddAdjChunk(lfAcc1,path.lineStruck+(tap.pointOffset-ribbed::kTreblePoints*lineStride)+read,tap.gHi*lp1,tap.gLo*lp1);
          anyLf1=true;
        }
      }
      for(int k=pp.singleMain0Treble;k<pp.singleMain0Count;++k){
        const Tap& tap=pp.singleMain0[k];
        const float lg0=tap.gain*lfPt0[tap.point];
        if(lg0!=0.f){
          int read=lineAt-tap.delay;if(read<0)read+=lineSpan;
          mulAddChunk(lfAcc0,path.lineStruck+(tap.pointOffset-ribbed::kTreblePoints*lineStride)+read,lg0);
          anyLf0=true;
        }
      }
      for(int k=pp.singleMain1Treble;k<pp.singleMain1Count;++k){
        const Tap& tap=pp.singleMain1[k];
        const float lg1=tap.gain*lfPt1[tap.point];
        if(lg1!=0.f){
          int read=lineAt-tap.delay;if(read<0)read+=lineSpan;
          mulAddChunk(lfAcc1,path.lineStruck+(tap.pointOffset-ribbed::kTreblePoints*lineStride)+read,lg1);
          anyLf1=true;
        }
      }
      if(anyLf0)for(int i=0;i<vectors;++i)lfAcc0[i].Store(lfBuf0+4*i);
      if(anyLf1)for(int i=0;i<vectors;++i)lfAcc1[i].Store(lfBuf1+4*i);
    }
  }
  KEYRA_NOINLINE void addArrivalsPairSmall(Radiation& path,int pairIdx,int out0,int out1,
                                            float (&lfBuf0)[chunk],bool& anyLf0,
                                            float (&lfBuf1)[chunk],bool& anyLf1) const noexcept {
    addArrivalsPairFixed<chunk/8>(path,pairIdx,out0,out1,lfBuf0,anyLf0,lfBuf1,anyLf1);
  }
  void addArrivalsPair(Radiation& path,int out0,int out1,int frames) noexcept {
    float lfBuf0[chunk],lfBuf1[chunk];
    bool anyLf0=false,anyLf1=false;
#if (defined(__aarch64__) || defined(_M_ARM64)) && !defined(KEYRA_FORCE_SCALAR)
    const int pairIdx=(out0==roomOut)?micCount:(out0/2);
    if(frames<chunk){
      std::fill_n(path.pressure[out0]+frames,chunk-frames,0.f);
      std::fill_n(path.pressure[out1]+frames,chunk-frames,0.f);
    }
    if(frames<=chunk/2)addArrivalsPairSmall(path,pairIdx,out0,out1,lfBuf0,anyLf0,lfBuf1,anyLf1);
    else addArrivalsPairFixed<chunk/4>(path,pairIdx,out0,out1,lfBuf0,anyLf0,lfBuf1,anyLf1);
#else
    accumArrivalsChannel(path,out0,frames,lfBuf0,anyLf0);
    accumArrivalsChannel(path,out1,frames,lfBuf1,anyLf1);
#endif
    BiquadState& h0=path.lfHp[out0],&l0=path.lfLp[out0];
    BiquadState& h1=path.lfHp[out1],&l1=path.lfLp[out1];
    bool hasLf=(h0.z1!=0||h0.z2!=0||l0.z1!=0||l0.z2!=0||
                h1.z1!=0||h1.z2!=0||l1.z1!=0||l1.z2!=0);
    if(!hasLf&&anyLf0)for(int s=0;s<frames;++s)if(lfBuf0[s]!=0.f){hasLf=true;break;}
    if(!hasLf&&anyLf1)for(int s=0;s<frames;++s)if(lfBuf1[s]!=0.f){hasLf=true;break;}
    if(hasLf){
      if(!anyLf0)std::fill_n(lfBuf0,frames,0.f);
      if(!anyLf1)std::fill_n(lfBuf1,frames,0.f);
      const BiquadCoeffsTwo hpC(lfHpCoeffs),lpC(lfLpCoeffs);
      BiquadStateTwo sHp=BiquadStateTwo::pack(h0,h1);
      BiquadStateTwo sLp=BiquadStateTwo::pack(l0,l1);
      float* p0=path.pressure[out0],*p1=path.pressure[out1];
      for(int s=0;s<frames;++s){
        const Double2 lf=runBiquadTwo(lpC,sLp,runBiquadTwo(hpC,sHp,Double2::Of(static_cast<double>(lfBuf0[s]),static_cast<double>(lfBuf1[s]))));
        p0[s]+=static_cast<float>(lf[0]);
        p1[s]+=static_cast<float>(lf[1]);
      }
      sHp.unpack(h0,h1);sLp.unpack(l0,l1);
    }
  }
  void diffuseBlock(Radiation& path,int firstMic,int endMic,const bool (&heard)[micCount],const float (&spreadKnock)[chunk],int frames) noexcept {
    static_assert(HallC::LineLength48k(0,8000/(phi*phi*HallC::kReferenceRate))>=chunk+4,"room lines return after the chunk");
    HallTank::TankTap taps[micCount]{};
    int tapCount=0;
    for(int m=firstMic;m<endMic;++m)if(heard[m]&&roomShare[m]!=0){
      taps[tapCount++]={roomRow[m],path.roomPressure[2*m],path.roomPressure[2*m+1]};
    }
    path.roomTank.ProcessChunk(roomDesign,path.pressure[roomOut],path.pressure[roomOut+1],spreadKnock,taps,tapCount,frames);
  }
  static void writeEarlyRing(float* eh,int e0,int frames,const float* src) noexcept {
    const int eFirst=std::min(frames,earlySize-e0);
    std::copy_n(src,eFirst,eh+e0);
    if(eFirst<frames)std::copy_n(src+eFirst,frames-eFirst,eh);
    if(e0<chunk+1||eFirst<frames)std::copy_n(eh,chunk+1,eh+earlySize);
  }
  static void zeroEarlyRing(float* eh,int e0,int frames) noexcept {
    const int eFirst=std::min(frames,earlySize-e0);
    std::fill_n(eh+e0,eFirst,0.f);
    if(eFirst<frames)std::fill_n(eh,frames-eFirst,0.f);
    if(e0<chunk+1||eFirst<frames)std::copy_n(eh,chunk+1,eh+earlySize);
  }
  void accumEarlyChannel(float (&sum)[chunk],const float* ehSelf,const float* ehOther,
                         int cIdx,int frames,int earlyAt,bool filterPass,bool longPass) const noexcept {
    const auto* taps=earlyTaps[cIdx];
    const int unblended=earlyUnblendedCount[cIdx],total=earlyTapCount[cIdx];
    const int splitWh=earlySize-frames;
    constexpr int earlyMask=earlySize-1;
    // Each early ring has chunk+1 mirrored samples and sum has a full
    // chunk. The extra lanes of the last pair are discarded.
    if(!filterPass){
      for(int s=0;s<frames;s+=8){
        Float4 acc0=Float4::Splat(0.f),acc1=Float4::Splat(0.f);
        for(int t=0;t<unblended;++t){
          const auto& tp=taps[t];
          const int r1=(earlyAt-tp.wh-1)&earlyMask;
          const float* p0=ehSelf+r1+s;
          const Float4 v0a=Float4::Splat(tp.w0a),v0b=Float4::Splat(tp.w0b);
          acc0=math::MulAdd(acc0,v0a,Float4::Load(p0+1));
          acc0=math::MulAdd(acc0,v0b,Float4::Load(p0));
          acc1=math::MulAdd(acc1,v0a,Float4::Load(p0+5));
          acc1=math::MulAdd(acc1,v0b,Float4::Load(p0+4));
        }
        for(int t=unblended;t<total;++t){
          const auto& tp=taps[t];
          const int r1=(earlyAt-tp.wh-1)&earlyMask;
          const float* p0=ehSelf+r1+s;
          const float* p1=ehOther+r1+s;
          const Float4 v0a=Float4::Splat(tp.w0a),v0b=Float4::Splat(tp.w0b);
          const Float4 v1a=Float4::Splat(tp.w1a),v1b=Float4::Splat(tp.w1b);
          acc0=math::MulAdd(acc0,v0a,Float4::Load(p0+1));
          acc0=math::MulAdd(acc0,v0b,Float4::Load(p0));
          acc0=math::MulAdd(acc0,v1a,Float4::Load(p1+1));
          acc0=math::MulAdd(acc0,v1b,Float4::Load(p1));
          acc1=math::MulAdd(acc1,v0a,Float4::Load(p0+5));
          acc1=math::MulAdd(acc1,v0b,Float4::Load(p0+4));
          acc1=math::MulAdd(acc1,v1a,Float4::Load(p1+5));
          acc1=math::MulAdd(acc1,v1b,Float4::Load(p1+4));
        }
        acc0.Store(sum+s);
        acc1.Store(sum+s+4);
      }
      return;
    }
    const bool zeroInit=!filterPass||longPass;
    int s=0;
    for(;s+4<=frames;s+=4){
      Float4 acc=zeroInit?Float4::Splat(0.f):Float4::Load(sum+s);
      for(int t=0;t<unblended;++t){
        const auto& tp=taps[t];
        if(filterPass&&((tp.wh>=splitWh)!=longPass))continue;
        const int r1=(earlyAt-tp.wh-1)&earlyMask;
        const float* p0=ehSelf+r1+s;
        acc=math::MulAdd(acc,Float4::Splat(tp.w0a),Float4::Load(p0+1));
        acc=math::MulAdd(acc,Float4::Splat(tp.w0b),Float4::Load(p0));
      }
      for(int t=unblended;t<total;++t){
        const auto& tp=taps[t];
        if(filterPass&&((tp.wh>=splitWh)!=longPass))continue;
        const int r1=(earlyAt-tp.wh-1)&earlyMask;
        const float* p0=ehSelf+r1+s;
        const float* p1=ehOther+r1+s;
        acc=math::MulAdd(acc,Float4::Splat(tp.w0a),Float4::Load(p0+1));
        acc=math::MulAdd(acc,Float4::Splat(tp.w0b),Float4::Load(p0));
        acc=math::MulAdd(acc,Float4::Splat(tp.w1a),Float4::Load(p1+1));
        acc=math::MulAdd(acc,Float4::Splat(tp.w1b),Float4::Load(p1));
      }
      acc.Store(sum+s);
    }
    for(;s<frames;++s){
      float acc=zeroInit?0.f:sum[s];
      for(int t=0;t<unblended;++t){
        const auto& tp=taps[t];
        if(filterPass&&((tp.wh>=splitWh)!=longPass))continue;
        const int r1=(earlyAt-tp.wh-1)&earlyMask;
        const float* p0=ehSelf+r1+s;
        acc=acc+tp.w0a*p0[1];
        acc=acc+tp.w0b*p0[0];
      }
      for(int t=unblended;t<total;++t){
        const auto& tp=taps[t];
        if(filterPass&&((tp.wh>=splitWh)!=longPass))continue;
        const int r1=(earlyAt-tp.wh-1)&earlyMask;
        const float* p0=ehSelf+r1+s;
        const float* p1=ehOther+r1+s;
        acc=acc+tp.w0a*p0[1];
        acc=acc+tp.w0b*p0[0];
        acc=acc+tp.w1a*p1[1];
        acc=acc+tp.w1b*p1[0];
      }
      sum[s]=acc;
    }
  }
  static KEYRA_FORCE_INLINE void runEarlyAllpassChunk(float* dst,const float* yBuf,float* edBuf,int edAt,int delay,float g,int n) noexcept {
    constexpr int edMask=earlyDiffSize-1;
    if(delay>=n){
      const int readAt=(edAt-delay)&edMask,wAt=edAt&edMask;
      const Float4 g4=Float4::Splat(g);
      if(delay<=earlyDiffSize-n&&readAt+n<=earlyDiffSize&&wAt+n<=earlyDiffSize){
        const float* src=edBuf+readAt;
        float* out=edBuf+wAt;
        int s=0;
        for(;s+4<=n;s+=4){
          const Float4 y4=Float4::Load(yBuf+s),d4=Float4::Load(src+s);
          const Float4 wRaw=math::MulAdd(y4,g4,d4);
          math::FlushTiny(wRaw).Store(out+s);
          math::MulSub(d4,g4,wRaw).Store(dst+s);
        }
        for(;s<n;++s){
          const float d=src[s],w=yBuf[s]+g*d;
          out[s]=!(fastAbsf(w)>1e-18f)?0.f:w;
          dst[s]=d-g*w;
        }
      }else{
        float dBuf[chunk],wBuf[chunk];
        const int rFirst=std::min(n,earlyDiffSize-readAt);
        std::copy_n(edBuf+readAt,rFirst,dBuf);
        if(rFirst<n)std::copy_n(edBuf,n-rFirst,dBuf+rFirst);
        int s=0;
        for(;s+4<=n;s+=4){
          const Float4 y4=Float4::Load(yBuf+s),d4=Float4::Load(dBuf+s);
          const Float4 wRaw=math::MulAdd(y4,g4,d4);
          math::FlushTiny(wRaw).Store(wBuf+s);
          math::MulSub(d4,g4,wRaw).Store(dst+s);
        }
        for(;s<n;++s){
          const float d=dBuf[s],w=yBuf[s]+g*d;
          wBuf[s]=!(fastAbsf(w)>1e-18f)?0.f:w;
          dst[s]=d-g*w;
        }
        const int wFirst=std::min(n,earlyDiffSize-wAt);
        std::copy_n(wBuf,wFirst,edBuf+wAt);
        if(wFirst<n)std::copy_n(wBuf+wFirst,n-wFirst,edBuf);
      }
    }else{
      for(int s=0;s<n;++s){
        const int eda=(edAt+s)&edMask;
        const float d=edBuf[(eda-delay)&edMask],w=yBuf[s]+g*d;
        edBuf[eda]=!(fastAbsf(w)>1e-18f)?0.f:w;
        dst[s]=d-g*w;
      }
    }
  }
  bool radiateBlock(Radiation& path,EarlyHistory& earlyHistory,int firstMic,int endMic,const bool (&heard)[micCount],
                    float* left,float* right,float* const* mics,const bool* sharedStems,int frames) noexcept {
    const auto& o=path.pressure;
    const int earlyMask=earlySize-1;
    const bool doEarly=controls.roomHeard;
    if(doEarly&&earlyCacheDirty){updateEarlyCache();earlyCacheDirty=false;}
    const int e0=roomDesign.earlyAt&earlyMask;
    double sumL[chunk]{},sumR[chunk]{};
    float localLoud=loud;
    bool stemExceeded=false;
    for(int m=firstMic;m<endMic;++m){
      const int c0Idx=2*m,c1Idx=2*m+1;
      if(!heard[m]){
        zeroEarlyRing(earlyHistory[c0Idx],e0,frames);
        if(m!=micTube)zeroEarlyRing(earlyHistory[c1Idx],e0,frames);
        if(!doEarly){
          path.earlyShelfIn[c0Idx]=path.earlyShelfState[c0Idx]=0;
          if(m!=micTube)path.earlyShelfIn[c1Idx]=path.earlyShelfState[c1Idx]=0;
        }
        if(!left&&mics){
          if(mics[c0Idx])std::fill_n(mics[c0Idx],frames,0.f);
          if(mics[c1Idx])std::fill_n(mics[c1Idx],frames,0.f);
        }
        continue;
      }
      float roomL[chunk]{},roomR[chunk]{};
      if(roomShare[m]!=0){
        const float* rp0=path.roomPressure[c0Idx];
        const float* rp1=path.roomPressure[c1Idx];
        const float rLvl=roomLevel;
        if(m==micTube){
          const float gt=static_cast<float>(roomTop[m]);
          float tz0=path.roomTopState[m][0];
          for(int s=0;s<frames;++s){
            const float l0=rp0[s]*rLvl,r0=rp1[s]*rLvl;
            float l=(l0+r0)*.70710678f;
            if(gt!=0){tz0+=gt*(l-tz0);l=tz0;}
            roomL[s]=l;
          }
          if(gt!=0)path.roomTopState[m][0]=tz0;
        }else{
          const float rcCross=roomCross[m],rcOwn=roomOwn[m],gb=roomBond[m],gt=static_cast<float>(roomTop[m]);
          float bz0=path.roomBondState[m][0],bz1=path.roomBondState[m][1],bz2=path.roomBondState[m][2];
          float tz0=path.roomTopState[m][0],tz1=path.roomTopState[m][1];
          for(int s=0;s<frames;++s){
            float l=rp0[s]*rLvl,r=rp1[s]*rLvl;
            if(rcCross!=0){const float x=l,y=r;l=rcOwn*x+rcCross*y;r=rcCross*x+rcOwn*y;}
            if(gb!=0){
              bz0+=gb*(l-bz0);bz1+=gb*(r-bz1);bz2+=gb*((l+r)*.70710678f-bz2);
              l+=bz2-bz0;r+=bz2-bz1;
            }
            if(gt!=0){tz0+=gt*(l-tz0);tz1+=gt*(r-tz1);l=tz0;r=tz1;}
            roomL[s]=l;roomR[s]=r;
          }
          if(gb!=0){path.roomBondState[m][0]=bz0;path.roomBondState[m][1]=bz1;path.roomBondState[m][2]=bz2;}
          if(gt!=0){path.roomTopState[m][0]=tz0;path.roomTopState[m][1]=tz1;}
        }
      }
      const float* o0=o[c0Idx];
      const float* o1=o[c1Idx];
      float* eh0=earlyHistory[c0Idx];
      float* eh1=earlyHistory[c1Idx];
      float earlyCh[2][chunk]{};
      const int chs=m==micTube?1:2;
      if(doEarly){
        float sum0[chunk]{},sum1[chunk]{};
        const int splitWh=earlySize-frames;
        const bool needTwoPass=earlyMaxWhole[c0Idx]>=splitWh||(chs==2&&earlyMaxWhole[c1Idx]>=splitWh);
        if(!needTwoPass){
          writeEarlyRing(eh0,e0,frames,o0);
          if(chs==2)writeEarlyRing(eh1,e0,frames,o1);
          accumEarlyChannel(sum0,eh0,eh1,c0Idx,frames,roomDesign.earlyAt,false,false);
          if(chs==2)accumEarlyChannel(sum1,eh1,eh0,c1Idx,frames,roomDesign.earlyAt,false,false);
        }else{
          accumEarlyChannel(sum0,eh0,eh1,c0Idx,frames,roomDesign.earlyAt,true,true);
          if(chs==2)accumEarlyChannel(sum1,eh1,eh0,c1Idx,frames,roomDesign.earlyAt,true,true);
          writeEarlyRing(eh0,e0,frames,o0);
          if(chs==2)writeEarlyRing(eh1,e0,frames,o1);
          accumEarlyChannel(sum0,eh0,eh1,c0Idx,frames,roomDesign.earlyAt,true,false);
          if(chs==2)accumEarlyChannel(sum1,eh1,eh0,c1Idx,frames,roomDesign.earlyAt,true,false);
        }
        const float eb0=roomDesign.earlyB0,eb1=roomDesign.earlyB1,ea1=roomDesign.earlyA1;
        const int edDelay0=roomDesign.earlyDiffDelay[0];
        const float edG=static_cast<float>(roomDesign.earlyDiffGNow);
        float yBuf0[chunk];
        if(chs==2){
          float yBuf1[chunk];
          float shIn0=path.earlyShelfIn[c0Idx],shSt0=path.earlyShelfState[c0Idx];
          float shIn1=path.earlyShelfIn[c1Idx],shSt1=path.earlyShelfState[c1Idx];
          for(int s=0;s<frames;++s){
            const float sm0=sum0[s],sm1=sum1[s];
            const float y0=eb0*sm0+eb1*shIn0-ea1*shSt0;
            const float y1=eb0*sm1+eb1*shIn1-ea1*shSt1;
            shIn0=sm0;shSt0=y0;yBuf0[s]=y0;
            shIn1=sm1;shSt1=y1;yBuf1[s]=y1;
          }
          path.earlyShelfIn[c0Idx]=shIn0;path.earlyShelfState[c0Idx]=shSt0;
          path.earlyShelfIn[c1Idx]=shIn1;path.earlyShelfState[c1Idx]=shSt1;
          runEarlyAllpassChunk(earlyCh[0],yBuf0,path.earlyDiffBuf[c0Idx],roomDesign.earlyDiffAt,edDelay0,edG,frames);
          runEarlyAllpassChunk(earlyCh[1],yBuf1,path.earlyDiffBuf[c1Idx],roomDesign.earlyDiffAt,roomDesign.earlyDiffDelay[1],-edG,frames);
        }else{
          float shIn0=path.earlyShelfIn[c0Idx],shSt0=path.earlyShelfState[c0Idx];
          for(int s=0;s<frames;++s){
            const float sm=sum0[s];
            const float y=eb0*sm+eb1*shIn0-ea1*shSt0;
            shIn0=sm;shSt0=y;yBuf0[s]=y;
          }
          path.earlyShelfIn[c0Idx]=shIn0;path.earlyShelfState[c0Idx]=shSt0;
          runEarlyAllpassChunk(earlyCh[0],yBuf0,path.earlyDiffBuf[c0Idx],roomDesign.earlyDiffAt,edDelay0,edG,frames);
        }
      }else{
        writeEarlyRing(eh0,e0,frames,o0);
        if(chs==2)writeEarlyRing(eh1,e0,frames,o1);
        const int ed0=roomDesign.earlyDiffAt&(earlyDiffSize-1),edFirst=std::min(frames,earlyDiffSize-ed0);
        std::fill_n(path.earlyDiffBuf[c0Idx]+ed0,edFirst,0.f);
        if(edFirst<frames)std::fill_n(path.earlyDiffBuf[c0Idx],frames-edFirst,0.f);
        path.earlyShelfIn[c0Idx]=path.earlyShelfState[c0Idx]=0;
        if(chs==2){
          std::fill_n(path.earlyDiffBuf[c1Idx]+ed0,edFirst,0.f);
          if(edFirst<frames)std::fill_n(path.earlyDiffBuf[c1Idx],frames-edFirst,0.f);
          path.earlyShelfIn[c1Idx]=path.earlyShelfState[c1Idx]=0;
        }
      }
      auto& c0=path.circuit[m][0];auto& c1=path.circuit[m][1];
      const float rShare=roomShare[m];
      if(left){
        const double lvl=levelNow[m];
        if(sharedStems&&sharedStems[m]){
          const float sign=polarity[m];
          float* m0=mics?mics[c0Idx]:nullptr;
          float* m1=mics?mics[c1Idx]:nullptr;
          for(int s=0;s<frames;++s){
            const double a=c0.Process(o0[s]+earlyCh[0][s]+rShare*roomL[s]);
            const double b=m==micTube?a:c1.Process(o1[s]+earlyCh[1][s]+rShare*roomR[s]);
            sumL[s]+=lvl*a;sumR[s]+=lvl*b;
            const float directL=static_cast<float>(a),directR=static_cast<float>(b);
            if(floatMagBits(directL)>maxBusPressureBits||floatMagBits(directR)>maxBusPressureBits)stemExceeded=true;
            localLoud=std::max(localLoud,std::max(fastAbsf(directL),fastAbsf(directR)));
            if(m0)m0[s]=sign*directL;
            if(m1)m1[s]=sign*directR;
          }
        }else{
          for(int s=0;s<frames;++s){
            const double a=c0.Process(o0[s]+earlyCh[0][s]+rShare*roomL[s]);
            const double b=m==micTube?a:c1.Process(o1[s]+earlyCh[1][s]+rShare*roomR[s]);
            sumL[s]+=lvl*a;sumR[s]+=lvl*b;
          }
        }
      }else{
        const float sign=polarity[m];
        float* m0=mics?mics[c0Idx]:nullptr;
        float* m1=mics?mics[c1Idx]:nullptr;
        for(int s=0;s<frames;++s){
          const double a=c0.Process(o0[s]+earlyCh[0][s]+rShare*roomL[s]);
          const double b=m==micTube?a:c1.Process(o1[s]+earlyCh[1][s]+rShare*roomR[s]);
          const float directL=static_cast<float>(a),directR=static_cast<float>(b);
          if(floatMagBits(directL)>maxBusPressureBits||floatMagBits(directR)>maxBusPressureBits)stemExceeded=true;
          localLoud=std::max(localLoud,std::max(fastAbsf(directL),fastAbsf(directR)));
          if(m0)m0[s]=sign*directL;
          if(m1)m1[s]=sign*directR;
        }
      }
    }
    if(left){
      for(int s=0;s<frames;++s){
        const float outL=static_cast<float>(sumL[s]),outR=static_cast<float>(sumR[s]);
        left[s]=outL;right[s]=outR;
        localLoud=std::max(localLoud,std::max(fastAbsf(outL),fastAbsf(outR)));
      }
    }
    loud=localLoud;
    return stemExceeded;
  }
  bool radiate(Radiation& path,EarlyHistory& earlyHistory,int firstMic,int endMic,const bool (&heard)[micCount],
               float* left,float* right,float* const* mics,int s) noexcept {
      const auto& o=path.pressure;
      float roomHeard[micCount][2]{};
      for(int m=firstMic;m<endMic;++m)if(heard[m]&&roomShare[m]!=0){
        roomHeard[m][0]=path.roomPressure[2*m][s];roomHeard[m][1]=path.roomPressure[2*m+1][s];
      }
      for(auto& pair:roomHeard){pair[0]*=roomLevel;pair[1]*=roomLevel;}
      roomHeard[micTube][0]=(roomHeard[micTube][0]+roomHeard[micTube][1])*.70710678f;
      // Each microphone's room as it stands (roomCross, roomBond, roomTop).
      for(int m=firstMic;m<endMic;++m)if(heard[m]&&roomShare[m]!=0){
        float& l=roomHeard[m][0];float& r=roomHeard[m][1];
        if(roomCross[m]!=0){const float a=roomOwn[m],b=roomCross[m],x=l,y=r;l=a*x+b*y;r=b*x+a*y;}
        if(roomBond[m]!=0){float* z=path.roomBondState[m];const float g=roomBond[m];
          z[0]+=g*(l-z[0]);z[1]+=g*(r-z[1]);z[2]+=g*((l+r)*.70710678f-z[2]);l+=z[2]-z[0];r+=z[2]-z[1];}
        if(roomTop[m]!=0.){float* z=path.roomTopState[m];const float gt=static_cast<float>(roomTop[m]);z[0]+=gt*(l-z[0]);z[1]+=gt*(r-z[1]);l=z[0];r=z[1];}}
      // What each microphone heard directly, for its reflections off the
      // walls, which glide with the room's size.
      const int earlyMask=earlySize-1;
      const int ea=roomDesign.earlyAt&earlyMask;
      for(int c=2*firstMic;c<2*endMic;++c){
        const float v=heard[c/2]?o[c][s]:0.f;
        earlyHistory[c][ea]=v;
        if(ea<chunk+1)earlyHistory[c][ea+earlySize]=v;
      }
      float early[2*micCount]{};
      if(controls.roomHeard){
        if(earlyCacheDirty)updateEarlyCache();
        const int edMask=earlyDiffSize-1,eda=roomDesign.earlyDiffAt&edMask;
        const float edGN=static_cast<float>(roomDesign.earlyDiffGNow);
        for(int m=firstMic;m<endMic;++m)if(heard[m])for(int ch=0;ch<(m==micTube?1:2);++ch){const int c=2*m+ch;
          const int other=2*m+(1-ch);
          const auto* taps=earlyTaps[c];
          const int unblended=earlyUnblendedCount[c],total=earlyTapCount[c];
          float sum=0.f;
          for(int t=0;t<unblended;++t){
            const auto& tp=taps[t];
            const int r1=(roomDesign.earlyAt-tp.wh-1)&earlyMask;
            const float* p0=earlyHistory[c]+r1;
            sum=sum+tp.w0a*p0[1];
            sum=sum+tp.w0b*p0[0];
          }
          for(int t=unblended;t<total;++t){
            const auto& tp=taps[t];
            const int r1=(roomDesign.earlyAt-tp.wh-1)&earlyMask;
            const float* p0=earlyHistory[c]+r1;
            const float* p1=earlyHistory[other]+r1;
            sum=sum+tp.w0a*p0[1];
            sum=sum+tp.w0b*p0[0];
            sum=sum+tp.w1a*p1[1];
            sum=sum+tp.w1b*p1[0];
          }
          float y=roomDesign.earlyB0*sum+roomDesign.earlyB1*path.earlyShelfIn[c]-roomDesign.earlyA1*path.earlyShelfState[c];
          path.earlyShelfIn[c]=sum;path.earlyShelfState[c]=y;
          const float edG=ch==0?edGN:-edGN;
          float* edBuf=path.earlyDiffBuf[c];
          const float delayed=edBuf[(eda-roomDesign.earlyDiffDelay[ch])&edMask];
          const float w=y+edG*delayed;
          edBuf[eda]=fastAbsf(w)<1e-18f?0.f:w;
          y=delayed-edG*w;
          early[c]=y;}
      }else{
        const int eda=roomDesign.earlyDiffAt&(earlyDiffSize-1);
        for(int m=firstMic;m<endMic;++m)for(int ch=0;ch<2;++ch){
          const int c=2*m+ch;path.earlyShelfIn[c]=path.earlyShelfState[c]=0;path.earlyDiffBuf[c][eda]=0.f;}
      }
      // Each microphone: what it hears and its room, through its circuit;
      // then the mix, each at its level and polarity.
      double l=0,r=0;
      bool stemExceeded=false;
      for(int m=firstMic;m<endMic;++m)if(heard[m]){
        const double a=path.circuit[m][0].Process(o[2*m][s]+early[2*m]+roomShare[m]*roomHeard[m][0]);
        const double b=m==micTube?a:path.circuit[m][1].Process(o[2*m+1][s]+early[2*m+1]+roomShare[m]*roomHeard[m][1]);
        if(left){l+=levelNow[m]*a;r+=levelNow[m]*b;}
        else{
          // The direct receiver keeps ringing through disconnection. Its
          // pressure counts toward sleep even while neither cable is read.
          const float directL=static_cast<float>(a),directR=static_cast<float>(b);
          if(floatMagBits(directL)>maxBusPressureBits||floatMagBits(directR)>maxBusPressureBits)stemExceeded=true;
          loud=std::max(loud,std::max(fastAbsf(directL),fastAbsf(directR)));
          if(mics){const float sign=polarity[m];
            if(mics[2*m])mics[2*m][s]=sign*directL;
            if(mics[2*m+1])mics[2*m+1][s]=sign*directR;}}}
      else if(mics){if(mics[2*m])mics[2*m][s]=0;if(mics[2*m+1])mics[2*m+1][s]=0;}
      if(left){left[s]=static_cast<float>(l);right[s]=static_cast<float>(r);
        loud=std::max(loud,std::max(fastAbsf(left[s]),fastAbsf(right[s])));}
      return stemExceeded;
  }
  // Cold tap-plan storage kept at the end of Impl so hot scalar and radiation
  // field offsets stay compact and unchanged.
  SinglePlan singlePlans[outs]{};
  PairPlan pairPlans[micCount+1]{};
};

// The scale's two ends, C1 cosine-ramped so KeyraLevels's evenScale tracks them
// smoothly without register corners or cliffs:
// - Bass boost (+2.5 dB from A0 smoothly down to 0 by D#2, keys 4..18) moderates
//   sub-bass fundamental excess while keeping bass warmth across all bodies.
// - Treble trim (-1.4 dB cosine-ramped over D#5..B6 on the grands) keeps
//   C6-C8 tonal H1 balanced against the Salamander and the capo knock. The
//   upright's (-1.2 dB over F6..G7, through 3.5.2) is gone: it answered a top
//   octave that stood high on the board that kept its ribs' stiffness to the
//   top (ribHertz). On the panel board, with the trim, the Helsinki
//   upright's C7 to G7 stood 3.3 dB over the model's beside C3 to B4 on
//   average (3.5.2: 0.3) and three reference uprights' C7 to C8 3.8 to 5.3 dB
//   over; without it 2.4 and 1.9 to 3.3
//   (Docs/validation/final-release-scan-2026-12-19.md). The grands keep
//   theirs: the Salamander's C7 to C8 stand 1.2 dB under the concert grand's
//   on average with it (3.5.2: 5.6), three reference grands' 1.5 to 4.7 over.
void evenScale(const double* level,double* curve) noexcept {
  double weight[keyCount],calm[keyCount];
  for(int x=0;x<keyCount;++x)weight[x]=math::Exp(-x*x/(2*evenSpread*evenSpread));
  for(int k=0;k<keyCount;++k){
    double five[5];int count=0;
    for(int d=-2;d<=2;++d)if(k+d>=0&&k+d<keyCount)five[count++]=level[k+d];
    std::sort(five,five+count);
    calm[k]=count%2?five[count/2]:.5*(five[count/2-1]+five[count/2]);
  }
  // Six spreads out a key weighs 1.5e-8 of the key itself.
  const int reach=static_cast<int>(6*evenSpread);
  for(int k=0;k<keyCount;++k){
    double s=0,sx=0,sxx=0,sy=0,sxy=0;
    for(int j=std::max(0,k-reach);j<=std::min(keyCount-1,k+reach);++j){
      const double x=j-k,w=weight[j<k?k-j:j-k],y=calm[j];
      s+=w;sx+=w*x;sxx+=w*x*x;sy+=w*y;sxy+=w*x*y;
    }
    curve[k]=(sxx*sy-sx*sxy)/(s*sxx-sx*sx);
  }
}
double scaleTrimDb(int key,bool upright) noexcept {
  const double bass=2.5*cosineRamp((18.-key)/14.);
  if(upright)return bass;
  return bass-1.4*cosineRamp((key-54.)/20.);
}
double roomScale(float room) noexcept {return HallC::DecayScale(room);}
double temperamentCents(Temperament temperament,int key) noexcept {
  if(temperament==Temperament::equal||key<0||key>=keyCount)return 0.;
  const int idx=static_cast<int>(temperament);
  if(idx<0||idx>=temperamentCount)return 0.;
  return control::TemperamentCentsForPianoKey(static_cast<control::HistoricalTemperament>(idx),key);
}
float touched(float velocity,float decibels,float dynamics) noexcept {
  return static_cast<float>((velocity+softest)*math::Pow(10.,decibels/(20*dynamicsPower(dynamics)))-softest);
}
float touchDb(float velocity,float dynamics,float widestDb,float draw) noexcept {
  const double v=std::max<double>(softestVelocity,std::min<double>(hardestVelocity,velocity));
  const double perDecade=20*dynamicsPower(dynamics)/math::Log(10.);
  const double up=perDecade*math::Log((hardestVelocity+softest)/(v+softest));
  const double down=perDecade*math::Log((v+softest)/(softestVelocity+softest));
  // A player's scatter, as even in dB as it is in the middle of the range,
  // gives way smoothly as the blow nears the softest or the hardest one, the
  // way effort saturates at either end (3.3.3; a hard min() to 3.3.2). Each
  // factor is at most its room over the widest move, so the product never
  // takes a blow past either end; at the default Dynamics it keeps 80 % of
  // the widest move at velocity 64 and 97 % at 16.
  const double reach=widestDb>0?widestDb*math::Tanh(std::max(0.,up)/widestDb)*math::Tanh(std::max(0.,down)/widestDb):0.;
  return static_cast<float>(reach*std::max(-1.f,std::min(1.f,draw)));
}

Piano::Piano():impl(new Impl){static_assert(alignof(Impl)<=8,"Piano::Impl must not require >8-byte heap alignment (phdsp64)");for(float& gain:impl->pull)gain=-1;for(float& gain:impl->pullOpen)gain=-1;for(int& in:impl->catchIn)in=-1;prepare(48000);}
Piano::~Piano()=default;
void Piano::prepare(double sampleRate){
  auto& p=*impl;
  p.sampleRate=sampleRate==sampleRate?std::max(8000.,std::min(192000.,sampleRate)):48000.;
  if(!p.tables){
    p.tables.reset(new Tables[bodyCount]);
    for(int b=0;b<bodyCount;++b){Tables& t=p.tables[b];t.design=designs[b];designStrings(t,b);designBoard(t,b);
      // A tuner sets a string where it sounds in tune, not where its first
      // partial is: under C3 that partial is 10 to 40 dB down, and a wound
      // string's own partials stray from the ideal string's (woundStray), so
      // tuned by its first a key stood up to 5 cents from its neighbours
      // (3.4.4). And a technician evens each key's tone against the keys
      // beside it. Both are done here as the model hears itself, key by key
      // (KeyraLevels --write-keys, which says what is measured).
      static_assert(std::size(keyRegulation)==bodyCount,"KeyVoicing.h keyRegulation must cover all bodies");
      for(int i=0;i<keyCount;++i){t.keys[i].tunedCents=keyRegulation[b][i][0];t.keys[i].tone=keyRegulation[b][i][1];}}
  }
  {
    double maxBesideSec=0.;
    for(int b=0;b<bodyCount;++b)
      for(int m=0;m<micCount;++m)for(int ch=0;ch<2;++ch)for(int q=0;q<points;++q)for(int e=0;e<hfDiffuseTaps;++e)
        maxBesideSec=std::max(maxBesideSec,static_cast<double>(p.tables[b].hfDiffuse[m][ch][q][e].seconds));
    const int maxBesideDelay=std::min(Impl::besideLineSize-1,static_cast<int>(static_cast<int>(maxBesideSec*48000.+.5)*p.sampleRate/48000.)+2);
    p.besideSpan=std::max(2*chunk,maxBesideDelay+chunk+1);
    p.besideStride=p.besideSpan+chunk;
    p.besideAt=0;
  }
  p.substeps=p.sampleRate<55000?4:p.sampleRate<110000?2:1;
  p.answerStep=1-math::Exp(-1/(.005*p.sampleRate));
  {const double w=2*pi*80./p.sampleRate,g=math::Exp(-1./(.025*p.sampleRate));
    p.railTurnRe=g*math::Cos(w);p.railTurnIm=g*math::Sin(w);}
  p.agraffePole=math::Exp(-2*pi*2000./p.sampleRate);
  p.pluckMuteGain=static_cast<float>(math::Exp(-2400./p.sampleRate));
  {
    filters::OnePole lp,band,hp;
    lp.Set(450.,p.sampleRate,0.01,0.45);
    band.Set(1800.,p.sampleRate,0.01,0.45);
    hp.Set(650.,p.sampleRate,0.01,0.45);
    p.bloomLpG=lp.G;
    p.bloomAttA=static_cast<float>(math::Exp(-1./(.035*p.sampleRate)));
    p.bloomAtt=1.f-p.bloomAttA;
    p.bloomRelA=static_cast<float>(math::Exp(-1./(.180*p.sampleRate)));
    p.bloomRel=1.f-p.bloomRelA;
    p.bloomBandG=band.G;
    p.bloomHpG=hp.G;
  }
  p.attackFrames=static_cast<int>(math::Lround(.040*p.sampleRate));
  p.slew=static_cast<float>(1-math::Pow(.75,48000./p.sampleRate));
  p.duplexLeak=math::Exp(-2*pi*8/p.sampleRate);
  {const Biquad lp=filters::Design(Shape::LowPass,frameCorner,.7071067811865476,0.,p.sampleRate);
    for(Biquad& f:p.frameTravel)f.SetCoefficients(lp);}
  p.casePole=1-math::Exp(-2*pi*caseHertz/p.sampleRate);
  p.caseLowPole=static_cast<float>(math::Exp(-2*pi*140./p.sampleRate));
  // A fourth-order high-pass (knockHertz = 180 Hz < 0.45 * minSampleRate).
  {const Biquad hp0=filters::Design(Shape::HighPass,knockHertz,.5412,0.,p.sampleRate);
    const Biquad hp1=filters::Design(Shape::HighPass,knockHertz,1.3066,0.,p.sampleRate);
    for(auto& place:p.frameKnock){place.Set(0,hp0);place.Set(1,hp1);}}
  p.trebleWood.Set(0,filters::Design(Shape::HighPass,65.,.7071067811865476,0.,p.sampleRate));
  p.trebleWood.Set(1,filters::Design(Shape::LowPass,320.,.7071067811865476,0.,p.sampleRate));
  p.capoWood.Set(0,filters::Design(Shape::HighPass,280.,.7071067811865476,0.,p.sampleRate));
  p.capoWood.Set(1,filters::Design(Shape::LowPass,900.,.7071067811865476,0.,p.sampleRate));
  p.sympTiltG=static_cast<float>(1.-math::Exp(-2*pi*450./p.sampleRate));
  p.sympHaloMaxTail=static_cast<int>(math::Lround(.030*p.sampleRate));
  for(int pt=0;pt<points;++pt){
    const double scale=.90+.20*pt/(points-1.);
    for(int st=0;st<Impl::sympApStages;++st){
      const int len=std::max(3,std::min(Impl::sympApSize-5,static_cast<int>(Impl::sympApSeconds[st]*scale*p.sampleRate)|1));
      int prime=len;while(!isPrime(prime)&&prime<Impl::sympApSize-5)prime+=2;
      p.sympApDelay[pt][st]=prime;
    }
  }
  p.pedalSmoothAlpha=static_cast<float>(1.-math::Exp(-chunk/(.020*p.sampleRate)));
  p.wooshLo=filters::Design(Shape::BandPass,360.,1.1,0.,p.sampleRate);
  p.wooshHi=filters::Design(Shape::BandPass,2200.,1.5,0.,p.sampleRate);
  p.wooshAttack=static_cast<float>(1.-math::Exp(-1./(.012*p.sampleRate)));
  p.wooshRelease=static_cast<float>(1.-math::Exp(-1./(.055*p.sampleRate)));
  p.wooshGain=static_cast<float>(.108*math::Sqrt(p.sampleRate/48000.));
  p.mainWooshBp=filters::Design(Shape::BandPass,950.,.9,0.,p.sampleRate);
  p.mainSwishGain=static_cast<float>(.055*math::Sqrt(p.sampleRate/48000.));
  // The reference loop filter is a one-pole with impulse centroid m
  // and variance m(1+m). Preserve both in seconds when scaling each
  // delay. Match the fractional remainder with a convex two-tap FIR
  // followed by the pole. Both sections have unity DC gain and cannot
  // boost feedback. Below 32 kHz prefer the time match to a negative pole.
  const double ratio=p.sampleRate/48000.;
  const double pole48=math::Exp(-2*pi*9500./48000.);
  const double m=pole48/(1.-pole48),variance=ratio*ratio*m*(1.+m);
  const double nominal=.5*(math::Sqrt(1.+4.*variance)-1.);
  for(int k=0;k<Impl::harpLines;++k){
    const int frames=Impl::harpFrames48k[k];
    const double time=(frames+m)*ratio;
    const int whole=ratio==1.?frames:static_cast<int>(time-nominal);
    const double rem=time-whole;
    // d + f = rem, d(1+d) + f(1-f) = variance.
    // At very low rates linear interpolation alone can exceed the
    // requested variance. Bound the state scaling (1 / d) in that case.
    const double d=std::max(.01,(variance+rem*(rem-1.))/(2.*rem));
    const double pole=ratio==1.?pole48:d/(1.+d);
    const double f=ratio==1.?0.:clamp(rem-d,0.,1.);
    p.harpDelay[k]=whole;
    p.harpLoopLpA[k>>2].v[k&3]=static_cast<float>((1.-pole)*(1.-f));
    p.harpLoopLpB[k>>2].v[k&3]=static_cast<float>(pole);
    p.harpLoopLpC[k>>2].v[k&3]=static_cast<float>((1.-pole)*f/pole);
  }
  p.harpIn.Set(0,filters::Design(Shape::HighPass,165.,.7071067811865476,0.,p.sampleRate));
  p.harpIn.Set(1,filters::Design(Shape::LowPass,std::min(5000.,.45*p.sampleRate),.7071067811865476,0.,p.sampleRate));
  p.harpGainSlew=static_cast<float>(1.-math::Exp(-1./(.008*p.sampleRate)));
  p.harpLossOpen=6.90775527898/4.8;
  p.harpLossDamp=6.90775527898/.015;
  p.harpDrive=.24f;
  {
    int scatterDelays[Impl::harpLines]{};
    reverbs::ParaunitaryScatter<Impl::harpLines,Impl::harpScatterStages>::ColorlessDelays(
      p.sampleRate,Impl::harpScatterStages,scatterDelays);
    float scatterAngles[Impl::harpScatterStages*(Impl::harpLines/2)]{};
    reverbs::ParaunitaryScatter<Impl::harpLines,Impl::harpScatterStages>::DefaultAngles(
      Impl::harpScatterStages,scatterAngles);
    const std::size_t reqScatter=
      reverbs::ParaunitaryScatter<Impl::harpLines,Impl::harpScatterStages>::RequiredSamples(
        scatterDelays,Impl::harpScatterStages);
    assert(reqScatter<=Impl::harpScatterCap);
    if(reqScatter<=Impl::harpScatterCap){
      p.harpScatter.Prepare(p.harpScatterStorage,Impl::harpScatterCap,
                            scatterDelays,scatterAngles,Impl::harpScatterStages);
    }
    p.harpScatter.Clear();
    double scatterSum=0.;
    for(int c=0;c<Impl::harpLines;++c)scatterSum+=static_cast<double>(scatterDelays[c]);
    p.harpScatterMeanDelay=scatterSum/static_cast<double>(Impl::harpLines);
  }
  p.extDc.SetDcBlocker(p.sampleRate,20.);
  p.prepareRoom();
  p.select();
  reset();
  // Prepare the initial playable scale off the audio thread. Subsequent
  // acoustic or pitch changes rebuild each affected key on its next strike.
  for(int i=0;i<keyCount;++i)p.build(p.voices[i],i);
}
void Piano::reset() noexcept {
  auto& p=*impl;
  if(p.fadeState==Impl::FadeState::fadeOut){p.controls=p.pendingControls;p.select();}
  p.fadeState=Impl::FadeState::idle;p.fadeAt=p.fadeLength=0;p.clearPendingStrikes();
  // Returning the wheel to centre while playing schedules the bank's retune
  // at the next chunk boundary. Silence clears that pending work.
  const bool doRetuneBank=p.bend!=0||p.retuneBank;
  p.pedal=0;p.pedalSmooth=0;p.lastPedalVal=0.;p.pedalClock=0;p.lastPedalMoveSample=0;p.pedalKnown=false;
  for(bool& h:p.held)h=false;
  p.silence();
  p.syncStrikeMechanicsGain();
  if(doRetuneBank){p.bend=0;p.tuneBank(true);}
}
void Piano::setControls(const Controls& input) noexcept {
  auto& p=*impl;const Controls old=p.controls;Controls c=input;
  if(static_cast<int>(c.body)<0||static_cast<int>(c.body)>=bodyCount)c.body=Body::concertGrand;
  if(static_cast<int>(c.temperament)<0||static_cast<int>(c.temperament)>=temperamentCount)c.temperament=Temperament::equal;
  if(static_cast<int>(c.preparation)<0||static_cast<int>(c.preparation)>=preparationCount)c.preparation=Preparation::none;
  c.hammer=clampf(c.hammer,-1,1);c.age=clampf(c.age,0,1);c.detune=clampf(c.detune,0,1);c.stretch=clampf(c.stretch,0,2);
  c.dynamics=clampf(c.dynamics,0,1);c.lid=clampf(c.lid,0,1);c.soundboard=clampf(c.soundboard,0,1);
  c.sympathetic=clampf(c.sympathetic,0,1);c.duplex=clampf(c.duplex,0,1);c.room=clampf(c.room,0,1);
  c.tuning=clampf(c.tuning,300,600);c.felt=clampf(c.felt,0,1);c.mute=clampf(c.mute,0,1);
  c.prepAmount=clampf(c.prepAmount,0,1);c.prepPosition=clampf(c.prepPosition,.08f,.50f);
  c.mechanics=clampf(c.mechanics,0,maximumMechanicsGain);
  for(float& level:c.mic)level=clampf(level,0,2);
  if(p.fadeState==Impl::FadeState::fadeOut){p.pendingControls=c;return;}
  if(c.body!=old.body){
    if(p.quiet){p.controls=c;p.fadeState=Impl::FadeState::idle;p.fadeAt=p.fadeLength=0;p.clearPendingStrikes();p.select();p.silence(false);if(p.pendingReleaseCount>0&&(c.mechanics>0.f||p.mechBusEnabled))p.wake();return;}
    p.fadeLength=std::max(1,static_cast<int>(math::Lround(.020*p.sampleRate)));
    p.fadeAt=0;p.fadeState=Impl::FadeState::fadeOut;p.pendingControls=c;p.clearPendingStrikes();
    p.fadeBaseLag=p.fadeLag;return;
  }
  p.controls=c;
  p.syncStrikeMechanicsGain();
  const Preparation oldEff=old.preparation;
  const Preparation newEff=c.preparation;
  const bool prepChanged=newEff!=oldEff||(newEff!=Preparation::none&&(c.prepAmount!=old.prepAmount||c.prepPosition!=old.prepPosition));
  const bool boltChanged=prepChanged&&(oldEff==Preparation::bolt||newEff==Preparation::bolt);
  if(boltChanged)for(auto& v:p.voices)v.strikeDesignReady=false;
  if(c.soundboard!=old.soundboard)p.tuneBoard();
  const bool voiceScaleChanged=c.tuning!=old.tuning||c.temperament!=old.temperament||c.stretch!=old.stretch||c.age!=old.age||c.detune!=old.detune;
  const bool bankScaleChanged=voiceScaleChanged||c.sympathetic!=old.sympathetic||c.duplex!=old.duplex;
  if(bankScaleChanged)p.tuneBank(false,voiceScaleChanged);
  // What sounds follows the tuner at the next boundary.
  const bool pitchChanged=c.tuning!=old.tuning||c.temperament!=old.temperament||c.stretch!=old.stretch||c.detune!=old.detune;
  if(pitchChanged&&!p.quiet)p.retuneVoices=true;
  if(boltChanged&&!p.quiet)p.retuneVoices=true;
  if(c.room!=old.room)p.sizeRoom(!p.quiet);
  bool mics=c.lid!=old.lid||c.roomHeard!=old.roomHeard;
  for(int m=0;m<micCount;++m)mics=mics||c.mic[m]!=old.mic[m]||c.invert[m]!=old.invert[m];
  if(mics)p.mixMics();
}
void Piano::strike(int key,float velocity,float soft,std::uint32_t chance) noexcept {
  if(key<0||key>=keyCount||!(velocity>0))return;
  auto& p=*impl;
  if(p.fadeState==Impl::FadeState::fadeOut){
    auto& ps=p.pendingStrikes[key];
    if(ps.awaitStrike)ps.awaitStrike=false;else ps.refFadeAt=p.fadeAt;
    ps.struck=true;ps.velocity=velocity;ps.soft=soft;ps.chance=chance;
    ps.keyUp=false;ps.releaseVelocity=.5f;
    p.hasPendingStrikes=true;
    p.clearScheduledRelease(key);
    p.recomputeFadeOutLag();
    return;
  }
  auto repeat=p.repetition(key,velocity);
  p.releaseVel[key]=.5f;
  p.releaseContact[key]=0.f;
  p.clearScheduledRelease(key);
  if(p.fadeLag>0)p.fadeTimingActive[key]=true;
  Voice& v=p.voices[key];
  p.wake();
  // No previous blow of an idle voice is part of this key's own drive.
  if(!v.active){
    auto& own=p.ownMotion[key];own.travel=own.crossTravel=own.near=0;
    own.frame=p.frameTravel[0];own.frame.z1=own.frame.z2=0;
    v.bloomLp=v.bloomBandLp=v.bloomHpState=0;v.bloomEnv=0;
    v.boltEnv=v.boltX1=v.boltX2=v.boltY1=v.boltY2=0;v.pluckMuteLeft=0;v.pluckMuteGain=1.f;v.strikeVel=0.f;
  }
  // A harder blow still ringing keeps its voicing: a softer one's would
  // move what already sounds, and is not heard under it.
  const float softness=p.softnessOf(key,clampf(velocity,0,1));
  v.softness=v.active?std::min(v.softness,softness):softness;
  // What still rings keeps ringing; the blow adds to it.
  // The key's modes, losses and bridge pull are constant until its scale
  // or pitch changes. The hammer and the current damper always start anew.
  p.leaveTwoPole(key);
  if(!v.strikeDesignReady)p.build(v,key);
  v.appliedDamper=-1;v.glide=0;v.strikeVel=static_cast<float>(clamp(velocity,0.,1.));
  v.sounding=v.partials;v.active=true;v.forcing=true;
  // The key lifts its damper before the hammer arrives.
  v.damper=p.bankDamper[key]=p.muted();
  p.applyDamper(v,key);
  // The action catches the hammer a little sooner or later and harder or
  // softer than the last time.
  double late=1,strength=1,shift=0;
  p.strikeTilt=p.strikeFelt=0;
  const KeyData& made=p.table->keys[key];
  if(chance){
    chance=chance*747796405u+2891336453u;if(!chance)chance=1;
    const auto draw=[&chance]{ // near enough normal: four uniform draws summed, within 3.5 spreads
      return math::Sqrt(3.)*Impl::sum4XorShift32(chance);};
    late=math::Exp(catchSpreadTime*draw());strength=math::Pow(10.,catchSpreadDb*draw()/20);
    // Interpolate between the two action tolerances in the 2.23.0 listening
    // study (Docs/decisions.md, 2026-11-16, C and D). These are estimates.
    // Keep the draw order and the full MIDI velocity range.
    p.strikeTilt=mix(strikeTiltSpread,.12,repeat.play)*draw();
    // At C8 there is only about a millimetre between the felt and the
    // string end. Limit both sides of the draw before moving the hammer.
    const double room=std::max(0.,made.length*made.strike-.5*feltWidth(key));
    const double spread=std::min(mix(strikeShiftSpread,.0008,repeat.play),room/(2*math::Sqrt(3.)));
    shift=spread*draw();
    const double patch=draw();
    p.strikeFelt=mix(strikeFeltSpread,.05,repeat.play)*patch;
    // A hard, fast restrike can find the packed groove or its softer
    // shoulder. A firmer patch also meets the dense core sooner. Use
    // the hammer control's stiffness/depth relation and the same draw.
    // These are estimates for the loud-repeat listening study. Taper
    // toward the short treble strings, sensitive to contact duration.
    if(repeat.play>0.&&velocity>.78){
      const double hard=cosineRamp((velocity-.78)/.22);
      const double treble=cosineRamp((key-51.)/27.);
      repeat.patchHardness=.22*hard*(1.-treble)*clamp(repeat.play*patch,-1.,1.);
    }
  }
  p.strikeAt=made.strike+shift/made.length;
  if(shift==0){
    std::copy_n(made.shape,v.partials,p.strikeShape);
  }else{
    const double dA=pi*(made.strike+shift/made.length);
    const double dB=pi*feltWidth(key)/(2*made.length); // as the key's own shape is made
    const double ca=math::Cos(dA),sa=math::Sin(dA);
    const double cb=math::Cos(dB),sb=math::Sin(dB);
    double sinA=0.,cosA=1.,sinB=0.,cosB=1.;
    for(int n=1;n<=v.partials;++n){
      const double nSinA=sinA*ca+cosA*sa,nCosA=cosA*ca-sinA*sa;
      const double nSinB=sinB*cb+cosB*sb,nCosB=cosB*cb-sinB*sb;
      sinA=nSinA;cosA=nCosA;sinB=nSinB;cosB=nCosB;
      if(made.shape[n-1]==0.f){p.strikeShape[n-1]=0.f;continue;}
      p.strikeShape[n-1]=static_cast<float>(sinA*sinB/(n*dB));
    }
  }
  if(p.controls.preparation==Preparation::plucked){
    // The blow's and the pluck's forces enter by one shape, which goes from
    // the hammer's to the plectrum's as the pluck's share of the power.
    const double eff=static_cast<double>(effectivePrepAmount(p.controls.preparation,p.controls.prepAmount));
    const double blend=eff>=1.?1.:math::Sin(.5*pi*eff)*math::Sin(.5*pi*eff);
    // The hammer meets the string where it always does: through the shared
    // shape a treble hammer found the string four times as yielding, stayed
    // on it and left the note 8 dB down at half Amount.
    std::copy_n(p.strikeShape,v.partials,p.blowShape);
    double blowSum=0,pluckSum=0,sharedSum=0;
    const double xp=clamp(static_cast<double>(p.controls.prepPosition)+shift/made.length,.05,.50);
    const double dA=pi*xp,dB=pi*.0012/(2*made.length);
    const double ca=math::Cos(dA),sa=math::Sin(dA),cb=math::Cos(dB),sb=math::Sin(dB);
    double sinA=0.,cosA=1.,sinB=0.,cosB=1.;
    for(int n=1;n<=v.partials;++n){
      const double nSinA=sinA*ca+cosA*sa,nCosA=cosA*ca-sinA*sa;
      const double nSinB=sinB*cb+cosB*sb,nCosB=cosB*cb-sinB*sb;
      sinA=nSinA;cosA=nCosA;sinB=nSinB;cosB=nCosB;
      if(made.shape[n-1]==0.f){p.strikeShape[n-1]=0.f;continue;}
      const double sPluck=sinA*sinB/(n*dB),sBlow=p.strikeShape[n-1];
      p.strikeShape[n-1]=blend>=1.?static_cast<float>(sPluck):static_cast<float>(mix(sBlow,sPluck,blend));
      const double sShared=p.strikeShape[n-1];
      const double reach=n*made.hertz/pluckReachHertz,counted=1/(n*(1+reach*reach));
      blowSum+=counted*sBlow*sBlow;pluckSum+=counted*sPluck*sPluck;sharedSum+=counted*sShared*sShared;
    }
    // Each force enters as strongly as through its own shape, over the
    // partials that carry a note (pluckReachHertz): by the fundamental alone
    // a bass blow, which sounds by its upper partials, fell 3 dB more at half
    // Amount, and by all partials alike a treble one rose 5 dB there.
    p.blowEnters=sharedSum>0?math::Sqrt(blowSum/sharedSum):1.;p.pluckEnters=sharedSum>0?math::Sqrt(pluckSum/sharedSum):1.;
  }
  p.setDrive(v,key,clampf(soft,0,1));
  p.startContact(key,clampf(velocity,0,1),clampf(soft,0,1),late,strength,chance,repeat);
}
void Piano::holdDamper(int key,bool held) noexcept {
  if(key>=0&&key<keyCount)impl->held[key]=held;
}
int Piano::firstUndampedKey() const noexcept {return impl->table->design.undamped;}
float Piano::damperWeight(int key) const noexcept {
  return key>=0&&key<keyCount?impl->damperGoal(key):0.f;
}
void Piano::setPedal(float travel,float maxLift) noexcept {
  auto& p=*impl;travel=clampf(travel,0,1);
  if(travel!=p.lastPedalVal){
    if(p.pedalKnown){
      const double dp=math::Abs(travel-p.lastPedalVal);
      const double dt=clamp(static_cast<double>(p.pedalClock-p.lastPedalMoveSample)/p.sampleRate,.002,.5);
      p.pedalSpeedScale=dp>=.45?1.f:static_cast<float>(clamp(mix(.55,1.30,(dp/dt-2.)/14.),.55,1.30));
    }
    p.lastPedalMoveSample=p.pedalClock;
    p.lastPedalVal=travel;
  }
  travel=std::min(travel,clampf(maxLift,0,1));
  // A pedal going down wakes a silent piano: its strings whisper.
  // The first travel after reset() is where the pedal stands, not a press.
  if(!p.pedalKnown)p.pedalSmooth=travel;
  const bool wooshWake=(p.controls.mechanics>0.f||p.mechBusEnabled)&&travel!=p.pedal&&std::max(travel,p.pedal)>.06f&&std::min(travel,p.pedal)<.66f;
  if(p.quiet&&p.pedalKnown&&p.controls.sympathetic>0&&(travel>p.pedal||wooshWake))p.wake();
  p.pedal=travel;p.pedalKnown=true;
}
void Piano::triggerKeyDown(int key,float velocity,std::uint32_t chance) noexcept {
  auto& p=*impl;
  if(key<0||key>=keyCount||!(velocity>0.f))return;
  if(p.fadeState==Impl::FadeState::fadeOut){
    auto& ps=p.pendingStrikes[key];
    ps.keyDown=true;ps.awaitStrike=true;ps.refFadeAt=p.fadeAt;ps.downVel=velocity;ps.downChance=chance;ps.keyUp=false;
    p.hasPendingStrikes=true;
    p.clearScheduledRelease(key);
    p.recomputeFadeOutLag();
    return;
  }
  p.clearScheduledRelease(key);
  if(p.fadeLag>0)p.fadeTimingActive[key]=true;
  if(!(p.controls.mechanics>0.f||p.mechBusEnabled))return;
  const double v=clamp(static_cast<double>(velocity),0.,1.);
  const double u=key/(keyCount-1.);
  const double m=Impl::actionSpread(chance);
  int place;float share;Impl::placeOfKey(key,place,share);
  const int delay=Impl::keyDownDelaySamples(v,p.sampleRate);
  const double rimImp=m*mix(1.,.55,u)*(.0022+.0055*v*v)*p.sampleRate;
  const double airAmp=m*(.024+.058*v*v)*(p.table->design.upright?1.1:1.);
  const std::uint32_t seed=chance^(static_cast<std::uint32_t>(key+1)*2654435761u)^0x1234567u;
  p.spawnAction(place,share,.25f,delay,rimImp,mix(135.,185.,u),mix(360.,620.,u),1.6,1.0,mix(1600.,2800.,u),1.1,.85,airAmp,.006,seed);
}
void Piano::triggerKeyUp(int key,float strikeVelocity,float heldSeconds,float damperContact,std::uint32_t chance,float releaseVelocity) noexcept {
  auto& p=*impl;
  if(key<0||key>=keyCount)return;
  strikeVelocity=clampf(strikeVelocity,0.f,1.f);
  heldSeconds=clampf(heldSeconds,0.f,60.f);
  damperContact=clampf(damperContact,0.f,1.f);
  const float rv=clampf(releaseVelocity,0,1);
  p.releaseVel[key]=rv;
  p.releaseContact[key]=damperContact;
  if(p.fadeState==Impl::FadeState::fadeOut){
    auto& ps=p.pendingStrikes[key];
    if(ps.struck||ps.keyDown){
      ps.awaitStrike=false;ps.keyUp=true;ps.upStrikeVel=strikeVelocity;ps.upHeldSec=heldSeconds;
      ps.upDamperContact=damperContact;ps.upChance=chance;ps.upFadeAt=p.fadeAt;ps.releaseVelocity=rv;
      p.hasPendingStrikes=true;
      p.recomputeFadeOutLag();
      return;
    }
  }
  const bool useFadeLag=p.fadeTimingActive[key];
  p.fadeTimingActive[key]=false;
  if(useFadeLag&&p.fadeLag>0){
    const std::uint64_t floorLag=p.fadeState==Impl::FadeState::fadeOut?p.fadeBaseLag:p.fadeLag;
    p.scheduleRelease(key,p.pedalClock,p.pedalClock+floorLag,p.pedalClock+p.fadeLag,
                      strikeVelocity,heldSeconds,damperContact,chance,rv);
    return;
  }
  p.maybeResetFadeLag();
  p.emitKeyUp(key,strikeVelocity,heldSeconds,damperContact,chance,rv);
}
void Piano::triggerPedal(bool down,std::uint32_t chance) noexcept {
  auto& p=*impl;
  if(!(p.controls.mechanics>0.f||p.mechBusEnabled))return;
  const double spread=p.pedalSpeedScale*Impl::actionSpread(chance);
  const double bodyScale=p.table->design.upright?.75:1.;
  const double rimImp=spread*bodyScale*(down?.0066:-.0042)*p.sampleRate;
  const double airAmp=spread*bodyScale*(down?.0135:.0105);
  const std::uint32_t seed=chance^(down?0x517cc1b7u:0x85ebca6bu);
  p.spawnAction(down?4:6,.35f,.85f,0,rimImp,down?120.:150.,down?260.:480.,1.4,1.0,down?1150.:2100.,1.1,.85,airAmp,down?.012:.008,seed);
  if(down&&p.controls.mechanics>0.f&&p.controls.sympathetic>0.f)p.railIm+=p.controls.mechanics*spread*bodyScale*7.0;
}
void Piano::setBend(float semitones) noexcept {
  auto& p=*impl;const float bend=clampf(semitones,-48,48);
  if(bend==p.bend)return;
  p.bend=bend;
  // A new strike can arrive before the next chunk retunes sounding strings.
  // It must already use the new pitch.
  for(auto& voice:p.voices)voice.strikeDesignReady=false;
  if(p.quiet)p.tuneBank(true);else{p.retuneVoices=true;p.retuneBank=true;}
}
void Piano::setMechanicsOutputEnabled(bool enabled) noexcept {impl->mechBusEnabled=enabled;}
void Piano::process(float* left,float* right,int frames) noexcept {process(left,right,nullptr,nullptr,nullptr,frames);}
void Piano::process(float* left,float* right,float* const* mics,int frames) noexcept {process(left,right,mics,nullptr,nullptr,frames);}
void Piano::process(float* left,float* right,float* const* mics,float* const* mechOut,const float* const* extIn,int frames) noexcept {
  if(!left||!right||frames<=0)return;
  auto& p=*impl;
  if(extIn&&(extIn[0]||extIn[1])){
    for(int s=0;s<frames;++s){
      const float a=extIn[0]?extIn[0][s]:0.f,b=extIn[1]?extIn[1][s]:0.f;
      if((math::IsFinite(a)&&fastAbsf(a)>1e-7f)||(math::IsFinite(b)&&fastAbsf(b)>1e-7f)){p.wake();break;}
    }
  }
  const auto finishBodyFade=[&]() noexcept {
    const int fadeEnd=p.fadeAt;
    const std::uint64_t fadeBaseClock=p.pedalClock>=static_cast<std::uint64_t>(fadeEnd)?p.pedalClock-static_cast<std::uint64_t>(fadeEnd):0;
    p.controls=p.pendingControls;p.select();p.silence(false);
    p.fadeState=Impl::FadeState::idle;p.fadeAt=p.fadeLength=0;
    if(p.hasPendingStrikes){
      const std::uint64_t inheritedLag=p.fadeLag;
      Impl::PendingStrike copy[keyCount];
      std::copy(std::begin(p.pendingStrikes),std::end(p.pendingStrikes),copy);
      p.clearPendingStrikes();
      int minRefFadeAt=fadeEnd;
      for(int k=0;k<keyCount;++k)if(copy[k].keyDown||copy[k].struck)minRefFadeAt=std::min(minRefFadeAt,copy[k].refFadeAt);
      std::uint64_t neededLag=std::max(inheritedLag,static_cast<std::uint64_t>(std::max(0,fadeEnd-minRefFadeAt)));
      for(int k=0;k<keyCount;++k){
        if(copy[k].keyDown)triggerKeyDown(k,copy[k].downVel,copy[k].downChance);
        if(copy[k].struck){
          strike(k,copy[k].velocity,copy[k].soft,copy[k].chance);
          p.releaseVel[k]=copy[k].releaseVelocity;
        }
        if(copy[k].keyDown||copy[k].struck){
          const int downDelay=copy[k].keyDown?Impl::keyDownDelaySamples(copy[k].downVel,p.sampleRate):0;
          const std::uint64_t minAt=p.pedalClock+static_cast<std::uint64_t>(downDelay+1);
          const std::uint64_t relOrReplay=copy[k].keyUp?(fadeBaseClock+static_cast<std::uint64_t>(copy[k].upFadeAt)):p.pedalClock;
          if(minAt>relOrReplay)neededLag=std::max(neededLag,minAt-relOrReplay);
          p.fadeTimingActive[k]=!copy[k].keyUp;
        }
      }
      p.raiseFadeLag(neededLag);
      for(int k=0;k<keyCount;++k){
        if(!copy[k].keyUp)continue;
        p.releaseVel[k]=copy[k].releaseVelocity;
        p.releaseContact[k]=copy[k].upDamperContact;
        const std::uint64_t relClock=fadeBaseClock+static_cast<std::uint64_t>(copy[k].upFadeAt);
        const std::uint64_t target=relClock+p.fadeLag;
        p.scheduleRelease(k,relClock,target,target,
                          copy[k].upStrikeVel,copy[k].upHeldSec,copy[k].upDamperContact,copy[k].upChance,copy[k].releaseVelocity);
      }
      for(auto& sr:p.scheduledReleases)if(sr.active)sr.minAt=std::max(sr.minAt,sr.at);
      p.maybeResetFadeLag();
    }
    for(auto& sr:p.scheduledReleases)if(sr.active)sr.minAt=std::max(sr.minAt,sr.at);
    p.fadeBaseLag=p.fadeLag;
    p.maybeResetFadeLag();
  };
  for(int done=0;done<frames;){
    int stepCap=frames-done;
    if(p.pendingReleaseCount>0){
      for(int k=0;k<keyCount;++k){
        auto& sr=p.scheduledReleases[k];
        if(!sr.active)continue;
        if(sr.at<=p.pedalClock){
          sr.active=false;--p.pendingReleaseCount;
          p.emitKeyUp(k,sr.strikeVel,sr.heldSec,sr.damperContact,sr.chance,sr.releaseVel);
        }else{
          const std::uint64_t rem=sr.at-p.pedalClock;
          if(rem<static_cast<std::uint64_t>(stepCap))stepCap=static_cast<int>(rem);
        }
      }
      if(p.pendingReleaseCount==0)p.maybeResetFadeLag();
    }
    if(p.fadeLag>0&&p.pendingReleaseCount==0)p.maybeResetFadeLag();
    if(p.phase==0&&!p.quiet)p.boundary();
    if(p.quiet){
      if(p.fadeState==Impl::FadeState::fadeOut){finishBodyFade();continue;}
      if(p.quiet&&p.pendingReleaseCount==0){
        p.pedalClock+=static_cast<std::uint64_t>(frames-done);
        std::fill_n(left+done,frames-done,0.f);std::fill_n(right+done,frames-done,0.f);
        if(mics)for(int c=0;c<2*micCount;++c)if(mics[c])std::fill_n(mics[c]+done,frames-done,0.f);
        if(mechOut)for(int c=0;c<2;++c)if(mechOut[c])std::fill_n(mechOut[c]+done,frames-done,0.f);
        return;
      }
      if(p.quiet){
        p.pedalClock+=static_cast<std::uint64_t>(stepCap);
        std::fill_n(left+done,stepCap,0.f);std::fill_n(right+done,stepCap,0.f);
        if(mics)for(int c=0;c<2*micCount;++c)if(mics[c])std::fill_n(mics[c]+done,stepCap,0.f);
        if(mechOut)for(int c=0;c<2;++c)if(mechOut[c])std::fill_n(mechOut[c]+done,stepCap,0.f);
        done+=stepCap;
        continue;
      }
    }
    int n=std::min(chunk-p.phase,std::min(stepCap,frames-done));
    if(p.fadeState==Impl::FadeState::fadeOut)n=std::min(n,std::max(1,p.fadeLength-p.fadeAt));
    float* at[2*micCount]{};
    if(mics)for(int c=0;c<2*micCount;++c)at[c]=mics[c]?mics[c]+done:nullptr;
    float* mechAt[2]{};
    if(mechOut)for(int c=0;c<2;++c)mechAt[c]=mechOut[c]?mechOut[c]+done:nullptr;
    const float* extAt[2]{};
    if(extIn)for(int c=0;c<2;++c)extAt[c]=extIn[c]?extIn[c]+done:nullptr;
    p.pedalClock+=static_cast<std::uint64_t>(n);
    const bool ok=p.renderChunk(left+done,right+done,mics?at:nullptr,mechOut?mechAt:nullptr,extIn?extAt:nullptr,n);
    if(!ok){
      done+=n;p.phase=0;
      if(p.fadeState==Impl::FadeState::fadeOut)finishBodyFade();
      continue;
    }
    if(p.fadeState==Impl::FadeState::fadeOut){
      const int len=std::max(1,p.fadeLength);
      for(int s=0;s<n;++s){
        const double u=static_cast<double>(p.fadeAt+s)/len;
        const float gf=static_cast<float>(.5*(1.+math::Cos(pi*u)));
        left[done+s]*=gf;right[done+s]*=gf;
        if(mics)for(int c=0;c<2*micCount;++c)if(mics[c])mics[c][done+s]*=gf;
        if(mechOut)for(int c=0;c<2;++c)if(mechOut[c])mechOut[c][done+s]*=gf;
      }
      p.fadeAt+=n;
    }
    done+=n;p.phase=(p.phase+n)%chunk;
    if(p.fadeState==Impl::FadeState::fadeOut&&p.fadeAt>=p.fadeLength)finishBodyFade();
  }
}
bool Piano::silent() const noexcept {return impl->quiet&&impl->pendingReleaseCount==0;}
Body Piano::soundingBody() const noexcept {return impl->controls.body;}
int Piano::fadeRemaining() const noexcept {
  const auto& p=*impl;
  return (!p.quiet&&p.fadeState==Impl::FadeState::fadeOut)?std::max(0,p.fadeLength-p.fadeAt):0;
}
void Piano::knockBridge(int key,float newtonSeconds) noexcept {
  if(key<0||key>=keyCount||newtonSeconds==0||!math::IsFinite(newtonSeconds))return;
  auto& p=*impl;int point=0;float b=0;bridgeSegment(p.table->keys[key],point,b);
  const float impulse=static_cast<float>(newtonSeconds*p.sampleRate);
  p.knocks[point]+=(1-b)*impulse;p.knocks[point+1]+=b*impulse;p.wake();
}
void Piano::knockCase(int key,float newtonSeconds,bool pedalHeave) noexcept {
  if(newtonSeconds==0||!math::IsFinite(newtonSeconds))return;
  auto& p=*impl;const float impulse=static_cast<float>(newtonSeconds*p.sampleRate);
  if(pedalHeave||key<0||key>=keyCount){
    p.casePulse[points]+=impulse;
    if(pedalHeave&&newtonSeconds>0)
      for(int q=points/2;q<points;++q)p.knocks[q]+=.04f*impulse;
  }else{
    const int place=p.table->bankFramePlace[key];
    const float share=p.table->bankFrameMix[key];
    p.casePulse[place]+=(1-share)*impulse;p.casePulse[place+1]+=share*impulse;
  }
  p.wake();
}
void Piano::pullKey(int key,float gain) noexcept {pullKey(key,gain,1);}
void Piano::pullKey(int key,float gain,float onsetRatio) noexcept {pullKey(key,gain,onsetRatio,-1);}
void Piano::pullKey(int key,float gain,float onsetRatio,float openStrings) noexcept {
  if(key<0||key>=keyCount)return;
  impl->pull[key]=gain;
  impl->pullAttackChange[key]=gain>=0?gain*(onsetRatio-1):0;
  impl->pullOpen[key]=openStrings;
}
void Piano::regulateKey(Body body,int key,float cents,float tone) noexcept {
  const int b=static_cast<int>(body);
  if(b<0||b>=bodyCount||key<0||key>=keyCount)return;
  KeyData& k=impl->tables[b].keys[key];k.tunedCents=cents;k.tone=tone;
  for(auto& voice:impl->voices)voice.strikeDesignReady=false;
}
Piano::KeyReport Piano::report(Body body,int key) const noexcept {
  const int b=static_cast<int>(body);
  const int bi=(b>=0&&b<bodyCount)?b:0;
  const KeyData& k=impl->tables[bi].keys[std::max(0,std::min(keyCount-1,key))];
  return {k.strings,k.partials,k.hertz,k.length,k.tension,k.inharmonicity,k.stretchCents,k.hammerMass,k.tunedCents};
}
}}
