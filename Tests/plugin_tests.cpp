#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <cstdlib>
#include <new>
#include <string>
#include <vector>

namespace allocationProbe { thread_local bool active = false; thread_local unsigned count = 0; }
void* operator new(std::size_t bytes)
{
    if (allocationProbe::active) ++allocationProbe::count;
    if (auto* memory = std::malloc(bytes == 0 ? 1 : bytes)) return memory;
    throw std::bad_alloc();
}
void* operator new[](std::size_t bytes) { return ::operator new(bytes); }
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete[](void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void* memory, std::size_t) noexcept { std::free(memory); }

namespace {
void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
void set(KeyraAudioProcessor& processor, const char* id, float value)
{
    auto* parameter = processor.parameters.getParameter(id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}
float raw(KeyraAudioProcessor& processor, const char* id)
{
    return processor.parameters.getRawParameterValue(id)->load();
}
template <typename A, typename B>
bool exactEqual(A a, B b) noexcept
{
    const double da = static_cast<double>(a);
    const double db = static_cast<double>(b);
    return !std::isnan(da) && !std::isnan(db) && !(da < db) && !(da > db);
}
// A session as Keyra 1.x saved it: schema 1 and its own parameters, the
// measured pianos' weights ("strings1" the grand's, "strings2" the
// upright's), Brightness and Resonance among them.
juce::MemoryBlock session1(int program, std::initializer_list<std::pair<const char*, const char*>> values)
{
    juce::XmlElement xml("KeyraState");
    xml.setAttribute("schemaVersion", 1);
    xml.setAttribute("program", program);
    for (const auto& [id, value] : values) {
        auto* parameter = xml.createNewChildElement("PARAM");
        parameter->setAttribute("id", id);
        parameter->setAttribute("value", value);
    }
    juce::MemoryBlock result;
    juce::AudioProcessor::copyXmlToBinary(xml, result);
    return result;
}
// A saved state without the removed parameters and with the added ones, as
// an earlier or a later version would save it.
juce::MemoryBlock edited(const juce::MemoryBlock& state, const juce::StringArray& removed,
    std::initializer_list<std::pair<const char*, const char*>> added)
{
    auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
    for (const auto& id : removed)
        for (auto* parameter : xml->getChildIterator())
            if (parameter->getStringAttribute("id") == id) { xml->removeChildElement(parameter, true); break; }
    for (const auto& [id, value] : added) {
        auto* parameter = xml->createNewChildElement("PARAM");
        parameter->setAttribute("id", id);
        parameter->setAttribute("value", value);
    }
    juce::MemoryBlock result;
    juce::AudioProcessor::copyXmlToBinary(*xml, result);
    return result;
}

void mechanicsStateCompatibility()
{
    KeyraAudioProcessor processor;
    auto* parameter = processor.parameters.getParameter("mechanics");
    const auto raw = [&] { return processor.parameters.getRawParameterValue("mechanics")->load(); };
    require(exactEqual(raw(), .175f), "fresh Mechanics gain is not the chosen quieter default");
    require(exactEqual(parameter->getDefaultValue(), .0875f), "Mechanics host default is not raw gain .175");
    require(exactEqual(parameter->getNormalisableRange().start, 0) && exactEqual(parameter->getNormalisableRange().end, 2),
        "Mechanics host range changed");
    for (int i = 0; i <= 100; ++i) {
        const auto normalised = static_cast<float>(i) / 100;
        require(std::abs(parameter->convertFrom0to1(normalised) - 2 * normalised) < 1e-7f
            && std::abs(parameter->convertTo0to1(2 * normalised) - normalised) < 1e-7f,
            "Mechanics GUI taper changed legacy host automation mapping");
        parameter->setValueNotifyingHost(normalised);
        require(exactEqual(raw(), 2 * normalised), "Mechanics host automation no longer sets raw gain");
    }

    juce::MemoryBlock state;
    processor.getStateInformation(state);
    const auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
    require(xml != nullptr && xml->getIntAttribute("schemaVersion") == 2,
        "the saved-state schema is not the physical piano's");
    // Explicit values in 1.x sessions are physical gains, not knob
    // positions. Include both previous and current default values.
    for (const auto* value : { "0", "0.175", "0.35", "0.5", "1", "2" }) {
        const auto legacy = session1(0, { { "brightness", "0.82" }, { "mechanics", value } });
        set(processor, "mechanics", .63f);
        processor.setStateInformation(legacy.getData(), static_cast<int>(legacy.getSize()));
        require(exactEqual(raw(), juce::String(value).getFloatValue()), "explicit legacy Mechanics gain was reinterpreted");
    }
    const auto missing = session1(0, { { "brightness", "0.82" } });
    for (const auto previous : { 0.0f, .175f, .35f, 2.0f }) {
        set(processor, "mechanics", previous);
        set(processor, "hammer", .1f);
        processor.setStateInformation(missing.getData(), static_cast<int>(missing.getSize()));
        require(exactEqual(raw(), 1), "state without Mechanics did not restore historical gain 1");
        require(std::abs(processor.parameters.getRawParameterValue("hammer")->load() - .64f) < 1e-6f,
            "legacy Mechanics migration prevented the rest of the state restoring");
    }
    set(processor, "mechanics", .35f);
    for (int program = 0; program < processor.getNumPrograms(); ++program) {
        processor.setCurrentProgram(program);
        require(exactEqual(raw(), .35f), "factory preset overwrote the user's Mechanics balance");
    }
}

juce::Slider* mechanicsSlider(juce::Component& component)
{
    if (auto* slider = dynamic_cast<juce::Slider*>(&component); slider != nullptr && slider->getName() == "MECHANICS")
        return slider;
    for (auto* child : component.getChildren())
        if (auto* slider = mechanicsSlider(*child)) return slider;
    return nullptr;
}

void mechanicsEditorMapping()
{
    KeyraAudioProcessor processor;
    auto& parameter = *processor.parameters.getParameter("mechanics");
    struct HostEvents final : juce::AudioProcessorParameter::Listener {
        explicit HostEvents(juce::AudioProcessorParameter& p) : parameter(p) { parameter.addListener(this); }
        ~HostEvents() override { parameter.removeListener(this); }
        void parameterValueChanged(int, float) override { ++values; }
        void parameterGestureChanged(int, bool starting) override { if (starting) ++starts; else ++ends; }
        juce::AudioProcessorParameter& parameter;
        int values = 0, starts = 0, ends = 0;
    } events(parameter);
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    require(editor != nullptr, "Mechanics editor could not be created");
    auto* slider = mechanicsSlider(*editor);
    require(slider != nullptr, "Mechanics slider is not exposed in the editor");
    require(events.values == 0 && events.starts == 0 && events.ends == 0,
        "opening the editor wrote Mechanics automation");
    require(exactEqual(slider->getMinimum(), 0) && exactEqual(slider->getMaximum(), 2) && exactEqual(slider->getValue(), .175f),
        "Mechanics slider lost the physical gain range or fresh default");
    require(std::abs(slider->valueToProportionOfLength(slider->getValue()) - .4) < 1e-6
        && slider->getTextFromValue(slider->getValue()) == "40%"
        && std::abs(slider->getValueFromText("40%") - .175) < 1e-6,
        "Mechanics fresh gain does not display and parse as 40 percent");
    require(exactEqual(slider->proportionOfLengthToValue(0), 0) && exactEqual(slider->proportionOfLengthToValue(1), 2),
        "Mechanics knob no longer reaches both physical gain endpoints");

    // A host still writes its old linear value; the editor alone uses the
    // perceptual travel. Host feedback must not restore the linear GUI range.
    parameter.setValueNotifyingHost(.5f);
    require(exactEqual(slider->getValue(), 1) && exactEqual(parameter.getValue(), .5f)
        && std::abs(slider->valueToProportionOfLength(1) - .770502939) < 1e-6
        && slider->getTextFromValue(1) == "77%",
        "host automation changed the Mechanics gain or discarded its GUI taper");
    slider->setValue(slider->proportionOfLengthToValue(.4), juce::sendNotificationSync);
    require(std::abs(parameter.convertFrom0to1(parameter.getValue()) - .175f) < 1e-6f
        && std::abs(parameter.getValue() - .0875f) < 1e-6f,
        "40 percent Mechanics knob movement did not write physical gain .175");

    set(processor, "mechanics", 1);
    require(slider->isDoubleClickReturnEnabled() && exactEqual(slider->getDoubleClickReturnValue(), .175f),
        "Mechanics double-click is not configured for the chosen default");
    const auto valuesBefore = events.values, startsBefore = events.starts, endsBefore = events.ends;
    const juce::MouseEvent doubleClick(juce::Desktop::getInstance().getMainMouseSource(), {}, {},
        0, 0, 0, 0, 0, slider, slider, {}, {}, {}, 2, false);
    slider->mouseDoubleClick(doubleClick);
    require(exactEqual(parameter.getValue(), .0875f) && slider->getTextFromValue(slider->getValue()) == "40%",
        "Mechanics double-click did not restore the quieter default");
    require(events.values == valuesBefore + 1 && events.starts == startsBefore + 1 && events.ends == endsBefore + 1,
        "Mechanics double-click did not notify the host with one balanced gesture");

    editor.reset();
    set(processor, "mechanics", .35f);
    const auto reopenValues = events.values, reopenStarts = events.starts, reopenEnds = events.ends;
    editor.reset(processor.createEditor());
    slider = mechanicsSlider(*editor);
    require(slider != nullptr && exactEqual(slider->getValue(), .35f) && exactEqual(parameter.getValue(), .175f)
        && slider->getTextFromValue(slider->getValue()) == "52%"
        && std::abs(slider->valueToProportionOfLength(slider->getValue()) - .519141433) < 1e-6,
        "reopening the editor reinterpreted a stored Mechanics gain");
    require(events.values == reopenValues && events.starts == reopenStarts && events.ends == reopenEnds,
        "reopening the editor wrote Mechanics automation");
}

juce::Slider* findSliderNamed(juce::Component& component, const char* name)
{
    if (auto* slider = dynamic_cast<juce::Slider*>(&component); slider != nullptr && slider->getName() == name)
        return slider;
    for (auto* child : component.getChildren())
        if (auto* slider = findSliderNamed(*child, name)) return slider;
    return nullptr;
}

void tuningEditorControls()
{
    KeyraAudioProcessor processor;
    set(processor, "tuning", 440.15f);
    auto& parameter = *processor.parameters.getParameter("tuning");
    struct HostEvents final : juce::AudioProcessorParameter::Listener {
        explicit HostEvents(juce::AudioProcessorParameter& p) : parameter(p) { parameter.addListener(this); }
        ~HostEvents() override { parameter.removeListener(this); }
        void parameterValueChanged(int, float) override { ++values; }
        void parameterGestureChanged(int, bool starting) override { if (starting) ++starts; else ++ends; }
        juce::AudioProcessorParameter& parameter;
        int values = 0, starts = 0, ends = 0;
    } events(parameter);

    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    require(editor != nullptr, "Tuning editor could not be created");
    require(events.values == 0 && events.starts == 0 && events.ends == 0,
        "opening the editor on non-grid tuning wrote host automation");
    auto* slider = findSliderNamed(*editor, "A4 TUNING");
    require(slider != nullptr, "A4 TUNING slider is not exposed in the editor");
    require(exactEqual(slider->getMinimum(), 415.0) && exactEqual(slider->getMaximum(), 466.0)
        && exactEqual(slider->getInterval(), 0.1),
        "A4 TUNING slider does not have the expected 415..466 / 0.1 Hz range");

    juce::Button *plus = nullptr, *minus = nullptr;
    for (auto* child : slider->getChildren()) {
        if (auto* btn = dynamic_cast<juce::Button*>(child)) {
            if (btn->getButtonText() == "+") plus = btn;
            else if (btn->getButtonText() == "-") minus = btn;
        }
    }
    require(plus != nullptr && minus != nullptr, "A4 TUNING IncDecButtons are missing");
    require(plus->onClick != nullptr && minus->onClick != nullptr, "A4 TUNING button callbacks missing");
    set(processor, "tuning", 440.0f);
    plus->onClick();
    require(std::abs(raw(processor, "tuning") - 440.1f) < 1e-4f,
        "clicking A4 TUNING '+' did not increment by 0.1 Hz");
    minus->onClick();
    require(std::abs(raw(processor, "tuning") - 440.0f) < 1e-4f,
        "clicking A4 TUNING '-' did not decrement by 0.1 Hz");

    KeyraAboutArea* about = nullptr;
    for (auto* child : editor->getChildren())
        if (auto* found = dynamic_cast<KeyraAboutArea*>(child)) about = found;
    require(about != nullptr && !about->getBounds().isEmpty(), "About hit area missing");
    for (auto* child : editor->getChildren())
        if (auto* combo = dynamic_cast<juce::ComboBox*>(child))
            require(!about->getBounds().intersects(combo->getBounds()),
                "About hit area overlaps a ComboBox header control");
}

std::vector<float> render(int block)
{
    KeyraAudioProcessor processor;
    processor.prepareToPlay(48000, block);
    struct Event { int frame; juce::MidiMessage message; };
    const std::array<Event, 13> events {{
        { 0, juce::MidiMessage::noteOn(1, 12, 1.0f) },
        { 37, juce::MidiMessage::controllerEvent(1, 64, 90) },
        { 37, juce::MidiMessage::noteOn(1, 14, 1.0f) },
        { 37, juce::MidiMessage::noteOn(1, 60, .7f) },
        { 123, juce::MidiMessage::noteOn(1, 67, .5f) },
        { 1001, juce::MidiMessage::noteOff(1, 60) },
        { 1179, juce::MidiMessage::noteOn(1, 13, 1.0f) },
        { 2031, juce::MidiMessage::noteOff(1, 67) },
        { 4057, juce::MidiMessage::controllerEvent(1, 64, 0) },
        { 4101, juce::MidiMessage::noteOff(1, 14) },
        { 5001, juce::MidiMessage::noteOff(1, 13) },
        { 6001, juce::MidiMessage::controllerEvent(1, 1, 100) },
        { 7000, juce::MidiMessage::noteOff(1, 12) }
    }};
    std::vector<float> result(16384);
    for (int frame = 0; frame < 8192; frame += block) {
        const auto size = std::min(block, 8192 - frame);
        juce::AudioBuffer<float> buffer(2, size);
        juce::MidiBuffer midi;
        for (const auto& event : events)
            if (event.frame >= frame && event.frame < frame + size)
                midi.addEvent(event.message, event.frame - frame);
        const auto allocationCount = allocationProbe::count;
        allocationProbe::active = true;
        processor.processBlock(buffer, midi);
        allocationProbe::active = false;
        require(allocationProbe::count == allocationCount, "plugin allocated while rendering MIDI/pedals");
        require(midi.isEmpty(), "synth leaked input MIDI");
        for (int i = 0; i < size; ++i) {
            result[static_cast<size_t>((frame + i) * 2)] = buffer.getSample(0, i);
            result[static_cast<size_t>((frame + i) * 2 + 1)] = buffer.getSample(1, i);
        }
    }
    return result;
}

double sostenutoOrder(bool pedalFirst)
{
    KeyraAudioProcessor processor;
    processor.prepareToPlay(48000, 24000);
    juce::AudioBuffer<float> audio(2, 24000);
    juce::MidiBuffer midi;
    const auto note = juce::MidiMessage::noteOn(1, 60, .8f);
    const auto pedal = juce::MidiMessage::noteOn(1, 13, 1.0f);
    midi.addEvent(pedalFirst ? pedal : note, 8);
    midi.addEvent(pedalFirst ? note : pedal, 8);
    midi.addEvent(juce::MidiMessage::noteOff(1, 60), 96);
    processor.processBlock(audio, midi);
    return audio.getRMSLevel(0, 20000, 4000);
}

void channelWideReleaseOwnership(int controller, int note, int releaseChannel)
{
    KeyraAudioProcessor guiRelease, reference;
    guiRelease.prepareToPlay(48000, 256);
    reference.prepareToPlay(48000, 256);
    juce::AudioBuffer<float> actual(2, 256), expected(2, 256);
    juce::MidiBuffer actualMidi, expectedMidi;
    guiRelease.enqueueKeyboard(true, note, .8f);
    reference.enqueueKeyboard(true, note, .8f);
    guiRelease.processBlock(actual, actualMidi);
    reference.processBlock(expected, expectedMidi);

    const auto channelRelease = juce::MidiMessage::controllerEvent(releaseChannel, controller, 0);
    actualMidi.addEvent(channelRelease, 16);
    expectedMidi.addEvent(channelRelease, 16);
    if (releaseChannel == 1) {
        // The panic removed the GUI-owned press. A new host press of the
        // same key must not be consumed by the old GUI mouse-up afterwards.
        const auto hostPress = juce::MidiMessage::noteOn(1, note, .8f);
        actualMidi.addEvent(hostPress, 64);
        expectedMidi.addEvent(hostPress, 64);
    }
    guiRelease.processBlock(actual, actualMidi);
    reference.processBlock(expected, expectedMidi);

    guiRelease.enqueueKeyboard(false, note, 0);
    if (releaseChannel == 2) {
        // Another channel's panic leaves GUI ownership intact. Its GUI
        // mouse-up must still deliver the normal channel-1 note-off.
        expectedMidi.addEvent(juce::MidiMessage::noteOff(1, note), 0);
    }
    guiRelease.processBlock(actual, actualMidi);
    reference.processBlock(expected, expectedMidi);

    for (int channel = 0; channel < 2; ++channel)
        for (int frame = 0; frame < 256; ++frame)
            require(exactEqual(actual.getSample(channel, frame), expected.getSample(channel, frame)),
                "channel-wide MIDI release corrupted GUI/host piano ownership");
    require(exactEqual(guiRelease.softLevel.load(), reference.softLevel.load())
        && exactEqual(guiRelease.sostenutoLevel.load(), reference.sostenutoLevel.load())
        && exactEqual(guiRelease.sustainLevel.load(), reference.sustainLevel.load()),
        "channel-wide MIDI release corrupted GUI/host pedal ownership");
    if (note == 60)
        require(expected.getMagnitude(0, 256) > 1e-8f, "ownership piano witness was silent");
    else {
        const auto depth = note == 12 ? reference.softLevel.load()
            : note == 13 ? reference.sostenutoLevel.load() : reference.sustainLevel.load();
        require(releaseChannel == 1 ? depth > .99f : depth < .001f,
            "ownership pedal witness did not reach its expected state");
    }
}

// An overflowing GUI queue must release the GUI's sounding note exactly as
// its key-up would. Silence is no witness: after a key-up the strike's body
// knock and board noise ring on at their own decay, near -100 dBFS a second
// later. A held copy shows that a stuck note would differ.
void keyboardOverflowRelease()
{
    enum class Ending { overflow, keyUp, held };
    const auto play = [](Ending ending) {
        KeyraAudioProcessor gui;
        gui.prepareToPlay(48000, 128);
        set(gui, "sympathetic", 0);
        juce::AudioBuffer<float> audio(2, 128);
        juce::MidiBuffer midi;
        gui.enqueueKeyboard(true, 60, .8f);
        gui.processBlock(audio, midi);
        if (ending == Ending::overflow)
            for (int i = 0; i < 255; ++i) gui.enqueueKeyboard(true, 60, .8f);
        if (ending != Ending::held) gui.enqueueKeyboard(false, 60, 0);
        std::vector<float> result;
        for (int block = 0; block < 375; ++block) {
            gui.processBlock(audio, midi);
            for (int channel = 0; channel < 2; ++channel)
                for (int frame = 0; frame < 128; ++frame) result.push_back(audio.getSample(channel, frame));
        }
        return result;
    };
    const auto overflowed = play(Ending::overflow), keyUp = play(Ending::keyUp), held = play(Ending::held);
    require(held != keyUp, "keyboard overflow witness ignored its key-up");
    require(overflowed == keyUp, "keyboard overflow failed to release an already sounding GUI note");
}

double releaseTailRms(KeyraAudioProcessor& proc)
{
    juce::AudioBuffer<float> audio(2, 128);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, .8f), 0);
    for (int b = 0; b < 8; ++b) {
        proc.processBlock(audio, midi);
        midi.clear();
    }
    midi.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
    double sumSq = 0.0;
    for (int b = 0; b < 200; ++b) {
        proc.processBlock(audio, midi);
        midi.clear();
        if (b >= 150) {
            for (int i = 0; i < 128; ++i) {
                const double s = audio.getSample(0, i);
                sumSq += s * s;
            }
        }
    }
    return std::sqrt(sumSq / (50.0 * 128.0));
}

