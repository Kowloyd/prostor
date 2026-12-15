/*
    PROSTOR - reverb / delay engine
    Pure C++17, no framework dependencies (so it can be unit-tested on its own).

    Eight algorithms in the spirit of a Context-style pedal:
        0 Room  1 Hall  2 Cathedral  3 Gated  4 Reverse  5 Plate  6 Spring  7 Grain
    + parallel stereo delay with reverb/delay balance
    + dynamics (duck / off / expand) on the wet signal
    + two kinds of infinite sustain (Freeze / Sustain)
    + buffered-style bypass with optional trails
*/
#pragma once

#include <vector>
#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include "WetFilters.h"

namespace prostor
{
constexpr float kPi    = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float clamp01 (float x)   { return std::min (1.0f, std::max (0.0f, x)); }
inline float expMap (float lo, float hi, float t) { return lo * std::pow (hi / lo, clamp01 (t)); }

// Soft safety limiter: linear below 1.0, smoothly bends toward 2.0 above it.
inline float safety (float x)
{
    const float a = std::abs (x);
    if (a <= 1.0f) return x;
    const float y = 1.0f + std::tanh (a - 1.0f);
    return x < 0.0f ? -y : y;
}

//==============================================================================
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    void seed (uint32_t v) { s = v ? v : 1u; }
    float next()    { s = s * 1664525u + 1013904223u; return (float) ((s >> 8) & 0xFFFFFF) / 16777215.0f; }
    float bipolar() { return next() * 2.0f - 1.0f; }
};

//==============================================================================
/** Circular delay line. Convention: call tap() BEFORE push(); tap(d) returns the
    sample written d samples ago (d >= 1). */
class DelayLine
{
public:
    void setMaxSize (int n)
    {
        int sz = 16;
        while (sz < n + 8) sz <<= 1;
        buf.assign ((size_t) sz, 0.0f);
        mask = sz - 1;
        w = 0;
    }
    void clear()            { std::fill (buf.begin(), buf.end(), 0.0f); }
    int  size() const       { return mask + 1; }
    void push (float x)     { buf[(size_t) w] = x; w = (w + 1) & mask; }
    float tap (int d) const { return buf[(size_t) ((w - d) & mask)]; }

