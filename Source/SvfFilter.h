#pragma once
#include <cmath>
#include <algorithm>

namespace wts
{
// Zero-delay-feedback (TPT) state variable filter, Cytomic/Zavalishin topology.
// Double precision state: stays well-behaved at 20 Hz cutoff with high resonance.
class Svf
{
public:
    enum Mode { Lowpass = 0, Highpass = 1, Bandpass = 2 };

    void reset() noexcept { ic1 = ic2 = 0.0; }

    // k = 1/Q (damping). Clamped so the filter can never become undamped/unstable,
    // and cutoff is kept below 0.49 * fs so tan() stays finite.
    void setCoefficients (double cutoffHz, double k, double sampleRate) noexcept
    {
        const double fc = std::min (std::max (cutoffHz, 10.0), 0.49 * sampleRate);
        kk = std::max (k, 0.03);
        const double g = std::tan (3.14159265358979323846 * fc / sampleRate);
        a1 = 1.0 / (1.0 + g * (g + kk));
        a2 = g * a1;
        a3 = g * a2;
    }

    void copyCoefficients (const Svf& o) noexcept { a1 = o.a1; a2 = o.a2; a3 = o.a3; kk = o.kk; }

    // Soft saturation of the band-pass state (the resonant feedback path): identity below 1.5 (the unity band-pass scale), soft knee above, bounded for large ones
    // (at most 3/kk), so a resonating filter distorts gracefully instead of growing until the output clipper hits.
    // Stage 1b, unheard. Revert: kStateSat = false.
    static constexpr bool kStateSat = true;
    static inline double stateSat (double x) noexcept
    {
        constexpr double T = 1.5, B = 3.0;                                   // identity up to T, smooth knee up to a ceiling of B
        const double a = std::abs (x);
        if (a <= T) return x;
        const double y = T + (B - T) * std::tanh ((a - T) / (B - T));
        return x < 0.0 ? -y : y;
    }

    template <Mode M>
    inline float process (float input) noexcept
    {
        const double x = (double) input;
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        if constexpr (kStateSat) ic1 = stateSat (kk * ic1) / kk;      // kk*v1 is the unity-gain band-pass signal: saturate on that scale
        if constexpr (M == Lowpass)       return (float) v2;
        else if constexpr (M == Bandpass) return (float) (kk * v1);                // unity gain at cutoff for every resonance
        else                              return (float) (x - kk * v1 - v2);   // Highpass
    }

    bool isQuiet() const noexcept { return std::abs (ic1) < 1.0e-7 && std::abs (ic2) < 1.0e-7; }

    // Safety net against NaN/inf poisoning from any upstream bug: resets the state.
    void sanitize() noexcept
    {
        if (! (std::abs (ic1) < 1.0e6 && std::abs (ic2) < 1.0e6)) reset();
    }

private:
    friend class VoiceFilterBank;                  // the same filter for two channels at once (VoiceFilter.h)
    double ic1 = 0.0, ic2 = 0.0;
    double a1 = 1.0, a2 = 0.0, a3 = 0.0, kk = 1.4142;
};

// Resonance 0..1 -> damping k: 1.414 (Butterworth, Q 0.71) down to ~0.03 (Q ~ 33).
inline double resonanceToDamping (float res) noexcept
{
    const double r = std::min (std::max ((double) res, 0.0), 1.0);
    return 1.41421356 * std::pow (0.03 / 1.41421356, r);
}
}
