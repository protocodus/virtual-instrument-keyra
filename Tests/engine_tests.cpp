// The engine's contracts as a front end meets them: the keys, pedals and
// controllers, the action's noises beside the strings, every control's
// effect, and the real-time rules. The model's own physics are in
// piano_model_tests.cpp.
//
// Two settings take the engine's two sources apart: `strings()` plays with
// Mechanics at 0, so only the model sounds, and `action()` with every
// microphone pair at 0, so only the action does: the room is heard in the
// microphones alone (2.18.0). A measure without the room sets roomHeard
// false: since 2.18.0 Room is the room's size, and 0 a small room.
#include "DSP/KeyraEngine.h"
#include "DSP/KeyraPresets.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <thread>
#include <vector>

namespace {
bool trap=false;std::size_t allocations=0;int failures=0;
void check(bool condition,const char* message){if(!condition){std::cerr<<"FAIL: "<<message<<'\n';++failures;}}
constexpr double pi=3.14159265358979323846;
using Audio=std::vector<float>;
struct Take {
  Audio audio;double rate=48000;
  std::size_t at(double seconds) const {return std::min(audio.size()/2,static_cast<std::size_t>(std::lround(seconds*rate)));}
  // RMS level of both channels over a span, dB re full scale.
  double db(double from,double to) const {
    double sum=0;const std::size_t a=at(from),b=at(to);
    for(std::size_t i=2*a;i<2*b;++i)sum+=static_cast<double>(audio[i])*audio[i];
    return 10*std::log10(sum/std::max<std::size_t>(1,2*(b-a))+1e-30);
  }
  double peak(double from,double to) const {
    double top=0;for(std::size_t i=2*at(from);i<2*at(to);++i)top=std::max(top,std::abs(static_cast<double>(audio[i])));
    return top;
  }
  // The level of one frequency in the mid channel over a span (Hann window), dB.
  double tone(double hz,double from,double to) const {
    const std::size_t a=at(from),n=at(to)-a;double re=0,im=0;
    for(std::size_t i=0;i<n;++i){
      const double x=.5*(audio[2*(a+i)]+audio[2*(a+i)+1])*(.5-.5*std::cos(2*pi*i/(n-1))),w=2*pi*hz*i/rate;
      re+=x*std::cos(w);im+=x*std::sin(w);}
    return 20*std::log10(4*std::hypot(re,im)/n+1e-15);
  }
  // The strongest frequency within `cents` of `hz`, to a tenth of a cent.
  double pitch(double hz,double from,double to,double cents=70) const {
    double best=hz,top=-400;
    for(double step:{5.,.5,.1}){const double centre=best,span=step==5.?cents:step*10;
      for(double c=-span;c<=span;c+=step){const double f=centre*std::pow(2.,c/1200),level=tone(f,from,to);
        if(level>top){top=level;best=f;}}}
    return best;
  }
  // The share of a span's power above `hz`, dB: both channels through a
  // fourth-order Butterworth high-pass (two state-variable sections).
  double above(double hz,double from,double to) const {
    const double g=std::tan(pi*hz/rate);double high=0,all=0;
    for(int ch=0;ch<2;++ch){double state[2][2]{};
      for(std::size_t i=at(from);i<at(to);++i){double x=audio[2*i+ch];all+=x*x;
        for(int stage=0;stage<2;++stage){const double r=stage?.765367:1.847759;double* s=state[stage];
          const double hp=(x-(r+g)*s[0]-s[1])/(1+r*g+g*g),bp=g*hp+s[0],lp=g*bp+s[1];
          s[0]=g*hp+bp;s[1]=g*bp+lp;x=hp;}
        high+=x*x;}}
    return 10*std::log10((high+1e-30)/(all+1e-30));
  }
  // How alike the channels are over a span, -1 to 1.
  double correlation(double from,double to) const {
    double ll=0,rr=0,lr=0;
    for(std::size_t i=at(from);i<at(to);++i){const double l=audio[2*i],r=audio[2*i+1];ll+=l*l;rr+=r*r;lr+=l*r;}
    return lr/std::sqrt(ll*rr+1e-30);
  }
  bool safe() const {return std::all_of(audio.begin(),audio.end(),[](float x){return std::isfinite(x)&&x>=-1&&x<=1;});}
};
void render(keyra::Engine& engine,Take& take,double seconds,int block=127){
  std::array<float,512> l{},r{};
  int left=static_cast<int>(std::lround(seconds*take.rate));
  while(left>0){const int n=std::min(block,left);engine.process(l.data(),r.data(),n);
    for(int i=0;i<n;++i){take.audio.push_back(l[static_cast<std::size_t>(i)]);take.audio.push_back(r[static_cast<std::size_t>(i)]);}
    left-=n;}
}
// Strikes at exactly the velocity given, on an engine started afresh with
// these controls: constructing one designs every piano, so the tests share it.
struct Bench {
  keyra::Engine engine{48000};
  Take take;
  Bench(){engine.setSteadyStrikesForMeasurement(true);}
  void start(const keyra::Parameters& parameters){engine.setParameters(parameters);engine.reset();take=Take{};}
  void run(double seconds){render(engine,take,seconds);}
  double now() const {return take.audio.size()/2/take.rate;}
};
keyra::Parameters strings(){keyra::Parameters p;p.mechanics=0;return p;}
// With physical mechanics unified inside PianoModel (2.29.0), all action sounds
// radiate through the board, air and microphones; tests isolate mechanics by
// subtracting a matched mechanics=0 run or triggering pedal-only events.
keyra::Parameters action(){keyra::Parameters p;p.mechanics=1;return p;}
double hertz(int note,double a4=440){return a4*std::pow(2.,(note-69)/12.);}
double cents(double f,double reference){return 1200*std::log2(f/reference);}
}
void* operator new(std::size_t size){if(trap)++allocations;if(void* p=std::malloc(size))return p;throw std::bad_alloc();}
void* operator new[](std::size_t size){return ::operator new(size);}
void operator delete(void* p) noexcept {std::free(p);}void operator delete[](void* p) noexcept {std::free(p);}
void operator delete(void* p,std::size_t) noexcept {std::free(p);}void operator delete[](void* p,std::size_t) noexcept {std::free(p);}

namespace {
void checkIdleLevels(Bench& b){
  auto& e=b.engine;
  const auto attack=[&](float gain,float width,bool prime){
    b.start(keyra::Parameters{});
    auto p=keyra::Parameters{};p.gain=gain;p.width=width;
    e.setParameters(p);
    if(prime)b.run(1./b.take.rate);
    b.take={};e.noteOn(60,.85f);b.run(.04);
    return b.take;
  };
  const auto muted=attack(0,.82f,false);
  check(std::all_of(muted.audio.begin(),muted.audio.end(),[](float v){return v==0.f;}),
        "gain zero silences a same-frame attack on an idle piano");
  const auto immediate=attack(.25f,0,false),primed=attack(.25f,0,true);
  check(immediate.safe()&&immediate.audio==primed.audio,
        "an idle gain or width change takes effect without a priming buffer");
  b.start(keyra::Parameters{});
  e.noteOn(55,.8f);b.run(.01);
  auto p=keyra::Parameters{};p.gain=0.f;e.setParameters(p);
  e.controlChange(120,0);
  b.take={};e.noteOn(67,.8f);b.run(.04);
  check(std::all_of(b.take.audio.begin(),b.take.audio.end(),[](float v){return v==0.f;}),
        "All Sound Off clears the previous output glide on wake");
}

void checkReleaseVelocity(Bench& b){
  const auto release=[&](float velocity,float mechanics){
    auto p=strings();p.roomHeard=false;p.sympathetic=0;p.gain=.1f;
    b.start(p);b.engine.noteOn(60,.85f,3);b.run(.12);
    p.mechanics=mechanics;b.engine.setParameters(p);
    if(velocity<0)b.engine.noteOff(60,3);
    else b.engine.noteOff(60,velocity,3);
    b.take={};b.run(.25);return b.take;
  };
  check(release(-1,1).audio==release(.5f,1).audio,"legacy noteOff matches explicit neutral release on the same channel");
  const Take slow=release(.1f,0),fast=release(.95f,0);
  check(fast.db(.06,.18)<slow.db(.06,.18)-.2,"faster release seats the damper sooner with Mechanics off");
  const auto actionDb=[&](float velocity,const Take& stringsOnly){
    Take t=release(velocity,1);
    for(std::size_t i=0;i<t.audio.size();++i)t.audio[i]-=stringsOnly.audio[i];
    return t.db(.005,.08);
  };
  check(actionDb(.95f,fast)>actionDb(.1f,slow)+2.,"faster release makes a louder key return");

  // After the pedal has caught the note, the pedal sets the speed of
  // the next fall. Keep key-up speed on the hammer for quick restrikes.
  const auto pedalTail=[&](int cc,int amount,float velocity,bool afterPedal){
    auto p=strings();p.roomHeard=false;p.sympathetic=0;p.gain=.15f;
    b.start(p);b.engine.noteOn(60,.9f);b.run(.05);
    b.engine.controlChange(cc,amount);b.run(.05);b.engine.noteOff(60,velocity,1);
    if(afterPedal){b.run(.5);b.engine.controlChange(cc,0);}
    b.take={};b.run(.2);return b.take.db(.06,.18);
  };
  for(int cc:{64,66}){
    const double delta=pedalTail(cc,127,.95f,true)-pedalTail(cc,127,.05f,true);
    check(std::abs(delta)<.1,"pedal release after a held note is independent of the earlier key-up speed");
  }
  const auto muteTail=[&](float velocity){
    auto p=strings();p.roomHeard=false;p.sympathetic=0;
    b.start(p);b.engine.noteOn(96,.9f);b.run(.1);b.engine.noteOff(96,velocity,1);
    b.run(.2);b.take={};p.mute=1.f;b.engine.setParameters(p);b.run(.15);
    check(b.take.safe()&&b.take.db(0,.1)>-90.,"an undamped note is still audible when muted");
    return b.take.audio;
  };
  check(muteTail(.05f)==muteTail(.95f),"Mute on a damperless key ignores prior key-up velocity");
  const auto response=[&](int amount){
    return pedalTail(64,amount,.05f,false)-pedalTail(64,amount,.95f,false);
  };
  const double half=response(60);
  check(half>.02&&half<response(0)&&half>response(127),"half pedal keeps an intermediate key-up response");
  check(std::abs(response(59)-half)<.2&&std::abs(response(61)-half)<.2,
        "key-up response changes smoothly through the half pedal");
}

void checkReleaseSpectrum(Bench& b){
  // Compare a hard A2 held open with the same strike released at 90 ms.
  // The damper should quiet the body without stripping the upper partials
  // as quickly as the old pointwise slope loss (over 14 dB on both pianos).
  struct Bands{double body,treble;};
  for(auto body:{keyra::model::Body::concertGrand,keyra::model::Body::upright}){
    auto p=strings();p.body=body;p.roomHeard=false;p.sympathetic=0;p.gain=.15f;
    const auto measure=[&](bool release){
      b.start(p);
      constexpr double gate=.090,span=.035;
      const double from=.125+b.engine.outputLatencySamples()/b.take.rate;
      b.engine.noteOn(45,1.f);b.run(gate);
      if(release)b.engine.noteOff(45);
      b.run(from+span-gate);
      check(b.take.safe(),"forte release spectrum stays finite and bounded");
      // Sum power in the Hann-windowed bins from 125 to 160 ms after impact.
      const double bin=b.take.rate/(b.take.at(from+span)-b.take.at(from));
      const auto band=[&](double lo,double hi){
        double power=0;
        for(int i=1;i*bin<hi;++i)
          if(i*bin>=lo)power+=std::pow(10.,b.take.tone(i*bin,from,from+span)/10);
        return 10*std::log10(power);
      };
      return Bands{band(200,1000),band(2500,6000)};
    };
    const auto held=measure(false),released=measure(true);
    const double low=held.body-released.body,high=held.treble-released.treble;
    std::cout<<keyra::bodyNames[static_cast<int>(body)]<<" A2 release attenuates 200-1000 Hz by "
             <<low<<" dB and 2.5-6 kHz by "<<high<<" dB\n";
    check(low>2&&low<10,"the damper attenuates the low and middle partials of A2");
    check(high>5&&high<13,"a short forte A2 retains treble as the damper seats");
    // In the close Disklavier A2 take, the high band lost 2.88 dB
    // more than the body at release. Allow differences in instrument
    // and recording while catching the previous 5–6 dB extra loss.
    check(high-low<4.5,"the treble and body of a short A2 decay together");
  }
}

void checkClosePair(Bench& b){
  // The field of one board mode can be quite even while the delayed
  // radiation cancels it. These were the biggest persistent losses at
  // normal width. Measure the combined sound, including the room.
  using Body=keyra::model::Body;
  const auto energy=[&]{
    b.run(.51);
    double ll=0,rr=0,mm=0;
    const auto delay=static_cast<std::size_t>(b.engine.outputLatencySamples());
    for(auto i=b.take.at(.05)+delay;i<b.take.at(.5)+delay;++i){
      const double l=b.take.audio[2*i],r=b.take.audio[2*i+1];
      ll+=l*l;rr+=r*r;mm+=.25*(l+r)*(l+r);
    }
    return std::array<double,3>{ll,rr,mm};
  };
  struct Spot{Body body;int note;bool factory=false;};
  for(auto spot:{Spot{Body::concertGrand,81},Spot{Body::upright,82},
                 Spot{Body::studioGrand,94},Spot{Body::babyGrand,68},
                 Spot{Body::parlorGrand,80},Spot{Body::upright,92},
                 Spot{Body::babyGrand,83},
                 // Neighbouring top notes used to jump from 10 dB left
                 // to 13 dB right on the factory Concert Grand.
                 Spot{Body::concertGrand,105,true},Spot{Body::concertGrand,106,true}}){
    keyra::Parameters p;p.body=spot.body;
    if(spot.factory)p=keyra::withPreset(p,keyra::factoryPresets.front());
    b.engine.setSteadyStrikesForMeasurement(!spot.factory);
    b.start(p);
    b.engine.noteOn(spot.note,96.f/127);
    const auto [ll,rr,mm]=energy();
    check(b.take.safe()&&ll>0&&rr>0,"close pair has two live channels");
    check(2*mm>.08*(ll+rr),"the close pair does not lose 11 dB when summed to mono");
    check(std::max(ll,rr)<16*std::min(ll,rr),"neither close channel falls 12 dB behind");
    if(spot.factory)check(std::max(ll,rr)<10*std::min(ll,rr),"factory high treble stays within 10 dB across channels");
  }
  // A weak fundamental can fall into a different radiation null at
  // low velocity, with the lid partway open or after a tuning change.
  struct FieldSpot { Body body; int note,velocity; float tuning,lid,detune; };
  for(auto spot:{FieldSpot{Body::concertGrand,64,8,440,1,.3f},
                 FieldSpot{Body::parlorGrand,65,8,440,1,.3f},
                 FieldSpot{Body::babyGrand,80,25,436,.8f,.05f},
                 FieldSpot{Body::babyGrand,65,8,440,1,.3f},
                 FieldSpot{Body::upright,66,8,440,1,.3f},
                 FieldSpot{Body::studioGrand,62,1,440,1,.3f},
                 FieldSpot{Body::studioGrand,94,40,440,1,.3f}}){
    keyra::Parameters p;p.body=spot.body;p.tuning=spot.tuning;p.lid=spot.lid;p.detune=spot.detune;
    b.engine.setSteadyStrikesForMeasurement(false);
    b.start(p);b.engine.noteOn(spot.note,spot.velocity/127.f);
    const auto [ll,rr,mm]=energy();
    check(b.take.safe()&&std::max(ll,rr)<10*std::min(ll,rr)&&2*mm>.1*(ll+rr),
          "soft Close notes keep both channels and the mono sum within 10 dB");
  }
  b.engine.setSteadyStrikesForMeasurement(true);
}

void checkRepetition(Bench& b){
  // Overlapping contacts on one key can end in reverse slot order.
  // The backcheck follows the last departure in time, regardless of
  // where the host splits the block.
  const auto overlap=[&](int block){
    b.start(keyra::Parameters{});
    b.engine.noteOn(60,.7f,1);
    render(b.engine,b.take,31./b.take.rate,block);
    b.engine.noteOn(60,1.f,2);
    render(b.engine,b.take,.05,block);
    return b.take;
  };
  const auto full=overlap(32),split=overlap(1);
  check(full.safe()&&full.audio==split.audio,"overlapping hammer catches are independent of host block size");

  // Sostenuto holds the damper clear and Mechanics is silent. The second
  // hammer alone can reveal the interval from final finger lift to impact.
  auto& e=b.engine;
  for(auto body:{keyra::model::Body::concertGrand,keyra::model::Body::upright}){
    const auto pair=[&](bool early,float speed,bool twoHands=false,bool allOff=false,double rest=0.){
      auto p=strings();p.body=body;p.roomHeard=false;p.gain=.15f;b.start(p);
      e.noteOn(60,.85f);e.controlChange(66,127);
      if(twoHands)e.noteOn(60,.85f,2);
      b.run(.060);
      const auto release=[&]{
        if(allOff)e.controlChange(123,0);
        else e.noteOff(60,speed,1);
      };
      if(early)release();
      b.run(.018);
      if(!early)release();
      if(twoHands)e.noteOff(60,.5f,2);
      b.run(.002+rest);
      b.take={};e.noteOn(60,1.f);b.run(.06);
      return b.take;
    };
    const auto shortLift=pair(false,.5f),longLift=pair(true,.5f);
    check(shortLift.safe()&&longLift.safe()&&shortLift.audio!=longLift.audio,
          "rapid forte repeats respond to key lift under sostenuto");
    check(pair(false,.05f).audio!=pair(false,.95f).audio,
          "a partial lift depends on release velocity with the damper held up");
    check(shortLift.audio==pair(false,.5f,false,true).audio,
          "All Notes Off starts the same return as neutral key release");
    check(pair(true,.5f,true).audio==pair(false,.5f,true).audio,
          "lifting one finger cannot start return while another owns the key");
    check(pair(false,.5f,false,false,.2).audio==pair(true,.5f,false,false,.2).audio,
          "the lift interval no longer colours a fully recovered hammer");
  }
  // Keep the 3.3.3 player touch. On this fixed sequence the attacks at
  // velocity 64 spanned 8.30 dB in 3.3.3 and 5.46 dB with touch smoothing.
  // The chosen action changes the contact and leaves the player alone.
  e.setSteadyStrikesForMeasurement(false);
  const auto figure=[&](int velocity){
    b.start(keyra::Parameters{});
    double lo=1e9,hi=-1e9;
    for(int i=0;i<16;++i){
      const double start=b.now();
      e.noteOn(60,velocity/127.f);b.run(.080);e.noteOff(60);b.run(.045);
      const double level=b.take.db(start+.002,start+.072);
      lo=std::min(lo,level);hi=std::max(hi,level);
    }
    check(b.take.safe(),"repeated strikes stay finite and bounded");
    return hi-lo;
  };
  const double fast=figure(64);
  const auto first=b.take.audio;
  figure(64);
  check(first==b.take.audio,"reset restores the touch sequence and per-key contact history");
  check(fast>7.5&&fast<9.,"rapid mezzo-forte repeats preserve the chosen touch spread");
  check(figure(127)<2.,"rapid full-velocity attacks keep their power");

  // The chosen first eight Upright A2s from the loud-repeat study.
  // Leave the first, fully recovered blow out of the spread. Measure
  // both colour and weight so pure gain variation cannot pass by itself.
  keyra::Parameters upright;upright.body=keyra::model::Body::upright;
  b.start(upright);
  double sum=0,squares=0,lo=1e9,hi=-1e9;
  for(int i=0;i<8;++i){
    const double from=b.now()+e.outputLatencySamples()/b.take.rate;
    e.noteOn(45,1.f);b.run(.088);e.noteOff(45);b.run(.037);
    if(i==0)continue;
    const double colour=b.take.above(2500,from,from+.070);
    const double level=b.take.db(from,from+.070);
    sum+=colour;squares+=colour*colour;
    lo=std::min(lo,level);hi=std::max(hi,level);
  }
  const double spread=std::sqrt(std::max(0.,(squares-sum*sum/7)/7));
  std::cout<<"Upright A2 repeats, attack colour SD "<<spread<<" dB, level range "<<hi-lo<<" dB\n";
  check(b.take.safe()&&spread>.75&&spread<1.6,"fortissimo repeats vary in attack colour");
  check(hi-lo>.6&&hi-lo<2.,"a flexible shank varies the weight of loud repeats within bounds");
  e.setSteadyStrikesForMeasurement(true);
}

void checkPedalSpeed(Bench& b){
  // Disable sympathetic motion so the first audible event is the end stop.
  const auto contact=[&](double interval,int stepsBeforeEdge){
    auto p=action();p.sympathetic=0;p.roomHeard=false;p.gain=.07f;b.start(p);
    for(int i=1;i<=stepsBeforeEdge;++i){
      b.run(interval);b.engine.controlChange(64,6*i);
    }
    b.run(interval);b.take={};
    b.engine.controlChange(64,stepsBeforeEdge==19?120:127);
    b.run(.1);return b.take;
  };
  const Take binary=contact(.02,0);
  check(binary.peak(0,.1)>0,"a binary pedal press sounds its end stop");
  check(contact(.025,9).audio==binary.audio,"a switch-sized jump restores neutral pedal speed on that same edge");
  const double neutral=binary.db(0,.1);
  const double slow=contact(.025,19).db(0,.1)-neutral;
  const double fast=contact(.002,19).db(0,.1)-neutral;
  check(std::abs(slow-20*std::log10(.55))<.05&&std::abs(fast-20*std::log10(1.30))<.05,
        "slow and fast continuous pedal stops follow their speed gains relative to a binary press");
}
}

