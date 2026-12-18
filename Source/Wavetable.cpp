#include "Wavetable.h"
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

WavetableSet::WavetableSet()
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
            for (int h = 1; h <= maxHarmonics[(size_t) l]; ++h)
            {
                const double a = harmonicAmp (f, h);
                if (a == 0.0) continue;
                for (int n = 0; n < kFrameSize; ++n)
                {
                    const double v = a * sine[(size_t) ((h * n) & kMask)];
                    acc[(size_t) n] += v; if (h > 1) accNF[(size_t) n] += v;
                }
            }
            if (l == 0)   // normalise every frame by its full-bandwidth peak; same factor for all levels
            {
                double peak = 0.0;
                for (double v : acc) peak = std::max (peak, std::abs (v));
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
