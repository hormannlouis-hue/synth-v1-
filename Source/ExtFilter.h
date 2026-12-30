#pragma once
// Further filter kinds for both filters of a voice (docs/Hybrid-Plan.md, 4.3). Both channels of a voice run side by side in one D2; a mono voice feeds both lanes the same,
// so nothing has to be copied when it turns stereo. Coefficients are made once per control tick and run in straight lines to the next one.
#include "MorphParams.h"
#include "Simd.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>

namespace wts::ext
{
inline constexpr int kRun = 16, kCoefs = 14, kMaxStages = 48, kPhaserStages = 12;
inline constexpr double kPi = 3.14159265358979323846;
inline constexpr bool isComb (int kind) noexcept { return kind == fkCombBright || kind == fkCombHollow || kind == fkCombDouble; }

inline double fastTanh (double x) noexcept { x = x < -3.0 ? -3.0 : (x > 3.0 ? 3.0 : x); return x * (27.0 + x * x) / (27.0 + 9.0 * x * x); }
inline D2 fastTanh (D2 x) noexcept { x = D2::clamp (x, -3.0, 3.0); const D2 q = x * x; return x * (D2::all (27.0) + q) / (D2::all (27.0) + D2::all (9.0) * q); }

// What a kind makes of cutoff (as log2 of Hz), resonance and Var (both 0..1); key: the note with bend and glide
struct FormSet;
struct Coefs { double c[kCoefs] {}, formKey[4] {}; int stages = 0, made = 0; double rate = 0.0; const FormSet* formPtr = nullptr; uint32_t formVer = 0; };      // made, rate: the kind and the sample rate these were made for last

struct VowelData { static constexpr double F[5][3] { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } },      // a e i o u
                                           G[5][3] { { 1, .5, .25 }, { 1, .45, .3 }, { 1, .25, .2 }, { 1, .55, .1 }, { 1, .3, .08 } }; };
// The diode ladder: loop gain at which it starts to sing, and where it does (against the corner of one stage)
inline constexpr double kDiodeSing = 18.3877, kDiodePlace = 1.195227;

// "Formwandler": three bands in a row, each a pair of poles and a pair of zeros, between four corners of a square. Everything is kept as log2, so half the way is half the way for the ear.
struct FormSet { double v[4][3][4] {}; uint32_t ver = 0; };      // [corner: x 0 y 0, x 1 y 0, x 0 y 1, x 1 y 1][band][Hz of the poles, their Q, Hz of the zeros, their Q]
inline const FormSet& formSet (int k) noexcept
{
    static const std::array<FormSet, kNumFormSets> sets = []
    {
        const double hz[kNumFormSets][4][3][4] {
            { { { 730, 9, 730, .7 }, { 1090, 9, 1090, .8 }, { 2440, 9, 3600, 1 } }, { { 530, 9, 530, .7 }, { 1840, 9, 1840, .8 }, { 2480, 9, 3700, 1 } }, { { 570, 9, 570, .7 }, { 840, 9, 840, .8 }, { 2410, 9, 3200, 1.4 } }, { { 270, 9, 270, .6 }, { 2290, 9, 2290, .8 }, { 3010, 9, 4400, 1 } } },
            { { { 420, 6, 420, .7 }, { 640, 6, 640, .8 }, { 1500, 6, 2600, 1 } }, { { 300, 6, 300, .7 }, { 1100, 6, 1100, .8 }, { 1600, 6, 2800, 1 } }, { { 330, 6, 330, .7 }, { 480, 6, 480, .8 }, { 1400, 6, 2200, 1 } }, { { 170, 6, 170, .6 }, { 1350, 6, 1350, .8 }, { 1900, 6, 3200, 1 } } },
            { { { 200, .7, 200, 14 }, { 600, .7, 600, 14 }, { 1800, .7, 1800, 14 } }, { { 420, .7, 420, 14 }, { 1300, .7, 1300, 14 }, { 4000, .7, 4000, 14 } }, { { 800, .7, 800, 14 }, { 1600, .7, 1600, 14 }, { 3200, .7, 3200, 14 } }, { { 300, .7, 300, 14 }, { 2400, .7, 2400, 14 }, { 7000, .7, 7000, 14 } } },
            { { { 500, 1.5, 500, 20 }, { 700, 1.5, 700, 20 }, { 980, 1.5, 980, 20 } }, { { 1500, 1.5, 1500, 20 }, { 2100, 1.5, 2100, 20 }, { 2940, 1.5, 2940, 20 } }, { { 900, 3, 750, 20 }, { 1300, 3, 1100, 20 }, { 1900, 3, 1600, 20 } }, { { 2600, 3, 3100, 20 }, { 3700, 3, 4400, 20 }, { 5200, 3, 6200, 20 } } },
            { { { 110, 6, 110, 1.6 }, { 210, 7, 210, 1.6 }, { 430, 8, 430, 1.8 } }, { { 280, 6, 280, 1.4 }, { 460, 8, 460, 1.6 }, { 700, 9, 700, 1.8 } }, { { 190, 9, 160, 5 }, { 540, 9, 460, 5 }, { 1250, 9, 1050, 5 } }, { { 490, 10, 410, 4 }, { 1100, 10, 930, 4 }, { 2700, 10, 2300, 4 } } },
            { { { 400, 28, 400, 1.8 }, { 1104, 28, 1104, 1.8 }, { 2160, 28, 2160, 1.8 } }, { { 700, 28, 700, 1.8 }, { 1932, 28, 1932, 1.8 }, { 3780, 28, 3780, 1.8 } }, { { 520, 28, 520, 1.8 }, { 780, 28, 780, 1.8 }, { 1170, 28, 1170, 1.8 } }, { { 1000, 28, 1000, 1.8 }, { 2414, 28, 2414, 1.8 }, { 5000, 28, 5000, 1.8 } } },
            { { { 260, 5, 600, 6 }, { 1050, 7, 1050, 1.4 }, { 2500, 7, 2500, 1.2 } }, { { 300, 5, 900, 6 }, { 1500, 7, 1500, 1.4 }, { 3000, 7, 3000, 1.2 } }, { { 420, 7, 250, 5 }, { 900, 8, 1300, 6 }, { 2200, 8, 2200, 1.2 } }, { { 700, 7, 420, 5 }, { 1700, 8, 2400, 6 }, { 3600, 8, 3600, 1.2 } } },
            { { { 150, 2, 500, 4 }, { 1000, 2, 1700, 5 }, { 3400, 2, 5200, 4 } }, { { 400, 2, 150, 4 }, { 1500, 2, 900, 5 }, { 5000, 2, 3000, 4 } }, { { 250, 4, 900, 8 }, { 1800, 4, 1200, 8 }, { 2600, 3, 6000, 4 } }, { { 900, 4, 300, 8 }, { 1300, 4, 2600, 8 }, { 6000, 3, 3600, 4 } } } };
        std::array<FormSet, kNumFormSets> a; for (int k2 = 0; k2 < kNumFormSets; ++k2) for (int c = 0; c < 4; ++c) for (int b = 0; b < 3; ++b) for (int q = 0; q < 4; ++q) a[(size_t) k2].v[c][b][q] = std::log2 (hz[k2][c][b][q]); return a;
    }();
    return sets[(size_t) (k > 0 && k < kNumFormSets ? k : 0)];
}
// "Pol/Nullstelle": one pair of poles and one pair of zeros between the four corners of the parameters (MorphParams.h). Hz and Q as log2, the level in dB, so half the way is half the way for the ear.
// home: log2 of the cutoff and the resonance at which the corners sound as they are drawn
struct PzSet { double v[kNumPzCorners][kNumPzValues] {}; double homeOct = 0.0, homeRes = 0.0; };
inline double pzTarget (int value, float plain) noexcept { return value == pzGain ? (double) plain : std::log2 (std::max (1.0e-3, (double) plain)); }
inline PzSet pzSet (const PzValues& p, int slot) noexcept
{
    PzSet s; for (int c = 0; c < kNumPzCorners; ++c) for (int q = 0; q < kNumPzValues; ++q) s.v[c][q] = pzTarget (q, p[(size_t) (c * kNumPzValues + q)]);
    s.homeOct = std::log2 ((double) kPzHomeHz[slot]); s.homeRes = (double) kPzHomeRes[slot]; return s;
}
// The place x, y between the corners
inline void pzAt (const PzSet& s, double x, double y, double (&out)[kNumPzValues]) noexcept
{
    const double w[kNumPzCorners] { (1.0 - x) * (1.0 - y), x * (1.0 - y), (1.0 - x) * y, x * y };
    for (int q = 0; q < kNumPzValues; ++q) out[q] = w[0] * s.v[0][q] + w[1] * s.v[1][q] + w[2] * s.v[2][q] + w[3] * s.v[3][q];
}
inline double pairSize (double w, double k) noexcept { const double a = 1.0 - w * w; return a * a + k * k * w * w; }      // |1 - w^2 + j k w|^2
// Level of the three bands: as strong as the original over the octaves from 40 Hz to 16 kHz, and nowhere more than 5.8 dB above it. A pair of zeros above its poles would lift the bass by the
// fourth power of their distance. g, k: poles, h, z: zeros
inline double formLevel (const double* g, const double* k, const double* h, const double* z, double sr) noexcept
{
    double sum = 0.0, top = 0.0; auto at = [&] (double t) { double y = 1.0; for (int b = 0; b < 3; ++b) y *= pairSize (t / h[b], z[b]) / pairSize (t / g[b], k[b]); top = std::max (top, y); return y; };
    constexpr int n = 14; const double lo = kPi * 40.0 / sr, step = std::pow (std::min (400.0, 0.011 * sr), 1.0 / (double) (n - 1)); double w = lo;
    for (int i = 0; i < n; ++i, w *= step) sum += at (std::tan (std::min (w, 1.5))); at (0.0); at (1.0e6);
    for (int b = 0; b < 3; ++b) { at (g[b] * 0.97); at (g[b]); at (g[b] * 1.03); }      // the peaks sit at the poles, a little beside them where the slope of another band leans on them
    return std::min (std::sqrt ((double) n / sum), 1.7 / std::sqrt (top));
}

