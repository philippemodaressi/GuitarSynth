#pragma once
// Monofonisk tonföljare för gitarr: YIN-algoritm på nedsamplad signal
// + anslagsdetektering (onset) + notlogik som ger NoteOn/NoteOff/Legato/Bend-händelser.
#include "DSPCommon.h"
#include <vector>

namespace gs {

struct TrackerEvent
{
    enum Type { NoteOn, NoteOff, Legato, Bend } type;
    int   offset   = 0;     // sampelposition i blocket
    int   note     = -1;    // MIDI-not
    float value    = 0;     // velocity (0..1) för NoteOn, halvtoner för Bend
};

class PitchTracker
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        D = std::max (1, (int) std::lround (sr / 12000.0f));       // ~12 kHz analysfrekvens
        dsr = sr / (float) D;
        tauMax = (int) std::ceil (dsr / kMinHz) + 2;
        tauMin = std::max (2, (int) std::floor (dsr / kMaxHz));
        N = W + tauMax;
        ring.assign ((size_t) (2 * N), 0.0f);
        df.assign ((size_t) (tauMax + 2), 0.0f);
        cm.assign ((size_t) (tauMax + 2), 1.0f);

        hp.highpass (55.0f, 0.707f, sr);
        lp1.lowpass (1800.0f, 0.54f, sr);
        lp2.lowpass (1800.0f, 1.31f, sr);

        fastAtt = onePoleCoef (0.0005f, sr); fastRel = onePoleCoef (0.015f, sr);
        slowAtt = onePoleCoef (0.020f,  sr); slowRel = onePoleCoef (0.200f, sr);
        folAtt  = onePoleCoef (0.001f,  sr); folRel  = onePoleCoef (0.080f, sr);
        hopSec = (float) hop / dsr;
        reset();
    }

    void reset()
    {
        std::fill (ring.begin(), ring.end(), 0.0f);
        hp.reset(); lp1.reset(); lp2.reset();
        writePos = 0; filled = 0; decim = 0; hopCount = 0;
        envFast = envSlow = envFol = 0; refractory = 0;
        gateOpen = false; cur = -1; lastCand = -1; stable = 0; settled = 0; prevM = -100.0f;
        pendingRetrig = false; onsetFlag = false; onsetAge = 0; onsetPeak = 0; unconfTime = 0;
        bend = 0; lastHz = 0; confident = false;
    }

    void setThresholdDb (float db) { thrDb = db; thrLin = dbToGain (db); }

    // Bearbeta ett block. 'envOut' (kan vara nullptr) får gitarrens amplitudkurva per sampel.
    void process (const float* in, int n, std::vector<TrackerEvent>& events, float* envOut)
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = hp.process (in[i]);
            const float r = std::fabs (x);

            envFast += (r - envFast) * (r > envFast ? fastAtt : fastRel);
            envSlow += (r - envSlow) * (r > envSlow ? slowAtt : slowRel);
            envFol  += (r - envFol)  * (r > envFol  ? folAtt  : folRel);
            if (envOut) envOut[i] = envFol;

            if (refractory > 0) --refractory;
            if (refractory == 0 && envFast > thrLin && envFast > envSlow * 2.0f)
            {
                onsetFlag = true; onsetPeak = 0;
                refractory = (int) (0.06f * sr);
            }
            onsetPeak = std::max (onsetPeak, envFast);

            const float y = lp2.process (lp1.process (x));
            if (++decim >= D)
            {
                decim = 0;
                ring[(size_t) writePos] = y;
                ring[(size_t) (writePos + N)] = y;
                writePos = (writePos + 1) % N;
                if (filled < N) ++filled;
                if (++hopCount >= hop)
                {
                    hopCount = 0;
                    if (filled >= N) analyse (i, events);
                }
            }
        }
    }

    int   currentNote() const { return cur; }
    float detectedHz() const  { return confident ? lastHz : 0.0f; }
    float levelDb() const     { return gainToDb (envFol); }