void bypassAndLiveStateSync()
{
    // 1. Bypass pedal sync & unbypass no-thump + positive sustain witness.
    KeyraAudioProcessor bp;
    set(bp, "gain", .7f);
    set(bp, "sympathetic", 0.0f);
    bp.prepareToPlay(48000, 128);
    juce::AudioBuffer<float> audio(2, 128);
    juce::MidiBuffer midi;
    bp.processBlockBypassed(audio, midi);
    set(bp, "sustain", 1.0f);
    set(bp, "soft", .4f);
    {
        const auto allocBefore = allocationProbe::count;
        allocationProbe::active = true;
        bp.processBlockBypassed(audio, midi);
        allocationProbe::active = false;
        require(allocationProbe::count == allocBefore, "repeated processBlockBypassed allocated");
    }
    require(bp.sustainLevel.load() > .99f && std::abs(bp.softLevel.load() - .4f) < 1e-5f,
        "processBlockBypassed did not sync panel pedal changes");
    for (int b = 0; b < 8; ++b) {
        bp.processBlock(audio, midi);
        require(exactEqual(audio.getMagnitude(0, 128), 0.0f),
            "unbypassing with sustain=1 produced phantom sustain thump");
    }
    set(bp, "soft", 0.0f);
    KeyraAudioProcessor dryRef;
    set(dryRef, "gain", .7f);
    set(dryRef, "sympathetic", 0.0f);
    dryRef.prepareToPlay(48000, 128);
    require(releaseTailRms(bp) > releaseTailRms(dryRef) * 3.0,
        "sustain pedal synced during bypass was not active after unbypass");

    // 2. bypass -> setStateInformation -> unbypass.
    bp.processBlockBypassed(audio, midi);
    KeyraAudioProcessor stateSrc;
    set(stateSrc, "gain", .7f);
    set(stateSrc, "sustain", 1.0f);
    set(stateSrc, "soft", .5f);
    set(stateSrc, "sympathetic", 0.0f);
    juce::MemoryBlock stateBin;
    stateSrc.getStateInformation(stateBin);
    bp.setStateInformation(stateBin.getData(), static_cast<int>(stateBin.getSize()));
    require(bp.sustainLevel.load() > .99f && std::abs(bp.softLevel.load() - .5f) < 1e-5f,
        "setStateInformation during bypass did not publish pedal snapshots");
    for (int b = 0; b < 8; ++b) {
        bp.processBlock(audio, midi);
        require(exactEqual(audio.getMagnitude(0, 128), 0.0f),
            "unbypassing after setStateInformation produced phantom sustain thump");
    }

    // 3. Live setStateInformation (schema-2 and schema-1) without prepareToPlay/reset,
    // plus rejected/corrupt payloads must NOT trigger stateRestored or cut active voices.
    KeyraAudioProcessor live;
    set(live, "gain", .7f);
    set(live, "sympathetic", 0.0f);
    live.prepareToPlay(48000, 128);
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, .9f), 0);
    float activePeak = 0.0f;
    for (int b = 0; b < 12; ++b) {
        live.processBlock(audio, midi);
        midi.clear();
        activePeak = std::max(activePeak, audio.getMagnitude(0, 128));
    }
    require(activePeak > 1e-4f, "live state test initial strike failed to sound");

    live.setStateInformation(nullptr, 16);
    live.setStateInformation("abc", 0);
    std::vector<char> oversized(1024 * 1024 + 1, 'x');
    live.setStateInformation(oversized.data(), static_cast<int>(oversized.size()));
    {
        juce::XmlElement wrongTag("WrongState");
        juce::MemoryBlock bin;
        juce::AudioProcessor::copyXmlToBinary(wrongTag, bin);
        live.setStateInformation(bin.getData(), static_cast<int>(bin.getSize()));
        juce::XmlElement badSchema("KeyraState");
        badSchema.setAttribute("schemaVersion", 99);
        badSchema.setAttribute("program", 0);
        juce::MemoryBlock badSchemaBin;
        juce::AudioProcessor::copyXmlToBinary(badSchema, badSchemaBin);
        live.setStateInformation(badSchemaBin.getData(), static_cast<int>(badSchemaBin.getSize()));
    }
    live.processBlock(audio, midi);
    require(audio.getMagnitude(0, 128) > 1e-4f,
        "rejected setStateInformation payload killed active voice");

    live.setStateInformation(stateBin.getData(), static_cast<int>(stateBin.getSize()));
    require(live.sustainLevel.load() > .99f && std::abs(live.softLevel.load() - .5f) < 1e-5f,
        "live schema-2 setStateInformation did not publish panel pedals immediately");
    {
        const auto allocBefore = allocationProbe::count;
        allocationProbe::active = true;
        for (int b = 0; b < 8; ++b) {
            live.processBlock(audio, midi);
            require(exactEqual(audio.getMagnitude(0, 128), 0.0f),
                "live schema-2 setStateInformation leaked old voice or phantom sustain thump");
        }
        allocationProbe::active = false;
        require(allocationProbe::count == allocBefore, "live processBlock after setStateInformation allocated");
    }
    set(live, "soft", 0.0f);
    require(releaseTailRms(live) > releaseTailRms(dryRef) * 3.0,
        "live schema-2 setStateInformation did not engage restored sustain pedal");

    // Live schema-1 restore while a voice is sounding.
    midi.addEvent(juce::MidiMessage::noteOn(1, 64, .9f), 0);
    for (int b = 0; b < 12; ++b) {
        live.processBlock(audio, midi);
        midi.clear();
    }
    const auto liveSchema1 = session1(1, { { "gain", "0.7" }, { "sustain", "1" }, { "brightness", "0.8" } });
    live.setStateInformation(liveSchema1.getData(), static_cast<int>(liveSchema1.getSize()));
    require(live.sustainLevel.load() > .99f,
        "live schema-1 setStateInformation did not publish panel sustain immediately");
    for (int b = 0; b < 8; ++b) {
        live.processBlock(audio, midi);
        require(exactEqual(audio.getMagnitude(0, 128), 0.0f),
            "live schema-1 setStateInformation leaked old voice or phantom sustain thump");
    }

    // 4. Pre-prepareToPlay enqueueKeyboard is drained on prepareToPlay.
    KeyraAudioProcessor pre;
    pre.enqueueKeyboard(true, 60, .9f);
    pre.prepareToPlay(48000, 128);
    for (int b = 0; b < 8; ++b) {
        pre.processBlock(audio, midi);
        require(exactEqual(audio.getMagnitude(0, 128), 0.0f),
            "pre-prepareToPlay queued GUI note played after prepareToPlay");
    }
}

