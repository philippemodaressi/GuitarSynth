#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

class GuitarSynthLook : public juce::LookAndFeel_V4
{
public:
    GuitarSynthLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
};

class GuitarSynthEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GuitarSynthEditor (GuitarSynthProcessor&);
    ~GuitarSynthEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void selectSound (int index);

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };

    GuitarSynthProcessor& proc;
    GuitarSynthLook look;

    juce::OwnedArray<juce::TextButton> soundButtons;
    juce::OwnedArray<Knob> knobs;
    juce::ToggleButton bendButton { juce::String::fromUTF8 ("Följ bends") }, sustainButton { "Sustainpedal" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bendAtt, sustainAtt;

    juce::String noteText { "-" }, hzText;
    float level = -100.0f;
    int shownSound = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GuitarSynthEditor)
};
