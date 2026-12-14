#include "KeyraEngine.h"
#if defined(KEYRA_FORCE_SCALAR) && !defined(PROTOCODUSDSP_SCALAR_LANES)
#define PROTOCODUSDSP_SCALAR_LANES 1
#endif
#include "ForteOutput.h"
#include "ProtocodusDSP/Control/Smoother.h"
#include "ProtocodusDSP/Filters/OnePole.h"
#include "ProtocodusDSP/Math/Builtins.h"
#include "ProtocodusDSP/Math/FastMath.h"
#include "ProtocodusDSP/Math/Random.h"
#include "ProtocodusDSP/Math/Simd.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <limits>

namespace keyra {
namespace {
constexpr int chunk=32;

float bounded(float x,float lo=0,float hi=1) noexcept {
  return x!=x?lo:x<lo?lo:x>hi?hi:x;
}
int channelIndex(int channel) noexcept {return channel>=1&&channel<=16?channel-1:-1;}
int switchIndex(int note) noexcept {return note>=12&&note<=14?note-12:-1;}
float pedalLevel(float panel,float midi,std::uint16_t heldSwitches) noexcept {
  return heldSwitches?1.f:std::max(panel,midi);
}

// The pedal sounds within .08 of either end of its travel, so that a pedal
// which never quite reaches an end still sounds and half-pedalling between
// does not.
constexpr float pedalClear=.92f,pedalRest=.08f;
// How far down the pedal goes on lifting the dampers, of the travel the
// piano's take (PianoModel.cpp, damperGoal(): clear of the strings at .75):
// felt still grazes the strings rather than clearing them completely.
constexpr float pedalLift=.695f;
// How far a player's strikes of one key at one intended force spread, in
// level (dB): from 2.23.0, twice the library's 1.085 dB.
constexpr double touchSpreadDb=2*1.085;

struct Channel {
  std::array<std::uint16_t,88> presses{};
  std::array<bool,88> captured{};
  // Momentary C0/C#0/D0 switches have independent ownership from CC/panel.
  std::array<std::uint16_t,3> keySwitches{};
  float sustain=0,sostenuto=0,soft=0,mute=0,bend=0;
  bool sostDown=false;
};
}

struct Engine::Impl {
  std::array<Channel,16> channels{};
  int bendChannel=-1; // the last pitch wheel to set the shared strings
  std::array<float,88> lastStrikeVelocity{};
  std::array<std::uint64_t,88> lastStrikeFrame{};
  Parameters set{};
  model::Piano piano;
  // Pascals at the microphones to the output's units, for each piano: what
  // puts its typical playing at -9 VU on Reason's meter (Tools/KeyraLevels.cpp).
  static constexpr double pascalScale[]{.210244,.218792,.197041,.212490,.204376};
  static_assert(std::size(pascalScale)==model::bodyCount,"pascalScale must have one entry per Body");
  std::array<float,chunk> pianoLeft{},pianoRight{};
  // Each microphone's own output through a chunk, held back by the output
  // stage's look-ahead to meet the mix: a chunk is written to the ring and
  // then read back at that delay, so the two together must fit it.
  static constexpr int micRing=2048;
  static_assert(ForteOutput::maxDelay+chunk<=micRing,"the microphone ring holds the output stage's delay and a chunk");
  static_assert((micRing&(micRing-1))==0,"the rings are indexed by a mask");
  std::array<std::array<float,chunk>,2*model::micCount> micChunk{};
  std::array<std::array<float,micRing>,2*model::micCount> micDelay{};
  std::array<std::array<float,chunk>,2> mechChunk{};
  std::array<std::array<float,micRing>,2> mechDelay{};
  int micAt=0;
  bool micWanted[2*model::micCount]{};
  bool mechWanted[2]{};
  double sampleRate=48000,gain=.7,width=Parameters{}.width;
  double smooth=0;
  protocodus::dsp::filters::DcBlocker dcL,dcR;
  std::uint64_t clock=0; // samples processed since reset, asleep or not
  bool steady=false;
  protocodus::dsp::math::Random touchRng{1};  // the strikes' own draws; from 1 on reset
  protocodus::dsp::math::Random chanceRng{1}; // the action's own draws; from 1 on reset
  bool sleeping=true;
  int silentDrain=0;
  bool pedalHeld=false; // the sustain pedal's dampers off the strings
  ForteOutput output;
  float wheelMute=0;

