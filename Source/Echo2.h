#pragma once
// "Echo 2" (docs/Neon_WT-Synth_Effekt-Architektur.pdf 3.2, docs/Effekte-Plan.md 3 and 6): tape, bucket chain, digital, diffuse, backwards, several heads. Own code.
// All kinds share one stereo line. What ages a repeat sits in the feedback, so every round gets older; the bucket chain colours the first repeat already.
// Below fx_bass_hz nothing goes in. The loop ends in tanh and a DC blocker, the gain of every part of it is at most 1: it cannot run away and leaves no offset.
#include "FxModule.h"
#include "FxCrush.h"

namespace wts
{
struct Echo2Params
{
    int kind = 1; float time = 0.35f, fb = 0.35f, lp = 5000, hp = 120, mix = 0, offset = 0, bassHz = 150; bool pingPong = false, wetOnly = false;
    float age = 0, diff = 0, sat = 0.25f; int heads = 0;
    const float *duck = nullptr, *mixMod = nullptr, *fbMod = nullptr, *timeMod = nullptr, *ageMod = nullptr;
};

class Echo2
{
public:
    enum Kind { classic, tape, bucket, digital, diffuse, reverse, multi, numKinds };
    static constexpr double kMaxSeconds = 8.0;

    void prepare (double sampleRate)
    {
        sr = sampleRate; bass.prepare (sr); k48 = sr / 48000.0; size = 1; while (size < (int) (kMaxSeconds * sr) + 4096) size <<= 1;
        for (auto& b : line) b.assign ((size_t) size, 0.0f);
        static const int d[2][4] = { { 131,211,317,439 }, { 149,229,347,463 } };
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) ap[c][k].assign ((size_t) std::max (1, (int) std::lround (d[c][k] * k48)), 0.0f);
        fadeLen = (int) (0.025 * sr) & ~15; swapLen = (int) (0.010 * sr) & ~15; glide = fxCoef (0.035, sr); dcR = std::exp (-6.283185307179586 * 25.0 / sr); envC = fxCoef (0.015, sr); restart();
    }
    template <typename F> void eachLine (F&& f) { for (auto& b : line) f (b); }
    void reset() noexcept { for (auto& b : line) std::fill (b.begin(), b.end(), 0.0f); restart(); }
    void restart() noexcept
    {
        w = count = 0; kind = 0; swap = 0; fresh = true; bass.reset(); mixCur = -1.0f; clock = 0; seed = 77; drift = 0;
        for (auto* g : { &gFb, &gLp, &gHp, &gAge, &gSat, &gDiff, &gPing }) g->reset();
        for (int c = 0; c < 2; ++c) { hpIn[c] = lp1[c] = hpF[c] = 0.0f; dcX[c] = dcY[c] = ouX[c] = ouY[c] = 0.0; } rFb = rPing = rAp = rLp = rHp = {};
        clearKind();
    }

    // in place, r is never null: dry + wet, or the wet signal alone
    void process (float* l, float* r, int n, const Echo2Params& p) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (count == 0) tick (p, i);
            count = (count + 1) & 15; ++clock;
            float lowL, lowR, x[2], y[2]; bass.process (l[i], r[i], lowL, lowR, x[0], x[1]);
            for (int c = 0; c < 2; ++c) { hpIn[c] = fxFlush (hpIn[c] + rHp.v * (x[c] - hpIn[c])); x[c] -= hpIn[c]; }
            const float g = swap == 0 ? 1.0f : gate; gate += gateStep; step (x, y, g);
            mixCur += (mixTo - mixCur) * mixC; const float m = g * (p.wetOnly ? 1.0f : mixCur) * (p.duck != nullptr ? p.duck[i] : 1.0f);
            for (int c = 0; c < 2; ++c) { const double v = (double) y[c]; ouY[c] = v - ouX[c] + dcR * ouY[c]; ouX[c] = v; if (std::abs (ouY[c]) < 1.0e-15) ouY[c] = 0.0; y[c] = (float) ouY[c]; }
            if (p.wetOnly) { l[i] = y[0] * m; r[i] = y[1] * m; } else { l[i] += y[0] * m; r[i] += y[1] * m; }
        }
    }

