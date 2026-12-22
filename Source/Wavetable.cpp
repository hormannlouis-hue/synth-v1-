#include "Wavetable.h"
#include "Fft.h"
#include <cmath>
#include <algorithm>

namespace wts
{
namespace
{
    // Harmonic amplitude (sine phase) of each classic frame.
    double harmonicAmp (int frame, int h)
    {
        switch (frame)
        {
            case 0:  return h == 1 ? 1.0 : 0.0;                                         // sine
            case 1:  return (h & 1) ? (((h >> 1) & 1) ? -1.0 : 1.0) / ((double) h * h) : 0.0; // triangle
            case 2:  return 1.0 / h;                                                    // saw
            default: return (h & 1) ? 1.0 / h : 0.0;                                    // square
        }
    }
}

WavetableSet::WavetableSet (bool buildClassicNow)
{
    {   // two levels per octave; levels that would repeat the previous harmonic count are skipped
        int n = 0, last = 0;
        for (int l = 0; n < kNumLevels; ++l)
        {
            const int h = std::max (1, (int) std::floor (1024.0 * std::pow (2.0, -l / 2.0)));
            if (h == last) continue;
            maxHarmonics[(size_t) n++] = last = h;
        }
    }
    if (buildClassicNow) buildClassic(); else numFrames = 0;
}

void WavetableSet::buildClassic()
{
    numFrames = kNumFrames;
    data.assign ((size_t) kNumFrames * kNumLevels * kFrameSize, 0.0f);
    dataNF.assign (data.size(), 0.0f);

    // One sine cycle, indexed by (h * n) & mask: exact, no per-sample trig in the inner loop.
    std::vector<double> sine ((size_t) kFrameSize);
    for (int n = 0; n < kFrameSize; ++n)
        sine[(size_t) n] = std::sin (2.0 * 3.14159265358979323846 * n / kFrameSize);

    for (int f = 0; f < kNumFrames; ++f)
    {
        double norm = 1.0;
        for (int l = 0; l < kNumLevels; ++l)
        {
            float* t = data.data() + (size_t) ((f * kNumLevels + l) * kFrameSize);
            std::vector<double> acc ((size_t) kFrameSize, 0.0), accNF ((size_t) kFrameSize, 0.0);
            const int Hl = maxHarmonics[(size_t) l];
            for (int h = 1; h <= Hl; ++h)
            {
                // Lanczos sigma per level (same window as buildFromFrames); without it the classic saw/square carried the full Gibbs ripple (Neon review)
                const double sx = (double) h / (double) (Hl + 1), sg = std::sin (3.14159265358979323846 * sx) / (3.14159265358979323846 * sx);
                const double a = harmonicAmp (f, h) * sg;
                if (a == 0.0) continue;
                for (int n = 0; n < kFrameSize; ++n)
                {
                    const double v = a * sine[(size_t) ((h * n) & kMask)];
                    acc[(size_t) n] += v; if (h > 1) accNF[(size_t) n] += v;
                }
            }
            if (l == 0)   // normalise every frame by the peak of the UNSMOOTHED full-bandwidth frame (keeps the level of the table as before the sigma); same factor for all levels
            {
                std::vector<double> raw ((size_t) kFrameSize, 0.0);
                for (int h = 1; h <= Hl; ++h)
                {
                    const double a = harmonicAmp (f, h);
                    if (a == 0.0) continue;
                    for (int n = 0; n < kFrameSize; ++n) raw[(size_t) n] += a * sine[(size_t) ((h * n) & kMask)];
                }
                double peak = 0.0;
                for (double v : raw) peak = std::max (peak, std::abs (v));
                norm = peak > 0.0 ? 1.0 / peak : 1.0;
            }
            float* tn = dataNF.data() + (size_t) ((f * kNumLevels + l) * kFrameSize);
            for (int n = 0; n < kFrameSize; ++n)
            {
                t[n] = (float) (acc[(size_t) n] * norm);
                tn[n] = (float) (accNF[(size_t) n] * norm);       // same normalisation factor (taken from the full table), as in the report
            }
        }
    }
}
}

namespace wts
{
void WavetableSet::buildFromFrames (const float* frames, int nFrames, bool keepLevels)
{
    nFrames = std::max (2, std::min (nFrames, kMaxFrames));
    const double pi = 3.14159265358979323846;
    data.assign ((size_t) nFrames * kNumLevels * kFrameSize, 0.0f);
    dataNF.assign (data.size(), 0.0f);
    std::vector<std::complex<double>> spec ((size_t) kFrameSize), tmp ((size_t) kFrameSize);
    for (int f = 0; f < nFrames; ++f)
    {
        for (int n = 0; n < kFrameSize; ++n) spec[(size_t) n] = { (double) frames[(size_t) f * kFrameSize + (size_t) n], 0.0 };
        fft (spec, false);
        for (int l = 0; l < kNumLevels; ++l)
        {
            const int H = std::min (maxHarmonics[(size_t) l], kFrameSize / 2 - 1);        // Nyquist bin never used
            for (int nf = 0; nf < 2; ++nf)
            {
                std::fill (tmp.begin(), tmp.end(), std::complex<double> (0.0, 0.0));      // DC and Nyquist bins stay zero
                for (int h = (nf ? 2 : 1); h <= H; ++h)
                {
                    const double x = (double) h / (double) (H + 1);                        // Lanczos sigma
                    const double sg = std::sin (pi * x) / (pi * x);
                    tmp[(size_t) h] = spec[(size_t) h] * sg;
                    tmp[(size_t) (kFrameSize - h)] = std::conj (tmp[(size_t) h]);
                }
                fft (tmp, true);
                float* t = (nf ? dataNF.data() : data.data()) + (size_t) ((f * kNumLevels + l) * kFrameSize);
                for (int n = 0; n < kFrameSize; ++n) t[n] = (float) (tmp[(size_t) n].real() / (double) kFrameSize);
            }
        }
    }
    numFrames = nFrames;

    // one gain per table: unweighted median RMS at the C2 and C3 mip levels (48 kHz) over all frames
    std::vector<double> rs;
    for (double cps : { 65.406 / 48000.0, 130.813 / 48000.0 })
    {
        const int l = levelForIncrement (cps);
        for (int f = 0; f < nFrames; ++f)
        {
            const float* t = table (f, l, false);
            double a = 0; for (int n = 0; n < kFrameSize; ++n) a += (double) t[n] * t[n];
            rs.push_back (std::sqrt (a / kFrameSize));
        }
    }
    std::sort (rs.begin(), rs.end());
    tableMedianRms = 0.5 * (rs[rs.size() / 2 - 1] + rs[rs.size() / 2]);
    double g = tableMedianRms > 1e-9 ? kTableRefRms / tableMedianRms : 1.0;
    g = std::min (2.0, std::max (0.5, g));
    tableGain = keepLevels ? 1.0f : (float) g;
    if (keepLevels) return;
    for (auto& v : data)   v *= tableGain;
    for (auto& v : dataNF) v *= tableGain;
}
}
