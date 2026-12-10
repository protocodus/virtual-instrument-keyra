#pragma once
#include "KeyraEngine.h"
#include <array>

namespace keyra {
// The pianos as the front ends name them, by model::Body.
inline constexpr std::array<const char*, model::bodyCount> bodyNames {{ "Concert Grand", "Parlor Grand", "Baby Grand", "Upright", "Studio Grand" }};
// The order a selector shows them in: the grands from the longest, then the
// upright (owner, 2026-11-14). model::Body keeps its own order, which saved
// sessions and patches store.
inline constexpr std::array<model::Body, model::bodyCount> bodyOrder {{ model::Body::concertGrand, model::Body::studioGrand,
    model::Body::parlorGrand, model::Body::babyGrand, model::Body::upright }};
inline constexpr std::array<const char*, model::preparationCount> preparationNames {{
  "Off", "Bolt", "Plucked"
}};
static_assert(bodyNames[model::bodyCount - 1] != nullptr, "bodyNames must name every Body");
static_assert(preparationNames[model::preparationCount - 1] != nullptr, "preparationNames must name every Preparation");
constexpr bool validBodyOrder() noexcept {
  bool seen[model::bodyCount]{};
  for (const auto b : bodyOrder) {
    const int idx = static_cast<int>(b);
    if (idx < 0 || idx >= model::bodyCount || seen[idx]) return false;
    seen[idx] = true;
  }
  return true;
}
static_assert(validBodyOrder(), "bodyOrder must be a permutation of all Body values");
inline constexpr std::array<const char*, model::temperamentCount> temperamentNames {{
  "Equal", "Pythagorean", "Just", "Meantone 1/4",
  "Werckmeister III", "Kirnberger III", "Vallotti", "Kellner (Bach)"
}};
// The microphone pairs as the front ends name them, by model::Mic.
inline constexpr std::array<const char*, model::micCount> micNames {{ "Close", "XY", "Live", "Distant", "Tube" }};
// The factory bank: the plug-in's programs and the README demos. A preset is
// a piano, how it is kept and where it is heard from; output, tuning,
// mechanics, the mod wheel's mute and the pedals keep their values. A preset
// has no level of its own: its microphone pairs' levels are set so that its
// typical playing reads -9 VU, as every piano's default sound does
// (Tools/KeyraLevels.cpp, which checks it). Its Room is the size of a room
// that piano would be played in (2.18.0): a recital room for the concert
// grand (1 s), a studio's live room, a parlor, a living room for the baby
// grand and the upright, a large hall for Distant Hall (1.8 s). Each piano's
// default comes first, in bodyOrder, then the special versions, piano by
// piano (owner, 2026-11-15); a session finds its program by name
// (PluginProcessor.cpp).
struct Preset {
  const char* name;
  model::Body body;
  float hammer, age, detune, stretch, dynamics;
  float lid, soundboard, sympathetic, duplex;
  float mic[model::micCount];
  float room, width, felt;
  model::Preparation preparation = model::Preparation::none;
  float prepAmount = 0.f, prepPosition = .30f;
};
inline constexpr std::array<Preset, 15> factoryPresets {{
    { "Concert Grand", model::Body::concertGrand, 0.f, 0.f, .3f, 1.f, .75f, 1.f, .5f, .5f, .5f, { 1.f, 0.f, 0.f, 0.f }, .50f, .82f, 0.f },
    { "Studio Grand", model::Body::studioGrand, 0.f, 0.f, .25f, 1.f, .70f, 1.f, .4f, .35f, .5f, { .9f, .45f, 0.f, 0.f }, .3f, .6f, 0.f },
    { "Parlor Grand", model::Body::parlorGrand, 0.f, 0.f, .3f, 1.f, .75f, 1.f, .5f, .5f, .5f, { 1.f, 0.f, 0.f, 0.f }, .2f, .75f, 0.f },
    { "Baby Grand", model::Body::babyGrand, .1f, .15f, .35f, 1.f, .75f, 1.f, .5f, .5f, .5f, { .83f, .62f, 0.f, 0.f }, .15f, .75f, 0.f },
    { "Upright", model::Body::upright, 0.f, .2f, .4f, 1.f, .75f, 1.f, .5f, .5f, 0.f, { 1.f, 0.f, 0.f, 0.f }, .15f, .75f, 0.f },
    { "Felt Nocturne", model::Body::concertGrand, -.3f, .1f, .3f, 1.f, .65f, .5f, .55f, .5f, .3f, { 1.0f, 1.0f, .75f, .30f, .75f }, .35f, .65f, .6f },
    { "Open Strings", model::Body::concertGrand, 0.f, 0.f, .35f, 1.f, .80f, 1.f, .7f, 1.f, 1.f, { .42f, .42f, .67f, 0.f }, .7f, .9f, 0.f },
    { "Distant Hall", model::Body::concertGrand, -.1f, 0.f, .3f, 1.f, .80f, 1.f, .6f, .6f, .5f, { 0.f, .2f, .44f, .64f }, .9f, .9f, 0.f },
    { "Warm Walnut", model::Body::parlorGrand, -.5f, .25f, .35f, 1.f, .75f, .5f, .6f, .6f, .4f, { .7f, .7f, .3f, 0.f }, .25f, .7f, 0.f },
    { "Old Parlor", model::Body::parlorGrand, -.2f, .8f, .6f, .8f, .75f, .5f, .5f, .6f, .6f, { .75f, 0.f, 1.0f, 0.f }, .2f, .7f, 0.f },
    { "Felt Upright", model::Body::upright, -.4f, .3f, .4f, 1.f, .45f, .5f, .5f, .4f, 0.f, { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }, .15f, .6f, .62f },
    { "Pop Upright", model::Body::upright, .6f, .1f, .3f, 1.f, .65f, 1.f, .4f, .3f, 0.f, { .99f, .40f, 0.f, 0.f }, .1f, .55f, 0.f },
    { "Bar Piano", model::Body::upright, .5f, .7f, 1.f, .6f, .70f, 1.f, .5f, .5f, 0.f, { .72f, 0.f, .96f, 0.f }, .35f, .7f, 0.f },
    { "Prepared Bolt", model::Body::concertGrand, 0.f, .1f, .3f, 1.f, .80f, 1.f, .65f, .7f, .5f, { .8f, .4f, .3f, 0.f }, .5f, .8f, 0.f, model::Preparation::bolt, .65f, .27f },
    { "Plucked Grand", model::Body::concertGrand, .2f, 0.f, .25f, 1.f, .85f, 1.f, .6f, .75f, .6f, { .72f, .32f, .20f, 0.f }, .5f, .75f, 0.f, model::Preparation::plucked, .75f, .14f }
}};

// Every front end clamps these to its controls' ranges, so a value outside
// one plays differently in the plug-in, the Rack device and the demos.
constexpr bool validFactoryPresets() {
  const auto unit = [](float v) { return v >= 0.f && v <= 1.f; };
  for (const auto& p : factoryPresets) {
    if (p.hammer < -1.f || p.hammer > 1.f) return false;
    for (const float v : { p.age, p.detune, p.dynamics, p.lid, p.soundboard, p.sympathetic, p.duplex,
                           p.room, p.width, p.felt, p.prepAmount })
      if (!unit(v)) return false;
    if (p.stretch < 0.f || p.stretch > 2.f || p.prepPosition < .08f || p.prepPosition > .5f) return false;
    for (const float v : p.mic) if (!unit(v)) return false;
  }
  return true;
}
static_assert(validFactoryPresets(), "a factory preset holds a value outside its control's range");
// A new instance is its first program: the first preset and the engine's
// defaults are one sound.
constexpr bool firstPresetIsDefault() {
  const Parameters d {};
  const Preset& p = factoryPresets[0];
  if (p.body != d.body || p.hammer != d.hammer || p.age != d.age || p.detune != d.detune || p.stretch != d.stretch
      || p.dynamics != d.dynamics || p.lid != d.lid || p.soundboard != d.soundboard || p.sympathetic != d.sympathetic
      || p.duplex != d.duplex || p.room != d.room || p.width != d.width || p.felt != d.felt
      || p.preparation != d.preparation || p.prepAmount != d.prepAmount || p.prepPosition != d.prepPosition)
    return false;
  for (int i = 0; i < model::micCount; ++i) if (p.mic[i] != d.mic[i]) return false;
  return true;
}
static_assert(firstPresetIsDefault(), "the first factory preset must equal keyra::Parameters' defaults");

inline Parameters withPreset(Parameters parameters, const Preset& preset) noexcept {
  parameters.body = preset.body;
  parameters.hammer = preset.hammer;
  parameters.age = preset.age;
  parameters.detune = preset.detune;
  parameters.stretch = preset.stretch;
  parameters.dynamics = preset.dynamics;
  parameters.lid = preset.lid;
  parameters.soundboard = preset.soundboard;
  parameters.sympathetic = preset.sympathetic;
  parameters.duplex = preset.duplex;
  for (int i = 0; i < model::micCount; ++i) parameters.mic[i] = preset.mic[i];
  parameters.room = preset.room;
  parameters.width = preset.width;
  parameters.felt = preset.felt;
  parameters.preparation = preset.preparation;
  parameters.prepAmount = preset.prepAmount;
  parameters.prepPosition = preset.prepPosition;
  return parameters;
}
}
