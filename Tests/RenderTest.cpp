// Offline DSP tests: finite output, block-size invariance, anti-aliasing, table sanity.
#include "SynthEngine.h"
#include <juce_dsp/juce_dsp.h>
#include <cstdio>
#include <random>
#include <vector>

namespace
{
struct Ev { int t; juce::uint8 b[3]; };

int failures = 0;
void check (bool ok, const char* what)
{
    std::printf ("  [%s] %s\n", ok ? "ok" : "FAIL", what);
    if (! ok) ++failures;
}

// Render `total` samples; blockSizes() yields successive host block sizes.
template <typename NextBlock>
std::vector<float> render (const std::vector<Ev>& events, int total, double sr,
                           const wts::Params& params, NextBlock nextBlock)
{
    wts::SynthEngine eng; eng.setParams (params); eng.prepare (sr);
    std::vector<float> out ((size_t) total);
    juce::AudioBuffer<float> buf (2, total);
    juce::MidiBuffer midi;
    int done = 0;
    while (done < total)
    {
        const int n = juce::jmin (nextBlock(), total - done);
        buf.clear(); midi.clear();
        for (auto& e : events)
            if (e.t >= done && e.t < done + n)
                midi.addEvent (e.b, 3, e.t - done);
        eng.setParams (params);
        eng.render (buf, midi, 0, n);
        for (int i = 0; i < n; ++i) out[(size_t) (done + i)] = buf.getSample (0, i);
        done += n;
    }
    return out;
}

bool allFinite (const std::vector<float>& v)
{
    for (float x : v) if (! std::isfinite (x) || std::abs (x) > 4.0f) return false;
    return true;
}
}

int main()
{
    const double sr = 44100.0;
    wts::Params p; p.wtPos = 0.3f;

    std::puts ("block-size invariance");
    const std::vector<Ev> ev {
        { 100,  { 0x90, 60, 100 } }, { 3000, { 0x90, 72, 90 } },
        { 4000, { 0xE0, 0x00, 0x70 } }, { 6000, { 0x80, 72, 0 } },
        { 8000, { 0x90, 40, 127 } }, { 11000, { 0xB0, 123, 0 } } };
    const int total = 14000;
    const auto ref = render (ev, total, sr, p, [] { return 100000; });
    check (allFinite (ref), "finite, bounded");
    float peak = 0; for (float x : ref) peak = juce::jmax (peak, std::abs (x));
    check (peak > 0.05f, "produces sound");
    for (int bs : { 1, 17, 64, 512, 4096 })
    {
        const auto o = render (ev, total, sr, p, [bs] { return bs; });
        char m[64]; std::snprintf (m, sizeof m, "identical at block size %d", bs);
        check (o == ref, m);
    }
    {
        std::mt19937 rng (1234);
        const auto o = render (ev, total, sr, p, [&] { return 1 + (int) (rng() % 700); });
        check (o == ref, "identical at random block sizes");
    }

    std::puts ("anti-aliasing (pure saw, non-harmonic energy vs fundamental)");
    for (int note : { 36, 69, 100, 108 })
    {
        wts::Params sp; sp.wtPos = 2.0f / 3.0f;   // exact saw frame
        const int N = 32768;
        const auto o = render ({ { 0, { 0x90, (juce::uint8) note, 127 } } }, N + 8192, sr, sp, [] { return 480; });
        std::vector<float> fftData ((size_t) N * 2, 0.0f);
        std::vector<float> win ((size_t) N);
        juce::dsp::WindowingFunction<float> w ((size_t) N, juce::dsp::WindowingFunction<float>::blackmanHarris);
        for (int i = 0; i < N; ++i) fftData[(size_t) i] = o[(size_t) (8192 + i)];
        w.multiplyWithWindowingTable (fftData.data(), (size_t) N);
        juce::dsp::FFT fft (15);
        fft.performFrequencyOnlyForwardTransform (fftData.data());
        const double f0 = 440.0 * std::pow (2.0, (note - 69) / 12.0);
        const double binHz = sr / N;
        std::vector<char> near ((size_t) N / 2, 0);
        for (int k = 1; k * f0 < sr * 0.5 + 100; ++k)
        {
            const int c = (int) std::lround (k * f0 / binHz);
            for (int j = c - 6; j <= c + 6; ++j) if (j >= 0 && j < N / 2) near[(size_t) j] = 1;
        }
        double fund = 0, rest = 0;
        for (int j = 1; j < N / 2; ++j)
        {
            const double pw = (double) fftData[(size_t) j] * fftData[(size_t) j];
            if (near[(size_t) j]) { if (std::abs (j * binHz - f0) < 3 * binHz) fund += pw; }
            else rest = juce::jmax (rest, pw);
        }
        const double db = 10.0 * std::log10 (rest / fund + 1e-30);
        char m[96]; std::snprintf (m, sizeof m, "note %d (%.0f Hz): worst inharmonic bin %.1f dB (< -70)", note, f0, db);
        check (db < -70.0, m);
    }

    std::puts ("wavetable sanity");
    {
        wts::WavetableSet ws;
        bool finite = true; float pk = 0;
        for (int f = 0; f < wts::WavetableSet::kNumFrames; ++f)
            for (int l = 0; l < wts::WavetableSet::kNumLevels; ++l)
                for (int i = 0; i < wts::WavetableSet::kFrameSize; ++i)
                {
                    const float v = ws.table (f, l)[i];
                    finite &= std::isfinite (v); pk = juce::jmax (pk, std::abs (v));
                }
        check (finite && pk <= 1.3f, "tables finite, peak <= 1.3");
        check (std::abs (ws.table (0, 0)[512] - 1.0f) < 1e-4f && std::abs (ws.table (0, 0)[0]) < 1e-4f, "sine frame exact");
        check (ws.levelForIncrement (0.0001) == 0 && ws.maxHarmonics[(size_t) ws.levelForIncrement (0.45)] == 1, "level selection range");
    }

    std::printf (failures ? "FAILED (%d)\n" : "ALL PASSED\n", failures);
    return failures ? 1 : 0;
}