    /** 4-point Hermite interpolated read; d must be >= 2. */
    float tapFrac (float d) const
    {
        d = std::max (2.0f, std::min (d, (float) (mask - 4)));
        const int   i = (int) d;
        const float f = d - (float) i;
        const float xm1 = tap (i - 1), x0 = tap (i), x1 = tap (i + 1), x2 = tap (i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

private:
    std::vector<float> buf;
    int mask = 0, w = 0;
};

//==============================================================================
struct OnePoleLP
{
    float a = 1.0f, z = 0.0f;
    void setCutoff (float fc, float fs) { fc = std::min (fc, 0.45f * fs); a = 1.0f - std::exp (-kTwoPi * fc / fs); }
    float process (float x) { z += a * (x - z); return z; }
    void reset() { z = 0.0f; }
};

struct OnePoleHP
{
    OnePoleLP lp;
    void setCutoff (float fc, float fs) { lp.setCutoff (fc, fs); }
    float process (float x) { return x - lp.process (x); }
    void reset() { lp.reset(); }
};

/** Schroeder allpass diffuser. */
struct Allpass
{
    DelayLine d;
    int len = 1;
    float g = 0.5f;
    void prepare (int maxLen) { d.setMaxSize (maxLen); }
    void clear() { d.clear(); }
    float process (float x)
    {
        const float del = d.tap (len);
        const float v = x + g * del;
        d.push (v);
        return del - g * v;
    }
};

/** Smoothly interpolated random LFO (pitch-stable "random" modulation). */
struct SmoothRandom
{
    float cur = 0.0f, target = 0.0f, phase = 0.0f, inc = 0.0f;
    Rng rng;
    void setRate (float hz, float fs) { inc = hz / fs; }
    float next()
    {
        phase += inc;
        if (phase >= 1.0f) { phase -= 1.0f; cur = target; target = rng.bipolar(); }
        const float t = 0.5f - 0.5f * std::cos (kPi * phase);
        return cur + (target - cur) * t;
    }
};

//==============================================================================
/** 8-line feedback delay network with Hadamard mixing, per-line damping,
    modulation, gate-able decay and infinite hold. */
class FDN8
{
public:
    static constexpr int N = 8;

    void prepare (float sampleRate, float maxLineMs)
    {
        fs = sampleRate;
        for (int i = 0; i < N; ++i)
        {
            lines[i].setMaxSize ((int) (maxLineMs * 0.001f * fs) + 128);
            rnd[i].rng.seed (0xA341316Cu + 7919u * (uint32_t) i);
            lfoPhase[i] = (float) i / (float) N;
        }
        clear();
    }

    void clear()
    {
        for (int i = 0; i < N; ++i) { lines[i].clear(); lp[i].reset(); hp[i].reset(); }
    }

    void setLengthsMs (const float* ms, float scale)
    {
        for (int i = 0; i < N; ++i)
            len[i] = std::max (64.0f, ms[i] * scale * 0.001f * fs);
    }

    void setDecay (float rt60Long, float rt60Short)
    {
        for (int i = 0; i < N; ++i)
        {
            gLong[i]  = std::pow (10.0f, -3.0f * len[i] / (std::max (0.05f, rt60Long)  * fs));
            gShort[i] = std::pow (10.0f, -3.0f * len[i] / (std::max (0.02f, rt60Short) * fs));
        }
    }

    void setDamping (float hiHz, float loHz)
    {
        for (int i = 0; i < N; ++i) { lp[i].setCutoff (hiHz, fs); hp[i].setCutoff (loHz, fs); }
    }

    /** depth in samples; type 0 = sine chorus, 1 = smooth random */
    void setModulation (float depthSamples, float rateHz, int type)
    {
        modDepth = depthSamples;
        modType  = type;
        lfoInc   = rateHz / fs;
        for (int i = 0; i < N; ++i)
            rnd[i].setRate (rateHz * (0.7f + 0.09f * (float) i), fs);
    }

    /** Infinite-sustain level control: < 1 lets an over-full infinite tail sink slowly. */
    void setHoldTrim (float t) { holdTrim = t; }

    /** decayBlend: 1 = long decay, 0 = short (gate closed).
        hold: 0..1 infinite amount (lossless loop, damping bypassed). */
    void process (float inL, float inR, float& outL, float& outR, float decayBlend, float hold)
    {
        float x[N];

        for (int i = 0; i < N; ++i)
        {
            float m = 0.0f;
            if (modDepth > 0.0f)
            {
                if (modType == 0)
                {
                    lfoPhase[i] += lfoInc * (1.0f + 0.13f * (float) i);
                    if (lfoPhase[i] >= 1.0f) lfoPhase[i] -= 1.0f;
                    m = std::sin (kTwoPi * lfoPhase[i]);
                }
                else
                {
                    m = rnd[i].next();
                }
            }
            x[i] = lines[i].tapFrac (len[i] + modDepth * (1.0f + m));
        }

        outL = 0.5f * (x[0] - x[2] + x[4] - x[6] + 0.5f * (x[1] - x[7]));
        outR = 0.5f * (x[1] - x[3] + x[5] - x[7] + 0.5f * (x[2] - x[6]));

        for (int i = 0; i < N; ++i)
        {
            const float filtered = hp[i].process (lp[i].process (x[i]));
            const float y = filtered + (x[i] - filtered) * hold;
            const float g = gShort[i] + (gLong[i] - gShort[i]) * decayBlend;
            x[i] = y * (g + (1.0f - g) * hold) * (1.0f - hold * (1.0f - holdTrim));
        }

        hadamard (x);

        static constexpr float inSign[N] = { 1, -1, 1, 1, -1, 1, -1, -1 };
        for (int i = 0; i < N; ++i)
        {
            const float in = ((i & 1) == 0 ? inL : inR) * inSign[i] * 0.5f;
            lines[i].push (safety (x[i] + in));
        }
    }

private:
    static void hadamard (float* a)
    {
        for (int h = 1; h < N; h <<= 1)
            for (int i = 0; i < N; i += h * 2)
                for (int j = i; j < i + h; ++j)
                {
                    const float p = a[j], q = a[j + h];
                    a[j] = p + q;
                    a[j + h] = p - q;
                }
        for (int i = 0; i < N; ++i) a[i] *= 0.35355339f;
    }

    float fs = 48000.0f;
    DelayLine lines[N];
    float len[N] {}, gLong[N] {}, gShort[N] {};
    OnePoleLP lp[N];
    OnePoleHP hp[N];
    SmoothRandom rnd[N];
    float lfoPhase[N] {}, lfoInc = 0.0f, modDepth = 0.0f, holdTrim = 1.0f;
    int modType = 0;
};

//==============================================================================
/** Spring tank: dispersive stretched-allpass chain inside a feedback loop. */
class SpringTank
{
public:
    static constexpr int kStages = 18;

    void prepare (float sampleRate, float loopMs)
    {
        fs = sampleRate;
        loop.setMaxSize ((int) (0.08f * fs) + 64);
        loopLen = loopMs * 0.001f * fs;
        K = std::max (1, (int) std::lround (fs / 12000.0f));
        for (auto& st : stages) { st.xh.assign ((size_t) K, 0.0f); st.yh.assign ((size_t) K, 0.0f); st.idx = 0; }
        wobble.setRate (0.9f, fs);
        clear();
    }

    void clear()
    {
        loop.clear(); lp.reset(); hp.reset();
        for (auto& st : stages) { std::fill (st.xh.begin(), st.xh.end(), 0.0f); std::fill (st.yh.begin(), st.yh.end(), 0.0f); st.idx = 0; }
    }

    void setParams (float rt60, float hiHz, float loHz)
    {
        g = std::pow (10.0f, -3.0f * loopLen / (std::max (0.1f, rt60) * fs));
        lp.setCutoff (hiHz, fs);
        hp.setCutoff (loHz, fs);
    }

    void seed (uint32_t s) { wobble.rng.seed (s); }
    void setHoldTrim (float t) { holdTrim = t; }

    float process (float in, float hold)
    {
        float v = loop.tapFrac (loopLen + 3.0f + 2.0f * wobble.next());
        for (auto& st : stages)
        {
            // stretched allpass: y[n] = a*x[n] + x[n-K] - a*y[n-K]
            const float xk = st.xh[(size_t) st.idx], yk = st.yh[(size_t) st.idx];
            const float y = kA * v + xk - kA * yk;
            st.xh[(size_t) st.idx] = v;
            st.yh[(size_t) st.idx] = y;
            st.idx = (st.idx + 1) % K;
            v = y;
        }
        const float filtered = hp.process (lp.process (v));
        const float out = filtered + (v - filtered) * hold;
        const float gg = (g + (1.0f - g) * hold) * (1.0f - hold * (1.0f - holdTrim));
        loop.push (safety (in + out * gg));
        return out;
    }

private:
    struct Stage { std::vector<float> xh, yh; int idx = 0; };
    static constexpr float kA = 0.62f;
    float fs = 48000.0f, loopLen = 1000.0f, g = 0.5f, holdTrim = 1.0f;
    int K = 4;
    DelayLine loop;
    std::array<Stage, kStages> stages;
    OnePoleLP lp;
    OnePoleHP hp;
    SmoothRandom wobble;
};

//==============================================================================
/** Granular cloud reading pitch-shifted, windowed fragments from a buffer. */
class GrainCloud
{
public:
    static constexpr int kMaxGrains = 16;

    void prepare (float sampleRate)
    {
        fs = sampleRate;
        bufL.setMaxSize ((int) (2.5f * fs));
        bufR.setMaxSize ((int) (2.5f * fs));
        rng.seed (0x51ED270Bu);
        clear();
    }

    void clear()
    {
        bufL.clear(); bufR.clear();
        for (auto& g : grains) g.active = false;
        countdown = 0.0f;
        sweep = 0.0f;
    }

    /** mod 0..1 : ghostly resonances -> dense detuned cloud ; rate 0..1 : sweep speed / density */
    void setParams (float mod, float rate)
    {
        m = clamp01 (mod);
        voices    = 2.0f + 10.0f * m;
        detune    = 2.0f + 45.0f * m * m;                // cents
        grainLen  = (0.12f - 0.05f * m) * fs;            // samples
        jitter    = (0.002f + 0.35f * m * m) * fs;       // samples of position scatter
        sweepInc  = expMap (0.02f, 0.8f, rate) / fs;
        octaveChance = std::max (0.0f, (m - 0.7f) * 0.5f);
    }

    void process (float inL, float inR, float& outL, float& outR)
    {
        // read before write (delay convention)
        outL = outR = 0.0f;
        for (auto& g : grains)
        {
            if (! g.active) continue;
            const float w = 0.5f - 0.5f * std::cos (kTwoPi * (float) g.age / (float) g.len);
            const float sL = bufL.tapFrac (g.delay);
            const float sR = bufR.tapFrac (g.delay);
            const float mono = 0.5f * (sL + sR);
            outL += w * (sL * g.width + mono * (1.0f - g.width)) * g.panL;
            outR += w * (sR * g.width + mono * (1.0f - g.width)) * g.panR;
            g.delay += g.inc;
            if (++g.age >= g.len) g.active = false;
        }
        const float norm = 2.0f / std::max (1.0f, voices);
        outL *= norm;
        outR *= norm;

        bufL.push (inL);
        bufR.push (inR);

        sweep += sweepInc;
        if (sweep >= 1.0f) sweep -= 1.0f;

        countdown -= 1.0f;
        if (countdown <= 0.0f)
        {
            spawn();
            countdown += grainLen / voices * (0.75f + 0.5f * rng.next());
        }
    }

private:
    void spawn()
    {
        for (auto& g : grains)
        {
            if (g.active) continue;

            float cents = rng.bipolar() * detune;
            if (rng.next() < octaveChance) cents += 1200.0f;
            const float ratio = std::pow (2.0f, cents / 1200.0f);

            g.len = std::max (64, (int) (grainLen * (0.8f + 0.4f * rng.next())));
            g.inc = 1.0f - ratio;   // delay change per sample
            const float base = (0.012f + 0.045f * (0.5f + 0.5f * std::sin (kTwoPi * sweep))) * fs;
            float d = base + jitter * rng.next();
            const float need = (ratio > 1.0f ? (ratio - 1.0f) * (float) g.len : 0.0f) + 8.0f;
            g.delay = std::min (std::max (d, need), (float) bufL.size() - (float) g.len * 2.0f - 16.0f);
            const float pan = 0.5f + 0.45f * rng.bipolar() * (0.3f + 0.7f * m);
            g.panL = std::sqrt (1.0f - pan) * 1.4142f;
            g.panR = std::sqrt (pan) * 1.4142f;
            g.width = 0.4f + 0.6f * rng.next();
            g.age = 0;
            g.active = true;
            return;
        }
    }

    struct Grain { bool active = false; float delay = 0, inc = 0, panL = 1, panR = 1, width = 1; int len = 1, age = 0; };

    float fs = 48000.0f, m = 0.0f, voices = 2.0f, detune = 2.0f, grainLen = 4000.0f, jitter = 100.0f;
    float sweep = 0.0f, sweepInc = 0.0f, countdown = 0.0f, octaveChance = 0.0f;
    DelayLine bufL, bufR;
    std::array<Grain, kMaxGrains> grains;
    Rng rng;
};

//==============================================================================
/** Reverse swell: chops the (reverberated) signal into segments and plays each
    one backwards with a rising, brightening envelope. */
class ReverseSwell
{
public:
    void prepare (float sampleRate, float maxSegSeconds)
    {
        fs = sampleRate;
        bufL.setMaxSize ((int) (2.0f * maxSegSeconds * fs) + 64);
        bufR.setMaxSize ((int) (2.0f * maxSegSeconds * fs) + 64);
        clear();
    }
    void clear() { bufL.clear(); bufR.clear(); k = 0; seg = pendingSeg; lpL.reset(); lpR.reset(); }
    void setSegmentSeconds (float s) { pendingSeg = std::max (256, (int) (s * fs)); }

    void process (float inL, float inR, float& outL, float& outR)
    {
        bufL.push (inL);
        bufR.push (inR);

        if (k >= seg) { k = 0; seg = pendingSeg; }

        const float t    = (float) k / (float) seg;
        const float fade = std::min (1.0f, (float) (seg - k) / (0.006f * fs));
        const float env  = t * t * fade;
        const int   d    = 2 * k + 1;

        const float a = 1.0f - std::exp (-kTwoPi * (700.0f + 13000.0f * t * t) / fs);
        lpL.a = lpR.a = a;
        outL = lpL.process (bufL.tap (d)) * env * 1.6f;
        outR = lpR.process (bufR.tap (d)) * env * 1.6f;
        ++k;
    }

private:
    float fs = 48000.0f;
    DelayLine bufL, bufR;
    OnePoleLP lpL, lpR;
    int k = 0, seg = 24000, pendingSeg = 24000;
};

//==============================================================================
class StereoDelay
{
public:
    static constexpr float kMaxDelaySeconds = 4.1f;

    void prepare (float sampleRate)
    {
        fs = sampleRate;
        l.setMaxSize ((int) (kMaxDelaySeconds * 1.02f * fs) + 64);   // room for synced 1/1 at 60 BPM
        r.setMaxSize ((int) (kMaxDelaySeconds * 1.02f * fs) + 64);
        for (auto* f : { &lpL, &lpR }) f->setCutoff (6500.0f, fs);
        for (auto* f : { &hpL, &hpR }) f->setCutoff (70.0f, fs);
        smoothCoef = 1.0f - std::exp (-1.0f / (0.12f * fs));
        clear();
    }
    void clear() { l.clear(); r.clear(); lpL.reset(); lpR.reset(); hpL.reset(); hpR.reset(); }
    void setHoldTrim (float t) { holdTrim = t; }
    void setTime (float ms, bool snap)
    {
        target = std::min (std::max (4.0f, ms * 0.001f * fs), (kMaxDelaySeconds - 0.02f) * fs);
        if (snap) cur = target;
    }

    void process (float inL, float inR, float& outL, float& outR, float fb, float hold)
    {
        cur += (target - cur) * smoothCoef;
        const float dl = l.tapFrac (cur);
        const float dr = r.tapFrac (cur * 1.0137f);   // slight stereo offset
        outL = dl; outR = dr;
        const float f = (fb + (1.0f - fb) * hold) * (1.0f - hold * (1.0f - holdTrim));
        float fL = hpL.process (lpL.process (dl));
        float fR = hpR.process (lpR.process (dr));
        fL += (dl - fL) * hold;
        fR += (dr - fR) * hold;
        l.push (safety (inL + fL * f));
        r.push (safety (inR + fR * f));
    }

private:
    float fs = 48000.0f, target = 1000.0f, cur = 1000.0f, smoothCoef = 0.001f, holdTrim = 1.0f;
    DelayLine l, r;
    OnePoleLP lpL, lpR;
    OnePoleHP hpL, hpR;
};

//==============================================================================
struct Smoother
{
    float v = 0.0f, t = 0.0f, c = 0.01f;
    void setTime (float seconds, float fs) { c = 1.0f - std::exp (-1.0f / (std::max (0.0005f, seconds) * fs)); }
    void snap (float x) { v = t = x; }
    float next() { v += (t - v) * c; return v; }
};

//==============================================================================
enum Mode { Room = 0, Hall, Cathedral, Gated, Reverse, Plate, Spring, Grain, NumModes };
enum DynMode { Duck = 0, DynOff = 1, Expand = 2 };
enum InfType { Freeze = 0, Sustain = 1 };

struct Params
{
    int   mode       = Hall;
    float blend      = 0.35f;   // 0..1
    float preMs      = 20.0f;   // 0..500
    float decay      = 0.5f;    // 0..1
    float hi         = 0.6f;    // 0..1 (more = brighter)
    float lo         = 0.7f;    // 0..1 (more = fuller lows)
    float mod        = 0.3f;    // 0..1
    float rate       = 0.4f;    // 0..1
    float delayMs    = 380.0f;  // 10..2000
    float feedback   = 0.35f;   // 0..1
    float balance    = 0.0f;    // 0 = reverb, 1 = delay
    int   dynMode    = DynOff;
    float threshDb   = -24.0f;
    float recoveryMs = 300.0f;
    int   infType    = Freeze;
    bool  infinite   = false;
    bool  bypass     = false;
    bool  trails     = true;
    float loCutHz    = 20.0f;     // 20 = off   (wet signal high-pass)
    float hiCutHz    = 20000.0f;  // 20000 = off (wet signal low-pass)
    bool  stereo     = true;      // false = mono: (L+R)/2 in, identical L/R out
};

constexpr float kMaxDelayMs = 4000.0f;

//==============================================================================
class Engine
{
public:
    static const char* modeName (int m)
    {
        static const char* n[] = { "ROOM", "HALL", "CATHEDRAL", "GATED", "REVERSE", "PLATE", "SPRING", "GRAIN" };
        return (m >= 0 && m < NumModes) ? n[m] : "";
    }

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;

        fdn.prepare (fs, 260.0f);
        for (int i = 0; i < 2; ++i)
        {
            springL[i].prepare (fs, i == 0 ? 33.1f : 41.3f);
            springR[i].prepare (fs, i == 0 ? 36.7f : 45.9f);
            springL[i].seed (11u + (uint32_t) i);
            springR[i].seed (101u + (uint32_t) i);
        }
        grain.prepare (fs);
        reverse.prepare (fs, 2.05f);
        delay.prepare (fs);

        preL.setMaxSize ((int) (0.70f * fs));
        preR.setMaxSize ((int) (0.70f * fs));
        for (int c = 0; c < 2; ++c)
            for (auto& ap : diff[c]) ap.prepare ((int) (0.012f * fs) + 8);

        wetHpL.setCutoff (22.0f, fs); wetHpR.setCutoff (22.0f, fs);
        wetFilters.prepare (fs);
        monoSm.setTime (0.03f, fs);
        springInLp.setCutoff (5200.0f, fs); springInHp.setCutoff (110.0f, fs);

        dryGain.setTime (0.02f, fs);  wetGain.setTime (0.02f, fs);
        revGain.setTime (0.03f, fs);  dlyGain.setTime (0.03f, fs);
        bypassSm.setTime (0.012f, fs); holdSm.setTime (0.06f, fs);
        inputMute.setTime (0.03f, fs); gateSm.setTime (0.001f, fs);
        dynGain.setTime (0.005f, fs);  modeFade.setTime (0.008f, fs);
        preSm.setTime (0.08f, fs);

        modeFade.snap (1.0f);
        dynGain.snap (1.0f);
        monoSm.snap (params.stereo ? 0.0f : 1.0f);
        applyMode (params.mode, true);
        updateBlockParams (true);
        reset();
    }

    void reset()
    {
        fdn.clear();
        for (int i = 0; i < 2; ++i) { springL[i].clear(); springR[i].clear(); }
        grain.clear(); reverse.clear(); delay.clear();
        preL.clear(); preR.clear();
        for (int c = 0; c < 2; ++c) for (auto& ap : diff[c]) ap.clear();
        wetHpL.reset(); wetHpR.reset(); springInLp.reset(); springInHp.reset();
        wetFilters.setCutoffs (params.loCutHz, params.hiCutHz);
        wetFilters.reset();
        env = 0.0f; gateEnv = 0.0f; gateHold = 0; trem = 0.0f;
        wetEnv = 0.0f; limGain = 1.0f;
        grainFbL = grainFbR = 0.0f;
    }

    void setParams (const Params& p) { params = p; }

    /** Process a stereo block in place. */
    void process (float* L, float* R, int n)
    {
        updateBlockParams (false);

        for (int s = 0; s < n; ++s)
        {
            // ---- mode switching with a short wet crossfade ----
            if (pendingMode >= 0)
            {
                modeFade.t = 0.0f;
                if (modeFade.v < 0.001f)
                {
                    applyMode (pendingMode, false);
                    pendingMode = -1;
                    clearWetState();
                    updateBlockParams (true, false);   // new algorithm starts settled; mix/bypass fades continue
                    modeFade.t = 1.0f;
                }
            }

            const float byp = bypassSm.next();
            // MONO: (L+R)/2 feeds everything (cross-faded; never while bypassed,
            // so bypass always returns the untouched input)
            const float mono = monoSm.next() * (1.0f - byp);
            const float midIn = 0.5f * (L[s] + R[s]);
            const float inL = L[s] + mono * (midIn - L[s]);
            const float inR = R[s] + mono * (midIn - R[s]);
            const float hold = holdSm.next();
            const float mute = inputMute.next();
            const float fxInL = inL * (1.0f - byp) * mute;
            const float fxInR = inR * (1.0f - byp) * mute;

            // ---- pre-delay & early reflections ----
            const float pre = preSm.next();
            const float revPreSamples = std::max (2.0f, pre + extraPre);
            const float pL = preL.tapFrac (revPreSamples);
            const float pR = preR.tapFrac (revPreSamples);

            float erL = 0.0f, erR = 0.0f;
            for (int t = 0; t < numEr; ++t)
            {
                const float d = std::max (2.0f, pre + erTap[t].samples);
                erL += preL.tapFrac (d) * erTap[t].gl;
                erR += preR.tapFrac (d) * erTap[t].gr;
            }
            preL.push (fxInL);
            preR.push (fxInR);

            // ---- input diffusion ----
            float dL = pL, dR = pR;
            for (int i = 0; i < numDiff; ++i) { dL = diff[0][i].process (dL); dR = diff[1][i].process (dR); }

            // ---- reverb core ----
            float rL = 0.0f, rR = 0.0f;
            switch (mode)
            {
                case Room: case Hall: case Cathedral: case Plate:
                {
                    fdn.process (dL, dR, rL, rR, 1.0f, hold);
                    rL += erL * erLevel; rR += erR * erLevel;
                    break;
                }
                case Gated:
                {
                    const float lvl = std::max (std::abs (inL), std::abs (inR)) * (1.0f - byp);
                    gateEnv = std::max (lvl, gateEnv * gateRel);
                    if (gateEnv > gateOpenLevel) gateHold = gateHoldSamples;
                    else if (gateHold > 0) --gateHold;
                    const bool open = gateHold > 0 || hold > 0.5f;
                    gateSm.t = open ? 1.0f : 0.0f;
                    gateSm.c = open ? gateAtt : gateRelC;
                    const float gate = gateSm.next();
                    fdn.process (dL, dR, rL, rR, gate, hold);
                    rL = (rL + erL * erLevel) * gate;
                    rR = (rR + erR * erLevel) * gate;
                    break;
                }
                case Reverse:
                {
                    float fL, fR;
                    fdn.process (dL, dR, fL, fR, 1.0f, hold);
                    reverse.process (fL, fR, rL, rR);
                    rL += fL * washAmount; rR += fR * washAmount;
                    break;
                }
                case Spring:
                {
                    const float sIn = springInHp.process (springInLp.process (0.5f * (pL + pR)));
                    const float a = springL[0].process (sIn, hold) + springL[1].process (sIn, hold);
                    const float b = springR[0].process (sIn, hold) + springR[1].process (sIn, hold);
                    rL = 0.5f * (a * 0.8f + b * 0.2f);
                    rR = 0.5f * (b * 0.8f + a * 0.2f);
                    trem += tremInc; if (trem >= 1.0f) trem -= 1.0f;
                    const float tg = 1.0f - tremDepth * (0.5f - 0.5f * std::cos (kTwoPi * trem));
                    rL *= tg; rR *= tg;
                    break;
                }
                case Grain:
                {
                    const float fb = 0.38f * (1.0f - hold);
                    float fL, fR;
                    fdn.process (dL + grainFbL * fb, dR + grainFbR * fb, fL, fR, 1.0f, hold);
                    float gL, gR;
                    grain.process (fL + dL * 0.5f, fR + dR * 0.5f, gL, gR);
                    grainFbL = gL; grainFbR = gR;
                    rL = fL * 0.55f + gL * 0.85f;
                    rR = fR * 0.55f + gR * 0.85f;
                    break;
                }
                default: break;
            }
            rL *= modeWet; rR *= modeWet;

            // ---- delay ----
            float yL, yR;
            delay.process (fxInL, fxInR, yL, yR, feedback, hold);

            // ---- mix reverb / delay, dynamics ----
            float wL = rL * revGain.next() + yL * dlyGain.next();
            float wR = rR * revGain.v      + yR * dlyGain.v;
            wL = wetHpL.process (wL);
            wR = wetHpR.process (wR);
            wetFilters.process (wL, wR);   // LO CUT / HI CUT

            // MONO: wet collapsed to the centre; 1/sqrt2 keeps the loudness of the
            // (decorrelated) reverb tail equal to stereo
            const float wMid = (wL + wR) * monoWetGain;
            wL += mono * (wMid - wL);
            wR += mono * (wMid - wR);

            const float lvl = std::max (std::abs (inL), std::abs (inR));
            env += (lvl > env ? envAtt : envRel) * (lvl - env);
            float dynTargetDb = 0.0f;
            if (dynMode == Duck)
                dynTargetDb = -std::min (36.0f, std::max (0.0f, (gainToDb (env) - threshDb) * 0.9f));
            else if (dynMode == Expand)
                dynTargetDb = -std::min (48.0f, std::max (0.0f, (threshDb - gainToDb (env)) * 1.2f));
            dynGain.t = dbToGain (dynTargetDb);
            const float dg = dynGain.next() * modeFade.next();

            const float trailMul = trails ? 1.0f : (1.0f - byp);
            const float wg = wetGain.next() * dg * trailMul;

            // output safety: wet level follower (drives the infinite-sustain level control)
            // and a stereo-linked peak limiter at -1 dBFS on the wet signal as heard
            const float wPeak = std::max (std::abs (wL), std::abs (wR));
            wetEnv = std::max (wPeak, wetEnv * wetEnvRel);
            const float heard = wPeak * wg;
            const float limTarget = heard > kWetCeiling ? kWetCeiling / heard : 1.0f;
            limGain = limTarget < limGain ? limTarget : limGain + (limTarget - limGain) * limRel;
            wL *= limGain; wR *= limGain;
            const float dry = dryGain.next();
            const float dryMul = dry + (1.0f - dry) * byp;

            L[s] = inL * dryMul + wL * wg;
            R[s] = inR * dryMul + wR * wg;
        }
    }

    int currentMode() const { return mode; }

private:
    struct ErTap { float samples, gl, gr; };

    void applyMode (int m, bool first)
    {
        mode = std::max (0, std::min ((int) NumModes - 1, m));
        appliedModeParam = m;
        (void) first;

        static const float base[8] = { 31.1f, 37.3f, 41.9f, 47.3f, 53.7f, 59.3f, 67.1f, 73.9f };

        struct Cfg { float scale, extraPreMs, diffG, erLevel; int nDiff; float diffMs[6]; };
        static const Cfg cfg[NumModes] = {
            /* Room      */ { 0.45f, 0.0f,  0.70f, 0.55f, 4, { 4.7f, 3.6f, 2.9f, 1.9f, 0, 0 } },
            /* Hall      */ { 1.15f, 18.0f, 0.62f, 0.28f, 4, { 6.1f, 4.8f, 3.7f, 2.3f, 0, 0 } },
            /* Cathedral */ { 1.95f, 32.0f, 0.66f, 0.22f, 4, { 9.3f, 7.1f, 5.3f, 3.1f, 0, 0 } },
            /* Gated     */ { 0.50f, 0.0f,  0.72f, 0.45f, 5, { 4.3f, 3.4f, 2.6f, 1.7f, 1.1f, 0 } },
            /* Reverse   */ { 0.70f, 0.0f,  0.70f, 0.0f,  4, { 5.1f, 3.9f, 2.8f, 1.8f, 0, 0 } },
            /* Plate     */ { 0.60f, 0.0f,  0.75f, 0.0f,  6, { 4.1f, 3.3f, 2.7f, 1.7f, 1.2f, 0.8f } },
            /* Spring    */ { 0.50f, 0.0f,  0.50f, 0.0f,  0, { 0, 0, 0, 0, 0, 0 } },
            /* Grain     */ { 1.30f, 0.0f,  0.62f, 0.0f,  4, { 6.7f, 5.1f, 3.3f, 2.1f, 0, 0 } },
        };

        static const ErTap erRoom[] = { {3.1f,.8f,.5f},{5.3f,.5f,.75f},{7.9f,.6f,.4f},{11.2f,.4f,.55f},{13.7f,.45f,.3f},{17.3f,.3f,.4f},{21.1f,.3f,.25f},{26.3f,.2f,.25f} };
        static const ErTap erHall[] = { {7.3f,.6f,.4f},{12.1f,.4f,.6f},{19.7f,.45f,.35f},{27.3f,.3f,.4f},{36.1f,.3f,.25f},{44.9f,.2f,.25f} };
        static const ErTap erCath[] = { {11.f,.5f,.35f},{23.f,.35f,.5f},{37.f,.35f,.3f},{53.f,.25f,.3f},{71.f,.2f,.18f},{89.f,.15f,.17f} };
        static const ErTap erGate[] = { {2.f,.6f,.4f},{4.3f,.5f,.6f},{6.9f,.55f,.4f},{9.1f,.4f,.55f},{12.6f,.5f,.4f},{15.2f,.35f,.45f},{19.3f,.4f,.3f},{23.9f,.3f,.35f} };

        const Cfg& c = cfg[mode];
        fdn.setLengthsMs (base, c.scale);
        extraPre = c.extraPreMs * 0.001f * fs;
        erLevel = c.erLevel;
        numDiff = c.nDiff;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < c.nDiff; ++i)
            {
                diff[ch][i].len = std::max (1, (int) (c.diffMs[i] * (ch == 0 ? 1.0f : 1.083f) * 0.001f * fs));
                diff[ch][i].g = c.diffG;
            }

        const ErTap* er = nullptr; numEr = 0;
        switch (mode)
        {
            case Room:      er = erRoom; numEr = 8; break;
            case Hall:      er = erHall; numEr = 6; break;
            case Cathedral: er = erCath; numEr = 6; break;
            case Gated:     er = erGate; numEr = 8; break;
            default: break;
        }
        for (int i = 0; i < numEr; ++i)
            erTap[i] = { er[i].samples * 0.001f * fs, er[i].gl * 0.5f, er[i].gr * 0.5f };

        // loudness calibration per algorithm (measured with pink-ish noise bursts)
        static const float wetCal[NumModes] = { 1.10f, 1.11f, 0.87f, 0.83f, 1.90f, 0.94f, 1.51f, 1.19f };
        modeWet = wetCal[mode];

        // MONO collapse gain per algorithm: 1/sqrt2 for decorrelated tails, trimmed by
        // measurement so MONO and STEREO are equally loud (+-0.3 dB, mono guitar)
        static const float monoCal[NumModes] = { 0.9797f, 0.8613f, 0.8714f, 0.8120f, 0.9547f, 0.8303f, 0.7585f, 0.9981f };
        monoWetGain = 0.70710678f * monoCal[mode];
    }