// Length of a comb that rings at f. The low-pass and the offset filter in the loop turn the phase: that much is taken off. A tone that dies away is turned less than a steady one: r is the size of what
// is left of it from one sample to the next, and two rounds find it (the loop as a whole must come out as 1 for a tone that decays by r per sample).
inline double combDelay (double f, double c, double dcC, double feedback, double sr, bool hollow) noexcept
{
    const double om = 2.0 * kPi * f / sr, co = std::cos (om), si = std::sin (om), q = 1.0 - dcC, whole = (hollow ? 0.5 : 1.0) * sr / f; double length = whole, r = 1.0;
    for (int round = 0; round < 3; ++round)
    {
        double turn[3], size2[3]; const double b[3] { (1.0 - c) / r, 1.0 / r, q / r };      // 1 - b z^-1 at the tone, for the low-pass, the zero and the pole of the offset filter
        for (int k = 0; k < 3; ++k) { const double x = 1.0 - b[k] * co, y = b[k] * si; turn[k] = std::atan2 (y, x); size2[k] = x * x + y * y; }
        length = std::max (3.0, whole + (turn[1] - turn[2] - turn[0]) / om);
        if (round < 2) r = std::max (0.5, std::exp (0.5 * std::log (feedback * feedback * c * c * q * q * size2[1] / (size2[0] * size2[2])) / length));
    }
    return length;
}

