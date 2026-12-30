#pragma once
// Sources of movement of the order "Hybrid 4" (docs/Hybrid-Plan.md, section 7): chaos (Lorenz, Roessler), the drawn path, the formula as an LFO; and what the matrix does with a value on its way
// (bend, map) and with a curve whose point is moved. Pure functions of their arguments, no JUCE. What allocates or searches an arc length says so: never the audio thread.
#include "Motion.h"
#include "PlayParams.h"
#include <array>
#include <memory>
#include <vector>

namespace wts::moves
{
// ------------------------------------------------ chaos
// Both systems are counted in turns: Roessler needs 6.0 units of time for one, Lorenz 0.96 (measured; docs/Messung-Hybrid-4.md). Runge-Kutta of the fourth order, steps of 0.01 units at most.
// Chaos magnifies rounding: the same on one machine, block size after block size, never between two compilers.
inline constexpr double kTurn[kNumChaosKinds] { 0.96, 6.0 }, kChaosStep = 0.01;
struct Orbit
{
    double x = 0.0, y = 0.0, z = 0.0;
    static Orbit slope (int kind, const Orbit& p) noexcept
    {
        if (kind == ckRoessler) return { -p.y - p.z, p.x + 0.2 * p.y, 0.2 + p.z * (p.x - 5.7) };
        return { 10.0 * (p.y - p.x), p.x * (28.0 - p.z) - p.y, p.x * p.y - (8.0 / 3.0) * p.z };
    }
    void step (int kind, double h) noexcept
    {
        auto at = [this] (const Orbit& k, double f) { return Orbit { x + f * k.x, y + f * k.y, z + f * k.z }; };
        const Orbit a = slope (kind, *this), b = slope (kind, at (a, 0.5 * h)), c = slope (kind, at (b, 0.5 * h)), d = slope (kind, at (c, h)); const double s = h / 6.0;
        x += s * (a.x + 2.0 * (b.x + c.x) + d.x); y += s * (a.y + 2.0 * (b.y + c.y) + d.y); z += s * (a.z + 2.0 * (b.z + c.z) + d.z);
    }
    void run (int kind, double units) noexcept { const int n = std::max (1, (int) std::ceil (units / kChaosStep - 1.0e-9)); const double h = units / (double) n; for (int k = 0; k < n; ++k) step (kind, h); }
    float outX (int kind) const noexcept { return unit (kind == ckRoessler ? (x - 1.16) / 10.5 : x / 19.5); }
    float outY (int kind) const noexcept { return unit (kind == ckRoessler ? (y + 1.48) / 9.5 : y / 26.5); }
    static float unit (double v) noexcept { return (float) std::min (1.0, std::max (-1.0, v)); }
};
// Places on the attractors, a few turns apart from each other: a note starts on one of them, a little beside it. Made once, before anything sounds.
struct OrbitStarts
{
    static constexpr int kPlaces = 64; Orbit at[kNumChaosKinds][kPlaces];
    OrbitStarts() { for (int k = 0; k < kNumChaosKinds; ++k) { Orbit p { 1.0, 1.0, k == ckLorenz ? 20.0 : 0.5 }; p.run (k, 40.0 * kTurn[k]); for (auto& s : at[k]) { p.run (k, 2.37 * kTurn[k]); s = p; } } }
    static uint32_t mix (uint32_t x) noexcept { x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; return x ^ (x >> 16); }
    Orbit start (int kind, uint32_t note, uint32_t which) const noexcept      // note 0: the shared one
    {
        const uint32_t h = mix (note * 0x9E3779B1u + which * 0x85EBCA77u + 17u); Orbit p = at[kind][h & (kPlaces - 1)]; p.x += 0.4 * ((double) (h >> 8) / 16777216.0 - 0.5); return p;
    }
};

// ------------------------------------------------ the drawn path
struct Drawing      // points in a square from -1 to 1; bend of the piece that starts at a point
{
    int n = 4; bool closed = true; float x[kPathPoints] {}, y[kPathPoints] {}, b[kPathPoints] {};
    bool operator== (const Drawing& o) const noexcept { if (n != o.n || closed != o.closed) return false; for (int k = 0; k < n; ++k) if (x[k] != o.x[k] || y[k] != o.y[k] || b[k] != o.b[k]) return false; return true; }
    static Drawing work (int form)
    {
        Drawing d; auto put = [&d] (std::initializer_list<std::array<float, 3>> p, bool closed) { d.n = 0; d.closed = closed; for (auto& q : p) { d.x[d.n] = q[0]; d.y[d.n] = q[1]; d.b[d.n++] = q[2]; } };
        switch (form)
        {
            case pfTriangle: put ({ { 0, 1, 0 }, { 0.866f, -0.5f, 0 }, { -0.866f, -0.5f, 0 } }, true); break;
            case pfStar: d.n = 10; d.closed = true; for (int k = 0; k < 10; ++k) { const double a = 0.62831853071795865 * k, r = k % 2 == 0 ? 1.0 : 0.42; d.x[k] = (float) (r * std::sin (a)); d.y[k] = (float) (r * std::cos (a)); } break;
            case pfZigzag: d.n = 8; d.closed = false; for (int k = 0; k < 8; ++k) { d.x[k] = -1.0f + 2.0f * (float) k / 7.0f; d.y[k] = k % 2 == 0 ? -1.0f : 1.0f; } break;
            default: break;
        }
        return d;
    }
};
// The line as 513 places at equal distances: the point moves at an even speed, however the line is drawn
struct Path
{
    static constexpr int kPieces = 512; std::array<float, kPieces + 1> x {}, y {}; bool closed = true;
    void at (double pos, bool once, float& ox, float& oy) const noexcept      // pos: passes along the line. An open line is run there and, in the next pass, back
    {
        double u; if (once) u = std::min (1.0, std::max (0.0, pos)); else if (closed) u = fracOf (pos); else { const double t = 2.0 * fracOf (0.5 * pos); u = t <= 1.0 ? t : 2.0 - t; }
        const double q = u * kPieces; const int k = std::min (kPieces - 1, (int) q); const float f = (float) (q - (double) k); ox = x[(size_t) k] + (x[(size_t) k + 1] - x[(size_t) k]) * f; oy = y[(size_t) k] + (y[(size_t) k + 1] - y[(size_t) k]) * f;
    }
    // Measures and divides the line. Never the audio thread
    static Path of (int form, const Drawing& own)
    {
        std::vector<double> px, py; auto add = [&] (double a, double c) { px.push_back (std::min (1.0, std::max (-1.0, a))); py.push_back (std::min (1.0, std::max (-1.0, c))); }; constexpr double turn = 6.283185307179586; Path r; constexpr int fine = 4096;
        if (form == pfCircle) for (int k = 0; k <= fine; ++k) add (std::sin (turn * k / fine), std::cos (turn * k / fine));
        else if (form == pfEight) for (int k = 0; k <= fine; ++k) add (std::sin (turn * k / fine), std::sin (2.0 * turn * k / fine));
        else if (form == pfSpiral) { r.closed = false; for (int k = 0; k <= fine; ++k) { const double t = (double) k / fine; add (t * std::sin (3.0 * turn * t), t * std::cos (3.0 * turn * t)); } }
        else
        {
            const Drawing d = form == pfOwn ? own : Drawing::work (form); const int n = std::max (2, std::min (d.n, kPathPoints)), pieces = d.closed ? n : n - 1; r.closed = d.closed; add (d.x[0], d.y[0]);
            for (int k = 0; k < pieces; ++k)
            {
                const double ax = d.x[k], ay = d.y[k], bx = d.x[(k + 1) % n], by = d.y[(k + 1) % n], c = std::min (1.0f, std::max (-1.0f, d.b[k])); const double mx = 0.5 * (ax + bx) - c * (by - ay), my = 0.5 * (ay + by) + c * (bx - ax);
                for (int j = 1; j <= 256; ++j) { const double t = j / 256.0, s = 1.0 - t; add (s * s * ax + 2.0 * s * t * mx + t * t * bx, s * s * ay + 2.0 * s * t * my + t * t * by); }
            }
        }
        std::vector<double> len (px.size(), 0.0); for (size_t k = 1; k < px.size(); ++k) len[k] = len[k - 1] + std::hypot (px[k] - px[k - 1], py[k] - py[k - 1]);
        const double all = len.back(); size_t j = 1;
        for (int k = 0; k <= kPieces; ++k)
        {
            if (! (all > 1.0e-9)) { r.x[(size_t) k] = (float) px[0]; r.y[(size_t) k] = (float) py[0]; continue; }      // every point on the same spot: it stands still
            const double want = all * k / kPieces; while (j + 1 < len.size() && len[j] < want) ++j; const double step = len[j] - len[j - 1], f = step > 0.0 ? std::min (1.0, std::max (0.0, (want - len[j - 1]) / step)) : 1.0;
            r.x[(size_t) k] = (float) (px[j - 1] + (px[j] - px[j - 1]) * f); r.y[(size_t) k] = (float) (py[j - 1] + (py[j] - py[j - 1]) * f);
        }
        return r;
    }
};

// ------------------------------------------------ an own wavetable as an LFO: 64 pictures of 256 values, one picture per turn
struct Pictures
{
    static constexpr int kCount = 64, kPoints = 256; std::vector<float> v;
    static std::shared_ptr<const Pictures> of (const std::vector<float>& frames, int frameSize)      // frames: 64 x frameSize. The strongest place of all pictures becomes 1. Never the audio thread
    {
        auto p = std::make_shared<Pictures>(); p->v.assign ((size_t) (kCount * kPoints), 0.0f); const int each = frameSize / kPoints; if (each < 1 || (int) frames.size() < kCount * frameSize) return p; float top = 0.0f;
        for (int f = 0; f < kCount; ++f) for (int i = 0; i < kPoints; ++i) { float s = 0.0f; for (int j = 0; j < each; ++j) s += frames[(size_t) (f * frameSize + i * each + j)]; p->v[(size_t) (f * kPoints + i)] = s / (float) each; top = std::max (top, std::abs (s / (float) each)); }
        if (top > 1.0e-6f) for (float& x : p->v) x /= top; return p;
    }
    float at (double q) const noexcept      // q: turns, may be negative
    {
        const double c = std::floor (q), t = (q - c) * kPoints; const int f = wrapStep ((long long) c, kCount), i = std::min (kPoints - 1, (int) t); const float* const w = v.data() + f * kPoints, k = (float) (t - (double) i); return w[i] + (w[(i + 1) % kPoints] - w[i]) * k;
    }
};
// Modulation bound to single points of the two drawn curves (not matrix connections). The message thread resolves the bindings to point indices; here they are plain numbers.
inline constexpr int kMaxPointMods = 32;      // one for every bound point and axis
enum PointAxis { paX = 0, paY = 1, paBend = 2 };
struct PointMod { uint8_t curve = 0, point = 0, axis = 0, src = 0; float depth = 0.0f; bool operator== (const PointMod&) const = default; };
struct PointMods { int n = 0; PointMod m[kMaxPointMods] {}; bool operator== (const PointMods&) const = default; };
struct PointShift { float x[kCurvePoints] {}, y[kCurvePoints] {}, bend[kCurvePoints] {}; bool moved = false; };

struct Set { Path path; std::shared_ptr<const Pictures> own[kNumLfoTables]; std::shared_ptr<const std::array<float, 128>> tuning; PointMods points {}; };      // what the background makes for the audio thread
inline float newLfo (int shape, double pos, float phase, bool once, uint32_t seed, const Set& set) noexcept      // shape: NewLfoShape; an empty place is a sine
{
    if (shape < nlOwn1 || shape >= kNumNewLfoShapes) return lfoValue (shape < nlOwn1 ? shape : 0, pos, phase, once, seed);
    const auto* p = set.own[shape - nlOwn1].get(); if (p == nullptr) return lfoValue (0, pos, phase, once, seed);
    return p->at ((once ? std::min (0.9999999, pos) : pos) + (double) phase);
}

// ------------------------------------------------ tuning
// Semitones of a key in one of the tunings of the house. The root keeps the pitch it always had, the other keys move towards their ratios with it. Own scales: a table made in the background (Set::tuning).
inline float tuned (int note, int tuning, int root) noexcept
{
    static constexpr float cents[kNumTunings][12] {
        {},
        { 0.0f, 11.731f, 3.910f, 15.641f, -13.686f, -1.955f, -9.776f, 1.955f, 13.686f, -15.641f, -3.910f, -11.731f },        // just major: 16/15 9/8 6/5 5/4 4/3 45/32 3/2 8/5 5/3 16/9 15/8
        { 0.0f, 11.731f, 3.910f, 15.641f, -13.686f, -1.955f, -9.776f, 1.955f, 13.686f, -15.641f, 17.596f, -11.731f },        // just minor: the same with the minor seventh 9/5
        { 0.0f, -9.775f, 3.910f, -5.865f, 7.820f, -1.955f, 11.730f, 1.955f, -7.820f, 5.865f, -3.910f, 9.775f },              // Pythagorean: pure fifths from -5 to +6
        { 0.0f, 17.108f, -6.843f, 10.265f, -13.686f, 3.421f, -20.529f, -3.421f, 13.686f, -10.265f, 6.843f, -17.108f } };     // quarter-comma meantone: pure major thirds
    if (tuning <= tnEqual || tuning >= tnOwn) return (float) note; return (float) note + 0.01f * cents[tuning][((note - root) % 12 + 12) % 12];
}

// ------------------------------------------------ on the way through a connection
inline float bent (float x, float b, bool twoSided) noexcept      // two-sided values keep their sign and their zero; beyond 1 (the keys far up) it goes on straight
{
    if (std::abs (b) < 1.0e-3f) return x;
    const float a = twoSided ? std::abs (x) : std::max (0.0f, x), in = std::min (1.0f, a), y = CurveShape::bendOf (in, b) + (a - in); return x < 0.0f ? -y : y;
}
inline float mapped (int kind, float x, bool twoSided, const CurveShape& c1, const CurveShape& c2) noexcept
{
    const float t = std::min (1.0f, std::max (0.0f, twoSided ? 0.5f + 0.5f * x : x)); auto back = [twoSided] (float y) { return twoSided ? 2.0f * y - 1.0f : y; };
    auto steps = [&] (int n) { return back (std::min ((float) (n - 1), std::floor (t * (float) n)) / (float) (n - 1)); };
    switch (kind)
    {
        case smCurve1: return c1.at (t);
        case smCurve2: return c2.at (t);
        case smSteps3: return steps (3);
        case smSteps4: return steps (4);
        case smSteps8: return steps (8);
        case smGate:   return back (t > 0.5f ? 1.0f : 0.0f);
        case smReverse: return back (1.0f - t);
        default: return x;
    }
}
// A curve whose point `point` (from 1) is moved. The first and the last one only move up and down. A point that runs past its neighbour melts with it in the middle: running maximum from the left, running
// minimum from the right, their mean. Without a crossing the curve is exactly what it was.
inline CurveShape moved (const CurveShape& c, int point, float dx, float dy) noexcept
{
    const int n = c.count(), i = point - 1; if (i < 0 || i >= n) return c; CurveShape r = c; for (int k = 0; k < n; ++k) r.x[k] = c.xAt (k);
    r.y[i] = std::min (1.0f, std::max (-1.0f, c.y[i] + dy)); if (i == 0 || i == n - 1 || dx == 0.0f) return r;
    r.x[i] = std::min (1.0f, std::max (0.0f, r.x[i] + dx)); float up[kCurvePoints], down[kCurvePoints]; up[0] = r.x[0]; for (int k = 1; k < n; ++k) up[k] = std::max (up[k - 1], r.x[k]); down[n - 1] = r.x[n - 1]; for (int k = n - 1; k-- > 0;) down[k] = std::min (down[k + 1], r.x[k]);
    for (int k = 0; k < n; ++k) r.x[k] = up[k] == down[k] ? up[k] : 0.5f * (up[k] + down[k]); return r;
}
inline constexpr float kPointX = 0.5f, kPointY = 1.0f, kPointBend = 1.0f;      // reach of a point at depth 1

// The curve with every point pushed. x goes through the same symmetric projection as `moved`: the order of the points holds without sorting, so y and bend stay with their point when two cross.
inline CurveShape shifted (const CurveShape& c, const PointShift& s) noexcept
{
    const int n = c.count(); CurveShape r = c;
    for (int k = 0; k < n; ++k)
    {
        r.x[k] = k == 0 ? 0.0f : k == n - 1 ? 1.0f : std::min (1.0f, std::max (0.0f, c.xAt (k) + s.x[k]));
        r.y[k] = std::min (1.0f, std::max (-1.0f, c.y[k] + s.y[k])); r.bend[k] = std::min (1.0f, std::max (-1.0f, c.bend[k] + s.bend[k]));
    }
    float up[kCurvePoints], down[kCurvePoints]; up[0] = r.x[0]; for (int k = 1; k < n; ++k) up[k] = std::max (up[k - 1], r.x[k]); down[n - 1] = r.x[n - 1]; for (int k = n - 1; k-- > 0;) down[k] = std::min (down[k + 1], r.x[k]);
    for (int k = 0; k < n; ++k) r.x[k] = up[k] == down[k] ? up[k] : 0.5f * (up[k] + down[k]); return r;
}

// "Klangkarten": eight fixed small deviations, voice k has card k mod 8, always the same. Cents, table position, octaves of the cutoff, factor on the decay times; and the card as a source of the matrix
struct Card { float cents, wt, cut, decay, source; };
inline constexpr Card kCards[8] { { 0.0f, 0.0f, 0.0f, 1.0f, 0.0f }, { 2.6f, -0.022f, 0.09f, 0.94f, 0.55f }, { -3.1f, 0.018f, -0.07f, 1.07f, -0.7f }, { 1.4f, 0.03f, -0.12f, 1.03f, 0.25f },
                                  { -1.7f, -0.03f, 0.12f, 0.91f, -0.35f }, { 4.0f, 0.01f, 0.05f, 1.09f, 1.0f }, { -4.0f, -0.012f, -0.1f, 0.96f, -1.0f }, { 0.8f, 0.024f, 0.07f, 1.05f, 0.8f } };
}