    void clearWetState()
    {
        fdn.clear();
        for (int i = 0; i < 2; ++i) { springL[i].clear(); springR[i].clear(); }
        grain.clear(); reverse.clear();
        for (int c = 0; c < 2; ++c) for (auto& ap : diff[c]) ap.clear();
        grainFbL = grainFbR = 0.0f;
        gateHold = 0; gateEnv = 0.0f; gateSm.snap (0.0f);
    }

    void updateBlockParams (bool snap, bool snapMix = true)
    {
        const Params& p = params;

        if (p.mode != appliedModeParam && p.mode != pendingMode)
            pendingMode = p.mode;

        // smoothed block-rate knobs
        const float k = snap ? 1.0f : 0.25f;
        decayS += (p.decay - decayS) * k;
        hiS    += (p.hi - hiS) * k;
        loS    += (p.lo - loS) * k;
        modS   += (p.mod - modS) * k;
        rateS  += (p.rate - rateS) * k;

        const float sr = fs / 48000.0f;
        const float hiHz = expMap (mode == Plate ? 2500.0f : 1200.0f, mode == Plate ? 18000.0f : 15000.0f, hiS);
        const float loHz = expMap (450.0f, 18.0f, loS);
        const float rateHz = expMap (0.05f, 5.0f, rateS);

        washAmount = 0.0f; tremDepth = 0.0f;

        switch (mode)
        {
            case Room:      fdn.setDecay (expMap (0.2f, 3.5f, decayS), 0.1f);  fdn.setModulation (6.0f * sr * modS, rateHz, 0); break;
            case Hall:      fdn.setDecay (expMap (0.6f, 10.0f, decayS), 0.1f); fdn.setModulation (14.0f * sr * modS, rateHz, 1); break;
            case Cathedral: fdn.setDecay (expMap (1.5f, 25.0f, decayS), 0.1f); fdn.setModulation (28.0f * sr * modS, rateHz, 0); break;
            case Plate:     fdn.setDecay (expMap (0.3f, 7.0f, decayS), 0.1f);  fdn.setModulation (9.0f * sr * modS, rateHz, 1); break;
            case Gated:
                fdn.setDecay (4.0f, 0.06f);
                fdn.setModulation (8.0f * sr * modS, rateHz, 1);
                gateHoldSamples = (int) (expMap (0.06f, 0.9f, decayS) * fs);
                break;
            case Reverse:
            {
                const float segS = expMap (0.15f, 2.0f, decayS);
                reverse.setSegmentSeconds (segS);
                fdn.setDecay (std::max (0.4f, 1.3f * segS), 0.1f);
                fdn.setModulation (5.0f * sr, rateHz, 1);
                washAmount = 0.7f * modS;
                break;
            }
            case Spring:
            {
                const float rt = expMap (0.5f, 6.0f, decayS);
                const float sh = expMap (1500.0f, 7000.0f, hiS);
                const float sl = expMap (500.0f, 40.0f, loS);
                for (int i = 0; i < 2; ++i) { springL[i].setParams (rt, sh, sl); springR[i].setParams (rt, sh, sl); }
                tremDepth = modS;
                tremInc = expMap (0.5f, 12.0f, rateS) / fs;
                break;
            }
            case Grain:
                fdn.setDecay (expMap (1.0f, 25.0f, decayS), 0.1f);
                fdn.setModulation (6.0f * sr, 0.3f, 1);
                grain.setParams (modS, rateS);
                break;
            default: break;
        }
        if (mode != Spring) fdn.setDamping (hiHz, loHz);

        // pre-delay, delay, mixing
        preSm.t = std::min (500.0f, std::max (0.0f, p.preMs)) * 0.001f * fs;
        delay.setTime (std::min (kMaxDelayMs, std::max (10.0f, p.delayMs)), snap && snapMix);
        feedback = std::min (0.98f, std::max (0.0f, p.feedback));

        const float b = clamp01 (p.blend);
        dryGain.t = std::cos (b * kPi * 0.5f);
        wetGain.t = std::sin (b * kPi * 0.5f);
        const float bal = clamp01 (p.balance);
        revGain.t = std::min (1.0f, 2.0f * (1.0f - bal));
        dlyGain.t = std::min (1.0f, 2.0f * bal) * 0.8f;

        // infinite sustain keeps layering new notes on a lossless loop: when the tail gets
        // too full, let it sink gently (about -1 dB per second) instead of saturating
        const float trim = wetEnv > 0.5f ? 0.9985f : 1.0f;
        fdn.setHoldTrim (trim);
        delay.setHoldTrim (trim);
        for (int i = 0; i < 2; ++i) { springL[i].setHoldTrim (trim); springR[i].setHoldTrim (trim); }

        bypassSm.t = p.bypass ? 1.0f : 0.0f;
        monoSm.t = p.stereo ? 0.0f : 1.0f;
        wetFilters.setCutoffs (p.loCutHz, p.hiCutHz);
        trails = p.trails;
        holdSm.t = p.infinite ? 1.0f : 0.0f;
        inputMute.t = (p.infinite && p.infType == Freeze) ? 0.0f : 1.0f;

        dynMode = p.dynMode;
        threshDb = p.threshDb;
        envAtt = 1.0f - std::exp (-1.0f / (0.004f * fs));
        envRel = 1.0f - std::exp (-1.0f / (std::max (0.02f, p.recoveryMs * 0.001f) * fs));

        wetEnvRel = std::exp (-1.0f / (0.3f * fs));
        limRel    = 1.0f - std::exp (-1.0f / (0.12f * fs));

        gateOpenLevel = dbToGain (-48.0f);
        gateRel  = std::exp (-1.0f / (0.03f * fs));
        gateAtt  = 1.0f - std::exp (-1.0f / (0.001f * fs));
        gateRelC = 1.0f - std::exp (-1.0f / (0.018f * fs));

        if (snap && snapMix)
        {
            dryGain.snap (dryGain.t); wetGain.snap (wetGain.t);
            revGain.snap (revGain.t); dlyGain.snap (dlyGain.t);
            bypassSm.snap (bypassSm.t); holdSm.snap (holdSm.t);
            inputMute.snap (inputMute.t); preSm.snap (preSm.t);
            monoSm.snap (monoSm.t);
        }
    }

