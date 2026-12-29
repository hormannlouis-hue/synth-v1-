#pragma once
// "Hall 2" (docs/Neon_WT-Synth_Effekt-Architektur.pdf 3.1, docs/Effekte-Plan.md 3, 4, 6): feedback network of 16 lines with a two-stage scattering matrix (principle of Schlecht &
// Habets), movement by slowly turning pairs of lines (loss-free, so no wobbling pitch and no treble loss), early reflections beside it, true stereo input. Own code.
// - Every line is read at whole samples and loses exactly what its length asks for; that is why the reverb time is met.
// - Size and pre-delay change by crossfading between two sets of read positions (20 ms), everything else glides on the 16-sample grid.
// - The characters room / plate / hall / cloud / shimmer / freeze are settings of the same network and glide into each other; the spring is a second, small loop.
// - Shimmer: one exact octave (Octave.h) from the output back to the input. A partial can only climb and ends at the low-pass, so the loop cannot run away.
#include "FxModule.h"
#include "Octave.h"
#include <cstring>

namespace wts
{
struct Reverb2Params
{
    float mix = 0, time = 2, damp = 0.4f, preMs = 15, lowHz = 200, bassHz = 150;          // knobs shared with the older reverb
    int character = 2; float size = 1, er = 0.45f, mod = 0.35f, lo = 1.1f, hiHz = 4000, shim = 0; bool freeze = false;
    bool wetOnly = false;
    const float *mixMod = nullptr, *timeMod = nullptr, *sizeMod = nullptr, *shimMod = nullptr;
};

class Reverb2
{
public:
    enum Character { room, plate, hall, cloud, spring, shimmer, freezeChar, numCharacters };
    static constexpr int kN = 16;

