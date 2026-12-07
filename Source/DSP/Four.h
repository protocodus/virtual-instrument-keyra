#pragma once
#include <cstdint>
#include <cstring>
// Four floats abreast. The plug-in's compilers take a plain loop four floats
// at a time on their own; Reason's (the Jukebox SDK's) takes it one at a time
// unless the source says four, and a sounding piano cost about twice there
// what it costs here. Each lane does what the one-float loop did, in its
// order, so the sound is the same to the bit.
//
// Packed, and aligned as a float is: the Rack's allocator promises 8 bytes,
// and a member that asks for 16 is read there with an instruction that faults
// off a 16-byte boundary on x86 (Retra 0.7.0f1 on Reason's servers,
// 2026-11-11; never on arm64 or under Rosetta, so a Mac does not show it).
// A typedef with a lowered alignment is forgotten behind a reference by the
// SDK's Clang 15, so it is a struct. Nothing in the engine asks the heap for
// more than a double's alignment.
namespace keyra {
#if (defined(__clang__) || defined(__GNUC__)) && !defined(KEYRA_FORCE_SCALAR)
struct Four {
  typedef float Lanes __attribute__((vector_size(16)));
  Lanes v;
  static Four all(float x) noexcept {return {Lanes{x,x,x,x}};}
  static Four make(float a,float b,float c,float d) noexcept {return {Lanes{a,b,c,d}};}
  static Four at(const float* p) noexcept {Four f;__builtin_memcpy(&f,p,sizeof(f));return f;}
  void to(float* p) const noexcept {__builtin_memcpy(p,this,sizeof(*this));}
  float operator[](int lane) const noexcept {return v[lane];}
  void set(int lane,float x) noexcept {Lanes w=v;w[lane]=x;v=w;}
  Four operator+(Four o) const noexcept {return {v+o.v};}
  Four operator-(Four o) const noexcept {return {v-o.v};}
  Four operator*(Four o) const noexcept {return {v*o.v};}
  Four operator/(Four o) const noexcept {return {v/o.v};}
  Four& operator+=(Four o) noexcept {v=v+o.v;return *this;}
  static Four mulAdd(Four addend,Four a,Four b) noexcept {return {addend.v+a.v*b.v};}
  static Four mulSub(Four minuend,Four a,Four b) noexcept {return {minuend.v-a.v*b.v};}
  static void transpose4(Four& a,Four& b,Four& c,Four& d) noexcept {
    const Lanes av=a.v,bv=b.v,cv=c.v,dv=d.v;
#if defined(__clang__)
    const Lanes t0=__builtin_shufflevector(av,bv,0,4,1,5);
    const Lanes t1=__builtin_shufflevector(av,bv,2,6,3,7);
    const Lanes t2=__builtin_shufflevector(cv,dv,0,4,1,5);
    const Lanes t3=__builtin_shufflevector(cv,dv,2,6,3,7);
    a.v=__builtin_shufflevector(t0,t2,0,1,4,5);
    b.v=__builtin_shufflevector(t0,t2,2,3,6,7);
    c.v=__builtin_shufflevector(t1,t3,0,1,4,5);
    d.v=__builtin_shufflevector(t1,t3,2,3,6,7);
#else
    typedef std::int32_t I4 __attribute__((vector_size(16)));
    const Lanes t0=__builtin_shuffle(av,bv,I4{0,4,1,5});
    const Lanes t1=__builtin_shuffle(av,bv,I4{2,6,3,7});
    const Lanes t2=__builtin_shuffle(cv,dv,I4{0,4,1,5});
    const Lanes t3=__builtin_shuffle(cv,dv,I4{2,6,3,7});
    a.v=__builtin_shuffle(t0,t2,I4{0,1,4,5});
    b.v=__builtin_shuffle(t0,t2,I4{2,3,6,7});
    c.v=__builtin_shuffle(t1,t3,I4{0,1,4,5});
    d.v=__builtin_shuffle(t1,t3,I4{2,3,6,7});
#endif
  }
  static bool anyMagBitsExceed(Four a,Four b,Four c,Four d,std::uint32_t limitBits) noexcept {
    typedef std::uint32_t U4 __attribute__((vector_size(16)));
    typedef std::int32_t I4 __attribute__((vector_size(16)));
    const auto exceeded=[limitBits](Four x) noexcept {
      U4 u;
      __builtin_memcpy(&u,&x.v,sizeof(u));
      return (u&0x7fffffffu)>limitBits;
    };
    const I4 mask=exceeded(a)|exceeded(b)|exceeded(c)|exceeded(d);
    std::uint64_t lanes[2]{};
    __builtin_memcpy(lanes,&mask,sizeof(lanes));
    return (lanes[0]|lanes[1])!=0;
  }
  static Four flushTiny(Four x) noexcept {return flushBelow(x,all(1e-18f));}
  static Four flushBelow(Four x,Four thr) noexcept {
    typedef std::uint32_t U4 __attribute__((vector_size(16)));
    typedef std::int32_t I4 __attribute__((vector_size(16)));
    U4 u,t,mask;
    __builtin_memcpy(&u,&x.v,sizeof(u));
    __builtin_memcpy(&t,&thr.v,sizeof(t));
    const U4 mag=u&0x7fffffffu,tMag=t&0x7fffffffu;
    const I4 keep=(mag>tMag)&(mag<=0x7f800000u); // |x| > |thr| and not NaN (keeps +-Inf, matches scalar)
    __builtin_memcpy(&mask,&keep,sizeof(mask));
    u&=mask;
    Four out;
    __builtin_memcpy(&out.v,&u,sizeof(out.v));
    return out;
  }
} __attribute__((packed,aligned(4)));
#else
struct Four {
  float v[4];
  static Four all(float x) noexcept {return {{x,x,x,x}};}
  static Four make(float a,float b,float c,float d) noexcept {return {{a,b,c,d}};}
  static Four at(const float* p) noexcept {return {{p[0],p[1],p[2],p[3]}};}
  void to(float* p) const noexcept {p[0]=v[0];p[1]=v[1];p[2]=v[2];p[3]=v[3];}
  float operator[](int lane) const noexcept {return v[lane];}
  void set(int lane,float x) noexcept {v[lane]=x;}
  Four operator+(Four o) const noexcept {return {{v[0]+o.v[0],v[1]+o.v[1],v[2]+o.v[2],v[3]+o.v[3]}};}
  Four operator-(Four o) const noexcept {return {{v[0]-o.v[0],v[1]-o.v[1],v[2]-o.v[2],v[3]-o.v[3]}};}
  Four operator*(Four o) const noexcept {return {{v[0]*o.v[0],v[1]*o.v[1],v[2]*o.v[2],v[3]*o.v[3]}};}
  Four operator/(Four o) const noexcept {return {{v[0]/o.v[0],v[1]/o.v[1],v[2]/o.v[2],v[3]/o.v[3]}};}
  Four& operator+=(Four o) noexcept {*this=*this+o;return *this;}
  static Four mulAdd(Four addend,Four a,Four b) noexcept {
    return {{addend.v[0]+a.v[0]*b.v[0],addend.v[1]+a.v[1]*b.v[1],addend.v[2]+a.v[2]*b.v[2],addend.v[3]+a.v[3]*b.v[3]}};
  }
  static Four mulSub(Four minuend,Four a,Four b) noexcept {
    return {{minuend.v[0]-a.v[0]*b.v[0],minuend.v[1]-a.v[1]*b.v[1],minuend.v[2]-a.v[2]*b.v[2],minuend.v[3]-a.v[3]*b.v[3]}};
  }
  static void transpose4(Four& a,Four& b,Four& c,Four& d) noexcept {
    const Four av=a,bv=b,cv=c,dv=d;
    a=make(av[0],bv[0],cv[0],dv[0]);
    b=make(av[1],bv[1],cv[1],dv[1]);
    c=make(av[2],bv[2],cv[2],dv[2]);
    d=make(av[3],bv[3],cv[3],dv[3]);
  }
  static bool anyMagBitsExceed(Four a,Four b,Four c,Four d,std::uint32_t limitBits) noexcept {
    const auto mag=[](float x) noexcept {
      std::uint32_t bits=0;
      std::memcpy(&bits,&x,sizeof(bits));
      return bits&0x7fffffffu;
    };
    const Four* vs[4]{&a,&b,&c,&d};
    for(int n=0;n<4;++n)
      for(int i=0;i<4;++i)
        if(mag(vs[n]->v[i])>limitBits)return true;
    return false;
  }
  static Four flushTiny(Four x) noexcept {return flushBelow(x,all(1e-18f));}
  static Four flushBelow(Four x,Four thr) noexcept {
    const float t0=thr.v[0]<0.f?-thr.v[0]:thr.v[0],t1=thr.v[1]<0.f?-thr.v[1]:thr.v[1],t2=thr.v[2]<0.f?-thr.v[2]:thr.v[2],t3=thr.v[3]<0.f?-thr.v[3]:thr.v[3];
    return {{(x.v[0]>t0||x.v[0]<-t0)?x.v[0]:0.f,
             (x.v[1]>t1||x.v[1]<-t1)?x.v[1]:0.f,
             (x.v[2]>t2||x.v[2]<-t2)?x.v[2]:0.f,
             (x.v[3]>t3||x.v[3]<-t3)?x.v[3]:0.f}};
  }
};
#endif
// The numbers, not alignof(float): the SDK also builds for targets where a
// double is aligned to 4.
static_assert(alignof(Four)==4&&sizeof(Four)==16,"four floats, aligned as one");
#if (defined(__clang__) || defined(__GNUC__)) && !defined(KEYRA_FORCE_SCALAR)
struct Two {
  typedef double Lanes __attribute__((vector_size(16)));
  Lanes v;
  static Two all(double x) noexcept {return {Lanes{x,x}};}
  static Two make(double a,double b) noexcept {return {Lanes{a,b}};}
  static Two at(const double* p) noexcept {Two t;__builtin_memcpy(&t,p,sizeof(t));return t;}
  void to(double* p) const noexcept {__builtin_memcpy(p,this,sizeof(*this));}
  double operator[](int lane) const noexcept {return v[lane];}
  Two operator+(Two o) const noexcept {return {v+o.v};}
  Two operator-(Two o) const noexcept {return {v-o.v};}
  Two operator*(Two o) const noexcept {return {v*o.v};}
  Two operator/(Two o) const noexcept {return {v/o.v};}
  static Two mulAdd(Two addend,Two a,Two b) noexcept {return {addend.v+a.v*b.v};}
  static Two mulSub(Two minuend,Two a,Two b) noexcept {return {minuend.v-a.v*b.v};}
} __attribute__((packed,aligned(4)));
#else
struct Two {
  double v[2];
  static Two all(double x) noexcept {return {{x,x}};}
  static Two make(double a,double b) noexcept {return {{a,b}};}
  static Two at(const double* p) noexcept {return {{p[0],p[1]}};}
  void to(double* p) const noexcept {p[0]=v[0];p[1]=v[1];}
  double operator[](int lane) const noexcept {return v[lane];}
  Two operator+(Two o) const noexcept {return {{v[0]+o.v[0],v[1]+o.v[1]}};}
  Two operator-(Two o) const noexcept {return {{v[0]-o.v[0],v[1]-o.v[1]}};}
  Two operator*(Two o) const noexcept {return {{v[0]*o.v[0],v[1]*o.v[1]}};}
  Two operator/(Two o) const noexcept {return {{v[0]/o.v[0],v[1]/o.v[1]}};}
  static Two mulAdd(Two addend,Two a,Two b) noexcept {
    return {{addend.v[0]+a.v[0]*b.v[0],addend.v[1]+a.v[1]*b.v[1]}};
  }
  static Two mulSub(Two minuend,Two a,Two b) noexcept {
    return {{minuend.v[0]-a.v[0]*b.v[0],minuend.v[1]-a.v[1]*b.v[1]}};
  }
};
#endif
static_assert(alignof(Two)<=alignof(double)&&alignof(Two)<=8&&sizeof(Two)==16,
              "two doubles, aligned no wider than a double");
}
