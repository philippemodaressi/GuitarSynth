#pragma once
// Syntmotor med 10 ljud: syntar (monofoniska, följer bends) och pianon (polyfoniska, klingar ut).
#include "DSPCommon.h"
#include <array>

namespace gs {

enum Engine
{
    SawLead = 0, SquareLead, SuperPad, SynthBass, SynthBrass, Organ,
    EPiano, GrandPiano, HonkyTonk, FeltPiano, NumEngines
};

inline const char* engineName (int e)
{
    static const char* names[] = { "Saw Lead", "Square Lead", "Supersaw Pad", "Synth Bas", "Synth Brass",
                                   "Orgel", "Elpiano (FM)", "Flygel", "Honky-Tonk Piano", "Felt Piano" };
    return (e >= 0 && e < NumEngines) ? names[e] : "?";
}
// "Klaviaturljud" = polyfoniska, ingen pitch-följning, styrs av anslagsstyrka.
inline bool isKeyboardEngine (int e) { return e == EPiano || e == GrandPiano || e == HonkyTonk || e == FeltPiano; }

struct SynthParams
{
    int   engine = SawLead;
    int   octave = 0;          // -2..+2
    float glideMs = 30.0f;
    float brightness = 0.6f;   // 0..1
    float releaseScale = 1.0f; // 0.25..4
    bool  sustain = false;     // "sustainpedal" för pianon
    bool  bendFollow = true;   // syntar följer gitarrens bends/vibrato
};

struct Voice
{
    static constexpr int MAXP = 20;

    bool active = false, held = false;
    int note = -1, engine = 0;
    float vel = 1, sr = 48000;
    float targetPitch = 60, curPitch = 60;
    uint32_t age = 0;
    Env amp, fenv;
    SVF filt[2];
    float ph[8] {}, lfo = 0;
    Rng rng;

    // piano
    int np = 0;
    float pph1[MAXP] {}, pph2[MAXP] {}, inc1[MAXP] {}, inc2[MAXP] {};
    float lvF[MAXP] {}, lvS[MAXP] {}, cF[MAXP] {}, cS[MAXP] {};
    float damp = 1, dampC = 1, hamLvl = 0, hamC = 0, hamLp = 0, hamLpC = 0, level = 1;
    // FM-elpiano
    float idx = 0, idxC = 1, idxFloor = 0, tine = 0, tineC = 0;

    void start (int n, float v, int eng, int octave, const SynthParams& p, float sampleRate, uint32_t seed)
    {
        sr = sampleRate; note = n; vel = v; engine = eng; active = true; held = true; age = 0;
        rng.s = seed | 1u;
        float pitch = (float) (n + 12 * octave) + (eng == SynthBass ? -12.0f : 0.0f);
        targetPitch = curPitch = pitch;
        for (auto& f : filt) f.reset();
        for (auto& q : ph) q = rng.uni();
        lfo = rng.uni();
        const float rs = p.releaseScale;
        amp.v = 0; fenv.v = 0;

        switch (eng)
        {
            case SawLead:    amp.set (0.003f, 2.0f, 0.80f, 0.25f * rs, sr); fenv.set (0.001f, 0.7f, 0.30f, 0.3f, sr); break;
            case SquareLead: amp.set (0.003f, 1.5f, 0.85f, 0.20f * rs, sr); fenv.set (0.001f, 0.5f, 0.40f, 0.2f, sr); break;
            case SuperPad:   amp.set (0.35f,  2.0f, 0.90f, 1.50f * rs, sr); fenv.set (0.60f,  2.5f, 0.60f, 1.5f, sr); break;
            case SynthBass:  amp.set (0.002f, 1.0f, 0.70f, 0.08f * rs, sr); fenv.set (0.001f, 0.30f, 0.10f, 0.1f, sr); break;
            case SynthBrass: amp.set (0.035f, 1.0f, 0.80f, 0.25f * rs, sr); fenv.set (0.08f,  0.7f, 0.50f, 0.3f, sr); break;
            case Organ:      amp.set (0.004f, 0.1f, 1.00f, 0.06f * rs, sr); ph[7] = 0; break;
            case EPiano:     startEPiano (pitch, rs); break;
            default:         startPiano (pitch, eng, p.brightness, rs); break;
        }
        amp.noteOn(); fenv.noteOn();
    }

    void release (const SynthParams& p)
    {
        held = false;
        if (isKeyboardEngine (engine))
        {
            if (p.sustain) return;
            const float t = (engine == EPiano ? 0.35f : (targetPitch > 88 ? 2.5f : 0.35f)) * p.releaseScale;
            dampC = t60Coef (t, sr);
        }
        else { amp.noteOff(); fenv.noteOff(); }
    }
    void kill() { held = false; amp.kill (sr); dampC = t60Coef (0.01f, sr); }

