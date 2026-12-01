#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "DSP/GuitarSynth.h"
#include <atomic>

class GuitarSynthProcessor : public juce::AudioProcessor
{
public:
    GuitarSynthProcessor();
    ~GuitarSynthProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    // för GUI:t
    std::atomic<int>   uiNote  { -1 };
    std::atomic<float> uiHz    { 0.0f };
    std::atomic<float> uiLevel { -100.0f };

private:
    gs::GuitarSynth engine;
    juce::Reverb reverb;
    std::vector<float> monoIn, outL, outR;
    int maxBlock = 512;
    int midiSounding = -1;

    std::atomic<float>* pSound = nullptr; std::atomic<float>* pOctave = nullptr;
    std::atomic<float>* pSens = nullptr;  std::atomic<float>* pGlide = nullptr;
    std::atomic<float>* pBright = nullptr; std::atomic<float>* pRelease = nullptr;
    std::atomic<float>* pDyn = nullptr;   std::atomic<float>* pBend = nullptr;
    std::atomic<float>* pSustain = nullptr; std::atomic<float>* pDry = nullptr;
    std::atomic<float>* pLevel = nullptr; std::atomic<float>* pReverb = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GuitarSynthProcessor)
};
