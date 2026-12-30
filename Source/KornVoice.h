#pragma once
// Player of the source "Körner", one per synth voice: grains, tape or slices out of the sound itself (RawSound.h). Audio thread: no allocation, no lock, fixed size.
// Everything that sounds is a reader: a place in the sound, a step, a window that follows from its age alone. What decides something happens at a sample (a grain falls due, the tape
// reaches its turning point) or once per control tick (tick()), never per block. All places are whole numbers (32.32), so no way of cutting the blocks leads to another sum.
#include "KornParams.h"
#include "RawSound.h"
#include "SpectralVoice.h"
#include "Simd.h"
#include <cstdlib>

namespace wts::korn
{
inline constexpr int kGrains = 32, kGrainsAll = 256;      // per voice, in the whole engine

// Eight points of a windowed sinc at 512 places between two samples (nearest place, no interpolation: cheapest way that keeps 60 dB)
struct ReadTable
{
    alignas (16) float c[513][8];
    ReadTable() noexcept
    {
        auto i0 = [] (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; }; constexpr double pi = 3.14159265358979323846, cut = 0.8;
        for (int p = 0; p <= 512; ++p)
        {
            double h[8], sum = 0.0;
            for (int k = 0; k < 8; ++k) { const double x = k - 3 - p / 512.0, u = x / 4.0; h[k] = std::abs (u) >= 1.0 ? 0.0 : (std::abs (x) < 1.0e-12 ? cut : std::sin (pi * cut * x) / (pi * x)) * i0 (7.0 * std::sqrt (1.0 - u * u)); sum += h[k]; }
            for (int k = 0; k < 8; ++k) c[p][k] = (float) (h[k] / sum);
        }
    }
};
inline const ReadTable kReadTable;
inline float readAt (const float* d, int64_t pos) noexcept
{
    const float* s = d + (pos >> 32) - 3; const float* h = kReadTable.c[((uint32_t) pos >> 23) + (((uint32_t) pos >> 22) & 1u)];
    return (F4::load (s) * F4::load (h) + F4::load (s + 4) * F4::load (h + 4)).sum();
}

// What all voices share for one control tick. Values are the knobs; the matrix of a voice is added in tick().
struct Shared
{
    int mode = kmGrains, src = ksA, loop = tlOff, slices = 0; float pos = 0.15f, scan = 0.1f, sizeMs = 190.0f, dens = 26.0f, spray = 0.22f, ptch = 0.05f, oct = 0.2f, rev = 0.25f, width = 0.9f, shape = 0.0f, a = 0.0f, b = 1.0f, xfMs = 10.0f;
    double sr = 48000.0, syncSec = 0.0; int gridAt = -1;      // syncSec > 0: a grain falls on every line of the grid; gridAt: sample of this tick on which the next one lies, -1 = none
    const RawSound* sound[2] {}; const float* cuts[2] {}; int numCuts[2] {}; bool leaving[2] {};      // leaving: another sound waits for this place, everything that reads the old one ends within 5 ms
};
struct Moves { float pos = 0.0f, size = 0.0f, dens = 0.0f, spray = 0.0f; };      // matrix: position (parts of the length), size and density (octaves), spray

class Voice
{
public:
    void start (uint32_t seed) noexcept { clear(); rng = seed * 747796405u + 2891336453u; mode = -1; }
    void clear() noexcept { for (auto& q : r) q.left = 0; for (auto& l : lane) l = {}; count = 0; walked = 0; phase = due = 0; again = false; }
    void restart() noexcept { again = true; }         // the same voice plays its note anew: tape and slices begin at their beginning, a grain falls at once
    int grains() const noexcept { return count; }
    bool reads (int slot) const noexcept { for (auto& q : r) if (q.left > 0 && q.slot == slot) return true; return false; }
    // For the display: places of everything that sounds in one slot, as parts of the length
    int places (int slot, float* at, float* loud, int most) const noexcept
    {
        int n = 0; for (auto& q : r) if (q.left > 0 && q.slot == slot && n < most) { at[n] = (float) ((double) q.pos / kOne / (double) std::max (1, q.last)); loud[n++] = window (q); } return n;
    }

