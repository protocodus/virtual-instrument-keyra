#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#include <iterator>
#include <limits>

namespace {
// The parameters, the engine's Parameters in the order processBlock reads
// them: the eight a 1.x session saved too, then the piano's, then 2.15's
// tube and the microphones' polarities.
constexpr std::array<const char*, 34> ids {{ "gain", "width", "tuning", "mute", "sustain", "sostenuto", "soft", "mechanics",
    "body", "hammer", "age", "detune", "stretch", "dynamics", "lid", "soundboard", "sympathetic", "duplex",
    "micClose", "micXY", "micLive", "micDistant", "room", "felt",
    "micTube", "invertClose", "invertXY", "invertLive", "invertDistant", "invertTube",
    "temperament", "preparation", "prepAmount", "prepPosition" }};
constexpr size_t savedBefore = 8, bodyIndex = 8, micIndex = 18, tubeIndex = 24, invertIndex = 25,
    temperamentIndex = 30, preparationIndex = 31, prepAmountIndex = 32, prepPositionIndex = 33;
// Each microphone's level, by keyra::model::Mic.
constexpr size_t micId(size_t mic) { return mic == keyra::model::micTube ? tubeIndex : micIndex + mic; }
constexpr auto& programs = keyra::factoryPresets;
// The bank's order before 2.16.0, by the program numbers sessions saved then;
// a session now saves its program's name as well.
constexpr const char* programsBefore216[] { "Concert Grand", "Studio Grand", "Warm Walnut", "Felt Nocturne", "Open Strings",
    "Upright", "Felt Upright", "Pop Upright", "Baby Grand", "Distant Hall", "Old Parlor", "Bar Piano" };
int programNamed(const juce::String& name)
{
    for (size_t i = 0; i < programs.size(); ++i)
        if (name == programs[i].name) return static_cast<int>(i);
    return -1;
}
// Older schema-1 imports wrote the eight retained controls, Hammer,
// Sympathetic and Body first. JUCE appended the remaining controls in ID
// order, omitting the value on unchanged defaults. Only recover that layout
// from the three shipped schema-2 parameter sets. The caller still checks
// every ID, duplicate and explicit value before replacing any live state.
bool oldImportLayout(const juce::ValueTree& state)
{
    size_t count = 0, highest = 0;
    juce::String previous;
    for (const auto child : state) {
        const auto id = child.getProperty("id").toString();
        size_t i = 0;
        while (i < ids.size() && id != ids[i]) ++i;
        if (i + 1 > highest) highest = i + 1;
        if (count < savedBefore + 3) {
            if (i >= savedBefore && id != "hammer" && id != "sympathetic" && id != "body") return false;
            if (!child.hasProperty("value")) return false;
        } else {
            if (id <= previous) return false;
            previous = id;
        }
        ++count;
    }
    return highest == count && (count == tubeIndex || count == temperamentIndex || count == 34);
}
// A saved value: one strict finite decimal number (locale-independent) and nothing after it.
bool parse(const juce::String& text, float& value)
{
    const auto* s = text.toRawUTF8();
    if (*s == '+' || *s == '-') ++s;
    int digits = 0;
    while (*s >= '0' && *s <= '9') { ++s; ++digits; }
    if (*s == '.') {
        ++s;
        while (*s >= '0' && *s <= '9') { ++s; ++digits; }
    }
    if (digits == 0) return false;
    if (*s == 'e' || *s == 'E') {
        ++s;
        if (*s == '+' || *s == '-') ++s;
        int expDigits = 0;
        int expVal = 0;
        while (*s >= '0' && *s <= '9') {
            if (expVal < 1000) expVal = expVal * 10 + (*s - '0');
            ++s;
            ++expDigits;
        }
        if (expDigits == 0 || expVal > 308) return false;
    }
    if (*s != '\0') return false;
    auto ptr = text.getCharPointer();
    const double parsed = juce::CharacterFunctions::readDoubleValue(ptr);
    if (!ptr.isEmpty() || !std::isfinite(parsed)
        || std::abs(parsed) > static_cast<double>(std::numeric_limits<float>::max()))
        return false;
    value = static_cast<float>(parsed);
    return true;
}
}