int main(){
  auto bench=std::make_unique<Bench>();auto& b=*bench;auto& e=b.engine;
  checkIdleLevels(b);checkReleaseVelocity(b);checkReleaseSpectrum(b);checkClosePair(b);checkPedalSpeed(b);checkRepetition(b);
  {
    // At G1 the Concert Grand's lowest board mode is nearly in tune
    // with the string. Allow a rich low fundamental but keep its free
    // ring from sounding like a lifted damper long after key release.
    auto p=strings();p.roomHeard=false;p.sympathetic=p.duplex=0;
    b.start(p);e.noteOn(31,96.f/127);b.run(.6);e.noteOff(31);b.run(1.01);
    const double delay=e.outputLatencySamples()/b.take.rate;
    const double held=b.take.db(delay+.05,delay+.50);
    const double tail=b.take.db(delay+1.40,delay+1.60);
    check(b.take.safe()&&held>-30&&tail<held-42,
          "Concert Grand G1 rings down after the damper lands");
  }
  {
    // The Studio Grand's Close and XY pairs nearly cancel on a held
    // F#6. Carrying the whole correction into the first millisecond
    // drove the limiter harder and made the stronger attack quieter.
    const auto p=keyra::withPreset({},keyra::factoryPresets[1]);
    const auto attack=[&](int velocity){
      b.start(p);e.noteOn(90,velocity/127.f);b.run(.080);
      const double delay=e.outputLatencySamples()/b.take.rate;
      return b.take.db(delay,delay+.070);
    };
    const double strong=attack(112),full=attack(127);
    check(full>strong+.3,"Studio Grand F#6 keeps its attack dynamics at full velocity");
  }
  {
    check(keyra::Parameters{}.mechanics==keyra::defaultMechanicsGain,
          "a new instrument uses the chosen Mechanics gain");
    check(keyra::legacyMechanicsGain==1.f&&keyra::maximumMechanicsGain==2.f,
          "legacy Mechanics gains retain their physical range");
    check(keyra::mechanicsGainFromPosition(0)==0&&keyra::mechanicsGainFromPosition(1)==2
          &&keyra::mechanicsPositionFromGain(0)==0&&keyra::mechanicsPositionFromGain(2)==1,
          "Mechanics display endpoints preserve the gain endpoints");
    check(keyra::mechanicsGainFromPosition(.4)==.175f
          &&keyra::mechanicsGainFromPosition(keyra::defaultMechanicsPosition)==keyra::defaultMechanicsGain
          &&keyra::mechanicsPositionFromGain(keyra::defaultMechanicsGain)==keyra::defaultMechanicsPosition,
          "forty percent knob travel selects the exact chosen gain");
    const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
    check(keyra::mechanicsGainFromPosition(-1)==0&&keyra::mechanicsGainFromPosition(inf)==2
          &&keyra::mechanicsGainFromPosition(nan)==0&&keyra::mechanicsPositionFromGain(-1)==0
          &&keyra::mechanicsPositionFromGain(inf)==1&&keyra::mechanicsPositionFromGain(nan)==0,
          "Mechanics display conversions bound invalid input");
    bool monotone=true;float previousGain=-1,previousPosition=-1,maxGainError=0,maxPositionError=0;
    for(int i=0;i<=16384;++i){
      const float position=static_cast<float>(i)/16384,gain=2*position;
      const float displayed=keyra::mechanicsPositionFromGain(gain),played=keyra::mechanicsGainFromPosition(position);
      monotone=monotone&&played>previousGain&&displayed>previousPosition;
      maxGainError=std::max(maxGainError,std::abs(keyra::mechanicsGainFromPosition(displayed)-gain));
      maxPositionError=std::max(maxPositionError,std::abs(keyra::mechanicsPositionFromGain(played)-position));
      previousGain=played;previousPosition=displayed;
    }
    // Two float-domain conversions and the intervening power function: a
    // small multiple of float epsilon, independent of any audio tolerance.
    constexpr float epsilon=std::numeric_limits<float>::epsilon();
    check(monotone&&maxGainError<=8*epsilon*keyra::maximumMechanicsGain&&maxPositionError<=8*epsilon,
          "Mechanics display taper is monotone and round-trips in the float domain");
  }
  {
    // Silence, the host's blocks, and starting over.
    const auto score=[](keyra::Engine& engine,Take& take,int block){
      // A top key with them: its blow knocks on the capo bar, and each key's hammer is caught.
      render(engine,take,.05,block);engine.noteOn(60,.7f);engine.noteOn(36,.9f,2);engine.noteOn(98,.8f);render(engine,take,.2,block);
      engine.controlChange(64,127);engine.noteOff(60);render(engine,take,.15,block);
      engine.controlChange(64,0);engine.noteOff(36,2);render(engine,take,.2,block);
    };
    b.start(keyra::Parameters{});b.run(.1);
    check(b.take.peak(0,.1)==0,"a fresh engine is exactly silent");
    Take byOne,byMany,again,other;
    b.start(keyra::Parameters{});score(e,byOne,1);
    b.start(keyra::Parameters{});score(e,byMany,512);
    check(byOne.audio==byMany.audio,"the output does not depend on the host's blocks");
    b.start(keyra::Parameters{});score(e,again,127);
    auto fresh=std::make_unique<keyra::Engine>(48000);fresh->setSteadyStrikesForMeasurement(true);
    score(*fresh,other,127);
    check(again.audio==other.audio,"a reset engine plays as a fresh one");
    check(byOne.db(.05,.25)>-40,"the score sounds");
    // Let go, a short note falls silent, exactly, and the engine sleeps.
    b.start(keyra::Parameters{});e.noteOn(60,.7f);b.run(.3);e.noteOff(60);b.run(40);
    std::size_t last=0;for(std::size_t i=0;i<b.take.audio.size();++i)if(b.take.audio[i]!=0)last=i;
    std::cout<<"a staccato C4 is silent after "<<last/2/48000.<<" s\n";
    check(last/2<b.take.at(39),"a note let go falls exactly silent");
  }
  {
    // No two strikes land alike, unless a measurement asks for steady ones.
    // Measure its landing before the key returns.
    const auto spread=[&](bool steady){
      // Let each damped C4 settle between strikes so landings are measured cleanly.
      e.setSteadyStrikesForMeasurement(steady);b.start(action());e.controlChange(64,0);b.run(.2);
      double low=1e9,high=-1e9;
      for(int k=0;k<8;++k){const double t=b.now();e.noteOn(60,.6f);b.run(.25);e.noteOff(60);b.run(.75);
        const double level=b.take.db(t,t+.25);low=std::min(low,level);high=std::max(high,level);}
      e.setSteadyStrikesForMeasurement(true);
      return high-low;
    };
    const double varied=spread(false),steady=spread(true);
    std::cout<<"eight landings of one key spread "<<varied<<" dB, steady "<<steady<<" dB\n";
    check(varied>.5&&varied<12,"strikes of one key vary as a player's do");
    check(steady<.05,"steady strikes land alike");
  }
  {
    // A player's uneven touch is unbiased at every velocity: its move never
    // takes a blow past the softest or hardest one, where a clip would only
    // ever land the top velocities softer and the bottom ones louder (to
    // 3.3.0, velocity 127 sounded like 100 to 120 on about half its
    // strikes), and it moves as far up as down, so a velocity's blow stays
    // where it is on average. Every MIDI velocity at five Dynamics.
    namespace model=keyra::model;
    const float widest=static_cast<float>(2*1.085*2*std::sqrt(3.));
    bool inside=true,symmetric=true,wideInMiddle=true;
    for(float dynamics:{0.f,.25f,.5f,.75f,1.f})
      for(int midi=1;midi<=127;++midi){
        const float v=midi/127.f;
        for(int k=-100;k<=100;++k){
          const float draw=k/100.f,db=model::touchDb(v,dynamics,widest,draw);
          const float to=model::touched(v,db,dynamics);
          if(!(to>=model::softestVelocity*(1-1e-5f)&&to<=model::hardestVelocity*(1+1e-5f)))inside=false;
          if(db!=-model::touchDb(v,dynamics,widest,-draw))symmetric=false;
        }
        // The move narrows smoothly toward both ends; under the default
        // Dynamics the keyboard spans too few dB of hammer speed (12 dB from
        // 1 to 127 at Dynamics 0) for most of the move anywhere.
        if(dynamics>=.75f&&midi>=16&&midi<=64&&model::touchDb(v,dynamics,widest,1)<.75f*widest)wideInMiddle=false;
      }
    check(inside,"an uneven touch never moves a blow past the softest or hardest one");
    check(symmetric,"an uneven touch moves a blow as far up as down");
    check(wideInMiddle,"at the default Dynamics and over, an uneven touch keeps most of its spread from velocity 16 to 64");
    check(model::touchDb(1.f,.75f,widest,1)==0&&model::touchDb(1/127.f,.75f,widest,-1)==0,
          "velocities 1 and 127 land exactly");

    // And through the whole engine on every piano: strikes played with the
    // uneven touch land, on average, where steady ones do, and never over
    // the hardest blow.
    const auto landings=[&](model::Body body,int midi,bool steady,int strikes){
      e.setSteadyStrikesForMeasurement(steady);auto p=strings();p.body=body;b.start(p);
      std::vector<double> levels;
      for(int k=0;k<strikes;++k){const double t=b.now();e.noteOn(67,midi/127.f);b.run(.25);e.noteOff(67);b.run(.45);
        levels.push_back(b.take.db(t,t+.25));}
      e.setSteadyStrikesForMeasurement(true);
      return levels;
    };
    for(int body=0;body<model::bodyCount;++body){
      const auto piano=static_cast<model::Body>(body);
      const double hardest=landings(piano,127,true,1)[0];
      double worstBias=0,highest=-1e9,spreadAt127=0;
      for(int midi:{40,100,120,126,127}){
        const double steadyDb=landings(piano,midi,true,1)[0];
        const auto varied=landings(piano,midi,false,16);
        double mean=0;for(double l:varied){mean+=l/varied.size();highest=std::max(highest,l);}
        if(std::abs(mean-steadyDb)>std::abs(worstBias))worstBias=mean-steadyDb;
        if(midi==127)spreadAt127=*std::max_element(varied.begin(),varied.end())-*std::min_element(varied.begin(),varied.end());
      }
      std::cout<<keyra::bodyNames[body]<<": uneven strikes at velocity 40 to 127 land "<<worstBias
               <<" dB from steady ones at worst, highest "<<highest-hardest<<" dB over the hardest, 127 spread "<<spreadAt127<<" dB\n";
      check(std::abs(worstBias)<.6,"uneven strikes keep each velocity's level on average");
      check(highest<hardest+.3,"no uneven strike lands over the hardest blow");
      check(spreadAt127<.3,"velocity 127 always lands the hardest blow");
    }
  }
  {
    // A key belongs to every channel that holds it; its damper falls when
    // the last lets go.
    b.start(strings());e.noteOn(60,.7f,1);b.run(1);const double down=b.take.db(.8,1.0);
    b.start(strings());e.noteOn(60,.7f,1);e.noteOn(60,.7f,2);b.run(.5);
    e.noteOff(60,1);b.run(.5);const double held=b.take.db(.8,1.0);
    e.noteOff(60,2);b.run(.5);const double damped=b.take.db(1.3,1.5);
    std::cout<<"C4 held by a second channel "<<held<<" dB (one strike kept down "<<down<<" dB), let go "<<damped<<" dB\n";
    // The second channel's strike lands on the first's, so it is no quieter
    // than one strike kept down.
    check(held>down-1,"a key another channel holds keeps ringing");
    check(damped<held-30,"the damper falls when the last channel lets go");
    e.noteOff(60,2);e.noteOff(60,7);b.run(.05);
    check(b.take.safe(),"a key let go twice stays let go");
    // From F6 up there are no dampers.
    b.start(strings());e.noteOn(96,.7f);b.run(.3);e.noteOff(96);b.run(.5);
    Take open=b.take;
    b.start(strings());e.noteOn(96,.7f);b.run(.8);
    check(std::abs(open.db(.6,.8)-b.take.db(.6,.8))<1,"a key without a damper rings on when it is let go");
  }
  {
    // The sustain pedal is continuous, and catches what still rings.
    // Without the room: its tail of the struck note is as loud as what the
    // loosened strings answer short of the lift, has had its own phases at
    // each microphone since 2.12.0, and stood against that answer by 0.46 dB
    // from travel 26 to 45 here and 0.55 dB under MSVC, where this check
    // allows 0.5. Without it the levels rise at every step (2.13.0: -80.9,
    // -80.2, -78.5, -57.1 dB at 0, 26, 45, 64).
    const auto after=[&](int pedal){
      auto p=strings();p.roomHeard=false;
      b.start(p);e.controlChange(64,pedal);e.noteOn(60,.7f);b.run(.4);e.noteOff(60);b.run(.6);
      return b.take.db(.8,1.0);
    };
    // The dampers lift between a fifth and seven tenths of the way down
    // (PianoModel.cpp, damperGoal; KeyraEngine.cpp, pedalLift), so that is
    // where the pedal works by degrees.
    const int travel[]{0,26,45,64,76,86,95,127};double level[8];bool rising=true;int between=0;
    std::cout<<"C4 let go, by the pedal's travel:";
    for(int k=0;k<8;++k){level[k]=after(travel[k]);std::cout<<' '<<travel[k]<<": "<<level[k]<<" dB";
      rising=rising&&(k==0||level[k]>=level[k-1]-.5);}
    std::cout<<'\n';
    const double up=level[0],down=level[7];
    for(int k=1;k<7;++k)between+=level[k]>up+3&&level[k]<down-3;
    check(down>up+30,"the sustain pedal holds a note let go");
    // Short of the lift the key's own damper is on, and the travel has begun
    // to loosen every other string's, which answer a little.
    check(level[1]<up+3&&std::abs(level[6]-down)<1,"the pedal's ends leave the dampers on and off the strings");
    check(rising&&between>=2,"between its ends the pedal damps by degrees");
    b.start(strings());e.controlChange(64,127);e.noteOn(48,.8f);b.run(.4);e.noteOff(48);b.run(.4);
    const double before=b.take.db(.6,.8);
    e.controlChange(64,0);b.run(.06);e.controlChange(64,127);b.run(.6);
    const double caught=b.take.db(1.0,1.2),later=b.take.db(1.26,1.46);
    std::cout<<"repedalled C3: before "<<before<<" dB, caught "<<caught<<" dB, then "<<later<<" dB\n";
    check(caught<before-3&&caught>before-40,"a quick change of pedal catches some of the ring");
    // Under the grazing pedal + 2D FEM board C3 falls 4.5 dB between these
    // windows (up from 3.1 dB in 2.7.0), while staying well above full damp.
    check(later>caught-5,"what the pedal caught rings on");
    // The full pedal's felt still grazes the strings, as the owner chose
    // (KeyraEngine.cpp, pedalLift). A chord of four C's let go under it, in
    // the twelve keys around C, is 48 dB down after 12 s on the concert grand
    // (3.4.4: 50), where clear of the strings it is 35 down. Through 3.4.4
    // one chord alone was read, for 60 dB by 12 s, which that version's C
    // gave (62) and the keys beside it did not (49 to 53): what is left by
    // then is a few partials' beats. Five keys here, halfway between.
    double early=0,late=0;
    for(int shift=-2;shift<=2;++shift){
      b.start(strings());e.controlChange(64,127);
      for(int n:{48,60,72,84})e.noteOn(n+shift,80/127.f);
      b.run(.5);for(int n:{48,60,72,84})e.noteOff(n+shift);b.run(12);
      const double let=b.take.db(.55,.65);
      early+=(b.take.db(7.4,7.6)-let)/5;late+=(b.take.db(12.2,12.4)-let)/5;
    }
    std::cout<<"a chord let go under the full pedal, over five keys: "<<early<<" dB after 7 s, "<<late<<" dB after 12 s\n";
    check(early>-60&&late<-41.5,"under the full pedal the felt still grazes the strings");
  }
  {
    // The sostenuto holds the dampers of the keys that are down as it goes
    // down, and no others. Heard without the room, whose share in the close
    // pair would be read as the damped G4's strings: 24.1 dB under C4 through
    // 2.15.0, at its default Room; without the room the damped G4 is at
    // -113 dB.
    const auto dampers=[]{auto p=strings();p.roomHeard=false;return p;};
    b.start(dampers());e.noteOn(60,.7f);b.run(.3);e.controlChange(66,127);e.noteOff(60);
    e.noteOn(67,.7f);b.run(.3);e.noteOff(67);b.run(.5);
    const double c4=b.take.tone(b.take.pitch(hertz(60),.8,1.1),.8,1.1),g4=b.take.tone(b.take.pitch(hertz(67),.8,1.1),.8,1.1);
    std::cout<<"sostenuto: C4 "<<c4<<" dB, G4 struck after it "<<g4<<" dB\n";
    // 26.7 dB apart through 2.13.1 and the limit 25. The held C4 now falls
    // in its first half second as the Salamander's middle does (20 dB/s,
    // 15 before, PianoModel.cpp's `gives`) and stands 3.5 dB lower here; the
    // damped G4 is where it was within 1 dB. 24.1 apart (with the room; see
    // above).
    check(c4>g4+20,"the sostenuto holds the keys down at its rising edge only");
    e.controlChange(66,0);b.run(.5);
    check(b.take.db(1.4,1.6)<c4-25,"the sostenuto lets its dampers fall");
    b.start(dampers());e.controlChange(66,127);e.noteOn(60,.7f);b.run(.3);e.noteOff(60);b.run(.5);
    check(b.take.db(.6,.8)<b.take.db(.1,.3)-30,"a sostenuto pressed before the key holds nothing");
  }
  {
    // C0, C#0 and D0 are the soft, sostenuto and sustain pedals while held,
    // on their own channel's count, and the engine reports the pedals.
    // Without the open strings: a pedal going down sets them whispering,
    // which is no note.
    {auto quiet=strings();quiet.sympathetic=0;b.start(quiet);}
    e.noteOn(14,1,3);check(e.pedalState(3).sustain==1&&e.pedalState(0).sustain==1&&e.pedalState(1).sustain==0,"D0 is the sustain pedal on its channel");
    e.noteOn(14,1,3);e.noteOff(14,3);check(e.pedalState(3).sustain==1,"a switch held twice stays down until both let go");
    e.noteOff(14,3);check(e.pedalState(0).sustain==0,"D0 let go lifts the pedal");
    e.noteOn(13,1);check(e.pedalState(1).sostenuto==1,"C#0 is the sostenuto");e.noteOff(13);
    e.noteOn(12,1);check(e.pedalState(1).soft==1,"C0 is the soft pedal");e.noteOff(12);
    e.controlChange(64,64,5);e.controlChange(67,127,5);
    check(std::abs(e.pedalState(5).sustain-64/127.f)<1e-6f&&e.pedalState(5).soft==1&&e.pedalState(4).sustain==0,"the pedals are reported per channel");
    keyra::Parameters panel=strings();panel.sympathetic=0;panel.sustain=.3f;panel.sostenuto=1;e.setParameters(panel);
    check(e.pedalState(4).sustain==.3f&&std::abs(e.pedalState(5).sustain-64/127.f)<1e-6f&&e.pedalState(9).sostenuto==1,"the panel's pedals reach every channel");
    check(e.pedalState(17).sustain==0&&e.pedalState(-1).sustain==0,"a channel that does not exist reports no pedal");
    b.run(.1);check(b.take.peak(0,.1)==0,"the switches play no note");
    b.start(strings());e.noteOn(14,1);e.noteOn(60,.7f);b.run(.3);e.noteOff(60);b.run(.5);const double held=b.take.db(.6,.8);
    e.noteOff(14);b.run(.5);
    check(held>b.take.db(.1,.3)-15&&b.take.db(1.1,1.3)<held-30,"D0 holds the dampers as the pedal does");
  }
  {
    // The soft pedal: a grand's shifts the hammers off a string, an
    // upright's halves the blow.
    for(const auto body:{keyra::model::Body::concertGrand,keyra::model::Body::upright}){
      auto p=strings();p.body=body;
      // Over five keys: each string strays from the stiff string's partials
      // its own way (2.14.0), so one key's upper partials sum by its own
      // draw, and on C4 alone the shift off one string hid the softer felt.
      double softer=0,darker=0;
      for(const int key:{55,57,60,64,67}){
        b.start(p);e.noteOn(key,.7f);b.run(.5);const double loud=b.take.db(.02,.4),bright=b.take.above(2000,.02,.4);
        b.start(p);e.controlChange(67,127);e.noteOn(key,.7f);b.run(.5);
        softer+=(b.take.db(.02,.4)-loud)/5;darker+=(b.take.above(2000,.02,.4)-bright)/5;
        std::cout<<keyra::bodyNames[static_cast<int>(body)]<<" soft pedal, MIDI "<<key<<": "<<b.take.db(.02,.4)-loud<<" dB, above 2 kHz "<<b.take.above(2000,.02,.4)-bright<<" dB more\n";
        e.controlChange(67,0);
      }
      check(softer<-1.5&&softer>-15,"the soft pedal plays softer");
      check(darker<-.5,"the soft pedal plays darker");
    }
  }
  {
    // The mod wheel lays felt on the sounding strings, held keys' too,
    // smoothly, and lifts it again.
    const auto held=[&](int wheel){
      b.start(strings());e.noteOn(48,.8f);b.run(.5);e.controlChange(1,wheel);b.run(.7);
      return b.take.db(1.0,1.2);
    };
    const double open=held(0),some=held(40),full=held(127);
    std::cout<<"held C3 under the wheel: 0 "<<open<<" dB, 40 "<<some<<" dB, 127 "<<full<<" dB\n";
    check(full<open-25,"the wheel damps a held key");
    check(some<open-2&&some>full+5,"the wheel damps by degrees");
    // The felt comes down over the dampers' travel, not at once.
    double step=0;for(std::size_t i=b.take.at(.5);i<b.take.at(.6);++i)step=std::max(step,std::abs(static_cast<double>(b.take.audio[2*i])-b.take.audio[2*i-2]));
    double before=0;for(std::size_t i=b.take.at(.4);i<b.take.at(.5);++i)before=std::max(before,std::abs(static_cast<double>(b.take.audio[2*i])-b.take.audio[2*i-2]));
    check(step<=1.5*before,"the wheel's felt lands without a click");
    auto p=strings();p.mute=1;b.start(p);e.noteOn(48,.8f);b.run(.5);
    Take muted=b.take;
    b.start(strings());e.noteOn(48,.8f);b.run(.5);
    check(muted.db(.3,.5)<b.take.db(.3,.5)-20,"Felt mute damps as the wheel does");
  }
  {
    // The pedal alone sets the strings its dampers free whispering: by
    // Sympathetic, not at all without it, and not when a reset finds the
    // pedal already down.
    b.start(strings());b.run(.1);e.controlChange(64,127);b.run(1);
    const double whisper=b.take.db(.2,1.1);
    std::cout<<"the pedal's whisper: "<<whisper<<" dB\n";
    check(b.take.peak(0,.1)==0&&whisper>-110&&whisper<-60,"the pedal going down sets the open strings whispering");
    auto half=strings();half.sympathetic=.25f;b.start(half);b.run(.1);e.controlChange(64,127);b.run(1);
    check(std::abs(whisper-b.take.db(.2,1.1)-6.02)<1,"the whisper follows Sympathetic");
    auto none=strings();none.sympathetic=0;b.start(none);b.run(.1);e.controlChange(64,127);b.run(1);
    check(b.take.peak(0,1.1)==0,"without the open strings the pedal whispers nothing");
    b.start(strings());e.controlChange(64,127);b.run(2);e.controlChange(120,0);const double t=b.now();b.run(.5);
    check(b.take.peak(t,t+.5)==0,"a pedal held through all sound off does not whisper again");
  }
  {
    // All sound off, reset all controllers, all notes off.
    b.start(keyra::Parameters{});e.controlChange(64,127);e.noteOn(48,.9f);e.noteOn(60,.9f,2);b.run(.3);
    e.controlChange(120,0);const double t=b.now();b.run(.2);
    check(b.take.peak(t,t+.2)==0,"all sound off silences every channel's strings at once");
    b.start(strings());e.controlChange(64,127);e.controlChange(1,90);e.pitchBend(2);e.noteOn(60,.7f);b.run(.2);e.noteOff(60);
    e.controlChange(121,0);
    check(e.pedalState(1).sustain==0,"reset all controllers lifts the pedals");
    b.run(.6);check(b.take.db(.6,.8)<b.take.db(.05,.2)-30,"reset all controllers lets a pedalled note fall");
    b.start(strings());e.noteOn(60,.7f);e.noteOn(64,.7f);b.run(.3);e.controlChange(123,0);b.run(.5);
    check(b.take.db(.6,.8)<b.take.db(.1,.3)-30,"all notes off lets every key go");
    // Pitch bend moves the shared strings. An unrelated channel's panic
    // or controller reset must not undo the most recent pitch-wheel event.
    const auto nextA=[&](bool bend,int cc,int channel){
      b.start(strings());if(bend)e.pitchBend(2,1);
      if(cc)e.controlChange(cc,0,channel);
      e.noteOn(69,.6f,1);b.run(.15);return b.take.audio;};
    const auto bentA=nextA(true,0,1),unbentA=nextA(false,0,1);
    check(bentA!=unbentA&&nextA(true,120,2)==bentA,"All Sound Off preserves the shared bend");
    check(nextA(true,121,2)==bentA&&nextA(true,121,1)==unbentA,
          "only resetting the channel that set the bend recentres the strings");
    // All Notes Off returns each last-owned physical key once, just like
    // the corresponding note-offs. Other channels can still hold a key.
    const auto chordRelease=[&](bool bulk,bool shared){
      auto p=action();p.roomHeard=false;b.start(p);
      e.noteOn(60,.5f,1);e.noteOn(64,.8f,1);if(shared)e.noteOn(60,.65f,2);
      b.run(.2);b.take=Take{};
      if(bulk)e.controlChange(123,0,1);
      else{e.noteOff(60,1);e.noteOff(64,1);}
      b.run(.13);if(shared)e.noteOff(60,2);b.run(.08);return b.take.audio;};
    for(bool shared:{false,true})
      check(chordRelease(true,shared)==chordRelease(false,shared),
            "All Notes Off gives the same key returns as individual note-offs");
    // Against the key let go under the pedal, not the key kept down: the
    // pedal holds the dampers a little less clear of the strings than a key
    // does (pedalLift), which takes 1.0 dB by then on its own, the whole of
    // the 1 dB this check allowed when it compared with the key kept down.
    b.start(strings());e.controlChange(64,127);e.noteOn(60,.7f);b.run(.3);e.noteOff(60);b.run(.5);const double pedalled=b.take.db(.6,.8);
    b.start(strings());e.controlChange(64,127);e.noteOn(60,.7f);b.run(.3);e.controlChange(123,0);b.run(.5);
    std::cout<<"C4 let go under the pedal "<<pedalled<<" dB, by all notes off "<<b.take.db(.6,.8)<<" dB\n";
    check(std::abs(b.take.db(.6,.8)-pedalled)<.1,"all notes off leaves the pedal down");
  }
  {
    // Physical action beside the strings: every key lands and returns, louder
    // with Mechanics, and not at all at 0. All five mic faders at 0 produce
    // exact silence even with Mechanics at maximum.
    {auto off=strings();off.sympathetic=0;
     b.start(off);e.controlChange(64,127);b.run(.3);e.controlChange(64,0);b.run(.3);
     check(b.take.peak(0,.6)==0,"at Mechanics 0 action-only events are silent");
     auto muted=action();muted.mechanics=2;for(float& level:muted.mic)level=0;
     b.start(muted);e.noteOn(60,.8f);b.run(.3);e.noteOff(60);e.controlChange(64,127);b.run(.3);e.controlChange(64,0);b.run(.3);
     check(b.take.peak(0,.9)==0,"with all mic faders at 0, strikes and mechanics are silent");}
    // Isolate mechanical contribution at gain 0.07 (linear output stage) by
    // subtracting the matched mechanics=0 render.
    const auto isolate=[&](float mechanics,keyra::model::Body body,int note,float vel,double holdSec,double tailSec,bool steady){
      const auto runOne=[&](float mech){
        e.setSteadyStrikesForMeasurement(steady);
        auto p=action();p.mechanics=mech;p.gain=.07f;p.body=body;p.roomHeard=false;p.sympathetic=0;
        b.start(p);e.noteOn(note,vel);b.run(holdSec);e.noteOff(note);b.run(tailSec);
        return b.take;
      };
      Take withMech=runOne(mechanics),noMech=runOne(0);
      e.setSteadyStrikesForMeasurement(true);
      for(std::size_t i=0;i<withMech.audio.size();++i)withMech.audio[i]-=noMech.audio[i];
      return withMech;
    };
    for(const auto body:{keyra::model::Body::concertGrand,keyra::model::Body::upright}){
      const Take def=isolate(keyra::defaultMechanicsGain,body,60,.8f,.5,.5,true);
      const Take one=isolate(1,body,60,.8f,.5,.5,true),two=isolate(2,body,60,.8f,.5,.5,true);
      const double defLand=def.db(0,.3),defBack=def.db(.5,.8);
      const double landing=one.db(0,.3),back=one.db(.5,.8);
      std::cout<<keyra::bodyNames[static_cast<int>(body)]<<" action at C4: default landing "<<defLand<<" dB, return "<<defBack
               <<" dB; mech=1 landing "<<landing<<" dB, return "<<back<<" dB; mech=2 landing "<<two.db(0,.3)<<" dB, return "<<two.db(.5,.8)<<" dB\n";
      check(defLand>-85&&defBack>-90,"default Mechanics yields calibrated audible key landing and return");
      check(landing>defLand+4.&&two.db(0,.3)>landing+2.5,"strike mechanics and keybed landing increase monotonically with Mechanics");
      check(std::abs(two.db(.5,.8)-back-6.02)<.25,"Mechanics is the key-return action amplitude");
    }
    // Every piano now synthesizes its mechanics through its own 2D FEM board,
    // keybed rim geometry, and mic layout (no shared 1.0.0 grand recording).
    {const Take concert=isolate(1,keyra::model::Body::concertGrand,60,.8f,.5,.5,true);
     const Take baby=isolate(1,keyra::model::Body::babyGrand,60,.8f,.5,.5,true);
     const Take upright=isolate(1,keyra::model::Body::upright,60,.8f,.5,.5,true);
     check(concert.audio!=baby.audio&&concert.audio!=upright.audio,"every piano body radiates its own mechanical response");}
    // A soft strike's return is quieter than a hard one's, with natural
    // strike-to-strike knock variation when unsteady.
    const auto back=[&](float velocity,bool steady){
      double power=0;const int takes=steady?1:8;
      for(int k=0;k<takes;++k){
        const Take t=isolate(1,keyra::model::Body::concertGrand,60,velocity,.5,.4,steady);
        power+=std::pow(10.,t.db(.5,.8)/10)/takes;}
      return 10*std::log10(power);};
    const double soft=back(.2f,true),middle=back(.63f,true),hard=back(1.f,true);
    const double softPlayed=back(.2f,false),middlePlayed=back(.63f,false);
    std::cout<<"C4's return after velocity 25 "<<soft<<" dB, 80 "<<middle<<" dB, 127 "<<hard<<" dB; as played, 25 "
             <<softPlayed<<" dB, 80 "<<middlePlayed<<" dB\n";
    check(soft<middle-1&&middle<=hard+.5,"a key's return follows its strike");
    check(softPlayed<middlePlayed-1,"a soft strike's return stays quieter than mezzo forte as played");
    // A key held for long returns more quietly (2 dB per second held).
    {const Take longHold=isolate(1,keyra::model::Body::concertGrand,60,.63f,3.5,.4,true);
     check(std::abs(middle-longHold.db(3.5,3.8)-6)<1.5,"the grand's return fades 2 dB for each second held");}
    // The sustain pedal knocks once at each end of its travel on all pianos,
    // including the upright's trapwork (2.29.0).
    {auto p=action();p.gain=.07f;p.sympathetic=0;b.start(p);b.run(.1);
     for(int v=0;v<=110;v+=10){e.controlChange(64,v);b.run(.02);}
     check(b.take.peak(0,b.now())==0,"the pedal is silent short of its end");
     const double down=b.now();e.controlChange(64,120);b.run(.5);
     check(b.take.db(down,down+.3)>-100,"the pedal knocks as it reaches the bottom");
     const double wobble=b.now();for(int k=0;k<10;++k){e.controlChange(64,k%2?110:30);b.run(.05);}b.run(1.5);
     check(b.take.db(wobble+1.5,wobble+2)<b.take.db(down,down+.3)-40,"half-pedalling knocks no more");
     const double up=b.now();e.controlChange(64,5);b.run(.5);
     check(b.take.db(up,up+.3)>-100,"the pedal knocks as it comes back up");
     p.body=keyra::model::Body::upright;b.start(p);e.controlChange(64,127);b.run(.3);e.controlChange(64,0);b.run(.3);
     check(b.take.db(0,.3)>-100&&b.take.db(.3,.6)>-100,"the upright also has physical pedal trapwork mechanics");}
    // Milestone 4.1: Pedal case-rim coupling injects finite, audible low-frequency
    // thump and sympathetic resonance into direct Close and Distant mic stems.
    {constexpr int outs=2*keyra::model::micCount;
     const auto runPedalStems=[&](float mech){
       auto p=strings();p.body=keyra::model::Body::concertGrand;p.mechanics=mech;p.sympathetic=1;p.gain=.7f;
       b.start(p);
       std::array<Audio,outs> own;
       const auto step=[&](double sec){
         int left=static_cast<int>(std::lround(sec*48000));
         float l[128],r[128],buf[outs][128];float* at[outs];
         for(int c=0;c<outs;++c)at[c]=buf[c];
         while(left>0){const int n=std::min(128,left);e.process(l,r,at,n);
           for(int c=0;c<outs;++c)own[c].insert(own[c].end(),buf[c],buf[c]+n);left-=n;}
       };
       step(.05);e.controlChange(64,127);step(.45);
       const auto stemDb=[&](int m){
         Take t;for(std::size_t i=0;i<own[2*m].size();++i){t.audio.push_back(own[2*m][i]);t.audio.push_back(own[2*m+1][i]);}
         return std::pair<bool,double>{t.safe(),t.db(.05,.45)};
       };
       return std::pair<std::pair<bool,double>,std::pair<bool,double>>{stemDb(keyra::model::micClose),stemDb(keyra::model::micDistant)};
     };
     const auto off=runPedalStems(0.f),on=runPedalStems(1.f);
     std::cout<<"Pedal stems Close="<<on.first.second<<" dB (off "<<off.first.second<<"), Distant="<<on.second.second<<" dB (off "<<off.second.second<<")\n";
     check(on.first.first&&on.second.first&&on.first.second>-100.&&on.second.second>-100.
           &&on.first.second>off.first.second+6.&&on.second.second>off.second.second+6.,
           "pedal mechanics couple physically into Close and Distant direct stems");}
    // Only a fitted damper can fall. Compare the key-up impulse against an
    // otherwise identical held take, with the mechanical action isolated.
    {
      const auto release=[&](keyra::model::Body body,int note,int sustain,int pedalChannel,bool releaseKey){
        auto p=action();p.body=body;p.roomHeard=false;p.mechanics=0;p.sympathetic=0;b.start(p);
        e.controlChange(64,sustain,pedalChannel);p.mechanics=1;e.setParameters(p);
        e.noteOn(note,.7f,1);b.run(.1);
        if(releaseKey)e.noteOff(note,1);
        b.take=Take{};b.run(.1);return b.take.audio;
      };
      // First undamped MIDI key, from the five piano designs in PianoModel.cpp.
      const int firstBare[]{90,90,89,87,90};
      for(int i=0;i<static_cast<int>(std::size(firstBare));++i){
        const auto body=static_cast<keyra::model::Body>(i);
        for(int note:{firstBare[i]-1,firstBare[i]}){
          const auto dry=release(body,note,0,1,true),dryHeld=release(body,note,0,1,false);
          const auto down=release(body,note,127,1,true),downHeld=release(body,note,127,1,false);
          check(down==release(body,note,127,2,true),"both MIDI channels operate the same damper on release");
          double difference=0,returns=0;
          for(std::size_t n=0;n<down.size();++n){
            const double keyUp=down[n]-downHeld[n],ordinary=dry[n]-dryHeld[n];
            returns+=keyUp*keyUp;difference+=(keyUp-ordinary)*(keyUp-ordinary);}
          check(returns>1e-7,"a physical key returns under sustain, including an undamped treble key");
          if(note==firstBare[i])check(difference<returns*.003,"the first undamped key returns alike at both pedal depths");
          else check(difference>returns*.005,"the last fitted damper adds a distinct release when lowered");
        }
      }
    }
    // Two channels playing the same physical key share its latest blow.
    // It comes back only when the last owner lifts it, in either order.
    {
      const auto keyReturn=[&](int first,bool releaseFirst){
        const auto runOne=[&](float mech){
          auto p=action();p.roomHeard=false;p.sympathetic=0;p.mechanics=mech;b.start(p);
          e.noteOn(60,.3f,1);b.run(.12);e.noteOn(60,.9f,2);b.run(.09);
          if(releaseFirst)e.noteOff(60,first);
          b.take=Take{};b.run(.1);
          if(releaseFirst)e.noteOff(60,3-first);
          b.run(.12);return b.take;
        };
        Take t=runOne(1.f),base=runOne(0.f);
        for(std::size_t i=0;i<t.audio.size();++i)t.audio[i]-=base.audio[i];
        return t;
      };
      const auto ab=keyReturn(1,true),ba=keyReturn(2,true),held=keyReturn(1,false);
      check(ab.audio==ba.audio,"the final key return uses the latest blow on the physical key");
      check(std::equal(ab.audio.begin(),ab.audio.begin()+2*ab.at(.1),held.audio.begin()),
            "lifting one owner of a held key emits no mechanical return");
      check(ab.audio!=held.audio,"the last owner releases the mechanical action");
    }
    // The action sounds in the unified 32-line room, and Room sizes it.
    // Measured on Distant: now that ActionBurst no longer bypasses the board
    // via cased[s] into roomTank, Close's own dry board ring masks its subtle
    // pedal room tail, so the action's room presence and Room scaling are
    // verified on the room pair.
    {const auto tail=[&](float room,bool heard){auto p=action();p.mic[keyra::model::micClose]=0;p.mic[keyra::model::micDistant]=1;
       p.gain=.07f;p.sympathetic=0;p.room=room;p.roomHeard=heard;
       b.start(p);e.controlChange(64,127);b.run(.9);return b.take;};
     const double dry=tail(.5f,false).db(.15,.45),wet=tail(.5f,true).db(.15,.45);
     const double small=tail(0,true).db(.5,.8),large=tail(1,true).db(.5,.8);
     std::cout<<"the pedal's tail without the room "<<dry<<" dB, with it "<<wet<<" dB; 0.5 s on in the smallest room "<<small<<" dB, the largest "<<large<<" dB\n";
     check(wet>dry+3,"the action sounds in its room");
     check(large>small+10,"Room sizes the action's room");}
    // Mechanics must not propagate into the room reverb louder than the piano itself.
    {auto distant=[&](float mech,bool roomHeard){
       auto p=action();p.mic[keyra::model::micClose]=0;p.mic[keyra::model::micDistant]=1;
       p.gain=.7f;p.sympathetic=0;p.room=1.f;p.roomHeard=roomHeard;p.mechanics=mech;return p;
     };
     b.start(distant(1.f,false));b.run(.05);e.controlChange(64,127);b.run(.55);const Take dryPed=b.take;
     b.start(distant(1.f,true));b.run(.05);e.controlChange(64,127);b.run(.55);const Take wetPed=b.take;
     const double pedDry=dryPed.db(0,.45),pedWet=wetPed.db(0,.45),pedTail=wetPed.db(.20,.60);
     const auto renderC4=[&](float mech){
       b.start(distant(mech,true));b.run(.05);e.noteOn(60,80/127.f);b.run(.50);e.noteOff(60,80/127.f);b.run(.60);
       return b.take;
     };
     const Take noteOnly=renderC4(0.f);
     Take mechDiff=renderC4(1.f);
     for(std::size_t i=0;i<mechDiff.audio.size();++i)mechDiff.audio[i]-=noteOnly.audio[i];
     const double noteRelTail=noteOnly.db(.70,1.10),noteRelHi=noteRelTail+noteOnly.above(1000,.70,1.10);
     const double mechRelTail=mechDiff.db(.70,1.10),mechRelHi=mechRelTail+mechDiff.above(1000,.70,1.10);
     std::cout<<"Distant Room=1 Mech=1 guard: ped wet/dry="<<pedWet<<"/"<<pedDry<<" dB, ped tail="<<pedTail
              <<" dB vs C4 rel tail="<<noteRelTail<<" dB; mech rel tail="<<mechRelTail
              <<" dB (>1kHz "<<mechRelHi<<" vs "<<noteRelHi<<" dB)\n";
     check(pedWet<pedDry+3.,"wet Distant pedal does not boom far above its dry impact");
     check(pedTail<noteRelTail-10.,"Distant pedal room tail stays well below a C4 note tail");
     check(mechRelTail<noteRelTail-10.&&mechRelHi<noteRelHi-10.,
           "key mechanics room tail stays well below C4 note tail broadband and >1 kHz");}
    // Milestone 3 physical-action contracts across stems, lid, spatial L/R pan, and blocks.
    {
      constexpr int outs=2*keyra::model::micCount;
      const auto scoreStems=[&](float mech,float lid){
        auto p=action();p.mechanics=mech;p.lid=lid;p.sympathetic=0;p.roomHeard=false;
        b.start(p);
        std::array<Audio,outs> own;
        const auto step=[&](double sec){
          int left=static_cast<int>(std::lround(sec*48000));
          float l[128],r[128],buf[outs][128];float* at[outs];for(int c=0;c<outs;++c)at[c]=buf[c];
          while(left>0){const int n=std::min(128,left);e.process(l,r,at,n);
            for(int c=0;c<outs;++c)own[c].insert(own[c].end(),buf[c],buf[c]+n);left-=n;}
        };
        e.noteOn(60,.85f);step(.15);e.noteOff(60);step(.15);e.controlChange(64,127);step(.15);
        return own;
      };
      const auto on=scoreStems(1.f,1.f),off=scoreStems(0.f,1.f),shut=scoreStems(1.f,0.f);
      for(int m=0;m<keyra::model::micCount;++m){
        const auto stemDiff=[&](const std::array<Audio,outs>& a,const std::array<Audio,outs>& bTake,double from,double to){
          Take t;for(std::size_t i=0;i<a[2*m].size();++i){t.audio.push_back(a[2*m][i]-bTake[2*m][i]);t.audio.push_back(a[2*m+1][i]-bTake[2*m+1][i]);}
          return std::pair<bool,double>{t.safe(),t.db(from,to)};
        };
        const auto kd=stemDiff(on,off,.0,.15),ku=stemDiff(on,off,.15,.30),pd=stemDiff(on,off,.30,.45);
        check(kd.first&&kd.second>-95.&&ku.second>-95.&&pd.second>-95.,
              "all five mic stems carry audible keydown, keyup and pedal mechanics");
        if(m==keyra::model::micDistant){
          const auto pdShut=stemDiff(shut,off,.30,.45);
          std::cout<<"Distant pedal mechanics: lid open="<<pd.second<<" dB, closed="<<pdShut.second<<" dB\n";
          check(pdShut.second<pd.second-2.,"closing the lid attenuates external-mic pedal mechanics");
        }
      }
      // Realistic per-microphone mechanics differentiation across all 5 mics (Grand and Upright).
      {
        const auto measureBody=[&](keyra::model::Body body,const char* tag){
          const auto renderStems=[&](float mech){
            auto p=action();p.body=body;p.mechanics=mech;p.lid=1.f;p.sympathetic=0;p.roomHeard=false;p.gain=.07f;
            b.start(p);
            std::array<Audio,outs> own;
            const auto step=[&](double sec){
              int left=static_cast<int>(std::lround(sec*48000));
              float l[128],r[128],buf[outs][128];float* at[outs];for(int c=0;c<outs;++c)at[c]=buf[c];
              while(left>0){const int n=std::min(128,left);e.process(l,r,at,n);
                for(int c=0;c<outs;++c)own[c].insert(own[c].end(),buf[c],buf[c]+n);left-=n;}
            };
            e.noteOn(60,.85f);step(.15);e.noteOff(60);step(.15);e.controlChange(64,127);step(.15);
            return own;
          };
          const auto mOn=renderStems(1.f),mOff=renderStems(0.f);
          std::array<double,keyra::model::micCount> kdBb{},kdHi{},kuBb{},kuHi{},pdBb{},pdHi{};
          for(int m=0;m<keyra::model::micCount;++m){
            Take t;for(std::size_t i=0;i<mOn[2*m].size();++i){
              t.audio.push_back(mOn[2*m][i]-mOff[2*m][i]);t.audio.push_back(mOn[2*m+1][i]-mOff[2*m+1][i]);
            }
            kdBb[m]=t.db(0.,.15);kdHi[m]=kdBb[m]+t.above(1500,0.,.15);
            kuBb[m]=t.db(.15,.30);kuHi[m]=kuBb[m]+t.above(1500,.15,.30);
            pdBb[m]=t.db(.30,.45);pdHi[m]=pdBb[m]+t.above(1500,.30,.45);
          }
          std::cout<<tag<<" mic mechanics (KD / KU / PD broadband [>1.5kHz] dB):"
                   <<" Close="<<kdBb[0]<<"/"<<kuBb[0]<<"/"<<pdBb[0]<<" ["<<kdHi[0]<<"/"<<pdHi[0]<<"]"
                   <<" XY="<<kdBb[1]<<"/"<<kuBb[1]<<"/"<<pdBb[1]<<" ["<<kdHi[1]<<"/"<<pdHi[1]<<"]"
                   <<" Live="<<kdBb[2]<<"/"<<kuBb[2]<<"/"<<pdBb[2]<<" ["<<kdHi[2]<<"/"<<pdHi[2]<<"]"
                   <<" Distant="<<kdBb[3]<<"/"<<kuBb[3]<<"/"<<pdBb[3]<<" ["<<kdHi[3]<<"/"<<pdHi[3]<<"]"
                   <<" Tube="<<kdBb[4]<<"/"<<kuBb[4]<<"/"<<pdBb[4]<<" ["<<kdHi[4]<<"/"<<pdHi[4]<<"]\n";
          return std::tuple{kdBb,kdHi,kuBb,kuHi,pdBb,pdHi};
        };
        const auto [gKd,gKdHi,gKu,gKuHi,gPd,gPdHi]=measureBody(keyra::model::Body::concertGrand,"ConcertGrand");
        using keyra::model::micClose;using keyra::model::micXY;using keyra::model::micLive;
        using keyra::model::micDistant;using keyra::model::micTube;
        check(gKd[micClose]>gKd[micXY]&&gKd[micXY]>gKd[micLive]&&gKd[micLive]>gKd[micDistant]
              &&gKd[micClose]>gKd[micDistant]+5.,
              "Grand keydown mechanics fall smoothly from Close to XY to Live to Distant");
        check(gPd[micClose]>gPd[micXY]&&gPd[micXY]>gPd[micLive]&&gPd[micLive]>gPd[micDistant]
              &&gPd[micClose]>gPd[micDistant]+5.,
              "Grand pedal mechanics fall smoothly from Close to XY to Live to Distant");
        check(gKdHi[micClose]>gKdHi[micXY]&&gKdHi[micXY]>gKdHi[micLive]&&gKdHi[micLive]>gKdHi[micDistant]
              &&gKdHi[micClose]>gKdHi[micDistant]+15.,
              "Grand >1.5 kHz keydown mechanics darken sharply with distance from Close to Distant");
        check(gPdHi[micClose]>gPdHi[micXY]&&gPdHi[micXY]>gPdHi[micLive]&&gPdHi[micLive]>gPdHi[micDistant]
              &&gPdHi[micClose]>gPdHi[micDistant]+15.,
              "Grand >1.5 kHz pedal mechanics darken sharply with distance from Close to Distant");
        check(gKd[micTube]<gKd[micClose]&&gKd[micTube]>gKd[micLive]
              &&gKdHi[micTube]<gKdHi[micClose]&&gKdHi[micTube]>gKdHi[micLive],
              "Grand Tube sits between Close and Live in broadband and >1.5 kHz mechanics");
        const auto [uKd,uKdHi,uKu,uKuHi,uPd,uPdHi]=measureBody(keyra::model::Body::upright,"Upright");
        check(uKd[micLive]>uKd[micClose]+2.&&uKd[micLive]>uKd[micDistant]+6.
              &&uKdHi[micLive]>uKdHi[micClose]+5.&&uKdHi[micTube]>uKdHi[micClose]+3.,
              "Upright player-side Live and open-top Tube pick up louder, brighter mechanics than behind-board Close and Distant");
        check(uKd[micClose]>uKd[micXY]&&uKd[micXY]>uKd[micDistant]
              &&uKdHi[micClose]>uKdHi[micXY]&&uKdHi[micXY]>uKdHi[micDistant],
              "Upright rear/far mics soften and darken from Close (0.3m) to XY (1m) to Distant (4m)");
        (void)gKu;(void)gKuHi;(void)uKu;(void)uKuHi;(void)uPd;(void)uPdHi;
      }
      // Block-size invariance on air-filtered Distant and Live mics for action-only events.
      for(int mic:{static_cast<int>(keyra::model::micLive),static_cast<int>(keyra::model::micDistant)}){
        const auto filteredScore=[&](int block){
          auto p=action();p.mic[keyra::model::micClose]=0;p.mic[mic]=1.f;p.sympathetic=0;p.roomHeard=false;b.start(p);
          Take t;render(e,t,.02,block);e.controlChange(64,127);render(e,t,.15,block);e.controlChange(64,0);render(e,t,.2,block);
          return t.audio;
        };
        const auto refF=filteredScore(64);
        for(int block:{1,7,32})
          check(filteredScore(block)==refF,"air-filtered action-only mechanics are host-block-size invariant");
      }
      // Spatial L/R pan on Close: bass keybed/return pans L > R, treble pans R > L.
      const auto channelPan=[&](int midi){
        const Take diff=isolate(1,keyra::model::Body::concertGrand,midi,.85f,.08,.12,true);
        double l2=0,r2=0;
        for(std::size_t i=0;i<diff.audio.size();i+=2){l2+=diff.audio[i]*diff.audio[i];r2+=diff.audio[i+1]*diff.audio[i+1];}
        return std::pair<double,double>{10*std::log10(l2+1e-30),10*std::log10(r2+1e-30)};
      };
      const auto bassPan=channelPan(33),treblePan=channelPan(96);
      std::cout<<"Close action pan: A1 L/R="<<bassPan.first<<"/"<<bassPan.second<<" dB, C7 L/R="<<treblePan.first<<"/"<<treblePan.second<<" dB\n";
      check(bassPan.first>bassPan.second+.5&&treblePan.second>treblePan.first+.5,
            "bass keybed action pans left and treble pans right on Close");
      // Block-size invariance, reset cleanliness, and sleep-to-silence for action-only events.
      const auto actionScore=[&](int block){
        auto p=action();p.sympathetic=0;p.roomHeard=false;b.start(p);
        Take t;render(e,t,.02,block);e.controlChange(64,127);render(e,t,.15,block);e.controlChange(64,0);render(e,t,.2,block);
        return t.audio;
      };
      const auto ref=actionScore(64);
      for(int block:{1,7,31,32,33,65})
        check(actionScore(block)==ref,"action-only events are block-size invariant");
      check(actionScore(64)==ref,"resetting restores identical action-only output");
      auto p=action();p.sympathetic=0;b.start(p);e.controlChange(64,127);b.run(8.0);
      std::size_t last=0;for(std::size_t i=0;i<b.take.audio.size();++i)if(b.take.audio[i]!=0)last=i;
      std::cout<<"action-only pedal is silent after "<<last/2/48000.<<" s\n";
      check(last/2<b.take.at(7.0),"action-only pedal falls silent and sleeps cleanly");
    }
  }
  {
    // Tuning, the bend and the stretch.
    const auto a4=[&](float tuning,float bend){
      auto p=strings();p.tuning=tuning;b.start(p);e.pitchBend(bend);e.noteOn(69,.6f);b.run(1.2);
      return b.take.pitch(tuning*std::pow(2.,bend/12.),.2,1.2);
    };
    const double at440=a4(440,0),at432=a4(432,0),bent=a4(440,2);
    std::cout<<"A4 plays "<<at440<<" Hz, tuned to 432 "<<at432<<" Hz, bent two semitones "<<bent<<" Hz\n";
    check(std::abs(cents(at440,440))<2,"A4 is in tune");
    check(std::abs(cents(at432,432))<2,"Tuning moves A4");
    check(std::abs(cents(bent,440)-200)<3,"the bend moves the strings");
    const auto key=[&](int note,float stretch){
      auto p=strings();p.stretch=stretch;p.detune=0;b.start(p);e.noteOn(note,.6f);b.run(1.2);
      // The strike's own sound: in the treble the aftersound, which the
      // bridge does not move, takes over within half a second, a few cents
      // under it (PianoModel.cpp, tune).
      return cents(b.take.pitch(hertz(note),.03,.5,120),hertz(note));
    };
    const double c7[3]{key(96,0),key(96,1),key(96,2)},a1[3]{key(33,0),key(33,1),key(33,2)};
    std::cout<<"C7 at stretch 0, 1, 2: "<<c7[0]<<", "<<c7[1]<<", "<<c7[2]<<" cents; A1: "<<a1[0]<<", "<<a1[1]<<", "<<a1[2]<<" cents\n";
    check(std::abs(c7[0])<3&&std::abs(a1[0])<3,"without stretch the keys are in equal temperament");
    check(c7[1]>c7[0]+3&&c7[2]>c7[1]+3,"the stretch sharpens the treble");
    check(a1[1]<a1[0]-1&&a1[2]<a1[1]-1,"the stretch flattens the bass");
    // A change of tuning reaches what sounds.
    {auto p=strings();b.start(p);e.noteOn(69,.6f);b.run(.5);p.tuning=452;e.setParameters(p);b.run(1.2);
     check(std::abs(cents(b.take.pitch(452,.7,1.7),452))<3,"Tuning retunes sounding strings");}
  }
  {
    // Each control of the piano does what it says.
    const auto note=[&](const keyra::Parameters& p,int key,float velocity,double seconds){
      b.start(p);e.noteOn(key,velocity);b.run(seconds);return b.take;};
    {auto p=strings();p.hammer=-1;const Take soft=note(p,60,.7f,.5);p.hammer=1;const Take hard=note(p,60,.7f,.5);
     std::cout<<"Hammer -1 to 1: above 2 kHz "<<soft.above(2000,.02,.4)<<" to "<<hard.above(2000,.02,.4)<<" dB\n";
     check(hard.above(2000,.02,.4)>soft.above(2000,.02,.4)+6,"harder hammers play brighter");}
    {auto p=strings();const Take fresh=note(p,48,.8f,3);p.age=1;const Take old=note(p,48,.8f,3);
     const double f=fresh.above(1500,2,3)-fresh.above(1500,.05,.3),o=old.above(1500,2,3)-old.above(1500,.05,.3);
     std::cout<<"String age: C3's share above 1.5 kHz falls "<<-f<<" dB over 2.5 s new, "<<-o<<" dB old\n";
     check(o<f-3,"old strings lose their upper partials sooner");}
    {auto p=strings();p.detune=0;const Take pure=note(p,60,.6f,3);p.detune=1;const Take wide=note(p,60,.6f,3);
     // A unison's beat: how far its 50 ms levels stray from a smooth fall.
     // The fall bends once on its own, from the strings moving together to
     // what is left when they have fallen out of step, and since 2.14.0
     // bounded how far the bridge's give moves a unison's pitch the bend is
     // sharper: against a straight line a pure unison read 2.4 dB with no
     // beat in it. A cubic takes the bend and leaves the beat.
     const auto wobble=[](const Take& t){const int n=50;std::array<double,50> y{};double m[4][5]{};
       for(int i=0;i<n;++i){y[i]=t.db(.4+.05*i,.45+.05*i);const double x=2.*i/(n-1)-1,power[4]{1,x,x*x,x*x*x};
         for(int r=0;r<4;++r){for(int c=0;c<4;++c)m[r][c]+=power[r]*power[c];m[r][4]+=power[r]*y[i];}}
       for(int c=0;c<4;++c)for(int r=0;r<4;++r)if(r!=c){const double f=m[r][c]/m[c][c];for(int j=c;j<5;++j)m[r][j]-=f*m[c][j];}
       double sum=0;
       for(int i=0;i<n;++i){const double x=2.*i/(n-1)-1,d=y[i]-(m[0][4]/m[0][0]+x*m[1][4]/m[1][1]+x*x*m[2][4]/m[2][2]+x*x*x*m[3][4]/m[3][3]);sum+=d*d;}
       return std::sqrt(sum/n);};
     std::cout<<"Detune 0 to 1: C4's level wobbles "<<wobble(pure)<<" to "<<wobble(wide)<<" dB\n";
     check(wobble(wide)>wobble(pure)+.5,"detuned unisons beat");}
    {const auto span=[&](float dynamics){auto p=strings();p.dynamics=dynamics;
       return note(p,60,1,.4).db(.02,.4)-note(p,60,.2f,.4).db(.02,.4);};
     const double narrow=span(0),wide=span(1);
     std::cout<<"Dynamics 0 to 1: velocity 25 to 127 spans "<<narrow<<" to "<<wide<<" dB\n";
     check(narrow>4&&wide>narrow+10,"Dynamics widens the span between soft and hard playing");}
    {auto p=strings();const Take open=note(p,72,.8f,.5);p.lid=0;const Take shut=note(p,72,.8f,.5);
     std::cout<<"Lid open to shut (Close): above 2 kHz "<<open.above(2000,.02,.4)<<" to "<<shut.above(2000,.02,.4)<<" dB\n";
     // Close sits inside the rim under the lid, so the 2D FEM board's HF join
     // drops >2 kHz ~1.5 dB when shut, while external mics (Live) darken >4 dB.
     check(shut.above(2000,.02,.4)<open.above(2000,.02,.4)-1,"a closed lid is darker on Close");
     p.mic[0]=0;p.mic[keyra::model::micLive]=1;p.lid=1;const Take liveOpen=note(p,72,.8f,.5);
     p.lid=0;const Take liveShut=note(p,72,.8f,.5);
     const double liveHiOpen=liveOpen.db(.02,.4)+liveOpen.above(2000,.02,.4);
     const double liveHiShut=liveShut.db(.02,.4)+liveShut.above(2000,.02,.4);
     std::cout<<"Lid open to shut (Live): total >2 kHz "<<liveHiOpen<<" to "<<liveHiShut<<" dB\n";
     check(liveHiShut<liveHiOpen-4,"a closed lid strongly attenuates >2 kHz on external mics");}
    {auto u=strings();u.body=keyra::model::Body::upright;
     const Take uOpen=note(u,72,.8f,.5);u.lid=0;const Take uShut=note(u,72,.8f,.5);
     const double hiOpen=uOpen.db(.02,.4)+uOpen.above(2000,.02,.4);
     const double hiShut=uShut.db(.02,.4)+uShut.above(2000,.02,.4);
     std::cout<<"Upright lid open to shut (Close): total >2 kHz "<<hiOpen<<" to "<<hiShut<<" dB\n";
     check(hiShut<hiOpen-2,"Upright lid clearly darkens default Close mic when shut");}
    {// A staccato note leaves the board ringing.
     const auto ring=[&](float soundboard){auto p=strings();p.soundboard=soundboard;p.sympathetic=0;p.duplex=0;p.roomHeard=false;
       b.start(p);e.noteOn(48,.9f);b.run(.15);e.noteOff(48);b.run(.5);return b.take.db(.35,.55)-b.take.db(.02,.15);};
     const double dead=ring(0),lively=ring(1);
     std::cout<<"Soundboard 0 to 1: the ring after a staccato C3 "<<dead<<" to "<<lively<<" dB\n";
     check(lively>dead+3,"a livelier soundboard rings longer");}
    {// Under the pedal the open strings answer a struck one.
     const auto wash=[&](float sympathetic){auto p=strings();p.sympathetic=sympathetic;p.duplex=0;p.roomHeard=false;
       b.start(p);e.controlChange(64,127);e.noteOn(60,.9f);b.run(1.5);return b.take;};
     auto p=strings();p.sympathetic=0;p.duplex=0;p.roomHeard=false;
     b.start(p);e.noteOn(60,.9f);b.run(1.5);const Take alone=b.take;
     const Take dry=wash(0),wet=wash(1);
     // The fundamentals of the octave below C4, which only sympathy rings.
     const auto others=[&](const Take& t){double sum=0;for(int n=36;n<48;++n)sum+=std::pow(10.,t.tone(hertz(n),.5,1.5)/10);return 10*std::log10(sum);};
     std::cout<<"Sympathetic 0 to 1 under the pedal: the octave below rings "<<others(dry)<<" to "<<others(wet)<<" dB (no pedal "<<others(alone)<<")\n";
     check(others(wet)>others(dry)+6,"Sympathetic sets how the open strings answer");}
    {auto p=strings();p.duplex=0;p.sympathetic=0;const Take plain=note(p,84,.9f,.8);p.duplex=1;const Take ringing=note(p,84,.9f,.8);
     check(plain.audio!=ringing.audio,"Duplex changes the treble");
     p.body=keyra::model::Body::upright;p.duplex=0;const Take a=note(p,84,.9f,.4);p.duplex=1;
     check(a.audio==note(p,84,.9f,.4).audio,"the upright has no duplex scale");}
    {// The microphone pairs: each alone sounds, about as loud as the close
     // pair, and further off hears more room and a later sound.
     Take pair[keyra::model::micCount],dryTake[keyra::model::micCount];double dry[keyra::model::micCount];
     for(int m=0;m<keyra::model::micCount;++m){auto p=strings();for(int k=0;k<keyra::model::micCount;++k)p.mic[k]=k==m?1.f:0.f;
       b.start(p);for(int n:{48,60,64,67})e.noteOn(n,.7f);b.run(.6);for(int n:{48,60,64,67})e.noteOff(n);b.run(.6);pair[m]=b.take;
       // A level is a balance over the keyboard: since 2.18.0 each microphone
       // hears the walls from where it stands, and single keys stand 5 to 7 dB
       // apart between pairs, as between microphones in a room. Read on ten
       // keys from C2 to C6, every pair stands within 1.5 dB of the close pair
       // without the room; the four keys above put the live pair 2.8 dB under.
       p.roomHeard=false;b.start(p);for(int n:{36,43,48,55,60,64,67,72,79,84})e.noteOn(n,.7f);b.run(.6);dryTake[m]=b.take;dry[m]=b.take.db(0,.6);}
     for(int m=0;m<keyra::model::micCount;++m){
       std::cout<<keyra::micNames[m]<<": "<<pair[m].db(0,.6)<<" dB (without the room "<<dry[m]<<" dB), tail "<<pair[m].db(.8,1.2)-pair[m].db(0,.6)<<" dB, channels alike "<<pair[m].correlation(0,.6)<<'\n';
       check(std::abs(dry[m]-dry[0])<2,"each pair hears the piano as loud as the close pair does");
       // The least alike the image's law asks two microphones to be is
       // sin x / x at its first trough, -0.217 (PianoModel.cpp, designBoard).
       check(pair[m].correlation(0,.6)>-.217,"no pair sums out of phase");
       // The tube is one microphone, its two channels alike, its room too.
       if(m==keyra::model::micTube)check(pair[m].correlation(0,.6)>.9999,"the tube is mono");
       else if(m!=keyra::model::micXY)check(pair[keyra::model::micXY].correlation(0,.6)>pair[m].correlation(0,.6),"the coincident pair's channels are the most alike");
       for(int k=0;k<m;++k)check(pair[m].audio!=pair[k].audio,"each pair hears its own sound");}
     // Further off hears more of the room: read on each pair's own output,
     // which holds its own share of the room, at Room 0.5, where this check
     // was set when 0.5 was the default.
     {constexpr int outs=2*keyra::model::micCount;Audio own[outs];
      auto p=strings();p.room=.5f;b.start(p);
      const auto play=[&](double seconds){int left=static_cast<int>(std::lround(seconds*48000));
        float l[128],r[128],buffers[outs][128];float* at[outs];for(int c=0;c<outs;++c)at[c]=buffers[c];
        while(left>0){const int n=std::min(128,left);e.process(l,r,at,n);
          for(int c=0;c<outs;++c)own[c].insert(own[c].end(),buffers[c],buffers[c]+n);left-=n;}};
      for(int n:{48,60,64,67})e.noteOn(n,.7f);play(.6);for(int n:{48,60,64,67})e.noteOff(n);play(.6);
      const auto heard=[&](int m){Take t;for(std::size_t i=0;i<own[2*m].size();++i){t.audio.push_back(own[2*m][i]);t.audio.push_back(own[2*m+1][i]);}return t;};
      const Take distant=heard(keyra::model::micDistant),close=heard(keyra::model::micClose);
      std::cout<<"own outputs' tails: distant "<<distant.db(.8,1.2)-distant.db(0,.6)<<" dB, close "<<close.db(.8,1.2)-close.db(0,.6)<<" dB\n";
      // On the 2D ribbed FEM board, Distant integrates far-field low-mid and
      // early-wall energy in 0..0.6 s (+2.1 dB over dry), leaving +4.68 dB
      // relative tail (+7.34 dB absolute) above Close's direct output.
      check(distant.db(.8,1.2)-distant.db(0,.6)>close.db(.8,1.2)-close.db(0,.6)+4,"the distant pair hears more of the room");}
     // A cable receives the fixed piano, including its room, whichever
     // pairs happen to be mixed on the main output. Two notes at once have
     // different voicing corrections, so a gain after summing cannot pass.
     {
       constexpr int channels=2*keyra::model::micCount;
       struct Render {Audio main;std::array<Audio,channels> direct;};
       const auto record=[&](bool automate,bool connected,bool flip,bool reconnect){
         auto p=strings();p.body=keyra::model::Body::parlorGrand;
         if(automate){p.mic[0]=0;p.mic[1]=1;}
         p.invert[keyra::model::micClose]=flip;b.start(p);
         Render result;
         for(int block=0;block<180;++block){
           if(block==0){e.noteOn(60,.7f);e.noteOn(71,.8f);}
           if(block==40){e.noteOn(85,.75f);e.noteOff(60);}
           if(block==60&&automate){p.mic[1]=.2f;p.mic[2]=.7f;p.invert[2]=true;e.setParameters(p);}
           if(block==90&&automate){for(auto& level:p.mic)level=0;e.setParameters(p);}
           if(block==100){e.noteOff(71);e.noteOff(85);}
           constexpr int frames=64;float l[frames],r[frames],data[channels][frames];float* at[channels];
           for(int c=0;c<channels;++c)at[c]=data[c];
           const bool attached=connected&&(!reconnect||block<45||block>=75);
           e.process(l,r,attached?at:nullptr,frames);
           for(int i=0;i<frames;++i){result.main.push_back(l[i]);result.main.push_back(r[i]);}
           if(attached)for(int c=0;c<channels;++c)result.direct[c].insert(result.direct[c].end(),data[c],data[c]+frames);
         }
         return result;
       };
       for(bool reconnect:{false,true}){
         const auto reference=record(false,true,false,reconnect),changed=record(true,true,false,reconnect);
         for(int c=0;c<channels;++c)if(c/2!=keyra::model::micLive)
           check(reference.direct[c]==changed.direct[c],"a mic stem nulls across fader and other polarity automation");
         check(reference.main!=changed.main,"microphone automation is heard on the main mix");
       }
       const auto connected=record(true,true,false,false),unconnected=record(true,false,false,false);
       check(connected.main==unconnected.main,"opening direct microphone outputs preserves the main mix");
       const auto reconnected=record(true,true,false,true);
       // The output look-ahead starts empty on reconnection, then it
       // carries exactly the samples that a continuously connected mic saw.
       const auto lag=e.outputLatencySamples();
       for(int c=0;c<channels;++c){
         const auto& stem=reconnected.direct[c];const auto& continuous=connected.direct[c];
         check(std::equal(stem.begin()+45*64+lag,stem.end(),continuous.begin()+75*64+lag),
               "reconnecting a mic resumes its ongoing board, circuit and room");}
       // With the main faders down, a disconnected mic can be the only
       // receiver still ringing after every struck string has settled.
       const auto distantTail=[&](bool detach){
         auto p=strings();p.room=1;p.roomHeard=true;
         for(float& level:p.mic)level=0;
         b.start(p);e.noteOn(77,1);
         Audio tail;
         constexpr int reconnect=1950; // 2.6 s at 48 kHz
         for(int block=0;block<reconnect+150;++block){
           float l[64],r[64],mic[64];float* output[channels]{};
           output[2*keyra::model::micDistant]=mic;
           if(block==25)e.noteOff(77);
           e.process(l,r,detach&&block>=30&&block<reconnect?nullptr:output,64);
           if(block>=reconnect)tail.insert(tail.end(),mic,mic+64);
         }
         return tail;};
       const auto wet=distantTail(false),resumed=distantTail(true);
       check(std::any_of(wet.begin()+lag,wet.end(),[](float x){return std::abs(x)>1.e-6f;})
             &&std::equal(wet.begin()+lag,wet.end(),resumed.begin()+lag),
             "reconnecting after two seconds of muted main preserves the distant tail");
       const auto inverted=record(true,true,true,false);
       for(int c=0;c<2;++c){
         bool opposite=true;for(std::size_t i=0;i<inverted.direct[c].size();++i)
           opposite=opposite&&inverted.direct[c][i]==-connected.direct[c][i];
         check(opposite,"a direct output follows its own polarity");}
     }
     // The room is heard in the microphones alone (the owner, 2026-11-16: "can
     // we get back to the previous room behaviour where we had room in all the
     // mics?"): with every pair down nothing sounds, whatever Room's size.
     auto p=strings();for(float& level:p.mic)level=0;p.room=1;b.start(p);e.noteOn(60,.8f);b.run(.3);
     check(b.take.peak(0,.3)==0,"with every pair down the strings are unheard");
     // Room is the room's size: a held C4 let go at the live pair rings on in
     // the largest room where the smallest has died (T60 2.2 s and 0.29 s).
     p.mic[keyra::model::micLive]=1;p.room=0;
     b.start(p);e.noteOn(60,.8f);b.run(.2);e.noteOff(60);b.run(1.4);const double small=b.take.db(1.2,1.6);
     p.room=1;b.start(p);e.noteOn(60,.8f);b.run(.2);e.noteOff(60);b.run(1.4);
     std::cout<<"Room 0 to 1 at the live pair: 1 s after the release "<<small<<" to "<<b.take.db(1.2,1.6)<<" dB\n";
     check(b.take.db(1.2,1.6)>small+20,"Room sizes the room");}
    {auto p=strings();p.width=0;const Take mono=note(p,55,.8f,.3);
     bool same=true;for(std::size_t i=0;i<mono.audio.size();i+=2)same=same&&mono.audio[i]==mono.audio[i+1];
     check(same,"at Width 0 the channels are one");
     p.width=1;const Take wide=note(p,55,.8f,.3);p.width=.75f;const Take pairs=note(p,55,.8f,.3);
     check(wide.correlation(0,.3)<pairs.correlation(0,.3),"Width widens the image");}
    {auto p=strings();const Take bare=note(p,60,.8f,.5);p.felt=1;const Take felted=note(p,60,.8f,.5);
     std::cout<<"Practice felt: "<<felted.db(.02,.4)-bare.db(.02,.4)<<" dB, above 1 kHz "<<felted.above(1000,.02,.4)-bare.above(1000,.02,.4)<<" dB more\n";
     // At four decades (2.21.0, the owner's choice by ear) the strip takes
     // 14 dB from this C4 where three decades took 8, and the fundamental
     // falls with the rest, the felt lying on the string: what the note holds
     // above 1 kHz falls 7 dB further than its level, where it fell 12
     // further. So the limits are 10 dB softer and 5 dB darker than that,
     // where they were 3 and 10.
     check(felted.db(.02,.4)<bare.db(.02,.4)-10&&felted.above(1000,.02,.4)<bare.above(1000,.02,.4)-5,"the practice felt plays softer and darker");}
    {auto p=strings();p.gain=.35f;const Take half=note(p,60,.5f,.3);p.gain=.7f;
     check(std::abs(note(p,60,.5f,.3).db(.02,.3)-half.db(.02,.3)-6.02)<.5,"Output is the level");}
    // Each piano is its own instrument.
    {Take body[keyra::model::bodyCount];
     for(int k=0;k<keyra::model::bodyCount;++k){auto p=strings();p.body=static_cast<keyra::model::Body>(k);body[k]=note(p,36,.8f,.5);
       check(body[k].db(.02,.5)>-40&&body[k].safe(),"every piano plays");
       for(int j=0;j<k;++j)check(body[k].audio!=body[j].audio,"each piano is its own");}}
    // Every factory preset plays, and no two alike.
    {std::vector<Take> preset;
     for(const auto& x:keyra::factoryPresets){auto p=keyra::withPreset(strings(),x);p.mechanics=0;preset.push_back(note(p,60,.7f,.3));
       check(preset.back().db(.02,.3)>-45&&preset.back().safe(),"every preset plays");
       for(std::size_t j=0;j+1<preset.size();++j)check(preset.back().audio!=preset[j].audio,"no two presets are alike");}}
  }
  {
    // A piano changed while it sounds: the strings of the old one stop, and
    // the new one plays.
    auto p=strings();b.start(p);e.controlChange(64,127);e.noteOn(48,.9f);b.run(.3);
    p.body=keyra::model::Body::upright;e.setParameters(p);b.run(.3);e.noteOn(60,.7f);b.run(.3);
    check(b.take.safe()&&b.take.db(.6,.9)>-45,"a piano changed while it sounds plays on");
    const double changed=b.take.db(.6,.9);
    b.start(p);e.controlChange(64,127);b.run(.6);e.noteOn(60,.7f);b.run(.3);
    check(std::abs(changed-b.take.db(.6,.9))<1,"the new piano plays as itself");
  }
  {
    // Sample rates: the same piano at each.
    double level48=0,treble48=0,pedal48=0;
    for(const double rate:{48000.,44100.,88200.,96000.,176400.,192000.,22050.}){
      auto engine=std::make_unique<keyra::Engine>(rate);engine->setSteadyStrikesForMeasurement(true);engine->setParameters(strings());
      Take take;take.rate=rate;engine->noteOn(69,.7f);render(*engine,take,1.2);
      const double level=take.db(.02,.5),f=take.pitch(440,.2,1.2);
      if(rate==48000)level48=level;
      std::cout<<rate<<" Hz: A4 "<<f<<" Hz, "<<level<<" dB, latency "<<engine->outputLatencySamples()<<" samples\n";
      check(std::abs(cents(f,440))<2,"A4 is in tune at every sample rate");
      check(std::abs(level-level48)<1.5,"the level is the same at every sample rate");
      check(take.safe(),"every sample rate plays safely");
      // The dry A4 check misses late treble reflections. The Baby
      // Grand's factory E7 used to jump by several dB at double rate.
      if(rate>=44100){
        engine->setSteadyStrikesForMeasurement(false);
        engine->setParameters(keyra::withPreset({},keyra::factoryPresets[3]));
        engine->reset();engine->noteOn(100,64.f/127);
        Take treble;treble.rate=rate;render(*engine,treble,.51,64);
        const double delay=engine->outputLatencySamples()/rate;
        const double levelE7=treble.db(.05+delay,.5+delay);
        if(rate==48000)treble48=levelE7;
        check(treble.safe()&&levelE7>-60&&std::abs(levelE7-treble48)<1.5,
              "Baby Grand E7 keeps its voiced level across sample rates");

        // A separate reflection path is audible with the pedal down.
        // On Studio E6 it used to move by more than 6 dB from 44.1 to
        // 96 kHz. Keep event times fixed in seconds across sample rates.
        keyra::Parameters p{};p.body=keyra::model::Body::studioGrand;
        p.age=.1f;p.detune=.4f;p.width=.75f;
        engine->setParameters(p);engine->reset();engine->controlChange(64,127);
        Take pedal;pedal.rate=rate;
        const auto until=[&](double seconds){
          const auto frames=std::lround(seconds*rate)-static_cast<long>(pedal.audio.size()/2);
          render(*engine,pedal,frames/rate,64);
        };
        engine->noteOn(88,93.f/127);until(.089);engine->noteOff(88,.492f,1);
        until(.101);engine->noteOn(88,93.f/127);until(.188);engine->noteOff(88,.492f,1);
        until(.213);engine->noteOn(88,93.f/127);until(.521);
        const double levelPedal=pedal.db(.047+delay,.511+delay);
        if(rate==48000)pedal48=levelPedal;
        check(pedal.safe()&&levelPedal>-60&&std::abs(levelPedal-pedal48)<1.,
              "Studio E6 repeated under full pedal stays within 1 dB of 48 kHz");
      }
    }
    for(const double rate:{0.,-1.,1e9,std::numeric_limits<double>::quiet_NaN()}){
      auto engine=std::make_unique<keyra::Engine>(rate);Take take;engine->noteOn(60,.8f);render(*engine,take,.1);
      check(take.safe()&&take.peak(0,.1)>0,"a nonsense sample rate is bounded to one that plays");
    }
  }
  {
    // What is not a key, a channel or a number is ignored or bounded.
    b.start(keyra::Parameters{});
    for(int n:{-5,0,11,15,20,109,127,4000}){e.noteOn(n,.8f);e.noteOff(n);}
    for(int ch:{0,17,-3,99}){e.noteOn(60,.8f,ch);e.controlChange(64,127,ch);e.pitchBend(3,ch);}
    b.run(.1);check(b.take.peak(0,.1)==0,"notes off the keyboard and channels that do not exist play nothing");
    const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
    keyra::Parameters wild;
    float* fields[]{&wild.gain,&wild.hammer,&wild.age,&wild.detune,&wild.stretch,&wild.dynamics,&wild.lid,&wild.soundboard,&wild.sympathetic,
                    &wild.duplex,&wild.mic[0],&wild.mic[3],&wild.room,&wild.width,&wild.tuning,&wild.felt,&wild.mute,&wild.sustain,
                    &wild.sostenuto,&wild.soft,&wild.mechanics};
    for(const float value:{nan,inf,-inf,1e30f,-1e30f}){
      for(float* field:fields)*field=value;
      wild.body=static_cast<keyra::model::Body>(value>0?99:-7);
      b.start(wild);e.noteOn(60,nan);e.noteOn(48,inf);e.noteOn(64,2.f);e.pitchBend(nan);e.pitchBend(inf);e.controlChange(64,9999);e.controlChange(1,-4);
      b.run(.2);e.noteOff(48);b.run(.1);
      check(b.take.safe(),"controls that are not numbers are bounded");
    }
    std::array<float,4> left{{1,2,3,4}},right{{5,6,7,8}};
    e.process(left.data(),right.data(),0);e.process(left.data(),right.data(),-1);
    e.process(nullptr,right.data(),4);e.process(left.data(),nullptr,4);
    check(left[0]==1&&right[3]==8,"an invalid render span leaves its memory alone");
  }
  {
    // The loudest playing stays under full scale at any Output, and typical
    // playing is not squeezed by the output stage.
    for(const float gain:{.7f,2.f}){
      keyra::Parameters p;p.gain=gain;b.start(p);e.controlChange(64,127);
      for(int round=0;round<3;++round){for(int n:{24,31,36,43,48,55,60,64,67,72,76,84})e.noteOn(n,1);b.run(.5);for(int n:{24,31,36,43,48,55,60,64,67,72,76,84})e.noteOff(n);}
      std::cout<<"twelve keys at 127 under the pedal, Output "<<gain<<": peak "<<20*std::log10(b.take.peak(0,1.5))<<" dBFS\n";
      check(b.take.safe()&&b.take.peak(0,1.5)<=1,"the loudest playing stays under full scale");
    }
  }
  {
    // Pianos designed at the same moment on several threads, as a host
    // loading a session's instances does, are the piano designed alone.
    const auto chord=[](keyra::Engine& engine){
      engine.setSteadyStrikesForMeasurement(true);engine.setParameters(strings());engine.reset();
      Take take;for(int n:{36,60,64,91})engine.noteOn(n,.7f);render(engine,take,.5);return take.audio;
    };
    // The much-played engine of the checks above is that piano again after a
    // reset, its last pitch bend included.
    e.pitchBend(1.5f);b.run(.1);
    const auto alone=chord(e);
    constexpr int instances=4;
    std::vector<float> together[instances];
    std::vector<std::thread> threads;
    for(auto& audio:together)threads.emplace_back([&audio,&chord]{keyra::Engine engine(48000);audio=chord(engine);});
    for(auto& thread:threads)thread.join();
    bool same=true;for(const auto& audio:together)same=same&&audio==alone;
    check(same,"pianos designed together on several threads are the piano designed alone");
  }
  {
    // Nothing a host calls on the audio thread allocates.
    keyra::Parameters p;e.setParameters(p);e.reset();
    std::array<float,256> l{},r{};
    trap=true;
    e.noteOn(60,.8f);e.noteOn(14,1);e.process(l.data(),r.data(),256);
    p.body=keyra::model::Body::upright;p.hammer=.5f;p.mic[2]=1;p.tuning=443;p.soundboard=.9f;e.setParameters(p);
    e.controlChange(64,127);e.controlChange(66,127);e.controlChange(67,90);e.controlChange(1,30);e.pitchBend(1.5f);
    e.noteOn(36,1,4);e.process(l.data(),r.data(),256);e.noteOff(60);e.noteOff(14);e.process(l.data(),r.data(),100);
    (void)e.pedalState();(void)e.outputLatencySamples();
    e.controlChange(123,0);e.controlChange(121,0);e.controlChange(120,0);e.reset();e.process(l.data(),r.data(),64);
    trap=false;
    check(allocations==0,"events, controls, rendering and reset allocate nothing");
  }
  {
    // Commit 7: Engine-level live Body switch (concertGrand -> babyGrand, ~2.3 dB pascalScale step)
    // stays click-free across pascalScale switch and preserves notes struck during the 20 ms fade.
    auto p=strings();p.body=keyra::model::Body::concertGrand;
    b.start(p);
    for(int m:{48,52,55,60})e.noteOn(m,.85f);
    b.run(.15);
    const double peakBefore=b.take.peak(.01,.15);
    double ringStep=0;
    for(std::size_t i=b.take.at(.05);i<b.take.at(.15);++i){
      ringStep=std::max(ringStep,std::abs(double(b.take.audio[2*i]-b.take.audio[2*(i-1)])));
      ringStep=std::max(ringStep,std::abs(double(b.take.audio[2*i+1]-b.take.audio[2*(i-1)+1])));
    }
    const std::size_t swIdx=b.take.audio.size()/2;
    p.body=keyra::model::Body::babyGrand;e.setParameters(p);
    b.run(.04);
    double maxStep=0,boundaryStep=0;
    const std::size_t fadeEnd=swIdx+static_cast<std::size_t>(std::lround(.020*48000))+static_cast<std::size_t>(e.outputLatencySamples());
    const std::size_t totalFrames=b.take.audio.size()/2;
    for(std::size_t i=std::max<std::size_t>(1,swIdx);i<totalFrames;++i){
      const double st=std::max(std::abs(double(b.take.audio[2*i]-b.take.audio[2*(i-1)])),
                               std::abs(double(b.take.audio[2*i+1]-b.take.audio[2*(i-1)+1])));
      maxStep=std::max(maxStep,st);
      if(i+16>=fadeEnd&&i<=fadeEnd+16)boundaryStep=std::max(boundaryStep,st);
    }
    std::cout<<"Engine BodyFade: peak="<<peakBefore<<" ringStep="<<ringStep<<" maxStep="<<maxStep<<" boundaryStep="<<boundaryStep<<"\n";
    check(peakBefore>.05&&maxStep<=std::max(ringStep*1.15,.08*peakBefore)&&boundaryStep<.005*peakBefore,
          "Engine live Body switch is click-free across pascalScale change");
    e.noteOn(60,.8f);b.run(.05);
    p.body=keyra::model::Body::upright;e.setParameters(p);
    b.run(.005);
    e.noteOn(72,.85f);
    const double tHit=b.now();
    b.run(.08);
    check(b.take.db(tHit+.025,b.now())>-40,"note triggered during Engine 20 ms Body fade survives onto new Body");
  }
  {
    // Commit 1 regressions: dynamics parameter sanitization and exact Mechanics exponent.
    const double exactExp=std::log(static_cast<double>(keyra::defaultMechanicsGain)/keyra::maximumMechanicsGain)
                          /std::log(static_cast<double>(keyra::defaultMechanicsPosition));
    check(std::abs(keyra::mechanicsControlDetail::exponent()-exactExp)<1e-15,
          "MechanicsControl constexpr exponent matches exact log ratio");
    const auto renderWithDynamics=[](float dyn){
      keyra::Engine eng(48000);
      auto p=strings();p.dynamics=dyn;
      eng.setParameters(p);
      eng.setSteadyStrikesForMeasurement(false);
      eng.noteOn(60,.8f);
      std::vector<float> out(4096*2);
      std::vector<float> l(4096),r(4096);
      eng.process(l.data(),r.data(),4096);
      for(int i=0;i<4096;++i){out[2*i]=l[i];out[2*i+1]=r[i];}
      return out;
    };
    const auto refZero=renderWithDynamics(0.f);
    const auto badThird=renderWithDynamics(-1.f/3.f);
    const auto badNan=renderWithDynamics(std::numeric_limits<float>::quiet_NaN());
    check(badThird==refZero&&badNan==refZero,"invalid dynamics clamps to 0 instead of diverging or NaN-collapsing");

    // Engine Upright -> Concert Grand mid-fade tap+release on MIDI 88 supplies destination damper contact
    // (note 48 stays held throughout so no other release contaminates MIDI 88's damper thump isolation).
    const auto engineMechOnly88=[&](float sustainPedal){
      const auto runOne=[&](float mech){
        auto p=strings();p.body=keyra::model::Body::upright;p.mechanics=mech;p.sustain=sustainPedal;
        b.start(p);e.noteOn(48,.6f);b.run(.03);
        p.body=keyra::model::Body::concertGrand;e.setParameters(p);b.run(.004);
        e.noteOn(88,.85f);b.run(.004);
        e.noteOff(88,.5f);
        b.run(.08);
        e.noteOff(48,.5f);
        return b.take;
      };
      Take on=runOne(.8f),off=runOne(0.f);
      for(std::size_t i=0;i<on.audio.size();++i)on.audio[i]-=off.audio[i];
      return on;
    };
    const Take engU2gUp=engineMechOnly88(0.f),engU2gPedal=engineMechOnly88(.9f);
    double engDamp88Sq=0;
    const std::size_t u2gA=engU2gUp.at(.054),u2gB=engU2gUp.at(.090);
    for(std::size_t i=2*u2gA;i<2*u2gB;++i){
      const double d=engU2gUp.audio[i]-engU2gPedal.audio[i];
      engDamp88Sq+=d*d;
    }
    check(std::sqrt(engDamp88Sq/static_cast<double>(2*(u2gB-u2gA)))>1e-4,
          "Engine Upright->Concert Grand fade captures destination damper contact on MIDI 88");

    // Sostenuto capture during an Upright -> Concert Grand fade suppresses the undamped-key fallback damper thump on MIDI 88.
    const auto engineSostCaptured88Mech=[&](bool captureSost,float sustainPedal){
      const auto runOne=[&](float mech){
        auto p=strings();p.body=keyra::model::Body::upright;p.mechanics=mech;p.sympathetic=0.f;p.sustain=sustainPedal;
        b.start(p);e.noteOn(48,.6f);b.run(.03);
        p.body=keyra::model::Body::concertGrand;e.setParameters(p);b.run(.004);
        e.noteOn(88,.85f);
        b.run(.002);
        if(captureSost)e.controlChange(66,127); // sostenuto captures MIDI 88 while held
        b.run(.002);
        e.noteOff(88,.5f); // MIDI 88 is undamped on outgoing Upright: captured[] must bypass pedal fallback -> contact=0
        b.run(.08);
        e.controlChange(66,0);e.noteOff(48,.5f);
        return b.take;
      };
      Take on=runOne(.8f),off=runOne(0.f);
      for(std::size_t i=0;i<on.audio.size();++i)on.audio[i]-=off.audio[i];
      return on;
    };
    const Take sost88Cap=engineSostCaptured88Mech(true,0.f),sost88RefZero=engineSostCaptured88Mech(true,.9f),sost88Uncap=engineSostCaptured88Mech(false,0.f);
    double sostDiffMax=0,sostUncapSq=0;
    for(std::size_t i=2*sost88Cap.at(.050);i<sost88Cap.audio.size();++i){
      sostDiffMax=std::max(sostDiffMax,std::abs(double(sost88Cap.audio[i]-sost88RefZero.audio[i])));
      const double u=sost88Cap.audio[i]-sost88Uncap.audio[i];
      sostUncapSq+=u*u;
    }
    check(sostDiffMax<1e-6&&std::sqrt(sostUncapSq/static_cast<double>(sost88Cap.audio.size()-2*sost88Cap.at(.050)))>1e-4,
          "Engine sostenuto capture on MIDI 88 suppresses Upright->Concert Grand damper contact fallback");

    // Held fade-replayed key released after Engine sleeps wakes Engine normally and respects gain=0.
    const auto engineSleepAfterFadeRelease=[&](float releaseGain){
      auto p=strings();p.body=keyra::model::Body::concertGrand;p.mechanics=1.f;p.roomHeard=false;p.sympathetic=0.f;
      b.start(p);e.noteOn(48,.7f);b.run(.03);
      p.body=keyra::model::Body::parlorGrand;e.setParameters(p);b.run(.001);
      e.noteOn(100,.85f);b.run(.004);e.noteOff(48,.5f);
      for(int s=0;s<48&&!e.silent();++s)b.run(.25);
      check(e.silent(),"held E7 falls silent and puts Engine to sleep before post-sleep release");
      p.gain=releaseGain;e.setParameters(p);
      b.run(.05);
      e.noteOff(100,.5f);
      const std::size_t relSampleOffset=b.take.audio.size();
      b.run(.15);
      float peak=0.f;
      for(std::size_t i=relSampleOffset;i<b.take.audio.size();++i)
        peak=std::max(peak,std::abs(b.take.audio[i]));
      return peak;
    };
    const float sleepRel0=engineSleepAfterFadeRelease(0.f),sleepRel1=engineSleepAfterFadeRelease(1.f);
    check(sleepRel0==0.f&&sleepRel1>1e-4f,
          "held fade-replayed key released after Engine sleep obeys gain=0 and wakes output stage");

    // Releasing MIDI 88 on Upright before a Concert Grand switch retains pedal damper contact for the destination.
    const auto upright88DeferredToGrand=[&](float sustainPedal){
      const auto runOne=[&](float mech){
        auto p=strings();p.body=keyra::model::Body::concertGrand;p.mechanics=mech;p.sympathetic=0.f;p.sustain=sustainPedal;
        b.start(p);e.noteOn(48,.6f);b.run(.03);
        p.body=keyra::model::Body::upright;e.setParameters(p);b.run(.001); // .031 (+1 ms): offset = 19 ms
        e.noteOn(60,.05f);b.run(.001);e.noteOff(60,.5f); // .032: soft key queues fadeReplayShift ~ 8.6 ms
        e.noteOn(88,.85f);
        b.run(.020); // .052: Fade #1 ended on Upright; MIDI 88 is undamped on Upright
        e.noteOff(88,.5f); // queued ~ .052 + .019 + .0086 = .0796
        b.run(.001); // .053: switch back to Concert Grand [.053 .. .073] (MIDI 88 HAS a damper on Concert Grand)
        p.body=keyra::model::Body::concertGrand;e.setParameters(p);
        b.run(.055);
        e.noteOff(48,.5f);
        return b.take;
      };
      Take on=runOne(.8f),off=runOne(0.f);
      for(std::size_t i=0;i<on.audio.size();++i)on.audio[i]-=off.audio[i];
      return on;
    };
    const Take u88Up=upright88DeferredToGrand(0.f),u88Ped=upright88DeferredToGrand(.9f);
    double u88DiffSq=0;
    const std::size_t u88A=u88Up.at(.078),u88B=u88Up.at(.102);
    for(std::size_t i=2*u88A;i<2*u88B;++i){
      const double d=u88Up.audio[i]-u88Ped.audio[i];
      u88DiffSq+=d*d;
    }
    check(std::sqrt(u88DiffSq/static_cast<double>(2*(u88B-u88A)))>1e-4,
          "Engine MIDI 88 deferred release on Upright retains pedal contact for Concert Grand switch");
  }
  {
    // Direct mic buses must finish draining outputLatencySamples() after a live Body
    // fade-out completes with main faders at 0, without click truncation or block-size drift.
    constexpr int channels=2*keyra::model::micCount;
    constexpr int preSamples=2400,postSamples=1500,totalSamples=preSamples+postSamples;
    const int lag=e.outputLatencySamples();
    struct MicTake {
      std::array<Audio,channels> direct;
      std::vector<bool> silent;
    };
    const auto take=[&](int block){
      auto p=strings();
      for(auto& level:p.mic)level=0.f;
      p.body=keyra::model::Body::concertGrand;p.mechanics=0.f;
      b.start(p);
      e.noteOn(48,.85f);e.noteOn(60,.8f);e.noteOn(67,.75f);
      MicTake result;
      for(int c=0;c<channels;++c)result.direct[c].reserve(totalSamples);
      result.silent.reserve(totalSamples);
      const auto runSamples=[&](int count){
        std::vector<float> l(static_cast<std::size_t>(block)),r(static_cast<std::size_t>(block));
        std::array<std::vector<float>,channels> stemBuf;
        float* at[channels];
        for(int c=0;c<channels;++c){
          stemBuf[c].resize(static_cast<std::size_t>(block));
          at[c]=stemBuf[c].data();
        }
        int done=0;
        while(done<count){
          const int n=std::min(block,count-done);
          e.process(l.data(),r.data(),at,n);
          for(int c=0;c<channels;++c)result.direct[c].insert(result.direct[c].end(),stemBuf[c].data(),stemBuf[c].data()+n);
          result.silent.insert(result.silent.end(),static_cast<std::size_t>(n),e.silent());
          done+=n;
        }
      };
      runSamples(preSamples);
      e.noteOff(48);e.noteOff(60);e.noteOff(67);
      p.body=keyra::model::Body::upright;
      e.setParameters(p);
      runSamples(postSamples);
      return result;
    };
    const MicTake by1=take(1),by64=take(64),by512=take(512);
    const int fadeEnd=preSamples+960; // 20 ms body fade at 48 kHz
    const int drainEnd=fadeEnd+lag;
    float prePeak=0.f,tailRms=0.f,maxStep=0.f;
    double tailSq=0.;
    for(int c=0;c<channels;++c){
      for(int i=0;i<preSamples;++i)prePeak=std::max(prePeak,std::abs(by1.direct[c][static_cast<std::size_t>(i)]));
      for(int i=fadeEnd;i<drainEnd;++i){
        const float x=by1.direct[c][static_cast<std::size_t>(i)];
        tailSq+=static_cast<double>(x)*x;
      }
      for(int i=fadeEnd-32;i<drainEnd+32;++i)
        maxStep=std::max(maxStep,std::abs(by1.direct[c][static_cast<std::size_t>(i)]-by1.direct[c][static_cast<std::size_t>(i-1)]));
    }
    tailRms=static_cast<float>(std::sqrt(tailSq/static_cast<double>(channels*lag)));
    bool staysAwakeThroughDrain=true;
    for(int i=preSamples;i<drainEnd-1;++i)staysAwakeThroughDrain=staysAwakeThroughDrain&&!by1.silent[static_cast<std::size_t>(i)];
    check(prePeak>0.01f,"direct mic stems sound before live body fade-out with main faders at zero");
    check(tailRms>1e-4f,"direct mic stems drain their look-ahead tail after body fade completion");
    check(maxStep<0.01f,"direct mic stems fade out through look-ahead without truncation clicks");
    check(staysAwakeThroughDrain&&by1.silent[static_cast<std::size_t>(drainEnd+15)],
          "engine waits outputLatencySamples after body fade-out before entering sleep");
    bool blockInvariant=true;
    for(int c=0;c<channels;++c)
      blockInvariant=blockInvariant&&(by1.direct[c]==by64.direct[c])&&(by1.direct[c]==by512.direct[c]);
    check(blockInvariant,"direct mic stems are block-size invariant across live body fade-out with zero main mix");
  }

  // O(1) key damper sync: multi-channel overlap, sostenuto capture, and CC 123 release.
  {
    Bench b;auto p=strings();p.roomHeard=false;p.sympathetic=0;p.gain=.1f;
    b.start(p);
    // Same key pressed on ch 1 and ch 2: releasing ch 1 keeps damper lifted until ch 2 releases.
    b.engine.noteOn(60,.8f,1);b.engine.noteOn(60,.8f,2);
    b.run(.15);
    b.engine.noteOff(60,1);
    b.run(.25);
    const double stillRingDb=b.take.db(.25,.38);
    b.engine.noteOff(60,2);
    b.run(.25);
    const double afterSecondOffDb=b.take.db(.50,.63);
    check(b.take.safe()&&stillRingDb>-45.&&afterSecondOffDb<stillRingDb-10.,
          "releasing one channel of a shared key keeps damper lifted until the second channel releases");

    // Sostenuto captures held note across noteOff, then CC 123 clears remaining channel presses.
    b.start(p);
    b.engine.noteOn(48,.85f,1);
    b.run(.03);
    b.engine.controlChange(66,127,1);
    b.engine.noteOff(48,1);
    b.run(.25);
    const double sostHeldDb=b.take.db(.15,.27);
    b.engine.noteOn(55,.8f,1);
    b.run(.05);
    b.engine.controlChange(123,0,1); // releases note 55, while sostenuto still holds 48 until CC 66=0
    b.run(.20);
    b.engine.controlChange(66,0,1);
    b.run(.25);
    const double afterSostOffDb=b.take.db(.62,.75);
    check(b.take.safe()&&sostHeldDb>-45.&&afterSostOffDb<sostHeldDb-10.,
          "sostenuto capture and CC 123 keep damper state exact under per-key O(1) sync");
  }

  // Keyra 3.0.7: Engine latency-aligned Mechanics Out, Resonator In, and 64-sample CV-rate modulation sweeps.
  {
    // 1. Worst-case 10-finger ff cluster + pedal stomp across all 5 bodies on Mechanics Out: unclipped (<0.99), loud, knob-independent, 0 live allocs.
    double worstClusterPeak=0.;
    for(auto body:{keyra::model::Body::concertGrand,keyra::model::Body::studioGrand,keyra::model::Body::parlorGrand,keyra::model::Body::babyGrand,keyra::model::Body::upright}){
      const auto runCluster=[&](float mechGain){
        keyra::Parameters p;p.body=body;p.mechanics=mechGain;p.room=.9f;
        keyra::Engine eng{48000};
        eng.setSteadyStrikesForMeasurement(true);
        eng.setParameters(p);
        eng.setMechanicsOutputEnabled(true);
        std::array<float,64> l{},r{},ml{},mr{};
        std::vector<float> mainAudio,mechAudio;
        trap=true;
        eng.controlChange(64,127,1);
        for(int midi:{24,36,48,55,60,64,67,72,84,96})eng.noteOn(midi,1.f,1);
        for(int blk=0;blk<300;++blk){
          if(blk==180){
            for(int midi:{24,36,48,55,60,64,67,72,84,96})eng.noteOff(midi,1.f,1);
            eng.controlChange(64,0,1);
          }
          float* mechPtr[2]{ml.data(),mr.data()};
          eng.process(l.data(),r.data(),nullptr,mechPtr,nullptr,64);
          trap=false;
          for(int s=0;s<64;++s){
            mainAudio.push_back(l[s]);mainAudio.push_back(r[s]);
            mechAudio.push_back(ml[s]);mechAudio.push_back(mr[s]);
          }
          trap=true;
        }
        trap=false;
        return std::pair{mainAudio,mechAudio};
      };
      const auto [main0,mech0]=runCluster(0.f);
      const auto [mainMax,mechMax]=runCluster(keyra::maximumMechanicsGain);
      double bodyPeak=0.,knobDiff=0.;
      bool ok=true;
      for(std::size_t i=0;i<mech0.size();++i){
        const float a=mech0[i],bVal=mechMax[i];
        ok=ok&&std::isfinite(a)&&std::abs(a)<0.99f;
        bodyPeak=std::max(bodyPeak,static_cast<double>(std::abs(a)));
        knobDiff=std::max(knobDiff,static_cast<double>(std::abs(a-bVal)));
      }
      worstClusterPeak=std::max(worstClusterPeak,bodyPeak);
      std::cout<<"Engine MechOut cluster body="<<static_cast<int>(body)<<" peak="<<bodyPeak<<" knobDiff="<<knobDiff<<'\n';
      check(ok&&knobDiff==0.&&bodyPeak>.20&&bodyPeak<.99,
            "Engine Mechanics Out is finite, unclipped, strong under cluster, and knob-independent");
    }
    check(worstClusterPeak>.30&&worstClusterPeak<.99,"worst-case 5-body Mechanics Out cluster utilizes headroom without clipping");

    // 2. Zero string bleed & latency alignment on Engine Mechanics Out.
    {
      keyra::Engine eng{48000};
      keyra::Parameters p;p.body=keyra::model::Body::concertGrand;p.mechanics=0.f;p.gain=1.f;
      eng.setSteadyStrikesForMeasurement(true);
      eng.setParameters(p);
      eng.setMechanicsOutputEnabled(true);
      std::array<float,64> l{},r{},ml{},mr{};
      float sustainBleedPeak=0.f,attackPeak=0.f;
      int firstMainOnset=-1,firstMechOnset=-1;
      eng.noteOn(48,.95f,1);
      for(int blk=0;blk<450;++blk){
        float* mechPtr[2]{ml.data(),mr.data()};
        eng.process(l.data(),r.data(),nullptr,mechPtr,nullptr,64);
        for(int s=0;s<64;++s){
          const int frame=blk*64+s;
          if(firstMainOnset<0&&std::max(std::abs(l[s]),std::abs(r[s]))>1e-3f)firstMainOnset=frame;
          if(firstMechOnset<0&&std::max(std::abs(ml[s]),std::abs(mr[s]))>1e-3f)firstMechOnset=frame;
          if(frame<4800)attackPeak=std::max(attackPeak,std::max(std::abs(ml[s]),std::abs(mr[s])));
          if(frame>=12000&&frame<24000)sustainBleedPeak=std::max(sustainBleedPeak,std::max(std::abs(ml[s]),std::abs(mr[s])));
        }
      }
      std::cout<<"Engine MechOut align: mainOnset="<<firstMainOnset<<" mechOnset="<<firstMechOnset
               <<" atkPeak="<<attackPeak<<" sustainBleed="<<sustainBleedPeak<<'\n';
      check(firstMainOnset>=0&&firstMechOnset>=0&&std::abs(firstMainOnset-firstMechOnset)<=96,
            "Engine Mechanics Out is latency-aligned with Piano main output");
      check(attackPeak>1e-2f&&sustainBleedPeak<0.05f,
            "Engine Mechanics Out contains zero held string sustain while Piano rings");
    }

    // 3. Resonator In broadband excitation & return to sleep, plus 64-sample CV-rate modulation smoothness.
    {
      keyra::Engine eng{48000};
      keyra::Parameters p=strings();p.sustain=1.f;p.room=.4f;
      eng.setSteadyStrikesForMeasurement(true);
      eng.setParameters(p);
      std::array<float,64> l{},r{},inL{},inR{};
      float resPeak=0.f;
      trap=true;
      for(int blk=0;blk<250;++blk){
        for(int s=0;s<64;++s){
          const float v=blk<15?0.25f*std::sin(2.f*3.14159265f*440.f*(blk*64+s)/48000.f):0.f;
          inL[static_cast<std::size_t>(s)]=v;inR[static_cast<std::size_t>(s)]=v;
        }
        const float* extPtr[2]{inL.data(),inR.data()};
        eng.process(l.data(),r.data(),nullptr,nullptr,extPtr,64);
        if(blk>=20)for(int s=0;s<64;++s)resPeak=std::max(resPeak,std::max(std::abs(l[s]),std::abs(r[s])));
      }
      // Release pedal and drain to sleep.
      p.sustain=0.f;eng.setParameters(p);
      std::array<float,64> zeroIn{};
      const float* zPtr[2]{zeroIn.data(),zeroIn.data()};
      int sleepBlk=0;
      for(;sleepBlk<15000&&!eng.silent();++sleepBlk)
        eng.process(l.data(),r.data(),nullptr,nullptr,zPtr,64);
      trap=false;
      std::cout<<"Engine Resonator In resPeak="<<resPeak<<" sleepBlocks="<<sleepBlk<<" silent="<<eng.silent()<<'\n';
      check(resPeak>1e-3f&&eng.silent(),
            "Engine Resonator In wakes, resonates sympathetically, and returns to sleep cleanly");

      // Continuous 64-sample sweeps of Mute, Sustain, Soft, Felt, Hammer, Lid while chord rings.
      keyra::Parameters pm;pm.gain=.7f;pm.mechanics=0.f;
      eng.setParameters(pm);eng.reset();
      eng.noteOn(48,.8f,1);eng.noteOn(60,.8f,1);eng.noteOn(64,.8f,1);eng.noteOn(67,.8f,1);
      float prevL=0.f,prevR=0.f,maxStep=0.f;
      bool sweepOk=true;
      trap=true;
      for(int blk=0;blk<300;++blk){
        const float t=blk/299.f;
        const float lfo=.5f*(1.f-std::cos(2.f*3.14159265f*t*3.f));
        pm.mute=.6f*lfo;
        pm.sustain=lfo;
        pm.soft=lfo;
        pm.felt=lfo;
        pm.hammer=2.f*lfo-1.f;
        pm.lid=1.f-.7f*lfo;
        eng.setParameters(pm);
        if(blk%20==0)eng.noteOn(72+(blk/20)%12,.7f,1);
        eng.process(l.data(),r.data(),64);
        for(int s=0;s<64;++s){
          sweepOk=sweepOk&&std::isfinite(l[s])&&std::isfinite(r[s])&&std::abs(l[s])<=1.f&&std::abs(r[s])<=1.f;
          maxStep=std::max({maxStep,std::abs(l[s]-prevL),std::abs(r[s]-prevR)});
          prevL=l[s];prevR=r[s];
        }
      }
      trap=false;
      std::cout<<"Engine 64-sample CV sweep maxStep="<<maxStep<<'\n';
      check(sweepOk&&maxStep<0.25f,
            "64-sample CV-rate modulation of mute/sustain/soft/felt/hammer/lid stays smooth and unclipped");
    }
  }
  std::cout<<"engine_failures="<<failures<<" live_allocations="<<allocations<<'\n';
  return failures?1:0;
}
