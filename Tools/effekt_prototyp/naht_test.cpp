// Naht-Test: ein sauberer hoher Ton darf nach Analyse und Wiedergabe im Einschwingen nicht knacken.
#include "SpectralModel.h"
#include "SpectralVoice.h"
#include <cstdio>
#include <cmath>
#include <vector>
#include <algorithm>
int main()
{
    int bad = 0;
    for (double hz : { 220.0, 311.0, 440.0, 493.9, 523.25, 587.3, 659.3, 784.0, 880.0, 1046.5 })
    {
        std::vector<float> x (96000); uint32_t s = 7; for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = i / 48000.0, a = 1.0 - std::exp (-t / 0.02); double y = 0; for (int k = 1; k <= 6 && k * hz < 20000; ++k) y += std::pow (0.35, k - 1) * std::sin (6.283185307 * k * hz * (t + 0.0004 * std::sin (31.4 * t)));
            s = s * 1664525u + 1013904223u; x[i] = (float) (0.4 * a * (y + 0.004 * ((int32_t) s / 2147483648.0)));
        }
        wts::spec::Model m; wts::spec::AnalysisInfo info; wts::spec::AnalysisOptions o; if (! wts::spec::analyse (x.data(), (int) x.size(), 48000.0, m, info, o)) { std::printf ("%g: %s\n", hz, info.error.c_str()); ++bad; continue; }
        const auto y = wts::spec::renderNatural (m, 0);
        // Knackser = groesster Sprung der dritten Ableitung im Einschwingen (10..90 ms, davor liegt der Tonanfang selbst) gegen den ruhigen Teil (0,3..0,8 s)
        auto top = [&] (int a, int b) { double v = 0; for (int i = a; i < b; ++i) v = std::max (v, std::abs ((double) y[(size_t) i] - 3.0 * y[(size_t) i - 1] + 3.0 * y[(size_t) i - 2] - y[(size_t) i - 3])); return v; };
        const double r = 20.0 * std::log10 (top (480, 4320) / top (14400, 38400)); std::printf ("%7.1f Hz: Einschwingen %+.1f dB gegen Ruhe %s\n", hz, r, r < 10.0 ? "ok" : "KNACKT"); bad += r >= 10.0;
    }
    return bad;
}