const juce::String KeyraAudioProcessor::getProgramName(int index)
{
    return index >= 0 && index < static_cast<int>(programs.size()) ? programs[static_cast<size_t>(index)].name : juce::String();
}

void KeyraAudioProcessor::setCurrentProgram(int index)
{
    applyProgram(index, false);
}

void KeyraAudioProcessor::selectProgramFromEditor(int index)
{
    if (index < 0 || index >= static_cast<int>(programs.size())) return;
    applyProgram(index, true);
    updateHostDisplay(juce::AudioProcessor::ChangeDetails().withProgramChanged(true));
}

void KeyraAudioProcessor::applyProgram(int index, bool withGestures)
{
    if (index < 0 || index >= static_cast<int>(programs.size())) return;
    const auto& preset = programs[static_cast<size_t>(index)];
    const auto set = [this, withGestures](const char* id, float value) {
        auto* parameter = parameters.getParameter(id);
        if (withGestures) parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
        if (withGestures) parameter->endChangeGesture();
    };
    set("body", static_cast<float>(preset.body));
    set("hammer", preset.hammer);
    set("age", preset.age);
    set("detune", preset.detune);
    set("stretch", preset.stretch);
    set("dynamics", preset.dynamics);
    set("lid", preset.lid);
    set("soundboard", preset.soundboard);
    set("sympathetic", preset.sympathetic);
    set("duplex", preset.duplex);
    for (size_t i = 0; i < keyra::model::micCount; ++i) set(ids[micId(i)], preset.mic[i]);
    set("room", preset.room);
    set("width", preset.width);
    set("felt", preset.felt);
    set("preparation", static_cast<float>(preset.preparation));
    set("prepAmount", preset.prepAmount);
    set("prepPosition", preset.prepPosition);
    currentProgram.store(index, std::memory_order_relaxed);
}