    // Once per control tick and when a note begins. hz: pitch with everything on it; shift: the same without the key (slices play at their own pitch); allowed: whether a new grain has a place.
    void tick (const Shared& s, const Moves& m, double hz, double shift, int note, bool allowed) noexcept
    {
        const bool slicing = s.mode == kmSlices, other = mode != s.mode || again || (slicing && note != key); const double was = pitch;
        fade = std::max (16, (int) (0.005 * s.sr)); mayStart = allowed; gridUsed = false; now = m; pitch = slicing ? shift : hz; if (slicing != (mode == kmSlices)) for (auto& q : r) q.mul *= was / pitch;      // what still ends keeps its speed
        for (int k = 0; k < 2; ++k)
        {
            if ((s.src == ksBoth || s.src == k) && ! s.leaving[k]) continue;
            for (auto& q : r) if (q.slot == k && (s.leaving[k] || q.tape)) letGo (q);
            lane[k] = {}; lane[k].waits = true;
        }
        if (other)
        {
            if (mode != s.mode || s.mode != kmGrains) for (auto& q : r) letGo (q);
            walked = 0; phase = due = 0; for (auto& l : lane) { l = {}; l.waits = true; } again = false;      // the first grain comes with the note
        }
        mode = s.mode; src = s.src; key = note; for (auto& q : r) if (q.left > 0) { q.step = stepOf (q); turnBack (q); }
        size = std::min (0.5, std::max (0.002, (double) s.sizeMs * 0.001 * std::exp2 ((double) m.size))); dens = std::min (200.0, std::max (0.25, (double) s.dens * std::exp2 ((double) m.dens))); spray = std::min (1.0f, std::max (0.0f, s.spray + m.spray));
        densStep = std::max<int64_t> (1, (int64_t) std::llround (dens / s.sr * (double) kDue)); scanStep = (int64_t) std::llround ((double) s.scan * kOne);
        if (mode != kmGrains) for (int k = 0; k < 2; ++k) if (s.src == ksBoth || s.src == k) followTape (s, k);
    }

    // Adds n samples of this tick (tickPos: place of the first one in it)
    void process (const Shared& s, float* l, float* rr, int n, int tickPos) noexcept
    {
        for (int i = 0; i < n;)
        {
            int m = n - i;
            if (mode == kmGrains)
            {
                const bool synced = s.syncSec > 0.0; int wait = m;
                if (due == 0) wait = 0; else if (synced) { if (! gridUsed && s.gridAt >= tickPos + i) wait = s.gridAt - tickPos - i; }      // due 0: the first one of the note
                else { const int64_t rest = due - phase; wait = rest <= 0 ? 0 : (int) std::min<int64_t> (m, (rest + densStep - 1) / densStep); }
                if (wait == 0) { if (s.gridAt == tickPos + i) gridUsed = true; grain (s); continue; }
                m = std::min (m, wait); run (l + i, rr + i, m); if (! synced) phase += densStep * m; walked += scanStep * m; i += m; continue;
            }
            for (int k = 0; k < 2; ++k) { int w = untilTurn (k); for (int tries = 0; w == 0 && tries < 4; ++tries) { turn (k); w = untilTurn (k); } m = std::min (m, std::max (1, w)); }
            run (l + i, rr + i, m); i += m;
        }
        count = 0; for (auto& q : r) count += q.left > 0 ? 1 : 0;
    }

private:
    static constexpr int64_t kDue = (int64_t) 1 << 40; static constexpr int kForEver = 1 << 30; static constexpr double kOne = 4294967296.0;
    struct Reader
    {
        int64_t pos = 0, step = 0; const float *l = nullptr, *r = nullptr; double mul = 0.0;      // mul: samples of this level per sample and unit of pitch, with its sign
        int left = 0, age = 0, last = 0, lev = 0; float in = 1.0f, out = 1.0f, gl = 0.0f, gr = 0.0f, cross = 0.0f; uint8_t slot = 0; bool tape = false, even = false;      // in, out: 1 / length of the edges; even: equal power
    };
    struct Lane { int reader = -1, zone = 0, way = tlOff, xf = 16; bool waits = false, ending = false; double lo = 0.0, hi = 1.0; };      // tape and slices of one sound; lo, hi: samples of level 0

    static float smooth (float t) noexcept { return t * t * (3.0f - 2.0f * t); }
    static float window (const Reader& q) noexcept
    {
        const float a = std::min (1.0f, ((float) q.age + 0.5f) * q.in), b = std::min (1.0f, ((float) q.left - 0.5f) * q.out); if (! q.tape) return smooth (std::min (a, b));
        const float w = smooth (a) * smooth (b); return q.even ? std::sqrt (w) : w;
    }
    double draw() noexcept { rng = rng * 747796405u + 2891336453u; return (double) (spec::hash32 (rng) >> 8) * (1.0 / 16777216.0); }
    double both() noexcept { return 2.0 * draw() - 1.0; }