// "Doppelkamm": both combs ring where they should, but what is heard is their sum, and there the partials of the first comb pull the second tone aside (a third partial 6 cents above it: 5 to 20 cents).
// How much of the first comb the second one hears (k, c[7]) and how much of it goes straight out (d, c[13]) move no resonance, but they move the peaks of the sum 2 + d F + R + k F (1 + R). So they are solved
// for: the sum has to rise 1.9 cents below each tone and to fall 1.9 cents above it, and a partial of the first comb within 40 cents of the second tone must not be louder than that tone. Each of these is a
// parabola in k; of all k that will do, the one next to kCoupled. The combs themselves give way by at most 1.9 cents. A tone that is gone after less than 0.1 s has no say, and where two tones melt into one
// (closer than an eighth of their width) nothing helps: they stay as they are. `deep`: also with more or less of the first comb straight out; only while nothing moves, it takes several times as long.
inline constexpr double kCoupled = 0.35, kGive = 1.9, kMostGain = 6.0;
inline void coupleCombs (double* c, double low, double high, double sr, bool deep) noexcept
{
    using C = std::complex<double>; static constexpr int kEdges = 4, kLook = 6, kPlaces = kEdges + 1 + kLook;      // the edges of both tones, the second tone itself, places around the partial
    struct Place { double om; C g, by; }; Place at[kPlaces]; bool asked[2], beside = false; double partial = 100.0; const double f[2] { low, high }, len[2] { c[0], c[5] }, back[2] { c[2], c[6] }, step = std::exp2 (kGive / 1200.0), give[3] { 1.0, 1.0 / step, step }; double rings[2];
    auto gainOnly = [&] (double om)      // low-pass and offset filter of a loop (without derivative, for places that only need |H|)
    {
        const double p = 1.0 - c[1], q = 1.0 - c[3]; const C z = std::polar (1.0, -om); return c[1] * q * (1.0 - z) / ((1.0 - p * z) * (1.0 - q * z));
    };
    auto place = [&] (double om)      // low-pass and offset filter of a loop, and how their logarithm goes with the frequency
    {
        const double p = 1.0 - c[1], q = 1.0 - c[3]; const C z = std::polar (1.0, -om), j (0.0, 1.0), a = 1.0 - p * z, b = 1.0 - q * z, d = 1.0 - z; return Place { om, c[1] * q * d / (a * b), j * z * (1.0 / d - p / a - q / b) };
    };
    c[7] = kCoupled; c[13] = c[12] = 1.0;
    for (int k = 0; k < 2; ++k)
    {
        for (int e = 0; e < 2; ++e) at[2 * k + e] = place (2.0 * kPi * f[k] * (e == 0 ? 1.0 / step : step) / sr);
        rings[k] = -3.0 * len[k] / (sr * std::log10 (std::min (0.99999, back[k] * std::abs (at[2 * k].g)))); asked[k] = rings[k] >= 0.095;
    }
    if (! asked[0] && ! asked[1]) return;
    if (high > low && (high - low) * std::min (rings[0], rings[1]) < 0.3) return;
    if (asked[1])
    {
        const Place& tone = at[kEdges] = place (2.0 * kPi * high / sr); const double away = std::arg (std::polar (1.0, -tone.om * len[0]) * tone.g) / (len[0] - tone.by.imag()), cents = 1200.0 / std::log (2.0) * std::abs (away) / tone.om;
        partial = away < 0.0 ? -cents : cents;
        if ((beside = cents > 1.0 && cents < 40.0 && high > 1.2 * low))      // from the edge of what is allowed to the partial and a little beyond: the two push each other apart
            for (int e = 0; e < kLook; ++e) { const double om = tone.om + away * std::max (2.2, e < 2 ? 2.2 + 0.5 * e * (cents - 2.2) : cents + 1.5 * (e - 2)) / cents; at[kEdges + 1 + e] = Place { om, gainOnly (om), C (0.0, 0.0) }; }
    }
    C r[kEdges][2][3], by[kEdges][2][3], around[1 + kLook][2][5];      // what each comb does at each place, for each of its three lengths
    for (int q = 0; q < kEdges; ++q) for (int m = 0; m < 2; ++m) for (int w = 0; w < 3; ++w)
    {
        const C loop = back[m] * std::polar (1.0, -at[q].om * len[m] * give[w]) * at[q].g, rest = 1.0 / (1.0 - loop); r[q][m][w] = loop * rest; by[q][m][w] = r[q][m][w] * rest * (at[q].by - C (0.0, len[m] * give[w]));
    }
    // The second tone goes with the second comb and the places around the partial with the first one: there only the difference between the two counts, -2 to 2 steps
    if (beside) for (int q = 0; q <= kLook; ++q) for (int m = 0; m < 2; ++m) for (int w = 0; w < 5; ++w)
    {
        if ((q == 0) == (m == 1) && w != 2) continue;
        const Place& a = at[kEdges + q]; const C loop = back[m] * std::polar (1.0, -a.om * len[m] * (1.0 + (w - 2) * (step - 1.0))) * a.g; around[q][m][w] = loop / (1.0 - loop);
    }
    // Another mix is another loudness, and the sound would jump from note to note and whenever a knob comes to rest. For a quiet sound the two tones together stay as strong as in the usual mix (`even`): what comes from
    // the combs is made louder, never what goes past them, the second one at its input (c[12]). A loud sound drives both loops into their limit, and there only the share of the first comb in the sum counts: the closer it is
    // to the usual one (kNear), the better, before all else
    C on[2][2][3]; double loud = 0.0; const double weight[2] { 1.0, low * low / (high * high) };
    for (int k = 0; k < 2; ++k)
    {
        const double om = 2.0 * kPi * f[k] / sr; const C g = gainOnly (om); for (int m = 0; m < 2; ++m) for (int w = 0; w < 3; ++w) { const C loop = back[m] * std::polar (1.0, -om * len[m] * give[w]) * g; on[k][m][w] = loop / (1.0 - loop); }
        if (asked[k]) loud += weight[k] * std::norm (2.0 + on[k][0][0] + on[k][1][0] + kCoupled * on[k][0][0] * (1.0 + on[k][1][0]));
    }
    double best = 1.0e9; static constexpr double kStep = 10.0; static constexpr int order[9][2] { { 0, 0 }, { 0, 1 }, { 0, 2 }, { 1, 0 }, { 2, 0 }, { 1, 1 }, { 2, 2 }, { 1, 2 }, { 2, 1 } };
    enum Who { kAndPartial, kBoth, kFirst, kSecond };
    static constexpr int kMixes = 9, kPasses = 7; static constexpr double kNear[] { 1.2, 1.45, 2.0 };      // passes: with the partial clearly lower, just lower (a tone that rings for 0.1 s is a flat hill), without a look at it; a pass ends when a mix is as near as it gets, the next one begins only when there is none
    static constexpr struct { Who who; double under; bool even; } pass[kPasses] { { kAndPartial, 1.02, true }, { kAndPartial, 1.0001, true }, { kAndPartial, 1.0001, false }, { kBoth, 0.0, true }, { kBoth, 0.0, false }, { kFirst, 0.0, true }, { kSecond, 0.0, true } };
    // Places near each tone: what is allowed, some beyond, and closely around the partial, whose hill can be narrower than a tenth of a cent (it moves with the three lengths of the first comb)
    static constexpr double about[] { 0.0, -kGive, kGive, -2.8, 2.8, -4.4, 4.4, -7.5, 7.5, -15.0, 15.0 }, close[] { -4.0, -2.8, -2.3, -kGive, -1.5, -1.0, -0.5, -0.2, 0.0, 0.2, 0.5, 1.0, 1.5, kGive, 2.3, 2.8, 4.0 }; static constexpr int kAbout = 11, kClose = 17, kAside = kAbout + kClose;
    static const auto aboutMul = [] { std::array<double, kAbout> a {}; for (int i = 0; i < kAbout; ++i) a[(size_t) i] = std::exp2 (about[i] / 1200.0); return a; }();
    static const auto closeMul = [] { std::array<double, kClose> a {}; for (int i = 0; i < kClose; ++i) a[(size_t) i] = std::exp2 (close[i] / 1200.0); return a; }();
    C aside[2][kAside][2][3], asideG[2][kAside]; double asideOm[2][kAside]; bool asideBase = false, asideDone[2][3] {}; const int places[2] { kAbout, std::abs (partial) < 40.0 ? kAside : kAbout }; auto centsAt = [&] (int n) { return n < kAbout ? about[n] : partial + close[n - kAbout]; };
    auto lookAside = [&] (int w0, int w1)
    {
        if (! asideBase)
        {
            asideBase = true; const double pMul = std::abs (partial) < 40.0 ? std::exp2 (partial / 1200.0) : 1.0;
            for (int m = 0; m < 2; ++m) if (asked[m]) for (int n = 0; n < places[m]; ++n)
            {
                const double mul = n < kAbout ? aboutMul[(size_t) n] : pMul * closeMul[(size_t) (n - kAbout)];
                asideOm[m][n] = 2.0 * kPi * f[m] * mul / sr; asideG[m][n] = gainOnly (asideOm[m][n]);
            }
        }
        const int ws[2] { w0, w1 };
        for (int q = 0; q < 2; ++q)
        {
            const int w = ws[q]; if (asideDone[q][w]) continue; asideDone[q][w] = true; const double lw = -len[q] * give[w];
            for (int m = 0; m < 2; ++m) if (asked[m]) for (int n = 0; n < places[m]; ++n) { const C loop = back[q] * std::polar (1.0, asideOm[m][n] * lw) * asideG[m][n]; aside[m][n][q][w] = loop / (1.0 - loop); }
        }
    };
    auto stays = [&] (double k, double mix, double past, const int* way, Who who, double under)
    {
        for (int q = 0; q < kEdges; ++q)
        {
            const int m = q / 2; if (! asked[m] || (who == kFirst && m == 1) || (who == kSecond && m == 0)) continue;
            const C& a = r[q][0][way[0]]; const C& b = r[q][1][way[1]]; const C& da = by[q][0][way[0]]; const C& db = by[q][1][way[1]]; const C x = past + mix * a + b + k * a * (1.0 + b), dx = mix * da + db + k * (da * (1.0 + b) + a * db);
            if ((q % 2 == 0 ? 1.0 : -1.0) * (x.real() * dx.real() + x.imag() * dx.imag()) < -1.0e-9 * std::abs (x) * std::abs (dx)) return false;
        }
        double tone = 0.0; if (who == kAndPartial) for (int e = 0; e <= kLook; ++e)
        {
            static constexpr int steps[3] { 0, -1, 1 }; const int apart = steps[way[0]] - steps[way[1]]; const C& a = around[e][0][e == 0 ? 2 + apart : 2]; const C& b = around[e][1][e == 0 ? 2 : 2 - apart];
            const double size = std::norm (past + mix * a + b + k * a * (1.0 + b)); if (e == 0) tone = size; else if (tone < under * size) return false;
        }
        lookAside (way[0], way[1]);      // two humps close together, or a flat one with a ripple, pass at the edges: nothing a little further off may be louder than the tone
        for (int m = 0; m < 2; ++m)
        {
            if (! asked[m] || (who == kFirst && m == 1) || (who == kSecond && m == 0)) continue;
            double top = 0.0, beyond = 0.0; for (int n = 0; n < places[m]; ++n) { const C& a = aside[m][n][0][way[0]]; const C& b = aside[m][n][1][way[1]]; const double size = std::norm (past + mix * a + b + k * a * (1.0 + b)); if (std::abs (centsAt (n)) <= kGive + 0.01) top = std::max (top, size); else beyond = std::max (beyond, size * (n < kAbout ? 1.0 : std::max (1.0, under))); }
            if (beyond > top) return false;
        }
        return true;
    };
    int staysBudget = deep ? 28 : 12, iterBudget = deep ? 10000 : 27;
    for (int go = 0; go < kPasses * kMixes && staysBudget > 0 && iterBudget > 0; ++go)
    {
        const int passIdx = go / kMixes, nth = go % kMixes; const struct { Who who; double direct, under; bool even; } t { pass[passIdx].who, 1.0 + 0.2 * ((nth + 1) / 2) * (nth % 2 != 0 ? -1.0 : 1.0), pass[passIdx].under, pass[passIdx].even };
        if (best < kStep || (best < 1.0e8 && nth == 0 && go >= kMixes)) break;
        if ((t.who == kAndPartial && ! beside) || (t.who >= kFirst && ! (asked[0] && asked[1])) || ((! deep || t.who >= kFirst || (passIdx >= 2 && nth >= 5)) && nth > 0)) continue;
        for (const auto& way : order) for (double past = 2.0, met = 0.0; past > 0.0 && staysBudget > 0 && iterBudget > 0; past = met > 0.0 && past == 2.0 ? 2.0 / met : 0.0)
        {
            --iterBudget;
            double par[kEdges + kLook][3]; int count = 0; auto part = [] (const C& x, const C& y) { return x.real() * y.real() + x.imag() * y.imag(); };
            for (int q = 0; q < kEdges; ++q)
            {
                const int k = q / 2; if (! asked[k] || (t.who == kFirst && k == 1) || (t.who == kSecond && k == 0)) continue;
                const C& a = r[q][0][way[0]]; const C& b = r[q][1][way[1]]; const C& da = by[q][0][way[0]]; const C& db = by[q][1][way[1]]; const C u = past + t.direct * a + b, du = t.direct * da + db, v = a * (1.0 + b), dv = da * (1.0 + b) + a * db;
                const double sign = q % 2 == 0 ? 1.0 : -1.0; par[count][0] = sign * part (v, dv); par[count][1] = sign * (part (u, dv) + part (v, du)); par[count][2] = sign * part (u, du); ++count;
            }
            if (t.who == kAndPartial)
            {
                double size[1 + kLook][3]; for (int e = 0; e <= kLook; ++e) { static constexpr int steps[3] { 0, -1, 1 }; const int apart = steps[way[0]] - steps[way[1]]; const C& a = around[e][0][e == 0 ? 2 + apart : 2]; const C& b = around[e][1][e == 0 ? 2 : 2 - apart]; const C u = past + t.direct * a + b, v = a * (1.0 + b); size[e][0] = std::norm (v); size[e][1] = 2.0 * part (u, v); size[e][2] = std::norm (u); }
                for (int e = 1; e <= kLook; ++e, ++count) for (int q = 0; q < 3; ++q) par[count][q] = size[0][q] - t.under * size[e][q];
            }
            const double cost = 0.05 * ((way[0] != 0 ? 1.0 : 0.0) + (way[1] != 0 ? 1.0 : 0.0));
            auto attempt = [&, mix = t.direct] (double k)
            {
                if (staysBudget <= 0) return;
                double price = cost + std::abs (k - kCoupled); if (! (price < best) || k < kCoupled - 1.0 || k > kCoupled + 1.0) return;
                for (int n = 0; n < count; ++n) if (par[n][0] * k * k + par[n][1] * k + par[n][2] < -1.0e-9 * (std::abs (par[n][0] * k * k) + std::abs (par[n][1] * k) + std::abs (par[n][2]))) return;
                double gain = 1.0;
                if (t.even && ! (k == kCoupled && mix == 1.0 && way[0] == 0 && way[1] == 0))
                {
                    double a = 0.0, b = 0.0, e = -loud; for (int n = 0; n < 2; ++n) if (asked[n]) { const C& f1 = on[n][0][way[0]]; const C& f2 = on[n][1][way[1]]; const C w = (mix + k) * f1 + f2 * (1.0 + k * f1); a += weight[n] * std::norm (w); b += 2.0 * weight[n] * w.real(); e += 4.0 * weight[n]; }
                    const double under = b * b - a * e; if (under < 0.0 || a <= 0.0) return; gain = (std::sqrt (under) - b) / a; if (! (gain > 0.0 && gain <= kMostGain)) return; met = gain;
                    const double part = gain * std::abs (mix + k) / (1.0 + kCoupled); for (const double w : kNear) if (part > w || part * w < 1.0) price += kStep;
                    if (! (price < best)) return;
                    --staysBudget;
                    if (! stays (k, mix, 2.0 / gain, way, t.who, t.under > 1.01 ? 1.01 : 1.0)) return;      // the way past the combs is weaker now against them, so look once more
                }
                best = price; c[7] = k; c[13] = gain * (mix + k) - k; c[12] = gain; c[0] = len[0] * give[way[0]]; c[5] = len[1] * give[way[1]];
            };
            attempt (kCoupled);
            for (int n = 0; n < count && staysBudget > 0; ++n)
            {
                const double a = par[n][0], b = par[n][1], e = par[n][2], under = b * b - 4.0 * a * e; if (under < 0.0) continue;
                const double q = -0.5 * (b + (b < 0.0 ? -1.0 : 1.0) * std::sqrt (under)); if (std::abs (a) > 1.0e-30) attempt (q / a); if (std::abs (q) > 1.0e-30) attempt (e / q);
            }
            if (best < 0.2) break;
        }
    }
}