    void startEPiano (float pitch, float rs)
    {
        (void) rs;
        const float t = std::clamp (5.0f * std::exp2 (-(pitch - 48.0f) / 24.0f), 1.0f, 8.0f);
        lvS[0] = 1.0f; cS[0] = t60Coef (t, sr);
        idx = 0.15f + 0.55f * vel; idxC = t60Coef (1.2f, sr); idxFloor = 0.05f;
        tine = 0.35f * vel; tineC = t60Coef (0.08f, sr);
        damp = 1; dampC = 1; ph[0] = ph[1] = ph[2] = 0;
    }

    void startPiano (float pitch, int eng, float bright, float rs)
    {
        (void) rs;
        const float f0 = midiToHz (pitch);
        const float B = std::clamp (0.00025f * std::exp2 ((pitch - 60.0f) / 18.0f), 0.00005f, 0.01f);
        const float t1 = std::clamp (14.0f * std::exp2 (-(pitch - 21.0f) / 20.0f), 0.6f, 14.0f);
        const bool felt = eng == FeltPiano, honky = eng == HonkyTonk;
        const float hard = (0.35f + 0.65f * vel) * (felt ? 0.45f : 1.0f);
        const float slope = 2.3f - 1.4f * bright * hard + (honky ? -0.2f : 0.0f);
        const int maxP = felt ? 10 : MAXP;
        const float detC = honky ? 7.0f + 4.0f * rng.uni() : 0.15f + 0.35f * rng.uni();
        const float det = std::exp2 (detC / 1200.0f);
        float sum = 0; np = 0;
        for (int k = 1; k <= maxP; ++k)
        {
            const float fn = f0 * (float) k * std::sqrt (1.0f + B * (float) (k * k));
            if (fn * det > 0.42f * sr) break;
            const float comb = 0.3f + 0.7f * std::fabs (std::sin (kPi * (float) k / 7.3f));   // hammarens anslagspunkt
            const float a = comb / std::pow ((float) k, slope);
            const float Tn = t1 / (1.0f + (felt ? 0.9f : 0.45f) * (float) (k - 1));
            const int i = np++;
            inc1[i] = fn / sr; inc2[i] = fn * det / sr;
            pph1[i] = 0; pph2[i] = rng.uni() * 0.02f;
            lvF[i] = 0.7f * a; lvS[i] = 0.3f * a;
            cF[i] = t60Coef (Tn * 0.2f, sr); cS[i] = t60Coef (Tn, sr);
            sum += a;
        }
        const float g = (0.2f + 0.8f * vel * vel) * 0.55f / std::max (sum, 1.0e-3f);
        for (int i = 0; i < np; ++i) { lvF[i] *= g; lvS[i] *= g; }
        damp = 1; dampC = 1; level = 1;
        hamLvl = (felt ? 0.05f : 0.12f) * vel * (0.3f + bright); hamC = t60Coef (0.012f, sr);
        hamLpC = onePoleCoef (1.0f / (kTwoPi * std::min (f0 * 6.0f, 7000.0f)), sr); hamLp = 0;
        if (felt) filt[0].set (std::min (f0 * 5.0f, 6000.0f), 0.0f, sr);
    }