juce::AudioProcessorValueTreeState::ParameterLayout KeyraAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    // Version hint 1 is the parameters 1.x had, 2 the physical piano's. The
    // piano's read to two decimals, which give a host back the value it
    // read; seven, the default, do not on -1..1 once the range's scaling
    // rounds (clap-validator's param-conversions).
    const auto add = [&layout](const char* id, const char* name, float lo, float hi, float initial, int version = 2) {
        juce::AudioParameterFloatAttributes attributes;
        if (version >= 2)
            attributes = attributes.withStringFromValueFunction([](float x, int length) {
                // Adding zero keeps a value that rounds to nothing from reading "-0.00".
                const auto text = juce::String(std::round(x * 100.0f) / 100.0f + 0.0f, 2);
                return length > 0 ? text.substring(0, length) : text;
            });
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { id, version }, name,
            juce::NormalisableRange<float>(lo, hi), initial, attributes));
    };
    const keyra::Parameters initial;
    add("gain", "Output", 0.0f, 1.0f, initial.gain, 1);
    add("width", "Stereo width", 0.0f, 1.0f, initial.width, 1);
    add("tuning", "Concert tuning", 415.0f, 466.0f, initial.tuning, 1);
    add("mute", "Felt mute", 0.0f, 1.0f, 0.0f, 1);
    add("sustain", "Sustain pedal", 0.0f, 1.0f, 0.0f, 1);
    add("sostenuto", "Sostenuto pedal", 0.0f, 1.0f, 0.0f, 1);
    add("soft", "Soft pedal", 0.0f, 1.0f, 0.0f, 1);
    // How loud the action plays, from silent to twice as loud as calibrated
    // (keyra::Parameters::mechanics). A preset leaves it, as it leaves the
    // output. Keep this raw range linear: existing host automation and saved
    // values are physical gain. Only the editor's knob travel uses the taper.
    add("mechanics", "Mechanics", 0.0f, keyra::maximumMechanicsGain, keyra::defaultMechanicsGain, 1);
    // The piano itself is chosen for a part, not played: a change designs
    // nothing anew but takes the next strike to be heard whole, so it is not
    // offered for automation.
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { "body", 2 }, "Piano",
        juce::StringArray(keyra::bodyNames.data(), static_cast<int>(keyra::bodyNames.size())), 0,
        juce::AudioParameterChoiceAttributes().withAutomatable(false)));
    add("hammer", "Hammer hardness", -1.0f, 1.0f, initial.hammer);
    add("age", "String age", 0.0f, 1.0f, initial.age);
    add("detune", "Unison detune", 0.0f, 1.0f, initial.detune);
    add("stretch", "Stretch tuning", 0.0f, 2.0f, initial.stretch);
    add("dynamics", "Dynamic range", 0.0f, 1.0f, initial.dynamics);
    add("lid", "Lid", 0.0f, 1.0f, initial.lid);
    add("soundboard", "Soundboard resonance", 0.0f, 1.0f, initial.soundboard);
    add("sympathetic", "Sympathetic resonance", 0.0f, 1.0f, initial.sympathetic);
    add("duplex", "Duplex resonance", 0.0f, 1.0f, initial.duplex);
    add("micClose", "Close mics", 0.0f, 1.0f, initial.mic[keyra::model::micClose]);
    add("micXY", "XY mics", 0.0f, 1.0f, initial.mic[keyra::model::micXY]);
    add("micLive", "Live mics", 0.0f, 1.0f, initial.mic[keyra::model::micLive]);
    add("micDistant", "Distant mics", 0.0f, 1.0f, initial.mic[keyra::model::micDistant]);
    add("room", "Room", 0.0f, 1.0f, initial.room);
    add("felt", "Practice felt", 0.0f, 1.0f, initial.felt);
    add("micTube", "Tube mic", 0.0f, 1.0f, initial.mic[keyra::model::micTube], 3);
    constexpr std::array<const char*, keyra::model::micCount> invertNames {{
        "Close mics polarity", "XY mics polarity", "Live mics polarity", "Distant mics polarity", "Tube mic polarity" }};
    for (size_t i = 0; i < keyra::model::micCount; ++i)
        layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { ids[invertIndex + i], 3 },
            invertNames[i], false, juce::AudioParameterBoolAttributes().withLabel("inverted")));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { "temperament", 4 }, "Temperament",
        juce::StringArray(keyra::temperamentNames.data(), static_cast<int>(keyra::temperamentNames.size())), 0,
        juce::AudioParameterChoiceAttributes().withAutomatable(false)));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { "preparation", 4 }, "Preparation",
        juce::StringArray(keyra::preparationNames.data(), static_cast<int>(keyra::preparationNames.size())), 0));
    add("prepAmount", "Preparation amount", 0.0f, 1.0f, initial.prepAmount, 4);
    add("prepPosition", "Preparation position", 0.08f, 0.50f, initial.prepPosition, 4);
    return layout;
}

