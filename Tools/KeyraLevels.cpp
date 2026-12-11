// Keyra's levels on Reason's channel meter, the scale the portfolio's newer
// instruments are calibrated on (Aculele's Tools/ReasonMeter.h): the RMS over
// a sliding 300 ms window of the louder channel, read 12 dB up, so 0 VU is
// -12 dBFS RMS (Reason's VU offset as its users report it; the manual gives
// no default).
//
//   KeyraLevels --report [--jobs N]   every piano's and factory preset's
//                                     readings, each piano's correction and
//                                     how even its keys are
//   KeyraLevels --check [--jobs N]    the audio-tier test Keyra.Levels
//   KeyraLevels --write-keys Source/DSP/KeyVoicing.h [--jobs N]
//                                     the scale's voicing, below
//
// Playing is at 48 kHz in 256-sample blocks, through the plug-in's velocity
// response and strike variation, each event alone in a 1.5 s slot and held
// 0.8 s without pedal, with the output stage's latency compensated:
//  - typical playing: single notes every fourth semitone from A0 to A7 and
//    eight chords, four around middle C and four for two hands, at
//    velocities 70, 90 and 110. Its reading is the median over events of
//    each event's highest reading.
//  - the loudest chords: the same chords at velocity 127, five rounds of
//    them, read as the highest of their readings and the output's sample
//    peak, and against five rounds at velocity 110.
//  - the loudest single notes: the same single notes at velocity 127,
//    against them at 110.
//
// A piano's calibration reads its default sound 20 dB down, below the output
// stage, and adds the 20 dB back; the factor --report prints brings it to
// targetVu at the default Output (KeyraEngine.cpp's pascalScale). A preset
// has no level of its own: its microphone pairs' levels set how loud it
// plays, and the check holds each within presetWindowDb of the target. The
// stereo output has a separate -1.5 dBFS sample ceiling.
//
// The scale's voicing. A board answers each key's partials in its own way, so
// through the microphones a key comes out several dB over or under its
// neighbours (2.1.0: 2.2 dB between neighbours on average and up to 8 dB,
// where the Salamander grand's keys, recorded every minor third, lie within
// 1.5 dB of the curve through them). A technician voices that even by ear;
// here it is measured, through the model below the engine at its default
// controls: each key alone at keyVelocity, the second after the blow, as each
// pair of each piano hears its strings (the key's sound less what the blow
// alone knocks out of the frame, which no voicing reaches). The mean square
// over both channels is the key's level in a pair; the mean product of two
// pairs' signals says how they add in a mix, where pairs meet as waves. The
// even scale of a pair is the curve through its keys' levels: the median of
// five, then a line fitted about each key with weights falling off over
// evenSpread keys (PianoModel.cpp, evenScale). --write-keys writes KeyVoicing.h: each key's levels and
// products against the close pair's even scale, and each pair's even scale
// against it, from which the model's mix pulls each key onto the even scale
// of the pairs that are up. Each pair's scale keeps its own course through
// the keys at the close pair's level without the room, on average over the
// keys: the model balances its pairs on the board's modes alone, and what
// the bridge radiates beside them adds 0.2 dB to the concert grand's close
// pair and up to 1.3 dB to the others (2.10.0), which took the distant pair
// 2.6 dB over the close one in Keyra.Engine's chord. After any change to the model's sound, write it
// again: --check plays every key, voiced, through each pair alone and
// through two mixes (keyMixes), and fails when a key is more than keyWindowDb
// off the curve through its neighbours. With the table fresh (2.10.0) the
// furthest key is 1.1 dB off, the concert grand's C8 through the close pair,
// where the knock is a good part of a key's sound; the others lie within
// 1.0 dB. A stale table leaves keys 3 dB and more off.
// The softest blows. A slow hammer leaves little but the fundamental, and a
// key voiced even at keyVelocity is not even there: 3.2.0's softest blows lay
// 1.1 to 1.5 dB (rms) off the curve through their neighbours through Close,
// single keys 3.5 to 5.7 dB, where its blows from velocity 56 up lay 0.4 dB
// off. So each pair's keys are measured again at softVelocity, strings alone
// and dry as above: keySoft holds their levels and products as keyHeard
// does, and with the pulls above the model finds the even scale through
// what its mix hears of the softest blows and a second pull that brings
// each key onto it as the hammer slows (PianoModel.cpp, mixMics and
// softnessOf). It moves no level over the keys, only a key against its
// neighbours. --check plays the softest blows too, voiced, strings alone.
// A sustained pickup null can need a large pull even though the first arrival
// is already strong. Measure the part of the blow before the settled window
// separately, and use the smaller pull there only when the settled gain
// introduces an outlying attack.
#include "DSP/KeyraEngine.h"
#include "DSP/KeyraPresets.h"
#include "DSP/KeyVoicing.h"
#include "DSP/OutputStage.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {
constexpr double rate=48000,slotSeconds=1.5,holdSeconds=.8,vuOffsetDb=12,targetVu=-9,belowDb=20,presetWindowDb=2;
constexpr int block=256;
struct Event {std::vector<int> notes;int velocity;};
const std::vector<std::vector<int>> chords{
  {60,64,67},{60,65,69},{59,62,67},{57,60,64},
  {48,55,64,67,72},{41,53,57,60,65},{43,55,59,62,67},{45,52,57,60,64}};
