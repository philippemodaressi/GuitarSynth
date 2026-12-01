// Offline-test: simulerar en gitarr (Karplus-Strong), kör den genom GuitarSynth,
// kontrollerar att rätt toner hittas och renderar WAV-filer för varje ljud.
// Bygg: g++ -O2 -std=c++17 -I../Source tests/offline_render.cpp -o offline_render
#include "DSP/GuitarSynth.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

struct NoteSpec { int midi; float dur; bool legato; float vel; bool restAfter; };

static void writeWav (const std::string& path, const std::vector<float>& L, const std::vector<float>& R, int sr)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) return;
    const uint32_t n = (uint32_t) L.size(), dataBytes = n * 4;
    auto w32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); w32 (36 + dataBytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    w32 (16); w16 (1); w16 (2); w32 ((uint32_t) sr); w32 ((uint32_t) sr * 4); w16 (4); w16 (16);
    std::fwrite ("data", 1, 4, f); w32 (dataBytes);
    for (uint32_t i = 0; i < n; ++i)
    {
        int16_t a = (int16_t) std::lround (std::clamp (L[i], -1.0f, 1.0f) * 32000.0f);
        int16_t b = (int16_t) std::lround (std::clamp (R[i], -1.0f, 1.0f) * 32000.0f);
        std::fwrite (&a, 2, 1, f); std::fwrite (&b, 2, 1, f);
    }
    std::fclose (f);
}

// Enkel Karplus-Strong-sträng med bråkdels-delay.
struct KSString
{
    std::vector<float> buf; int w = 0; float delay = 100, damp = 0.996f, lp = 0, muteGain = 1; gs::Rng rng;
    void init (float sr) { buf.assign ((size_t) (sr / 50), 0.0f); }
    void setFreq (float f, float sr) { delay = sr / f; }
    void pluck (float vel)
    {
        const int L = (int) delay; float prev = 0;
        for (int i = 0; i < L; ++i)
        {
            float x = rng.next(); prev = 0.5f * prev + 0.5f * x;   // lite mjukare anslag
            const int idx = (w - L + i + (int) buf.size()) % (int) buf.size();
            buf[(size_t) idx] = prev * vel * 0.8f;
        }
        muteGain = 1;
    }
    float tick()
    {
        const float rp = (float) w - delay;
        const float rpos = rp < 0 ? rp + (float) buf.size() : rp;
        const int i0 = (int) rpos; const float fr = rpos - (float) i0;
        const float a = buf[(size_t) (i0 % buf.size())], b = buf[(size_t) ((i0 + 1) % buf.size())];
        const float y = a + (b - a) * fr;
        lp = 0.5f * (y + lp);
        buf[(size_t) w] = lp * damp * muteGain;
        w = (w + 1) % (int) buf.size();
        return y;
    }
};