void sparseBusAndMidiCoverage()
{
    // Sparse aux bus: main stereo + mono Tube only (other 4 aux buses disabled), plus invalid layouts.
    KeyraAudioProcessor plain, sparse;
    auto layout = sparse.getBusesLayout();
    for (int bus = 1; bus <= keyra::model::micCount; ++bus) {
        layout.outputBuses.getReference(bus) = bus == 1 + keyra::model::micTube
            ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::disabled();
    }
    require(sparse.isBusesLayoutSupported(layout) && sparse.setBusesLayout(layout),
        "sparse main+tube bus layout was rejected");
    {
        auto badIn = sparse.getBusesLayout();
        badIn.inputBuses.getReference(0) = juce::AudioChannelSet::mono();
        require(!sparse.isBusesLayoutSupported(badIn), "mono Resonator In bus was accepted");
        auto goodIn = sparse.getBusesLayout();
        goodIn.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
        require(sparse.isBusesLayoutSupported(goodIn), "stereo Resonator In bus was rejected");
        auto badMain = sparse.getBusesLayout();
        badMain.outputBuses.getReference(0) = juce::AudioChannelSet::mono();
        require(!sparse.isBusesLayoutSupported(badMain), "mono main output was accepted");
        auto badClose = sparse.getBusesLayout();
        badClose.outputBuses.getReference(1) = juce::AudioChannelSet::mono();
        require(!sparse.isBusesLayoutSupported(badClose), "mono Close mic bus was accepted");
        auto badTube = sparse.getBusesLayout();
        badTube.outputBuses.getReference(1 + keyra::model::micTube) = juce::AudioChannelSet::stereo();
        require(!sparse.isBusesLayoutSupported(badTube), "stereo Tube mic bus was accepted");
        auto badMech = sparse.getBusesLayout();
        badMech.outputBuses.getReference(1 + keyra::model::micCount) = juce::AudioChannelSet::mono();
        require(!sparse.isBusesLayoutSupported(badMech), "mono Mechanics output bus was accepted");
    }
    plain.prepareToPlay(48000, 128);
    sparse.prepareToPlay(48000, 128);
    require(plain.getTotalNumOutputChannels() == 2 && sparse.getTotalNumOutputChannels() == 3,
        "unexpected channel count for sparse main+tube layout");
    juce::AudioBuffer<float> plainBuf(2, 128), sparseBuf(3, 128);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, .8f), 0);
    float tubePeak = 0.0f;
    for (int b = 0; b < 40; ++b) {
        auto m1 = midi, m2 = midi;
        plain.processBlock(plainBuf, m1);
        sparse.processBlock(sparseBuf, m2);
        midi.clear();
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 128; ++i)
                require(exactEqual(plainBuf.getSample(ch, i), sparseBuf.getSample(ch, i)),
                    "sparse main+tube layout altered main stereo output");
        tubePeak = std::max(tubePeak, sparseBuf.getMagnitude(2, 0, 128));
    }
    require(tubePeak > 1e-3f, "sparse main+tube mono output was silent");

    // Pitch bend (0xE0), release velocity (0x80), and 0x90 vel 0 note-off.
    const auto playPitchOrRelease = [](int mode) {
        KeyraAudioProcessor p;
        p.prepareToPlay(48000, 128);
        juce::AudioBuffer<float> audio(2, 128);
        juce::MidiBuffer playMidi;
        std::vector<float> out;
        for (int b = 0; b < 24; ++b) {
            playMidi.clear();
            if (b == 0) playMidi.addEvent(juce::MidiMessage::noteOn(1, 60, .8f), 0);
            if (mode == 1 && b == 2) playMidi.addEvent(juce::MidiMessage::pitchWheel(1, 16383), 0);
            if (b == 8) {
                if (mode == 2) playMidi.addEvent(juce::MidiMessage::noteOff(1, 60, 1.0f), 0);
                else if (mode == 3) playMidi.addEvent(juce::MidiMessage::noteOff(1, 60, 0.05f), 0);
                else if (mode == 4) playMidi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(0)), 0);
            }
            p.processBlock(audio, playMidi);
            for (int i = 0; i < 128; ++i) out.push_back(audio.getSample(0, i));
        }
        return out;
    };
    const auto held = playPitchOrRelease(0), bent = playPitchOrRelease(1);
    const auto fastRel = playPitchOrRelease(2), slowRel = playPitchOrRelease(3), velZeroOff = playPitchOrRelease(4);
    require(held != bent, "MIDI pitch bend (0xE0) did not alter output");
    require(fastRel != slowRel, "MIDI release velocity (0x80) did not alter release");
    require(velZeroOff != held, "MIDI note-on velocity 0 did not release note");
}