    int64_t stepOf (const Reader& q) const noexcept { const double most = std::min (32.0, (double) q.last / 40.0), v = q.mul * pitch; return (int64_t) std::llround (std::min (most, std::max (-most, v)) * kOne); }
    // Nothing reads past an end: whoever would get there within the next tick turns round
    static void turnBack (Reader& q) noexcept
    {
        const int64_t ahead = q.pos + q.step * 17; if (ahead <= ((int64_t) q.last << 32) && ahead >= 0) return;
        const double m = std::abs (q.mul); const int64_t t = q.step < 0 ? -q.step : q.step; q.mul = ahead < 0 ? m : -m; q.step = ahead < 0 ? t : -t;
    }
    void letGo (Reader& q) const noexcept      // ends within 5 ms, from whatever its window is now
    {
        if (q.left <= fade) return; const float w = window (q); q.gl *= w; q.gr *= w; q.in = 1.0e6f; q.left = fade; q.out = 1.0f / (float) fade; q.tape = true; q.even = false;
    }
    static int nearestZone (const RawSound& s, double hz) noexcept
    {
        int best = 0; double least = 1.0e9; for (int k = 0; k < (int) s.zones.size(); ++k) { const double d = std::abs (std::log2 (hz / (double) s.zones[(size_t) k].rootHz)); if (d < least) { least = d; best = k; } } return best;
    }
    static int levelFor (const RawZone& z, double step) noexcept { int k = 0; step = std::abs (step); while (step > kLevelUp && k + 1 < z.levels) { step *= 0.5; ++k; } return k; }
    void place (Reader& q, const RawZone& z, int slot, double at0, double step0) const noexcept      // at0, step0: in samples of level 0; step0 for the pitch as it is now
    {
        q = {}; const int lev = levelFor (z, step0); const double part = 1.0 / (double) (1 << lev); q.lev = lev; q.last = z.level[lev].last; q.l = z.data (lev, 0); q.r = z.stereo ? z.data (lev, 1) : nullptr; q.slot = (uint8_t) slot;
        q.mul = step0 * part / pitch; q.pos = (int64_t) std::llround (std::min ((double) q.last, std::max (0.0, at0 * part)) * kOne); q.step = stepOf (q); turnBack (q);
    }
    int freePlace() const noexcept { for (int k = 0; k < kGrains; ++k) if (r[k].left <= 0) return k; return -1; }

    void grain (const Shared& s) noexcept
    {
        // the same number of draws for every grain, whether it sounds or not
        const double w = draw(), o = draw(), v = draw(), c = both(), d = both(), e = both(), t = both(), g = draw(); phase = std::max<int64_t> (0, phase - due); due = (int64_t) std::llround ((1.0 + 0.6 * (2.0 * w - 1.0)) * (double) kDue);
        const int slot = src == ksBoth ? (g < 0.5 ? 0 : 1) : src, k = freePlace(); const RawSound* snd = s.sound[slot]; if (snd == nullptr || s.leaving[slot] || k < 0 || ! mayStart) return;      // no place: the new one is left out, never one that sounds
        mayStart = false; const RawZone& z = snd->zones[(size_t) nearestZone (*snd, pitch)]; const double end = (double) z.level[0].last, step = pitch / (double) z.rootHz * kRawRate / s.sr * (o < (double) s.oct ? 2.0 : 1.0) * std::exp2 (t * (double) s.ptch / 24.0);
        const int n = std::max (64, (int) (std::min (size * (1.0 + 0.3 * e), 0.9 * end / (step * s.sr)) * s.sr));
        double p = (double) s.pos + (double) now.pos + (double) walked / kOne / s.sr / z.seconds; if (p < 0.0 || p > 1.0) p -= std::floor (p);
        const double run = step * n, at = std::max (0.0, std::min (end - run - 2.0, p * (end - run) + c * (0.004 + 0.5 * (double) spray) * kRawRate)); const bool back = v < (double) s.rev && at + run < end;
        Reader& q = r[k]; place (q, z, slot, back ? at + run : at, back ? -step : step);
        const double edge = std::max (0.004, 0.5 - 0.48 * std::sqrt (std::min (1.0, std::max (0.0, (double) s.shape)))); const int rise = std::min (n / 2, std::max (24, (int) (edge * n))); q.left = n; q.in = q.out = 1.0f / (float) rise;
        // The level belongs to the grain and never changes with what else sounds: mean square of the window times how many overlap on average
        const double power = 1.0 - 2.0 * (1.0 - 0.371428) * (double) rise / (double) n, often = s.syncSec > 0.0 ? 1.0 / s.syncSec : dens, lv = 1.0 / std::sqrt (std::max (power, power * std::min ((double) kGrains, often * size)));
        const double th = 0.78539816339744831 * (1.0 + (double) s.width * d); q.gl = (float) (lv * 1.41421356 * std::cos (th)); q.gr = (float) (lv * 1.41421356 * std::sin (th));
    }