constexpr int singles=22,velocities[]{70,90,110};
std::vector<Event> singleNotes(int velocity){
  std::vector<Event> events;
  for(int i=0;i<singles;++i)events.push_back({{21+4*i},velocity});
  return events;
}
std::vector<Event> typicalPlaying(){
  std::vector<Event> events;
  for(int velocity:velocities){
    for(auto& note:singleNotes(velocity))events.push_back(std::move(note));
    for(const auto& chord:chords)events.push_back({chord,velocity});
  }
  return events;
}
// The chords at one velocity, five rounds of them: every strike lands at its
// own spread (touchSpreadDb), and through the output stage's limiter the
// loudest chords differ little, so one round's draws could decide the
// step's sign.
constexpr int rounds=5;
std::vector<Event> chordRounds(int velocity){
  std::vector<Event> events;
  for(int round=0;round<rounds;++round)for(const auto& chord:chords)events.push_back({chord,velocity});
  return events;
}

struct Reading {std::vector<double> events;double peakDbfs=-300;bool finite=true;};
// Each event's highest reading on the meter, and the output's sample peak.
Reading play(const keyra::Parameters& parameters,const std::vector<Event>& events){
  const auto slot=static_cast<long long>(slotSeconds*rate),hold=static_cast<long long>(holdSeconds*rate);
  keyra::Engine engine(rate);engine.setParameters(parameters);
  // Starts the smoothed Output at its setting rather than the default's.
  engine.reset();
  const long long latency=engine.outputLatencySamples(),total=slot*static_cast<long long>(events.size());
  const long long length=total+latency;
  std::vector<float> left(static_cast<std::size_t>(length)),right(left.size());
  for(long long done=0;done<length;){
    // Events land on their exact frame: blocks end at the next one.
    long long next=std::min(length,done+block);
    const auto index=static_cast<std::size_t>(done/slot);
    if(index<events.size()){
      const long long at=static_cast<long long>(index)*slot,off=at+hold;
      if(done==at)for(int note:events[index].notes)engine.noteOn(note,events[index].velocity/127.f);
      if(done==off)for(int note:events[index].notes)engine.noteOff(note);
      next=std::min(next,done<off?off:at+slot);
    }
    engine.process(left.data()+done,right.data()+done,static_cast<int>(next-done));
    done=next;
  }
  Reading result;
  const auto window=static_cast<long long>(.3*rate);
  double sumLeft=0,sumRight=0,peak=0,highest=-300;
  for(long long i=0;i<total;++i){
    const auto at=static_cast<std::size_t>(i+latency);
    if(!std::isfinite(left[at])||!std::isfinite(right[at]))result.finite=false;
    sumLeft+=static_cast<double>(left[at])*left[at];sumRight+=static_cast<double>(right[at])*right[at];
    if(i>=window){
      const auto gone=at-static_cast<std::size_t>(window);
      sumLeft-=static_cast<double>(left[gone])*left[gone];sumRight-=static_cast<double>(right[gone])*right[gone];
    }
    const double meanSquare=std::max(std::max(sumLeft,sumRight)/static_cast<double>(window),1e-30);
    highest=std::max(highest,10*std::log10(meanSquare)+vuOffsetDb);
    peak=std::max({peak,static_cast<double>(std::abs(left[at])),static_cast<double>(std::abs(right[at]))});
    if((i+1)%slot==0){result.events.push_back(highest);highest=-300;}
  }
  result.peakDbfs=20*std::log10(std::max(peak,1e-15));
  return result;
}
double median(std::vector<double> x){
  std::sort(x.begin(),x.end());const auto n=x.size();
  return n%2?x[n/2]:.5*(x[n/2-1]+x[n/2]);
}
void parallel(std::size_t count,int jobs,const std::function<void(std::size_t)>& work){
  std::atomic<std::size_t> next{0};std::vector<std::thread> threads;
  for(int j=0;j<jobs;++j)threads.emplace_back([&]{for(std::size_t i=next++;i<count;i=next++)work(i);});
  for(auto& thread:threads)thread.join();
}

