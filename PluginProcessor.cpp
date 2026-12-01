#include "PluginProcessor.h"
#include "PluginEditor.h"

GuitarSynthProcessor::GuitarSynthProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Gitarr", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Ut",     juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pSound   = apvts.getRawParameterValue ("sound");
    pOctave  = apvts.getRawParameterValue ("octave");
    pSens    = apvts.getRawParameterValue ("sens");
    pGlide   = apvts.getRawParameterValue ("glide");
    pBright  = apvts.getRawParameterValue ("bright");
    pRelease = apvts.getRawParameterValue ("release");
    pDyn     = apvts.getRawParameterValue ("dynamics");
    pBend    = apvts.getRawParameterValue ("bendFollow");
    pSustain = apvts.getRawParameterValue ("sustain");
    pDry     = apvts.getRawParameterValue ("dry");
    pLevel   = apvts.getRawParameterValue ("level");
    pReverb  = apvts.getRawParameterValue ("reverb");
}

juce::AudioProcessorValueTreeState::ParameterLayout GuitarSynthProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;

    StringArray names;
    for (int e = 0; e < gs::NumEngines; ++e) names.add (gs::engineName (e));

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "sound", 1 }, "Ljud", names, 0));
    l.add (std::make_unique<AudioParameterInt>    (ParameterID { "octave", 1 }, "Oktav", -2, 2, 0));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "sens", 1 }, juce::String::fromUTF8 ("Tröskel"),
                                                   NormalisableRange<float> (-75.0f, -15.0f, 0.5f), -48.0f,
                                                   AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "glide", 1 }, "Glide",
                                                   NormalisableRange<float> (0.0f, 500.0f, 1.0f, 0.5f), 30.0f,
                                                   AudioParameterFloatAttributes().withLabel ("ms")));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "bright", 1 }, "Ljushet",
                                                   NormalisableRange<float> (0.0f, 1.0f), 0.6f));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "release", 1 }, "Release",
                                                   NormalisableRange<float> (0.25f, 4.0f, 0.01f, 0.5f), 1.0f,
                                                   AudioParameterFloatAttributes().withLabel ("x")));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "dynamics", 1 }, "Dynamik",
                                                   NormalisableRange<float> (0.0f, 1.0f), 0.3f));
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { "bendFollow", 1 }, juce::String::fromUTF8 ("Följ bends"), true));
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { "sustain", 1 }, "Sustainpedal", false));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "dry", 1 }, "Ren gitarr",
                                                   NormalisableRange<float> (0.0f, 1.0f), 0.0f));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "level", 1 }, "Syntvolym",
                                                   NormalisableRange<float> (-30.0f, 12.0f, 0.1f), 0.0f,
                                                   AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "reverb", 1 }, "Reverb",
                                                   NormalisableRange<float> (0.0f, 1.0f), 0.25f));
    return l;
}

bool GuitarSynthProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const bool inOk  = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    return inOk && outOk;
}

void GuitarSynthProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlock = std::max (samplesPerBlock, 64);
    monoIn.assign ((size_t) maxBlock, 0.0f);
    outL.assign ((size_t) maxBlock, 0.0f);
    outR.assign ((size_t) maxBlock, 0.0f);
    engine.prepare (sampleRate, maxBlock);
    reverb.setSampleRate (sampleRate);
    reverb.reset();
    midiSounding = -1;
}

void GuitarSynthProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int total  = buffer.getNumSamples();

    // --- parametrar ---
    gs::GuitarSynthParams gp;
    gp.synth.engine       = juce::jlimit (0, gs::NumEngines - 1, (int) pSound->load());
    gp.synth.octave       = (int) pOctave->load();
    gp.synth.glideMs      = pGlide->load();
    gp.synth.brightness   = pBright->load();
    gp.synth.releaseScale = pRelease->load();
    gp.synth.bendFollow   = pBend->load() > 0.5f;
    gp.synth.sustain      = pSustain->load() > 0.5f;
    gp.thresholdDb        = pSens->load();
    gp.dryLevel           = pDry->load();
    gp.synthGainDb        = pLevel->load();
    gp.dynamics           = pDyn->load();
    engine.setParams (gp);

    juce::Reverb::Parameters rp;
    const float rv = pReverb->load();
    rp.roomSize = 0.55f + 0.35f * rv; rp.damping = 0.45f; rp.width = 1.0f;
    rp.wetLevel = 0.45f * rv; rp.dryLevel = 1.0f - 0.25f * rv;
    reverb.setParameters (rp);

    const int octaveShift = 12 * gp.synth.octave;

    for (int start = 0; start < total; start += maxBlock)
    {
        const int n = std::min (maxBlock, total - start);

        // gitarren till mono
        std::fill (monoIn.begin(), monoIn.begin() + n, 0.0f);
        if (numIn > 0)
        {
            for (int ch = 0; ch < numIn; ++ch)
            {
                const float* src = buffer.getReadPointer (ch, start);
                for (int i = 0; i < n; ++i) monoIn[(size_t) i] += src[i];
            }
            const float s = 1.0f / (float) numIn;
            for (int i = 0; i < n; ++i) monoIn[(size_t) i] *= s;
        }

        engine.process (monoIn.data(), outL.data(), outR.data(), n,
            [&] (int type, int note, float value, int off)
            {
                const int pos = start + off;
                if (type == 0)
                {
                    if (midiSounding >= 0) midi.addEvent (juce::MidiMessage::noteOff (1, midiSounding), pos);
                    midiSounding = juce::jlimit (0, 127, note + octaveShift);
                    const auto vel = (juce::uint8) juce::jlimit (1, 127, (int) std::lround (value * 127.0f));
                    midi.addEvent (juce::MidiMessage::pitchWheel (1, 8192), pos);
                    midi.addEvent (juce::MidiMessage::noteOn (1, midiSounding, vel), pos);
                }
                else if (type == 1)
                {
                    if (midiSounding >= 0) midi.addEvent (juce::MidiMessage::noteOff (1, midiSounding), pos);
                    midiSounding = -1;
                }
                else if (type == 2 && gp.synth.bendFollow)
                {
                    // pitch bend-omfång ±2 halvtoner (standard i de flesta syntar)
                    const int pw = juce::jlimit (0, 16383, 8192 + (int) std::lround (value / 2.0f * 8191.0f));
                    midi.addEvent (juce::MidiMessage::pitchWheel (1, pw), pos);
                }
            });

        if (rv > 0.001f) reverb.processStereo (outL.data(), outR.data(), n);

        if (numOut >= 2)
        {
            buffer.copyFrom (0, start, outL.data(), n);
            buffer.copyFrom (1, start, outR.data(), n);
        }
        else if (numOut == 1)
        {
            float* d = buffer.getWritePointer (0, start);
            for (int i = 0; i < n; ++i) d[i] = 0.5f * (outL[(size_t) i] + outR[(size_t) i]);
        }
    }
    for (int ch = 2; ch < numOut; ++ch) buffer.clear (ch, 0, total);

    uiNote.store (engine.currentNote());
    uiHz.store (engine.detectedHz());
    uiLevel.store (engine.inputLevelDb());
}

juce::AudioProcessorEditor* GuitarSynthProcessor::createEditor() { return new GuitarSynthEditor (*this); }

void GuitarSynthProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, destData);
}

void GuitarSynthProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GuitarSynthProcessor(); }