    float fs = 48000.0f;
    Params params;
    int mode = Hall, appliedModeParam = Hall, pendingMode = -1;

    FDN8 fdn;
    SpringTank springL[2], springR[2];
    GrainCloud grain;
    ReverseSwell reverse;
    StereoDelay delay;

    DelayLine preL, preR;
    Allpass diff[2][6];
    int numDiff = 0;
    ErTap erTap[8] {};
    int numEr = 0;
    float erLevel = 0.0f, extraPre = 0.0f, modeWet = 1.0f, monoWetGain = 0.70710678f;

    OnePoleHP wetHpL, wetHpR, springInHp;
    WetFilters wetFilters;
    OnePoleLP springInLp;

    Smoother dryGain, wetGain, revGain, dlyGain, bypassSm, holdSm, inputMute, gateSm, dynGain, modeFade, preSm, monoSm;

    float decayS = 0.5f, hiS = 0.6f, loS = 0.7f, modS = 0.3f, rateS = 0.4f;
    float feedback = 0.3f, washAmount = 0.0f, tremDepth = 0.0f, tremInc = 0.0f, trem = 0.0f;
    float env = 0.0f, envAtt = 0.01f, envRel = 0.001f, threshDb = -24.0f;
    int dynMode = DynOff;
    bool trails = true;
    float gateEnv = 0.0f, gateOpenLevel = 0.004f, gateRel = 0.999f, gateAtt = 0.1f, gateRelC = 0.01f;
    int gateHold = 0, gateHoldSamples = 10000;
    float grainFbL = 0.0f, grainFbR = 0.0f;
    static constexpr float kWetCeiling = 0.891f;   // -1 dBFS
    float wetEnv = 0.0f, wetEnvRel = 0.9999f, limGain = 1.0f, limRel = 0.0002f;
};

} // namespace prostor