  void capture(int ch) noexcept {
    auto& state=channels[ch];
    const bool down=pedalLevel(set.sostenuto,state.sostenuto,state.keySwitches[1])>=.5f;
    if(down&&!state.sostDown)
      for(int n=0;n<88;++n)state.captured[n]=state.presses[n]>0;
    if(!down)state.captured.fill(false);
    state.sostDown=down;
  }
  float sharedSustain() const noexcept {
    float sustain=set.sustain;
    for(const auto& channel:channels)
      sustain=std::max(sustain,pedalLevel(set.sustain,channel.sustain,channel.keySwitches[2]));
    return sustain;
  }
  void wake() noexcept {
    // Start the first sound at the chosen mix even if the change came
    // on the same frame, or All Sound Off interrupted a glide.
    if(sleeping){gain=set.gain;width=set.width;}
    sleeping=false;silentDrain=output.DelaySamples();
  }
  std::uint32_t nextChance() noexcept {
    if(steady)return 0;
    const std::uint32_t w=static_cast<std::uint32_t>(chanceRng.Next());
    return w?w:1u;
  }
  void strike(int note,float velocity,int ch) noexcept {
    wake();
    auto& channel=channels[ch];const int key=note-21;
    if(channel.presses[key]<std::numeric_limits<std::uint16_t>::max())++channel.presses[key];
    const double pedal=pedalLevel(set.soft,channel.soft,channel.keySwitches[0]);
    const double vel=bounded(velocity);
    lastStrikeVelocity[key]=static_cast<float>(vel);
    lastStrikeFrame[key]=clock;
    // No two strikes land alike: each moves the blow's level by a draw of
    // spread touchSpreadDb (four uniform draws summed, within 2*sqrt(3)
    // spreads). Toward either end of the velocity range the move narrows
    // smoothly within the room left (model::touchDb), the same both ways: clipped
    // there instead (to 3.3.0), the top velocities only ever landed softer,
    // 127 sounding like 100 to 120 on about half its strikes, and the bottom
    // ones only louder. Every velocity now keeps its level on average, and
    // 1 and 127 land exactly.
    double draw=0.;
    for(int k=0;k<4;++k)draw+=touchRng.Uniform()-.5;
    const double touchDb=steady?0.:model::touchDb(static_cast<float>(vel),set.dynamics,
        static_cast<float>(touchSpreadDb*2*protocodus::dsp::math::Sqrt(3.)),static_cast<float>(draw/2));
    const std::uint32_t strikeWord=steady?0u:static_cast<std::uint32_t>(touchRng.Next());
    const std::uint32_t strikeChance=steady?0u:(strikeWord?strikeWord:1u);
    piano.holdDamper(key,true);
    piano.triggerKeyDown(key,static_cast<float>(vel),nextChance());
    piano.strike(key,bounded(model::touched(static_cast<float>(vel),static_cast<float>(touchDb),set.dynamics),model::softestVelocity,model::hardestVelocity),
                 static_cast<float>(pedal),strikeChance);
  }
  void syncKeyDamper(int key) noexcept {
    bool held=false;
    for(const auto& channel:channels)
      if(channel.presses[key]>0||channel.captured[key]){held=true;break;}
    piano.holdDamper(key,held);
  }
  void syncPiano() noexcept {
    float wheel=0;
    for(const auto& channel:channels)wheel=std::max(wheel,channel.mute);
    if(wheel!=wheelMute){wheelMute=wheel;applyControls();}
    for(int key=0;key<88;++key)syncKeyDamper(key);
    piano.setPedal(sharedSustain(),pedalLift);
    if(!piano.silent())wake();
  }
  void applyControls() noexcept {
    model::Controls c;
    c.body=set.body;c.hammer=set.hammer;c.age=set.age;c.detune=set.detune;c.stretch=set.stretch;c.dynamics=set.dynamics;
    c.lid=set.lid;c.soundboard=set.soundboard;c.sympathetic=set.sympathetic;c.duplex=set.duplex;
    for(int m=0;m<model::micCount;++m){c.mic[m]=set.mic[m];c.invert[m]=set.invert[m];}
    c.room=set.room;c.roomHeard=set.roomHeard;c.tuning=set.tuning;c.temperament=set.temperament;
    c.felt=set.felt;c.mute=std::max(set.mute,wheelMute);
    c.mechanics=set.mechanics;
    c.preparation=set.preparation;c.prepAmount=set.prepAmount;c.prepPosition=set.prepPosition;
    piano.setControls(c);
  }
  void release(int note,float releaseVelocity) noexcept {
    const int key=note-21;
    for(const auto& owner:channels)if(owner.presses[key])return;
    const double held=static_cast<double>(clock-lastStrikeFrame[key])/sampleRate;
    const float contact=[&]{
      for(const auto& owner:channels)if(owner.captured[key])return 0.f;
      if(key<piano.firstUndampedKey())return piano.damperWeight(key);
      const float s=std::min(sharedSustain(),static_cast<float>(pedalLift));
      const double u=s<=.2f?0.:s>=.75f?1.:(s-.2)/.55;
      const double on=1.-u;
      return static_cast<float>(on*on);
    }();
    piano.triggerKeyUp(key,lastStrikeVelocity[key],static_cast<float>(held),contact,nextChance(),releaseVelocity);
    if(!piano.silent())wake();
  }
  void soundPedal(bool down) noexcept {
    piano.triggerPedal(down,nextChance());
    if(!piano.silent())wake();
  }
  void pedalEdge(bool audible=true) noexcept {
    const float level=sharedSustain();
    piano.setPedal(level,pedalLift);
    const bool held=level>=pedalClear||(pedalHeld&&level>pedalRest);
    if(audible&&held!=pedalHeld)soundPedal(held);
    pedalHeld=held;
  }
  void render(float* left,float* right,float* const* mics,float* const* mechOut,const float* const* extIn,int frames) noexcept {
    const int rem=piano.fadeRemaining();
    if(rem>0&&rem<frames){
      render(left,right,mics,mechOut,extIn,rem);
      float* shifted[2*model::micCount]{};
      if(mics)for(int c=0;c<2*model::micCount;++c)shifted[c]=mics[c]?mics[c]+rem:nullptr;
      float* mechShifted[2]{};
      if(mechOut)for(int c=0;c<2;++c)mechShifted[c]=mechOut[c]?mechOut[c]+rem:nullptr;
      const float* extShifted[2]{};
      if(extIn)for(int c=0;c<2;++c)extShifted[c]=extIn[c]?extIn[c]+rem:nullptr;
      render(left+rem,right+rem,mics?shifted:nullptr,mechOut?mechShifted:nullptr,extIn?extShifted:nullptr,frames-rem);
      return;
    }
    float* own[2*model::micCount]{};
    // A channel not asked for leaves its delay behind; asked for again, it
    // starts from silence rather than from what it held then.
    for(int c=0;c<2*model::micCount;++c){const bool wanted=mics&&mics[c];
      if(wanted&&!micWanted[c])micDelay[c].fill(0.f);
      micWanted[c]=wanted;own[c]=wanted?micChunk[c].data():nullptr;}
    float* mechOwn[2]{};
    for(int c=0;c<2;++c){const bool wanted=mechOut&&mechOut[c];
      if(wanted&&!mechWanted[c])mechDelay[c].fill(0.f);
      mechWanted[c]=wanted;mechOwn[c]=wanted?mechChunk[c].data():nullptr;}
    const double scale=pascalScale[static_cast<int>(piano.soundingBody())];
    const bool wasActive=!piano.silent();
    piano.process(pianoLeft.data(),pianoRight.data(),mics?own:nullptr,mechOut?mechOwn:nullptr,extIn,frames);
    if(wasActive||!piano.silent())silentDrain=output.DelaySamples();
    else silentDrain=std::max(0,silentDrain-frames);
    const int late=output.DelaySamples();
    const int writeAt=micAt&(micRing-1),firstW=std::min(frames,micRing-writeAt);
    const int readAt=(micAt-late)&(micRing-1),firstR=std::min(frames,micRing-readAt);
    if(mics){
      for(int c=0;c<2*model::micCount;++c)if(mics[c]){
        auto& line=micDelay[c];const float* src=micChunk[c].data();float* dst=mics[c];
        for(int i=0;i<firstW;++i)line[writeAt+i]=static_cast<float>(scale*src[i]);
        for(int i=firstW;i<frames;++i)line[i-firstW]=static_cast<float>(scale*src[i]);
        std::copy_n(line.data()+readAt,firstR,dst);
        if(firstR<frames)std::copy_n(line.data(),frames-firstR,dst+firstR);
      }
    }
    if(mechOut){
      namespace math=protocodus::dsp::math;
      const auto limitMechSpan=[scale](const float* src,float* out,int count) noexcept {
        const math::Float4 vScale=math::Float4::Splat(static_cast<float>(scale));
        const math::Float4 vKnee=math::Float4::Splat(.88f);
        const math::Float4 vHead=math::Float4::Splat(.10f);
        const math::Float4 vInvHead=math::Float4::Splat(10.f);
        const math::Float4 vZero=math::Float4::Splat(0.f);
        int i=0;
        for(;i+4<=count;i+=4){
          const math::Float4 v=vScale*math::Float4::Load(src+i);
          const math::Float4 a=math::Abs(v);
          const math::Int4 over=a>vKnee;
          if(!math::AnyTrue(over)){
            v.Store(out+i);
          }else{
            const math::Float4 excess=math::Max(a-vKnee,vZero)*vInvHead;
            const math::Float4 shaped=math::MulAdd(vKnee,vHead,math::Tanh(excess));
            math::Select(over,math::Copysign(shaped,v),v).Store(out+i);
          }
        }
        for(;i<count;++i){
          const double v=scale*src[i];
          const double a=math::Abs(v);
          if(a<=.88){out[i]=static_cast<float>(v);continue;}
          const double shaped=.88+.10*math::Tanh((a-.88)/.10);
          out[i]=static_cast<float>(v<0.?-shaped:shaped);
        }
      };
      for(int c=0;c<2;++c)if(mechOut[c]){
        auto& line=mechDelay[c];const float* src=mechChunk[c].data();float* dst=mechOut[c];
        limitMechSpan(src,line.data()+writeAt,firstW);
        if(firstW<frames)limitMechSpan(src+firstW,line.data(),frames-firstW);
        std::copy_n(line.data()+readAt,firstR,dst);
        if(firstR<frames)std::copy_n(line.data(),frames-firstR,dst+firstR);
      }
    }
    micAt=(micAt+frames)&(micRing-1);
    for(int i=0;i<frames;++i){
      width=protocodus::dsp::control::SettlingGlide(width,static_cast<double>(set.width),smooth);
      gain=protocodus::dsp::control::SettlingGlide(gain,static_cast<double>(set.gain),smooth);
      const double l=scale*pianoLeft[i],r=scale*pianoRight[i];
      // The pairs' own image at Width 0.75; narrower towards mono, wider above.
      const double mid=(l+r)*.5,side=(l-r)*.5*width/.75;
      const double outL=mid+side,outR=mid-side;
      // Remove DC before measuring stereo peaks and applying the output gain.
      const double hpL=dcL.Process(outL),hpR=dcR.Process(outR);
      const auto frame=output.Process(hpL*gain,hpR*gain);
      left[i]=frame[0];right[i]=frame[1];
    }
  }
};

Engine::Engine(double sampleRate):impl(new Impl){prepare(sampleRate);}
Engine::~Engine()=default;
void Engine::prepare(double sampleRate){
  auto& p=*impl;p.sampleRate=sampleRate==sampleRate?std::max(8000.,std::min(192000.,sampleRate)):48000.;
  p.smooth=1-protocodus::dsp::math::Exp(-1/(.012*p.sampleRate));
  p.dcL.Set(p.sampleRate,10.);
  p.dcR.Set(p.sampleRate,10.);
  p.output.Prepare(p.sampleRate);
  p.piano.prepare(p.sampleRate);p.applyControls();
  reset();
}
void Engine::reset() noexcept {
  auto& p=*impl;
  for(auto& channel:p.channels)channel=Channel{};
  p.bendChannel=-1;
  p.lastStrikeVelocity.fill(0.f);
  p.lastStrikeFrame.fill(0);
  p.clock=0;p.touchRng=protocodus::dsp::math::Random(1);p.chanceRng=protocodus::dsp::math::Random(1);p.gain=p.set.gain;p.width=p.set.width;
  p.sleeping=true;p.silentDrain=0;
  p.dcL.Reset();p.dcR.Reset();
  p.output.Reset();for(auto& line:p.micDelay)line.fill(0.f);for(auto& line:p.mechDelay)line.fill(0.f);p.micAt=0;
  for(int ch=0;ch<16;++ch)p.capture(ch);
  p.pedalHeld=false;p.pedalEdge(false);
  p.piano.reset();p.wheelMute=-1;p.syncPiano();
}
void Engine::setParameters(const Parameters& input) noexcept {
  auto& p=*impl;auto& set=p.set;
  set=input;
  set.gain=bounded(input.gain,0,2);set.width=bounded(input.width);set.room=bounded(input.room);
  set.dynamics=bounded(input.dynamics);
  // Wrappers combine their 400..480 Hz user range with host master tuning.
  set.tuning=bounded(input.tuning,300,600);set.mute=bounded(input.mute);
  set.sustain=bounded(input.sustain);set.sostenuto=bounded(input.sostenuto);set.soft=bounded(input.soft);
  set.mechanics=bounded(input.mechanics,0,maximumMechanicsGain);
  set.prepAmount=bounded(input.prepAmount);set.prepPosition=bounded(input.prepPosition,.08f,.50f);
  if(static_cast<int>(set.body)<0||static_cast<int>(set.body)>=model::bodyCount)set.body=model::Body::concertGrand;
  if(static_cast<int>(set.temperament)<0||static_cast<int>(set.temperament)>=model::temperamentCount)set.temperament=model::Temperament::equal;
  if(static_cast<int>(set.preparation)<0||static_cast<int>(set.preparation)>=model::preparationCount)set.preparation=model::Preparation::none;
  for(int ch=0;ch<16;++ch)p.capture(ch);
  p.applyControls();
  p.pedalEdge();
  p.syncPiano();
}
void Engine::noteOn(int note,float velocity,int channel) noexcept {
  const int ch=channelIndex(channel);if(ch<0)return;
  if(!(velocity>0)){noteOff(note,channel);return;}
  const int sw=switchIndex(note);
  if(sw>=0){
    auto& count=impl->channels[ch].keySwitches[sw];
    if(count<std::numeric_limits<std::uint16_t>::max())++count;
    if(sw==1)impl->capture(ch);
    if(sw==2)impl->pedalEdge();
    impl->syncPiano();
    return;
  }
  if(note<21||note>108)return;
  impl->strike(note,bounded(velocity),ch);
}
void Engine::noteOff(int note,int channel) noexcept {noteOff(note,.5f,channel);}
void Engine::noteOff(int note,float releaseVelocity01,int channel) noexcept {
  const int ch=channelIndex(channel);if(ch<0)return;
  const int sw=switchIndex(note);
  if(sw>=0){
    auto& count=impl->channels[ch].keySwitches[sw];if(count>0)--count;
    if(sw==1)impl->capture(ch);
    if(sw==2)impl->pedalEdge();
    impl->syncPiano();
    return;
  }
  if(note<21||note>108)return;
  auto& count=impl->channels[ch].presses[note-21];
  if(count>0&&--count==0){impl->syncKeyDamper(note-21);impl->release(note,bounded(releaseVelocity01));}
}
void Engine::controlChange(int cc,int value,int channel) noexcept {
  const int ch=channelIndex(channel);if(ch<0)return;
  auto& p=*impl;auto& state=p.channels[ch];const float amount=bounded(value/127.f);
  if(cc==1)state.mute=amount;
  else if(cc==64){state.sustain=amount;p.pedalEdge();}
  else if(cc==66){state.sostenuto=amount;p.capture(ch);}
  else if(cc==67)state.soft=amount;
  else if(cc==123){
    const auto released=state.presses;
    state.presses.fill(0);state.keySwitches.fill(0);p.capture(ch);p.pedalEdge(false);
    p.syncPiano();
    for(int key=0;key<model::keyCount;++key)if(released[key])p.release(key+21,.5f);
    return;
  }
  else if(cc==120){
    state.presses.fill(0);state.keySwitches.fill(0);state.captured.fill(false);p.capture(ch);p.pedalEdge(false);
    p.piano.reset();
    if(p.bendChannel>=0)p.piano.setBend(p.channels[p.bendChannel].bend);
    p.dcL.Reset();p.dcR.Reset();p.output.Reset();for(auto& line:p.micDelay)line.fill(0.f);for(auto& line:p.mechDelay)line.fill(0.f);p.micAt=0;
    p.sleeping=true;p.silentDrain=0;
  }else if(cc==121){
    state.sustain=state.sostenuto=state.soft=state.mute=state.bend=0;
    // Resetting MIDI CC sources is not a new edge on a held panel/switch.
    p.capture(ch);p.pedalEdge(false);
    if(p.bendChannel==ch){p.bendChannel=-1;p.piano.setBend(0);}
  }
  else return;
  p.syncPiano();
}
void Engine::pitchBend(float semitones,int channel) noexcept {
  const int ch=channelIndex(channel);if(ch<0)return;
  // The strings are one piano's: the latest bend moves them all.
  impl->bendChannel=ch;
  impl->channels[ch].bend=bounded(semitones,-48,48);impl->piano.setBend(impl->channels[ch].bend);
}
PedalState Engine::pedalState(int channel) const noexcept {
  PedalState state;
  if(channel<0||channel>16)return state;
  const int first=channel==0?0:channel-1,last=channel==0?16:channel;
  const auto& p=*impl;
  for(int ch=first;ch<last;++ch){const auto& c=p.channels[ch];
    state.sustain=std::max(state.sustain,pedalLevel(p.set.sustain,c.sustain,c.keySwitches[2]));
    state.sostenuto=std::max(state.sostenuto,pedalLevel(p.set.sostenuto,c.sostenuto,c.keySwitches[1]));
    state.soft=std::max(state.soft,pedalLevel(p.set.soft,c.soft,c.keySwitches[0]));
  }
  return state;
}
int Engine::outputLatencySamples() const noexcept {return impl->output.DelaySamples();}
bool Engine::silent() const noexcept {return impl->sleeping;}
void Engine::setSteadyStrikesForMeasurement(bool enabled) noexcept {impl->steady=enabled;}
void Engine::setMechanicsOutputEnabled(bool enabled) noexcept {impl->piano.setMechanicsOutputEnabled(enabled);}
void Engine::process(float* left,float* right,int frames) noexcept {process(left,right,nullptr,nullptr,nullptr,frames);}
void Engine::process(float* left,float* right,float* const* mics,int frames) noexcept {process(left,right,mics,nullptr,nullptr,frames);}
void Engine::process(float* left,float* right,float* const* mics,float* const* mechOut,const float* const* extIn,int frames) noexcept {
  if(!left||!right||frames<=0)return;
  auto& p=*impl;
  p.clock+=static_cast<std::uint64_t>(frames);
  if(p.sleeping&&extIn&&(extIn[0]||extIn[1])){
    for(int s=0;s<frames;++s){
      const float a=extIn[0]?extIn[0][s]:0.f,b=extIn[1]?extIn[1][s]:0.f;
      if((protocodus::dsp::math::IsFinite(a)&&protocodus::dsp::math::Abs(a)>1e-7f)
         ||(protocodus::dsp::math::IsFinite(b)&&protocodus::dsp::math::Abs(b)>1e-7f)){
        p.wake();
        break;
      }
    }
  }
  if(p.sleeping){
    // The silent piano also times continuous pedal travel between events.
    p.piano.process(left,right,mics,mechOut,nullptr,frames);
    p.gain=p.set.gain;p.width=p.set.width;
    return;
  }
  int done=0;
  while(done<frames){
    const int n=std::min(frames-done,chunk);
    float* at[2*model::micCount]{};
    if(mics)for(int c=0;c<2*model::micCount;++c)at[c]=mics[c]?mics[c]+done:nullptr;
    float* mechAt[2]{};
    if(mechOut)for(int c=0;c<2;++c)mechAt[c]=mechOut[c]?mechOut[c]+done:nullptr;
    const float* extAt[2]{};
    if(extIn)for(int c=0;c<2;++c)extAt[c]=extIn[c]?extIn[c]+done:nullptr;
    p.render(left+done,right+done,mics?at:nullptr,mechOut?mechAt:nullptr,extIn?extAt:nullptr,n);
    done+=n;
  }
  if(p.piano.silent()&&p.silentDrain==0&&protocodus::dsp::math::Abs(p.dcL.y1)+protocodus::dsp::math::Abs(p.dcR.y1)<1e-14){
    p.sleeping=true;p.silentDrain=0;p.dcL.Reset();p.dcR.Reset();
    p.output.Reset();
    for(auto& line:p.micDelay)line.fill(0.f);
    for(auto& line:p.mechDelay)line.fill(0.f);
    p.micAt=0;
  }
}
}