inline void make (Coefs& o, int kind, double oct, double res, double var, double key, double sr, double y = 0.5, const FormSet* form = nullptr, const PzSet* pz = nullptr) noexcept      // y and form: only "Formwandler" and "Doppelkamm"; y and pz: "Pol/Nullstelle"
{
    res = std::min (1.0, std::max (0.0, res)); var = std::min (1.0, std::max (0.0, var)); double* c = o.c; const bool mine = o.made == kind; o.made = kind;
    auto limited = [sr] (double f) { return std::min (0.45 * sr, std::max (16.0, f)); }; auto tanOf = [&] (double f) { return std::tan (kPi * limited (f) / sr); };
    const double f = kind == fkCombBright || kind == fkCombHollow || kind == fkCombDouble || kind == fkSampler || kind == fkRing ? 0.0 : std::exp2 (oct);
    switch (kind)
    {
        case fkNotch: { const double w = std::exp2 (var); c[0] = tanOf (f / w); c[1] = tanOf (f * w); c[2] = 2.0 * std::pow (0.025, res); break; }      // two notches, up to two octaves apart
        case fkBell:  { const double a = std::pow (10.0, 0.45 * res); c[0] = tanOf (f); c[1] = 0.125 * std::pow (26.0, var) / a; c[2] = c[1] * (a * a - 1.0); c[3] = std::pow (a, -0.5); break; }      // up to 18 dB, a part of it taken off the whole
        case fkLow24: case fkHigh24: case fkBand24: c[0] = tanOf (f); c[1] = 1.8478 * std::pow (0.6, res); c[2] = 0.7654 * std::pow (0.02, res); c[3] = 3.0 * var * var; c[4] = (1.0 + 0.4 * c[3]) * 1.6 * std::pow (c[2], 0.35); c[5] = 1.0 + 0.25 * c[3]; break;
        case fkMorph: c[0] = tanOf (f); c[1] = 1.41421356 * std::pow (0.015, res); c[2] = std::min (1.0, 2.0 - 2.0 * var); c[3] = std::min (1.0, 2.0 * var); break;
        case fkCombBright: case fkCombHollow:
        {
            const double hz = std::min (0.3 * sr, std::max (16.0, 440.0 * std::exp2 ((key + 48.0 * (var - 0.5) - 69.0) / 12.0)));
            c[1] = oct >= 14.25 ? 1.0 : std::max (0.02, 1.0 - std::exp (-2.0 * kPi * std::exp2 (oct) / sr)); c[3] = 1.0 - std::exp (-2.0 * kPi * 6.11 / sr);
            const double fb = std::min (0.9996, std::pow (10.0, -3.0 / (hz * 0.02 * std::pow (1000.0, res)))); c[0] = combDelay (hz, c[1], c[3], fb, sr, kind == fkCombHollow);      // rings for 20 ms to 20 s
            c[2] = kind == fkCombHollow ? -fb : fb; c[4] = std::pow (1.0 - fb * fb, 0.143); break;
        }
        case fkDiffusor: { const double w = 2.0 * kPi * limited (f) / sr, al = std::sin (w) / std::pow (6.0, res), a0 = 1.0 + al; c[0] = -2.0 * std::cos (w) / a0; c[1] = (1.0 - al) / a0; o.stages = 4 + (int) std::lround (44.0 * var); break; }
        case fkVowel:
        {
            const double v = 4.0 * var, q = 2.0 * std::pow (10.0, res); const int k = std::min (3, (int) v); const double t = v - k, shift = std::min (1.0, std::max (-1.0, oct - 9.965784284662087)), up = 1.134 * std::sqrt (q);
            for (int j = 0; j < 3; ++j) { using V = VowelData; c[j] = tanOf (V::F[k][j] * std::pow (V::F[k + 1][j] / V::F[k][j], t) * std::exp2 (shift)); c[3 + j] = up * (V::G[k][j] * (1.0 - t) + V::G[k + 1][j] * t); } c[6] = 1.0 / q; break;
        }
        case fkDiode: { const double pre = 0.5 * std::exp2 (5.0 * var), k = kDiodeSing * 1.2 * res; c[0] = tanOf (f) / kDiodePlace; c[1] = k; c[2] = pre * (1.0 + 0.3 * k); c[3] = std::sqrt (1.0 + 0.25 * pre * pre) / pre; break; }
        case fkPhaser: { const double t = tanOf (f); c[0] = (t - 1.0) / (t + 1.0); c[1] = 0.93 * res; c[2] = 1.0 - 0.5 * c[1]; o.stages = 2 * (1 + (int) std::lround (5.0 * var)); break; }
        case fkSampler:
        {
            const double u = std::min (1.0, std::max (0.0, (oct - 4.321928094887363) / 9.965784284662087)); c[0] = u >= 0.9999 ? 1.0 : 500.0 / sr * std::pow (sr / 500.0, u);
            c[1] = res <= 0.0 ? 0.0 : std::exp2 (-15.0 + 14.5 * res); c[2] = var * var; break;
        }
        case fkRing: c[0] = std::min (0.45, std::exp2 (oct + var * ((key - 60.0) / 12.0 - 1.9342)) / sr); c[1] = res; break;      // Var 1: 1 kHz stands for the note itself
        case fkLadder: case fkLadderClean:      // four stages of a transistor ladder. "Sauber" runs 24 dB lower, so the curve bends sixteen times less; there the loop stays just below singing, it would come back 24 dB louder
        {
            const bool clean = kind == fkLadderClean; const double pre = 0.5 * std::exp2 (5.0 * var) * (clean ? 0.0630957344480193 : 1.0), k = (clean ? 3.8 : 4.4) * res;
            c[0] = tanOf (f); c[1] = k; c[2] = pre * (1.0 + 0.3 * k); c[3] = std::sqrt (1.0 + 0.25 * pre * pre) / pre * (1.0 + k) / (1.0 + 0.3 * k); break;
        }
        case fkForm:
        {
            y = std::min (1.0, std::max (0.0, y)); const FormSet& s = form != nullptr ? *form : formSet (0);
            const double key4[4] { oct, res, var, y };
            if (mine && o.rate == sr && o.formPtr == &s && o.formVer == s.ver && std::equal (key4, key4 + 4, o.formKey)) break;
            std::copy (key4, key4 + 4, o.formKey); o.rate = sr; o.formPtr = &s; o.formVer = s.ver;
            const double w[4] { (1.0 - var) * (1.0 - y), var * (1.0 - y), (1.0 - var) * y, var * y }, shift = std::min (1.0, std::max (-1.0, oct - 9.965784284662087));
            double g[3], k[3], h[3], z[3], level = 1.0;
            for (int b = 0; b < 3; ++b)
            {
                double v[4]; for (int q = 0; q < 4; ++q) v[q] = w[0] * s.v[0][b][q] + w[1] * s.v[1][b][q] + w[2] * s.v[2][b][q] + w[3] * s.v[3][b][q];
                g[b] = tanOf (std::exp2 (v[0] + shift)); h[b] = tanOf (std::exp2 (v[2] + shift)); k[b] = std::max (1.0 / 60.0, std::exp2 (-v[1] - 2.0 * (res - 0.3))); z[b] = std::exp2 (-v[3]);
                const double far = h[b] / g[b]; c[4 * b] = g[b]; c[4 * b + 1] = k[b]; c[4 * b + 2] = z[b] * far - k[b]; c[4 * b + 3] = far * far - 1.0; level /= far * far;
            }
            c[12] = level * formLevel (g, k, h, z, sr); break;
        }
        case fkPz:      // H(s) = L (s^2 + wz/Qz s + wz^2) / (s^2 + wp/Qp s + wp^2), as an SVF with three ways out: straight, band, low
        {
            static const PzSet plain = pzSet (PzValues {}, 0); const PzSet& s = pz != nullptr ? *pz : plain;
            double v[kNumPzValues]; pzAt (s, var, std::min (1.0, std::max (0.0, y)), v); const double shift = oct - s.homeOct;
            const double g = tanOf (std::exp2 (v[pzPoleHz] + shift)), far = tanOf (std::exp2 (v[pzZeroHz] + shift)) / g;
            const double k = std::min (8.0, std::max (1.0 / 60.0, std::exp2 (-v[pzPoleQ] - 4.0 * (res - s.homeRes))));      // any g > 0 and k > 0 is stable, also while it moves
            const double level = std::pow (10.0, v[pzGain] / 20.0) / std::max (1.0, far * far);      // the higher of the two shelves stands at the level of the corner
            c[0] = g; c[1] = k; c[2] = level; c[3] = level * (std::exp2 (-v[pzZeroQ]) * far - k); c[4] = level * (far * far - 1.0); break;
        }
        case fkTint:      // one knob: closed low-pass at 0, nothing in the middle, high-pass at 1
        {
            const double a = std::max (0.0, 1.0 - 2.0 * var), b = std::max (0.0, 2.0 * var - 1.0); auto part = [] (double x) { x = std::min (1.0, x / 0.08); return x * x * (3.0 - 2.0 * x); };
            c[0] = tanOf (20000.0 * std::pow (0.004, a)); c[1] = part (a); c[2] = tanOf (20.0 * std::pow (500.0, b)); c[3] = part (b); c[4] = 1.41421356 * std::pow (0.08, res); break;
        }
        case fkInverter:      // the curve leans to one side and is nowhere steeper than 1, or low corners would sing by themselves. It takes away in proportion to the time between two samples
            c[0] = tanOf (f); c[1] = 1.41421356 * std::pow (0.028 / 1.41421356, res); c[2] = 0.35 * std::exp2 (2.5 * var); c[3] = 48000.0 / sr; break;
        case fkCombDouble:
        {
            const double low = std::min (0.3 * sr, std::max (24.0, 440.0 * std::exp2 ((key + 48.0 * (var - 0.5) - 69.0) / 12.0))), high = std::min (0.3 * sr, low * std::exp2 (2.0 * std::min (1.0, std::max (0.0, y)))), time = 0.02 * std::pow (1000.0, res);
            c[1] = oct >= 14.25 ? 1.0 : std::max (0.02, 1.0 - std::exp (-2.0 * kPi * std::exp2 (oct) / sr)); c[3] = 1.0 - std::exp (-2.0 * kPi * 0.008 * low / sr);      // follows the note: a fixed one would pull the partials of low combs apart
            auto back = [time] (double hz) { return std::min (0.9996, std::pow (10.0, -3.0 / (hz * time))); };
            const double asked[4] { low, high, c[1], res }; const bool same = mine && o.rate == sr && std::equal (asked, asked + 4, c + 8), deep = same || ! mine; if (same && o.stages == 2) break;      // stages: 0 never made, 1 made while something moved, 2 solved for good
            std::copy (asked, asked + 4, c + 8); o.rate = sr; o.stages = deep ? 2 : 1; c[2] = back (low); c[6] = back (high); c[0] = combDelay (low, c[1], c[3], c[2], sr, false); c[5] = combDelay (high, c[1], c[3], c[6], sr, false); c[4] = 0.70710678 * std::pow (1.0 - c[2] * c[2], 0.143); coupleCombs (c, low, high, sr, deep); break;
        }
        default: break;
    }
}