    // Lägger till ljud i L/R
    void render (float* L, float* R, int n, const SynthParams& p, float bendSemis, float glideCoef)
    {
        const float* tab = SineTable::data();
        const float bright = p.brightness;
        const float bend = p.bendFollow ? bendSemis : 0.0f;

        if (isKeyboardEngine (engine)) { renderKeys (L, R, n, tab, bright); return; }

        float hz = midiToHz (curPitch);
        for (int i = 0; i < n; ++i, ++age)
        {
            if ((age & 7) == 0)
            {
                curPitch += (targetPitch + bend - curPitch) * std::min (1.0f, glideCoef * 8.0f);
                hz = midiToHz (curPitch);
            }
            const float a = amp.next();
            const float fe = fenv.next();
            if (amp.idle()) { active = false; return; }
            const float dt = hz / sr;
            float l = 0, r = 0;

            switch (engine)
            {
                case SawLead:
                {
                    const float d1 = dt * 1.0035f, d2 = dt * 0.9965f;
                    const float s1 = sawBlep (ph[0], d1), s2 = sawBlep (ph[1], d2), sub = pulseBlep (ph[2], dt * 0.5f, 0.5f);
                    adv (ph[0], d1); adv (ph[1], d2); adv (ph[2], dt * 0.5f);
                    if ((age & 7) == 0) setCut (hz * (1.5f + 22.0f * bright * bright) * (1.0f + 3.0f * fe), 0.35f);
                    l = filt[0].lp (0.6f * s1 + 0.4f * s2 + 0.25f * sub);
                    r = filt[1].lp (0.4f * s1 + 0.6f * s2 + 0.25f * sub);
                    break;
                }
                case SquareLead:
                {
                    lfo += 0.3f / sr; if (lfo >= 1) lfo -= 1;
                    const float pw = 0.5f + 0.15f * fastSin (tab, lfo);
                    const float s = pulseBlep (ph[0], dt, pw);
                    const float s2 = pulseBlep (ph[1], dt * 1.002f, 0.5f);
                    adv (ph[0], dt); adv (ph[1], dt * 1.002f);
                    if ((age & 7) == 0) setCut (hz * (1.5f + 16.0f * bright * bright) * (1.0f + 2.0f * fe), 0.2f);
                    l = filt[0].lp (0.7f * s + 0.3f * s2); r = filt[1].lp (0.3f * s + 0.7f * s2);
                    break;
                }
                case SuperPad:
                {
                    static constexpr float cents[7] = { -21, -13, -6, 0, 6, 13, 21 };
                    static constexpr float panL[7]  = { 1.0f, 0.2f, 0.8f, 0.5f, 0.2f, 0.8f, 0.0f };
                    for (int k = 0; k < 7; ++k)
                    {
                        const float d = dt * std::exp2 (cents[k] / 1200.0f);
                        const float s = sawBlep (ph[k], d); adv (ph[k], d);
                        l += s * panL[k]; r += s * (1.0f - panL[k]);
                    }
                    if ((age & 7) == 0) setCut (hz * (2.0f + 14.0f * bright * bright) * (0.6f + 0.6f * fe), 0.15f);
                    l = filt[0].lp (l * 0.3f); r = filt[1].lp (r * 0.3f);
                    break;
                }
                case SynthBass:
                {
                    const float s = sawBlep (ph[0], dt), sub = pulseBlep (ph[1], dt * 0.5f, 0.5f);
                    adv (ph[0], dt); adv (ph[1], dt * 0.5f);
                    if ((age & 7) == 0) setCut (hz * (1.2f + 10.0f * bright * bright) * (1.0f + 6.0f * fe), 0.55f);
                    l = r = filt[0].lp (0.7f * s + 0.5f * sub);
                    break;
                }
                case SynthBrass:
                {
                    const float d1 = dt * 0.997f, d3 = dt * 1.003f;
                    const float s = sawBlep (ph[0], d1) + sawBlep (ph[1], dt) + sawBlep (ph[2], d3);
                    adv (ph[0], d1); adv (ph[1], dt); adv (ph[2], d3);
                    if ((age & 7) == 0) setCut (hz * (1.0f + 10.0f * bright) * (0.6f + 3.0f * fe), 0.1f);
                    l = r = filt[0].lp (s * 0.33f);
                    break;
                }
                case Organ:
                {
                    lfo += 6.2f / sr; if (lfo >= 1) lfo -= 1;            // "leslie"
                    const float lf = fastSin (tab, lfo);
                    const float d = dt * (1.0f + 0.0025f * lf);
                    static constexpr float ratio[6] = { 0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 6.0f };
                    const float bars[6] = { 0.7f, 1.0f, 0.75f * bright + 0.2f, 0.5f * bright, 0.4f * bright, 0.25f * bright };
                    float s = 0;
                    for (int k = 0; k < 6; ++k)
                    {
                        if (d * ratio[k] < 0.45f) s += bars[k] * fastSin (tab, ph[k]);
                        adv (ph[k], d * ratio[k]);
                    }
                    float click = 0;
                    if (age < (uint32_t) (0.004f * sr)) click = 0.15f * rng.next() * (1.0f - (float) age / (0.004f * sr));
                    s = s * 0.28f + click;
                    l = s * (1.0f + 0.25f * lf); r = s * (1.0f - 0.25f * lf);
                    break;
                }
                default: break;
            }
            L[i] += l * a * vel; R[i] += r * a * vel;
        }
    }

