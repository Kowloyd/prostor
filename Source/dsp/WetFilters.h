/*
    PROSTOR? - LO CUT / HI CUT for the wet signal (reverb + delay)
    ---------------------------------------------------------------
    Same design as in CHESTITKA!: two 12 dB/oct Butterworth filters built as
    topology-preserving-transform state-variable filters.
        LO CUT = high-pass, 20 Hz (off) .. 1 kHz
        HI CUT = low-pass, 1 kHz .. 20 kHz (off)
    The TPT structure stays stable and click-free while the cutoff moves; the
    cutoffs glide per sample in the log domain (~20 ms) and the coefficients are
    refreshed every 8 samples. Pure C++, no JUCE.
*/
#pragma once

#include <algorithm>
#include <cmath>

namespace prostor
{

class WetFilters
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        smoothCoeff = 1.0 - std::exp (-1.0 / (0.02 * sr));
        reset();
    }

    void reset()
    {
        for (auto& s : state) s = {};
        loCur = std::log (loTarget);
        hiCur = std::log (hiTarget);
        counter = 0;
        updateCoefficients();
    }

    void setCutoffs (double loCutHz, double hiCutHz) noexcept
    {
        loTarget = std::clamp (loCutHz, 10.0, 2000.0);
        hiTarget = std::clamp (hiCutHz, 500.0, 22000.0);
    }

    /** One stereo sample, in place. */
    inline void process (float& left, float& right) noexcept
    {
        loCur += (std::log (loTarget) - loCur) * smoothCoeff;
        hiCur += (std::log (hiTarget) - hiCur) * smoothCoeff;
        if ((counter++ & 7) == 0)
            updateCoefficients();

        left  = (float) processSample (0, left);
        right = (float) processSample (1, right);
    }

private:
    struct Coeffs { double g = 0, k = 1.41421356, a1 = 0, a2 = 0, a3 = 0; };
    struct Svf    { double ic1 = 0, ic2 = 0; };
    struct ChannelState { Svf hp, lp; };

    static Coeffs makeCoeffs (double fc, double sr) noexcept
    {
        Coeffs c;
        fc = std::clamp (fc, 5.0, sr * 0.49);
        c.g  = std::tan (3.14159265358979323846 * fc / sr);
        c.k  = 1.41421356237;                       // Q = 0.7071 (Butterworth)
        c.a1 = 1.0 / (1.0 + c.g * (c.g + c.k));
        c.a2 = c.g * c.a1;
        c.a3 = c.g * c.a2;
        return c;
    }

    void updateCoefficients() noexcept
    {
        hpC = makeCoeffs (std::exp (loCur), sr);
        lpC = makeCoeffs (std::exp (hiCur), sr);
    }

    static inline void tick (const Coeffs& c, Svf& s, double x, double& low, double& band) noexcept
    {
        const double v3 = x - s.ic2;
        const double v1 = c.a1 * s.ic1 + c.a2 * v3;
        const double v2 = s.ic2 + c.a2 * s.ic1 + c.a3 * v3;
        s.ic1 = 2.0 * v1 - s.ic1;
        s.ic2 = 2.0 * v2 - s.ic2;
        low = v2;
        band = v1;
    }

    inline double processSample (int ch, double x) noexcept
    {
        auto& st = state[ch];
        double low, band;
        tick (hpC, st.hp, x, low, band);
        const double high = x - hpC.k * band - low;   // LO CUT
        tick (lpC, st.lp, high, low, band);
        return low;                                    // HI CUT
    }

    double sr = 48000.0, smoothCoeff = 0.001;
    double loTarget = 20.0, hiTarget = 20000.0, loCur = 0, hiCur = 0;
    unsigned counter = 0;
    Coeffs hpC, lpC;
    ChannelState state[2];
};

} // namespace prostor