    void prepare (double sampleRate)
    {
        sr = sampleRate; k48 = sr / 48000.0; bass.prepare (sr);
        lineSize = 1; while (lineSize < (int) (6829 * kMaxSize * k48) + 64) lineSize <<= 1;
        for (auto& b : line) b.assign ((size_t) lineSize, 0.0f);
        static const int s1[kN] = { 0,5,11,17,23,29,37,41,47,53,59,61,67,71,73,79 }, s2[kN] = { 0,13,29,43,59,73,89,103,113,127,139,149,163,173,179,191 };
        double a = 0, b = 0;
        for (int j = 0; j < kN; ++j) { sc1[j] = (int) std::lround (s1[j] * k48); sc2[j] = (int) std::lround (s2[j] * k48); a += sc1[j]; b += sc2[j]; }
        mean1 = (float) (a / kN); mean2 = (float) (b / kN);
        scSize = 1; while (scSize < sc2[kN - 1] + 4) scSize <<= 1;
        scatter1.assign ((size_t) (scSize * kN), 0.0f); scatter2.assign ((size_t) (scSize * kN), 0.0f);
        static const int ap[2][4] = { { 73,131,211,313 }, { 83,149,229,337 } }, ep[2][2] = { { 59,103 }, { 67,113 } };
        static const int tap[2][8] = { { 168,298,427,547,677,806,946,1109 }, { 197,336,470,605,734,874,1027,1195 } };
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < 4; ++k) inAp[c][k].prepare ((int) std::lround (ap[c][k] * k48));
            for (int k = 0; k < 2; ++k) erAp[c][k].prepare ((int) std::lround (ep[c][k] * k48));
            for (int k = 0; k < 8; ++k) erTap[c][k] = (int) std::lround (tap[c][k] * k48);
        }
        preSize = 1; while (preSize < (int) ((0.1 + 0.026) * sr) + 16) preSize <<= 1;
        for (auto& p : pre) p.assign ((size_t) preSize, 0.0f);
        springSize = 1; while (springSize < (int) (0.045 * kMaxSize * sr) + 64) springSize <<= 1;
        for (auto& p : springLine) p.assign ((size_t) springSize, 0.0f);
        stretch = std::max (1, (int) std::lround (6.0 * k48)); springAp.assign ((size_t) (2 * kSections * stretch), 0.0f);
        octave.prepare (sr); fadeLen = (int) (0.020 * sr) & ~15; mixCoef = fxCoef (0.01, sr);
        reset();
    }
    void reset() noexcept
    {
        eachLine ([] (std::vector<float>& v) { std::fill (v.begin(), v.end(), 0.0f); }); restart();
    }
    template <typename F> void eachLine (F&& f)                           // the long lines (cleared piece by piece by the chain)
    {
        for (auto& b : line) f (b); for (auto& p : pre) f (p); for (auto& p : springLine) f (p); octave.eachLine (f);
    }
    void restart() noexcept                                              // everything but the long lines
    {
        for (auto* v : { &scatter1, &scatter2, &springAp }) std::fill (v->begin(), v->end(), 0.0f);
        for (int c = 0; c < 2; ++c) { for (auto& a : inAp[c]) a.reset(); for (auto& a : erAp[c]) a.reset(); springLp[c] = springHp[c] = springHp2[c] = springLp2[c] = 0.0f; back[c] = 0.0f; }
        shHp = shLp = {}; bass.reset(); octave.restart(); std::memset (hp, 0, sizeof hp); std::memset (hx, 0, sizeof hx); std::memset (hy, 0, sizeof hy); std::memset (lx, 0, sizeof lx); std::memset (ly, 0, sizeof ly);
        for (int p = 0; p < 8; ++p) { ph1[p] = 0.137 * p; ph2[p] = 0.211 * p + 0.05; }
        for (auto* g : { &gTime, &gLo, &gHi, &gHz, &gEr, &gMod, &gAp, &gLow, &gShim, &gStage, &gSpring, &gLevel }) g->reset();
        w = pw = sw = saw = 0; count = 0; fadeAt = -1; fresh = true; mixCur = -1.0f; springShare = 0.0f; frozen = 0.0f; energy = 0.0; reference = 0.0; guard = 1.0f; filling = 0; calm = 0; coefKey[0] = -1.0f; inEnv = 0.0f;
        turning = gainSet = shimOn = springRuns = false; shimSet = 0.0; for (auto* q : { &rEr, &rAp, &rHp, &rStage, &rGate, &rShim, &rSpring, &rOut, &rFeed }) *q = {}; shimRun = 0; shimFade = 0.0f; gliding = settle = 0; blend = blendStep = 0.0f; netRuns = true;
    }

    // l / r in place: dry + wet, or the wet signal alone in the send way
    void process (float* l, float* r, int n, const Reverb2Params& p) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (count == 0) tick (p, i);
            float wl, wr; one (l[i], r[i], wl, wr);
            count = (count + 1) & 15;
            mixCur += (mixTo - mixCur) * mixCoef; const float g = (p.wetOnly ? 1.0f : mixCur) * rOut.v; rOut.next();
            if (p.wetOnly) { l[i] = wl * g; r[i] = wr * g; } else { l[i] += wl * g; r[i] += wr * g; }
        }
    }
    // seconds until the reverb has faded by 60 dB, for the plugin's tail
    static float tailSeconds (const Reverb2Params& p) noexcept { return p.freeze || p.character == freezeChar ? 60.0f : p.time * std::max (1.0f, p.lo * 1.1f); }