    void renderKeys (float* L, float* R, int n, const float* tab, float bright)
    {
        if (engine == EPiano)
        {
            const float f = midiToHz (curPitch), dt = f / sr;
            const bool tineOk = dt * 14.0f < 0.45f;
            for (int i = 0; i < n; ++i, ++age)
            {
                lvS[0] *= cS[0]; damp *= dampC; idx = idxFloor + (idx - idxFloor) * idxC; tine *= tineC;
                const float a = lvS[0] * damp * (0.25f + 0.75f * vel);
                const float m = fastSin (tab, ph[1]);
                float s = fastSin (tab, ph[0] + idx * (0.5f + bright) * m);
                if (tineOk) s += tine * bright * fastSin (tab, ph[2]);
                adv (ph[0], dt); adv (ph[1], dt); adv (ph[2], dt * 14.0f);
                lfo += 4.5f / sr; if (lfo >= 1) lfo -= 1;
                const float pan = 0.3f * fastSin (tab, lfo);
                L[i] += s * a * 0.45f * (1.0f + pan); R[i] += s * a * 0.45f * (1.0f - pan);
            }
            if (lvS[0] * damp < 1.0e-4f) active = false;
            return;
        }

        const float pan = std::clamp ((curPitch - 60.0f) / 60.0f, -0.4f, 0.4f);
        const bool felt = engine == FeltPiano;
        for (int i = 0; i < n; ++i, ++age)
        {
            float s1 = 0, s2 = 0;
            for (int k = 0; k < np; ++k)
            {
                lvF[k] *= cF[k]; lvS[k] *= cS[k];
                const float a = lvF[k] + lvS[k];
                s1 += a * fastSin (tab, pph1[k]);
                s2 += a * fastSin (tab, pph2[k]);
                pph1[k] += inc1[k]; if (pph1[k] >= 1.0f) pph1[k] -= 1.0f;
                pph2[k] += inc2[k]; if (pph2[k] >= 1.0f) pph2[k] -= 1.0f;
            }
            hamLvl *= hamC;
            hamLp += (rng.next() - hamLp) * hamLpC;
            const float ham = hamLp * hamLvl;
            damp *= dampC;
            float l = (0.62f * s1 + 0.38f * s2 + ham) * damp;
            float r = (0.38f * s1 + 0.62f * s2 + ham) * damp;
            if (felt) { const float m = filt[0].lp (0.5f * (l + r)); l = 0.7f * m + 0.3f * l; r = 0.7f * m + 0.3f * r; }
            L[i] += l * (1.0f - pan); R[i] += r * (1.0f + pan);
        }
        (void) bright;
        float tot = 0; for (int k = 0; k < np; ++k) tot += lvF[k] + lvS[k];
        level = tot * damp;
        if (level < 2.0e-5f) active = false;
    }

    float loudness() const
    {
        if (isKeyboardEngine (engine)) return engine == EPiano ? lvS[0] * damp : level;
        return amp.v;
    }

private:
    static void adv (float& p, float d) { p += d; if (p >= 1.0f) p -= 1.0f; }
    void setCut (float fc, float res) { filt[0].set (fc, res, sr); filt[1].set (fc, res, sr); }
};

class SynthEngine
{
public:
    static constexpr int NumVoices = 12;

    void prepare (double sampleRate) { sr = (float) sampleRate; allNotesOff (true); }
    void setParams (const SynthParams& np)
    {
        if (np.engine != p.engine) allNotesOff (true);
        const bool sustainReleased = p.sustain && ! np.sustain;
        p = np;
        if (sustainReleased) for (auto& v : voices) if (v.active && ! v.held) v.release (p);
        glideCoef = onePoleCoef (std::max (p.glideMs, 4.0f) * 0.001f, sr);
    }
    const SynthParams& params() const { return p; }

    void noteOn (int note, float vel)
    {
        if (! isKeyboardEngine (p.engine))
            for (auto& v : voices) if (v.active && v.held) v.release (p);   // mono: släpp föregående
        Voice& v = findVoice();
        v.start (note, vel, p.engine, p.octave, p, sr, ++seed * 2654435761u);
        lastVel = vel; bend = 0;
    }
    void noteOff (int note)
    {
        for (auto& v : voices) if (v.active && v.held && v.note == note) v.release (p);
    }
    void legato (int newNote)
    {
        bend = 0;
        if (isKeyboardEngine (p.engine))
        {
            for (auto& v : voices) if (v.active && v.held) v.release (p);
            Voice& v = findVoice();
            v.start (newNote, lastVel * 0.8f, p.engine, p.octave, p, sr, ++seed * 2654435761u);
            return;
        }
        for (auto& v : voices)
            if (v.active && v.held)
            {
                v.note = newNote;
                v.targetPitch = (float) (newNote + 12 * p.octave) + (p.engine == SynthBass ? -12.0f : 0.0f);
                return;
            }
        noteOn (newNote, lastVel);
    }
    void setBend (float semis) { bend = semis; }
    void allNotesOff (bool hard)
    {
        for (auto& v : voices) if (v.active) { if (hard) v.kill(); else v.release (p); }
    }

    void render (float* L, float* R, int n)
    {
        for (auto& v : voices) if (v.active) v.render (L, R, n, p, bend, glideCoef);
    }

private:
    Voice& findVoice()
    {
        for (auto& v : voices) if (! v.active) return v;
        Voice* best = &voices[0];
        for (auto& v : voices)                      // stjäl tystaste släppta röst
            if (! v.held && (best->held || v.loudness() < best->loudness())) best = &v;
        return *best;
    }

    std::array<Voice, NumVoices> voices;
    SynthParams p;
    float sr = 48000, glideCoef = 0.01f, bend = 0, lastVel = 0.8f;
    uint32_t seed = 1;
};

} // namespace gs