constexpr double keySeconds=1,keySkipSeconds=.02,keyWindowDb=2;
// The softest blows' window. With the table fresh (3.3.0) every pair alone
// has its furthest key within 1.6 dB and the mixes theirs within 2.0, but
// for the Studio grand's G#5 through all five pairs, 2.6 dB over: a mix's
// softest blows are put together from its pairs', each measured with its own
// pull and first arrival. Without the table single keys lie 3 to 9 dB off.
constexpr double softWindowDb=3;
// A boosted first arrival more than twice its neighbourhood's pressure is
// an outlier. Its two measured components are summed with their signs.
constexpr double attackOutlierDb=6;
constexpr float keyVelocity=keyra::model::voicedVelocity,softVelocity=keyra::model::softVoicedVelocity;
constexpr int keys=keyra::model::keyCount,pairs=keyra::model::micCount,bodies=keyra::model::bodyCount;
const char* const pairNames[pairs]{"close","xy","live","distant","tube"};
constexpr float keyMixes[][pairs]{{1,0,0,0,0},{0,1,0,0,0},{0,0,1,0,0},{0,0,0,1,0},{0,0,0,0,1},{.7f,.7f,.3f,0,0},{.4f,.4f,.7f,.4f,0},{.5f,.4f,.4f,.3f,.5f}};
constexpr int keyMixCount=static_cast<int>(sizeof(keyMixes)/sizeof(keyMixes[0]));
using KeyLevels=std::array<double,keys>;
// A key alone through a mix of the pairs, left then right; `pull` as
// Piano::pullKey takes it, and the room as the controls give it unless `dry`.
std::vector<float> keySound(keyra::model::Piano& piano,int body,const float* mix,int key,float pull,bool dry=false,
                            std::vector<float>* firstArrival=nullptr,float onsetRatio=1,float velocity=keyVelocity,float open=-1){
  keyra::model::Controls controls;controls.body=static_cast<keyra::model::Body>(body);
  std::copy(mix,mix+pairs,controls.mic);
  if(dry)controls.roomHeard=false;
  const int skip=static_cast<int>(keySkipSeconds*rate),frames=skip+static_cast<int>(keySeconds*rate);
  std::vector<float> left(static_cast<std::size_t>(frames)),right(left.size());
  piano.reset();piano.setControls(controls);piano.pullKey(key,pull,onsetRatio,open);
  piano.holdDamper(key,true);piano.strike(key,velocity);
  for(int done=0;done<frames;done+=block)piano.process(left.data()+done,right.data()+done,std::min(block,frames-done));
  piano.pullKey(key,-1);
  if(firstArrival){
    firstArrival->assign(left.begin(),left.begin()+skip);
    firstArrival->insert(firstArrival->end(),right.begin(),right.begin()+skip);
  }
  left.erase(left.begin(),left.begin()+skip);
  left.insert(left.end(),right.begin()+skip,right.end());
  return left;
}
double meanProduct(const std::vector<float>& a,const std::vector<float>& b){
  double sum=0;
  for(std::size_t i=0;i<a.size();++i)sum+=static_cast<double>(a[i])*b[i];
  return sum/static_cast<double>(a.size());
}
double decibels(double power){return 10*std::log10(std::max(power,1e-30));}
KeyLevels evenScale(const KeyLevels& level){
  KeyLevels curve{};
  keyra::model::evenScale(level.data(),curve.data());
  return curve;
}
// How far the furthest key is off the curve through the keys, and the mean
// step from a key to the next.
struct Evenness {double furthest=0,step=0;int key=0;};
Evenness evenness(const KeyLevels& level){
  const KeyLevels even=evenScale(level);
  Evenness result;
  for(int k=0;k<keys;++k){
    const auto at=static_cast<std::size_t>(k);
    if(std::abs(level[at]-even[at])>std::abs(result.furthest)){result.furthest=level[at]-even[at];result.key=k;}
    if(k)result.step+=std::abs(level[at]-level[at-1])/(keys-1);
  }
  return result;
}
// A piano's table: every key's pair products (close-close, close-xy, ...
// distant-distant) and each pair's even scale, both against the close pair's
// even scale; and how even its unvoiced keys were through each pair.
constexpr int products=pairs*(pairs+1)/2;
struct Voicing {
  std::array<std::array<double,products>,keys> heard{};
  std::array<std::array<double,pairs>,keys> even{};
  std::array<std::array<double,products>,keys> soft{};
  std::array<KeyLevels,pairs> attackRatio{},unshapedPower{};
  Evenness unvoiced[pairs],softUnvoiced[pairs];
};
// A key's strings alone through one of keyMixes, dry: its sound less what the blow
// knocks out of the frame.
std::vector<float> stringsAlone(keyra::model::Piano& piano,int body,int mix,int key,float pull,float velocity,float onsetRatio=1,float open=-1){
  auto sound=keySound(piano,body,keyMixes[mix],key,pull,true,nullptr,onsetRatio,velocity,open);
  const auto knock=keySound(piano,body,keyMixes[mix],key,0,true,nullptr,1,velocity);
  for(std::size_t i=0;i<knock.size();++i)sound[i]-=knock[i];
  return sound;
}
// An arrival reaches the body and room during the 20 ms excluded from
// the held measurement, then continues to ring inside that measurement.
// Keep the chosen initial pull, and solve the actual held-window energy
// for the settled pull. Both components include the same receiver history.
void matchHeldEnergy(std::vector<float>& strings,const std::vector<float>& knock,
                     std::vector<float>& settled,double& onsetRatio){
  double sustainedPower=0,cross=0,initialPower=0,target=0;
  for(std::size_t i=0;i<strings.size();++i){
    settled[i]-=knock[i];
    const double full=strings[i],s=settled[i],arrival=full-s;
    sustainedPower+=s*s;cross+=s*arrival;initialPower+=arrival*arrival;target+=full*full;
  }
  // In units of the original steady pull, find g such that
  // ||g * settled + onsetRatio * arrival||^2 = ||strings||^2.
  const double linear=onsetRatio*cross;
  const double determinant=linear*linear+sustainedPower*(target-onsetRatio*onsetRatio*initialPower);
  if(sustainedPower>0&&determinant>=0){
    const double gain=(std::sqrt(determinant)-linear)/sustainedPower;
    if(gain>0)onsetRatio/=gain;
  }
  // This is what a unit settled pull now gives the receiver, including
  // its taper. Its products with the other pairs determine blended levels.
  for(std::size_t i=0;i<strings.size();++i)
    strings[i]=static_cast<float>(settled[i]+onsetRatio*(strings[i]-settled[i]));
}
struct FirstArrival {
  std::vector<float> strings,knock;
  double peak(double pull) const {
    double result=0;
    for(std::size_t i=0;i<strings.size();++i)
      result=std::max(result,std::abs(pull*strings[i]+knock[i]));
    return result;
  }
  // Every sample in either channel bounds the pulls for which
  // -pressure <= pull * strings + knock <= pressure. Intersect the
  // intervals and choose the pull closest to the settled voicing.
  double largestPull(double pressure,double settled) const {
    double low=0,high=settled;
    for(std::size_t i=0;i<strings.size();++i){
      const double s=strings[i],k=knock[i];
      if(s==0){if(std::abs(k)>pressure)return -1;continue;}
      const double a=(-pressure-k)/s,b=(pressure-k)/s;
      low=std::max(low,std::min(a,b));high=std::min(high,std::max(a,b));
      if(low>high)return -1;
    }
    return high;
  }
  double pullAt(double target,double settled,double peakAtSettled) const {
    double best=largestPull(target,settled);
    if(best>=0)return best;
    // A knock cannot be scaled with the strings. If the target is
    // unreachable, find the quietest attainable peak, keeping the
    // settled pull wherever several pulls give that peak.
    double low=target,high=peakAtSettled;
    best=settled;
    for(int i=0;i<28;++i){
      const double mid=.5*(low+high),pull=largestPull(mid,settled);
      if(pull<0)low=mid;else{high=mid;best=pull;}
    }
    return best;
  }
};
Voicing voice(int body){
  keyra::model::Piano piano;piano.prepare(rate);
  Voicing voicing;
  std::array<KeyLevels,pairs> level{};
  std::array<std::array<FirstArrival,keys>,pairs> first;
  // Each pair is measured without the room, so the voicing holds at every
  // Room.
  for(int key=0;key<keys;++key){
    std::vector<float> strings[pairs];
    for(int pair=0;pair<pairs;++pair){
      FirstArrival& arrival=first[pair][key];
      strings[pair]=keySound(piano,body,keyMixes[pair],key,1,true,&arrival.strings);
      const auto knock=keySound(piano,body,keyMixes[pair],key,0,true,&arrival.knock);
      for(std::size_t i=0;i<arrival.strings.size();++i)arrival.strings[i]-=arrival.knock[i];
      for(std::size_t i=0;i<knock.size();++i)strings[pair][i]-=knock[i];
    }
    std::size_t at=0;
    for(int a=0;a<pairs;++a)for(int b=a;b<pairs;++b)voicing.heard[static_cast<std::size_t>(key)][at++]=meanProduct(strings[a],strings[b]);
    for(int pair=0;pair<pairs;++pair)
      level[static_cast<std::size_t>(pair)][static_cast<std::size_t>(key)]=decibels(meanProduct(strings[pair],strings[pair]));
  }
  std::array<KeyLevels,pairs> even{};
  for(int pair=0;pair<pairs;++pair){
    even[static_cast<std::size_t>(pair)]=evenScale(level[static_cast<std::size_t>(pair)]);
    voicing.unvoiced[pair]=evenness(level[static_cast<std::size_t>(pair)]);
  }
  // Each pair keeps its own scale through the keys, at the close pair's
  // level on average. The room comes on top, as the pair sends to it.
  constexpr std::size_t balanceFirst=15,balanceLast=64;
  double offset[pairs]{};
  for(std::size_t pair=0;pair<pairs;++pair)for(std::size_t key=balanceFirst;key<balanceLast;++key)
    offset[pair]+=(even[pair][key]-even[0][key])/(balanceLast-balanceFirst);
  for(std::size_t key=0;key<keys;++key){
    const double close=std::pow(10.,even[0][key]/10);
    for(double& product:voicing.heard[key])product/=close;
    for(std::size_t pair=0;pair<pairs;++pair)voicing.even[key][pair]=std::pow(10.,(even[pair][key]-even[0][key]-offset[pair])/10);
  }
  for(int pair=0;pair<pairs;++pair){
    KeyLevels pull{},peak{},arrivals{};
    for(int key=0;key<keys;++key){
      const double gain=even[pair][key]-offset[pair]-level[pair][key]+keyra::model::scaleTrimDb(key,body==static_cast<int>(keyra::model::Body::upright));
      pull[key]=std::pow(10.,gain/20);
      peak[key]=first[pair][key].peak(pull[key]);
      arrivals[key]=decibels(peak[key]*peak[key]);
    }
    const KeyLevels target=evenScale(arrivals);
    for(int key=0;key<keys;++key){
      const double excess=arrivals[key]-target[key];
      voicing.attackRatio[pair][key]=1;
      if(pull[key]>1&&excess>attackOutlierDb){
        const double pressure=std::pow(10.,target[key]/20);
        voicing.attackRatio[pair][key]=first[pair][key].pullAt(pressure,pull[key],peak[key])/pull[key];
      }
    }
  }
  for(int key=0;key<keys;++key){
    bool affected=false;
    for(int pair=0;pair<pairs;++pair)affected|=voicing.attackRatio[pair][key]<1;
    if(!affected)continue;
    std::array<std::vector<float>,pairs> strings;
    const double close=std::pow(10.,even[0][key]/10);
    for(int pair=0;pair<pairs;++pair){
      auto& full=strings[pair];
      full=keySound(piano,body,keyMixes[pair],key,1,true);
      const auto knock=keySound(piano,body,keyMixes[pair],key,0,true);
      for(std::size_t i=0;i<full.size();++i)full[i]-=knock[i];
      double& ratio=voicing.attackRatio[pair][key];
      if(ratio<1){
        voicing.unshapedPower[pair][key]=meanProduct(full,full)/close;
        auto settled=keySound(piano,body,keyMixes[pair],key,1,true,nullptr,0);
        matchHeldEnergy(full,knock,settled,ratio);
      }
    }
    std::size_t at=0;
    for(int a=0;a<pairs;++a)for(int b=a;b<pairs;++b)
      voicing.heard[key][at++]=meanProduct(strings[a],strings[b])/close;
  }
  // The softest blows as each pair hears them voiced by the table above:
  // with its pull and its first arrival's, and with the close pair's pull
  // on the open strings, which the model keeps whatever pairs are up
  // (mixMics, standardVoicing). A top key's softest blow leaves as much in
  // the open strings beside it as in its own, and measured with the pair's
  // pull on both, a key in a pair's null (the parlor grand's A#7 through
  // the tube microphone, pulled 14 dB) read 4.8 dB over what it plays. The
  // products are written per unit pull, as keyHeard's are.
  std::array<KeyLevels,pairs> softVoiced{};
  const bool upright=body==static_cast<int>(keyra::model::Body::upright);
  for(int key=0;key<keys;++key){
    const double close=std::pow(10.,even[0][key]/10),trim=std::pow(10.,keyra::model::scaleTrimDb(key,upright)/20);
    const double openPower=voicing.unshapedPower[0][key]>0?voicing.unshapedPower[0][key]:voicing.heard[key][0];
    const auto open=static_cast<float>(std::sqrt(voicing.even[key][0]/openPower));
    std::vector<float> strings[pairs];double pull[pairs];
    for(int pair=0;pair<pairs;++pair){
      pull[pair]=std::sqrt(voicing.even[key][pair]/voicing.heard[key][static_cast<std::size_t>(pair*pairs-pair*(pair-1)/2)]);
      strings[pair]=stringsAlone(piano,body,pair,key,static_cast<float>(pull[pair]*trim),softVelocity,
                                 static_cast<float>(voicing.attackRatio[pair][key]),open);
    }
    std::size_t at=0;
    for(int a=0;a<pairs;++a)for(int b=a;b<pairs;++b){
      if(a==b)softVoiced[a][key]=decibels(meanProduct(strings[a],strings[a])/close);
      voicing.soft[key][at++]=meanProduct(strings[a],strings[b])/(pull[a]*pull[b]*close);
    }
  }
  for(int pair=0;pair<pairs;++pair)voicing.softUnvoiced[pair]=evenness(softVoiced[pair]);
  return voicing;
}
int writeKeys(const char* path,int jobs){
  std::vector<Voicing> all(bodies);
  parallel(all.size(),jobs,[&](std::size_t body){all[body]=voice(static_cast<int>(body));});
  std::FILE* file=std::fopen(path,"w");
  if(!file){std::fprintf(stderr,"Cannot write %s\n",path);return 1;}
  std::fprintf(file,"// Written by KeyraLevels --write-keys (Tools/KeyraLevels.cpp, which says what\n"
                    "// is measured); never edit by hand.\n#pragma once\n#include <array>\nnamespace keyra { namespace model {\n"
                    "// [body][key]: what the key's strings give the pairs close, xy, live,\n"
                    "// distant and tube, alone and two together (close-close, close-xy, ...\n"
                    "// close-tube, xy-xy, ... tube-tube), against the close pair's even\n"
                    "// scale at the key.\n"
                    "constexpr float keyHeard[%d][%d][%d]{\n",bodies,keys,products);
  for(std::size_t body=0;body<all.size();++body){
    std::fprintf(file,"  { // %s\n",keyra::bodyNames[body]);
    for(const auto& key:all[body].heard){
      std::fprintf(file,"    {");
      for(double product:key)std::fprintf(file,"%.4g,",product);
      std::fprintf(file,"},\n");
    }
    std::fprintf(file,"  },\n");
  }
  std::fprintf(file,"};\n// [body][key]: each pair's even scale against the close pair's, at the close\n"
                    "// pair's level without the room on average over the keys.\n"
                    "constexpr float keyEven[%d][%d][%d]{\n",bodies,keys,pairs);
  for(std::size_t body=0;body<all.size();++body){
    std::fprintf(file,"  { // %s\n",keyra::bodyNames[body]);
    for(const auto& key:all[body].even){
      std::fprintf(file,"    {");
      for(double scale:key)std::fprintf(file,"%.4g,",scale);
      std::fprintf(file,"},\n");
    }
    std::fprintf(file,"  },\n");
    for(int pair=0;pair<pairs;++pair){
      const Evenness& e=all[body].unvoiced[pair];
      std::printf("%-14s %-8s unvoiced: furthest key (MIDI %d) %+.2f dB off the even scale, %.2f dB from key to key\n",
                  keyra::bodyNames[body],pairNames[pair],e.key+21,e.furthest,e.step);
    }
  }
  std::fprintf(file,"};\n// [body][key]: as keyHeard, at the softest blow.\n"
                    "constexpr float keySoft[%d][%d][%d]{\n",bodies,keys,products);
  for(std::size_t body=0;body<all.size();++body){
    std::fprintf(file,"  { // %s\n",keyra::bodyNames[body]);
    for(const auto& key:all[body].soft){
      std::fprintf(file,"    {");
      for(double product:key)std::fprintf(file,"%.4g,",product);
      std::fprintf(file,"},\n");
    }
    std::fprintf(file,"  },\n");
    for(int pair=0;pair<pairs;++pair){
      const Evenness& e=all[body].softUnvoiced[pair];
      std::printf("%-14s %-8s softest blows before their voicing: furthest key (MIDI %d) %+.2f dB off the even scale, %.2f dB from key to key\n",
                  keyra::bodyNames[body],pairNames[pair],e.key+21,e.furthest,e.step);
    }
  }
  std::size_t corrections=0;
  for(const auto& body:all)for(const auto& pair:body.attackRatio)
    corrections+=static_cast<std::size_t>(std::count_if(pair.begin(),pair.end(),[](double ratio){return ratio<1;}));
  std::fprintf(file,"};\n// On the first arrival only, this fraction of the settled microphone pull.\n"
                    "// The unshaped power keeps the sympathetic bridge reference independent of this correction.\n"
                    "struct KeyAttackPullRatio { int body,key,mic; float ratio,unshapedPower; };\n"
                    "constexpr std::array<KeyAttackPullRatio,%zu> keyAttackPullRatios{{\n",corrections);
  for(int body=0;body<bodies;++body)for(int key=0;key<keys;++key)for(int pair=0;pair<pairs;++pair){
    const double ratio=all[body].attackRatio[pair][key];
    if(ratio<1)std::fprintf(file,"  {%d,%d,%d,%#.8gf,%#.4gf},\n",body,key,pair,ratio,all[body].unshapedPower[pair][key]);
  }
  std::fprintf(file,"}};\n}}\n");
  return std::fclose(file)==0?0:1;
}
// Every key of every piano, voiced, through each of keyMixes: its whole
// sound at keyVelocity, and at softVelocity its strings alone, where the
// knock, which no voicing reaches, is a good part of a top key's sound.
std::vector<Evenness> voicedScales(int jobs,bool softest){
  std::vector<Evenness> all(static_cast<std::size_t>(bodies*keyMixCount));
  parallel(all.size(),jobs,[&](std::size_t task){
    const int body=static_cast<int>(task)/keyMixCount,mix=static_cast<int>(task)%keyMixCount;
    keyra::model::Piano piano;piano.prepare(rate);
    KeyLevels level{};
    for(int key=0;key<keys;++key){
      const auto sound=softest?stringsAlone(piano,body,mix,key,-1,softVelocity):keySound(piano,body,keyMixes[mix],key,-1,true);
      level[static_cast<std::size_t>(key)]=decibels(meanProduct(sound,sound));
    }
    all[task]=evenness(level);
  });
  return all;
}