private:
    static constexpr float kMinHz = 60.0f;    // ner till B1 (7-strängad / nedstämd)
    static constexpr float kMaxHz = 1400.0f;  // högsta E-strängen, band 24
    static constexpr int   W = 256;           // integrationsfönster (~21 ms)
    static constexpr int   hop = 32;          // analys var ~2,7 ms

    void analyse (int offset, std::vector<TrackerEvent>& events)
    {
        // Fönstret: de senaste N samplen, x[0] äldst. Jämför de senaste W samplen med fördröjda kopior.
        const float* x = ring.data() + writePos;
        float energy = 0;
        for (int j = tauMax; j < N; ++j) energy += x[j] * x[j];

        for (int tau = 1; tau <= tauMax; ++tau)
        {
            float d = 0;
            for (int j = tauMax; j < N; ++j) { const float e = x[j] - x[j - tau]; d += e * e; }
            df[(size_t) tau] = d;
        }
        float run = 0; cm[0] = 1;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            run += df[(size_t) tau];
            cm[(size_t) tau] = run > 1.0e-12f ? df[(size_t) tau] * (float) tau / run : 1.0f;
        }

        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
            if (cm[(size_t) tau] < 0.15f)
            {
                while (tau + 1 < tauMax && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau;
                best = tau; break;
            }
        if (best < 0)
        {
            best = tauMin;
            for (int tau = tauMin; tau < tauMax; ++tau) if (cm[(size_t) tau] < cm[(size_t) best]) best = tau;
        }
        float shift = 0;
        if (best > 1 && best < tauMax)
        {
            const float a = cm[(size_t) best - 1], b = cm[(size_t) best], c = cm[(size_t) best + 1];
            const float den = a - 2 * b + c;
            if (std::fabs (den) > 1.0e-9f) shift = std::clamp (0.5f * (a - c) / den, -0.5f, 0.5f);
        }
        const float hz = dsr / ((float) best + shift);
        const float aper = cm[(size_t) best];
        const bool loudEnough = energy / (float) W > thrLin * thrLin * 0.05f;
        confident = aper < 0.22f && loudEnough && hz >= kMinHz * 0.97f && hz <= kMaxHz;
        if (confident) lastHz = hz;

        notelogic (offset, hz, events);
    }

    void notelogic (int offset, float hz, std::vector<TrackerEvent>& events)
    {
        const float envDb = gainToDb (envFol);
        if (! gateOpen && envDb > thrDb)          gateOpen = true;
        else if (gateOpen && envDb < thrDb - 8.0f) gateOpen = false;

        if (! gateOpen)
        {
            if (cur >= 0) events.push_back ({ TrackerEvent::NoteOff, offset, cur, 0 });
            cur = -1; stable = 0; pendingRetrig = false; onsetFlag = false; unconfTime = 0;
            return;
        }

        if (onsetFlag) { pendingRetrig = true; onsetAge = 0; onsetFlag = false; }

        const float m = confident ? hzToMidi (hz) : 0.0f;
        const int cand = confident ? (int) std::lround (m) : -1;
        if (confident) { if (cand == lastCand) ++stable; else { stable = 1; lastCand = cand; } unconfTime = 0; }
        else           { stable = 0; unconfTime += hopSec; }
        // "settled" = tonhöjden står still (inte mitt i en övergång mellan två toner)
        if (confident && std::fabs (m - prevM) < 0.12f) ++settled; else settled = 0;
        prevM = confident ? m : -100.0f;

        auto velocity = [this]
        {
            const float pk = gainToDb (std::max (onsetPeak, envFol));
            return std::clamp (0.25f + (pk - thrDb) / 45.0f, 0.15f, 1.0f);
        };

        if (cur < 0)
        {
            if (confident && stable >= 2)
            {
                cur = cand; bend = 0; pendingRetrig = false;
                events.push_back ({ TrackerEvent::NoteOn, offset, cur, velocity() });
            }
        }
        else
        {
            if (pendingRetrig)
            {
                onsetAge += hopSec;
                if (onsetAge >= 0.012f && confident && stable >= 2 && settled >= 1)
                {
                    events.push_back ({ TrackerEvent::NoteOff, offset, cur, 0 });
                    cur = cand; bend = 0;
                    events.push_back ({ TrackerEvent::NoteOn, offset, cur, velocity() });
                    pendingRetrig = false;
                }
                else if (onsetAge > 0.09f) pendingRetrig = false;
            }
            else if (confident && stable >= 3 && settled >= 3 && cand != cur && std::fabs (m - (float) cur) > 0.7f)
            {
                cur = cand;                                   // hammer-on / slide / stor bend
                events.push_back ({ TrackerEvent::Legato, offset, cur, 0 });
            }

            if (cur >= 0 && unconfTime > 0.25f)               // dämpad sträng / bara brus
            {
                events.push_back ({ TrackerEvent::NoteOff, offset, cur, 0 });
                cur = -1; stable = 0;
            }
        }

        if (cur >= 0 && confident)
        {
            const float b = std::clamp (m - (float) cur, -2.5f, 2.5f);
            if (std::fabs (b - bend) > 0.005f) { bend = b; events.push_back ({ TrackerEvent::Bend, offset, cur, bend }); }
        }
    }

    float sr = 48000, dsr = 12000, hopSec = 0.0027f;
    int D = 4, N = 0, tauMax = 0, tauMin = 2;
    std::vector<float> ring, df, cm;
    Biquad hp, lp1, lp2;
    int writePos = 0, filled = 0, decim = 0, hopCount = 0;

    float fastAtt = 0, fastRel = 0, slowAtt = 0, slowRel = 0, folAtt = 0, folRel = 0;
    float envFast = 0, envSlow = 0, envFol = 0;
    int refractory = 0;

    float thrDb = -50.0f, thrLin = dbToGain (-50.0f);
    bool gateOpen = false, pendingRetrig = false, onsetFlag = false, confident = false;
    int cur = -1, lastCand = -1, stable = 0, settled = 0;
    float prevM = -100.0f;
    float onsetAge = 0, onsetPeak = 0, unconfTime = 0, bend = 0, lastHz = 0;
};

} // namespace gs