    // ---- tape and slices: one reader leads, at its turning point the next one takes over
    bool region (const Shared& s, int k, const RawZone& z, double& lo, double& hi) const noexcept
    {
        const double end = (double) z.level[0].last;
        if (mode == kmSlices)
        {
            const int i = key - kFirstSliceNote, n = s.slices > 0 ? s.slices : s.numCuts[k] > 0 ? s.numCuts[k] : (int) z.strikes.size(); if (i < 0 || i >= n) return false;
            auto cut = [&] (int j) { return j >= n ? 1.0 : s.slices > 0 ? (double) j / (double) n : (double) (s.numCuts[k] > 0 ? s.cuts[k][j] : z.strikes[(size_t) j]); }; lo = cut (i) * end; hi = cut (i + 1) * end;
        }
        else { lo = (double) std::min (s.a, s.b) * end; hi = (double) std::max (s.a, s.b) * end; }
        const double least = std::min (end, 0.005 * kRawRate); if (hi - lo < least) { hi = std::min (end, lo + least); lo = hi - least; }
        return true;
    }
    void followTape (const Shared& s, int k) noexcept      // once per tick: begins, takes the ends as they are now, changes the level when the pitch has moved
    {
        Lane& l = lane[k]; const RawSound* snd = s.sound[k]; if (snd == nullptr) return;
        if (l.waits)
        {
            l.waits = false; l.zone = mode == kmSlices ? (int) snd->zones.size() / 2 : nearestZone (*snd, pitch); const RawZone& z = snd->zones[(size_t) l.zone]; const int j = freePlace(); if (j < 0 || ! region (s, k, z, l.lo, l.hi)) return;
            const double at = mode == kmSlices ? l.lo : std::min (l.hi, std::max (l.lo, l.lo + (double) now.pos * (l.hi - l.lo))), step0 = (mode == kmSlices ? pitch : pitch / (double) z.rootHz) * kRawRate / s.sr; const float g = s.src == ksBoth ? 0.70710678f : 1.0f;
            Reader& q = r[j]; place (q, z, k, at, step0); q.tape = true; q.left = kForEver; q.in = 1.0f / (float) std::max (16, (int) (0.0004 * s.sr)); q.gl = q.gr = g; q.cross = z.stereo ? 0.5f - 0.5f * s.width : 0.0f; l.reader = j;
        }
        if (l.reader < 0) return; const RawZone& z = snd->zones[(size_t) l.zone]; if (! region (s, k, z, l.lo, l.hi)) return; l.way = mode == kmSlices ? (int) tlOff : s.loop;
        Reader& q = r[l.reader]; const double up = (double) (1 << q.lev), step0 = std::abs ((double) q.step) / kOne * up, whole = (l.hi - l.lo) / std::max (1.0e-6, step0);
        l.xf = l.way == tlOff ? std::max (1, std::min (fade, (int) (0.5 * whole))) : std::max (1, std::min ((int) ((double) s.xfMs * 0.001 * s.sr), (int) (0.5 * whole)));
        if (l.ending || q.age < fade || q.left < kForEver / 2) return;
        const int want = levelFor (z, step0); if (want == q.lev || (want > q.lev ? levelFor (z, step0 / 1.06) == q.lev : levelFor (z, step0 * 1.06) == q.lev)) return;
        const int j = freePlace(); if (j < 0) return; Reader& to = r[j]; place (to, z, k, (double) q.pos / kOne * up, q.step < 0 ? -step0 : step0); to.tape = true; to.left = kForEver; to.gl = q.gl; to.gr = q.gr; to.cross = q.cross;
        to.in = q.out = 1.0f / (float) fade; q.in = 1.0e6f; q.left = fade; q.even = false; l.reader = j;      // the same sound in both: the edges add up to 1
    }
    int untilTurn (int k) const noexcept      // samples until the next reader takes over
    {
        const Lane& l = lane[k]; if (l.reader < 0 || l.ending) return kForEver; const Reader& q = r[l.reader]; if (q.step == 0) return kForEver;
        const int64_t rest = beyond (l, q); return rest >= 0 ? 0 : (int) std::min<int64_t> (kForEver, (-rest + std::abs (q.step) - 1) / std::abs (q.step));
    }
    static int64_t beyond (const Lane& l, const Reader& q) noexcept      // how far the leading reader is past the place where the other one starts, in its direction
    {
        const double part = 1.0 / (double) (1 << q.lev); const int64_t end = (int64_t) std::llround ((q.step > 0 ? l.hi : l.lo) * part * kOne); return q.step > 0 ? q.pos - (end - q.step * l.xf) : (end - q.step * l.xf) - q.pos;
    }
    void turn (int k) noexcept
    {
        Lane& l = lane[k]; Reader& q = r[l.reader]; const int64_t over = beyond (l, q), speed = std::abs (q.step), half = q.step > 0 ? 1 : 0; const int j = freePlace();
        if (l.way == tlOff || j < 0) { l.ending = true; const int f = std::max (1, l.xf); const float w = window (q); q.gl *= w; q.gr *= w; q.in = 1.0e6f; q.even = false; q.left = f; q.out = 1.0f / (float) f; return; }
        const bool forward = l.way == tlForward || half == 0; const double part = 1.0 / (double) (1 << q.lev); const int64_t from = (int64_t) std::llround ((forward ? l.lo : l.hi) * part * kOne), most = (int64_t) std::llround ((l.hi - l.lo) * 0.5 * part * kOne);
        Reader& to = r[j]; to = q; to.pos = forward ? from + std::min (over, most) : from - std::min (over, most); to.pos = std::min ((int64_t) q.last << 32, std::max<int64_t> (0, to.pos)); to.mul = forward ? std::abs (q.mul) : -std::abs (q.mul); to.step = forward ? speed : -speed;
        to.age = 0; to.left = kForEver; to.out = 1.0f; to.in = 1.0f / (float) l.xf; to.even = true; const float w = window (q); q.gl *= w; q.gr *= w; q.in = 1.0e6f; q.even = true; q.left = l.xf; q.out = 1.0f / (float) l.xf; turnBack (to); l.reader = j;
        if (l.way == tlTail && ! forward) { l.ending = true; to.left = (int) std::min<int64_t> (kForEver / 2, std::max<int64_t> (l.xf + 1, 2 * most / std::max<int64_t> (1, speed))); to.out = 1.0f / (float) to.left; }
    }