private:
    static constexpr int kStages = 4096;                                 // buckets
    struct Head { int n = 0, len = 0; };

    void clearKind() noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            lp2[c] = lp3[c] = 0.0f; satX[c] = satF[c] = 0.0; env[c] = env2[c] = 0.0f; bendX[c] = bendY[c] = 0.0; crush[c].reset ((uint32_t) (11 + c)); for (auto& b : bbd[c]) b.reset();
            for (int k = 0; k < 4; ++k) { std::fill (ap[c][k].begin(), ap[c][k].end(), 0.0f); apW[c][k] = 0; }
            head[c][0] = head[c][1] = {};
        }
        fadeAt = -1; blend = blendStep = 0.0f; setTime = setLag = true;
    }

    void tick (const Echo2Params& p, int i) noexcept
    {
        const float c = fxCoef (0.03, sr, 16); bass.tick (p.bassHz);
        // --- another kind: 10 ms down, clear its filters, 10 ms up. What stands in the line stays and goes on repeating
        const int want = p.kind > classic && p.kind < numKinds ? p.kind : (int) tape;
        if (fresh) { fresh = false; kind = want; heads = p.heads; }
        if (swap == 0 && (kind != want || (kind == multi && heads != p.heads))) swap = 1;
        if (swap > 0)
        {
            if (swap == swapLen / 16 + 1) { kind = want; heads = p.heads; clearKind(); }
            const float t = (float) (swap - 1) * 16.0f / (float) swapLen; gate = t <= 1.0f ? 1.0f - fxSmoothstep (t) : fxSmoothstep (t - 1.0f); const float t2 = t + 16.0f / (float) swapLen; const float next = t2 <= 1.0f ? 1.0f - fxSmoothstep (t2) : fxSmoothstep (t2 - 1.0f);
            gateStep = (next - gate) / 16.0f; if (++swap > 2 * swapLen / 16 + 1) swap = 0;
        }
        else gateStep = 0.0f;
        rFb.to (gFb.step (std::min (0.95f, std::max (0.0f, p.fb + (p.fbMod != nullptr ? p.fbMod[i] : 0.0f))), c)); age = gAge.step (std::min (1.0f, std::max (0.0f, p.age + (p.ageMod != nullptr ? p.ageMod[i] : 0.0f))), fxCoef (0.06, sr, 16));
        sat = gSat.step (p.sat, fxCoef (0.1, sr, 16)); diff = gDiff.step (p.diff, c); ping = gPing.step (p.pingPong && kind != multi ? 1.0f : 0.0f, c); rPing.to (ping);
        auto pole = [this] (float hz) { return 1.0f - std::exp (-6.2831853f * std::min (hz, 0.45f * (float) sr) / (float) sr); };
        rLp.to (pole (gLp.step (p.lp, c))); rHp.to (pole (std::max (gHp.step (p.hp, c), 20.0f))); mixC = fxCoef (0.01, sr);
        mixTo = std::max (0.0f, p.mix + (p.mixMod != nullptr ? p.mixMod[i] : 0.0f)); if (mixCur < 0.0f) mixCur = mixTo;
        // --- time
        const double longest = kMaxSeconds * sr, t = std::min (longest, std::max (0.005 * sr, (double) p.time * sr * (p.timeMod != nullptr && p.timeMod[i] != 0.0f ? std::exp2 ((double) p.timeMod[i]) : 1.0)));
        want2[0] = t; want2[1] = p.pingPong ? t : std::min (longest, t * (1.0 + (double) p.offset));
        if (setTime) { setTime = false; for (int q = 0; q < 2; ++q) { cur[q] = mid2[q] = want2[q]; at0[q] = at1[q] = (int) std::lround (want2[q]); } }
        if (fadeAt < 0 && (at0[0] != (int) std::lround (want2[0]) || at0[1] != (int) std::lround (want2[1]))) { for (int q = 0; q < 2; ++q) at1[q] = (int) std::lround (want2[q]); fadeAt = 0; }
        if (fadeAt >= 0)
        {
            if (fadeAt >= fadeLen) { fadeAt = -1; for (int q = 0; q < 2; ++q) at0[q] = at1[q]; blend = blendStep = 0.0f; }
            else { blend = fxSmoothstep ((float) fadeAt / (float) fadeLen); fadeAt += 16; blendStep = (fxSmoothstep ((float) fadeAt / (float) fadeLen) - blend) / 16.0f; }
        }
        // --- the kinds
        if (kind == tape)
        {
            const float f = 16000.0f * std::exp2 (-2.8f * age); tapeA = pole (f); tapeB = pole (1.5f * f); { const double k = 1.5707963 * (1.0 + 3.0 * (double) sat); if (k != satC) { satC = k; for (int q = 0; q < 2; ++q) satF[q] = bend (satX[q]); } }
            // flutter, wow and a slow random drift; the right head stands a little later in the cycle. The value runs straight from grid point to grid point
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; const double white = (double) seed / 2147483648.0 - 1.0, dc = (double) fxCoef (1.0 / (6.2831853 * 1.5), sr, 16); drift += dc * (white - drift); driftB += dc * (drift - driftB);
            const double s = (double) clock / sr, tau = 6.283185307179586, tick = 16.0 / sr;
            for (int q = 0; q < 2; ++q)
            {
                const double next = sr * (double) age * (0.0018 * std::sin (tau * 0.45 * (s + tick) + 0.5 * q) + 0.00028 * std::sin (tau * 6.8 * (s + tick) + q) + 0.0004 * std::min (1.0, std::max (-1.0, driftB / (0.35 * std::sqrt (dc)))));
                if (! wobbling) wob[q] = next; wobStep[q] = (next - wob[q]) / 16.0;
            }
            wobbling = true;
        }
        else wobbling = false;
        const bool newLag = setLag; setLag = false; lag = 0.0;
        if (kind == bucket)
        {
            const double f = std::min (0.45 * sr, 0.4 * std::min (40000.0, std::max (4000.0, kStages / (2.0 * cur[0] / sr))) * std::exp2 (-(double) age)), tn = std::tan (3.141592653589793 * f / sr); lag = 2.0 * 2.6131 / (6.283185307179586 * f) * sr;      // the filters' own delay belongs to the echo time
            static const double q4[2] = { 1.8477590650225735, 0.7653668647301796 }; for (int k = 0; k < 2; ++k) { bq[k][0] = 1.0 / (1.0 + tn * (tn + q4[k])); bq[k][1] = tn * bq[k][0]; bq[k][2] = tn * bq[k][1]; }
        }
        if (newLag) lagCur[0] = lagCur[1] = lag;
        if (kind == digital) { crQ = std::exp2 (11.0 - 7.0 * (double) age); crStep = 32000.0 * std::exp2 (-2.2 * (double) age) / sr; }
        rAp.to (0.30f + 0.38f * diff);
    }

    // straight up to 0.7, never above 1.1: what goes round stays below +1 dBFS however loud the input is
    static float knee (float x) noexcept { const float a = std::abs (x); return a <= 0.7f ? x : std::copysign (0.7f + 0.4f * std::tanh ((a - 0.7f) * 2.5f), x); }
    float cubic (int c, double d) const noexcept
    {
        const int i = (int) d; const float f = (float) (d - i); const auto& b = line[c]; const int m = size - 1;
        const float p0 = b[(size_t) ((w - i + 1) & m)], p1 = b[(size_t) ((w - i) & m)], p2 = b[(size_t) ((w - i - 1) & m)], p3 = b[(size_t) ((w - i - 2) & m)];
        const float c1 = 0.5f * (p2 - p0), c2 = p0 - 2.5f * p1 + 2.0f * p2 - 0.5f * p3, c3 = 0.5f * (p3 - p0) + 1.5f * (p1 - p2); return ((c3 * f + c2) * f + c1) * f + p1;
    }
    float whole (int c, int d) const noexcept { return line[c][(size_t) ((w - d) & (size - 1))]; }
    float faded (int c, float frac) const noexcept { const float a = whole (c, std::max (1, (int) (frac * (float) at0[c]))); return fadeAt < 0 ? a : a + blend * (whole (c, std::max (1, (int) (frac * (float) at1[c]))) - a); }
    double bend (double u) const noexcept { return u * std::atan (satC * u) - std::log1p (satC * satC * u * u) / (2.0 * satC); }      // integral of the tape curve
    struct Sv { double a = 0, b = 0; void reset() noexcept { a = b = 0; } double low (double x, const double* q) noexcept { const double v3 = x - b, v1 = q[0] * a + q[1] * v3, v2 = b + q[1] * a + q[2] * v3; a = 2 * v1 - a; b = 2 * v2 - b; return v2; } };

    void step (const float* x, float* y, float g) noexcept
    {
        float back[2], in[2] = { x[0], x[1] };
        for (int c = 0; c < 2; ++c)
        {
            if (kind == tape || kind == bucket) { mid2[c] += (want2[c] - mid2[c]) * glide; cur[c] += std::min (0.75, std::max (-0.75, (mid2[c] - cur[c]) * glide)); lagCur[c] += (lag - lagCur[c]) * glide; double d = cur[c] - lagCur[c]; if (kind == tape) { d += wob[c]; wob[c] += wobStep[c]; } y[c] = cubic (c, std::min ((double) size - 8.0, std::max (3.0, d))); back[c] = y[c]; }
            else if (kind == reverse) y[c] = knee (backwards (c, back[c]));
            else if (kind != multi) back[c] = y[c] = faded (c, 1.0f);
        }
        if (kind == multi)
        {
            struct Set { int n; float at[4], pan[4]; };
            static const Set sets[4] = { { 3, { 0.333333f, 0.666667f, 1.0f, 0 }, { -0.6f, 0, 0.6f, 0 } }, { 4, { 0.25f, 0.5f, 0.75f, 1.0f }, { -0.7f, 0.3f, -0.3f, 0.7f } }, { 4, { 0.5f, 0.666667f, 0.75f, 1.0f }, { -0.6f, 0.6f, -0.3f, 0.3f } }, { 4, { 0.381966f, 0.618034f, 0.854102f, 1.0f }, { -0.7f, 0.5f, -0.35f, 0.7f } } };
            const Set& s = sets[heads < 0 || heads > 3 ? 0 : heads]; y[0] = y[1] = back[0] = back[1] = 0.0f; const float lev = 1.2f / std::sqrt ((float) s.n);
            for (int k = 0; k < s.n; ++k)
            {
                const float a = faded (0, s.at[k]), b = faded (1, s.at[k]), gl = std::sqrt (0.5f * (1.0f - s.pan[k])) * lev, gr = std::sqrt (0.5f * (1.0f + s.pan[k])) * lev, share = k == s.n - 1 ? 0.6f : 0.4f / (float) (s.n - 1);
                const float mid = 0.5f * (a + b), side = 0.5f * (a - b); y[0] += 1.4142f * gl * mid + 0.7f * lev * side; y[1] += 1.4142f * gr * mid - 0.7f * lev * side; back[0] += share * a; back[1] += share * b;      // shares add up to 1: the loop never gains
            }
        }
        if (kind == multi) for (int c = 0; c < 2; ++c) y[c] = knee (y[c]);
        for (int c = 0; c < 2; ++c)
        {
            float v = g * back[c];                                      // the gate stands before and behind everything that remembers
            lp1[c] = fxFlush (lp1[c] + rLp.v * (v - lp1[c])); v = lp1[c]; hpF[c] = fxFlush (hpF[c] + rHp.v * (v - hpF[c])); v -= hpF[c];
            if (kind == tape)
            {
                lp2[c] = fxFlush (lp2[c] + tapeA * (v - lp2[c])); lp3[c] = fxFlush (lp3[c] + tapeB * (lp2[c] - lp3[c])); const double u = lp3[c];
                const double F = bend (u), d = u - satX[c];      // slope 1 for quiet sounds, so the knob "Rueckkopplung" means what it says
                v = (float) ((std::abs (d) > 1.0e-6 ? (F - satF[c]) / d : std::atan (satC * 0.5 * (u + satX[c]))) / satC); satX[c] = u; satF[c] = F;
            }
            else if (kind == digital) v = crush[c].run (v, crQ, crStep, 0.3f * std::min (1.0f, env2[c] * 2000.0f)), env2[c] += envC * (std::abs (back[c]) - env2[c]);
            else if (kind == diffuse) for (int k = 0; k < 4; ++k) { auto& b = ap[c][k]; int& q = apW[c][k]; const float z = b[(size_t) q], s = v - rAp.v * z; b[(size_t) q] = fxFlush (s); if (++q >= (int) b.size()) q = 0; v = z + rAp.v * s; }
            back[c] = v;
        }
        if (ping > 0.0f || rPing.v > 0.0f) { const float a = back[0], b = back[1], m = 0.5f * (in[0] + in[1]); back[0] = a + rPing.v * (b - a); back[1] = b + rPing.v * (a - b); in[0] += rPing.v * (m - in[0]); in[1] -= rPing.v * in[1]; }
        for (int c = 0; c < 2; ++c)
        {
            double v = (double) knee (g * in[c] + std::tanh (g * rFb.v * back[c]));
            if (kind == bucket) v = (double) g * buckets (c, v);
            dcY[c] = v - dcX[c] + dcR * dcY[c]; dcX[c] = v; if (std::abs (dcY[c]) < 1.0e-15) dcY[c] = 0.0;
            line[c][(size_t) w] = (float) dcY[c];
        }
        w = (w + 1) & (size - 1); if (fadeAt >= 0) blend += blendStep;
        for (auto* q : { &rFb, &rPing, &rAp, &rLp, &rHp }) q->next();
    }
    // filter of the clock, squeeze 2:1, the bent curve of the buckets, stretch 1:2, filter again
    double buckets (int c, double x) noexcept
    {
        x = bbd[c][1].low (bbd[c][0].low (x, bq[0]), bq[1]);
        env[c] += envC * ((float) std::abs (x) - env[c]); const double e = (double) env[c] + 1.0e-3, root = std::sqrt (e), drive = 0.5 + 2.0 * (double) sat; double u = drive * x / root; u = 1.6 * std::tanh (u / 1.6);
        u = u - u * u / 8.0 - u * u * u / 18.0; const double v = u - bendX[c] + 0.9987 * bendY[c]; bendX[c] = u; bendY[c] = v;
        return bbd[c][3].low (bbd[c][2].low (v * root / drive, bq[0]), bq[1]);
    }
    // two heads run backwards, half a length apart. Heard: hand over with sin / cos (even loudness). Fed back: with the squares, which add up to 1, so no sound can gain in the loop
    float backwards (int c, float& loop) noexcept
    {
        float y = 0.0f; loop = 0.0f; Head* h = head[c]; const int len = std::min (size / 2 - 8, std::max (64, (int) std::lround (want2[c])));
        if (h[0].len == 0 && h[1].len == 0) h[0] = { 0, len };
        for (int k = 0; k < 2; ++k)
        {
            if (h[k].len == 0) continue;
            const float g = (float) std::sin (3.141592653589793 * (double) h[k].n / (double) h[k].len), v = whole (c, 1 + 2 * h[k].n); y += g * v; loop += g * g * v;
            if (h[k].n == h[k].len / 2 && h[1 - k].len == 0) h[1 - k] = { 0, len };
            if (++h[k].n >= h[k].len) h[k] = {};
        }
        return y;
    }

    double sr = 48000.0, k48 = 1.0; int size = 1 << 19, w = 0, count = 0, kind = 0, heads = 0, swap = 0, fadeLen = 1200, swapLen = 480, fadeAt = -1, at0[2] {}, at1[2] {}; long long clock = 0; bool fresh = true, setTime = true, setLag = true, wobbling = false;
    std::vector<float> line[2], ap[2][4]; int apW[2][4] {}; FxSplit bass; FxGlide gFb, gLp, gHp, gAge, gSat, gDiff, gPing; FxRamp rFb, rPing, rAp, rLp, rHp; CrushCore crush[2]; Sv bbd[2][4]; Head head[2][2];
    float hpIn[2] {}, lp1[2] {}, lp2[2] {}, lp3[2] {}, hpF[2] {}, env[2] {}, env2[2] {}, age = 0, sat = 0, diff = 0, ping = 0, tapeA = 1, tapeB = 1, glide = 0.001f, envC = 0.001f, mixCur = -1, mixTo = 0, mixC = 0.01f, blend = 0, blendStep = 0, gate = 1, gateStep = 0;
    double mid2[2] {}, lag = 0, lagCur[2] {}, cur[2] {}, want2[2] {}, wob[2] {}, wobStep[2] {}, satC = 2, bq[2][3] {}, crQ = 2048, crStep = 1, dcX[2] {}, dcY[2] {}, ouX[2] {}, ouY[2] {}, dcR = 0.9987, satX[2] {}, satF[2] {}, bendX[2] {}, bendY[2] {}, drift = 0, driftB = 0; uint32_t seed = 77;
};
}
