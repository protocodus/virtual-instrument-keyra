// The physical model's own contracts (PianoModel.h), below the engine: what
// a key is built as, the stiff strings' partials, the hammer's blow, the
// knocks under a note, the strings' decay, the dampers, the open strings and
// the bridge. The keys, pedals and controls as a front end meets them are in
// engine_tests.cpp.
#include "DSP/PianoModel.h"
#include "DSP/KeyVoicing.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <vector>

namespace {
using keyra::model::Body;using keyra::model::Controls;using keyra::model::Piano;
int failures=0;
void check(bool condition,const char* message){if(!condition){std::cerr<<"FAIL: "<<message<<'\n';++failures;}}
constexpr double pi=3.14159265358979323846,rate=48000;
struct Take {
  std::vector<float> left,right;
  std::size_t at(double seconds) const {return std::min(left.size(),static_cast<std::size_t>(std::lround(seconds*rate)));}
  // RMS level of both channels over a span, dB re 1 Pa.
  double db(double from,double to) const {
    double sum=0;const std::size_t a=at(from),b=at(to);
    for(std::size_t i=a;i<b;++i)sum+=static_cast<double>(left[i])*left[i]+static_cast<double>(right[i])*right[i];
    return 10*std::log10(sum/std::max<std::size_t>(1,2*(b-a))+1e-30);
  }
  // The level of one frequency in the left channel over a span (Hann window), dB.
  double tone(double hz,double from,double to) const {
    const std::size_t a=at(from),n=at(to)-a;double re=0,im=0;
    for(std::size_t i=0;i<n;++i){const double x=left[a+i]*(.5-.5*std::cos(2*pi*i/(n-1))),w=2*pi*hz*i/rate;
      re+=x*std::cos(w);im+=x*std::sin(w);}
    return 20*std::log10(4*std::hypot(re,im)/n+1e-15);
  }
  // The strongest frequency within `cents` of `hz`, to 0.05 cents. A 1.47 s
  // Hann window has ~1.77 cent main-lobe width at 2.6-3.2 kHz, so step=1 cent
  // avoids skipping narrow partials shifted ~1.2 cents by reactive bridge pull.
  double pitch(double hz,double from,double to,double cents=40) const {
    double best=hz,top=-400;
    for(double step:{1.,.2,.05}){const double centre=best,span=step==1.?cents:step*6;
      for(double c=-span;c<=span;c+=step){const double f=centre*std::pow(2.,c/1200),level=tone(f,from,to);
        if(level>top){top=level;best=f;}}}
    return best;
  }
  // The share of a span's power above `hz` (a first difference twice over
  // would do for a tone; a piano's spectrum needs a real high-pass:
  // fourth-order Butterworth, two state-variable sections), dB.
  double above(double hz,double from,double to) const {
    const double g=std::tan(pi*hz/rate);double high=0,all=0;
    const std::size_t a=at(from),b=at(to);
    for(const auto* channel:{&left,&right}){double state[2][2]{};
      // A late window inherits the filter's state from the whole note.
      for(std::size_t i=0;i<b;++i){double x=(*channel)[i];if(i>=a)all+=x*x;
        for(int stage=0;stage<2;++stage){const double r=stage?.765367:1.847759;double* s=state[stage];
          const double hp=(x-(r+g)*s[0]-s[1])/(1+r*g+g*g),bp=g*hp+s[0],lp=g*bp+s[1];
          s[0]=g*hp+bp;s[1]=g*bp+lp;x=hp;}
        if(i>=a)high+=x*x;}}
    return 10*std::log10((high+1e-30)/(all+1e-30));
  }
  bool finite() const {return std::all_of(left.begin(),left.end(),[](float x){return std::isfinite(x);})
                             &&std::all_of(right.begin(),right.end(),[](float x){return std::isfinite(x);});}
};
// One piano, designed once: prepare() builds every body.
struct Bench {
  Piano piano;Take take;
  Bench(){piano.prepare(rate);}
  void start(const Controls& controls){piano.setControls(controls);piano.reset();take=Take{};}
  void run(double seconds){
    std::array<float,256> l{},r{};int left=static_cast<int>(std::lround(seconds*rate));
    while(left>0){const int n=std::min(256,left);piano.process(l.data(),r.data(),n);
      take.left.insert(take.left.end(),l.begin(),l.begin()+n);take.right.insert(take.right.end(),r.begin(),r.begin()+n);left-=n;}
  }
  double now() const {return take.left.size()/rate;}
};
// The strings alone: no room, no open strings or duplex scales to answer.
Controls bare(){Controls c;c.roomHeard=false;c.room=0;c.sympathetic=0;c.duplex=0;return c;}
int keyOf(int midi){return midi-21;}

void checkDamperBrush(Bench& b){
  // Identical key-return velocity, hold time and seed on every take. Subtract
  // a matching string-only take to measure the action while the note rings.
  const auto releaseAction=[&](int key,float strike,float mechanics,bool fire){
    Controls c=bare();c.mechanics=mechanics;b.start(c);
    b.piano.holdDamper(key,true);
    b.piano.strike(key,strike);
    b.run(.12);b.take={};
    b.piano.holdDamper(key,false);
    if(fire)b.piano.triggerKeyUp(key,.1f,.12f,1.f,17);
    b.run(.10);
    return b.take;
  };
  const auto isolated=[&](int key,float strike,float mechanics){
    Take on=releaseAction(key,strike,mechanics,true);
    const Take off=releaseAction(key,strike,mechanics,false);
    for(std::size_t i=0;i<on.left.size();++i){
      on.left[i]-=off.left[i];on.right[i]-=off.right[i];
    }
    return on;
  };
  // The key return also excites a low rim thump. Measure the upper band
  // where the register-tuned felt brush contributes after the initial impact.
  const auto brushBand=[](const Take& t){return t.db(.02,.08)+t.above(1000,.02,.08);};
  const int c4=keyOf(60);
  const double quiet=brushBand(isolated(c4,.06f,1.f));
  const double ringing=brushBand(isolated(c4,1.f,1.f));
  std::cout<<"Damper release above 1 kHz on quiet/ringing string "<<quiet<<" / "<<ringing<<" dB\n";
  check(ringing>quiet+6.,"vibrating strings give a louder damper contact brush");
  const auto silent=isolated(c4,1.f,0.f);
  const auto zero=[](float sample){return sample==0.f;};
  check(std::all_of(silent.left.begin(),silent.left.end(),zero)&&std::all_of(silent.right.begin(),silent.right.end(),zero),
        "zero Mechanics gives exactly zero added release action");
  const int undamped=b.piano.firstUndampedKey();
  const double trebleQuiet=brushBand(isolated(undamped,.06f,1.f));
  const double trebleLoud=brushBand(isolated(undamped,1.f,1.f));
  check(std::abs(trebleLoud-trebleQuiet)<.05,"an undamped key has only the ordinary key return");
}

void checkPedalWooshChord(Bench& b){
  const auto lift=[&](bool chord,float mechanics,bool splitBlocks=false,float sympathetic=.5f){
    Controls c=bare();c.sympathetic=sympathetic;c.mechanics=0.f;b.start(c);
    // Wake every take above the woosh band so the silent control also renders the lift.
    b.piano.setPedal(.69f);b.piano.setPedal(.70f);
    if(chord)for(int midi:{48,52,55,60}){
      b.piano.holdDamper(keyOf(midi),true);
      b.piano.strike(keyOf(midi),1.f);
    }
    b.run(.08);b.take={};
    c.mechanics=mechanics;b.piano.setControls(c);
    if(chord)for(int midi:{48,52,55,60})b.piano.holdDamper(keyOf(midi),false);
    for(int step=1;step<=6;++step){
      b.piano.setPedal(.70f-.60f*step/6);
      if(splitBlocks){b.run(.003);b.run(.007);}else b.run(.010);
    }
    b.run(.04);
    return b.take;
  };
  const auto brushDb=[](Take on,const Take& off){
    for(std::size_t i=0;i<on.left.size();++i){
      on.left[i]-=off.left[i];on.right[i]-=off.right[i];
    }
    return on.db(0,.10)+on.above(1000,0,.10);
  };
  const Take silentOff=lift(false,0.f);
  const auto zero=[](float sample){return sample==0.f;};
  check(std::all_of(silentOff.left.begin(),silentOff.left.end(),zero)&&std::all_of(silentOff.right.begin(),silentOff.right.end(),zero),
        "pedal lift with zero Mechanics produces exactly zero samples on silent strings");
  const double silent=brushDb(lift(false,.5f),silentOff);
  const Take chordOff=lift(true,0.f),chordOn=lift(true,.5f);
  const double ringing=brushDb(chordOn,chordOff);
  std::cout<<"Pedal lift above 1 kHz on silent/ringing strings "<<silent<<" / "<<ringing<<" dB\n";
  check(silent>-100.&&ringing>silent+1.,"a ringing C-major chord increases pedal damper woosh above 1 kHz");
  const Take split=lift(true,.5f,true);
  check(chordOn.left==split.left&&chordOn.right==split.right,"chord pedal lift repeats across reset and host block sizes");
  const Take noSymp=lift(true,.5f,false,0.f),stringsOnly=lift(true,0.f,false,0.f);
  check(noSymp.left==stringsOnly.left&&noSymp.right==stringsOnly.right,"zero Sympathetic gives exactly zero added chord pedal woosh");
}
}