int main (int argc, char** argv)
{
    const int sr = argc > 2 ? std::atoi (argv[2]) : 48000;
    const std::string outDir = argc > 1 ? argv[1] : ".";

    const std::vector<NoteSpec> song = {
        {40,0.7f,false,0.9f,false},{45,0.6f,false,0.8f,false},{50,0.6f,false,0.8f,false},{55,0.6f,false,0.8f,false},
        {59,0.6f,false,0.8f,false},{64,0.9f,false,0.9f,true},
        {64,0.3f,false,0.7f,false},{64,0.3f,false,0.7f,false},{67,0.3f,false,0.8f,false},{69,0.3f,true,0.6f,false},
        {71,0.6f,false,0.9f,false},{69,0.3f,false,0.7f,false},{67,0.3f,false,0.7f,false},{64,1.2f,false,0.9f,true},
        {76,0.4f,false,0.8f,false},{79,0.4f,false,0.8f,false},{84,0.9f,false,0.9f,true},
        {48,0.5f,false,0.6f,false},{52,0.5f,false,0.7f,false},{55,0.5f,false,0.8f,false},{60,1.5f,false,1.0f,true},
    };

    // --- rendera "gitarren" ---
    std::vector<float> guitar; std::vector<std::pair<float,int>> expected; // (starttid, not)
    KSString str; str.init ((float) sr);
    float t = 0.3f;
    guitar.assign ((size_t) (0.3f * sr), 0.0f);
    for (const auto& ns : song)
    {
        str.setFreq (gs::midiToHz ((float) ns.midi), (float) sr);
        if (! ns.legato) str.pluck (ns.vel);
        expected.push_back ({ t, ns.midi });
        const int len = (int) (ns.dur * sr);
        for (int i = 0; i < len; ++i)
        {
            if (ns.restAfter && i > len - (int) (0.25f * sr)) str.muteGain = 0.97f;  // dämpa strängen
            guitar.push_back (0.5f * str.tick() + 0.0003f * str.rng.next());
        }
        t += ns.dur;
    }
    for (int i = 0; i < sr; ++i) guitar.push_back (0.5f * str.tick() * 0.0f);

    writeWav (outDir + "/00_gitarr_torr.wav", guitar, guitar, sr);

    // --- testa tonföljningen ---
    int failures = 0;
    {
        gs::GuitarSynth g; g.prepare (sr, 512);
        gs::GuitarSynthParams p; g.setParams (p);
        std::vector<float> L (512), R (512);
        struct Ev { float time; int type; int note; };
        std::vector<Ev> evs;
        for (size_t pos = 0; pos < guitar.size(); pos += 512)
        {
            const int n = (int) std::min<size_t> (512, guitar.size() - pos);
            g.process (guitar.data() + pos, L.data(), R.data(), n, [&] (int type, int note, float, int off)
            { if (type != 2) evs.push_back ({ (float) (pos + (size_t) off) / sr, type, note }); });
        }
        std::printf ("Händelser:\n");
        for (auto& e : evs) if (e.type == 0) std::printf ("  %.3f s  ON  %d\n", e.time, e.note);
        float latSum = 0; int found = 0;
        for (size_t k = 0; k < expected.size(); ++k)
        {
            const float t0 = expected[k].first, t1 = k + 1 < expected.size() ? expected[k + 1].first : 1e9f;
            bool ok = false;
            for (auto& e : evs)
                if (e.type == 0 && e.time >= t0 && e.time < std::min (t1, t0 + 0.1f) && e.note == expected[k].second)
                { ok = true; latSum += e.time - t0; ++found; break; }
            if (! ok) { ++failures; std::printf ("  MISSAD: not %d vid %.3f s\n", expected[k].second, t0); }
        }
        int wrong = 0;
        for (auto& e : evs)
        {
            if (e.type != 0) continue;
            int exp = -1; for (auto& x : expected) if (x.first <= e.time) exp = x.second;
            if (e.note != exp) { ++wrong; std::printf ("  FEL: %.3f s spelade %d, väntat %d\n", e.time, e.note, exp); }
        }
        std::printf ("Träffade %d/%zu toner, felaktiga noter: %d, medellatens %.1f ms\n",
                     found, expected.size(), wrong, found ? 1000.0f * latSum / (float) found : 0.0f);
        failures += wrong;
    }

    // --- rendera alla ljud ---
    for (int e = 0; e < gs::NumEngines; ++e)
    {
        gs::GuitarSynth g; g.prepare (sr, 512);
        gs::GuitarSynthParams p; p.synth.engine = e; p.synthGainDb = -3.0f;
        if (e == gs::SynthBass) p.synth.octave = 0;
        if (gs::isKeyboardEngine (e)) p.synth.octave = 0;
        g.setParams (p);
        std::vector<float> outL (guitar.size()), outR (guitar.size());
        for (size_t pos = 0; pos < guitar.size(); pos += 256)
        {
            const int n = (int) std::min<size_t> (256, guitar.size() - pos);
            g.process (guitar.data() + pos, outL.data() + pos, outR.data() + pos, n, [] (int, int, float, int) {});
        }
        float peak = 0; for (size_t i = 0; i < outL.size(); ++i) peak = std::max ({ peak, std::fabs (outL[i]), std::fabs (outR[i]) });
        std::printf ("%-18s topp %.2f (%.1f dBFS)\n", gs::engineName (e), peak, gs::gainToDb (peak));
        char name[64]; std::snprintf (name, sizeof name, "/%02d_", e + 1);
        std::string fn = outDir + name + gs::engineName (e) + ".wav";
        for (auto& c : fn) if (c == ' ' || c == '(' || c == ')') c = '_';
        writeWav (fn, outL, outR, sr);
    }
    return failures > 2 ? 1 : 0;
}