struct State
{
    double z[2 * 2 * kMaxStages] {}, phase = 0.0, last[2] {}, hold[2] {}; int now = 0, then = 0, combAt = 0, combFilled = 0; float fade = 1.0f; uint32_t rng = 1; bool fresh = true;
    void reset (uint32_t seed) noexcept { *this = {}; rng = seed * 2654435761u | 1u; }
};

// One stretch of a tick: l and r (r may be l: mono) from place `first` of the tick. comb: memory of size mask + 1 pairs.
class Runner
{
public:
    static constexpr int kMostRounds = 12; static constexpr double kEnough = 1.0e-4;
    static void run (int kind, State& s, const Coefs& a, const Coefs& b, float* comb, int mask, double sr, float* l, float* r, int first, int n) noexcept
    {
        Ramp c (a, b, first);
        D2 x[kRun]; for (int i = 0; i < n; ++i) x[i] = D2::of ((double) l[i], (double) r[i]);
        switch (kind)
        {
            case fkNotch:  svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { v = v - D2::all (q[2]) * band (z, q[0], q[2], v); return v - D2::all (q[2]) * band (z + 2, q[1], q[2], v); }); break;
            case fkBell:   svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { return D2::all (q[3]) * (v + D2::all (q[2]) * band (z, q[0], q[1], v)); }); break;
            case fkLow24:  svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { D2 lo; hot (z, q[0], q[1], q[3], v, lo); D2 out; hot (z + 2, q[0], q[2], q[3], lo, out); return out; }); break;
            case fkHigh24: svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { D2 lo; D2 bd = hot (z, q[0], q[1], q[3], v, lo); v = v - D2::all (q[1]) * bd - lo; bd = hot (z + 2, q[0], q[2], q[3], v, lo); return D2::all (q[5]) * (v - D2::all (q[2]) * bd - lo); }); break;
            case fkBand24: svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { D2 lo; v = D2::all (q[1]) * hot (z, q[0], q[1], q[3], v, lo); return D2::all (q[4]) * hot (z + 2, q[0], q[2], q[3], v, lo); }); break;
            case fkMorph:  svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { D2 lo; const D2 bd = both (z, q[0], q[1], v, lo); return D2::all (q[2]) * lo + D2::all (q[3]) * (v - D2::all (q[1]) * bd - lo); }); break;
            case fkCombBright: case fkCombHollow: combs (s, c, comb, mask, x, n); break;
            case fkDiffusor: chain (s, c, b.stages, sr, x, first, n, false); break;
            case fkPhaser:   chain (s, c, b.stages, sr, x, first, n, true); break;
            case fkVowel:  svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { D2 out = D2::all (0.05) * v; for (int j = 0; j < 3; ++j) { const double k = q[6] / (1.0 + 0.5 * j); out = out + D2::all (k * q[3 + j]) * band (z + 2 * j, q[j], k, v); } return out; }); break;
            case fkDiode:  diode (s, c, x, n); break;
            case fkSampler: sampler (s, c, x, n); break;
            case fkRing:   ring (s, c, x, n); break;
            case fkLadder: case fkLadderClean: ladder (s, c, x, n); break;
            case fkForm:   svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { for (int b = 0; b < 3; ++b, q += 4, z += 2) { D2 lo; const D2 bd = both (z, q[0], q[1], v, lo); v = v + D2::all (q[2]) * bd + D2::all (q[3]) * lo; } return D2::all (*q) * v; }); break;
            case fkTint:   svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { D2 lo; both (z, q[0], q[4], v, lo); v = v + D2::all (q[1]) * (lo - v); const D2 bd = both (z + 2, q[2], q[4], v, lo); return v - D2::all (q[3]) * (D2::all (q[4]) * bd + lo); }); break;
            case fkInverter: svfs (s, c, x, n, [] (const double* q, D2 v, D2* z)
            {
                D2 lo; both (z, q[0], q[1], v, lo); const D2 h = D2::all (q[2] * q[1]) * z[0], heat = h * h * (D2::all (0.1) + D2::all (0.06) * h / (D2::all (1.0) + h.abs())); z[0] = z[0] / (D2::all (1.0) + D2::all (q[3]) * heat); return lo;
            }); break;
            case fkCombDouble: twoCombs (s, c, comb, mask, x, n); break;
            case fkPz:     svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { D2 lo; const D2 bd = both (z, q[0], q[1], v, lo); return D2::all (q[2]) * v + D2::all (q[3]) * bd + D2::all (q[4]) * lo; }); break;
            default: break;
        }
        s.fresh = false;
        if (r != l) for (int i = 0; i < n; ++i) { l[i] = (float) x[i].low(); r[i] = (float) x[i].high(); } else for (int i = 0; i < n; ++i) l[i] = (float) x[i].low();
    }

