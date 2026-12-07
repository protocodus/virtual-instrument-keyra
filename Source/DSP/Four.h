#pragma once
#if defined(KEYRA_FORCE_SCALAR) && !defined(PROTOCODUSDSP_SCALAR_LANES)
#define PROTOCODUSDSP_SCALAR_LANES 1
#endif
#include "ProtocodusDSP/Math/Builtins.h"
#include "ProtocodusDSP/Math/Simd.h"
#if defined(KEYRA_FORCE_SCALAR) && defined(PROTOCODUSDSP_VECTOR_LANES)
#error "KEYRA_FORCE_SCALAR requires PROTOCODUSDSP_SCALAR_LANES before ProtocodusDSP/Math/Simd.h is included"
#endif
#include <cstdint>

// Four floats abreast. The plug-in's compilers take a plain loop four floats
// at a time on their own; Reason's (the Jukebox SDK's) takes it one at a time
// unless the source says four, and a sounding piano cost about twice there
// what it costs here. Each lane does what the one-float loop did, in its
// order, so the sound matches the scalar loop.
//
// Packed, and aligned as a float is: the Rack's allocator promises 8 bytes,
// and a member that asks for 16 is read there with an instruction that faults
// off a 16-byte boundary on x86 (Retra 0.7.0f1 on Reason's servers,
// 2026-11-11; never on arm64 or under Rosetta, so a Mac does not show it).
// A typedef with a lowered alignment is forgotten behind a reference by the
// SDK's Clang 15, so it is a struct. Nothing in the engine asks the heap for
// more than a double's alignment.
//
// Backed by ProtocodusDSP/Math/Simd.h (`Float4` and `Double2`), keeping
// Keyra's NaN-zeroing `flushTiny` / `flushBelow` semantics.
namespace keyra {
struct Four {
  protocodus::dsp::math::Float4 vec;

  static Four all(float x) noexcept {return {protocodus::dsp::math::Float4::Splat(x)};}
  static Four make(float a,float b,float c,float d) noexcept {return {protocodus::dsp::math::Float4::Of(a,b,c,d)};}
  static Four at(const float* p) noexcept {return {protocodus::dsp::math::Float4::Load(p)};}
  void to(float* p) const noexcept {vec.Store(p);}
  float operator[](int lane) const noexcept {return vec[lane];}
  void set(int lane,float x) noexcept {auto w=vec;w.v[lane]=x;vec=w;}
  Four operator+(Four o) const noexcept {return {vec+o.vec};}
  Four operator-(Four o) const noexcept {return {vec-o.vec};}
  Four operator*(Four o) const noexcept {return {vec*o.vec};}
  Four operator/(Four o) const noexcept {return {vec/o.vec};}
  Four& operator+=(Four o) noexcept {vec+=o.vec;return *this;}
  static Four mulAdd(Four addend,Four a,Four b) noexcept {return {protocodus::dsp::math::MulAdd(addend.vec,a.vec,b.vec)};}
  static Four mulSub(Four minuend,Four a,Four b) noexcept {return {protocodus::dsp::math::MulSub(minuend.vec,a.vec,b.vec)};}
  static void transpose4(Four& a,Four& b,Four& c,Four& d) noexcept {
    protocodus::dsp::math::Transpose4x4(a.vec,b.vec,c.vec,d.vec);
  }
  static bool anyMagBitsExceed(Four a,Four b,Four c,Four d,std::uint32_t limitBits) noexcept {
    return protocodus::dsp::math::AnyMagBitsExceed(a.vec,b.vec,c.vec,d.vec,limitBits);
  }
  static Four flushTiny(Four x) noexcept {return flushBelow(x,all(1e-18f));}
  static Four flushBelow(Four x,Four thr) noexcept {
    using namespace protocodus::dsp::math;
    const UInt4 mag=BitsOf(x.vec)&0x7fffffffu;
    const UInt4 tMag=BitsOf(thr.vec)&0x7fffffffu;
    // |x| > |thr| and not NaN (keeps +-Inf, matches scalar `!(abs(x) > thr)`).
    const Int4 keep=(mag>tMag)&(mag<=UInt4::Splat(0x7f800000u));
    return {Select(keep,x.vec,Float4::Splat(0.0f))};
  }
};
// The numbers, not alignof(float): the SDK also builds for targets where a
// double is aligned to 4.
static_assert(alignof(Four)==4&&sizeof(Four)==16,"four floats, aligned as one");

struct Two {
  protocodus::dsp::math::Double2 vec;

  static Two all(double x) noexcept {return {protocodus::dsp::math::Double2::Splat(x)};}
  static Two make(double a,double b) noexcept {return {protocodus::dsp::math::Double2::Of(a,b)};}
  static Two at(const double* p) noexcept {return {protocodus::dsp::math::Double2::Load(p)};}
  void to(double* p) const noexcept {vec.Store(p);}
  double operator[](int lane) const noexcept {return vec[lane];}
  Two operator+(Two o) const noexcept {return {vec+o.vec};}
  Two operator-(Two o) const noexcept {return {vec-o.vec};}
  Two operator*(Two o) const noexcept {return {vec*o.vec};}
  Two operator/(Two o) const noexcept {return {vec/o.vec};}
  static Two mulAdd(Two addend,Two a,Two b) noexcept {return {protocodus::dsp::math::MulAdd(addend.vec,a.vec,b.vec)};}
  static Two mulSub(Two minuend,Two a,Two b) noexcept {return {protocodus::dsp::math::MulSub(minuend.vec,a.vec,b.vec)};}
};
static_assert(alignof(Two)<=8&&sizeof(Two)==16,
              "two doubles, aligned no wider than 8 bytes for Rack heap");
}