int run(int jobs,bool check){
  const auto& presets=keyra::factoryPresets;
  constexpr std::size_t pianos=keyra::model::bodyCount;
  const auto typicalEvents=typicalPlaying(),loudestEvents=chordRounds(127),strongEvents=chordRounds(110);
  const auto loudestNotes=singleNotes(127),strongNotes=singleNotes(110);
  // Each piano's default sound below the output stage, then each factory
  // program's typical playing, fortissimo and strong chords and singles.
  constexpr std::size_t perPreset=5;
  const std::size_t count=pianos+perPreset*presets.size();
  std::vector<Reading> readings(count);
  parallel(count,jobs,[&](std::size_t task){
    if(task<pianos){
      keyra::Parameters parameters;parameters.body=static_cast<keyra::model::Body>(task);
      parameters.gain*=static_cast<float>(std::pow(10.,-belowDb/20));
      readings[task]=play(parameters,typicalEvents);
      return;
    }
    const std::size_t preset=(task-pianos)/perPreset,kind=(task-pianos)%perPreset;
    const auto parameters=keyra::withPreset(keyra::Parameters{},presets[preset]);
    const std::vector<Event>* events[perPreset]{&typicalEvents,&loudestEvents,&strongEvents,&loudestNotes,&strongNotes};
    readings[task]=play(parameters,*events[kind]);
  });

  int failures=0;
  const auto expect=[&failures](bool ok,const char* what,const char* message,double value){
    if(ok)return;
    std::printf("FAIL %s: %s (%.2f)\n",what,message,value);++failures;
  };
  if(std::any_of(readings.begin(),readings.end(),[](const Reading& r){return !r.finite;})){
    std::fprintf(stderr,"Nonfinite samples in factory level capture\n");
    return 1;
  }
  const double peakCeilingDbfs = 20 * std::log10(protocodus::OutputStage<2>::kCeiling) + .00001;
  for(std::size_t piano=0;piano<pianos;++piano){
    const double reading=median(readings[piano].events)+belowDb;
    std::printf("%-14s default sound %6.2f VU; pascalScale x%.5f (%+.2f dB) for %.0f VU\n",keyra::bodyNames[piano],
                reading,std::pow(10.,(targetVu-reading)/20),targetVu-reading,targetVu);
    expect(std::abs(reading-targetVu)<=.5,keyra::bodyNames[piano],"its default sound is not at the target",reading);
  }
  // The median step from velocity 110 to 127, event by event, and the least.
  const auto stepOf=[](const Reading& loudest,const Reading& strong){
    std::vector<double> steps;
    for(std::size_t k=0;k<loudest.events.size();++k)steps.push_back(loudest.events[k]-strong.events[k]);
    return std::make_pair(median(steps),*std::min_element(steps.begin(),steps.end()));
  };
  for(std::size_t preset=0;preset<presets.size();++preset){
    const Reading* r=&readings[pianos+perPreset*preset];
    const auto& typical=r[0];const auto& loudest=r[1];const auto& strong=r[2];
    const double reading=median(typical.events);
    const double loud=*std::max_element(loudest.events.begin(),loudest.events.end());
    const auto [step,least]=stepOf(loudest,strong);
    const double noteStep=stepOf(r[3],r[4]).first;
    const double peak=std::max({typical.peakDbfs,loudest.peakDbfs,strong.peakDbfs,r[3].peakDbfs,r[4].peakDbfs});
    std::printf("%-18s typical %6.2f VU  loudest chords %6.2f VU  velocity 110 to 127 %+.2f dB (least %+.2f), "
                "single notes %+.2f dB  peak %6.2f dBFS\n",presets[preset].name,reading,loud,step,least,noteStep,peak);
    const char* name=presets[preset].name;
    expect(std::abs(reading-targetVu)<=presetWindowDb,name,"typical playing is not near the target",reading);
    expect(noteStep>0,name,"the single notes at velocity 127 are no louder than at 110",noteStep);
    expect(step>0,name,"the chords at velocity 127 are no louder than at 110",step);
    expect(peak<=peakCeilingDbfs,name,"a sample passes the ceiling",peak);
  }
  for(const bool softest:{false,true}){
    const auto scales=voicedScales(jobs,softest);
    for(int body=0;body<bodies;++body)for(int mix=0;mix<keyMixCount;++mix){
      const Evenness& e=scales[static_cast<std::size_t>(body*keyMixCount+mix)];
      char what[112];
      std::snprintf(what,sizeof(what),"%s, pairs %g %g %g %g %g%s",keyra::bodyNames[static_cast<std::size_t>(body)],
                    keyMixes[mix][0],keyMixes[mix][1],keyMixes[mix][2],keyMixes[mix][3],keyMixes[mix][4],softest?", softest blows":"");
      std::printf("%-52s furthest key (MIDI %d) %+.2f dB off the even scale, %.2f dB from key to key\n",what,e.key+21,e.furthest,e.step);
      expect(std::abs(e.furthest)<=(softest?softWindowDb:keyWindowDb),what,"a key is off the even scale; write KeyVoicing.h again (--write-keys)",e.furthest);
    }
  }
  if(!check)return 0;
  if(failures==0)std::printf("Keyra levels: all checks passed\n");
  return failures==0?0:1;
}
}

int main(int argc,char** argv){
  int jobs=static_cast<int>(std::max(1u,std::thread::hardware_concurrency()));
  const bool check=argc>=2&&!std::strcmp(argv[1],"--check");
  const bool write=argc>=3&&!std::strcmp(argv[1],"--write-keys");
  bool known=check||write||(argc>=2&&!std::strcmp(argv[1],"--report"));
  for(int i=write?3:2;known&&i<argc;++i){
    if(!std::strcmp(argv[i],"--jobs")&&i+1<argc){
      const char* start=argv[++i];
      const char* end=start+std::strlen(start);
      const auto parsed=std::from_chars(start,end,jobs);
      known=parsed.ec==std::errc{}&&parsed.ptr==end;
      jobs=std::max(1,jobs);
    }
    else known=false;
  }
  if(!known){
    std::fprintf(stderr,"usage: KeyraLevels (--report | --check | --write-keys Source/DSP/KeyVoicing.h) [--jobs N]\n");
    return 2;
  }
  return write?writeKeys(argv[2],jobs):run(jobs,check);
}