private:
    // The coefficients of one sample after the other, each from its place in the tick: added up they would depend on where a block ends
    struct Ramp
    {
        double c[kCoefs], a[kCoefs], d[kCoefs]; int at; bool still;
        Ramp (const Coefs& from, const Coefs& to, int first) noexcept : at (first), still (std::equal (std::begin (from.c), std::end (from.c), std::begin (to.c)))
        {
            for (int k = 0; k < kCoefs; ++k) { a[k] = from.c[k]; d[k] = (to.c[k] - from.c[k]) * (1.0 / (double) kRun); c[k] = a[k] + d[k] * (double) first; }
        }
        double operator[] (int k) const noexcept { return c[k]; }
        void next() noexcept { if (still) return; const double t = (double) ++at; for (int k = 0; k < kCoefs; ++k) c[k] = a[k] + d[k] * t; }
    };
    // state variable filter, trapezoidal: band and low-pass
    static D2 both (D2* z, double g, double k, D2 x, D2& low) noexcept
    {
        const double a1 = 1.0 / (1.0 + g * (g + k)); const D2 G = D2::all (g), v3 = x - z[1], v1 = D2::all (a1) * (z[0] + G * v3), v2 = z[1] + G * v1;
        z[0] = v1 + v1 - z[0]; z[1] = v2 + v2 - z[1]; low = v2; return v1;
    }
    static D2 band (D2* z, double g, double k, D2 x) noexcept { D2 low; return both (z, g, k, x, low); }
    static D2 hot (D2* z, double g, double k, double heat, D2 x, D2& low) noexcept       // the band state runs into a soft limit
    {
        D2 v1 = both (z, g, k, x, low); if (heat <= 0.0) return v1;
        const D2 h = D2::all (heat) * z[0]; z[0] = z[0] / (D2::all (1.0) + h * h * D2::all (0.1)); return v1;
    }
    template <typename Fn> static void svfs (State& s, Ramp& c, D2* x, int n, Fn f) noexcept
    {
        D2 z[6]; for (int k = 0; k < 6; ++k) z[k] = D2::load (s.z + 2 * k);
        for (int i = 0; i < n; ++i) { x[i] = f (c.c, x[i], z); c.next(); }
        for (int k = 0; k < 6; ++k) z[k].store (s.z + 2 * k);
    }
    static void combs (State& s, Ramp& c, float* b, int mask, D2* x, int n) noexcept
    {
        D2 lp = D2::load (s.z), dc = D2::load (s.z + 2); int w = s.combAt, filled = s.combFilled;
        for (int i = 0; i < n; ++i)
        {
            const double D = std::min (c[0], (double) mask - 4.0); const int k = (int) D; const D2 q = D2::all (D - (double) k);
            auto at = [&] (int j) { return j <= filled ? D2::fromFloats (b + 2 * ((w - j) & mask)) : D2::all (0.0); };                       // what was not written since the note began is silence: nothing to clear
            const D2 y0 = at (k - 1), y1 = at (k), y2 = at (k + 1), y3 = at (k + 2), two = D2::all (2.0), three = D2::all (3.0);
            const D2 y = y1 + D2::all (0.5) * q * (y2 - y0 + q * (two * y0 - D2::all (5.0) * y1 + D2::all (4.0) * y2 - y3 + q * (three * (y1 - y2) + y3 - y0)));
            lp = lp + D2::all (c[1]) * (y - lp); dc = dc + D2::all (c[3]) * (lp - dc);
            const D2 o = x[i] + fastTanh (D2::all (c[2]) * (lp - dc)); o.toFloats (b + 2 * w); w = (w + 1) & mask; filled = std::min (filled + 1, mask); x[i] = D2::all (c[4]) * o; c.next();
        }
        lp.store (s.z); dc.store (s.z + 2); s.combAt = w; s.combFilled = filled;
    }
    // Two combs with half of the memory each. The second one hears a part of what rings in the first: one way only, so both keep their pitch whatever their distance
    static void twoCombs (State& s, Ramp& c, float* b, int mask, D2* x, int n) noexcept
    {
        const int half = (mask + 1) / 2, m = half - 1; D2 lp[2] { D2::load (s.z), D2::load (s.z + 4) }, dc[2] { D2::load (s.z + 2), D2::load (s.z + 6) }; int w = s.combAt & m, filled = std::min (s.combFilled, m);
        for (int i = 0; i < n; ++i)
        {
            auto line = [&] (int j2, double length, double back, D2 in)
            {
                float* mem = b + 2 * (j2 * half); const double D = std::min (length, (double) m - 4.0); const int k = (int) D; const D2 q = D2::all (D - (double) k); auto at = [&] (int j) { return j <= filled ? D2::fromFloats (mem + 2 * ((w - j) & m)) : D2::all (0.0); };
                const D2 y0 = at (k - 1), y1 = at (k), y2 = at (k + 1), y3 = at (k + 2), two = D2::all (2.0), three = D2::all (3.0);
                const D2 y = y1 + D2::all (0.5) * q * (y2 - y0 + q * (two * y0 - D2::all (5.0) * y1 + D2::all (4.0) * y2 - y3 + q * (three * (y1 - y2) + y3 - y0)));
                lp[j2] = lp[j2] + D2::all (c[1]) * (y - lp[j2]); dc[j2] = dc[j2] + D2::all (c[3]) * (lp[j2] - dc[j2]); const D2 ring = fastTanh (D2::all (back) * (lp[j2] - dc[j2])); (in + ring).toFloats (mem + 2 * w); return ring;
            };
            const D2 first = line (0, c[0], c[2], x[i]), in = x[i] + D2::all (c[7]) * first, second = line (1, c[5], c[6], D2::all (c[12]) * in); w = (w + 1) & m; filled = std::min (filled + 1, m); x[i] = D2::all (c[4]) * (x[i] + D2::all (c[13]) * first + in + second); c.next();
        }
        for (int k = 0; k < 2; ++k) { lp[k].store (s.z + 4 * k); dc[k].store (s.z + 4 * k + 2); } s.combAt = w; s.combFilled = filled;
    }
    // A step from one bent end of the curve to the other would swing back and forth for ever: it stops where the curve is steepest, and from there the way is short
    static D2 notAcross (D2 from, D2 by) noexcept { double a[2], b[2]; from.store (a); by.store (b); for (int k = 0; k < 2; ++k) a[k] = std::abs (a[k]) > 0.25 && a[k] * (a[k] + b[k]) < 0.0 ? 0.0 : a[k] + b[k]; return D2::load (a); }
    // Where the steps swing for ever (corner at the stop, driven hard, about one value in 300): one unknown is left, the end of the ladder, and the way back makes what it asks for fall with it.
    // So the answer lies between two bounds that close in from both sides
    static double stageAlone (double t, double g) noexcept
    {
        double lo = t - g, hi = t + g, y = std::min (hi, std::max (lo, t / (1.0 + g))); for (int n = 0; n < 40; ++n) { const double f = y + g * fastTanh (y) - t; (f < 0.0 ? lo : hi) = y; const double v = std::min (3.0, std::max (-3.0, y)), q = v * v, r = (9.0 - q) / (9.0 + 3.0 * q), by = f / (1.0 + g * r * r); y -= by; if (std::abs (by) < 1.0e-9) break; if (! (y > lo && y < hi)) y = 0.5 * (lo + hi); } return y;
    }
    static void ladderAlone (const D2* z, D2* y, D2 in, double g, double k) noexcept
    {
        double zz[4][2], yy[4][2], u[2]; for (int j = 0; j < 4; ++j) z[j].store (zz[j]); in.store (u);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto asks = [&] (double end) { double p = fastTanh (u[ch] - k * end); for (int j = 0; j < 4; ++j) { yy[j][ch] = stageAlone (zz[j][ch] + g * p, g); p = fastTanh (yy[j][ch]); } return yy[3][ch] - end; };
            double lo = zz[3][ch] - 2.0 * g, hi = zz[3][ch] + 2.0 * g, fl = asks (lo), fh = asks (hi); int side = 0;
            for (int n = 0; n < 60 && hi - lo > 1.0e-7; ++n)
            {
                double m = fl > fh ? lo + (hi - lo) * fl / (fl - fh) : 0.5 * (lo + hi); if (! (m > lo && m < hi) || n % 4 == 3) m = 0.5 * (lo + hi); const double f = asks (m); if (std::abs (f) < 1.0e-7) break;
                if (f > 0.0) { lo = m; fl = f; if (side == 1) fh *= 0.5; side = 1; } else { hi = m; fh = f; if (side == -1) fl *= 0.5; side = -1; }
            }
        }
        for (int j = 0; j < 4; ++j) y[j] = D2::load (yy[j]);
    }
    // Four stages with a curve each, solved by Newton's method for all four and the way back at once: the loop has no delay, so pitch and resonance hold up to the top. Two steps are enough up to 8 kHz,
    // above it and driven hard it takes more: it goes on until the last step was small (they shrink with their square), twelve at most.
    static void ladder (State& s, Ramp& c, D2* x, int n) noexcept
    {
        D2 z[4], y[4]; for (int k = 0; k < 4; ++k) { z[k] = D2::load (s.z + 2 * k); y[k] = D2::load (s.z + 8 + 2 * k); } const D2 one = D2::all (1.0), nine = D2::all (9.0), three = D2::all (3.0);
        auto bend = [&] (D2 v, D2& slope) { v = D2::clamp (v, -3.0, 3.0); const D2 q = v * v, below = one / (nine + three * q), r = (nine - q) * below; slope = r * r; return v * (nine + q * D2::all (1.0 / 3.0)) * below; };      // fastTanh and its slope
        for (int i = 0; i < n; ++i)
        {
            const D2 g = D2::all (c[0]), k = D2::all (c[1]), in = D2::all (c[2]) * x[i];
            bool done = false; for (int round = 0; round < kMostRounds; ++round)
            {
                D2 su, sl[4], t[4]; const D2 tu = bend (in - k * y[3], su); for (int j = 0; j < 4; ++j) t[j] = bend (y[j], sl[j]);
                D2 a = D2::all (0.0) - k * su * g, b = D2::all (0.0), before = tu, step[4], lean[4];      // step = b + a * (step of the last stage)
                for (int j = 0; j < 4; ++j)
                {
                    const D2 under = one / (one + g * sl[j]), miss = z[j] + g * (before - t[j]) - y[j]; b = (miss + b) * under; a = a * under; step[j] = b; lean[j] = a; before = t[j]; b = b * g * sl[j]; a = a * g * sl[j];
                }
                const D2 last = step[3] / (one - lean[3]); double most = 0.0; bool bad = false;
                for (int j = 0; j < 4; ++j)
                {
                    step[j] = step[j] + lean[j] * last; const D2 d = step[j].abs();
                    if (! std::isfinite (d.low()) || ! std::isfinite (d.high())) { bad = true; break; }
                    most = std::max (most, std::max (d.low(), d.high()));
                }
                if (bad) { done = false; break; }
                if (most > 0.5) for (int j = 0; j < 4; ++j) y[j] = notAcross (y[j], step[j]); else for (int j = 0; j < 4; ++j) y[j] = y[j] + step[j];
                if (! (most > kEnough)) { done = true; break; }
            }
            if (! done) ladderAlone (z, y, in, c[0], c[1]);
            for (int j = 0; j < 4; ++j)
            {
                if (! std::isfinite (y[j].low()) || ! std::isfinite (y[j].high()) || ! std::isfinite (z[j].low()) || ! std::isfinite (z[j].high())) { y[j] = D2::all (0.0); z[j] = D2::all (0.0); }
                else z[j] = y[j] + y[j] - z[j];
            }
            x[i] = D2::all (c[3]) * y[3]; c.next();
        }
        for (int k = 0; k < 4; ++k) { z[k].store (s.z + 2 * k); y[k].store (s.z + 8 + 2 * k); }
    }
    // Diffusor (all-passes of the second order) and phaser (first order, with feedback): another number of stages fades in over 5 ms
    static void chain (State& s, Ramp& c, int want, double sr, D2* x, int first, int n, bool phaser) noexcept
    {
        if (s.fresh) { s.now = s.then = want; s.fade = 1.0f; }
        else if (first == 0 && s.fade >= 1.0f && want != s.then) { s.now = s.then; s.then = want; s.fade = 0.0f; for (int k = 4 * s.now; k < 4 * s.then; ++k) s.z[k] = 0.0; }
        const float inc = (float) (1.0 / (0.005 * sr)); D2 fb = D2::load (s.last);
        for (int i = 0; i < n; ++i)
        {
            const bool fades = s.fade < 1.0f; const int few = fades ? std::min (s.now, s.then) : s.then, many = fades ? std::max (s.now, s.then) : s.then;
            const D2 in = phaser ? x[i] + fastTanh (D2::all (c[1]) * fb) : x[i], a1 = D2::all (c[0]), a2 = D2::all (c[1]); D2 y = in, mid = in; double* z = s.z;
            for (int k = 0; k < many; ++k, z += 4)
            {
                const D2 z1 = D2::load (z);
                if (phaser) { const D2 o = a1 * y + z1; (y - a1 * o).store (z); y = o; }
                else { const D2 z2 = D2::load (z + 2), o = a2 * y + z1; (a1 * (y - o) + z2).store (z); (y - a2 * o).store (z + 2); y = o; }
                if (k + 1 == few) mid = y;
            }
            if (fades) { const D2 t = D2::all ((double) s.fade); const D2 from = s.now == few ? mid : y, to = s.then == few ? mid : y; y = from + t * (to - from); s.fade = std::min (1.0f, s.fade + inc); }
            if (phaser) { fb = y; x[i] = D2::all (0.5 * c[2]) * (in + y); } else x[i] = y;
            c.next();
        }
        fb.store (s.last);
    }
    // Four one-pole stages that load each other, as diodes in a row do; solved without a delay in the loop
    static void diode (State& s, Ramp& c, D2* x, int n) noexcept
    {
        D2 z[4]; for (int k = 0; k < 4; ++k) z[k] = D2::load (s.z + 2 * k); double g = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, q1 = 0, q2 = 0, q3 = 0, q4 = 0, loop = 0;
        for (int i = 0; i < n; ++i)
        {
            if (i == 0 || ! c.still) { g = c[0]; q4 = 1.0 / (1.0 + g); b4 = g * q4; q3 = 1.0 / (1.0 + 2.0 * g - g * b4); b3 = g * q3; q2 = 1.0 / (1.0 + 2.0 * g - g * b3); b2 = g * q2; q1 = 1.0 / (1.0 + 2.0 * g - g * b2); b1 = g * q1; const double b = b1 * b2 * b3 * b4; loop = 1.0 / (1.0 + c[1] * b); }
            const D2 G = D2::all (g), a4 = z[3] * D2::all (q4), a3 = (z[2] + G * a4) * D2::all (q3), a2 = (z[1] + G * a3) * D2::all (q2), a1 = (z[0] + G * a2) * D2::all (q1);
            const D2 rest = a4 + D2::all (b4) * (a3 + D2::all (b3) * (a2 + D2::all (b2) * a1)), in = D2::all (c[2]) * x[i];
            const D2 u = fastTanh ((in - D2::all (c[1]) * rest) * D2::all (loop));                                                              // the saturation sits in the loop
            const D2 y1 = a1 + D2::all (b1) * u, y2 = a2 + D2::all (b2) * y1, y3 = a3 + D2::all (b3) * y2, y4 = a4 + D2::all (b4) * y3;
            z[0] = y1 + y1 - z[0]; z[1] = y2 + y2 - z[1]; z[2] = y3 + y3 - z[2]; z[3] = y4 + y4 - z[3]; x[i] = D2::all (c[3] * (1.0 + c[1]) / (1.0 + 0.3 * c[1])) * y4; c.next();
        }
        for (int k = 0; k < 4; ++k) z[k].store (s.z + 2 * k);
    }
    static void sampler (State& s, Ramp& c, D2* x, int n) noexcept
    {
        D2 last = D2::load (s.last), hold = D2::load (s.hold); if (s.fresh) s.phase = 1.0;
        for (int i = 0; i < n; ++i)
        {
            s.phase += c[0];
            if (s.phase >= 1.0)
            {
                s.phase = std::min (s.phase - 1.0, 0.999999); const D2 t = D2::all (std::min (1.0, s.phase / c[0])); hold = x[i] + t * (last - x[i]);      // the value where the clock ticks, between two samples
                if (c[2] > 0.0) { s.rng ^= s.rng << 13; s.rng ^= s.rng >> 17; s.rng ^= s.rng << 5; s.phase -= c[2] * (double) (s.rng >> 8) / 16777216.0; }
            }
            last = x[i];
            if (c[1] > 1.0e-6) { const D2 q = ((hold / D2::all (c[1])).abs() + D2::all (0.5)).atMost (D2::all (1.0e9)); x[i] = q.whole().withSignOf (hold) * D2::all (c[1]); }
            else x[i] = hold;
            c.next();
        }
        last.store (s.last); hold.store (s.hold);
    }
    static void ring (State& s, Ramp& c, D2* x, int n) noexcept
    {
        for (int i = 0; i < n; ++i) { x[i] = x[i] * D2::all (1.0 - c[1] + 1.41421356 * c[1] * std::sin (2.0 * kPi * s.phase)); s.phase += c[0]; s.phase -= std::floor (s.phase); c.next(); }
    }
};