    void run (float* l, float* rr, int n) noexcept
    {
        for (auto& q : r)
        {
            const int m = std::min (n, q.left); if (m <= 0) continue; float x[2][16], w[16]; int64_t p = q.pos; const int64_t st = q.step;
            for (int i = 0; i < m; ++i) { x[0][i] = readAt (q.l, p); p += st; }
            if (q.r != nullptr)
            {
                p = q.pos; for (int i = 0; i < m; ++i) { x[1][i] = readAt (q.r, p); p += st; }
                if (q.cross > 0.0f) for (int i = 0; i < m; ++i) { const float a = x[0][i], b = x[1][i]; x[0][i] = a + (b - a) * q.cross; x[1][i] = b + (a - b) * q.cross; }
            }
            const float a0 = (float) q.age + 0.5f, b0 = (float) q.left - 0.5f;
            if (! q.tape) for (int i = 0; i < m; ++i) { const float t = std::min (1.0f, std::min ((a0 + (float) i) * q.in, (b0 - (float) i) * q.out)); w[i] = t * t * (3.0f - 2.0f * t); }
            else
            {
                for (int i = 0; i < m; ++i) w[i] = smooth (std::min (1.0f, (a0 + (float) i) * q.in)) * smooth (std::min (1.0f, (b0 - (float) i) * q.out));
                if (q.even) for (int i = 0; i < m; ++i) w[i] = std::sqrt (w[i]);
            }
            const float* right = q.r != nullptr ? x[1] : x[0]; for (int i = 0; i < m; ++i) { l[i] += x[0][i] * w[i] * q.gl; rr[i] += right[i] * w[i] * q.gr; }
            q.pos = p; q.age += m; q.left -= m; if (q.left > kForEver / 2) q.left = kForEver;
        }
    }

    Reader r[kGrains]; Lane lane[2]; uint32_t rng = 1u; int mode = -1, src = ksA, key = -1, fade = 240, count = 0; bool again = false, mayStart = false, gridUsed = false;
    int64_t phase = 0, due = 0, densStep = 1, walked = 0, scanStep = 0; double pitch = 220.0, size = 0.19, dens = 26.0; float spray = 0.22f; Moves now;
};
}
