#pragma once
#include "PluginProcessor.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_utils/juce_audio_utils.h>

class KeyraLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    KeyraLookAndFeel();
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider(juce::Graphics&, int, int, int, int, float, float, float,
        juce::Slider::SliderStyle, juce::Slider&) override;
};

// One of the views above the pedals: the piano's, the body's, the microphones' or the preparation's controls.
class KeyraTab final : public juce::Button
{
public:
    explicit KeyraTab(const juce::String& name);
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
};

class KeyraPedal final : public juce::Button
{
public:
    KeyraPedal();
    void setTravel(float value);
    std::function<void(bool)> onHold;
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
private:
    float travel = 0;
    bool held = false;
};

// The painted KEYRA title's About box: transparent, so the panel is unchanged.
class KeyraAboutArea final : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void()> onClick;
    void mouseUp(const juce::MouseEvent& event) override
    {
        if (getLocalBounds().contains(event.getPosition()) && onClick)
            onClick();
    }
};

class KeyraAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer,
    private juce::MidiKeyboardState::Listener
{
public:
    explicit KeyraAudioProcessorEditor(KeyraAudioProcessor&);
    ~KeyraAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    void handleNoteOn(juce::MidiKeyboardState*, int, int note, float velocity) override;
    void handleNoteOff(juce::MidiKeyboardState*, int, int note, float) override;
    void showView(int);
    void dismissAboutAlert(juce::AlertWindow* expected = nullptr);
    KeyraAudioProcessor& keyraProcessor;
    KeyraLookAndFeel look;
    juce::ComboBox program, body, temperament, preparation;
    std::unique_ptr<juce::ParameterAttachment> bodyAttachment, temperamentAttachment, preparationAttachment;
    std::array<juce::Slider, 26> controls;
    std::array<KeyraPedal, 3> pedals; // physical order: soft, sostenuto, sustain
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 26> attachments;
    // Each microphone's polarity, beside its caption on the MICS view, by keyra::model::Mic.
    std::array<juce::TextButton, keyra::model::micCount> polarity;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, keyra::model::micCount> polarityAttachments;
    std::array<KeyraTab, 4> tabs {{ KeyraTab { "PIANO" }, KeyraTab { "BODY" }, KeyraTab { "MICS" }, KeyraTab { "PREP" } }};
    juce::MidiKeyboardState keyboardState;
    juce::MidiKeyboardComponent keyboard { keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard };
    juce::TooltipWindow tooltips { this, 750 };
    KeyraAboutArea about;
    std::unique_ptr<juce::AlertWindow> aboutAlert;
    std::array<juce::Path, 4> grainPaths;
    float level = 0;
    bool activity = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KeyraAudioProcessorEditor)
};