int main(){
  auto bench=std::make_unique<Bench>();auto& b=*bench;auto& piano=b.piano;
  checkDamperBrush(b);
  checkPedalWooshChord(b);
  {
    // A room glide crosses a board-history wrap and a cable is connected
    // during the tail. Only the host's choice of buffer sizes changes.
    const auto take=[&](bool irregular){
      constexpr int sizes[]{1,7,31,32,33,65};
      constexpr int boundaries[]{103,8007,8306,9000};
      std::array<std::vector<float>,2+2*keyra::model::micCount> channels;
      for(auto& channel:channels)channel.resize(boundaries[3]);
      Controls controls;
      b.start(controls);
      piano.holdDamper(keyOf(48),true);piano.strike(keyOf(48),.8f);
      piano.holdDamper(keyOf(78),true);piano.strike(keyOf(78),.7f);
      int pos=0,block=0;
      for(int phase=0;phase<4;++phase){
        if(phase==1||phase==2){
          controls.room=phase==1?.03f:.99f;controls.lid=phase==1?.4f:.8f;
          controls.mic[keyra::model::micDistant]=phase==1?.6f:.2f;
          piano.setControls(controls);
        }
        while(pos<boundaries[phase]){
          const int frames=std::min(irregular?sizes[block++%6]:64,boundaries[phase]-pos);
          float* stems[2*keyra::model::micCount]{};
          for(int ch=0;ch<2*keyra::model::micCount;++ch)
            if(phase==0||phase==3||ch%3==0)stems[ch]=channels[2+ch].data()+pos;
          piano.process(channels[0].data()+pos,channels[1].data()+pos,stems,frames);
          pos+=frames;
        }
      }
      return channels;
    };
    const auto regular=take(false);
    check(regular==take(true),"all microphone histories agree across host buffers during room automation and cable changes");
  }
  {
    // A dedicated recording uses its own pair's voicing before voices sum
    // and the room rings. A close-only correction formerly made the baby
    // grand's distant G4 over twenty dB louder than its neighbour.
    for(int body=0;body<keyra::model::bodyCount;++body){
      for(int mic=0;mic<keyra::model::micCount;++mic){
        Controls c;c.body=static_cast<Body>(body);
        std::fill_n(c.mic,keyra::model::micCount,0.f);c.mic[mic]=1;
        b.start(c);
        for(int midi:{66,67,71}){piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),.62f);}
        bool matches=true,audible=false;
        for(int block=0;block<144;++block){
          if(block==72)for(int midi:{66,67,71})piano.holdDamper(keyOf(midi),false);
          std::array<float,128> l{},r{},directL{},directR{};
          float* stems[2*keyra::model::micCount]{};
          stems[2*mic]=directL.data();stems[2*mic+1]=directR.data();
          piano.process(l.data(),r.data(),stems,128);
          matches=matches&&l==directL&&r==directR;
          audible=audible||std::any_of(l.begin(),l.end(),[](float x){return std::abs(x)>1.e-5f;});
        }
        check(audible&&matches,"each full-level microphone socket matches its solo through attack and release");
      }
    }
  }
  {
    // Select the deepest single-tube entry with a settled pickup-null attack-pull
    // correction in keyAttackPullRatios across bodies (Studio Grand A#7 key 85,
    // ratio ~0.168). Compare its first arrival and held note with the full
    // steady pull (including scaleTrimDb(key), which trims >=75 keys by -2 dB).
    using namespace keyra::model;
    int body=-1,key=-1;double bestRatio=1;
    for(const auto& entry:keyAttackPullRatios)
      if(entry.mic==micTube&&entry.ratio<bestRatio){body=entry.body;key=entry.key;bestRatio=entry.ratio;}
    check(key>=0,"a tube mic entry has a settled pickup-null correction");
    if(key>=0){
      Controls c;c.body=static_cast<Body>(body);c.mic[micClose]=0;c.mic[micTube]=1;
      c.sympathetic=c.duplex=0;
      const auto& products=keyHeard[body][key];
      const double tubePower=products[sizeof(products)/sizeof(products[0])-1];
      const auto play=[&](float pull,bool restrike=false){
        b.start(c);piano.pullKey(key,pull);piano.setPedal(.8f);piano.holdDamper(key,true);
        piano.strike(key,112/127.f);b.run(.19);
        if(restrike)piano.strike(key,1/127.f);
        b.run(.21);return b.take;
      };
      // Measure over the 15 ms attack-pull window: the 2D ribbed board gives
      // a milder upright-tube null (ratio ~0.39), so settled sustain starts
      // lifting 40 ms peaks past 0.5x while 0..15 ms still holds below 0.5x.
      const auto peak=[](const Take& take){
        double loud=0;
        for(std::size_t i=0;i<take.at(.015);++i)loud=std::max(loud,std::abs(double(take.left[i])));
        return loud;
      };
      const Take corrected=play(-1);
      const Take steady=play(static_cast<float>(std::sqrt(keyEven[body][key][micTube]/tubePower)*std::pow(10.,scaleTrimDb(key,body==static_cast<int>(Body::upright))/20)));
      check(peak(corrected)<.5*peak(steady),"the tube's first arrival avoids its settled pickup-null boost");
      check(std::abs(corrected.db(.06,.4)-steady.db(.06,.4))<1,"the tube keeps its measured held-note voicing");
      const Take repeated=play(-1,true);
      check(std::abs(corrected.db(.19,.195)-repeated.db(.19,.195))<2,
            "a very soft restrike leaves the older ringing stroke at its own level");
      piano.pullKey(key,-1);
    }
  }
  {
    // The calibration generator measures each new strike twice at unit pull.
    // Their signed difference must reconstruct intermediate first pulls,
    // whether or not the installed table already voices a key's first arrival.
    Controls c=bare();c.mic[keyra::model::micClose]=0;c.mic[keyra::model::micDistant]=1;
    for(int midi:{60,78}){
      const int key=keyOf(midi);
      const auto render=[&](float first){
        b.start(c);piano.pullKey(key,1,first);piano.holdDamper(key,true);
        piano.strike(key,.5f);b.run(.15);return b.take;
      };
      const Take settled=render(0),full=render(1),mixed=render(.4f);
      double difference=0,error=0;
      for(std::size_t i=0;i<mixed.left.size();++i){
        const double first=full.left[i]-settled.left[i];
        const double residual=mixed.left[i]-(settled.left[i]+.4*first);
        difference+=first*first;error+=residual*residual;
      }
      check(difference>1e-5&&error<difference*1e-5,
            "explicit first and settled transfers reconstruct the measured pressure independently of installed voicing");
      piano.pullKey(key,-1);
    }
  }
  {
    // What each piano's keys are built as.
    for(int body=0;body<keyra::model::bodyCount;++body){
      bool ordered=true,built=true;double maxBassCurvature=0;
      double prevStretch=0,prevStep=0;
      for(int key=0;key<keyra::model::keyCount;++key){const auto k=piano.report(static_cast<Body>(body),key);
        const bool massOk=k.hammerMass>.0015&&k.hammerMass<.012;
        built=built&&k.strings>=1&&k.strings<=3&&k.partials>=1&&k.length>.04&&k.length<2.8&&k.tension>200&&k.tension<2500
              &&k.inharmonicity>0&&k.inharmonicity<.05&&massOk;
        if(key){const auto under=piano.report(static_cast<Body>(body),key-1);
          ordered=ordered&&k.hertz>under.hertz&&k.length<=under.length&&k.strings>=under.strings&&k.hammerMass<=under.hammerMass;
          const double step=k.stretchCents-prevStretch;
          if(key>=2&&key<=35)maxBassCurvature=std::max(maxBassCurvature,std::abs(step-prevStep));
          prevStep=step;}
        prevStretch=k.stretchCents;
      }
      const auto a0=piano.report(static_cast<Body>(body),0),a4=piano.report(static_cast<Body>(body),48),c8=piano.report(static_cast<Body>(body),87);
      std::cout<<"body "<<body<<": A0 "<<a0.length<<" m, "<<a0.tension<<" N, B "<<a0.inharmonicity<<", "<<a0.partials<<" partials; A4 "
               <<a4.length<<" m, "<<a4.tension<<" N, B "<<a4.inharmonicity<<"; C8 "<<c8.length<<" m, B "<<c8.inharmonicity
               <<", stretch "<<a0.stretchCents<<" to "<<c8.stretchCents<<" cents (max bass curvature "<<maxBassCurvature<<" c)\n";
      check(built,"every key is a piano's: one to three strings of a piano's length and tension, a hammer of a piano's weight");
      check(ordered,"up the keyboard the strings shorten, the unisons grow and the hammers lighten");
      // Main (2.24.4) leaves unsmoothed break curvatures of 1.5 to 4.8 cents across
      // the five bodies; in-chain smoothing holds every bass key under 1.0 cent.
      check(maxBassCurvature<1.0,"the tuner smooths scale-break steps across the bass/tenor transitions");
      check(a0.strings==1&&a4.strings==3&&c8.strings==3,
            "the lowest key has one string and the middle and top three");
      check(c8.inharmonicity>10*a4.inharmonicity,"the short treble strings are the stiffest");
      check(std::abs(a4.stretchCents)<.01&&c8.stretchCents>5&&a0.stretchCents<-2,"the tuner's stretch flattens the bass and sharpens the treble from A4");
    }
    // A longer piano's bass strings are longer, and less inharmonic.
    const auto concert=piano.report(Body::concertGrand,3),baby=piano.report(Body::babyGrand,3),upright=piano.report(Body::upright,3);
    check(concert.length>baby.length&&concert.inharmonicity<baby.inharmonicity&&concert.length>upright.length,
          "the concert grand's bass strings are the longest and the least stiff");
  }
  {
    // A stiff string's partials: n f1 sqrt((1 + B n^2) / (1 + B)). Wound
    // strings stray on purpose (3.2 c on monochords, 1.5 c on wound pairs);
    // C2's are held within 3 c rms, A0's read wider than C2's, and plain
    // strings hold to the law. (Reading a plain string's partials here strays
    // 1.3 cents rms of itself.)
    double a0Rms=0,c2Rms=0;
    for(const int midi:{21,36,60,84}){
      Controls c=bare();c.detune=0;c.stretch=0;b.start(c);piano.strike(keyOf(midi),.6f);piano.holdDamper(keyOf(midi),true);b.run(1.5);
      const auto k=piano.report(Body::concertGrand,keyOf(midi));
      // The strike's own sound: in the treble the aftersound, which the
      // bridge does not move, takes over within half a second, a few cents
      // under it.
      const double to=midi<72?1.5:.4;
      const double f1=b.take.pitch(440*std::pow(2.,(midi-69)/12.),.03,to);
      double worst=0,square=0;int heard=0;
      for(int n=2;n<=std::min(12,k.partials);++n){
        const double expected=n*f1*std::sqrt((1+k.inharmonicity*n*n)/(1+k.inharmonicity));
        if(expected>.4*rate)break;
        const double f=b.take.pitch(expected,.03,to,25);
        // A partial the hammer's place on the string leaves out is not there to read.
        if(b.take.tone(f,.03,to)<b.take.tone(f1,.03,to)-55)continue;
        const double cents=1200*std::log2(f/expected);
        worst=std::max(worst,std::abs(cents));square+=cents*cents;++heard;
      }
      const double rms=std::sqrt(square/std::max(1,heard));
      std::cout<<"MIDI "<<midi<<": first partial "<<f1<<" Hz, B "<<k.inharmonicity<<", "<<heard<<" partials within "<<worst<<" cents of the stiff string's, "<<rms<<" rms\n";
      check(std::abs(1200*std::log2(f1/(440*std::pow(2.,(midi-69)/12.))))<1.5,"without stretch a key's first partial is equal-tempered");
      if(midi==21){a0Rms=rms;
        // 2.24.4 drew 1.5 cents on monochords too; 3.2 cents puts A0 clear above 2.0 c.
        check(heard>=3&&a0Rms>2.0&&a0Rms<6.0,"a monochord wound string strays wider than a bichord");}
      else if(midi<41){if(midi==36)c2Rms=rms;check(heard>=3&&rms<3,"a wound string's partials stray about a stiff string's");}
      else check(heard>=3&&worst<3,"the partials are a stiff string's");
    }
    check(a0Rms>c2Rms,"A0's monochord wound string strays wider than C2's wound pair");
  }
  {
    // The hammer: a harder blow is louder, and brighter, since the felt
    // stiffens as it is pressed.
    double level[5],bright[5];const float velocity[5]{.1f,.3f,.5f,.75f,1};
    Controls c=bare();
    for(int i=0;i<5;++i){b.start(c);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),velocity[i]);b.run(.5);
      level[i]=b.take.db(.01,.4);bright[i]=b.take.above(2000,.01,.4);}
    std::cout<<"C4 by velocity:";for(int i=0;i<5;++i)std::cout<<' '<<velocity[i]<<": "<<level[i]<<" dB, above 2 kHz "<<bright[i]<<" dB;";std::cout<<'\n';
    bool louder=true,brighter=true;for(int i=1;i<5;++i){louder=louder&&level[i]>level[i-1]+1;brighter=brighter&&bright[i]>bright[i-1]+.5;}
    check(louder,"a harder blow is louder");
    check(brighter&&bright[4]>bright[0]+12,"a harder blow is substantially brighter across the two-layer felt");
    {Controls uc=bare();uc.detune=.5f;
     b.start(uc);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.7f,0.f);b.run(.5);
     const double fullLvl=b.take.db(.01,.4),fullBr=b.take.above(2000,.01,.4);
     b.start(uc);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.7f,1.f);b.run(.5);
     const double softLvl=b.take.db(.01,.4),softBr=b.take.above(2000,.01,.4);
     check(b.take.finite()&&softLvl<fullLvl-1.5&&softBr<fullBr-1.5,"una corda on a detuned unison plays softer and darker");
     b.start(uc);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.8f,0.f);b.run(.04);
     piano.strike(keyOf(60),.6f,.5f);b.run(.2);
     check(b.take.finite()&&b.take.db(.04,.24)<fullLvl+12,"restriking a detuned multi-string unison stays bounded");}
    // The same blow on the same piano is the same sound.
    b.start(c);piano.strike(keyOf(60),.5f);b.run(.2);const Take once=b.take;
    b.start(c);piano.strike(keyOf(60),.5f);b.run(.2);
    check(once.left==b.take.left&&once.right==b.take.right,"a blow repeats exactly after a reset");
    // No blow at all plays nothing, and the limits of a blow are bounded.
    b.start(c);piano.strike(keyOf(60),0);piano.strike(-1,.8f);piano.strike(88,.8f);b.run(.1);
    check(b.take.db(0,.1)<-250,"no velocity, or a key off the keyboard, plays nothing");
    b.start(c);for(const float v:{2.f,-1.f,1e9f})piano.strike(keyOf(48),v);b.run(.2);
    check(b.take.finite()&&b.take.db(0,.2)<60,"a blow outside 0 to 1 is bounded");
    // A string struck again while it rings takes the new blow on top.
    b.start(c);piano.holdDamper(keyOf(48),true);
    for(int k=0;k<12;++k){piano.strike(keyOf(48),.9f);b.run(.08);}
    check(b.take.finite()&&b.take.db(.88,.96)<b.take.db(0,.08)+12,"a repeated key stays a piano's");
    // The hammer meets the string as it moves. What a second blow adds is the
    // take with it less the take without, against the same blow on strings at
    // rest, at eight moments across one period of the note. After a hard
    // blow a soft one lands on a string that comes at the felt or runs from
    // it faster than the hammer flies, and adds more or less by where it is
    // met; a hard blow after a soft one meets a string that hardly moves, and
    // adds what it adds at rest. (Solved from rest, as through 2.18.1, the
    // first read within 0.6 dB of the blow at rest at every moment.)
    for(const int midi:{33,60}){
      const int key=keyOf(midi);const double period=1/(440*std::pow(2.,(midi-69)/12.));
      const auto played=[&](float first,double wait,float second){
        b.start(c);piano.holdDamper(key,true);if(first>0)piano.strike(key,first);b.run(wait);
        if(second>0)piano.strike(key,second);b.run(.25);return b.take;};
      const auto added=[&](float first,float second,double& least,double& most){
        least=400;most=-400;
        for(int i=0;i<8;++i){const double wait=.3+i*period/8;
          Take two=played(first,wait,second);const Take one=played(first,wait,0),alone=played(0,wait,second);
          for(std::size_t n=0;n<two.left.size();++n){two.left[n]-=one.left[n];two.right[n]-=one.right[n];}
          const double level=two.db(wait,wait+.25)-alone.db(wait,wait+.25);
          least=std::min(least,level);most=std::max(most,level);}};
      double softLeast,softMost,hardLeast,hardMost;
      added(.9f,.3f,softLeast,softMost);added(.3f,.9f,hardLeast,hardMost);
      std::cout<<"MIDI "<<midi<<" struck again, against the blow at rest: soft after hard "<<softLeast<<" to "<<softMost
               <<" dB, hard after soft "<<hardLeast<<" to "<<hardMost<<" dB\n";
      check(softMost-softLeast>2&&softLeast>-12&&softMost<12,"a soft blow on a ringing string adds by where the string is met");
      check(hardLeast>-2.5&&hardMost<2.5,"a hard blow on a string that hardly moves is the blow at rest");
    }
  }
  {
    // The two knocks under a note. What a span holds under `hz`, dB re 1 Pa.
    const auto under=[&](double hz,double from,double to){
      return b.take.db(from,to)+10*std::log10(std::max(1e-30,1-std::pow(10.,b.take.above(hz,from,to)/10)));};
    Controls c=bare();
    // The thump: the action catches the hammer well after the blow, later
    // the softer it was. When what C7 holds under 120 Hz (four one-pole
    // low-passes, which the knock above 180 Hz does not pass) peaks, ms.
    const auto thump=[&](float velocity){b.start(c);piano.strike(keyOf(96),velocity);b.run(.1);
      const double pole=1-std::exp(-2*pi*120/rate);double state[4]{},most=0;std::size_t at=0;
      for(std::size_t i=0;i<b.take.left.size();++i){double x=b.take.left[i]+b.take.right[i];
        for(double& z:state){z+=pole*(x-z);x=z;}
        if(std::abs(x)>most){most=std::abs(x);at=i;}}
      return 1000.*static_cast<double>(at)/rate;};
    const double hard=thump(.9f),soft=thump(.25f);
    std::cout<<"under 120 Hz C7 peaks "<<hard<<" ms after a forte blow, "<<soft<<" ms after a piano one\n";
    check(hard>12,"the thump comes after the blow");
    check(soft>hard+3,"and later after a soft one");
    // The knock: a top key's blow leans on the capo bar and is heard at
    // once; a bass key's strings end on agraffes, and nothing is heard of it
    // before the strings' own sound has reached the bridge.
    b.start(c);piano.strike(keyOf(102),.6f);b.run(.1);
    const double knock=under(1500,0,.006)-b.take.db(.01,.1);
    b.start(c);piano.strike(keyOf(24),.6f);b.run(.2);
    const double before=b.take.db(0,.004)-b.take.db(.02,.2);
    std::cout<<"under 1.5 kHz in its first 6 ms F#7 holds "<<knock<<" dB re the note; C1's first 4 ms hold "<<before<<" dB re the note\n";
    check(knock>-12,"a top key's blow knocks");
    // No knock reaches C1 (knockArm is nil below capoFrom). What these 4 ms
    // hold is the string's stretch, which runs along the wire some ten times
    // as fast as its bend and pulls the bridge before the bend has reached
    // it: 28 dB under the note. Through 2.13.1, without the string's
    // longitudinal modes, they held the strings' own modes summed, 50 dB
    // under, and the limit was -48. The Salamander's bass has that much
    // before its notes: from A0 to D#1 its loudest layer passes 30 dB under
    // its peak 12 to 16 ms before it passes 12 under, this model 7 to 12 ms
    // before and 2.13.1's 3 to 6. A knock stands tens of dB higher (F#7's,
    // above, 2 dB under its note).
    check(before<-20,"no knock precedes a bass string");
    // No two catches are alike once a strike carries its chance, and the
    // same chance is the same catch.
    const auto caught=[&](std::uint32_t chance){b.start(c);piano.strike(keyOf(96),.6f,0,chance);b.run(.1);return b.take;};
    const Take one=caught(1),two=caught(2),oneAgain=caught(1);
    check(one.left==oneAgain.left,"a strike's chance repeats exactly");
    check(one.left!=two.left&&std::abs(one.db(0,.1)-two.db(0,.1))<1.5,"another chance is another catch of the same note");
    // Nor does the hammer land alike (2.23.0): middle C's third partial
    // stands 0.07 dB elsewhere against its second (0.0005 dB by the catch
    // alone, with the hammer's play at none).
    const auto landed=[&](std::uint32_t chance){b.start(c);piano.strike(keyOf(60),.6f,0,chance);b.run(.5);return b.take;};
    const Take first=landed(1),second=landed(2);
    const double c4=261.63;
    const auto balance=[&](const Take& t){return t.tone(3*c4,.05,.4)-t.tone(2*c4,.05,.4);};
    const double moved=std::abs(balance(first)-balance(second));
    check(moved>.01&&moved<1,"another chance is another landing of the same hammer");
    // The top strings, which the bridge holds hardest, only lose energy.
    for(const float soundboard:{0.f,1.f}){Controls d;d.soundboard=soundboard;b.start(d);piano.setPedal(1);
      for(int key=76;key<keyra::model::keyCount;++key)piano.strike(key,1);
      b.run(4);
      bool falling=true;for(double t=.5;t<3.5;t+=.5)falling=falling&&b.take.db(t+.5,t+1)<b.take.db(t,t+.5)+.5;
      check(b.take.finite()&&falling,"the top octave rings down at either end of Soundboard");}
  }
  {
    // Backcheck catch 1.5-5 kHz leakage regression (Concert Grand + Upright):
    // on a pp+soft-pedal F#4, the four-pole catch filter keeps ribbed-board
    // edge modes from injecting a bright click during the 15-45 ms catch window.
    const auto band1500_5000=[&](double from,double to){
      const auto abv=[&](double hz){return std::pow(10.,(b.take.db(from,to)+b.take.above(hz,from,to))/10.);};
      return 10*std::log10(std::max(1e-30,abv(1500)-abv(5000)));
    };
    for(const auto& [body,label]:{std::pair{Body::concertGrand,"Concert"},std::pair{Body::upright,"Upright"}}){
      Controls cfg=bare();cfg.body=body;cfg.mechanics=keyra::defaultMechanicsGain;
      b.start(cfg);piano.holdDamper(keyOf(66),true);piano.strike(keyOf(66),.35f,1.f);b.run(.2);
      const double catchBand=band1500_5000(.015,.045),bodyBand=band1500_5000(.060,.150);
      std::cout<<label<<" pp+soft F#4 1.5-5 kHz catch (15-45 ms) vs body (60-150 ms): "<<(catchBand-bodyBand)<<" dB\n";
      check(catchBand-bodyBand<=8.,"backcheck catch does not leak 1.5-5 kHz click on pp+soft F#4");
    }
  }
  {
    // High-note pp >10 kHz glare regression (Concert Grand C7, F#7): removing the
    // 26 us treble felt-memory floor eliminates the -12 dB/oct unloading corner
    // at pp while keeping ff noticeably brighter.
    for(const auto& [midi,ppMax,label]:{std::tuple{96,-52.,"C7"},std::tuple{102,-47.5,"F#7"}}){
      Controls cg=bare();cg.body=Body::concertGrand;cg.mechanics=keyra::defaultMechanicsGain;
      const auto hi10=[&](float vel){b.start(cg);piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),vel);b.run(.08);
        return b.take.above(10000,0,.08);};
      const double ppHi=hi10(.35f),ffHi=hi10(.95f);
      std::cout<<label<<" >10 kHz share (0-80 ms): pp="<<ppHi<<" dB, ff="<<ffHi<<" dB\n";
      check(ppHi<=ppMax,"pp treble strike avoids >10 kHz felt-memory glare");
      check(ffHi-ppHi>=4.,"treble >10 kHz brightness tracks strike velocity");
    }
  }
  {
    // Both grand and upright E7 keep a playable dynamic range: softest blows
    // stay above keybed thump (measured spans: Concert 26.3 dB / pp->p 10.7 dB;
    // Upright 23.8 dB / pp->p 9.2 dB; improves Helsinki Upright treble C6-C8
    // train partial_db 6.87->6.09 dB and level_db 4.41->3.82 dB).
    for(const Body body:{Body::concertGrand,Body::upright}){
      Controls c=bare();c.body=body;c.mechanics=keyra::defaultMechanicsGain;
      const auto level=[&](int velocity){b.start(c);piano.holdDamper(keyOf(100),true);piano.strike(keyOf(100),velocity/127.f);b.run(.5);
        return b.take.db(0,.5);};
      const double pp=level(24),p=level(48),ff=level(122);
      const bool isConcert=body==Body::concertGrand;
      const double maxSpan=isConcert?27.0:24.5,maxStep=isConcert?11.2:9.8;
      std::cout<<(isConcert?"Concert":"Upright")<<" E7 pp->ff span "<<(ff-pp)<<" dB, pp->p "<<(p-pp)<<" dB\n";
      check(ff-pp<=maxSpan,isConcert?"concert E7 pp..ff span stays within 27.0 dB":"upright E7 pp..ff span stays within 24.5 dB");
      check(p-pp<=maxStep,isConcert?"concert E7 has no jump from pp to p":"upright E7 has no jump from pp to p");
    }
  }
  {
    // Upright G5..A#5 keep falling in their aftersound.
    Controls c=bare();c.body=Body::upright;c.detune=.4f;c.age=.2f;
    for(int midi=79;midi<=82;++midi){
      b.start(c);piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),80/127.f);b.run(3.1);
      const double slope=(b.take.db(.5,1.0)-b.take.db(2.5,3.0))/2.0;
      std::cout<<"Upright MIDI "<<midi<<" late decay "<<slope<<" dB/s\n";
      check(slope>=3.0,"upright G5..A#5 aftersound falls at least 3 dB/s");
    }
  }
  {
    // Treble shimmer & two-stage Weinreich bell decay regression (Concert Grand):
    // F#7 transitions inside 0.20..0.55 s; with trebleSplit tightened from 1.0e-3 to 4.5e-4,
    // A6's first V/H beat notch shifts from ~0.15 s to ~0.48 s so its settled horizontal
    // aftersound begins after 0.65 s, while pure C7 (detune=0) loses energy monotonically.
    for(const auto& [midi,label]:{std::tuple{93,"A6"},std::tuple{102,"F#7"}}){
      Controls c=bare();c.body=Body::concertGrand;c.detune=.3f;
      const bool isA6=midi==93;
      b.start(c);piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),.75f);b.run(isA6?1.3:.6);
      const double earlySlope=(b.take.db(.03,.08)-b.take.db(.12,.17))/.09;
      const double lateSlope=isA6?(b.take.db(.65,.85)-b.take.db(1.05,1.25))/.40:(b.take.db(.20,.30)-b.take.db(.45,.55))/.25;
      std::cout<<label<<" Weinreich decay (detune=0.3): early="<<earlySlope<<" dB/s, late="<<lateSlope<<" dB/s\n";
      check(earlySlope>lateSlope+8.,"treble grand note exhibits two-stage Weinreich prompt-to-aftersound knee");
      if(isA6)check(b.take.db(.65,.85)<b.take.db(.03,.08)-18.,"A6 drops into settled Weinreich aftersound");
    }
    Controls pure=bare();pure.body=Body::concertGrand;pure.detune=0.f;
    b.start(pure);piano.holdDamper(keyOf(96),true);piano.strike(keyOf(96),.75f);b.run(.8);
    bool falling=true;
    for(int step=1;step<=5;++step){const double t=.1*step;falling=falling&&b.take.db(t+.1,t+.2)<b.take.db(t,t+.1)+.5;}
    check(falling,"pure C7 (detune=0) decays without energy gain");
  }
  {
    // The strings lose their energy and gain none: once the blow is over a
    // key's level only falls, a unison's faster at first (its strings move
    // the bridge together) than later (they have fallen out of step, and
    // the sideways motion the bridge hardly takes is what is left).
    Controls c=bare();b.start(c);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.7f);b.run(8);
    double early=(b.take.db(.1,.3)-b.take.db(.9,1.1))/.8,late=(b.take.db(4,4.5)-b.take.db(7,7.5))/3;
    std::cout<<"C4 falls "<<early<<" dB/s at first, "<<late<<" dB/s after four seconds\n";
    check(early>1.4*late&&late>.5,"a unison decays twice: fast, then slowly");
    // Higher partials die sooner, so the sound darkens as it rings.
    const double firstBand=b.take.above(2000,.05,.5),lateBand=b.take.above(2000,3,4);
    std::cout<<"C4's power share above 2 kHz, early and late: "<<firstBand<<" and "<<lateBand<<" dB\n";
    // The limit was 6 dB, which 2.28.0's felt met with an attack 9 dB over
    // the recordings from 4 to 8 kHz (-18.8 and -27.2 dB here). The
    // Salamander's middle C at this blow's layers, 11 and 12, darkens 4.1 and
    // 4.7 dB between these windows (-21.2 to -25.3 and -20.4 to -25.1 dB,
    // its room included), and 2.29.1 6.5 (-22.1 and -28.6).
    check(lateBand<firstBand-4,"the upper partials die first");
    // Strings out of tune with each other beat, and a microphone hears the
    // beat swell; tuned pure, what it hears only falls.
    c.detune=0;b.start(c);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.7f);b.run(8);
    bool falling=true;
    for(double t=.5;t<7;t+=.5){falling=falling&&b.take.db(t+.5,t+1)<b.take.db(t,t+.5)+.5;}
    check(falling,"a ringing key gains no energy");
    c.detune=.3f;
    // The bass rings longer than the treble.
    const auto fall=[&](int midi){b.start(c);piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),.7f);b.run(3);
      return (b.take.db(.2,.6)-b.take.db(2.4,2.8))/2.2;};
    const double low=fall(33),middle=fall(60),high=fall(96);
    std::cout<<"decay: A1 "<<low<<" dB/s, C4 "<<middle<<" dB/s, C7 "<<high<<" dB/s\n";
    check(low<middle&&middle<high,"the bass rings longer than the treble");
  }
  {
    // The damper: off while the key is held, and when it falls the strings
    // stop, the bass's heavier strings more slowly.
    const auto stop=[&](int midi){Controls c=bare();b.start(c);piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),.7f);b.run(.5);
      piano.holdDamper(keyOf(midi),false);b.run(.6);return b.take.db(.3,.5)-b.take.db(.9,1.1);};
    const double bass=stop(33),middle=stop(60);
    std::cout<<"the damper takes "<<bass<<" dB from A1 and "<<middle<<" dB from C4 in half a second\n";
    check(middle>40&&bass>20,"a fallen damper stops its strings");
    check(bass<middle,"the bass's strings take longer to stop");
    // Finite-width damper felt damps partials near a 0.115 L node (17th on C4)
    // about 2.6x faster than a point contact (0.216 -> 0.563): over 0.05 s of
    // damping (0.10..0.13 vs 0.15..0.18), 2.24.4 drops ~8.8 dB (~177 dB/s) while
    // finite-width felt drops > 16 dB.
    {Controls d=bare();d.detune=0;d.stretch=0;b.start(d);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.9f);b.run(.1);
     const auto k=piano.report(Body::concertGrand,keyOf(60));
     const double f17=17*k.hertz*std::sqrt((1+k.inharmonicity*17*17)/(1+k.inharmonicity));
     piano.holdDamper(keyOf(60),false);b.run(.12);
     const double before=b.take.tone(f17,.10,.13),after=b.take.tone(f17,.15,.18);
     std::cout<<"C4 17th partial damped drop over 50 ms: "<<before-after<<" dB\n";
     check(b.take.finite()&&before-after>16,"a finite-width damper stops partials near a 0.115 L node faster than a point");}
    // Above the last damper a key rings whether held or not.
    Controls c=bare();b.start(c);piano.strike(keyOf(100),.7f);b.run(.5);const Take let=b.take;
    b.start(c);piano.holdDamper(keyOf(100),true);piano.strike(keyOf(100),.7f);b.run(.5);
    check(let.left==b.take.left,"the top keys have no dampers");
    // The pedal lifts every damper.
    b.start(c);piano.setPedal(1);piano.strike(keyOf(60),.7f);b.run(.5);piano.holdDamper(keyOf(60),false);b.run(.5);
    // C4's own first fall is 17 dB a second, so 8.5 dB over this half second.
    check(b.take.db(.8,1)>b.take.db(.3,.5)-12,"the pedal holds the dampers off");
    piano.setPedal(0);b.run(.5);
    check(b.take.db(1.3,1.5)<b.take.db(.8,1)-40,"and lets them fall");
  }
  {
    // The open strings answer through the bridge: a key held down silently
    // rings at the partials it shares with a struck one, and only then.
    const auto answer=[&](bool held,float sympathetic){Controls c;c.room=0;c.duplex=0;c.sympathetic=sympathetic;b.start(c);
      if(held)piano.holdDamper(keyOf(48),true);
      piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.9f);b.run(.3);piano.holdDamper(keyOf(60),false);b.run(1.2);
      const double f=b.take.pitch(261.63,.7,1.5,30);return b.take.tone(f,.7,1.5);};
    const double alone=answer(false,.5f),with=answer(true,.5f),off=answer(true,0),more=answer(true,1);
    std::cout<<"after a staccato C4, its pitch rings on at "<<alone<<" dB; with C3 held "<<with<<" dB, Sympathetic 0 "<<off<<" dB, 1 "<<more<<" dB\n";
    check(with>alone+20,"a held key's strings answer a struck one");
    check(off<with-20&&more>with+3,"Sympathetic sets how strongly");
  }
  {
    // Pinblock mass roll-off prevents broadband frame impacts on rapid treble
    // octaves under full sustain from exciting unplayed non-chord neighbors.
    Controls c;c.body=Body::concertGrand;c.room=0;c.sympathetic=.5f;c.duplex=.5f;
    b.start(c);piano.setPedal(1.f);
    for(int midi:{46,53,62,74}){piano.strike(keyOf(midi),.55f);b.run(.08);}
    for(int n=0;n<8;++n){piano.strike(keyOf(n&1?94:82),.6f);b.run(.12);}
    const double from=.55,to=b.now();
    const double bb5=b.take.tone(b.take.pitch(932.33,from,to,20),from,to);
    const double d4=b.take.tone(b.take.pitch(293.66,from,to,15),from,to);
    const double f4=b.take.tone(b.take.pitch(349.23,from,to,15),from,to);
    const double bb4=b.take.tone(b.take.pitch(466.16,from,to,15),from,to);
    const double d5=b.take.tone(b.take.pitch(587.33,from,to,15),from,to);
    double maxNonChord=-200;
    for(const double f:{622.25,659.25,739.99,1108.73}){
      const double nonChord=b.take.tone(b.take.pitch(f,from,to,20),from,to);
      maxNonChord=std::max(maxNonChord,nonChord);
      check(nonChord<=bb5-28.,"unplayed chromatic neighbors stay >=28 dB below A#5 under rapid octave strikes");
    }
    std::cout<<"Etude Bb octaves: A#5="<<bb5<<" dB, D4="<<d4<<" F4="<<f4<<" A#4="<<bb4<<" D5="<<d5
             <<" maxNonChord="<<maxNonChord<<" (diff="<<(maxNonChord-bb5)<<" dB)\n";
    check(d4>bb5-12&&f4>bb5-12&&bb4>maxNonChord+6&&d5>maxNonChord+5,"harmonic Bb chord partials remain strong under sustain");
  }
  {
    // The speaking length is damped at the key. The duplex length lies
    // beyond the bridge, where lifting all the dampers cannot affect it.
    Controls c=bare();c.roomHeard=false;c.duplex=1;
    const auto bridgeWithPedal=[&](float pedal){
      b.start(c);piano.setPedal(pedal);piano.knockBridge(keyOf(84),.005f);b.run(.3);return b.take;};
    const auto pedalUp=bridgeWithPedal(0),pedalDown=bridgeWithPedal(1);
    check(pedalUp.left==pedalDown.left&&pedalUp.right==pedalDown.right,
          "a bridge-driven duplex rings with the speaking damper in either position");
    // A new impulse is velocity only on its first sample. Stop driving the
    // duplex before the next 32-sample wake check: it must keep ringing.
    const auto tailAfterOneSample=[&](float pedal){
      c.duplex=1;b.start(c);piano.setPedal(pedal);piano.knockBridge(keyOf(84),.005f);b.run(1./rate);
      c.duplex=0;piano.setControls(c);b.run(.08);return b.take;};
    const auto closedTail=tailAfterOneSample(0),openTail=tailAfterOneSample(1);
    check(closedTail.left==openTail.left&&closedTail.right==openTail.right,
          "turning Duplex off between samples lets the already moving lengths ring");
    c.duplex=1;
    const auto response=[&](int key,bool struck,bool knock,double wait,double tail){
      b.start(c);piano.holdDamper(key,true);if(struck)piano.strike(key,.15f);b.run(wait);
      if(knock)piano.knockBridge(key,.005f);
      b.run(tail);return b.take;};
    // Its own hammer leaves C6's rear duplex connected. An impulse added
    // after a soft strike must give the same response as on the silent key,
    // down to the microphone's small nonlinear cross term.
    const int c6=keyOf(84);
    const auto active=response(c6,true,true,.15,.3),ring=response(c6,true,false,.15,.3),
               passive=response(c6,false,true,.15,.3);
    double residual=0,total=0;
    for(std::size_t n=active.at(.15);n<active.left.size();++n){
      const double reference=passive.left[n],diff=(active.left[n]-ring.left[n])-reference;
      residual+=diff*diff;total+=reference*reference;}
    check(residual<1e-7*total,"a struck key's own duplex stays connected to its bridge");
    // A C4 already vibrating from its hammer receives a travel of the
    // bridge just as a C4 held down silently does. Subtract the first blow.
    c.duplex=0;c.sympathetic=1;
    const int key=keyOf(60);
    const auto received=[&](bool struck){
      auto hit=response(key,struck,true,.45,.8);const auto alone=response(key,struck,false,.45,.8);
      for(std::size_t n=0;n<hit.left.size();++n)hit.left[n]-=alone.left[n];
      return hit.tone(261.6,.9,1.2);};
    const double silentKey=received(false),struckKey=received(true);
    check(std::abs(struckKey-silentKey)<1,"a struck and held key receives other motion of its bridge");
    // Leave C4 ringing in opposite phases with opposite impulses. Turn off
    // further sympathetic drive before the hammer arrives. Subtract each
    // pre-existing ring: the new blow itself must change with the motion.
    const auto meeting=[&](float impulse,bool strike){
      c.sympathetic=1;b.start(c);piano.holdDamper(key,true);piano.knockBridge(key,impulse);b.run(.19);
      c.sympathetic=0;piano.setControls(c);if(strike)piano.strike(key,.25f);b.run(.06);return b.take;};
    auto plus=meeting(.005f,true),minus=meeting(-.005f,true);
    const auto plusRing=meeting(.005f,false),minusRing=meeting(-.005f,false);
    double difference=0,power=0;
    for(std::size_t n=plus.at(.19);n<plus.left.size();++n){
      const double a=plus.left[n]-plusRing.left[n],z=minus.left[n]-minusRing.left[n];
      difference+=(a-z)*(a-z);power+=.5*(a*a+z*z);}
    const double changed=10*std::log10((difference+1e-30)/(power+1e-30));
    std::cout<<"sympathetic C4: external drive held "<<silentKey<<" dB, struck "<<struckKey
             <<" dB; reversed motion changes the new blow by "<<changed<<" dB relative\n";
    check(changed>-85,"the hammer meets motion from the sympathetic strings");
  }
  {
    // The bridge and the board: a knock on the bridge is the soundboard's
    // own sound, with no string in it, and it dies in a moment.
    Controls c=bare();b.start(c);
    check(piano.silent(),"a piano at rest is silent");
    b.run(.05);check(b.take.db(0,.05)<-250,"and plays nothing");
    piano.knockBridge(keyOf(48),.01f);check(!piano.silent(),"a knock wakes it");
    b.run(1.5);
    std::cout<<"a 10 mN s knock on the bridge: "<<b.take.db(.05,.1)<<" dB, after a second "<<b.take.db(1.05,1.55)<<" dB\n";
    check(b.take.db(.05,.1)>-60&&b.take.db(1.05,1.55)<b.take.db(.05,.1)-50,"the soundboard answers a knock and falls still");
    // Livelier, it rings longer.
    const auto ring=[&](float soundboard){Controls d=bare();d.soundboard=soundboard;b.start(d);piano.knockBridge(keyOf(48),.01f);b.run(.5);
      return b.take.db(.2,.4)-b.take.db(0,.05);};
    check(ring(1)>ring(0)+6,"a livelier soundboard rings longer");
    // Let go, a key falls silent and the piano sleeps: exactly nothing.
    b.start(c);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.8f);b.run(.3);piano.holdDamper(keyOf(60),false);
    double asleep=-1;for(int k=0;k<120&&asleep<0;++k){b.run(.5);if(piano.silent())asleep=b.now();}
    std::cout<<"a staccato C4 leaves the piano asleep after "<<asleep<<" s\n";
    check(asleep>0,"the piano sleeps once a note has died");
    const double t=b.now();b.run(.1);
    bool nothing=true;for(std::size_t i=b.take.at(t);i<b.take.left.size();++i)nothing=nothing&&b.take.left[i]==0&&b.take.right[i]==0;
    check(nothing,"asleep, it writes exact silence");
  }
  {
    // Prominent 2D ribbed-wing FEM soundboard modes resolved by each microphone:
    // Concert reference kept from 3.0.0 (-38.14 dB under +/-1 dB Suzuki levelling,
    // within 2 dB tolerance); 4 updated boards re-baselined for their new mode spectra.
    struct ModeProbe {Body body;int key,mic;double hertz,referenceDb;};
    const ModeProbe probes[]{
      {Body::concertGrand,65,keyra::model::micClose,1469.48,-36.49},
      {Body::parlorGrand,65,keyra::model::micLive,1497.63,-43.48},
      {Body::babyGrand,45,keyra::model::micXY,1368.61,-34.46},
      {Body::upright,45,keyra::model::micDistant,1271.00,-42.86},
      {Body::studioGrand,25,keyra::model::micDistant,1942.33,-43.34}
    };
    for(const ModeProbe& probe:probes){
      Controls c=bare();c.roomHeard=false;c.body=probe.body;c.soundboard=1;
      std::fill_n(c.mic,keyra::model::micCount,0.f);c.mic[probe.mic]=1;
      b.start(c);piano.knockBridge(probe.key,.005f);b.run(.05);
      const double level=b.take.tone(probe.hertz,.008,.048);
      std::cout<<"bridge mode "<<probe.hertz<<" Hz: "<<level<<" dB, reference "<<probe.referenceDb<<" dB\n";
      check(std::abs(level-probe.referenceDb)<2,"the microphone resolves the board's radiating mode");
      // The 2nd 4th-order HPF on the HF FDN input isolates sub-crossover modes.
      if(probe.body==Body::studioGrand)
        check(std::abs(level-probe.referenceDb)<1,"isolated HF FDN crossover restores Studio Grand FEM probe within 1 dB");
    }
  }
  {
    // Reset can arrive in the same host block as a wheel returning to centre.
    // Compare the ensuing open-string response with an unplayed piano.
    b.start(Controls{});
    piano.setBend(5);piano.strike(keyOf(61),.8f);b.run(.01);
    piano.setBend(0);piano.reset();
    const auto openStrings=[](Piano& p){
      constexpr int frames=4096;
      std::array<float,2*frames> pressure{};
      p.setPedal(1);p.knockBridge(keyOf(61),.004f);
      p.process(pressure.data(),pressure.data()+frames,frames);
      return pressure;
    };
    Piano fresh;
    check(openStrings(piano)==openStrings(fresh),"reset centres the sympathetic strings before their next note");
    const auto restrike=[](Piano& p){
      constexpr int frames=2048;
      std::array<float,2*frames> pressure{};
      p.holdDamper(keyOf(61),true);p.strike(keyOf(61),.8f);
      p.process(pressure.data(),pressure.data()+frames,frames);
      return pressure;
    };
    check(restrike(piano)==restrike(fresh),"a restruck key uses the centred scale after reset");
  }
  {
    // Every key at once, again and again: more than the voices there are.
    Controls c;b.start(c);piano.setPedal(1);
    for(int round=0;round<3;++round){for(int key=0;key<keyra::model::keyCount;++key)piano.strike(key,1);b.run(.1);}
    check(b.take.finite()&&b.take.db(0,.3)<60,"every key at once stays bounded");
    // The bend and the tuning move what sounds.
    b.start(bare());piano.holdDamper(keyOf(69),true);piano.strike(keyOf(69),.6f);b.run(.6);piano.setBend(1);b.run(1);
    check(std::abs(1200*std::log2(b.take.pitch(440*std::pow(2.,1/12.),.9,1.6)/440)-100)<3,"the bend moves sounding strings");
    // And how strongly the open strings and the duplex scales answer, which
    // the plug-in's reach test cannot hear under its chord: turned up half a
    // second into a note, they answer what is left of it (the difference
    // from the note left alone: -15.89 dB of C3 and -25.48 dB of C6 in 2.26.0,
    // rising to -10.94 dB on C3 with open-string partials 11..28 in 2.27.0).
    const auto answering=[&](int midi,bool duplex,float later){Controls c=bare();b.start(c);piano.setPedal(1);piano.strike(keyOf(midi),.9f);b.run(.5);
      (duplex?c.duplex:c.sympathetic)=later;piano.setControls(c);b.run(1);return b.take;};
    const auto apart=[&](const Take& plain,const Take& other){double sum=0,all=0;
      for(std::size_t i=plain.at(.6);i<plain.left.size();++i){const double d=other.left[i]-plain.left[i];sum+=d*d;all+=static_cast<double>(plain.left[i])*plain.left[i];}
      return 10*std::log10((sum+1e-30)/(all+1e-30));};
    const Take plain=answering(48,false,0),open=answering(48,false,1),high=answering(84,true,0),sheen=answering(84,true,1);
    std::cout<<"turned up at 0.5 s: the open strings "<<apart(plain,open)<<" dB of C3, the duplex scales "<<apart(high,sheen)<<" dB of C6\n";
    check(apart(plain,open)>-21,"Sympathetic reaches a sounding note");
    check(apart(high,sheen)>-27&&apart(high,sheen)<-15,"Duplex reaches a sounding note with bounded shimmer");
    // Room turned while a chord rings glides there without a click: the
    // high band (a second difference) in the 3 ms after the move stays under
    // its peak in the half second of playing before. 2.18.0 set each wall's
    // reflection at once: through the distant pair 21.4 dB over for 1 to 0
    // and 3.8 dB over for 0.6 to 0.65, where 2.18.1 is 0.9 and 10.3 dB under.
    const auto click=[&](float from,float to){Controls c;for(auto& m:c.mic)m=0;c.mic[keyra::model::micDistant]=1;c.room=from;
      b.start(c);piano.setPedal(1);for(const int midi:{48,52,55,72})piano.strike(keyOf(midi),.8f);b.run(1);
      c.room=to;piano.setControls(c);b.run(.1);
      const auto high=[&](double from,double to){double peak=0;
        for(std::size_t i=std::max<std::size_t>(2,b.take.at(from));i<b.take.at(to);++i)
          peak=std::max(peak,std::abs(static_cast<double>(b.take.left[i])-2.*b.take.left[i-1]+b.take.left[i-2]));return peak;};
      return 20*std::log10(high(1,1.003)/high(.5,1));};
    for(const auto& move:{std::pair<float,float>{.3f,.9f},{.6f,.65f},{1,0}}){const double over=click(move.first,move.second);
      std::cout<<"Room "<<move.first<<" to "<<move.second<<" on the distant pair: "<<over<<" dB of high band over the playing's\n";
      check(over<2,"Room glides without a click");}
    // Another sample rate is the same piano.
    piano.prepare(96000);
    Controls d=bare();piano.setControls(d);piano.reset();piano.holdDamper(keyOf(69),true);piano.strike(keyOf(69),.6f);
    std::vector<float> l(96000),r(96000);piano.process(l.data(),r.data(),96000);
    double re=0,im=0;for(int i=0;i<96000;++i){const double w=2*pi*440.*i/96000;re+=l[i]*std::cos(w);im+=l[i]*std::sin(w);}
    piano.prepare(rate);piano.setControls(d);piano.reset();piano.holdDamper(keyOf(69),true);piano.strike(keyOf(69),.6f);
    std::vector<float> l48(48000),r48(48000);piano.process(l48.data(),r48.data(),48000);
    double re48=0,im48=0;for(int i=0;i<48000;++i){const double w=2*pi*440.*i/48000;re48+=l48[i]*std::cos(w);im48+=l48[i]*std::sin(w);}
    const double difference=20*std::log10(std::hypot(re,im)/96000/(std::hypot(re48,im48)/48000));
    std::cout<<"A4's first partial at 96 kHz against 48 kHz: "<<difference<<" dB\n";
    check(std::abs(difference)<1,"the sample rate does not change the piano");
    // Early-reflection wall shelf:
    // 1. With the room ON, a note let go reaches silence and writes exact zeros
    //    (exercising earlyShelfIn/State flush and clearRadiation).
    {Controls wet;for(auto& m:wet.mic)m=0;wet.mic[keyra::model::micDistant]=1;wet.room=.6f;
     b.start(wet);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.7f);b.run(.2);piano.holdDamper(keyOf(60),false);
     double asleep=-1;for(int k=0;k<120&&asleep<0;++k){b.run(.5);if(piano.silent())asleep=b.now();}
     check(asleep>0,"with the room on, the piano sleeps once a note has died");
     const double t=b.now();b.run(.1);
     bool nothing=true;for(std::size_t i=b.take.at(t);i<b.take.left.size();++i)nothing=nothing&&b.take.left[i]==0&&b.take.right[i]==0;
     check(nothing,"with the room on, asleep writes exact silence");}
    // 2. In the pure early-reflection window (8..22 ms, before the FDN's
    //    shortest 23.3 ms line arrives at Room 0.6), the wall shelf reduces
    //    Distant's >6 kHz share relative to the direct knock's arrival window
    //    (0..7 ms).
    {Controls dc;dc.soundboard=dc.sympathetic=dc.duplex=0;dc.room=.6f;
     for(auto& m:dc.mic)m=0;dc.mic[keyra::model::micDistant]=1;
     dc.roomHeard=false;b.start(dc);piano.knockBridge(keyOf(84),.005f);b.run(.05);const Take dry=b.take;
     dc.roomHeard=true;b.start(dc);piano.knockBridge(keyOf(84),.005f);b.run(.05);Take early=b.take;
     for(std::size_t i=0;i<early.left.size();++i){early.left[i]-=dry.left[i];early.right[i]-=dry.right[i];}
     const double shelfDelta=early.above(6000,.008,.022)-dry.above(6000,.000,.007);
     std::cout<<"Distant early-reflection >6 kHz share vs direct knock: "<<shelfDelta<<" dB\n";
     check(shelfDelta<-1.0,"the early-reflection wall shelf rolls off high frequencies");}
    // 3. Finite-output smoke test of the !mixHeard reset path when cycling
    //    Distant 1 -> 0 -> 1 while Close keeps the piano awake (the level slew
    //    ramps from zero after reset), plus 48 kHz vs 96 kHz consistency.
    {Controls c;c.mic[keyra::model::micClose]=1;c.mic[keyra::model::micDistant]=1;c.room=.6f;
     b.start(c);piano.holdDamper(keyOf(48),true);piano.strike(keyOf(48),.5f);b.run(.15);
     c.mic[keyra::model::micDistant]=0;piano.setControls(c);b.run(.08);
     c.mic[keyra::model::micDistant]=1;piano.setControls(c);b.run(.15);
     check(b.take.finite(),"cycling Distant 1->0->1 passes the !mixHeard reset finite-output smoke test");
     auto distantAt=[&](double sr){
       piano.prepare(sr);Controls dc;for(auto& m:dc.mic)m=0;dc.mic[keyra::model::micDistant]=1;dc.room=.6f;
       dc.sympathetic=dc.duplex=0;piano.setControls(dc);piano.reset();piano.holdDamper(keyOf(84),true);piano.strike(keyOf(84),.7f);
       const int frames=static_cast<int>(sr*.3);
       std::vector<float> dl(frames),dr(frames);piano.process(dl.data(),dr.data(),frames);
       double sum=0;for(float x:dl)sum+=static_cast<double>(x)*x;for(float x:dr)sum+=static_cast<double>(x)*x;
       return 10*std::log10(sum/(2.*frames)+1e-30);};
     const double d96=distantAt(96000),d48=distantAt(48000);
     piano.prepare(rate);
     check(std::abs(d96-d48)<1,"distant room stays consistent across sample rates");}
    // Above-modes HF soundboard decay (B1), broadband capo knock (B2), and
    // Hetenyi spatial frame kernel (3.1):
    {Controls c=bare();c.room=0;
     c.soundboard=0;b.start(c);piano.knockBridge(keyOf(60),.01f);b.run(.04);const double lo=b.take.db(.008,.028)+b.take.above(4500,.008,.028);
     c.soundboard=1;b.start(c);piano.knockBridge(keyOf(60),.01f);b.run(.04);const double hi=b.take.db(.008,.028)+b.take.above(4500,.008,.028);
     std::cout<<"HF soundboard knock >4.5 kHz (8..28 ms, Soundboard 1 vs 0): "<<hi-lo<<" dB (1="<<hi<<", 0="<<lo<<")\n";
     // Floor -34.5 dB reflects +/-1 dB levelled >crossover hiAnchor; physical ~35 ms T60 (no 0.98 clamp) yields ~16 dB contrast over 8..28 ms.
     check(hi>-34.5&&lo>-60.0&&hi-lo>14.0,"above-modes HF soundboard decay sustains >4.5 kHz energy by Soundboard loss");
     c.soundboard=.5f;
     b.start(c);piano.knockBridge(keyOf(60),.01f);b.run(.07);
     const double fdnEarly=b.take.db(.006,.016)+b.take.above(4000,.006,.016);
     const double fdnLate=b.take.db(.046,.056)+b.take.above(4000,.046,.056);
     const double fdnDrop40ms=fdnEarly-fdnLate;
     std::cout<<"HF soundboard knock >4 kHz 40 ms drop (Soundboard=0.5, 6..16 vs 46..56 ms): "<<fdnDrop40ms<<" dB\n";
     check(fdnDrop40ms>=55.0,"HF soundboard FDN >4 kHz T60 stays <= ~40 ms at default Soundboard");
     // Unified snapped bridge weights for i >= 68 keep A6 H2-H1 dark on both Close and Hall.
     {const auto stereoH2MinusH1=[&](const Controls& mc){
       b.start(mc);piano.holdDamper(keyOf(93),true);piano.strike(keyOf(93),95/127.f);b.run(.36);
       const auto rep=piano.report(Body::concertGrand,keyOf(93));
       const double f1=b.take.pitch(rep.hertz*std::pow(2.,rep.stretchCents/1200.),.05,.35,30);
       const double f2=b.take.pitch(2*f1*std::sqrt((1.+4*rep.inharmonicity)/(1.+rep.inharmonicity)),.05,.35,40);
       const auto stereoTone=[&](double hz){
         const std::size_t a=b.take.at(.05),n=b.take.at(.35)-a;
         double reL=0,imL=0,reR=0,imR=0;
         for(std::size_t i=0;i<n;++i){
           const double win=.5-.5*std::cos(2*pi*i/(n-1)),w=2*pi*hz*i/rate,cw=std::cos(w),sw=std::sin(w);
           reL+=b.take.left[a+i]*win*cw;imL+=b.take.left[a+i]*win*sw;
           reR+=b.take.right[a+i]*win*cw;imR+=b.take.right[a+i]*win*sw;
         }
         return 10*std::log10((reL*reL+imL*imL+reR*reR+imR*imR)*8./(n*n)+1e-30);
       };
       return stereoTone(f2)-stereoTone(f1);
     };
     Controls mcClose=bare();mcClose.room=.6f;
     Controls mcHall=bare();mcHall.room=.6f;
     static_assert(keyra::model::micCount==5,"hallMics matches micCount");
     const float hallMics[5]{.65f,.60f,.45f,.30f,.20f};
     std::copy(hallMics,hallMics+5,mcHall.mic);
     const double h2h1Close=stereoH2MinusH1(mcClose),h2h1Hall=stereoH2MinusH1(mcHall);
     std::cout<<"A6 vel 95 H2-H1: Close="<<h2h1Close<<" dB, Hall="<<h2h1Hall<<" dB\n";
     check(h2h1Close<=-19.0&&h2h1Hall<=-18.0,"unified i>=68 bridge weights keep A6 H2-H1 dark on Close and Hall");
     // Held-treble passive energy-decay contract with snapped bridge weights (i >= 68, pedal=1, duplex=1, soundboard=1).
     {Controls cp=bare();cp.soundboard=1;cp.sympathetic=1;cp.duplex=1;
      for(int midi:{90,93,96}){
        b.start(cp);piano.setPedal(1);piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),.9f);b.run(3.6);
        const double eMid=b.take.db(.2,.5),eLate1=b.take.db(1.0,1.5),eLate3=b.take.db(3.0,3.5);
        check(b.take.finite()&&eLate1<eMid&&eLate3<eLate1-10.0,"held treble with snapped bridge weights and full duplex/pedal decays passively");
      }}
     // High sample rates (352.8/384 kHz) clamp cleanly without duplicate or even HF FDN primes.
     for(double sr:{352800.,384000.}){
       piano.prepare(sr);
       Controls cHi=bare();cHi.soundboard=1;piano.setControls(cHi);piano.reset();
       piano.knockBridge(keyOf(60),.01f);
       const int frames=static_cast<int>(.04*192000);
       std::vector<float> hl(frames),hr(frames);
       piano.process(hl.data(),hr.data(),frames);
       const bool ok=std::all_of(hl.begin(),hl.end(),[](float x){return std::isfinite(x);})
                     &&std::all_of(hr.begin(),hr.end(),[](float x){return std::isfinite(x);});
       check(ok,"high-SR prepare and HF FDN bridge knock stay finite");
     }
     piano.prepare(rate);}
     c.soundboard=1;
     b.start(c);piano.knockBridge(keyOf(77),.01f);b.run(.04);const double evenHf=b.take.db(.008,.028)+b.take.above(4500,.008,.028);
     b.start(c);piano.knockBridge(keyOf(65),.01f);b.run(.04);const double oddHf=b.take.db(.008,.028)+b.take.above(4500,.008,.028);
     std::cout<<"HF soundboard bridge-point evenness >4.5 kHz (F5 vs F4, 8..28 ms): "<<evenHf-oddHf<<" dB (F5="<<evenHf<<", F4="<<oddHf<<")\n";
     check(std::abs(evenHf-oddHf)<0.5,"uniform HF FDN bridge feed removes the ~3 dB odd/even bridge-point swing");}
    {Controls c=bare();c.room=0;
     b.start(c);piano.pullKey(keyOf(96),0);piano.strike(keyOf(96),.9f);b.run(.03);
     piano.pullKey(keyOf(96),-1);
     const double capoHf=b.take.db(0,.020)+b.take.above(4500,0,.020);
     std::cout<<"Capo knock >4.5 kHz (0..20 ms, C7 silenced strings): "<<capoHf<<" dB\n";
     check(capoHf>-38.0,"top-key capo knock excites the broadband >4.5 kHz path");}
    {Controls c=bare();c.room=0;c.sympathetic=1;
     b.start(c);piano.setPedal(.85f);piano.strike(keyOf(84),.95f);b.run(.4);
     const double bassLo=b.take.tone(27.5,.05,.35);
     std::cout<<"C6 pedalled A0 sympathetic frame ring: "<<bassLo<<" dB\n";
     check(bassLo<-90.0,"spatial frame kernel limits far-bass A0 frame bleed under C6");}
    // Reclaimed bank slots 10-11 as speaking partials 11-12 on non-duplex keys:
    {const int a1=keyOf(33);
     const auto rep=piano.report(Body::concertGrand,a1);
     const double f11=rep.hertz*std::pow(2.,rep.stretchCents/1200.)*11*std::sqrt(1.+rep.inharmonicity*121);
     Controls c=bare();c.room=0;c.sympathetic=1;
     b.start(c);piano.holdDamper(a1,true);piano.knockBridge(a1,.2f);b.run(.6);
     const double p11=b.take.pitch(f11,.15,.55,30),ring11=b.take.tone(p11,.15,.55);
     std::cout<<"A1 11th partial ("<<p11<<" Hz) sympathetic ring: "<<ring11<<" dB\n";
     check(ring11>-85.0,"non-duplex key reclaims bank slots 10-11 for sympathetic 11th partial");
     b.start(c);piano.holdDamper(a1,true);piano.knockBridge(a1,.2f);b.run(.05);
     piano.setBend(2);b.run(.55);
     const double bentTarget=p11*std::pow(2.,2./12.);
     const double bentF=b.take.pitch(bentTarget,.15,.55,30);
     const double unbent11=b.take.tone(p11,.15,.55);
     const double bent11=b.take.tone(bentF,.15,.55);
     piano.setBend(0);
     std::cout<<"A1 11th partial pitch-bend (+2 st -> "<<bentF<<" Hz): bent="<<bent11<<" dB, unbent="<<unbent11<<" dB\n";
     check(b.take.finite()&&bent11>-85.0&&bent11>unbent11+15.0,"pitch bend shifts reclaimed slot 10 along speaking ratio");}
    // Upper sympathetic bank extension (partials 13..28, slots 12..27) for
    // non-duplex keys whose 12th design partial lies below board crossover:
    for(const Body body:{Body::concertGrand,Body::upright}){
     const char* label=body==Body::concertGrand?"Concert":"Upright";
     const int c1=keyOf(24),c5=keyOf(72);
     const auto rep=piano.report(body,c1);
     const double f16=rep.hertz*std::pow(2.,rep.stretchCents/1200.)*16*std::sqrt(1.+rep.inharmonicity*256);
     const auto play=[&](bool holdC1){
       Controls c=bare();c.body=body;c.room=0;c.sympathetic=1;
       b.start(c);if(holdC1)piano.holdDamper(c1,true);
       piano.holdDamper(c5,true);piano.strike(c5,.9f);b.run(.2);
       piano.holdDamper(c5,false);b.run(.9);
       const double p16=b.take.pitch(f16,.4,1.0,40);
       return std::pair<double,double>{p16,b.take.tone(p16,.4,1.0)};
     };
     const auto alone=play(false),withC1=play(true);
     std::cout<<label<<" C1 16th partial under staccato C5 ("<<withC1.first<<" Hz): held="<<withC1.second<<" dB, alone="<<alone.second<<" dB\n";
     // Without partials 13..28 (Iter 3), held-alone is +0.00 dB on Concert & Upright;
     // C5 drives C1's 16th partial via bridge motion and the frame push to
     // +17.76 dB (Concert) / +27.86 dB (Upright), so +12 dB sits safely above zero ring.
     check(withC1.second>alone.second+12.0,"upper sympathetic bank rings C1 16th partial under C5");
     Controls c=bare();c.body=body;c.room=0;c.sympathetic=1;
     b.start(c);piano.holdDamper(c1,true);piano.knockBridge(c1,.2f);b.run(.6);
     const double p16=withC1.first,ring16=b.take.tone(b.take.pitch(p16,.15,.55,30),.15,.55);
     std::cout<<label<<" C1 16th partial bridge-knock ring: "<<ring16<<" dB\n";
     // Direct C1 bridge knock rings at -92.30 dB (Concert) / -120.61 dB (Upright) on Iter 3 vs
     // -59.50 dB (Concert) / -47.29 dB (Upright) with upper bank active; -70 dB splits that >22 dB gap.
     check(ring16>-70.0,"upper sympathetic bank rings C1 16th partial strongly on bridge knock");
     b.start(c);piano.holdDamper(c1,true);piano.knockBridge(c1,.2f);b.run(.05);
     piano.setBend(2);b.run(.55);
     const double bentTarget=p16*std::pow(2.,2./12.);
     const double bentF=b.take.pitch(bentTarget,.15,.55,30);
     const double unbent16=b.take.tone(p16,.15,.55),bent16=b.take.tone(bentF,.15,.55);
     piano.setBend(0);
     std::cout<<label<<" C1 16th partial pitch-bend (+2 st -> "<<bentF<<" Hz): bent="<<bent16<<" dB, unbent="<<unbent16<<" dB\n";
     check(b.take.finite()&&bent16>-85.0&&bent16>unbent16+15.0,"pitch bend shifts upper bank partial 16 along speaking ratio");}
  }
  {
    // Milestone 2 contracts:
    // 1. Concert & Studio upper-treble notes (A7, C8) decay naturally without a
    //    stuck horizontal/apart treble shelf (< 12 dB/s).
    for(const Body body:{Body::concertGrand,Body::studioGrand}){
      for(int midi:{105,108}){
        Controls c=bare();c.body=body;c.roomHeard=false;b.start(c);
        piano.strike(keyOf(midi),.8f);b.run(1.3);
        const double rateDbPerS=(b.take.db(.2,.5)-b.take.db(.9,1.2))/.7;
        std::cout<<(body==Body::concertGrand?"Concert":"Studio")<<" MIDI "<<midi<<" treble decay rate: "<<rateDbPerS<<" dB/s\n";
        check(b.take.finite()&&rateDbPerS>14.0,"upper-treble note decays cleanly without a stuck horizontal tail");
      }
    }
    // 2. 8-line HF FDN keeps L/R decorrelated above 4 kHz during a bridge knock.
    {Controls c=bare();c.roomHeard=false;c.soundboard=1;b.start(c);
     piano.knockBridge(keyOf(60),.01f);b.run(.045);
     const std::size_t a=b.take.at(.008),end=b.take.at(.040);
     double ll=0,rr=0,lr=0;
     for(std::size_t i=a;i<end;++i){
       const double l=b.take.left[i]-b.take.left[i-1],r=b.take.right[i]-b.take.right[i-1];
       ll+=l*l;rr+=r*r;lr+=l*r;}
     const double corr=std::abs(lr)/std::max(1e-30,std::sqrt(ll*rr));
     std::cout<<"8-line HF FDN L/R high-band correlation (8..40 ms): "<<corr<<'\n';
     check(b.take.finite()&&corr<0.55,"8-line HF FDN keeps L/R decorrelated above crossover");}
    // 3. Plain-string horizontal aftersound (plainKh = 32) extends above partial 16 (A2 partial 18 on Concert).
    {Controls c=bare();c.detune=0;c.stretch=0;b.start(c);
     const auto rep=piano.report(Body::concertGrand,keyOf(45));
     const double f18=18*rep.hertz*std::sqrt((1.+rep.inharmonicity*324.)/(1.+rep.inharmonicity));
     piano.holdDamper(keyOf(45),true);piano.strike(keyOf(45),.9f);b.run(3.5);
     const double earlyRate=(b.take.tone(f18,.15,.45)-b.take.tone(f18,.55,.85))/.4;
     const double lateRate=(b.take.tone(f18,2.2,2.6)-b.take.tone(f18,2.9,3.3))/.7;
     std::cout<<"A2 18th partial ("<<f18<<" Hz, detune=0) decay early="<<earlyRate<<" dB/s, late="<<lateRate<<" dB/s\n";
     check(b.take.finite()&&earlyRate>lateRate+1.0,"plain-string horizontal aftersound extends past partial 16");}
  }
  {
    // Milestone 3 contracts:
    // 1. Parlor & Concert Grand sustain pedal holds sympathetic resonance on non-struck pitches at 1.5..3.2 s.
    for(const Body body:{Body::parlorGrand,Body::concertGrand}){
      const int c4=keyOf(60);
      const double g4Hz=piano.report(body,keyOf(67)).hertz;
      const auto runCase=[&](bool pedalDown){
        Controls c=bare();c.body=body;c.room=0;c.sympathetic=1;
        b.start(c);piano.setPedal(pedalDown?1.f:0.f);
        piano.holdDamper(c4,true);piano.strike(c4,.85f);b.run(3.5);
        return b.take.tone(g4Hz,1.5,3.2);
      };
      const double dry=runCase(false),wet=runCase(true);
      std::cout<<(body==Body::parlorGrand?"Parlor":"Concert")<<" G4 pedal-down sympathetic wash (1.5..3.2 s): wet="<<wet<<" dB, dry="<<dry<<" dB\n";
      check(b.take.finite()&&wet>dry+6.0,"sustain pedal holds sympathetic resonance well above dry held note");
    }
    // 2. Mutual sympathetic coupling stays passive and monotonic under a 10-note fortissimo pedalled chord.
    {Controls c=bare();c.body=Body::concertGrand;c.room=0;c.sympathetic=1;c.soundboard=1;c.duplex=1;
     b.start(c);piano.setPedal(1.f);
     for(int m:{36,43,48,52,55,60,64,67,72,79})piano.strike(keyOf(m),1.f);
     b.run(4.5);
     const double early=b.take.db(.4,1.4),late=b.take.db(3.0,4.2);
     std::cout<<"10-note ff chord under full mutual coupling: early="<<early<<" dB, late="<<late<<" dB\n";
     check(b.take.finite()&&late<early-3.0,"extreme mutual coupling decays monotonically and remains finite");}
    // At rest an open string's modes push the bridge on the way it went: a
    // negative spring, which the bank takes off a near end's drive but through
    // 2.29.1 left in what the bridge's own travel gave back. With the strings
    // slackened to A4 = 300 Hz a Baby Grand under the pedal at Sympathetic 1
    // grew on a real pole (17 to 41 a second) to NaN at 4.44 s. The reference
    // leaves out the attack, so that a slow growth shows.
    {struct Case {Body body;double sr;float pedal,bend;};
     const Case cases[]{{Body::concertGrand,48000,1,0},{Body::parlorGrand,48000,1,0},{Body::babyGrand,48000,1,0},
       {Body::upright,48000,1,0},{Body::studioGrand,48000,1,0},{Body::babyGrand,44100,1,0},{Body::babyGrand,192000,1,0},
       {Body::babyGrand,48000,1,2},{Body::babyGrand,48000,1,-2},{Body::babyGrand,48000,.6f,0},{Body::babyGrand,48000,.45f,2}};
     for(const Case& at:cases){
       if(at.sr!=rate)piano.prepare(at.sr);
       Controls c=bare();c.body=at.body;c.sympathetic=1;c.tuning=300;
       piano.setControls(c);piano.reset();piano.setPedal(1);piano.strike(keyOf(48),1.f);
       const int half=static_cast<int>(at.sr/2);
       std::vector<float> l(half),r(half);
       double early=0,late=0;bool finite=true;
       for(int h=0;h<12;++h){
         if(h==2)piano.setPedal(at.pedal);
         if(h==4)piano.setBend(at.bend);
         piano.process(l.data(),r.data(),half);
         double level=0;
         for(int i=0;i<half;++i){finite=finite&&std::isfinite(l[i])&&std::isfinite(r[i]);
           level+=static_cast<double>(l[i])*l[i]+static_cast<double>(r[i])*r[i];}
         if(h==1||h==2)early+=level;
         if(h>=10)late+=level;}
       piano.setBend(0);
       std::cout<<"slack open strings (A4 = 300 Hz), body "<<static_cast<int>(at.body)<<" at "<<at.sr<<" Hz, pedal "<<at.pedal<<", bend "<<at.bend
                <<": "<<10*std::log10(late/(early+1e-30)+1e-30)<<" dB from 0.5-1.5 s to 5-6 s\n";
       check(finite&&late<early,"slack open strings stay finite and decay under the pedal");
       if(at.sr!=rate)piano.prepare(rate);
     }}
    // A bend moves an open string's pitch alone: what it gives the bridge
    // back, and so how fast it fades, stays. 2.29.1 fades at 6.9 and 6.4
    // dB/s an octave down and up, where it fades at 6.2 unbent.
    {const double c5=piano.report(Body::concertGrand,keyOf(72)).hertz;
     const auto fades=[&](float bend){
       Controls c=bare();c.sympathetic=.5f;
       b.start(c);piano.setBend(bend);b.run(.05);piano.holdDamper(keyOf(72),true);piano.knockBridge(keyOf(72),.2f);b.run(2.2);
       const double hz=b.take.pitch(c5*std::pow(2.,bend/12.),.5,2.,30);
       const double fall=(b.take.tone(hz,.4,1.)-b.take.tone(hz,1.5,2.1))/1.1;
       piano.setBend(0);return fall;};
     const double still=fades(0),down=fades(-12),up=fades(12);
     std::cout<<"an open C5 fades at "<<still<<" dB/s, bent an octave down "<<down<<", up "<<up<<'\n';
     check(std::abs(down-still)<1.2&&std::abs(up-still)<1.2,"a bend leaves how fast an open string fades");}
    // The open strings answer each other from sample to sample, so the host's
    // blocks cannot change what they say, and turning Sympathetic off while
    // they ring leaves nothing going round.
    {const auto chord=[&](int block){
       Controls c=bare();c.body=Body::babyGrand;c.sympathetic=1;c.duplex=1;
       piano.setControls(c);piano.reset();piano.setPedal(1);
       for(int m:{36,48,55,64,79})piano.strike(keyOf(m),.8f);
       std::vector<float> l(24000),r(24000);
       // Later events fall inside chunks, not at their edges.
       const int events[]{5003,9001,14011,24000};int next=0;
       for(int at=0;at<24000;){
         if(at==events[next]){
           if(next==0)piano.strike(keyOf(60),.9f);
           else if(next==1)piano.setPedal(.5f);
           else piano.setBend(1);
           ++next;}
         const int n=std::min(block,events[next]-at);
         piano.process(l.data()+at,r.data()+at,n);at+=n;}
       piano.setBend(0);
       l.insert(l.end(),r.begin(),r.end());return l;};
     const auto whole=chord(256);
     for(int block:{1,17,32}){const auto cut=chord(block);
       double diff=0,all=0;
       for(std::size_t i=0;i<whole.size();++i){diff=std::max(diff,std::abs(static_cast<double>(cut[i])-whole[i]));all=std::max(all,std::abs(static_cast<double>(whole[i])));}
       std::cout<<"open strings in blocks of "<<block<<" against 256: "<<diff/all<<" of the peak apart\n";
       check(diff==0,"the open strings sound the same in any block size");}
     // Against the same chord left alone: the steepest step in 10 ms before
     // and after depends on where C2's 15 ms period falls (0.74 to 1.11
     // between them with nothing turned, at five moments). What the turn adds
     // is 25 to 28 dB under the chord's own steps, in 2.29.1 as here.
     const auto turned=[&](bool off){
       Controls c=bare();c.body=Body::babyGrand;c.sympathetic=1;
       b.start(c);piano.setPedal(1);
       for(int m:{36,48,55,64,79})piano.strike(keyOf(m),.8f);
       b.run(1);if(off){c.sympathetic=0;piano.setControls(c);}b.run(2);return b.take;};
     const Take alone=turned(false),off=turned(true);
     double added=0,steps=0;
     for(std::size_t i=off.at(1)+1;i<off.at(1.01);++i){
       const double own=static_cast<double>(alone.left[i])-alone.left[i-1];
       added=std::max(added,std::abs(static_cast<double>(off.left[i])-off.left[i-1]-own));steps=std::max(steps,std::abs(own));}
     const double click=20*std::log10((added+1e-30)/(steps+1e-30)),fall=off.db(1.1,1.5)-off.db(2.5,2.9);
     std::cout<<"Sympathetic 1 to 0 under a chord: adds a step "<<click<<" dB to the chord's own, then falls "<<fall<<" dB\n";
     check(off.finite()&&click<-20&&fall>0,"turning Sympathetic off under a ringing chord neither clicks nor feeds back");}
    // 3. Upright register-dependent two-slope damper release: both damp >10 dB, bass C2 settles slower than treble C5.
    {const auto measureRelease=[&](int midi){
       Controls c=bare();c.body=Body::upright;c.room=0;
       b.start(c);piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),.85f);
       b.run(.3);piano.holdDamper(keyOf(midi),false);b.run(.8);
       return std::pair<double,double>{b.take.db(.05,.25)-b.take.db(.35,.55),b.take.db(.05,.25)-b.take.db(.6,.9)};
     };
     const auto c2=measureRelease(36),c5=measureRelease(72);
     std::cout<<"Upright damper release drop: C2 (250ms/final)="<<c2.first<<"/"<<c2.second<<" dB, C5="<<c5.first<<"/"<<c5.second<<" dB\n";
     check(b.take.finite()&&c2.second>10.0&&c5.second>10.0&&c2.first<c5.first,"upright bass damps more gently than treble on release");}
    // Upright A1: the dampers take its sideways motion too.
    {Controls c=bare();c.body=Body::upright;c.mechanics=0;
     b.start(c);piano.holdDamper(keyOf(33),true);piano.strike(keyOf(33),.85f);
     b.run(1.5);piano.holdDamper(keyOf(33),false);b.run(.6);
     const double drop=b.take.db(1.30,1.50)-b.take.db(1.80,2.10);
     std::cout<<"Upright A1 dry release 300-600 ms drop: "<<drop<<" dB\n";
     check(b.take.finite()&&drop>=38.,"upright A1 releases cleanly after a sustained note");}
    // 4. All 5 pianos mute cleanly across A0-C5 on sustained dry release (no hanging horizontal ring).
    {const Body bodies[]{Body::concertGrand,Body::parlorGrand,Body::babyGrand,Body::upright,Body::studioGrand};
     const int notes[]{36,48,60,66,72};
     double minDrop[5]{999,999,999,999,999};
     for(int bi=0;bi<5;++bi){
       for(int midi:notes){
         Controls c=bare();c.body=bodies[bi];c.room=0;c.mechanics=0;
         b.start(c);piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),.85f);
         b.run(1.5);piano.holdDamper(keyOf(midi),false);b.run(.6);
         const double drop=b.take.db(1.30,1.50)-b.take.db(1.80,2.10);
         minDrop[bi]=std::min(minDrop[bi],drop);
         check(b.take.finite()&&drop>(midi==36?15.0:22.0),"all 5 pianos mute cleanly across C2-C5 on sustained dry release");
       }
     }
     std::cout<<"All-5-body dry release 300-600 ms min drops (dB): concert="<<minDrop[0]
              <<" parlor="<<minDrop[1]<<" baby="<<minDrop[2]<<" upright="<<minDrop[3]<<" studio="<<minDrop[4]<<'\n';}
    // Milestone 4 contracts:
    // 1. Keybed/case rim impacts pan naturally across Close L/R from bass (C1) to treble (C7).
    {const auto lrBalance=[&](int key){
       Controls c=bare();c.body=Body::concertGrand;c.room=0;
       b.start(c);piano.knockCase(key,.02f,false);b.run(.3);
       double ll=0,rr=0;
       for(std::size_t i=0;i<b.take.left.size();++i){ll+=b.take.left[i]*b.take.left[i];rr+=b.take.right[i]*b.take.right[i];}
       return 10*std::log10((ll+1e-30)/(rr+1e-30));
     };
     const double bass=lrBalance(keyOf(24)),treble=lrBalance(keyOf(96));
     std::cout<<"Case knock Close L-R balance: C1="<<bass<<" dB, C7="<<treble<<" dB\n";
     check(b.take.finite()&&bass>treble,"bass keybed case impact favors left Close capsule relative to treble");}
    // 2. Lid closing shields Close mic room tail, and C6-E6 treble cluster on Close stays stereo-decorrelated.
    {const auto roomTail=[&](float lid){
       Controls c=bare();c.body=Body::concertGrand;c.room=.7f;c.lid=lid;
       c.roomHeard=false;b.start(c);piano.knockBridge(keyOf(60),.01f);b.run(.7);
       const auto dryL=b.take.left,dryR=b.take.right;
       c.roomHeard=true;b.start(c);piano.knockBridge(keyOf(60),.01f);b.run(.7);
       double sum=0;const std::size_t a=b.take.at(.2),end=b.take.at(.65);
       for(std::size_t i=a;i<end;++i){
         const double dl=b.take.left[i]-dryL[i],dr=b.take.right[i]-dryR[i];
         sum+=.5*(dl*dl+dr*dr);}
       return 10*std::log10(sum/std::max<std::size_t>(1,end-a)+1e-30);
     };
     const double openTail=roomTail(1.f),closedTail=roomTail(0.f);
     std::cout<<"Close isolated room tail (0.2..0.65 s): lid open="<<openTail<<" dB, lid closed="<<closedTail<<" dB\n";
     check(b.take.finite()&&closedTail<openTail-2.5,"closing grand lid reduces room spill into inside Close pair");
     Controls c=bare();c.body=Body::concertGrand;c.roomHeard=true;
     b.start(c);for(int m:{84,86,88})piano.strike(keyOf(m),.85f);
     b.run(1.2);
     const std::size_t a=b.take.at(.05),end=b.take.at(1.0);
     double ll=0,rr=0,lr=0;
     for(std::size_t i=a;i<end;++i){ll+=b.take.left[i]*b.take.left[i];rr+=b.take.right[i]*b.take.right[i];lr+=b.take.left[i]*b.take.right[i];}
     const double corr=lr/std::sqrt(ll*rr+1e-30);
     std::cout<<"Concert Close C6-E6 correlation (0.05..1.0 s): "<<corr<<'\n';
     check(b.take.finite()&&std::abs(corr)<0.85,"Close pair stays stereo-decorrelated in upper treble");}
    // Milestone 5 contracts:
    // 1. Five-body identity separation: Studio is brighter than Parlor on C4, Baby decays faster than Concert on C2.
    {const auto bright2500=[&](Body body){
       double sum=0;const int notes[]{48,55,60,67,72};
       for(int midi:notes){
         Controls c=bare();c.body=body;c.room=0;
         b.start(c);piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),.65f);b.run(.5);
         sum+=b.take.above(2500,.02,.45);
       }
       return sum/5.0;
     };
     const double studioBright=bright2500(Body::studioGrand),parlorBright=bright2500(Body::parlorGrand);
     std::cout<<"C3-C5 mean >2.5 kHz share: Studio="<<studioBright<<" dB, Parlor="<<parlorBright<<" dB\n";
     check(b.take.finite()&&studioBright>parlorBright+1.5,"Studio Grand is crisper than Parlor Grand in upper harmonics");
     const auto c2Drop=[&](Body body){
       Controls c=bare();c.body=body;c.room=0;
       b.start(c);piano.holdDamper(keyOf(36),true);piano.strike(keyOf(36),.75f);b.run(2.1);
       return b.take.db(.1,.4)-b.take.db(1.2,2.0);
     };
     const double babyDrop=c2Drop(Body::babyGrand),concertDrop=c2Drop(Body::concertGrand);
     std::cout<<"C2 decay drop (0.1..0.4 vs 1.2..2.0 s): Baby="<<babyDrop<<" dB, Concert="<<concertDrop<<" dB\n";
     check(b.take.finite()&&babyDrop>concertDrop+1.5,"Baby Grand C2 decays faster than Concert Grand C2");}
    // The board's lowest mode has no neighbour to share a string's partial
    // with, so the string must lose what that mode takes. The Parlor's A1
    // (55.0 Hz) sits on its first mode (55.8 Hz); B1 does not. From 0.15-0.55 s
    // to 0.55-0.95 s A1's fundamental fell 6.0 dB while the string's loss was
    // held to what several modes would share out, and falls 16.2 with the
    // mode's own; the limit stands midway. B1's falls 1.8 either way.
    {const auto falls=[&](int midi,double hertz){
       Controls c=bare();c.body=Body::parlorGrand;c.sympathetic=c.duplex=0;
       b.start(c);piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),80/127.f);b.run(1.6);
       const double at=b.take.pitch(hertz,.1,1.4);
       return b.take.tone(at,.05,.45)-b.take.tone(at,.45,.85);};
     const double on=falls(33,55.0),beside=falls(35,61.7);
     std::cout<<"Parlor fundamental's first fall: A1 "<<on<<" dB, B1 "<<beside<<" dB\n";
     check(b.take.finite()&&on>11.1&&beside<4,"a string on the board's lone lowest mode loses what that mode takes");}
    // 2. Baby Grand musical 6:3 bass tuning keeps A0 stretch within [-24, -10] cents.
    {const double babyStretch=piano.report(Body::babyGrand,0).stretchCents;
     std::cout<<"Baby Grand A0 stretch: "<<babyStretch<<" cents\n";
     check(babyStretch>=-24.0&&babyStretch<=-10.0,"Baby Grand keeps musical 6:3 bass stretch");}
    // 3. Wound bass inharmonicity ordering & physical targets at A0.
    {const double bConc=piano.report(Body::concertGrand,0).inharmonicity,
                  bStud=piano.report(Body::studioGrand,0).inharmonicity,
                  bParl=piano.report(Body::parlorGrand,0).inharmonicity,
                  bBaby=piano.report(Body::babyGrand,0).inharmonicity,
                  bUpri=piano.report(Body::upright,0).inharmonicity;
     std::cout<<"A0 B: Concert="<<bConc<<" Studio="<<bStud<<" Parlor="<<bParl<<" Baby="<<bBaby<<" Upright="<<bUpri<<'\n';
     check(bStud>=1.65e-4&&bStud<=2.3e-4&&bUpri>3.4e-4&&bConc<bStud&&bStud<bParl&&bParl<bBaby,
           "A0 wound inharmonicity matches physical scale targets and orders smoothly across grands");}
    // Step 9a: Per-chunk stability watchdog retires pathological bridge impulses and recovers cleanly.
    {Controls c=bare();c.body=Body::concertGrand;c.room=0;
     b.start(c);
     piano.knockBridge(keyOf(60),1e9f);
     b.run(.15);
     double peak=0;
     for(float s:b.take.left)peak=std::max(peak,std::abs(static_cast<double>(s)));
     for(float s:b.take.right)peak=std::max(peak,std::abs(static_cast<double>(s)));
     check(b.take.finite()&&peak<=1e5,"watchdog bounds pathological bridge impulse without NaN/Inf");
     piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.7f);b.run(.35);
     const double recovered=b.take.db(.16,.45);
     std::cout<<"Watchdog recovery C4 level after 1e9 N*s bridge impulse: "<<recovered<<" dB\n";
     check(b.take.finite()&&recovered>-50.0,"engine recovers cleanly after watchdog retirement and plays subsequent notes");}
    // Step 9b: Historical temperaments (cent table accuracy, A4 anchor, acoustic C4-E4 thirds, Equal parity, live retuning).
    {using namespace keyra::model;
     for(int k=0;k<keyCount;++k)
       check(temperamentCents(Temperament::equal,k)==0.,"Equal temperament has 0 cent offset on every key");
     for(int t=0;t<temperamentCount;++t)
       check(temperamentCents(static_cast<Temperament>(t),keyOf(69))==0.,"every temperament keeps A4 anchored at 0 cents");
     const auto intervalError=[](Temperament t,int midiA,int midiB,double expectedCents){
       const double et=100.*(midiB-midiA);
       const double actual=et+temperamentCents(t,keyOf(midiB))-temperamentCents(t,keyOf(midiA));
       return std::abs(actual-expectedCents);
     };
     check(intervalError(Temperament::pythagorean,60,67,1200*std::log2(1.5))<1e-6,"Pythagorean C-G is pure 3:2");
     check(intervalError(Temperament::pythagorean,60,64,407.8200034615)<1e-6,"Pythagorean C-E is +7.82c");
     check(intervalError(Temperament::just,60,64,1200*std::log2(1.25))<1e-6,"Just C-E is pure 5:4");
     check(intervalError(Temperament::just,65,69,1200*std::log2(1.25))<1e-6,"Just F-A is pure 5:4");
     check(intervalError(Temperament::just,67,71,1200*std::log2(1.25))<1e-6,"Just G-B is pure 5:4");
     check(intervalError(Temperament::just,60,67,1200*std::log2(1.5))<1e-6,"Just C-G is pure 3:2");
     check(intervalError(Temperament::meantone,60,64,1200*std::log2(1.25))<1e-6,"Meantone C-E is pure 5:4");
     check(intervalError(Temperament::meantone,62,66,1200*std::log2(1.25))<1e-6,"Meantone D-F# is pure 5:4");
     check(intervalError(Temperament::meantone,60,67,700-3.421571533791274)<1e-6,"Meantone C-G is 1/4 syntonic comma narrow");
     check(intervalError(Temperament::werckmeister3,60,64,400-9.7750043269)<1e-6,"Werckmeister III C-E matches -5*P");
     check(intervalError(Temperament::werckmeister3,56,60,400+7.8200034615)<1e-6,"Werckmeister III Ab-C matches +4*P");
     check(intervalError(Temperament::kirnberger3,60,64,1200*std::log2(1.25))<1e-6,"Kirnberger III C-E is pure 5:4");
     check(intervalError(Temperament::vallotti,60,64,400-7.8200034615)<1e-6,"Vallotti C-E matches -4*P");
     check(intervalError(Temperament::kellner,60,64,400-10.9480048462)<1e-6,"Kellner C-E matches -5.6*P");
     const auto measureNote=[&](Temperament t,int midi,double etHz){
       Controls c=bare();c.stretch=0;c.detune=0;c.room=0;c.temperament=t;
       b.start(c);piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),.6f);b.run(1.1);
       return b.take.pitch(etHz,.1,1.0,60.);
     };
     for(Temperament t:{Temperament::equal,Temperament::just,Temperament::meantone,Temperament::werckmeister3}){
       const double a4=measureNote(t,69,440.);
       check(b.take.finite()&&std::abs(a4-440.)<0.6,"A4 stays at 440 Hz in every temperament");
     }
     const double c4Eq=measureNote(Temperament::equal,60,261.6255653),e4Eq=measureNote(Temperament::equal,64,329.6275569);
     const double eqThirdCents=1200*std::log2(e4Eq/c4Eq);
     const double c4Mt=measureNote(Temperament::meantone,60,261.6255653),e4Mt=measureNote(Temperament::meantone,64,329.6275569);
     const double mtThirdCents=1200*std::log2(e4Mt/c4Mt);
     const double c4Just=measureNote(Temperament::just,60,261.6255653),e4Just=measureNote(Temperament::just,64,329.6275569);
     const double justThirdCents=1200*std::log2(e4Just/c4Just);
     std::cout<<"Measured C4-E4 major third: Equal="<<eqThirdCents<<"c, Meantone="<<mtThirdCents<<"c, Just="<<justThirdCents<<"c\n";
     check(std::abs(eqThirdCents-400.)<2.0,"Equal C4-E4 measures ~400 cents");
     check(std::abs(mtThirdCents-386.3137)<2.0,"Meantone C4-E4 measures pure 5:4 (~386.3 cents)");
     check(std::abs(justThirdCents-386.3137)<2.0,"Just C4-E4 measures pure 5:4 (~386.3 cents)");
     Controls defC=bare(),eqC=bare();eqC.temperament=Temperament::equal;
     b.start(defC);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.7f);b.run(.3);
     const auto refTake=b.take;
     b.start(eqC);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.7f);b.run(.3);
     check(b.take.left==refTake.left&&b.take.right==refTake.right,"Temperament::equal is bit-exact with default Controls");
     Controls liveC=bare();liveC.stretch=0;liveC.detune=0;liveC.room=0;liveC.temperament=Temperament::equal;
     b.start(liveC);piano.holdDamper(keyOf(64),true);piano.strike(keyOf(64),.6f);b.run(.3);
     liveC.temperament=Temperament::meantone;piano.setControls(liveC);b.run(1.1);
     const double liveE4=b.take.pitch(329.6275569,.4,1.35,60.);
     check(b.take.finite()&&std::abs(1200*std::log2(liveE4/329.6275569)-(-3.4215715338))<3.0,
           "live temperament switch retunes sounding voice smoothly and remains finite");}
  }
  {
    // Commit 6: continuous velocity-tracked DamperWooshSynth (mechanics>0 && sympathetic>0,
    // smoothed over ~20 ms, deadband <=0.06 / >=0.66, slow sweep < fast sweep).
    const auto sweep=[&](float mech,float symp,int steps,double stepSec,float from=.10f,float to=.65f){
      Controls c=bare();c.mechanics=mech;c.sympathetic=symp;
      b.start(c);piano.setPedal(from);b.run(.05);
      for(int step=1;step<=steps;++step){piano.setPedal(from+(to-from)*step/steps);b.run(stepSec);}
      b.run(.05);return b.take;
    };
    const auto peakOf=[](const Take& t){
      double pk=0;
      for(std::size_t i=0;i<t.left.size();++i)pk=std::max({pk,std::abs(double(t.left[i])),std::abs(double(t.right[i]))});
      return pk;
    };
    const Take fast=sweep(.5f,.5f,4,.02),noMech=sweep(0.f,.5f,4,.02);
    const Take rel=sweep(.5f,.5f,4,.02,.65f,.10f),relNoMech=sweep(0.f,.5f,4,.02,.65f,.10f);
    const Take slow=sweep(.5f,.5f,40,.02),slowNoMech=sweep(0.f,.5f,40,.02);
    const Take noSymp=sweep(.5f,0.f,4,.02),lowDead=sweep(.5f,.5f,4,.02,0.f,.05f),highDead=sweep(.5f,.5f,4,.02,.70f,1.f);
    Take isoFast=fast,isoRel=rel,isoSlow=slow;
    for(std::size_t i=0;i<isoFast.left.size();++i){isoFast.left[i]-=noMech.left[i];isoFast.right[i]-=noMech.right[i];}
    for(std::size_t i=0;i<isoRel.left.size();++i){isoRel.left[i]-=relNoMech.left[i];isoRel.right[i]-=relNoMech.right[i];}
    for(std::size_t i=0;i<isoSlow.left.size();++i){isoSlow.left[i]-=slowNoMech.left[i];isoSlow.right[i]-=slowNoMech.right[i];}
    const double fastDb=isoFast.db(.05,.18),relDb=isoRel.db(.05,.18),slowDb=isoSlow.db(.05,.85);
    std::cout<<"Pedal sweep woosh: fast="<<fastDb<<" dB, rel="<<relDb<<" dB, slow="<<slowDb<<" dB, lowDead="<<peakOf(lowDead)<<", highDead="<<peakOf(highDead)<<", noSymp="<<peakOf(noSymp)<<"\n";
    check(fast.finite()&&fastDb>-86&&relDb>-86,"fast continuous pedal press & release sweeps produce audible damper woosh");
    check(slowDb<fastDb-6.,"slower continuous pedal sweep produces quieter damper woosh than fast sweep");
    check(peakOf(lowDead)==0.&&peakOf(highDead)==0.&&peakOf(noSymp)==0.,"damper woosh stays silent <=0.06, >=0.66, or when sympathetic=0");
    // Ensure a non-waking pedal drop while asleep does not leave stale pedalSmooth to burst on a note wake.
    const auto dormantNote=[&](float sleepAt,float moveTo){
      Controls cm=bare();cm.mechanics=0.f;cm.sympathetic=.5f;
      b.start(cm);piano.setPedal(sleepAt);
      for(int k=0;k<60&&!piano.silent();++k)b.run(.5);
      piano.setPedal(moveTo); // <= sleepAt -> stays asleep while p.pedal updates
      cm.mechanics=.5f;piano.setControls(cm);
      b.take={};piano.strike(keyOf(60),.5f);b.run(.15);
      return b.take;
    };
    const Take dormMoved=dormantNote(.60f,.10f),dormRef=dormantNote(.10f,.10f);
    double dormDiff=0;
    for(std::size_t i=0;i<dormMoved.left.size();++i)
      dormDiff=std::max(dormDiff,std::max(std::abs(double(dormMoved.left[i]-dormRef.left[i])),std::abs(double(dormMoved.right[i]-dormRef.right[i]))));
    check(dormMoved.finite()&&dormDiff<1e-6,"non-waking dormant pedal move while asleep leaves no phantom woosh on wake");
  }
  {
    // Commit 7: live 20 ms raised-cosine BodyFade, 2-band 250 Hz room shelf, and deterministic age key variance.
    {
      Controls c;c.roomHeard=false;c.sympathetic=0;c.duplex=0;
      b.start(c);
      for(int m:{48,52,55,60}){piano.holdDamper(keyOf(m),true);piano.strike(keyOf(m),.85f);}
      b.run(.15);
      double peakBefore=0,ringStep=0;
      for(std::size_t i=1;i<b.take.left.size();++i){
        peakBefore=std::max({peakBefore,std::abs(double(b.take.left[i])),std::abs(double(b.take.right[i]))});
        if(i>b.take.at(.05))ringStep=std::max({ringStep,std::abs(double(b.take.left[i]-b.take.left[i-1])),std::abs(double(b.take.right[i]-b.take.right[i-1]))});
      }
      const std::size_t swIdx=b.take.left.size();
      c.body=Body::parlorGrand;piano.setControls(c);
      b.run(.10);
      double maxStep=0,boundaryStep=0;
      const std::size_t fadeEnd=swIdx+static_cast<std::size_t>(std::lround(.020*rate));
      for(std::size_t i=std::max<std::size_t>(1,swIdx);i<b.take.left.size();++i){
        const double st=std::max(std::abs(double(b.take.left[i]-b.take.left[i-1])),std::abs(double(b.take.right[i]-b.take.right[i-1])));
        maxStep=std::max(maxStep,st);
        if(i+16>=fadeEnd&&i<=fadeEnd+16)boundaryStep=std::max(boundaryStep,st);
      }
      const double settledDb=b.take.db(swIdx/rate+.035,swIdx/rate+.095);
      std::cout<<"BodyFade mid-chord switch: peak="<<peakBefore<<", ringStep="<<ringStep<<", maxStep="<<maxStep<<", boundaryStep="<<boundaryStep<<", settled="<<settledDb<<" dB\n";
      check(b.take.finite()&&peakBefore>.05&&maxStep<=std::max(ringStep*1.15,.08*peakBefore)&&boundaryStep<.005*peakBefore,"live Body switch mid-chord is smooth and click-free");
      check(settledDb<-100,"live Body switch completes fade-out cleanly before silence");
      piano.strike(keyOf(60),.8f);b.run(.2);
      check(b.take.finite()&&b.take.db(b.now()-.18,b.now())>-40,"piano plays cleanly on new Body after BodyFade");
      // (a) A downbeat strike 5 ms into a 20 ms fade survives onto the new Body.
      piano.holdDamper(keyOf(64),true);piano.strike(keyOf(64),.8f);b.run(.08);
      c.body=Body::concertGrand;piano.setControls(c);
      check(piano.soundingBody()==Body::parlorGrand&&piano.fadeRemaining()>0,"soundingBody stays on old Body while fade is active");
      b.run(.005);
      piano.holdDamper(keyOf(72),true);piano.strike(keyOf(72),.85f);
      const double tHit=b.now();
      b.run(.12);
      check(b.take.finite()&&piano.soundingBody()==Body::concertGrand&&piano.fadeRemaining()==0,"BodyFade completes switch cleanly");
      check(b.take.db(tHit+.025,tHit+.10)>-40,"strike during 20 ms BodyFade survives and plays cleanly on new Body");
      // (b) 3rd-body switch mid-fade lands on the final Body cleanly.
      c.body=Body::parlorGrand;piano.setControls(c);b.run(.005);
      c.body=Body::upright;piano.setControls(c);b.run(.05);
      check(piano.soundingBody()==Body::upright&&piano.fadeRemaining()==0,"switching to a 3rd Body mid-fade lands on final Body");
      // (c) reset() mid-fade commits pending Body and drops pending strikes.
      piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.8f);b.run(.05);
      c.body=Body::babyGrand;piano.setControls(c);b.run(.005);
      piano.strike(keyOf(67),.8f);
      piano.reset();
      check(piano.soundingBody()==Body::babyGrand&&piano.fadeRemaining()==0&&piano.silent(),"reset() mid-fade commits pending Body and clears cancelled strikes");
      b.run(.05);
      check(b.take.db(b.now()-.045,b.now())<-120,"reset() mid-fade does not replay cancelled strikes");
    }
    {
      const auto roomBandWarmth=[&](float roomVal,double t0,double t1,double& outDb){
        Controls c;for(float& m:c.mic)m=0;c.mic[keyra::model::micDistant]=1;
        c.room=roomVal;c.roomHeard=true;c.soundboard=0;c.sympathetic=0;c.duplex=0;c.mechanics=1;
        b.start(c);piano.knockCase(-1,.0005f,false);b.run(t1+.02);
        const double g80=std::tan(pi*80./rate),gLo=std::tan(pi*250./rate),gHi=std::tan(pi*1500./rate);
        const std::size_t a=b.take.at(t0),e=b.take.at(t1);
        double loE=0,midE=0;
        const auto sv=[&](double x,double g,double* s){
          const double hp=(x-(1.41421356+g)*s[0]-s[1])/(1+1.41421356*g+g*g);
          const double bp=g*hp+s[0],lp=g*bp+s[1];s[0]=g*hp+bp;s[1]=g*bp+lp;return lp;
        };
        for(const auto* ch:{&b.take.left,&b.take.right}){
          double s80[2]{},sLo[2]{},sHi[2]{};
          for(std::size_t i=0;i<e;++i){
            const double x=(*ch)[i],lp80=sv(x,g80,s80),lpLo=sv(x,gLo,sLo),lpHi=sv(x,gHi,sHi);
            if(i>=a){const double bLo=lpLo-lp80,bMid=lpHi-lpLo;loE+=bLo*bLo;midE+=bMid*bMid;}
          }
        }
        outDb=10*std::log10((loE+1e-30)/(midE+1e-30));
        return b.take.finite();
      };
      double r0Tail=0,r1Early=0,r1Late=0;
      check(roomBandWarmth(0.f,.16,.24,r0Tail)&&roomBandWarmth(1.f,.16,.24,r1Early)&&roomBandWarmth(1.f,.90,1.40,r1Late),
            "small and large Room FDN tails remain finite");
      std::cout<<"Room FDN bass/mid tail warmth (80-250 Hz / 250-1500 Hz): Room=0[0.16..0.24]="<<r0Tail
               <<" dB, Room=1[0.16..0.24]="<<r1Early<<" dB -> [0.90..1.40]="<<r1Late<<" dB\n";
      check(r0Tail<-1.5&&r1Late>r1Early+1.5&&r1Late>r0Tail+2.5,
            "Room=0 keeps tight small-room bass while Room=1 progressively warms late FDN tail");
    }
    {
      const auto abovePair=[&](float ageVal,Take& outC,Take& outCs){
        Controls c=bare();c.age=ageVal;
        b.start(c);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.8f);b.run(.25);outC=b.take;
        b.start(c);piano.holdDamper(keyOf(61),true);piano.strike(keyOf(61),.8f);b.run(.25);outCs=b.take;
      };
      Take a0c,a0cs,a5c,a5cs,a5cRep,a5csRep;
      abovePair(0.f,a0c,a0cs);abovePair(.5f,a5c,a5cs);abovePair(.5f,a5cRep,a5csRep);
      const double skew0=a0cs.above(1500.,0.,.25)-a0c.above(1500.,0.,.25);
      const double skew5=a5cs.above(1500.,0.,.25)-a5c.above(1500.,0.,.25);
      std::cout<<"Age key variance (C#4-C4 >1.5 kHz): age=0 -> "<<skew0<<" dB, age=0.5 -> "<<skew5<<" dB\n";
      check(std::abs(skew5-skew0)>.05,"age>0 introduces measurable per-key brightness variance");
      check(a5c.left==a5cRep.left&&a5cs.left==a5csRep.left,"age key variance is bit-exact across deterministic resets");
    }
    // Commit 8.3: Prepared Bolt — Rayleigh inharmonic shift + self-extinguishing 3.8 kHz buzz.
    {
      using keyra::model::Preparation;
      Controls cNone=bare();
      Controls cBolt=bare();cBolt.preparation=Preparation::bolt;cBolt.prepAmount=.85f;cBolt.prepPosition=.27f;
      b.start(cNone);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.85f);b.run(2.0);const Take unbolted=b.take;
      b.start(cBolt);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.85f);b.run(2.0);const Take bolted=b.take;
      const double fClean=unbolted.pitch(261.63,.2,.7,40.);
      double bestCoarse=200.,topTone=-400.;
      for(double f=140.;f<=260.;f*=std::pow(2.,15./1200.)){
        const double t=bolted.tone(f,.2,.7);if(t>topTone){topTone=t;bestCoarse=f;}
      }
      const double fBolt=bolted.pitch(bestCoarse,.2,.7,25.);
      const auto band3k8Ratio=[&](const Take& tk,double t0,double t1){
        // 3.0..4.6 kHz bandpass difference (LP(4600) - LP(3000)) relative to total window energy.
        const double gLo=std::tan(pi*3000./rate),gHi=std::tan(pi*4600./rate);
        const std::size_t a=tk.at(t0),e=tk.at(t1);
        double bandE=0.,allE=0.;
        const auto svLp=[&](double x,double g,double* s){
          const double hp=(x-(1.41421356+g)*s[0]-s[1])/(1+1.41421356*g+g*g);
          const double bp=g*hp+s[0],lp=g*bp+s[1];s[0]=g*hp+bp;s[1]=g*bp+lp;return lp;
        };
        for(const auto* ch:{&tk.left,&tk.right}){
          double sLo[2]{},sHi[2]{};
          for(std::size_t i=0;i<e;++i){
            const double x=(*ch)[i],b3k8=svLp(x,gHi,sHi)-svLp(x,gLo,sLo);
            if(i>=a){bandE+=b3k8*b3k8;allE+=x*x;}
          }
        }
        return 10.*std::log10((bandE+1e-30)/(allE+1e-30));
      };
      const double cleanEarly3k8=band3k8Ratio(unbolted,0.,.06),cleanLate3k8=band3k8Ratio(unbolted,1.2,1.7);
      const double boltEarly3k8=band3k8Ratio(bolted,0.,.06),boltLate3k8=band3k8Ratio(bolted,1.2,1.7);
      std::cout<<"Bolt C4 peak f: clean="<<fClean<<" Hz, bolted="<<fBolt<<" Hz; 3.8kHz/total: clean="<<cleanEarly3k8<<"->"<<cleanLate3k8
               <<" dB, bolt="<<boltEarly3k8<<"->"<<boltLate3k8<<" dB\n";
      check(bolted.finite()&&std::abs(fBolt-fClean)>10.,"inter-string bolt shifts modal pitch via Rayleigh point-mass term");
      // Without the earlier underdamped 3-4.6 kHz HF FDN energy inflating early attack,
      // the self-extinguishing buzz drops ~5.1 dB from attack to sustain.
      check(boltEarly3k8>cleanEarly3k8+2.&&boltLate3k8<boltEarly3k8-4.5,
            "bolt 3.8 kHz thread-rattle buzz spikes during attack and self-extinguishes in sustain");
    }
    // Commit 8.4: Plucked Grand — bright plectrum transient + pre-pluck mute strictly in hold window before release.
    {
      using keyra::model::Preparation;
      Controls cPluck=bare();cPluck.preparation=Preparation::plucked;cPluck.prepAmount=.85f;cPluck.prepPosition=.14f;
      b.start(cPluck);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.5f);b.run(.40);const Take solo=b.take;
      b.start(cPluck);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.5f);b.run(.20);
      piano.strike(keyOf(60),.5f);b.run(.20);const Take repluck=b.take;
      const double beforeRing=solo.db(.18,.20),atHold=repluck.db(.2016,.2028),afterRelease=repluck.db(.207,.35);
      std::cout<<"Plucked C4 (vel=0.5): solo [0..0.4]="<<solo.db(0.,.4)<<" dB; repluck before="<<beforeRing
               <<" dB, hold [0.2016..0.2028]="<<atHold<<" dB -> after="<<afterRelease<<" dB\n";
      check(solo.finite()&&repluck.finite()&&solo.db(0.,.4)>-45.&&afterRelease>-45.,"plucked mode rings cleanly and finite");
      check(atHold<beforeRing-3.&&afterRelease>atHold+3.,"plectrum pre-mutes ringing string strictly before release snap");
    }
    // Commit 8.5: Block-size invariance for Bolt buzz & Plucked pre-mute, zero-amount identity, and Tack stress sweep.
    {
      using keyra::model::Preparation;
      const auto renderAtBlock=[&](Preparation prep,int blockSize,bool doubleStrike){
        Controls c=bare();c.preparation=prep;c.prepAmount=.85f;c.prepPosition=prep==Preparation::bolt?.27f:.14f;
        piano.setControls(c);piano.reset();piano.holdDamper(keyOf(60),true);
        const int total=static_cast<int>(std::lround(.25*rate)),secondAt=static_cast<int>(std::lround(.10*rate));
        std::vector<float> out(static_cast<std::size_t>(total*2));
        piano.strike(keyOf(60),.7f);
        int pos=0;bool secondDone=!doubleStrike;
        while(pos<total){
          if(!secondDone&&pos==secondAt){piano.strike(keyOf(60),.7f);secondDone=true;}
          int n=std::min(blockSize,total-pos);
          if(!secondDone&&pos+n>secondAt)n=secondAt-pos;
          std::array<float,256> l{},r{};
          piano.process(l.data(),r.data(),n);
          for(int s=0;s<n;++s){out[2*(pos+s)]=l[s];out[2*(pos+s)+1]=r[s];}
          pos+=n;
        }
        return out;
      };
      const auto maxDiff=[](const std::vector<float>& a,const std::vector<float>& bVec){
        double d=0.;for(std::size_t k=0;k<a.size();++k)d=std::max(d,std::abs(double(a[k]-bVec[k])));return d;
      };
      for(const auto prep:{Preparation::bolt,Preparation::plucked}){
        const bool dbl=prep==Preparation::plucked;
        const auto ref=renderAtBlock(prep,256,dbl);
        for(int bs:{1,7,32})
          check(maxDiff(ref,renderAtBlock(prep,bs,dbl))<1e-5,
                "prepared bolt and plucked modes are host-block-size invariant");
      }
      // Amount=0 on all preparation modes must be bit-identical to Preparation::none on Bodies 0..4.
      bool zeroExact=true;
      for(int body=0;body<5;++body){
        Controls cRef=bare();cRef.body=static_cast<Body>(body);cRef.preparation=Preparation::none;
        b.start(cRef);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.75f);b.run(.05);const Take ref=b.take;
        for(auto prep:{Preparation::bolt,Preparation::plucked}){
          Controls cZ=cRef;cZ.preparation=prep;cZ.prepAmount=0.f;
          b.start(cZ);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.75f);b.run(.05);
          zeroExact=zeroExact&&b.take.left==ref.left&&b.take.right==ref.right;
        }
      }
      check(zeroExact,"prepAmount=0 across all preparation modes matches Preparation::none bit-for-bit on bodies 0..4");
      // Full 8%-50% prepPosition range produces distinct timbres in both Plucked and Bolt (no dead zones).
      {
        const auto renderPos=[&](Preparation prep,float pos){
          Controls c=bare();c.preparation=prep;c.prepAmount=.85f;c.prepPosition=pos;
          b.start(c);piano.holdDamper(keyOf(60),true);piano.strike(keyOf(60),.75f);b.run(.15);
          return b.take;
        };
        const Take p08=renderPos(Preparation::plucked,.08f),p25=renderPos(Preparation::plucked,.25f),
                   p38=renderPos(Preparation::plucked,.38f),p50=renderPos(Preparation::plucked,.50f);
        check(p08.left!=p25.left&&p25.left!=p38.left&&p38.left!=p50.left,
              "Plucked prepPosition sweeps continuously across 8%-50% without dead zones");
        const auto h2MinusH1=[&](const Take& t){
          const double f1=261.63;
          return t.tone(2*f1,.01,.14)-t.tone(f1,.01,.14);
        };
        check(h2MinusH1(p50)<h2MinusH1(renderPos(Preparation::plucked,.14f))-4.,
              "Plucked at 50% midpoint suppresses even-harmonic H2 relative to H1");
        const Take b08=renderPos(Preparation::bolt,.08f),b16=renderPos(Preparation::bolt,.16f),
                   b44=renderPos(Preparation::bolt,.44f),b50=renderPos(Preparation::bolt,.50f);
        check(b08.left!=b16.left&&b44.left!=b50.left,
              "Bolt prepPosition remains active at the 8%-16% and 44%-50% edges");
      }
      // Stress test at prepAmount=1.0, velocity=1.0 across Bolt and Plucked, all 5 bodies & 88 keys at 44.1 and 96 kHz.
      bool prepStressOk=true;
      for(auto prep:{Preparation::bolt,Preparation::plucked}){
        for(double sr:{44100.,96000.}){
          Piano stressPiano;stressPiano.prepare(sr);
          const int batchFrames=static_cast<int>(std::lround(.025*sr));
          std::array<float,256> sl{},srig{};
          for(int body=0;body<keyra::model::bodyCount;++body){
            Controls c;c.body=static_cast<Body>(body);c.preparation=prep;c.prepAmount=1.f;
            stressPiano.setControls(c);stressPiano.reset();
            for(int offset=0;offset<11;++offset){
              for(int k=offset;k<88;k+=11)stressPiano.strike(k,1.f);
              for(int left=batchFrames;left>0;){
                const int n=std::min(256,left);
                stressPiano.process(sl.data(),srig.data(),n);
                for(int s=0;s<n;++s)
                  if(!std::isfinite(sl[s])||!std::isfinite(srig[s])||std::abs(sl[s])>50.f||std::abs(srig[s])>50.f)
                    prepStressOk=false;
                left-=n;
              }
            }
          }
        }
      }
      check(prepStressOk,"bolt/plucked prepAmount=1.0, vel=1.0 remains finite and bounded across all 88 keys, 5 bodies, 44.1/96 kHz");
    }
  }
  {
    using namespace keyra::model;
    // Upright treble voicing trim stays at 0 dB through C7 (key 75) and -2 dB by D#7 (78).
    check(scaleTrimDb(60,true)==0.,"upright scaleTrimDb keeps A5 at 0 dB");
    check(scaleTrimDb(63,true)==0.,"upright scaleTrimDb keeps C6 at 0 dB");
    check(scaleTrimDb(75,true)==0.,"upright scaleTrimDb keeps C7 at 0 dB");
    check(std::abs(scaleTrimDb(78,true)+2.)<1e-12,"upright scaleTrimDb trims D#7 by -2 dB");
    check(std::abs(scaleTrimDb(87,true)+2.)<1e-12,"upright scaleTrimDb trims C8 by -2 dB");
    // Grand treble voicing tapers smoothly from 0 dB at F#5 (key 57) to -2 dB at D6 (key 65)..C8.
    check(scaleTrimDb(57,false)==0.,"grand scaleTrimDb starts at 0 dB at F#5");
    check(std::abs(scaleTrimDb(63,false)+1.5)<1e-12,"grand scaleTrimDb reaches -1.5 dB at C6");
    check(std::abs(scaleTrimDb(65,false)+2.)<1e-12,"grand scaleTrimDb settles at -2.0 dB at D6");
    check(std::abs(scaleTrimDb(87,false)+2.)<1e-12,"grand scaleTrimDb stays at -2.0 dB at C8");

    // Differential verification against untrimmed close-pair solo voicing:
    // Concert Grand applies -1.5 dB at C6 and -2.0 dB at C7, while Upright stays at 0 dB.
    for(Body bodyEnum:{Body::concertGrand,Body::upright}){
      const int body=static_cast<int>(bodyEnum);
      const bool isUpright=bodyEnum==Body::upright;
      Controls c=bare();c.body=bodyEnum;c.sympathetic=0.f;c.duplex=0.f;c.mechanics=0.f;
      for(int midi:{84,96}){
        const int k=keyOf(midi);
        const float untrimmedPull=static_cast<float>(std::sqrt(keyEven[body][k][micClose]/keyHeard[body][k][0]));
        b.start(c);piano.pullKey(k,-1.f);piano.holdDamper(k,true);piano.strike(k,80/127.f);b.run(.35);
        const Take voiced=b.take;
        b.start(c);piano.pullKey(k,untrimmedPull);piano.holdDamper(k,true);piano.strike(k,80/127.f);b.run(.35);
        const Take untrimmed=b.take;
        piano.pullKey(k,-1.f);
        check(voiced.finite()&&untrimmed.finite(),"voiced and untrimmed close-mic C6/C7 renders are finite");
        const double deltaDb=voiced.db(.02,.35)-untrimmed.db(.02,.35);
        if(isUpright)
          check(std::abs(deltaDb)<.4,"upright C6/C7 settled close-mic level matches untrimmed voicing (0 dB trim)");
        else{
          const double expected=(midi==84?-1.5:-2.);
          check(std::abs(deltaDb-expected)<.4,"concert grand C6/C7 settled close-mic level reflects -1.5/-2.0 dB scaleTrimDb");
        }
      }
    }
  }
  {
    const auto stereoTone=[](const Take& t,double hz,double from,double to){
      const std::size_t a=t.at(from),n=t.at(to)-a;double re=0,im=0;
      for(std::size_t i=0;i<n;++i){
        const double x=.5*(t.left[a+i]+t.right[a+i])*(.5-.5*std::cos(2*pi*i/(n-1))),w=2*pi*hz*i/rate;
        re+=x*std::cos(w);im+=x*std::sin(w);
      }
      return 20*std::log10(4*std::hypot(re,im)/n+1e-15);
    };
    const auto stereoPitch=[&](const Take& t,double hz,double from,double to,double spanCents){
      double best=hz,top=-400;
      for(double step:{1.,.2,.05}){
        const double centre=best,span=step==1.?spanCents:step*6;
        for(double c=-span;c<=span;c+=step){
          const double f=centre*std::pow(2.,c/1200),level=stereoTone(t,f,from,to);
          if(level>top){top=level;best=f;}
        }
      }
      return best;
    };
    // Soundboard reactive pitch pull stays bounded across all five bodies when stretch=0 and detune=0.
    for(Body body:{Body::concertGrand,Body::parlorGrand,Body::babyGrand,Body::upright,Body::studioGrand}){
      Controls c=bare();c.body=body;c.stretch=0;c.detune=0;c.age=0;c.mechanics=0;
      std::fill_n(c.mic,keyra::model::micCount,0.f);c.mic[keyra::model::micClose]=1.f;
      for(int midi:{29,30,33,34}){
        const int k=keyOf(midi);
        b.start(c);piano.holdDamper(k,true);piano.strike(k,100/127.f);b.run(1.65);
        check(b.take.finite(),"bass reactive pitch-pull render is finite");
        const double f0=440*std::pow(2.,(midi-69)/12.);
        const auto centsAt=[&](int harmonic){
          return 1200*std::log2(stereoPitch(b.take,f0*harmonic,.7,1.6,45)/(f0*harmonic));
        };
        const double h1=centsAt(1);
        // +-4c accommodates Parlor A1 mode-0 ringing (+3.1c measured) with margin.
        check(std::abs(h1)<4.,"all bodies keep bass H1 within +-4c at stretch=0, detune=0");
        if(body==Body::studioGrand&&midi==30){
          // Measured -2.6..+1.4c (replaces old -16.8..-20.9c reactive cliff).
          check(std::abs(centsAt(2))<4.5&&std::abs(centsAt(3))<4.5&&std::abs(centsAt(4))<4.5,
                "studio grand F#1 keeps H2-H4 within +-4.5c without sub-mode-0 reactive cliff");
        }
        if(body==Body::parlorGrand&&midi==33){
          // Measured +5.5/+2.6c (stiff-string + bounded pull, down from +10.3/+7.4c).
          check(std::abs(centsAt(2))<6.5&&std::abs(centsAt(3))<6.5,
                "parlor grand A1 keeps H2-H3 within +-6.5c");
        }
      }
    }
    // Concert grand treble keeps pure Detune=0 intonation and realistic Detune=0.3 shimmer.
    const auto maxSplitWithin6Db=[&](const Take& t,int midi){
      const double f0=440*std::pow(2.,(midi-69)/12.);
      const double mainHz=stereoPitch(t,f0,.1,1.4,80);
      constexpr double span=20.,step=.15;
      const int bins=static_cast<int>(std::lround(2*span/step))+1;
      std::vector<double> mags(bins);
      double peakDb=-400.;int mainIdx=bins/2;
      for(int j=0;j<bins;++j){
        const double off=-span+j*step;
        mags[j]=stereoTone(t,mainHz*std::pow(2.,off/1200),.1,1.4);
        if(mags[j]>peakDb){peakDb=mags[j];mainIdx=j;}
      }
      double maxSep=0.;
      for(int j=1;j+1<bins;++j){
        if(mags[j]>mags[j-1]&&mags[j]>mags[j+1]&&mags[j]>=peakDb-6.){
          maxSep=std::max(maxSep,std::abs(j-mainIdx)*step);
        }
      }
      return maxSep;
    };
    for(double det:{0.,.3}){
      Controls c=bare();c.body=Body::concertGrand;c.stretch=1;c.detune=static_cast<float>(det);c.age=0;c.mechanics=0;
      std::fill_n(c.mic,keyra::model::micCount,0.f);c.mic[keyra::model::micClose]=1.f;
      if(det==0.){
        for(int midi:{107,108}){
          const int k=keyOf(midi);
          b.start(c);piano.holdDamper(k,true);piano.strike(k,100/127.f);b.run(1.45);
          check(b.take.finite(),"concert treble Detune=0 render is finite");
          check(maxSplitWithin6Db(b.take,midi)<1.5,"concert B7/C8 have no >=1.5c secondary split within -6 dB at Detune=0");
        }
      }else{
        for(int midi:{96,103,107,108}){
          const int k=keyOf(midi);
          b.start(c);piano.holdDamper(k,true);piano.strike(k,100/127.f);b.run(1.45);
          check(b.take.finite(),"concert treble Detune=0.3 render is finite");
          // Measured 1.4..2.2c at Detune=0.3: keep audible shimmer without 3.5..5.7c over-splitting.
          const double split=maxSplitWithin6Db(b.take,midi);
          check(split>=.5&&split<2.6,"concert C7/G7/B7/C8 keep 0.5..2.6c shimmer within -6 dB at Detune=0.3");
        }
      }
    }
  }
  {
    // Phase 1 sound-making refinements: smoothed Concert Grand low-mid board
    // response, crisp treble air, tapered treble keybed thump, and register-ordered dampers.
    Controls c=bare();c.body=Body::concertGrand;c.mechanics=0;
    b.start(c);piano.holdDamper(keyOf(89),true);piano.strike(keyOf(89),.75f);b.run(.25);
    const double hiAir=b.take.above(6400,0,.08);
    check(b.take.finite()&&hiAir>-55.,"Concert Grand F6 keeps clean >6.4 kHz air on attack");
    b.start(c);piano.strike(keyOf(96),.8f);b.run(.15);
    const double c7Low=b.take.db(0,.08)-b.take.above(280,0,.08);
    check(b.take.finite()&&c7Low<25.,"Concert Grand C7 keeps low-mid keybed rim thump bounded");
    const auto dampDrop=[&](int midi){
      b.start(c);piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),.7f);b.run(.25);
      piano.holdDamper(keyOf(midi),false);b.run(.15);
      return b.take.db(.05,.20)-b.take.db(.28,.38);
    };
    const double a1Drop=dampDrop(33),f5Drop=dampDrop(77);
    check(f5Drop>a1Drop,"treble dampers seat more briskly than bass dampers");
  }
  {
    // Strike-time mechanics (hammer felt impact, shank knock, catch, capo knock)
    // scale cleanly from 0% (0) through 40% default (1.0x) to 100% max (3.0x).
    const auto isolatedStrike=[&](float mech,int midi){
      const auto runOne=[&](float m){
        Controls c=bare();c.body=Body::concertGrand;c.mechanics=m;
        b.start(c);piano.holdDamper(keyOf(midi),true);piano.strike(keyOf(midi),.85f);b.run(.10);
        return b.take;
      };
      Take on=runOne(mech),off=runOne(0.f);
      for(std::size_t i=0;i<on.left.size();++i){on.left[i]-=off.left[i];on.right[i]-=off.right[i];}
      return on;
    };
    const Take c4Def=isolatedStrike(keyra::defaultMechanicsGain,60);
    const Take c4Max=isolatedStrike(keyra::maximumMechanicsGain,60);
    const Take e7Def=isolatedStrike(keyra::defaultMechanicsGain,100);
    const Take e7Max=isolatedStrike(keyra::maximumMechanicsGain,100);
    const double c4DefDb=c4Def.db(0,.05),c4MaxDb=c4Max.db(0,.05);
    const double e7DefDb=e7Def.db(0,.05),e7MaxDb=e7Max.db(0,.05);
    std::cout<<"Strike mechanics vs 0%: C4 default "<<c4DefDb<<" dB, max "<<c4MaxDb<<" dB; E7 default "<<e7DefDb<<" dB, max "<<e7MaxDb<<" dB\n";
    check(c4Def.finite()&&c4Max.finite()&&e7Def.finite()&&e7Max.finite(),"strike mechanics renders stay finite");
    check(c4DefDb>-80.&&e7DefDb>-80.,"default Mechanics adds measurable hammer felt/shank/catch/capo attack");
    check(std::abs((c4MaxDb-c4DefDb)-9.54)<1.5&&std::abs((e7MaxDb-e7DefDb)-9.54)<1.5,
          "maximum Mechanics scales strike mechanics +6 dB to +9.5 dB over default");
  }
  std::cout<<"piano_model_failures="<<failures<<'\n';
  return failures?1:0;
}
