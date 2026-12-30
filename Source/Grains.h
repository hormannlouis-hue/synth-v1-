#pragma once
// "Koerner" (docs/Effekte-2-Plan.md section 4): short pieces of what was just played, each with its own place, length, direction and pitch. Own code.
// - 24 places. Everything a grain needs is fixed when it starts, its loudness too: 1 / sqrt (length x density x 0.375), the energy of a Hann window. So no knob and no other grain can
//   ever bend a sounding grain: that was the crackle in the first draft (loudness from the number of grains just sounding).
// - The place a grain reads from always wanders by a few milliseconds, even with the spray at 0. Otherwise the grains of a steady tone would stand in phase and add up.
// - Forward grains that read faster than time runs start reach enough back not to overtake the present.
#include "FxModule.h"

namespace wts
{
struct GrainParams
{
    float mix = 0, size = 0.11f, dens = 14, pitch = 0, spray = 0.35f, rev = 0.2f, fb = 0.2f, oct = 0, bassHz = 150; int sync = 0; bool wetOnly = false;
    const float *sizeMod = nullptr, *densMod = nullptr;                  // sum of the matrix, 1 = two octaves
};

class Grains
{
public:
    static constexpr int kPlaces = 24; static constexpr float kShortest = 0.02f, kLongest = 0.4f, kFewest = 4.0f, kMost = 40.0f;
    static double beats (int sync) noexcept { static constexpr double b[7] { 0, 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 1.0 }; return sync > 0 && sync < 7 ? b[sync] : 0.0; }

    void prepare (double sampleRate)
    {
        sr = sampleRate; int n = 1024; while (n < (int) (3.7 * sr)) n <<= 1;      // 0.4 s (+30 %) backwards at four times the speed, behind the widest spray
        for (auto& b : line) b.assign ((size_t) n, 0.0f);
        mask = n - 1; split.prepare (sr); out.prepare (sr); restart();
    }
    template <typename F> void eachLine (F&& f) { for (auto& b : line) f (b); }
    void restart() noexcept
    {
        for (auto& g : grain) g.n = 0;
        w = count = 0; seed = 4711; wait = 0; raster = 0; grid.reset(); split.reset(); out.reset(); mix.reset(); gFb.reset(); rFb = {}; for (int c = 0; c < 2; ++c) last[c] = 0.0f;
    }

