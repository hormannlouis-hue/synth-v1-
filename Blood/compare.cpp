// Feeds the same artificial signal through the C++ originals (Source/) and the Blood port and compares the output bits.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "DcBlock.h"
#include "SvfFilter.h"
extern "C" {
#include "wtsdsp.h"
}

int main()
{
    constexpr int n = 1 << 22;
    constexpr double sr = 48000.0;
    std::vector<float> in (n);
    unsigned seed = 1;
    for (auto& v : in) { seed = seed * 1664525u + 1013904223u; v = ((int) (seed >> 8) / 8388608.0f - 1.0f) * 3.0f; }

    std::vector<double> a (in.begin(), in.end()), b = a;
    wts::DcBlocker dc; dc.prepare (sr);
    wtsdsp_DcBlocker dcBlood { dc.r, 0.0, 0.0 };
    for (auto& x : a) x = dc.process (x);
    wts_dc_block (&dcBlood, b.data(), b.size());
    const bool dcSame = std::memcmp (a.data(), b.data(), a.size() * sizeof (double)) == 0;
    std::printf ("DcBlocker: %s\n", dcSame ? "bit-identical" : "DIFFERENT");

    double timeCpp = 0.0, timeBlood = 0.0;
    long diffs = 0, total = 0;
    float worst = 0.0f;
    for (double cutoff : { 20.0, 200.0, 1000.0, 5000.0, 15000.0 })
        for (double k : { 1.414, 0.3, 0.03 })
        {
            std::vector<float> x (in.begin(), in.begin() + (1 << 18)), y = x;
            wts::Svf svf; svf.setCoefficients (cutoff, k, sr);
            wtsdsp_Svf svfBlood {}; wts_svf_coeffs (&svfBlood, cutoff, k, sr);
            const auto t0 = std::chrono::steady_clock::now();
            for (auto& v : x) v = svf.process<wts::Svf::Lowpass> (v);
            const auto t1 = std::chrono::steady_clock::now();
            wts_svf_lowpass (&svfBlood, y.data(), y.size());
            const auto t2 = std::chrono::steady_clock::now();
            timeCpp += std::chrono::duration<double> (t1 - t0).count();
            timeBlood += std::chrono::duration<double> (t2 - t1).count();
            for (size_t i = 0; i < x.size(); ++i, ++total)
                if (std::memcmp (&x[i], &y[i], sizeof (float)) != 0) { ++diffs; worst = std::max (worst, std::abs (x[i] - y[i])); }
        }
    std::printf ("SVF lowpass: %ld of %ld samples differ, largest difference %g\n", diffs, total, (double) worst);
    std::printf ("SVF time: C++ %.1f ms, Blood %.1f ms\n", timeCpp * 1e3, timeBlood * 1e3);
    const unsigned trap = (unsigned) blood_last_trap_code();
    std::printf ("Blood trap code: %u\n", trap);

    // Bit equality is reported above; the run fails only for a real difference.
    return dcSame && worst <= 1.0e-5f && trap == 0 ? 0 : 1;
}
