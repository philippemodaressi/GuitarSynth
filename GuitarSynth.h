#pragma once
// Hela kedjan: gitarr in -> tonföljare -> syntmotor -> mix ut. Ingen JUCE här.
#include "PitchTracker.h"
#include "SynthEngine.h"
#include <vector>

namespace gs {

struct GuitarSynthParams
{
    SynthParams synth;
    float thresholdDb = -50.0f;  // känslighet
    float dryLevel    = 0.0f;    // 0..1, ren gitarr i mixen
    float synthGainDb = 0.0f;
    float dynamics    = 0.3f;    // 0..1, hur mycket syntens volym följer gitarrens dynamik
};

class GuitarSynth
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = (float) sampleRate;
        tracker.prepare (sampleRate);
        synth.prepare (sampleRate);
        env.assign ((size_t) std::max (maxBlock, 1), 0.0f);
        events.reserve (256);
        setParams (params);
    }

    void setParams (const GuitarSynthParams& np)
    {
        params = np;
        tracker.setThresholdDb (np.thresholdDb);
        synth.setParams (np.synth);
    }

    // in: mono gitarr. L/R skrivs över. midiOut(type, note, velocity, offset) anropas för varje not.
    template <typename MidiFn>
    void process (const float* in, float* L, float* R, int n, MidiFn&& midiOut)
    {
        if ((int) env.size() < n) env.resize ((size_t) n);
        events.clear();
        tracker.process (in, n, events, env.data());
        std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f);

        int pos = 0;
        for (const auto& e : events)
        {
            const int off = std::clamp (e.offset, 0, n);
            if (off > pos) { synth.render (L + pos, R + pos, off - pos); pos = off; }
            switch (e.type)
            {
                case TrackerEvent::NoteOn:  synth.noteOn (e.note, e.value); midiOut (0, e.note, e.value, off); break;
                case TrackerEvent::NoteOff: synth.noteOff (e.note);         midiOut (1, e.note, 0.0f, off);    break;
                case TrackerEvent::Legato:
                    midiOut (1, lastMidiNote, 0.0f, off);
                    synth.legato (e.note);
                    midiOut (0, e.note, lastVel, off);
                    break;
                case TrackerEvent::Bend: synth.setBend (e.value); midiOut (2, e.note, e.value, off); break;
            }
            if (e.type == TrackerEvent::NoteOn) { lastMidiNote = e.note; lastVel = e.value; }
            if (e.type == TrackerEvent::Legato) lastMidiNote = e.note;
        }
        if (pos < n) synth.render (L + pos, R + pos, n - pos);

        // nivåutjämning så att alla ljud blir ungefär lika starka
        static constexpr float trim[NumEngines] = { 0.5f, 0.45f, 1.0f, 0.45f, 0.85f, 0.75f, 0.75f, 1.6f, 1.6f, 1.7f };
        const float g = dbToGain (params.synthGainDb) * trim[std::clamp (params.synth.engine, 0, NumEngines - 1)];
        const float dyn = isKeyboardEngine (params.synth.engine) ? 0.0f : params.dynamics;
        const float thr = params.thresholdDb;
        for (int i = 0; i < n; ++i)
        {
            float wet = g;
            if (dyn > 0.0f)
            {
                const float d = std::clamp (gainToDb (env[(size_t) i]) - thr - 36.0f, -36.0f, 0.0f);
                wet *= 1.0f - dyn + dyn * dbToGain (d);
            }
            const float dry = params.dryLevel * in[i];
            L[i] = L[i] * wet + dry;
            R[i] = R[i] * wet + dry;
        }
    }

    int   currentNote() const { return tracker.currentNote(); }
    float detectedHz() const  { return tracker.detectedHz(); }
    float inputLevelDb() const { return tracker.levelDb(); }
    void  panic() { synth.allNotesOff (true); tracker.reset(); }

private:
    float sr = 48000;
    PitchTracker tracker;
    SynthEngine synth;
    GuitarSynthParams params;
    std::vector<float> env;
    std::vector<TrackerEvent> events;
    int lastMidiNote = -1;
    float lastVel = 0.8f;
};

} // namespace gs