private:
    static constexpr double kMaxSize = 2.7;
    using Ramp = FxRamp;
    static constexpr int kSections = 24;
    struct Shape { float size, er, stage, ap, lo, hi, hz, mod, shim, level; };      // level: every character as loud as the older reverb with the same mix (500 Hz to 4 kHz, 2 s)
    // the table of the characters; the knobs stand for the hall and move the other characters in proportion
    static const Shape& shape (int c) noexcept
    {
        static const Shape s[numCharacters] = { { 0.55f, 0.75f, 0.0f, 0.50f, 0.90f, 0.55f, 3500, 0.35f, 0, 2.85f }, { 0.80f, 0.15f, 1.0f, 0.70f, 0.80f, 0.85f, 6000, 0.35f, 0, 3.24f }, { 1.00f, 0.40f, 1.0f, 0.60f, 1.15f, 0.55f, 4500, 0.35f, 0, 4.57f },
            { 1.50f, 0.05f, 1.0f, 0.72f, 1.00f, 0.70f, 5000, 0.60f, 0, 5.20f }, { 1.00f, 0.00f, 1.0f, 0.60f, 1.15f, 0.45f, 4000, 0.35f, 0, 2.76f }, { 1.25f, 0.20f, 1.0f, 0.60f, 1.15f, 0.55f, 4500, 0.35f, 0.53f, 6.03f }, { 1.00f, 0.40f, 1.0f, 0.60f, 1.15f, 0.55f, 4500, 0.35f, 0, 4.57f } };
        return s[c < 0 || c >= numCharacters ? hall : c];
    }
    struct Allpass
    {
        std::vector<float> b; int d = 1, w = 0;
        void prepare (int delay) { d = std::max (1, delay); b.assign ((size_t) d, 0.0f); w = 0; }
        void reset() noexcept { std::fill (b.begin(), b.end(), 0.0f); w = 0; }
        float run (float x, float g) noexcept { const float z = b[(size_t) w], v = x - g * z; b[(size_t) w] = v; if (++w >= d) w = 0; return z + g * v; }
    };
    static void hadamard (F4* v) noexcept                                 // 16 values, distances 1, 2, 4, 8
    {
        static const float s1[4] { 1, -1, 1, -1 }, s2[4] { 1, 1, -1, -1 }; const F4 near1 = F4::load (s1), near2 = F4::load (s2), quarter = F4::all (0.25f);
        for (int g = 0; g < 4; ++g) { const F4 e = F4::evens (v[g], v[g]), o = F4::odds (v[g], v[g]), a = F4::zipLow (e, e) + F4::zipLow (o, o) * near1; v[g] = F4::lowHalves (a, a) + F4::highHalves (a, a) * near2; }
        const F4 a = v[0] + v[1], b = v[0] - v[1], c = v[2] + v[3], d = v[2] - v[3]; v[0] = (a + c) * quarter; v[1] = (b + d) * quarter; v[2] = (a - c) * quarter; v[3] = (b - d) * quarter;
    }

    void tick (const Reverb2Params& p, int i) noexcept
    {
        const int ch = p.character < numCharacters ? p.character : (int) hall; const Shape& s = shape (ch); const float c50 = fxCoef (0.05, sr, 16);
        const float timeT = std::min (12.0f, std::max (0.3f, p.time * (p.timeMod != nullptr && p.timeMod[i] != 0.0f ? std::exp2 (2.0f * p.timeMod[i]) : 1.0f)));
        const float T = gTime.step (timeT, c50), lo = gLo.step (std::min (2.2f, std::max (0.25f, p.lo * s.lo / 1.1f)), c50);
        const float hi = gHi.step (std::max (0.08f, std::pow (s.hi, p.damp / 0.4f)), c50), hz = gHz.step (std::min (0.45f * (float) sr, p.hiHz * s.hz / 4000.0f), c50);
        rEr.to (gEr.step (std::min (1.2f, p.er * s.er / 0.45f), c50)); const float mod = gMod.step (std::min (1.2f, p.mod * s.mod / 0.35f), c50); rAp.to (gAp.step (s.ap / 0.6f, c50));
        rHp.to (1.0f - std::exp (-6.2831853f * gLow.step (p.lowHz, c50) / (float) sr)); bass.tick (p.bassHz); stageTo = gStage.step (s.stage, c50); rStage.to (stageTo);
        // --- freeze: 15 ms until nothing comes in and nothing is lost any more. An empty network would freeze silence for ever, so it first fills for a second from the first note on
        const bool hold = p.freeze || ch == freezeChar; const float dz = 16.0f / (float) (0.015 * sr);
        if (hold && frozen == 0.0f && filling == 0 && energy < 1.0e-7) filling = -1;
        if (! hold) filling = 0;
        if (filling == -1 && inEnv > 1.0e-4f) filling = (int) sr;
        if (filling > 0 && (filling -= 16) <= 0) filling = 0;
        frozen = std::min (1.0f, std::max (0.0f, frozen + (hold && filling == 0 ? dz : -dz)));
        rGate.to (1.0f - fxSmoothstep (frozen)); inEnv *= 0.98f;
        if (frozen < 1.0f) { reference = 0.0; guard = 1.0f; settle = (int) (2.0 * sr); }
        else if (settle > 0) { settle -= 16; reference = energy; }
        else guard = energy > reference * 1.122 ? 0.9999f : 1.0f;
        // --- shimmer
        const float sh = gShim.step (std::min (1.0f, std::max (0.0f, s.shim + (1.0f - s.shim) * p.shim + (p.shimMod != nullptr ? p.shimMod[i] : 0.0f))), c50);
        const bool wantShim = sh > 1.0e-4f;                                // its input is faded in and out over 5 ms, and it runs on until its lines hold only silence: no hard edge can come back an octave up
        shimRun = wantShim ? octave.memory() : std::max (0, shimRun - 16); if (shimRun == 0) back[0] = back[1] = 0.0f; shimOn = shimRun > 0;
        shimFade = std::min (1.0f, std::max (0.0f, shimFade + (wantShim ? 1.0f : -1.0f) * 16.0f / (float) (0.005 * sr))); rFeed.to (fxSmoothstep (shimFade));
        rShim.to (1.5f * sh); rOut.to (gLevel.step (s.level, c50) * (shimOn ? std::pow (10.0f, -0.1f * std::pow (sh, 2.2f)) : 1.0f));
        if (shimOn && shimSet == 0.0) { shimSet = 1.0; const double q = 1.41421356237; auto g = [&] (double f, double* a) { const double t = std::tan (3.14159265358979 * f / sr); a[0] = 1.0 / (1.0 + t * (t + q)); a[1] = t * a[0]; a[2] = t * a[1]; }; g (350.0, hpC); g (5200.0, lpC); }
        mixTo = std::min (1.0f, std::max (0.0f, p.mix + (p.mixMod != nullptr ? p.mixMod[i] : 0.0f))); if (mixCur < 0.0f) mixCur = mixTo;
        // --- spring or network
        const float spr = gSpring.step (ch == spring ? 1.0f : 0.0f, fxCoef (0.01, sr, 16)); springShare = spr < 1.0e-5f ? 0.0f : spr > 1.0f - 1.0e-5f ? 1.0f : spr; rSpring.to (springShare); springRuns = springShare > 0.0f || rSpring.v > 0.0f;
        if (ch != spring) calm = 0; else if (calm < (1 << 30)) calm += 16;
        netRuns = springShare < 1.0f || rSpring.v < 1.0f || (double) calm < 1.6 * (double) T * sr;                 // behind the spring the network fades out on its own and then rests
        // --- positions
        const float wish = std::min ((float) kMaxSize, std::max (0.15f, std::min (1.8f, std::max (0.35f, p.size * (p.sizeMod != nullptr && p.sizeMod[i] != 0.0f ? std::exp2 (p.sizeMod[i]) : 1.0f))) * s.size));
        const int preWish = 1 + (int) std::lround (std::min (100.0f, std::max (0.0f, p.preMs)) * 0.001 * sr);
        if (fresh) { fresh = false; place (0, wish, preWish); place (1, wish, preWish); fadeAt = -1; }
        else if (fadeAt < 0 && ((frozen == 0.0f && std::abs (wish - sizeOf[0]) > 1.0e-4f * wish) || preWish != preD[0])) { place (1, frozen == 0.0f ? wish : sizeOf[0], preWish); fadeAt = 0; coefKey[0] = -1.0f; }
        if (fadeAt >= 0)
        {
            if (fadeAt >= fadeLen) { place (0, sizeOf[1], preD[1]); for (int j = 0; j < kN; ++j) { gain[0][j] = gain[1][j]; gainStep[0][j] = gainStep[1][j] = 0.0f; } fadeAt = -1; coefKey[0] = -1.0f; blend = blendStep = 0.0f; }
            else { blend = fxSmoothstep ((float) fadeAt / (float) fadeLen); fadeAt += 16; blendStep = (fxSmoothstep ((float) fadeAt / (float) fadeLen) - blend) / 16.0f; }
        }
        const float open = 1.0f - frozen, key[7] = { T, lo, hi, hz, open, stageTo, fadeAt >= 0 ? (float) fadeAt : -1.0f };
        if (! std::equal (key, key + 7, coefKey)) { std::copy_n (key, 7, coefKey); coefs (T, lo, hi, hz, open); }
        // --- movement: 8 + 8 turning pairs, the angles run straight from grid point to grid point
        const double tau = 6.283185307179586;
        for (int q = 0; q < 8; ++q)
        {
            ph1[q] += (0.13 + 0.0375 * q) * 16.0 / sr; ph1[q] -= std::floor (ph1[q]); ph2[q] += (0.15 + 0.04 * q) * 16.0 / sr; ph2[q] -= std::floor (ph2[q]);
            const float a = mod * (float) std::sin (tau * ph1[q]), b = mod * (float) std::sin (tau * ph2[q]), v[4] = { std::cos (a), std::sin (a), std::cos (b), std::sin (b) };
            for (int k = 0; k < 4; ++k) { turn[k][q] = turnTo[k][q]; turnTo[k][q] = v[k]; if (! turning) turn[k][q] = v[k]; turnStep[k][q] = (turnTo[k][q] - turn[k][q]) / 16.0f; }
        }
        turning = true;
        if (springRuns)
        {
            springG = std::exp (-6.9077553f * (float) (0.037 * sr * (double) sizeOf[0]) / (T * (float) sr));
            const float f = std::min (5500.0f, 0.4f * (float) sr); springA = 1.0f - std::exp (-6.2831853f * f / (float) sr); springB = 1.0f - std::exp (-6.2831853f * 180.0f / (float) sr);
        }
    }
    void place (int set, float size, int preSamples) noexcept
    {
        static const int base[kN] = { 1481,1637,1811,2011,2221,2467,2729,3023,3347,3709,4099,4547,5023,5569,6163,6829 };
        sizeOf[set] = size; preD[set] = preSamples; for (int j = 0; j < kN; ++j) dist[set][j] = std::min (lineSize - 2, std::max (64, (int) std::lround (base[j] * (double) size * k48)));
        springD[set][0] = (int) (0.033 * size * sr); springD[set][1] = (int) (0.041 * size * sr);
    }
    // loss per round for the middle, and a shelf above and below for the other two times. open 1 = normal, 0 = frozen
    void coefs (float T, float lo, float hi, float hz, float open) noexcept
    {
        const float sm = mean1 + stageTo * mean2, mid = -6.9077553f / (T * (float) sr) * open, Kh = std::tan (3.14159265f * hz / (float) sr), Kl = std::tan (3.14159265f * 250.0f / (float) sr), bl = fadeAt >= 0 ? blend : 0.0f;
        for (int j = 0; j < kN; ++j)
        {
            const float d0 = (float) dist[0][j] + sm, d1 = (float) dist[1][j] + sm, d = d0 + bl * (d1 - d0);
            const float g0 = std::exp (mid * d0), g1 = std::exp (mid * d1); if (! gainSet) { gain[0][j] = g0; gain[1][j] = g1; }
            gainStep[0][j] = (g0 - gain[0][j]) / 16.0f; gainStep[1][j] = (g1 - gain[1][j]) / 16.0f;
            const float Gh = std::exp (mid * d * (1.0f / hi - 1.0f)), sh = std::sqrt (Gh), ah = 1.0f / (1.0f + Kh * sh), Gl = std::exp (mid * d * (1.0f / lo - 1.0f)), sl = std::sqrt (Gl), al = 1.0f / (1.0f + Kl / sl);
            h0[j] = (Gh + Kh * sh) * ah; h1[j] = (Kh * sh - Gh) * ah; h2[j] = (Kh * sh - 1.0f) * ah; l0[j] = (1.0f + Kl * sl) * al; l1[j] = (Kl * sl - 1.0f) * al; l2[j] = (Kl / sl - 1.0f) * al;
        }
        gainSet = true; gliding = 16;
    }

    void one (float inL, float inR, float& outL, float& outR) noexcept
    {
        float lowL, lowR, x[2]; bass.process (inL, inR, lowL, lowR, x[0], x[1]);
        inEnv = std::max (inEnv, std::abs (x[0]) + std::abs (x[1]));
        if (shimOn) for (int c = 0; c < 2; ++c) x[c] += 4.0f * soft (0.25f * rShim.v * back[c]);
        float early[2];
        const int pm = preSize - 1;
        F4 lowCut = F4::of (x[0], x[1], 0.0f, 0.0f); for (auto& z : hp) { const F4 q = F4::load (z), n = (q + F4::all (rHp.v) * (lowCut - q)).flushed (F4::all (1.0e-15f)); n.store (z); lowCut = lowCut - n; }      // low cut, 24 dB per octave, left and right together
        float cut[4]; lowCut.store (cut);
        for (int c = 0; c < 2; ++c)
        {
            auto& b = pre[c]; b[(size_t) pw] = cut[c];
            x[c] = readPre (b, 0); if (fadeAt >= 0) x[c] += blend * (readPre (b, 1) - x[c]);
            static const float g[2][8] = { { 0.48f,-0.41f,0.36f,-0.31f,0.27f,-0.23f,0.19f,-0.15f }, { -0.46f,0.40f,-0.35f,0.30f,-0.26f,0.22f,-0.18f,0.14f } };
            float s0 = 0.0f, s1 = 0.0f; for (int k = 0; k < 8; ++k) s0 += g[c][k] * b[(size_t) ((pw - preD[0] - erTap[c][k]) & pm)];
            if (fadeAt >= 0) { for (int k = 0; k < 8; ++k) s1 += g[c][k] * b[(size_t) ((pw - preD[1] - erTap[c][k]) & pm)]; s0 += blend * (s1 - s0); }
            early[c] = 0.42f * s0;
        }
        pw = (pw + 1) & pm;
        outL = outR = 0.0f;
        if (netRuns)
        {
            const float e0 = early[0] + 0.18f * early[1], e1 = early[1] + 0.18f * early[0], ei[2] = { e0, e1 }; float e[2], y[2]; static const float ag[4] = { 0.65f, 0.62f, 0.60f, 0.58f };
            float gk[4]; for (int k = 0; k < 4; ++k) gk[k] = std::min (0.78f, ag[k] * rAp.v);
            for (int c = 0; c < 2; ++c)
            {
                e[c] = 0.45f * ei[c] + 0.55f * erAp[c][1].run (erAp[c][0].run (ei[c], 0.60f), 0.55f);
                y[c] = x[c]; for (int k = 0; k < 4; ++k) y[c] = inAp[c][k].run (y[c], gk[k]);
                y[c] *= rGate.v * (1.0f - rSpring.v);
            }
            float tl, trr; network (y[0], y[1], tl, trr);
            const float eg = rEr.v * rGate.v * (1.0f - rSpring.v); outL = 0.25f * tl + eg * e[0]; outR = 0.25f * trr + eg * e[1];
        }
        if (shimOn)
        {
            float a, b; octave.process (rFeed.v * outL, rFeed.v * outR, a, b); rFeed.next(); D2 lp, h;
            shHp.process (D2::of ((double) a, (double) b), D2::all (hpC[0]), D2::all (hpC[1]), D2::all (hpC[2]), lp, h); shLp.process (h, D2::all (lpC[0]), D2::all (lpC[1]), D2::all (lpC[2]), lp, h); back[0] = (float) lp.low(); back[1] = (float) lp.high();
        }
        if (springRuns) { float a, b; springs (x[0], x[1], a, b); outL += rSpring.v * a; outR += rSpring.v * b; }
        for (auto* q : { &rEr, &rAp, &rHp, &rStage, &rGate, &rShim, &rSpring }) q->next();
        if (fadeAt >= 0) blend += blendStep;
    }
    float readPre (const std::vector<float>& b, int set) const noexcept { return b[(size_t) ((pw - (preD[set] - 1)) & (preSize - 1))]; }
    static float soft (float x) noexcept { return std::abs (x) < 0.02f ? x : std::tanh (x); }

    void network (float inL, float inR, float& outL, float& outR) noexcept
    {
        F4 v[4]; const int m = lineSize - 1;                              // four groups of four lines; every sum below is added up in the order of the lines
        auto read = [&] (const int* d, int j) { return F4::of (line[j][(size_t) ((w - d[j]) & m)], line[j + 1][(size_t) ((w - d[j + 1]) & m)], line[j + 2][(size_t) ((w - d[j + 2]) & m)], line[j + 3][(size_t) ((w - d[j + 3]) & m)]); };
        for (int g = 0; g < 4; ++g)
        {
            const int j = 4 * g; F4 x = read (dist[0], j);
            if (fadeAt >= 0) { const F4 a = x * F4::load (gain[0] + j); x = a + F4::all (blend) * (read (dist[1], j) * F4::load (gain[1] + j) - a); }
            else if (frozen < 1.0f) x = x * F4::load (gain[0] + j);
            if (frozen < 1.0f)
            {
                const F4 y = F4::load (h0 + j) * x + F4::load (h1 + j) * F4::load (hx + j) - F4::load (h2 + j) * F4::load (hy + j); x.store (hx + j); y.store (hy + j);
                x = F4::load (l0 + j) * y + F4::load (l1 + j) * F4::load (lx + j) - F4::load (l2 + j) * F4::load (ly + j); y.store (lx + j); x.store (ly + j);
            }
            else { x.store (hx + j); x.store (hy + j); x.store (lx + j); x.store (ly + j); x = x * F4::all (guard); }
            v[g] = x;
        }
        if (gliding > 0) { --gliding; for (int s = 0; s < 2; ++s) for (int j = 0; j < kN; ++j) gain[s][j] += gainStep[s][j]; }
        static const float cl[kN] = { 1,1,1,1,-1,-1,-1,-1,1,1,-1,-1,-1,-1,1,1 }, cr[kN] = { 1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1 };
        F4 sum = F4::zero(); for (int g = 0; g < 4; ++g) { F4 a = F4::load (cl + 4 * g) * v[g], b = F4::load (cr + 4 * g) * v[g], e = v[g] * v[g], none = F4::zero(); F4::turned (a, b, e, none); sum = sum + a + b + e + none; }
        float lre[4]; sum.store (lre); outL = lre[0]; outR = lre[1]; energy += ((double) lre[2] - energy) * energyC;
        // scattering: Hadamard, short delays, Hadamard, (longer delays, Hadamard), then the turning pairs
        static const float n1[kN] = { 1,-1,1,1,-1,1,-1,-1,1,-1,-1,1,1,-1,1,-1 }, n2[kN] = { -1,1,1,-1,1,-1,1,1,-1,1,-1,-1,1,-1,-1,1 };
        const int sm = scSize - 1; auto put = [&] (std::vector<float>& to) { float* p = to.data() + (size_t) (w & sm) * kN; for (int g = 0; g < 4; ++g) v[g].store (p + 4 * g); };
        auto late = [&] (const std::vector<float>& from, const int* d, const float* sign, F4* u)
        {
            const float* p = from.data(); auto at = [&] (int j) { return p[(size_t) (((w - d[j]) & sm) * kN + j)]; };
            for (int j = 0; j < kN; j += 4) u[j / 4] = F4::load (sign + j) * F4::of (at (j), at (j + 1), at (j + 2), at (j + 3));
            hadamard (u);
        };
        hadamard (v); put (scatter1); late (scatter1, sc1, n1, v); put (scatter2);
        if (stageTo > 0.0f || rStage.v > 0.0f) { F4 u[4]; late (scatter2, sc2, n2, u); for (int g = 0; g < 4; ++g) v[g] = v[g] + F4::all (rStage.v) * (u[g] - v[g]); }
        // lines 2q and 2q + 1 turn, then 2q + 1 and 2q + 2 (the last one with line 0): even and odd lines apart, for the second turn the even ones move up by one
        auto spin = [&] (F4* s, F4* t, int k) { for (int g = 0; g < 2; ++g) { const F4 c = F4::load (turn[k] + 4 * g), d = F4::load (turn[k + 1] + 4 * g), x = s[g], y = t[g]; s[g] = x * c - y * d; t[g] = x * d + y * c; } };
        F4 even[2] { F4::evens (v[0], v[1]), F4::evens (v[2], v[3]) }, odd[2] { F4::odds (v[0], v[1]), F4::odds (v[2], v[3]) }; spin (even, odd, 0);
        F4 next[2] { F4::shifted (even[0], even[1]), F4::shifted (even[1], even[0]) }; spin (odd, next, 2);
        for (int k = 0; k < 4; ++k) for (int q = 0; q < 8; q += 4) (F4::load (turn[k] + q) + F4::load (turnStep[k] + q)).store (turn[k] + q);
        const float a = inL * 0.35355339f, b = inR * 0.35355339f; const F4 toOdd = F4::of (b, -b, b, -b), toNext = F4::of (-a, a, -a, a); float o[8], e[8];      // lines 0, 1 get left, right; 2, 3 the same turned over, and so on
        for (int g = 0; g < 2; ++g) { (odd[g] + toOdd).store (o + 4 * g); (next[g] + toNext).store (e + 4 * g); }
        for (int q = 0; q < 8; ++q) { line[2 * q + 1][(size_t) w] = o[q]; line[(2 * q + 2) & 15][(size_t) w] = e[q]; }
        w = (w + 1) & m;
    }

    // Spring: per channel a loop with 24 stretched allpasses (principle of Parker 2011): high partials run later than low ones, every round more so - the chirp of a spring tank
    void springs (float inL, float inR, float& outL, float& outR) noexcept
    {
        const int m = springSize - 1; float y[2]; const float x[2] = { inL, inR }, a = 0.72f;
        for (int c = 0; c < 2; ++c)
        {
            float v = springLine[c][(size_t) ((sw - springD[0][c]) & m)]; if (fadeAt >= 0) v += blend * (springLine[c][(size_t) ((sw - springD[1][c]) & m)] - v);
            v = v * springG + 0.6f * rSpring.v * x[c];                    // fades in with the share: the tank would otherwise answer a hard beginning
            springLp[c] = fxFlush (springLp[c] + springA * (v - springLp[c])); springLp2[c] = fxFlush (springLp2[c] + springA * (springLp[c] - springLp2[c])); v = springLp2[c];
            float* st = springAp.data() + (size_t) (c * kSections * stretch + saw * kSections);
            for (int k = 0; k < kSections; ++k) { const float z = st[k], u = v - a * z; st[k] = u; v = a * u + z; }
            y[c] = v;
        }
        if (++saw >= stretch) saw = 0;
        for (int c = 0; c < 2; ++c)
        {
            float v = 0.985f * y[c] + (c == 0 ? 0.1725f : -0.1725f) * y[1 - c];                                              // a small loss-free exchange between the two springs
            springHp[c] = fxFlush (springHp[c] + springB * (v - springHp[c])); v -= springHp[c]; springLine[c][(size_t) sw] = 2.0f * soft (0.5f * v);
        }
        sw = (sw + 1) & m; outL = 1.5f * y[0]; outR = 1.5f * y[1];
    }

    double sr = 48000.0, k48 = 1.0; int lineSize = 32768, scSize = 256, preSize = 8192, springSize = 8192, stretch = 6, fadeLen = 960, sc1[kN] {}, sc2[kN] {}, erTap[2][8] {}; float mean1 = 42.06f, mean2 = 102.69f, mixCoef = 0.002f;
    std::vector<float> line[kN], scatter1, scatter2, pre[2], springLine[2], springAp; Allpass inAp[2][4], erAp[2][2]; FxSplit bass; OctaveUp octave; Tpt2Pair shHp, shLp;
    FxGlide gTime, gLo, gHi, gHz, gEr, gMod, gAp, gLow, gShim, gStage, gSpring, gLevel; Ramp rEr, rAp, rHp, rStage, rGate, rShim, rSpring, rOut, rFeed;
    int w = 0, pw = 0, sw = 0, saw = 0, count = 0, fadeAt = -1, filling = 0, calm = 0, shimRun = 0, settle = 0, gliding = 0, dist[2][kN] {}, preD[2] { 1, 1 }, springD[2][2] {};
    float sizeOf[2] { 1, 1 }, gain[2][kN] {}, gainStep[2][kN] {}, h0[kN] {}, h1[kN] {}, h2[kN] {}, l0[kN] {}, l1[kN] {}, l2[kN] {}, hx[kN] {}, hy[kN] {}, lx[kN] {}, ly[kN] {}, turn[4][8] {}, turnTo[4][8] {}, turnStep[4][8] {}, coefKey[7] {};
    float shimFade = 0, hp[4][4] {}, springLp[2] {}, springLp2[2] {}, springHp[2] {}, springHp2[2] {}, back[2] {}, stageTo = 1, inEnv = 0, frozen = 0, guard = 1, mixCur = -1, mixTo = 0, blend = 0, blendStep = 0,
          springShare = 0, springG = 0.5f, springA = 0.5f, springB = 0.02f;
    double ph1[8] {}, ph2[8] {}, energy = 0, reference = 0, energyC = 0.00005, hpC[3] {}, lpC[3] {}, shimSet = 0; bool fresh = true, shimOn = false, netRuns = true, springRuns = false, turning = false, gainSet = false;
};
}