KeyraAudioProcessor::KeyraAudioProcessor()
    : AudioProcessor(BusesProperties().withInput("Resonator In", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Piano", juce::AudioChannelSet::stereo(), true)
                         // Each microphone on its own, after its circuit, at full level and
                         // in its polarity, off until the host turns it on.
                         .withOutput("Close mics", juce::AudioChannelSet::stereo(), false)
                         .withOutput("XY mics", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Live mics", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Distant mics", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Tube mic", juce::AudioChannelSet::mono(), false)
                         .withOutput("Mechanics", juce::AudioChannelSet::stereo(), false)),
      parameters(*this, nullptr, "KeyraState", createLayout())
{
    for (size_t i = 0; i < ids.size(); ++i)
        values[i] = parameters.getRawParameterValue(ids[i]);
}

void KeyraAudioProcessor::prepareToPlay(double sampleRate, int)
{
    prepared = std::isfinite(sampleRate) && sampleRate >= 22050.0 && sampleRate <= 192000.0;
    bypassed = false;
    stateRestored.store(false, std::memory_order_release);
    engine.setParameters(readParameters());
    if (prepared) {
        engine.prepare(sampleRate);
        setLatencySamples(engine.outputLatencySamples());
    } else {
        engine.reset();
        setLatencySamples(0);
    }
    resetWrapperState();
}

void KeyraAudioProcessor::reset()
{
    stateRestored.store(false, std::memory_order_release);
    engine.setParameters(readParameters());
    engine.reset();
    resetWrapperState();
}

void KeyraAudioProcessor::resetWrapperState() noexcept
{
    keyboardRead.store(keyboardWrite.load(std::memory_order_acquire), std::memory_order_release);
    keyboardOverflow.store(false, std::memory_order_relaxed);
    keyboardHeld.fill(false);
    outputPeak.store(0.0f, std::memory_order_relaxed);
    noteActivity.store(false, std::memory_order_relaxed);
    publishPedals();
}

void KeyraAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    audio.clear();
    midi.clear();
    if (!bypassed) {
        reset();
        bypassed = true;
    } else {
        keyboardRead.store(keyboardWrite.load(std::memory_order_acquire), std::memory_order_release);
        keyboardOverflow.store(false, std::memory_order_relaxed);
        outputPeak.store(0.0f, std::memory_order_relaxed);
        noteActivity.store(false, std::memory_order_relaxed);
        publishPanelPedals();
    }
}

bool KeyraAudioProcessor::isBusesLayoutSupported(const BusesLayout& layout) const
{
    const auto inSet = layout.getMainInputChannelSet();
    if (layout.inputBuses.size() > 1 || (!inSet.isDisabled() && inSet != juce::AudioChannelSet::stereo()))
        return false;
    if (layout.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()
        || layout.outputBuses.size() != 2 + keyra::model::micCount)
        return false;
    for (int bus = 1; bus <= keyra::model::micCount; ++bus) {
        const auto set = layout.getChannelSet(false, bus);
        const auto own = bus == 1 + keyra::model::micTube ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
        if (!set.isDisabled() && set != own) return false;
    }
    const auto mechSet = layout.getChannelSet(false, 1 + keyra::model::micCount);
    if (!mechSet.isDisabled() && mechSet != juce::AudioChannelSet::stereo())
        return false;
    return true;
}

void KeyraAudioProcessor::dispatch(const juce::MidiMessage& message) noexcept
{
    const auto channel = message.getChannel();
    if (message.isNoteOn()) {
        engine.noteOn(message.getNoteNumber(), message.getFloatVelocity(), channel);
        if (message.getNoteNumber() >= 21 && message.getNoteNumber() <= 108)
            noteActivity.store(true, std::memory_order_relaxed);
    } else if (message.isNoteOff()) {
        const float rel = message.getFloatVelocity() > 0.0f ? message.getFloatVelocity() : 0.5f;
        engine.noteOff(message.getNoteNumber(), rel, channel);
    } else if (message.isController()) {
        const auto controller = message.getControllerNumber();
        // Channel-wide release also cancels the GUI presses owned on channel 1.
        // Forget their bookkeeping now: a later mouse-up must not consume a
        // fresh host-owned press of the same piano key or pedal keyswitch.
        if (channel == 1 && (controller == 120 || controller == 123))
            keyboardHeld.fill(false);
        engine.controlChange(controller, message.getControllerValue(), channel);
    } else if (message.isPitchWheel()) {
        const auto wheel = message.getPitchWheelValue();
        engine.pitchBend(2.0f * static_cast<float>(wheel - 8192) / (wheel < 8192 ? 8192.0f : 8191.0f), channel);
    }
}

keyra::Parameters KeyraAudioProcessor::readParameters() const noexcept
{
    const auto value = [this](size_t i) { return values[i]->load(std::memory_order_relaxed); };
    keyra::Parameters p;
    p.gain = value(0);
    p.width = value(1);
    p.tuning = value(2);
    p.mute = value(3);
    p.sustain = value(4);
    p.sostenuto = value(5);
    p.soft = value(6);
    p.mechanics = value(7);
    p.body = static_cast<keyra::model::Body>(juce::jlimit(0, keyra::model::bodyCount - 1, juce::roundToInt(value(bodyIndex))));
    p.hammer = value(9);
    p.age = value(10);
    p.detune = value(11);
    p.stretch = value(12);
    p.dynamics = value(13);
    p.lid = value(14);
    p.soundboard = value(15);
    p.sympathetic = value(16);
    p.duplex = value(17);
    for (size_t i = 0; i < keyra::model::micCount; ++i) {
        p.mic[i] = value(micId(i));
        p.invert[i] = value(invertIndex + i) >= .5f;
    }
    p.room = value(22);
    p.felt = value(23);
    p.temperament = static_cast<keyra::model::Temperament>(juce::jlimit(0, keyra::model::temperamentCount - 1, juce::roundToInt(value(temperamentIndex))));
    p.preparation = static_cast<keyra::model::Preparation>(juce::jlimit(0, keyra::model::preparationCount - 1, juce::roundToInt(value(preparationIndex))));
    p.prepAmount = value(prepAmountIndex);
    p.prepPosition = value(prepPositionIndex);
    return p;
}

void KeyraAudioProcessor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto count = juce::jmax(0, audio.getNumSamples());
    const auto busFitsDir = [this, &audio](bool isInput, int busIndex) {
        if (busIndex < 0 || busIndex >= getBusCount(isInput)) return false;
        const auto* bus = getBus(isInput, busIndex);
        if (bus == nullptr || !bus->isEnabled()) return false;
        const auto width = getChannelCountOfBus(isInput, busIndex);
        if (width <= 0) return false;
        const auto offset = getChannelIndexInProcessBlockBuffer(isInput, busIndex, 0);
        return offset >= 0 && offset + width <= audio.getNumChannels();
    };
    const auto busFits = [&busFitsDir](int busIndex) { return busFitsDir(false, busIndex); };
    const bool hasExtInBus = busFitsDir(true, 0) && getChannelCountOfBus(true, 0) >= 2;
    std::array<const float*, 2> extIn {};
    int inCh0 = -1, inCh1 = -1;
    if (hasExtInBus) {
        inCh0 = getChannelIndexInProcessBlockBuffer(true, 0, 0);
        inCh1 = getChannelIndexInProcessBlockBuffer(true, 0, 1);
        const auto inBus = getBusBuffer(audio, true, 0);
        extIn[0] = inBus.getReadPointer(0);
        extIn[1] = inBus.getReadPointer(1);
    }
    if (!prepared || !busFits(0) || getChannelCountOfBus(false, 0) < 2) {
        audio.clear();
        midi.clear();
        return;
    }
    // Preserve enabled Resonator In channels (which in JUCE may share indices 0..1
    // with the Piano output bus); clear all other channels cleanly.
    if (!hasExtInBus) {
        audio.clear();
    } else {
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
            if (ch != inCh0 && ch != inCh1) audio.clear(ch, 0, count);
    }
    std::array<float*, 2> mechOut {};
    bool anyMech = false;
    constexpr int mechBusIndex = 1 + keyra::model::micCount;
    if (busFits(mechBusIndex) && getChannelCountOfBus(false, mechBusIndex) >= 2) {
        auto bus = getBusBuffer(audio, false, mechBusIndex);
        mechOut[0] = bus.getWritePointer(0);
        mechOut[1] = bus.getWritePointer(1);
        anyMech = true;
    }
    const bool wasBypassed = bypassed;
    bypassed = false;
    const bool restored = stateRestored.exchange(false, std::memory_order_acquire);
    engine.setParameters(readParameters());
    if (wasBypassed || restored) {
        engine.reset();
        resetWrapperState();
    }
    engine.setMechanicsOutputEnabled(anyMech);
    auto read = keyboardRead.load(std::memory_order_relaxed);
    auto write = keyboardWrite.load(std::memory_order_acquire);
    if (keyboardOverflow.exchange(false, std::memory_order_acquire)) {
        // Balance exactly the GUI-owned presses. Host channel-1 presses and
        // pedals retain their state, and GUI notes share those performance
        // controllers just like an ordinary channel-1 keyboard.
        for (size_t note = 0; note < keyboardHeld.size(); ++note)
            if (keyboardHeld[note]) engine.noteOff(static_cast<int>(note) + 12, 1);
        keyboardHeld.fill(false);
        write = keyboardWrite.load(std::memory_order_acquire);
        read = write;
    }
    while (read != write) {
        const auto event = keyboardQueue[read];
        if ((event.note >= 12 && event.note <= 14) || (event.note >= 21 && event.note <= 108)) {
            auto& held = keyboardHeld[static_cast<size_t>(event.note - 12)];
            if (event.down && !held) {
                engine.noteOn(event.note, event.velocity, 1);
                held = true;
                if (event.note >= 21 && event.note <= 108)
                    noteActivity.store(true, std::memory_order_relaxed);
            } else if (!event.down && held) { engine.noteOff(event.note, 1); held = false; }
        }
        read = (read + 1) % keyboardQueue.size();
    }
    keyboardRead.store(read, std::memory_order_release);
    auto main = getBusBuffer(audio, false, 0);
    auto* left = main.getWritePointer(0);
    auto* right = main.getWritePointer(1);
    // The microphones' own outputs the host has turned on; the tube's one
    // channel takes the model's left.
    std::array<float*, 2 * keyra::model::micCount> mics {};
    bool anyMic = false;
    for (int m = 0; m < keyra::model::micCount; ++m) {
        if (!busFits(m + 1)) continue;
        auto bus = getBusBuffer(audio, false, m + 1);
        for (int ch = 0; ch < juce::jmin(2, bus.getNumChannels()); ++ch) {
            mics[static_cast<size_t>(2 * m + ch)] = bus.getWritePointer(ch);
            anyMic = true;
        }
    }
    const auto render = [&](int from, int frames) {
        if (!anyMic && !anyMech && !hasExtInBus) { engine.process(left + from, right + from, frames); return; }
        std::array<float*, 2 * keyra::model::micCount> at {};
        if (anyMic) for (size_t c = 0; c < at.size(); ++c) at[c] = mics[c] ? mics[c] + from : nullptr;
        std::array<float*, 2> mechAt {};
        if (anyMech) { mechAt[0] = mechOut[0] + from; mechAt[1] = mechOut[1] + from; }
        std::array<const float*, 2> extAt {};
        if (hasExtInBus) { extAt[0] = extIn[0] + from; extAt[1] = extIn[1] + from; }
        engine.process(left + from, right + from,
                       anyMic ? at.data() : nullptr,
                       anyMech ? mechAt.data() : nullptr,
                       hasExtInBus ? extAt.data() : nullptr, frames);
    };
    int cursor = 0;
    // Render up to each event before dispatch. Equal-timestamp MIDI retains
    // source order; a pedal edge at a note boundary therefore has one meaning
    // in offline export and live playback, independent of host block size.
    for (const auto metadata : midi) {
        const auto frame = juce::jlimit(cursor, count, metadata.samplePosition);
        if (frame > cursor) render(cursor, frame - cursor);
        cursor = frame;
        // Non-channel messages (notably arbitrarily long SysEx) and channel messages
        // unused by dispatch() are ignored before constructing MidiMessage.
        if (metadata.numBytes == 3 && metadata.data != nullptr) {
            const auto status = metadata.data[0] & 0xf0;
            if (status == 0x80 || status == 0x90 || status == 0xb0 || status == 0xe0)
                dispatch(metadata.getMessage());
        }
    }
    if (cursor < count) render(cursor, count - cursor);
    float peak = 0;
    for (int i = 0; i < count; ++i)
        peak = juce::jmax(peak, std::abs(left[i]), std::abs(right[i]));
    auto heldPeak = outputPeak.load(std::memory_order_relaxed);
    while (peak > heldPeak && !outputPeak.compare_exchange_weak(heldPeak, peak, std::memory_order_relaxed)) {}
    publishPedals();
    midi.clear();
}