// Answer of a kind to a small steady tone: for the picture, and for the tests to compare with. The sampler and the ring have none (they make new tones).
inline std::complex<double> answer (int kind, const Coefs& o, double hz, double sr) noexcept
{
    using C = std::complex<double>; const double* c = o.c; const double om = 2.0 * kPi * hz / sr, t = std::tan (0.5 * om); const C j (0.0, 1.0), one (1.0, 0.0), zi = std::polar (1.0, -om);
    auto den = [&] (double g, double k) { const double w = t / g; return C (1.0 - w * w, k * w); }; auto bnd = [&] (double g, double k) { return j * (t / g) / den (g, k); };
    switch (kind)
    {
        case fkNotch: return (one - c[2] * bnd (c[0], c[2])) * (one - c[2] * bnd (c[1], c[2]));
        case fkBell:  return c[3] * (one + c[2] * bnd (c[0], c[1]));
        case fkLow24: return one / (den (c[0], c[1]) * den (c[0], c[2]));
        case fkHigh24: { const double w = t / c[0]; return C (c[5] * w * w * w * w, 0.0) / (den (c[0], c[1]) * den (c[0], c[2])); }
        case fkBand24: return c[1] * c[4] * bnd (c[0], c[1]) * bnd (c[0], c[2]);
        case fkMorph: { const double w = t / c[0]; return C (c[2] - c[3] * w * w, 0.0) / den (c[0], c[1]); }
        case fkCombBright: case fkCombHollow: { const C lp = c[1] / (one - (1.0 - c[1]) * zi), hp = (1.0 - c[3]) * (one - zi) / (one - (1.0 - c[3]) * zi); return c[4] / (one - c[2] * std::polar (1.0, -om * c[0]) * lp * hp); }
        case fkDiffusor: { const C a = (c[1] + c[0] * zi + zi * zi) / (one + c[0] * zi + c[1] * zi * zi); return std::pow (a, o.stages); }
        case fkPhaser: { const C a = std::pow ((c[0] + zi) / (one + c[0] * zi), o.stages), in = one / (one - c[1] * zi * a); return 0.5 * c[2] * in * (one + a); }
        case fkVowel: { C y = 0.05; for (int i = 0; i < 3; ++i) { const double k = c[6] / (1.0 + 0.5 * i); y += k * c[3 + i] * bnd (c[i], k); } return y; }
        case fkDiode: { const C w = j * (t / c[0]), y4 = one / (one + w), y3 = one / (2.0 + w - y4), y2 = one / (2.0 + w - y3), y1 = one / (2.0 + w - y2), h = y1 * y2 * y3 * y4; return c[2] * c[3] * (1.0 + c[1]) / (1.0 + 0.3 * c[1]) * h / (one + c[1] * h); }
        case fkLadder: case fkLadderClean: { const C w = one + j * (t / c[0]), q = w * w; return c[2] * c[3] / (q * q + c[1]); }
        case fkForm: { C y = c[12]; for (int b = 0; b < 3; ++b) { const double w = t / c[4 * b]; y *= one + (c[4 * b + 2] * j * w + c[4 * b + 3]) / den (c[4 * b], c[4 * b + 1]); } return y; }
        case fkTint: { const C lo = one / den (c[0], c[4]); const double w = t / c[2]; const C hi = C (-w * w, 0.0) / den (c[2], c[4]); return (one + c[1] * (lo - one)) * (one + c[3] * (hi - one)); }
        case fkInverter: return one / den (c[0], c[1]);
        case fkPz: return c[2] + c[3] * bnd (c[0], c[1]) + c[4] / den (c[0], c[1]);
        case fkCombDouble:
        {
            const C lp = c[1] / (one - (1.0 - c[1]) * zi), hp = (1.0 - c[3]) * (one - zi) / (one - (1.0 - c[3]) * zi); auto ring = [&] (double length, double back) { const C l = back * std::polar (1.0, -om * length) * lp * hp; return l / (one - l); };
            const C first = ring (c[0], c[2]), in = one + c[7] * first; return c[4] * (one + c[13] * first + in * (one + c[12] * ring (c[5], c[6])));
        }
        default: return one;
    }
}
// Delay in seconds, for the picture of the diffusor
inline double lateness (const Coefs& o, double hz, double sr) noexcept { Coefs one = o; one.stages = 1; const double h = 0.001 * hz; return (double) o.stages * std::arg (answer (fkDiffusor, one, hz - h, sr) / answer (fkDiffusor, one, hz + h, sr)) / (4.0 * kPi * h); }
}