void editorViewsThemeAndPresets()
{
    KeyraAudioProcessor proc;
    auto& hammer = *proc.parameters.getParameter("hammer");
    struct Listener final : juce::AudioProcessorParameter::Listener {
        explicit Listener(juce::AudioProcessorParameter& p) : param(p) { param.addListener(this); }
        ~Listener() override { param.removeListener(this); }
        void parameterValueChanged(int, float) override { ++values; }
        void parameterGestureChanged(int, bool starting) override { if (starting) ++starts; else ++ends; }
        juce::AudioProcessorParameter& param;
        int values = 0, starts = 0, ends = 0;
    } listener(hammer);

    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    require(editor != nullptr && editor->isOpaque(), "editor missing or not marked opaque");
    auto& lf = editor->getLookAndFeel();
    const auto sliderBg = lf.findColour(juce::Slider::textBoxBackgroundColourId);
    require(sliderBg.getAlpha() == 0 && sliderBg.withAlpha(1.0f) == juce::Colour(0xffeee8dc),
        "slider textBoxBackgroundColourId does not resolve to ivory when opaque");
    require(lf.findColour(juce::Label::backgroundWhenEditingColourId) == juce::Colour(0xffeee8dc)
        && lf.findColour(juce::TextEditor::backgroundColourId) == juce::Colour(0xffeee8dc)
        && lf.findColour(juce::PopupMenu::backgroundColourId) == juce::Colour(0xffeee8dc)
        && lf.findColour(juce::TooltipWindow::backgroundColourId) == juce::Colour(0xffeee8dc)
        && lf.findColour(juce::AlertWindow::backgroundColourId) == juce::Colour(0xffeee8dc),
        "editor editing or popup surfaces are not themed in ivory");

    std::array<KeyraTab*, 4> tabs {};
    for (auto* child : editor->getChildren()) {
        if (auto* tab = dynamic_cast<KeyraTab*>(child)) {
            if (tab->getName() == "PIANO") tabs[0] = tab;
            else if (tab->getName() == "BODY") tabs[1] = tab;
            else if (tab->getName() == "MICS") tabs[2] = tab;
            else if (tab->getName() == "PREP") tabs[3] = tab;
        }
    }
    for (size_t i = 0; i < tabs.size(); ++i)
        require(tabs[i] != nullptr, "missing KeyraTab child");
    for (size_t i : { 1u, 2u, 3u, 0u }) {
        tabs[i]->setToggleState(true, juce::sendNotificationSync);
        require(proc.editorView == static_cast<int>(i), "clicking KeyraTab did not switch editorView");
    }

    juce::Image fullImg(juce::Image::ARGB, 980, 560, true), clipImg(juce::Image::ARGB, 980, 560, true);
    {
        juce::Graphics gFull(fullImg);
        editor->paint(gFull);
        juce::Graphics gClip(clipImg);
        gClip.reduceClipRegion(852, 75, 56, 7);
        editor->paint(gClip);
    }
    for (int y = 75; y < 82; ++y)
        for (int x = 852; x < 908; ++x) {
            const auto a = clipImg.getPixelAt(x, y), b = fullImg.getPixelAt(x, y);
            require(a.getAlpha() == b.getAlpha()
                && std::abs(static_cast<int>(a.getRed()) - static_cast<int>(b.getRed())) <= 1
                && std::abs(static_cast<int>(a.getGreen()) - static_cast<int>(b.getGreen())) <= 1
                && std::abs(static_cast<int>(a.getBlue()) - static_cast<int>(b.getBlue())) <= 1,
                "clipped editor paint diverged from full paint inside panel bounds");
        }

    juce::Component hostWindow;
    hostWindow.setBounds(300, 200, 1400, 900);
    hostWindow.addAndMakeVisible(*editor);
    editor->setTopLeftPosition(250, 150);

    KeyraAboutArea* about = nullptr;
    for (auto* child : editor->getChildren())
        if (auto* found = dynamic_cast<KeyraAboutArea*>(child)) about = found;
    require(about != nullptr && about->onClick != nullptr, "About hit area callback missing");
    about->onClick();
    juce::AlertWindow* alert = nullptr;
    for (auto* child : editor->getChildren())
        if (auto* found = dynamic_cast<juce::AlertWindow*>(child)) alert = found;
    require(alert != nullptr && &alert->getLookAndFeel() == &lf && alert->isCurrentlyModal(),
        "About AlertWindow was not parented/modal with KeyraLookAndFeel");
    require(editor->getLocalBounds().contains(alert->getBounds()),
        "About AlertWindow escaped offset editor local bounds");
    require(alert->findColour(juce::AlertWindow::backgroundColourId) == juce::Colour(0xffeee8dc)
        && alert->findColour(juce::AlertWindow::textColourId) == juce::Colour(0xff302c26),
        "About AlertWindow colours do not match ivory/ink theme");
    juce::Image alertCanvas(juce::Image::ARGB, alert->getWidth(), alert->getHeight(), true);
    {
        juce::Graphics gAlert(alertCanvas);
        alert->paintEntireComponent(gAlert, true);
    }
    bool hasIvoryBg = false, hasDarkInkText = false;
    for (int y = 0; y < alertCanvas.getHeight(); ++y) {
        for (int x = 0; x < alertCanvas.getWidth(); ++x) {
            const auto px = alertCanvas.getPixelAt(x, y);
            if (px == juce::Colour(0xffeee8dc)) hasIvoryBg = true;
            if (px.getAlpha() == 255 && px.getRed() < 90 && px.getGreen() < 90 && px.getBlue() < 90)
                hasDarkInkText = true;
        }
    }
    require(hasIvoryBg && hasDarkInkText,
        "About AlertWindow paint did not render dark ink text on ivory background");

    // Destroying the editor while the modal About box is still open must cleanly teardown with zero leaks.
    hostWindow.removeChildComponent(editor.get());
    editor.reset();

    // Host setCurrentProgram sends no gestures; editor selectProgramFromEditor wraps gestures.
    proc.setCurrentProgram(3);
    require(listener.values > 0 && listener.starts == 0 && listener.ends == 0 && proc.getCurrentProgram() == 3,
        "host setCurrentProgram emitted parameter gestures or failed");
    const auto vBefore = listener.values;
    proc.selectProgramFromEditor(0);
    require(listener.values > vBefore && listener.starts > 0 && listener.starts == listener.ends && proc.getCurrentProgram() == 0,
        "selectProgramFromEditor did not emit balanced parameter gestures");
    proc.selectProgramFromEditor(-1);
    proc.selectProgramFromEditor(proc.getNumPrograms());
    require(proc.getCurrentProgram() == 0, "out-of-range selectProgramFromEditor mutated currentProgram");
}
}