    void process (const FxBlock& b, const GrainParams& p) noexcept
    {
        if (raster > 0.0) grid.begin (b, 0, raster, late (b), sr);
        for (int i = 0; i < b.n; ++i)
        {
            if (count == 0)
            {
                split.tick (p.bassHz); out.tick (p.bassHz); mix.to (p.wetOnly ? 1.0f : p.mix, fxCoef (0.008, sr, 16)); rFb.to (gFb.step (std::min (0.75f, std::max (0.0f, p.fb)), fxCoef (0.03, sr, 16)));
                size = std::min (kLongest, std::max (kShortest, p.size * (p.sizeMod != nullptr && p.sizeMod[i] != 0.0f ? std::exp2 (2.0f * p.sizeMod[i]) : 1.0f)));
                dens = std::min (kMost, std::max (kFewest, p.dens * (p.densMod != nullptr && p.densMod[i] != 0.0f ? std::exp2 (2.0f * p.densMod[i]) : 1.0f)));
                if (const double q = beats (p.sync); q != raster) { raster = q; wait = 0; grid.reset(); if (q > 0.0) grid.begin (b, i, q, late (b), sr); }
            }
            count = (count + 1) & 15;
            bool now; if (raster > 0.0) now = grid.tick(); else { now = wait <= 0.0; if (now) wait += sr / dens * (1.0 + 0.8 * p.spray * both()); wait -= 1.0; }
            float lo[2], x[2], y[2] { 0.0f, 0.0f }; split.process (b.l[i], b.r[i], lo[0], lo[1], x[0], x[1]); w = (w + 1) & mask;
            for (int c = 0; c < 2; ++c) line[c][(size_t) w] = fxFlush (x[c] + std::tanh (rFb.v * last[c]));
            if (now) start (p);
            for (auto& g : grain)
            {
                if (g.n <= 0) continue;
                const int k = (int) g.d; const float f = (float) (g.d - k), h = g.level * (float) (0.5 - 0.5 * g.c); const size_t i0 = (size_t) ((w - k + 1) & mask), i1 = (size_t) ((w - k) & mask), i2 = (size_t) ((w - k - 1) & mask), i3 = (size_t) ((w - k - 2) & mask);
                const float w0 = f * (-0.5f + f * (1.0f - 0.5f * f)), w1 = 1.0f + f * f * (1.5f * f - 2.5f), w2 = f * (0.5f + f * (2.0f - 1.5f * f)), w3 = f * f * (0.5f * f - 0.5f);
                y[0] += h * g.l * (w0 * line[0][i0] + w1 * line[0][i1] + w2 * line[0][i2] + w3 * line[0][i3]); y[1] += h * g.r * (w0 * line[1][i0] + w1 * line[1][i1] + w2 * line[1][i2] + w3 * line[1][i3]);
                g.d += g.step; const double t = g.c * g.co - g.s * g.si; g.s = g.s * g.co + g.c * g.si; g.c = t; --g.n;      // the window is a turning pointer, no cosine per sample
            }
            float deep[2]; out.process (y[0], y[1], deep[0], deep[1], y[0], y[1]); last[0] = y[0]; last[1] = y[1];      // grains an octave down reach below the bass line: nothing wide goes there, and nothing deep goes round
            const float m = mix.v; mix.next(); rFb.next(); if (p.wetOnly) b.l[i] = b.r[i] = 0.0f;
            b.l[i] += m * y[0]; b.r[i] += m * y[1];
        }
    }

private:
    struct Grain { double d = 0, step = 0, c = 1, s = 0, co = 1, si = 0; float level = 0, l = 0, r = 0; int n = 0; };
    double late (const FxBlock& b) const noexcept { return b.late * std::max (10.0, b.bpm) / (60.0 * sr); }      // the sound arrives here later than the song says
    float one() noexcept { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) (seed >> 8) / 16777216.0f; }
    float both() noexcept { return 2.0f * one() - 1.0f; }
    void start (const GrainParams& p) noexcept
    {
        // always the same number of draws, whether a place is free or not
        const float a = both(), up = one(), back = one(), place = one(), pan = both(); Grain* g = nullptr; for (auto& q : grain) if (q.n <= 0) { g = &q; break; } if (g == nullptr) return;
        const double perSec = raster > 0.0 ? sr / grid.len : (double) dens; const int n = std::max (32, (int) ((double) size * sr * (1.0 + 0.3 * (double) a)));
        const double r = std::exp2 ((double) (std::round (p.pitch) + (up < p.oct ? 12.0f : 0.0f)) / 12.0), reach = 4.0 + sr * (0.01 + 0.8 * (double) p.spray) * (double) place; const bool turned = back < p.rev;
        g->n = n; g->step = turned ? 1.0 + r : 1.0 - r; g->d = turned ? reach : reach + std::max (0.0, r - 1.0) * n; const double q = 6.283185307179586 / n; g->c = 1.0; g->s = 0.0; g->co = std::cos (q); g->si = std::sin (q);
        const float at = (0.8f * pan + 1.0f) * 0.78539816f; g->l = 1.41421356f * std::cos (at); g->r = 1.41421356f * std::sin (at); g->level = 1.0f / std::sqrt (std::max (0.375f, 0.375f * std::min ((float) kPlaces, (float) ((double) size * perSec))));
    }
    double sr = 48000, wait = 0, raster = 0; int mask = 0, w = 0, count = 0; uint32_t seed = 4711; float size = 0.11f, dens = 14, last[2] {};
    std::vector<float> line[2]; Grain grain[kPlaces]; FxGrid grid; FxSplit split, out; FxSlide mix; FxGlide gFb; FxRamp rFb;
};
}
