// Offline test for the PROSTOR engine: stability, NaN/Inf, loudness per mode,
// infinite modes, mode switching, bypass trails. Also renders demo WAVs.
#include "../Source/dsp/ProstorEngine.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <xmmintrin.h>

using namespace prostor;

static void writeWav (const std::string& path, const std::vector<float>& L, const std::vector<float>& R, int fs)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) return;
    const uint32_t n = (uint32_t) L.size();
    const uint32_t dataBytes = n * 2 * 2;
    auto w32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); w32 (36 + dataBytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    w32 (16); w16 (1); w16 (2); w32 ((uint32_t) fs); w32 ((uint32_t) fs * 4); w16 (4); w16 (16);
    std::fwrite ("data", 1, 4, f); w32 (dataBytes);
    for (uint32_t i = 0; i < n; ++i)
    {
        int16_t a = (int16_t) std::lround (std::max (-1.f, std::min (1.f, L[i])) * 32000);
        int16_t b = (int16_t) std::lround (std::max (-1.f, std::min (1.f, R[i])) * 32000);
        std::fwrite (&a, 2, 1, f); std::fwrite (&b, 2, 1, f);
    }
    std::fclose (f);
}

// plucked test signal: decaying harmonic notes every ~1.2 s for the first 4 s
static float source (int i, int fs, Rng& rng)
{
    const float t = (float) i / fs;
    if (t > 4.2f) return 0.0f;
    const float notes[] = { 196.0f, 246.9f, 293.7f, 392.0f };
    const int k = (int) (t / 1.05f);
    const float tn = t - k * 1.05f;
    const float fr = notes[k % 4];
    float s = 0;
    for (int h = 1; h <= 6; ++h) s += std::sin (kTwoPi * fr * h * tn) / (float) h;
    return 0.25f * s * std::exp (-tn * 3.0f) + 0.002f * rng.bipolar() * std::exp (-tn * 40.0f);
}

struct Result { double rmsWet; float peak; bool finite; double tailRms; };

static Result run (Params p, int fs, float seconds, const char* wav = nullptr, int switchToMode = -1, float infAt = -1)
{
    Engine e; e.setParams (p); e.prepare (fs);
    const int block = 256, total = (int) (seconds * fs);
    std::vector<float> outL (total), outR (total);
    Rng rng;
    Result r { 0, 0, true, 0 };
    float L[block], R[block];
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        for (int i = 0; i < n; ++i) { L[i] = R[i] = source (pos + i, fs, rng); }
        if (switchToMode >= 0 && pos > total / 2) { p.mode = switchToMode; }
        if (infAt > 0) p.infinite = (float) pos / fs > infAt && (float) pos / fs < infAt + 3.0f;
        e.setParams (p);
        e.process (L, R, n);
        for (int i = 0; i < n; ++i)
        {
            outL[pos + i] = L[i]; outR[pos + i] = R[i];
            if (! std::isfinite (L[i]) || ! std::isfinite (R[i])) r.finite = false;
            r.peak = std::max (r.peak, std::max (std::abs (L[i]), std::abs (R[i])));
            r.rmsWet += (double) L[i] * L[i] + (double) R[i] * R[i];
            if (pos + i > total - fs) r.tailRms += (double) L[i] * L[i];
        }
    }
    r.rmsWet = std::sqrt (r.rmsWet / (2.0 * total));
    r.tailRms = std::sqrt (r.tailRms / fs);
    if (wav) writeWav (wav, outL, outR, fs);
    return r;
}

int main (int argc, char** argv)
{
    _mm_setcsr (_mm_getcsr() | 0x8040);   // FTZ / DAZ
    const bool renderDemos = argc > 1 && std::strcmp (argv[1], "--demos") == 0;
    int failures = 0;

    for (int fs : { 44100, 48000, 96000 })
    {
        std::printf ("== %d Hz ==\n", fs);
        for (int m = 0; m < NumModes; ++m)
        {
            Params p; p.mode = m; p.blend = 1.0f; p.decay = 0.6f; p.mod = 0.5f;
            std::string name = std::string ("demo_") + Engine::modeName (m) + ".wav";
            Result r = run (p, fs, 9.0f, (renderDemos && fs == 48000) ? name.c_str() : nullptr);
            const bool ok = r.finite && r.peak < 2.5f && r.tailRms < 0.2;
            std::printf ("  %-10s rms %.4f (%.1f dB) peak %.3f tail %.5f %s\n", Engine::modeName (m),
                         r.rmsWet, gainToDb ((float) r.rmsWet), r.peak, r.tailRms, ok ? "OK" : "FAIL");
            if (! ok) ++failures;

            // extreme settings: max decay, max mod, max feedback, infinite both kinds
            for (int inf = 0; inf < 2; ++inf)
            {
                Params q = p; q.decay = 1.0f; q.mod = 1.0f; q.hi = 1.0f; q.lo = 1.0f; q.rate = 1.0f;
                q.balance = 0.5f; q.feedback = 1.0f; q.infType = inf;
                Result x = run (q, fs, 12.0f, nullptr, -1, 2.0f);
                const bool ok2 = x.finite && x.peak < 3.0f;
                if (! ok2) { std::printf ("    extreme inf=%d FAIL peak %.3f finite %d\n", inf, x.peak, (int) x.finite); ++failures; }
            }
        }
        // mode switching
        Params s; s.blend = 0.5f;
        for (int m = 0; m < NumModes; ++m)
        {
            s.mode = m;
            Result x = run (s, fs, 5.0f, nullptr, (m + 3) % NumModes);
            if (! x.finite || x.peak > 2.0f) { std::printf ("  switch %d FAIL\n", m); ++failures; }
        }
        // dynamics
        for (int d = 0; d < 3; ++d)
        {
            Params q; q.dynMode = d; q.blend = 0.6f;
            Result x = run (q, fs, 5.0f);
            std::printf ("  dyn %d rms %.4f %s\n", d, x.rmsWet, x.finite ? "OK" : "FAIL");
            if (! x.finite) ++failures;
        }
    }

    if (renderDemos)
    {
        Params p; p.mode = Hall; p.blend = 0.5f; p.decay = 0.5f; p.infType = Sustain;
        run (p, 48000, 10.0f, "demo_HALL_infinite.wav", -1, 3.0f);
        Params d; d.mode = Room; d.blend = 0.5f; d.balance = 0.5f; d.feedback = 0.45f;
        run (d, 48000, 9.0f, "demo_ROOM_plus_delay.wav");
    }

    std::printf (failures ? "\n%d FAILURES\n" : "\nALL TESTS PASSED\n", failures);
    return failures ? 1 : 0;
}