int main()
{
    try {
#if JUCE_LINUX || JUCE_BSD
        // JUCE installs its X error handlers only for a standalone app
        // (juce_XWindowSystem_linux.cpp); a plug-in has its host's. Without
        // them Xlib's own handler exits the process on the BadAtom a display
        // with no window manager (xvfb on CI) answers a desktop window's
        // state queries with, as the About box's are.
        juce::JUCEApplicationBase::createInstance = []() -> juce::JUCEApplicationBase* { return nullptr; };
#endif
        juce::ScopedJuceInitialiser_GUI initialise;
        mechanicsStateCompatibility();
        mechanicsEditorMapping();
        tuningEditorControls();
        bypassAndLiveStateSync();
        sparseBusAndMidiCoverage();
        editorViewsThemeAndPresets();
        KeyraAudioProcessor processor;
        set(processor, "hammer", .83f);
        set(processor, "mute", .37f);
        set(processor, "tuning", 442.3f);
        juce::MemoryBlock state;
        processor.getStateInformation(state);
        KeyraAudioProcessor restored;
        restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        require(std::abs(raw(restored, "hammer") - .83f) < 1e-5f, "the hammers were not restored");
        require(std::abs(raw(restored, "tuning") - 442.3f) < 1e-3f, "tuning not restored");
        const auto before = restored.parameters.copyState().toXmlString();
        const auto bad = [&state](const char* value) {
            auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
            for (auto* parameter : xml->getChildIterator())
                if (parameter->getStringAttribute("id") == "hammer") parameter->setAttribute("value", value);
            juce::MemoryBlock result;
            juce::AudioProcessor::copyXmlToBinary(*xml, result);
            return result;
        };
        for (const auto* value : { "NaN", "900", "-2", "garbage", "0.5junk" }) {
            const auto data = bad(value);
            restored.setStateInformation(data.getData(), static_cast<int>(data.getSize()));
            require(restored.parameters.copyState().toXmlString() == before, "invalid state changed parameters");
        }
        // A state missing a parameter, or with one this version does not
        // have, is refused whole.
        for (const auto& data : { edited(state, { "lid" }, {}), edited(state, {}, { { "pedalNoise", "0.5" } }) }) {
            restored.setStateInformation(data.getData(), static_cast<int>(data.getSize()));
            require(restored.parameters.copyState().toXmlString() == before, "an incomplete or unknown state changed parameters");
        }
        {
            // A preset is a piano, how it is kept and where it is heard from:
            // it sets all of that and leaves the output, the tuning, the
            // action's level, the felt mute and the pedals. The session keeps
            // it, and its program.
            KeyraAudioProcessor chosen;
            set(chosen, "gain", .5f);
            set(chosen, "tuning", 443.0f);
            set(chosen, "mechanics", .5f);
            set(chosen, "mute", .2f);
            set(chosen, "sustain", .6f);
            for (const char* inv : { "invertClose", "invertXY", "invertLive", "invertDistant", "invertTube" })
                set(chosen, inv, 1.0f);
            for (int program = 0; program < chosen.getNumPrograms(); ++program) {
                // From any other piano, so every field is seen to be set.
                chosen.setCurrentProgram((program + 5) % chosen.getNumPrograms());
                chosen.setCurrentProgram(program);
                const auto& preset = keyra::factoryPresets[static_cast<size_t>(program)];
                const std::pair<const char*, float> expected[] {
                    { "body", static_cast<float>(preset.body) }, { "hammer", preset.hammer }, { "age", preset.age },
                    { "detune", preset.detune }, { "stretch", preset.stretch }, { "dynamics", preset.dynamics },
                    { "lid", preset.lid }, { "soundboard", preset.soundboard }, { "sympathetic", preset.sympathetic },
                    { "duplex", preset.duplex }, { "micClose", preset.mic[0] }, { "micXY", preset.mic[1] },
                    { "micLive", preset.mic[2] }, { "micDistant", preset.mic[3] }, { "micTube", preset.mic[4] }, { "room", preset.room },
                    { "width", preset.width }, { "felt", preset.felt },
                    { "preparation", static_cast<float>(preset.preparation) },
                    { "prepAmount", preset.prepAmount }, { "prepPosition", preset.prepPosition } };
                for (const auto& [id, value] : expected)
                    require(std::abs(raw(chosen, id) - value) < 1e-6f, "a preset did not set one of its controls");
                require(chosen.getProgramName(program) == preset.name, "a program is not named as its preset");
            }
            require(exactEqual(raw(chosen, "gain"), .5f) && exactEqual(raw(chosen, "tuning"), 443.0f)
                && exactEqual(raw(chosen, "mechanics"), .5f)
                && exactEqual(raw(chosen, "mute"), .2f) && exactEqual(raw(chosen, "sustain"), .6f),
                "a preset moved the output, the tuning, the action, the mute or a pedal");
            for (const char* inv : { "invertClose", "invertXY", "invertLive", "invertDistant", "invertTube" })
                require(exactEqual(raw(chosen, inv), 1.0f), "factory preset overwrote microphone polarity inversion");
            chosen.setCurrentProgram(4);
            require(exactEqual(raw(chosen, "body"), static_cast<float>(keyra::model::Body::upright)), "program 5 is not the upright");
            juce::MemoryBlock saved;
            chosen.getStateInformation(saved);
            KeyraAudioProcessor reopened;
            reopened.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
            require(exactEqual(raw(reopened, "body"), static_cast<float>(keyra::model::Body::upright)) && reopened.getCurrentProgram() == 4
                && exactEqual(raw(reopened, "gain"), .5f), "the upright and its program were not restored");
            {
                // A session from before 2.16.0 saved only the number, in the
                // older bank's order, where the upright was program 6.
                auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
                xml->removeAttribute("programName");
                xml->setAttribute("program", 5);
                juce::MemoryBlock older;
                juce::AudioProcessor::copyXmlToBinary(*xml, older);
                KeyraAudioProcessor old;
                old.setStateInformation(older.getData(), static_cast<int>(older.getSize()));
                require(old.getCurrentProgram() == 4 && exactEqual(raw(old, "body"), static_cast<float>(keyra::model::Body::upright)),
                    "a session from before 2.16.0 did not find its program by the older bank");
            }
            const auto last = chosen.getNumPrograms() - 1;
            chosen.setCurrentProgram(last);
            chosen.getStateInformation(saved);
            reopened.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
            require(reopened.getCurrentProgram() == last, "the last program was not restored");
            chosen.setCurrentProgram(-1);
            chosen.setCurrentProgram(chosen.getNumPrograms());
            require(chosen.getCurrentProgram() == last, "a program that does not exist was taken");
        }
        {
            // A 2.14 session has no tube or polarities: they load at their
            // defaults, whatever the instance held.
            KeyraAudioProcessor older, reopened;
            set(older, "micLive", .7f);
            juce::MemoryBlock saved;
            older.getStateInformation(saved);
            auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
            for (const char* id : { "micTube", "invertClose", "invertXY", "invertLive", "invertDistant", "invertTube" })
                if (auto* child = xml->getChildByAttribute("id", id)) xml->removeChildElement(child, true);
            juce::MemoryBlock trimmed;
            juce::AudioProcessor::copyXmlToBinary(*xml, trimmed);
            set(reopened, "micTube", .9f);
            set(reopened, "invertClose", 1.0f);
            reopened.setStateInformation(trimmed.getData(), static_cast<int>(trimmed.getSize()));
            require(std::abs(raw(reopened, "micLive") - .7f) < 1e-6f, "a 2.14 session was refused");
            require(exactEqual(raw(reopened, "micTube"), keyra::Parameters{}.mic[keyra::model::micTube])
                && exactEqual(raw(reopened, "invertClose"), 0.0f),
                "a 2.14 session left the tube or a polarity where the instance had it");
        }
        {
            // Temperament and prepared-piano controls round-trip through state and older
            // sessions without them fall back to their defaults.
            KeyraAudioProcessor prepped, reopened, older;
            set(prepped, "temperament", 3.0f);
            set(prepped, "preparation", 2.0f);
            set(prepped, "prepAmount", .75f);
            set(prepped, "prepPosition", .38f);
            juce::MemoryBlock saved;
            prepped.getStateInformation(saved);
            reopened.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
            require(exactEqual(raw(reopened, "temperament"), 3.0f) && exactEqual(raw(reopened, "preparation"), 2.0f)
                && std::abs(raw(reopened, "prepAmount") - .75f) < 1e-6f
                && std::abs(raw(reopened, "prepPosition") - .38f) < 1e-6f,
                "temperament or preparation state was not restored");
            auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
            for (const char* id : { "temperament", "preparation", "prepAmount", "prepPosition" })
                if (auto* child = xml->getChildByAttribute("id", id)) xml->removeChildElement(child, true);
            juce::MemoryBlock trimmed;
            juce::AudioProcessor::copyXmlToBinary(*xml, trimmed);
            set(older, "temperament", 5.0f);
            set(older, "preparation", 1.0f);
            set(older, "prepAmount", .6f);
            set(older, "prepPosition", .14f);
            older.setStateInformation(trimmed.getData(), static_cast<int>(trimmed.getSize()));
            require(exactEqual(raw(older, "temperament"), 0.0f) && exactEqual(raw(older, "preparation"), 0.0f)
                && exactEqual(raw(older, "prepAmount"), 0.0f) && std::abs(raw(older, "prepPosition") - .30f) < 1e-6f,
                "pre-3.0 session left temperament or preparation where the instance had it");
        }
        {
            // Each microphone's own output, when the host turns it on: the
            // pairs stereo, the tube mono, every one sounding at full level
            // whatever its fader, and the mix as it is without them.
            const auto play = [](KeyraAudioProcessor& instance, bool buses) {
                if (buses) {
                    auto layout = instance.getBusesLayout();
                    for (int bus = 1; bus <= keyra::model::micCount; ++bus)
                        layout.outputBuses.getReference(bus) = bus == 1 + keyra::model::micTube
                            ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
                    require(instance.setBusesLayout(layout), "the microphones' outputs were refused");
                }
                instance.prepareToPlay(48000, 128);
                juce::AudioBuffer<float> audio(instance.getTotalNumOutputChannels(), 128);
                juce::MidiBuffer midi;
                midi.addEvent(juce::MidiMessage::noteOn(1, 60, .8f), 0);
                std::vector<std::vector<float>> result(static_cast<size_t>(audio.getNumChannels()));
                for (int block = 0; block < 40; ++block) {
                    instance.processBlock(audio, midi);
                    midi.clear();
                    for (int channel = 0; channel < audio.getNumChannels(); ++channel)
                        for (int frame = 0; frame < 128; ++frame) result[static_cast<size_t>(channel)].push_back(audio.getSample(channel, frame));
                }
                return result;
            };
            KeyraAudioProcessor plain, split;
            require(!split.isBusesLayoutSupported([&] { auto l = split.getBusesLayout();
                l.outputBuses.getReference(1 + keyra::model::micTube) = juce::AudioChannelSet::stereo(); return l; }()),
                "the tube's output took two channels");
            const auto mix = play(plain, false), all = play(split, true);
            require(all.size() == 2 + 2 * (keyra::model::micCount - 1) + 1, "the microphones' outputs have the wrong channels");
            require(all[0] == mix[0] && all[1] == mix[1], "turning the microphones' outputs on changed the mix");
            for (size_t channel = 2; channel < all.size(); ++channel) {
                float peak = 0;
                for (const auto x : all[channel]) peak = std::max(peak, std::abs(x));
                require(peak > 1e-3f, "a microphone's own output is silent");
            }
            // Dedicated Resonator In + Mechanics Out aux buses: Mechanics outputs at full
            // unclipped level even when mechanics == 0%, and Resonator In wakes/resonates
            // sympathetically with zero audio-thread allocations.
            {
                KeyraAudioProcessor auxProc;
                auto layout = auxProc.getBusesLayout();
                layout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
                layout.outputBuses.getReference(1 + keyra::model::micCount) = juce::AudioChannelSet::stereo();
                require(auxProc.isBusesLayoutSupported(layout) && auxProc.setBusesLayout(layout),
                    "Resonator In + Mechanics output layout was rejected");
                set(auxProc, "mechanics", 0.0f);
                auxProc.prepareToPlay(48000, 128);
                const int totalCh = std::max(auxProc.getTotalNumInputChannels(), auxProc.getTotalNumOutputChannels());
                require(auxProc.getTotalNumInputChannels() == 2 && auxProc.getTotalNumOutputChannels() == 4,
                    "unexpected channel count with Resonator In + Mechanics output");
                juce::AudioBuffer<float> buf(totalCh, 128);
                juce::MidiBuffer m;
                m.addEvent(juce::MidiMessage::noteOn(1, 60, .9f), 0);
                m.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
                float mechPeak = 0.0f;
                const auto allocBeforeAux = allocationProbe::count;
                allocationProbe::active = true;
                for (int block = 0; block < 20; ++block) {
                    buf.clear();
                    for (int s = 0; s < 128; ++s) {
                        const float ext = 0.25f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(block * 128 + s) / 48000.0f);
                        buf.setSample(0, s, ext);
                        buf.setSample(1, s, ext);
                    }
                    auxProc.processBlock(buf, m);
                    m.clear();
                    mechPeak = std::max({ mechPeak, buf.getMagnitude(2, 0, 128), buf.getMagnitude(3, 0, 128) });
                }
                allocationProbe::active = false;
                require(allocationProbe::count == allocBeforeAux, "aux Resonator/Mechanics buses allocated on audio thread");
                require(mechPeak > 0.02f && mechPeak < 0.99f, "Mechanics output missing or clipped when mechanics == 0%");
                // Also verify Resonator In wakes and excites Piano with no MIDI notes when sustain is down.
                KeyraAudioProcessor resOnly;
                auto rLayout = resOnly.getBusesLayout();
                rLayout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
                require(resOnly.setBusesLayout(rLayout), "Resonator In standalone layout rejected");
                set(resOnly, "sustain", 1.0f);
                resOnly.prepareToPlay(48000, 128);
                float resMainPeak = 0.0f;
                for (int block = 0; block < 24; ++block) {
                    buf.clear();
                    if (block < 8) {
                        for (int s = 0; s < 128; ++s) {
                            const float ext = 0.25f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(block * 128 + s) / 48000.0f);
                            buf.setSample(0, s, ext);
                            buf.setSample(1, s, ext);
                        }
                    }
                    juce::MidiBuffer emptyMidi;
                    resOnly.processBlock(buf, emptyMidi);
                    if (block >= 10)
                        resMainPeak = std::max({ resMainPeak, buf.getMagnitude(0, 0, 128), buf.getMagnitude(1, 0, 128) });
                }
                require(resMainPeak > 1e-3f, "Resonator In failed to excite sympathetic Piano output");
            }
        }
        {
            // A 1.x session played measured pianos this engine does not have.
            // It keeps the controls that mean what they did, takes the
            // nearest piano, and everything 1.x did not have at its default.
            KeyraAudioProcessor reopened;
            set(reopened, "age", .9f);
            set(reopened, "micDistant", 1.0f);
            const auto grand = session1(2, { { "gain", "0.6" }, { "brightness", "0.75" }, { "resonance", "0.25" }, { "width", "0.5" },
                { "tuning", "442" }, { "mute", "0.1" }, { "sustain", "0" }, { "sostenuto", "0" }, { "soft", "0" }, { "quality", "2" },
                { "strings1", "1" }, { "strings2", "0" }, { "hammers1", "1" }, { "stiffness", "0.5" }, { "mechanics", "0.35" }, { "mic", "0.3" } });
            reopened.setStateInformation(grand.getData(), static_cast<int>(grand.getSize()));
            require(std::abs(raw(reopened, "gain") - .6f) < 1e-6f && exactEqual(raw(reopened, "width"), .5f)
                && exactEqual(raw(reopened, "tuning"), 442.0f)
                && std::abs(raw(reopened, "mute") - .1f) < 1e-6f && std::abs(raw(reopened, "mechanics") - .35f) < 1e-6f,
                "a 1.x session lost a control that still means what it did");
            require(std::abs(raw(reopened, "hammer") - .5f) < 1e-6f && std::abs(raw(reopened, "sympathetic") - .5f) < 1e-6f,
                "a 1.x session's Brightness and Resonance did not become the hammers and the sympathetic strings");
            require(exactEqual(raw(reopened, "body"), static_cast<float>(keyra::model::Body::concertGrand)) && reopened.getCurrentProgram() == 2,
                "a 1.x session of the grand did not load the concert grand and its program");
            const keyra::Parameters initial;
            require(exactEqual(raw(reopened, "age"), initial.age) && exactEqual(raw(reopened, "micDistant"), initial.mic[keyra::model::micDistant])
                && exactEqual(raw(reopened, "detune"), initial.detune) && exactEqual(raw(reopened, "lid"), initial.lid),
                "a 1.x session left a control it did not have off its default");
            // Unchanged defaults used to be saved without a value, causing
            // the next load to reject the whole migrated session.
            juce::MemoryBlock migrated;
            reopened.getStateInformation(migrated);
            auto saved = juce::AudioProcessor::getXmlFromBinary(migrated.getData(), static_cast<int>(migrated.getSize()));
            for (auto* child : saved->getChildIterator())
                require(child->getStringAttribute("value").isNotEmpty(), "a migrated parameter has no saved value");
            KeyraAudioProcessor reloaded;
            reloaded.setCurrentProgram(14);
            reloaded.setStateInformation(migrated.getData(), static_cast<int>(migrated.getSize()));
            require(reloaded.getCurrentProgram() == 2 && exactEqual(raw(reloaded, "tuning"), 442.f)
                && exactEqual(raw(reloaded, "hammer"), .5f) && exactEqual(raw(reloaded, "preparation"), 0.f),
                "reopening the re-saved 1.x session lost its program or values");
            // The upright where its strings were mostly the upright's, by the
            // weights or by the older piano choice.
            for (const auto& upright : { session1(5, { { "strings1", "0.2" }, { "strings2", "0.8" } }), session1(5, { { "model", "1" } }) }) {
                set(reopened, "body", 0);
                reopened.setStateInformation(upright.getData(), static_cast<int>(upright.getSize()));
                require(exactEqual(raw(reopened, "body"), static_cast<float>(keyra::model::Body::upright)) && reopened.getCurrentProgram() == 5,
                    "a 1.x session of the upright did not load the upright");
            }
            const auto third = session1(8, { { "strings3", "1" }, { "strings2", "0.4" } });
            reopened.setStateInformation(third.getData(), static_cast<int>(third.getSize()));
            require(exactEqual(raw(reopened, "body"), static_cast<float>(keyra::model::Body::concertGrand)),
                "a 1.x session of another grand did not load the concert grand");
            for (const auto* model : { "0", "1" }) {
                const auto mixed = session1(0, { { "model", model }, { "strings", "0.75" } });
                reopened.setStateInformation(mixed.getData(), static_cast<int>(mixed.getSize()));
                const auto other = *model == '0' ? keyra::model::Body::upright : keyra::model::Body::concertGrand;
                require(exactEqual(raw(reopened, "body"), static_cast<float>(other)),
                    "the early Strings control did not move toward the opposite piano");
            }
            // What is not a 1.x session is refused whole.
            const auto kept = reopened.parameters.copyState().toXmlString();
            for (const auto& data : { session1(0, { { "gain", "7" } }), session1(0, { { "tuning", "abc" } }),
                                      session1(1000, { { "gain", "0.5" } }) }) {
                reopened.setStateInformation(data.getData(), static_cast<int>(data.getSize()));
                require(reopened.parameters.copyState().toXmlString() == kept, "a malformed 1.x session changed parameters");
            }
        }
        {
            // Schema 2 as an older build re-saved a schema-1 upright. The
            // converter copied its eleven controls first. JUCE appended
            // the rest alphabetically, writing values only when changed.
            const auto imported = session1(5, { { "hammer", "0.25" }, { "gain", "0.6" }, { "mechanics", "0.35" },
                { "mute", "0" }, { "sympathetic", "0.5" }, { "soft", "0" }, { "sostenuto", "0" }, { "sustain", "0" },
                { "tuning", "443" }, { "width", "0.5" }, { "body", "3" } });
            auto xml = juce::AudioProcessor::getXmlFromBinary(imported.getData(), static_cast<int>(imported.getSize()));
            xml->setAttribute("schemaVersion", 2);
            for (const char* id : { "age", "detune", "duplex", "dynamics", "felt", "lid", "micClose", "micDistant",
                                    "micLive", "micXY", "room", "soundboard", "stretch" })
                xml->createNewChildElement("PARAM")->setAttribute("id", id);
            xml->getChildByAttribute("id", "room")->setAttribute("value", "0.75");
            juce::MemoryBlock saved;
            juce::AudioProcessor::copyXmlToBinary(*xml, saved);
            KeyraAudioProcessor recovered;
            set(recovered, "age", .9f);
            recovered.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
            require(recovered.getCurrentProgram() == 4 && exactEqual(raw(recovered, "body"), 3)
                && exactEqual(raw(recovered, "age"), 0) && exactEqual(raw(recovered, "room"), .75f)
                && exactEqual(raw(recovered, "tuning"), 443.f), "the old import lost its defaults, edits or program");
            // Missing a real saved value must still reject the state atomically.
            xml->getChildByAttribute("id", "tuning")->removeAttribute("value");
            juce::AudioProcessor::copyXmlToBinary(*xml, saved);
            recovered.setCurrentProgram(1);
            const auto kept = recovered.parameters.copyState().toXmlString();
            recovered.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
            require(recovered.getCurrentProgram() == 1 && recovered.parameters.copyState().toXmlString() == kept,
                "a damaged retained field was mistaken for a generated default");
        }
        {
            // Every control reaches the engine: a strike under it plays
            // otherwise than the default's.
            const auto play = [](KeyraAudioProcessor& instance) {
                instance.prepareToPlay(48000, 128);
                juce::AudioBuffer<float> audio(2, 128);
                juce::MidiBuffer midi;
                midi.addEvent(juce::MidiMessage::noteOn(1, 60, .8f), 0);
                midi.addEvent(juce::MidiMessage::noteOn(1, 84, .8f), 0);
                std::vector<float> result;
                for (int block = 0; block < 100; ++block) {
                    if (block == 50) midi.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
                    instance.processBlock(audio, midi);
                    midi.clear();
                    for (int channel = 0; channel < 2; ++channel)
                        for (int frame = 0; frame < 128; ++frame) result.push_back(audio.getSample(channel, frame));
                }
                return result;
            };
            KeyraAudioProcessor plain;
            const auto reference = play(plain);
            const std::pair<const char*, float> changes[] {
                { "gain", .3f }, { "width", .2f }, { "tuning", 446.0f }, { "mute", .6f }, { "sustain", 1.0f }, { "soft", 1.0f },
                { "mechanics", 0.0f }, { "body", 3.0f }, { "hammer", .8f }, { "age", .9f }, { "detune", .9f }, { "stretch", 0.0f },
                { "dynamics", 1.0f }, { "lid", 0.0f }, { "soundboard", 1.0f }, { "sympathetic", 1.0f }, { "duplex", 1.0f },
                { "micClose", .4f }, { "micXY", .8f }, { "micLive", .8f }, { "micDistant", .8f }, { "room", 1.0f }, { "felt", .8f },
                { "micTube", .8f }, { "invertClose", 1.0f }, { "temperament", 2.0f } };
            for (const auto& [id, value] : changes) {
                KeyraAudioProcessor changed;
                set(changed, id, value);
                if (play(changed) == reference) throw std::runtime_error(std::string(id) + " did not reach the engine");
            }
            {
                KeyraAudioProcessor prepOff, preppedRef, preppedAmt, preppedPosRef, preppedPos, plucked, pluckedMin;
                set(prepOff, "prepAmount", .75f);
                set(plucked, "preparation", 2.0f);
                set(plucked, "prepAmount", .75f);
                set(pluckedMin, "preparation", 2.0f);
                for (auto* p : { &preppedRef, &preppedAmt, &preppedPosRef, &preppedPos })
                    set(*p, "preparation", 1.0f);
                set(preppedAmt, "prepAmount", .8f);
                set(preppedPosRef, "prepAmount", .75f);
                set(preppedPos, "prepAmount", .75f);
                set(preppedPos, "prepPosition", .10f);
                const auto offAudio = play(prepOff), boltAudio = play(preppedPosRef),
                    boltMinAudio = play(preppedRef), pluckedMinAudio = play(pluckedMin);
                if (boltAudio == offAudio || play(plucked) == boltAudio || play(plucked) == offAudio)
                    throw std::runtime_error("preparation did not reach the engine");
                if (boltMinAudio == reference || pluckedMinAudio == reference || boltMinAudio == pluckedMinAudio)
                    throw std::runtime_error("preparation at default minimum prepAmount did not produce distinct prepared audio");
                if (play(preppedAmt) == boltMinAudio)
                    throw std::runtime_error("prepAmount did not reach the engine");
                if (play(preppedPos) == boltAudio)
                    throw std::runtime_error("prepPosition did not reach the engine");
            }
            // Each polarity flips its microphone, with that microphone up and
            // the close pair down: its room included, which it hears inside
            // its own signal (2.18.0).
            constexpr std::array<std::pair<const char*, const char*>, keyra::model::micCount> flips {{
                { "micClose", "invertClose" }, { "micXY", "invertXY" }, { "micLive", "invertLive" },
                { "micDistant", "invertDistant" }, { "micTube", "invertTube" } }};
            for (const auto& [mic, invert] : flips) {
                KeyraAudioProcessor upright, flipped;
                for (auto* instance : { &upright, &flipped }) {
                    set(*instance, "micClose", 0.0f);
                    set(*instance, "mechanics", 0.0f);
                    set(*instance, mic, 1.0f);
                }
                set(flipped, invert, 1.0f);
                const auto a = play(upright), b = play(flipped);
                double same = 0, opposite = 0;
                for (size_t i = 0; i < a.size(); ++i) { same += std::abs(a[i] - b[i]); opposite += std::abs(a[i] + b[i]); }
                if (!(opposite < 1e-3 * same)) throw std::runtime_error(std::string(invert) + " did not flip its microphone");
            }
            // A host reads a parameter's text, gives it back and reads again
            // (clap-validator's param-conversions): every value must read the
            // same both times, also when the text comes back as the CLAP
            // wrapper passes it, its UTF-8 read as ASCII.
            for (auto* parameter : plain.getParameters())
                for (int step = 0; step <= 2000; ++step) {
                    const auto value = static_cast<float>((step + .37) / 2000.37);
                    const auto text = parameter->getText(value, 0);
                    const juce::String asClap(juce::CharPointer_ASCII(text.toRawUTF8()));
                    if (parameter->getText(parameter->getValueForText(text), 0) != text
                        || parameter->getText(parameter->getValueForText(asClap), 0) != text)
                        throw std::runtime_error((parameter->getName(64) + "'s text " + text + " did not give back the value it read").toStdString());
                }
        }
        const auto large = render(8192), small = render(97);
        require(large == small, "MIDI/pedal render depends on host block size");
        double energy = 0;
        for (size_t i = 0; i < large.size(); ++i) {
            require(std::isfinite(large[i]), "nonfinite plugin output");
            if (i < 74) require(exactEqual(large[i], 0), "MIDI note played before its sample position");
            energy += large[i] * large[i];
        }
        require(energy > 1e-8, "plugin is silent");
        require(sostenutoOrder(false) > sostenutoOrder(true) * 20,
            "same-sample sostenuto keyswitch source ordering did not determine capture");
        for (const auto controller : { 120, 123 })
            for (const auto note : { 60, 12, 13, 14 })
                for (const auto releaseChannel : { 1, 2 })
                    channelWideReleaseOwnership(controller, note, releaseChannel);
        {
            KeyraAudioProcessor pedals;
            pedals.prepareToPlay(48000, 128);
            juce::AudioBuffer<float> audio(2, 128);
            juce::MidiBuffer midi;
            for (int note = 12; note <= 14; ++note)
                midi.addEvent(juce::MidiMessage::noteOn(1, note, 1.0f), 0);
            pedals.processBlock(audio, midi);
            // The sustain switch moves the pedal as CC64 does, which sounds
            // going down; no switch plays a note.
            KeyraAudioProcessor sustained;
            sustained.prepareToPlay(48000, 128);
            juce::AudioBuffer<float> pedalAudio(2, 128);
            juce::MidiBuffer pedalMidi;
            pedalMidi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
            sustained.processBlock(pedalAudio, pedalMidi);
            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < 128; ++i)
                    require(exactEqual(audio.getSample(channel, i), pedalAudio.getSample(channel, i)),
                        "pedal keyswitches produced piano notes");
            require(pedals.softLevel.load() > .99f && pedals.sostenutoLevel.load() > .99f
                && pedals.sustainLevel.load() > .99f, "keyswitch state was not published for visible pedals");
            require(pedals.parameters.getRawParameterValue("soft")->load() < .001f
                && pedals.parameters.getRawParameterValue("sostenuto")->load() < .001f
                && pedals.parameters.getRawParameterValue("sustain")->load() < .001f,
                "performance keyswitch changed persistent pedal parameters");
            for (int note = 12; note <= 14; ++note)
                midi.addEvent(juce::MidiMessage::noteOff(1, note), 0);
            midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 90), 0);
            pedals.processBlock(audio, midi);
            require(pedals.softLevel.load() < .001f && pedals.sostenutoLevel.load() < .001f
                && std::abs(pedals.sustainLevel.load() - 90.0f / 127.0f) < 1e-5f,
                "keyswitch release did not preserve independent MIDI sustain");
            midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);
            pedals.processBlock(audio, midi);
            pedals.enqueueKeyboard(true, 12, 1);
            pedals.enqueueKeyboard(true, 13, 1);
            pedals.enqueueKeyboard(true, 14, 1);
            pedals.processBlock(audio, midi);
            require(pedals.softLevel.load() > .99f && pedals.sostenutoLevel.load() > .99f
                && pedals.sustainLevel.load() > .99f, "visible pedal holds were not delivered");
            for (int note = 12; note <= 14; ++note) pedals.enqueueKeyboard(false, note, 0);
            pedals.processBlock(audio, midi);
            require(pedals.softLevel.load() < .001f && pedals.sostenutoLevel.load() < .001f
                && pedals.sustainLevel.load() < .001f, "visible pedal releases were not delivered");
        }
        processor.prepareToPlay(48000, 128);
        processor.enqueueKeyboard(true, 60, .8f);
        processor.reset();
        juce::AudioBuffer<float> keyboardBuffer(2, 128);
        juce::MidiBuffer noMidi;
        processor.processBlock(keyboardBuffer, noMidi);
        require(exactEqual(keyboardBuffer.getMagnitude(0, 128), 0), "reset retained queued keyboard note");
        for (int i = 0; i < 255; ++i) processor.enqueueKeyboard(true, 60, .8f);
        processor.enqueueKeyboard(false, 60, 0);
        processor.processBlock(keyboardBuffer, noMidi);
        require(exactEqual(keyboardBuffer.getMagnitude(0, 128), 0), "keyboard overflow left queued keys sounding");
        set(processor, "mute", 0);
        set(processor, "sympathetic", 0);
        processor.enqueueKeyboard(true, 60, .8f);
        processor.processBlock(keyboardBuffer, noMidi);
        require(keyboardBuffer.getMagnitude(0, 128) > 1e-8f, "keyboard overflow recovery witness did not sound");
        keyboardOverflowRelease();
        std::array<juce::uint8, 4096> sysex {};
        noMidi.addEvent(juce::MidiMessage::createSysExMessage(sysex.data(), static_cast<int>(sysex.size())), 0);
        const auto allocationCount = allocationProbe::count;
        allocationProbe::active = true;
        processor.processBlock(keyboardBuffer, noMidi);
        allocationProbe::active = false;
        require(allocationProbe::count == allocationCount, "ignored SysEx allocated in callback");
        {
            // Invalid sample rates reset latency to 0 and silence processBlock.
            KeyraAudioProcessor invalidSr;
            invalidSr.prepareToPlay(48000, 128);
            require(invalidSr.getLatencySamples() > 0, "valid sample rate reported zero latency");
            for (const double rate : { 0.0, 11025.0, 384000.0, std::numeric_limits<double>::quiet_NaN() }) {
                invalidSr.prepareToPlay(rate, 128);
                require(invalidSr.getLatencySamples() == 0, "invalid sample rate retained non-zero latency");
                juce::AudioBuffer<float> audio(2, 128);
                audio.clear();
                juce::MidiBuffer midi;
                midi.addEvent(juce::MidiMessage::noteOn(1, 60, .8f), 0);
                invalidSr.processBlock(audio, midi);
                require(exactEqual(audio.getMagnitude(0, 128), 0.0f) && midi.isEmpty(), "invalid sample rate produced audio or leaked MIDI");
            }
        }
        {
            // processBlockBypassed allocates nothing, clears voices/queues/meters, and resumes cleanly.
            KeyraAudioProcessor bp;
            bp.prepareToPlay(48000, 128);
            juce::AudioBuffer<float> audio(2, 128);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, .9f), 0);
            float initialPeak = 0.0f;
            for (int b = 0; b < 12; ++b) {
                bp.processBlock(audio, midi);
                initialPeak = std::max(initialPeak, audio.getMagnitude(0, 128));
            }
            require(initialPeak > 1e-4f && bp.outputPeak.load() > 1e-4f && bp.noteActivity.load(),
                "bypass test initial strike failed to sound");
            bp.enqueueKeyboard(true, 64, .9f);
            midi.clear();
            midi.addEvent(juce::MidiMessage::noteOn(1, 67, .9f), 0);
            const auto allocsBefore = allocationProbe::count;
            allocationProbe::active = true;
            bp.processBlockBypassed(audio, midi);
            bp.processBlockBypassed(audio, midi);
            allocationProbe::active = false;
            require(allocationProbe::count == allocsBefore, "processBlockBypassed allocated in callback");
            require(exactEqual(audio.getMagnitude(0, 128), 0.0f) && midi.isEmpty()
                && exactEqual(bp.outputPeak.load(), 0.0f) && !bp.noteActivity.load(),
                "processBlockBypassed did not clear audio, MIDI, and meters");
            bp.processBlock(audio, midi);
            require(exactEqual(audio.getMagnitude(0, 128), 0.0f), "unbypassing after bypass resumed a frozen voice or queued note");
            for (int b = 0; b < 12; ++b) {
                bp.processBlock(audio, midi);
                require(exactEqual(audio.getMagnitude(0, 128), 0.0f), "unbypassing produced delayed audio from frozen voice");
            }
        }
        {
            // Undersized buffers (1 channel or missing enabled mic buses) and 2-byte/truncated MIDI fail safely without allocations.
            KeyraAudioProcessor guarded;
            auto layout = guarded.getBusesLayout();
            for (int bus = 1; bus <= keyra::model::micCount; ++bus)
                layout.outputBuses.getReference(bus) = bus == 1 + keyra::model::micTube
                    ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
            require(guarded.setBusesLayout(layout), "aux bus enable failed");
            guarded.prepareToPlay(48000, 64);
            juce::AudioBuffer<float> monoBuf(1, 64);
            monoBuf.clear();
            juce::MidiBuffer badMidi;
            badMidi.addEvent(juce::MidiMessage::programChange(1, 5), 0);
            badMidi.addEvent(juce::MidiMessage::channelPressureChange(1, 64), 0);
            const juce::uint8 truncNoteOn[] { 0x90, 60 };
            badMidi.addEvent(truncNoteOn, 2, 0);
            guarded.processBlock(monoBuf, badMidi);
            require(exactEqual(monoBuf.getMagnitude(0, 64), 0.0f) && badMidi.isEmpty(), "1-channel buffer did not bail safely");
            juce::AudioBuffer<float> twoCh(2, 64);
            twoCh.clear();
            badMidi.addEvent(juce::MidiMessage::programChange(1, 5), 0);
            badMidi.addEvent(truncNoteOn, 2, 0);
            badMidi.addEvent(juce::MidiMessage::noteOn(1, 60, .8f), 10);
            const auto allocBefore = allocationProbe::count;
            float maxTwoCh = 0.0f;
            allocationProbe::active = true;
            for (int b = 0; b < 24; ++b) {
                guarded.processBlock(twoCh, badMidi);
                maxTwoCh = std::max(maxTwoCh, twoCh.getMagnitude(0, 64));
            }
            allocationProbe::active = false;
            require(allocationProbe::count == allocBefore && maxTwoCh > 1e-4f,
                "undersized aux buffer or 2-byte/truncated MIDI crashed or dropped valid notes");
        }
        {
            // CAS-max outputPeak retains transient max across quiet blocks; GUI keyboard triggers noteActivity, pedal keyswitch does not.
            KeyraAudioProcessor meter;
            meter.prepareToPlay(48000, 128);
            juce::AudioBuffer<float> audio(2, 128);
            juce::MidiBuffer midi;
            meter.enqueueKeyboard(true, 14, 1.0f);
            meter.processBlock(audio, midi);
            require(!meter.noteActivity.load(), "GUI pedal keyswitch triggered noteActivity LED");
            meter.enqueueKeyboard(true, 60, .9f);
            for (int b = 0; b < 12; ++b) meter.processBlock(audio, midi);
            require(meter.noteActivity.load(), "GUI piano key note-on did not trigger noteActivity LED");
            const float peak1 = meter.outputPeak.load();
            set(meter, "gain", 0.0f);
            for (int b = 0; b < 4; ++b) meter.processBlock(audio, midi);
            require(peak1 > 1e-4f && meter.outputPeak.load() >= peak1,
                "quiet block overwrote prior transient peak before UI could read outputPeak");
        }
        {
            // Schema-1 duplicate/missing-attr state and schema-2 negative/out-of-range program are rejected atomically.
            KeyraAudioProcessor guard;
            set(guard, "hammer", .42f);
            const auto baselineXml = guard.parameters.copyState().toXmlString();
            const auto dupSchema1 = session1(0, { { "gain", "0.5" }, { "gain", "0.9" } });
            guard.setStateInformation(dupSchema1.getData(), static_cast<int>(dupSchema1.getSize()));
            require(guard.parameters.copyState().toXmlString() == baselineXml,
                "schema-1 state with duplicate PARAM ID changed parameters");
            juce::XmlElement missingVal("KeyraState");
            missingVal.setAttribute("schemaVersion", 1);
            missingVal.setAttribute("program", 0);
            missingVal.createNewChildElement("PARAM")->setAttribute("id", "gain");
            juce::MemoryBlock missingValBin;
            juce::AudioProcessor::copyXmlToBinary(missingVal, missingValBin);
            guard.setStateInformation(missingValBin.getData(), static_cast<int>(missingValBin.getSize()));
            require(guard.parameters.copyState().toXmlString() == baselineXml,
                "schema-1 state missing PARAM value attribute changed parameters");

            juce::MemoryBlock saved2;
            guard.getStateInformation(saved2);
            auto xml2 = juce::AudioProcessor::getXmlFromBinary(saved2.getData(), static_cast<int>(saved2.getSize()));
            xml2->removeAttribute("programName");
            xml2->setAttribute("program", -1);
            juce::MemoryBlock badProgNeg;
            juce::AudioProcessor::copyXmlToBinary(*xml2, badProgNeg);
            guard.setStateInformation(badProgNeg.getData(), static_cast<int>(badProgNeg.getSize()));
            require(guard.parameters.copyState().toXmlString() == baselineXml,
                "schema-2 state with negative program changed parameters");
            xml2->setAttribute("program", guard.getNumPrograms() + 5);
            juce::MemoryBlock badProgOob;
            juce::AudioProcessor::copyXmlToBinary(*xml2, badProgOob);
            guard.setStateInformation(badProgOob.getData(), static_cast<int>(badProgOob.getSize()));
            require(guard.parameters.copyState().toXmlString() == baselineXml,
                "schema-2 state with out-of-range program changed parameters");
        }
        {
            // Restored parameters sync immediately in prepareToPlay()/reset(): no phantom sustain thump, no gain-ramp bleed.
            KeyraAudioProcessor source;
            set(source, "sustain", 1.0f);
            set(source, "gain", 0.0f);
            juce::MemoryBlock syncState;
            source.getStateInformation(syncState);

            KeyraAudioProcessor synced;
            set(synced, "gain", 1.0f);
            synced.setStateInformation(syncState.getData(), static_cast<int>(syncState.getSize()));
            synced.prepareToPlay(48000, 128);
            require(synced.sustainLevel.load() > .99f,
                "prepareToPlay did not publish restored sustain level");
            synced.reset();
            require(synced.sustainLevel.load() > .99f,
                "reset did not publish restored sustain level");
            juce::AudioBuffer<float> audio(2, 128);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, .9f), 0);
            for (int b = 0; b < 8; ++b) {
                synced.processBlock(audio, midi);
                midi.clear();
                require(exactEqual(audio.getMagnitude(0, 128), 0.0f),
                    "restored zero gain bled into initial blocks after prepareToPlay/reset");
            }

            set(source, "gain", .7f);
            source.getStateInformation(syncState);
            KeyraAudioProcessor quietPedal;
            quietPedal.setStateInformation(syncState.getData(), static_cast<int>(syncState.getSize()));
            quietPedal.prepareToPlay(48000, 128);
            require(quietPedal.sustainLevel.load() > .99f,
                "restored sustain pedal was not active immediately after prepareToPlay");
            for (int b = 0; b < 8; ++b) {
                quietPedal.processBlock(audio, midi);
                require(exactEqual(audio.getMagnitude(0, 128), 0.0f),
                    "restored sustain pedal produced phantom thump after prepareToPlay");
            }
        }
        {
            // Strict locale-independent decimal parsing in setStateInformation().
            KeyraAudioProcessor target;
            set(target, "hammer", .42f);
            const auto baselineXml = target.parameters.copyState().toXmlString();
            juce::MemoryBlock state2;
            target.getStateInformation(state2);
            const auto patchSchema2 = [&state2](const char* val) {
                auto xml = juce::AudioProcessor::getXmlFromBinary(state2.getData(), static_cast<int>(state2.getSize()));
                for (auto* child : xml->getChildIterator())
                    if (child->getStringAttribute("id") == "hammer") child->setAttribute("value", val);
                juce::MemoryBlock out;
                juce::AudioProcessor::copyXmlToBinary(*xml, out);
                return out;
            };
            for (const auto* badVal : { "1,5", "0x1p0", "1e9999999999", "1e400", "1e40", "-1e40", "inf", "-inf", ".", " 0.5" }) {
                const auto badState = patchSchema2(badVal);
                target.setStateInformation(badState.getData(), static_cast<int>(badState.getSize()));
                require(target.parameters.copyState().toXmlString() == baselineXml,
                    "strict state parser accepted malformed decimal number");
            }
            const auto sciState = patchSchema2("5e-1");
            target.setStateInformation(sciState.getData(), static_cast<int>(sciState.getSize()));
            require(std::abs(raw(target, "hammer") - .5f) < 1e-6f,
                "strict state parser rejected valid scientific notation");
        }
        {
            // Zero-sample processBlock and out-of-range MIDI sample timestamps are allocation-free and safe.
            KeyraAudioProcessor edge;
            edge.prepareToPlay(48000, 128);
            juce::AudioBuffer<float> zeroBuf(2, 0);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, .8f), 0);
            const auto allocBefore = allocationProbe::count;
            allocationProbe::active = true;
            edge.processBlock(zeroBuf, midi);
            juce::AudioBuffer<float> oobBuf(2, 64);
            midi.clear();
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, .8f), -10);
            midi.addEvent(juce::MidiMessage::noteOn(1, 64, .8f), 64 + 50);
            edge.processBlock(oobBuf, midi);
            allocationProbe::active = false;
            require(allocationProbe::count == allocBefore,
                "zero-sample processBlock or out-of-bounds MIDI timestamps allocated in callback");
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 64; ++i)
                    require(std::isfinite(oobBuf.getSample(ch, i)),
                        "out-of-bounds MIDI timestamps produced nonfinite output");
        }
        std::cout << "Plugin state validation, sample-accurate pedal/MIDI, block invariance: pass\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
