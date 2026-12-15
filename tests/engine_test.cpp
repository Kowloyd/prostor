// Offline test for the PROSTOR engine: stability, NaN/Inf, loudness per mode,
// infinite modes, mode switching, bypass trails. Also renders demo WAVs.
#include "../Source/dsp/ProstorEngine.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <xmmintrin.h>
#include <functional>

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


    // ======================= v1.1 additions =======================
    {
        const int fs = 48000;
        auto render = [&] (Params p, int seconds, std::function<void (int, float&, float&)> gen,
                           std::function<void (int, Params&)> automate,
                           std::vector<float>& outL, std::vector<float>& outR)
        {
            Engine e; e.setParams (p); e.prepare (fs);
            const int total = seconds * fs, block = 128;
            outL.assign ((size_t) total, 0.0f); outR.assign ((size_t) total, 0.0f);
            float L[block], R[block];
            for (int pos = 0; pos < total; pos += block)
            {
                const int n = std::min (block, total - pos);
                for (int i = 0; i < n; ++i) gen (pos + i, L[i], R[i]);
                if (automate) { automate (pos, p); e.setParams (p); }
                e.process (L, R, n);
                for (int i = 0; i < n; ++i) { outL[(size_t) (pos + i)] = L[i]; outR[(size_t) (pos + i)] = R[i]; }
            }
        };
        auto rmsOf = [] (const std::vector<float>& v, size_t a, size_t b)
        {
            double s = 0; for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
            return std::sqrt (s / (double) std::max<size_t> (1, b - a));
        };
        auto check = [&] (bool ok, const char* what) { std::printf ("  %-60s %s\n", what, ok ? "OK" : "FAIL"); if (! ok) ++failures; };
        Rng rng;
        std::vector<float> a, b, c, d;
        std::printf ("== v1.1: mono/stereo, filters, sync range, bypass ==\n");

        // --- MONO: identical L/R; loudness close to stereo for a mono guitar
        auto guitar = [&] (int i, float& l, float& r) { l = r = source (i, fs, rng); };
        for (int m = 0; m < NumModes; ++m)
        {
            Params p; p.mode = m; p.blend = 1.0f; p.stereo = false;   // wet only: the part MONO changes
            render (p, 6, guitar, nullptr, a, b);
            float maxDiff = 0; for (size_t i = 0; i < a.size(); ++i) maxDiff = std::max (maxDiff, std::abs (a[i] - b[i]));
            p.stereo = true;
            render (p, 6, guitar, nullptr, c, d);
            const double monoLvl = rmsOf (a, 0, a.size()), stLvl = 0.5 * (rmsOf (c, 0, c.size()) + rmsOf (d, 0, d.size()));
            const double diffDb = 20.0 * std::log10 (monoLvl / stLvl);
            char msg[160]; std::snprintf (msg, sizeof msg, "MONO %-9s L==R (max diff %.1e), wet level vs stereo %+.2f dB", Engine::modeName (m), maxDiff, diffDb);
            check (maxDiff < 1e-6f && std::abs (diffDb) < 0.3, msg);
        }

        // --- STEREO: a hard-left dry signal stays left (no dry leakage) at blend 0
        {
            Params p; p.blend = 0.0f;
            render (p, 2, [&] (int i, float& l, float& r) { l = source (i, fs, rng); r = 0.0f; }, nullptr, a, b);
            check (rmsOf (b, 0, b.size()) < 1e-7, "STEREO: no dry leakage between channels");
        }

        // --- BLEND 0 = bit-identical input
        {
            Params p; p.blend = 0.0f;
            std::vector<float> in ((size_t) fs * 2);
            render (p, 2, [&] (int i, float& l, float& r) { in[(size_t) i] = l = r = source (i, fs, rng); }, nullptr, a, b);
            float md = 0; for (size_t i = 0; i < a.size(); ++i) md = std::max (md, std::abs (a[i] - in[i]));
            check (md == 0.0f, "BLEND 0: output bit-identical to input");
        }

        // --- MONO <-> STEREO switching: no level jump in the dry path
        {
            Params p; p.blend = 0.0f;
            render (p, 3, [&] (int i, float& l, float& r) { l = 0.3f * std::sin (kTwoPi * 220.0f * i / fs); r = 0.3f * std::sin (kTwoPi * 330.0f * i / fs); },
                    [&] (int pos, Params& q) { q.stereo = ((pos / (fs / 2)) % 2) == 0; }, a, b);
            float jump = 0; for (size_t i = 1; i < a.size(); ++i) jump = std::max (jump, std::abs (a[i] - a[i - 1]));
            // a 220/330 Hz sine at 0.3 changes at most ~0.013 per sample; a click would be far larger
            check (jump < 0.03f, "MONO/STEREO switching is click-free");
        }

        // --- LO CUT / HI CUT on the wet signal
        auto sineLevel = [&] (float hz, float lo, float hi)
        {
            Params p; p.mode = Room; p.blend = 1.0f; p.decay = 0.3f; p.loCutHz = lo; p.hiCutHz = hi; p.mod = 0.0f;
            render (p, 3, [&] (int i, float& l, float& r) { l = r = 0.2f * std::sin (kTwoPi * hz * i / fs); }, nullptr, a, b);
            return rmsOf (a, (size_t) fs, a.size());
        };
        {
            const double off100 = sineLevel (100.0f, 20.0f, 20000.0f), cut100 = sineLevel (100.0f, 1000.0f, 20000.0f);
            const double off8k = sineLevel (8000.0f, 20.0f, 20000.0f), cut8k = sineLevel (8000.0f, 20.0f, 1000.0f);
            const double a1 = 20 * std::log10 (off100 / cut100), a2 = 20 * std::log10 (off8k / cut8k);
            char msg[120];
            std::snprintf (msg, sizeof msg, "LO CUT 1 kHz attenuates 100 Hz by %.1f dB (> 30)", a1); check (a1 > 30.0, msg);
            std::snprintf (msg, sizeof msg, "HI CUT 1 kHz attenuates 8 kHz by %.1f dB (> 30)", a2);  check (a2 > 30.0, msg);
            const double mid1 = sineLevel (1000.0f, 20.0f, 20000.0f), mid2 = sineLevel (1000.0f, 21.0f, 19900.0f);
            check (std::abs (20 * std::log10 (mid1 / mid2)) < 0.1, "LO/HI CUT at OFF are transparent at 1 kHz");
        }
        {
            Params p; p.blend = 1.0f; p.mode = Hall;
            render (p, 4, guitar, [&] (int pos, Params& q)
                    { const float t = (float) pos / fs; q.loCutHz = 20.0f + 900.0f * (0.5f + 0.5f * std::sin (t * 3.0f));
                      q.hiCutHz = 1200.0f + 18000.0f * (0.5f + 0.5f * std::cos (t * 2.3f)); }, a, b);
            bool finite = true; float pk = 0; for (float v : a) { finite &= std::isfinite (v); pk = std::max (pk, std::abs (v)); }
            check (finite && pk < 1.5f, "LO/HI CUT sweeping during playback: stable");
        }

        // --- delay range for tempo sync: 3.5 s echo arrives on time
        {
            Params p; p.blend = 1.0f; p.balance = 1.0f; p.feedback = 0.0f; p.delayMs = 3500.0f;
            render (p, 5, [&] (int i, float& l, float& r) { l = r = (i < 48) ? 0.8f : 0.0f; }, nullptr, a, b);
            size_t peakAt = 0; float pk = 0;
            for (size_t i = (size_t) fs; i < a.size(); ++i) if (std::abs (a[i]) > pk) { pk = std::abs (a[i]); peakAt = i; }
            const double ms = 1000.0 * (double) peakAt / fs;
            char msg[120]; std::snprintf (msg, sizeof msg, "Delay 3500 ms (sync range) echo at %.1f ms", ms);
            check (std::abs (ms - 3500.0) < 3.0, msg);
        }

        // --- mode switch during a bypass fade: no jump
        {
            Params p; p.blend = 0.5f;
            render (p, 3, [&] (int i, float& l, float& r) { l = r = 0.3f * std::sin (kTwoPi * 220.0f * i / fs); },
                    [&] (int pos, Params& q) { if (pos >= fs) q.bypass = true; if (pos >= fs + 128) q.mode = Plate; }, a, b);
            float jump = 0; for (size_t i = (size_t) fs - 10; i < (size_t) fs + 4000; ++i) jump = std::max (jump, std::abs (a[i] - a[i - 1]));
            check (jump < 0.05f, "Mode change during bypass fade: click-free");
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