void KeyraAudioProcessor::publishPedals() noexcept
{
    const auto state = engine.pedalState();
    softLevel.store(state.soft, std::memory_order_relaxed);
    sostenutoLevel.store(state.sostenuto, std::memory_order_relaxed);
    sustainLevel.store(state.sustain, std::memory_order_relaxed);
}

void KeyraAudioProcessor::publishPanelPedals() noexcept
{
    softLevel.store(juce::jlimit(0.0f, 1.0f, values[6]->load(std::memory_order_relaxed)), std::memory_order_relaxed);
    sostenutoLevel.store(juce::jlimit(0.0f, 1.0f, values[5]->load(std::memory_order_relaxed)), std::memory_order_relaxed);
    sustainLevel.store(juce::jlimit(0.0f, 1.0f, values[4]->load(std::memory_order_relaxed)), std::memory_order_relaxed);
}

void KeyraAudioProcessor::enqueueKeyboard(bool down, int note, float velocity) noexcept
{
    const auto write = keyboardWrite.load(std::memory_order_relaxed);
    const auto next = static_cast<unsigned>((write + 1) % keyboardQueue.size());
    if (next == keyboardRead.load(std::memory_order_acquire)) {
        keyboardOverflow.store(true, std::memory_order_release);
        return;
    }
    keyboardQueue[write] = { down, note, velocity };
    keyboardWrite.store(next, std::memory_order_release);
}

void KeyraAudioProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    auto state = parameters.copyState();
    state.setProperty("schemaVersion", 2, nullptr);
    const auto program = getCurrentProgram();
    state.setProperty("program", program, nullptr);
    state.setProperty("programName", getProgramName(program), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destination);
}

void KeyraAudioProcessor::setStateInformation(const void* data, int bytes)
{
    if (data == nullptr || bytes <= 0 || bytes > 1024 * 1024) return;
    const auto xml = getXmlFromBinary(data, bytes);
    if (xml == nullptr || !xml->hasTagName("KeyraState")) return;
    auto state = juce::ValueTree::fromXml(*xml);
    if (!state.isValid()) return;
    const auto schema = state.getProperty("schemaVersion", 1).toString();
    if (schema != "1" && schema != "2") return;
    const auto programText = state.getProperty("program", 0).toString();
    if (programText.isEmpty() || programText.length() > 3 || !programText.containsOnly("0123456789")) return;
    auto program = programText.getIntValue();
    if (schema == "1") {
        // A 1.x session played measured pianos this engine does not have. It
        // keeps the controls that still mean what they did and loads the
        // nearest piano: the upright where its strings were mostly the
        // upright's ("strings2", or the older "model"), the concert grand
        // otherwise; Brightness becomes the hammers' hardness and Resonance,
        // whose default was a quarter, the sympathetic strings'. Its program
        // number keeps its place in the bank.
        juce::ValueTree converted("KeyraState");
        const auto put = [&converted](const juce::String& id, float value) {
            juce::ValueTree child("PARAM");
            child.setProperty("id", id, nullptr);
            child.setProperty("value", value, nullptr);
            converted.appendChild(child, nullptr);
        };
        float upright = 0, others = 0, model = 0, toward = 0;
        bool mechanics = false;
        juce::StringArray seenIds;
        for (const auto child : state) {
            if (!child.hasType("PARAM") || !child.hasProperty("id") || !child.hasProperty("value")) return;
            const auto id = child.getProperty("id").toString();
            if (id.isEmpty() || seenIds.contains(id)) return;
            seenIds.add(id);
            float value = 0;
            if (!parse(child.getProperty("value").toString(), value)) return;
            size_t index = 0;
            while (index < savedBefore && id != ids[index]) ++index;
            if (index < savedBefore) {
                const auto range = parameters.getParameter(id)->getNormalisableRange();
                if (value < range.start || value > range.end) return;
                put(id, value);
                mechanics = mechanics || id == "mechanics";
            } else if (id == "brightness") put("hammer", juce::jlimit(-1.0f, 1.0f, 2 * value - 1));
            else if (id == "resonance") put("sympathetic", juce::jlimit(0.0f, 1.0f, 2 * value));
            else if (id == "model") model = value;
            else if (id == "strings") toward = value;
            else if (id == "strings2") upright = juce::jmax(upright, value);
            else if (id.startsWith("strings")) others = juce::jmax(others, value);
        }
        // Before the per-piano weights, "strings" moved from the selected
        // model toward the other piano (0.4.1 buildToward).
        if (seenIds.contains("model") || seenIds.contains("strings")) {
            if (model < 0 || model > 1 || toward < 0 || toward > 1) return;
            upright = model >= .5f ? 1 - toward : toward;
            others = 1 - upright;
        }
        put("body", static_cast<float>(upright > others ? keyra::model::Body::upright : keyra::model::Body::concertGrand));
        // Sessions older than the Mechanics control played the action at
        // gain 1; the quieter default is for new instruments.
        if (!mechanics) put("mechanics", keyra::legacyMechanicsGain);
        if (program >= static_cast<int>(programs.size())) program = 0;
        state = converted;
    } else if (state.hasProperty("programName")) {
        if (const auto named = programNamed(state.getProperty("programName").toString()); named >= 0) program = named;
    } else if (program < static_cast<int>(std::size(programsBefore216))) {
        program = programNamed(programsBefore216[program]);
    }
    if (program < 0 || program >= static_cast<int>(programs.size())) return;
    // Reject malformed or future state atomically. Never apply half a preset.
    std::array<bool, ids.size()> seen {};
    bool recoveringImport = false;
    for (auto child : state) {
        if (!child.hasType("PARAM")) return;
        const auto id = child.getProperty("id").toString();
        size_t index = 0;
        while (index < ids.size() && id != ids[index]) ++index;
        if (index == ids.size() || seen[index]) return;
        const auto* parameter = parameters.getParameter(id);
        if (parameter == nullptr) return;
        if (!child.hasProperty("value")) {
            if (!recoveringImport && !oldImportLayout(state)) return;
            recoveringImport = true;
            child.setProperty("value", parameter->convertFrom0to1(parameter->getDefaultValue()), nullptr);
        }
        float value = 0;
        if (!parse(child.getProperty("value").toString(), value)
            || value < parameter->getNormalisableRange().start
            || value > parameter->getNormalisableRange().end) return;
        seen[index] = true;
    }
    // Materialise every new control before replaceState. Otherwise an
    // unchanged default can be saved as an empty PARAM on the next save.
    for (size_t i = 0; i < ids.size(); ++i) {
        if (seen[i]) continue;
        if (i < tubeIndex && schema != "1") return;
        auto* parameter = parameters.getParameter(ids[i]);
        juce::ValueTree child("PARAM");
        child.setProperty("id", ids[i], nullptr);
        child.setProperty("value", parameter->convertFrom0to1(parameter->getDefaultValue()), nullptr);
        state.appendChild(child, nullptr);
    }
    parameters.replaceState(state);
    currentProgram.store(program, std::memory_order_relaxed);
    publishPanelPedals();
    stateRestored.store(true, std::memory_order_release);
}

juce::AudioProcessorEditor* KeyraAudioProcessor::createEditor() { return new KeyraAudioProcessorEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KeyraAudioProcessor(); }
