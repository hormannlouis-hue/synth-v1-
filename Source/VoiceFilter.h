#pragma once
#include "Filter2.h"
#include "SvfFilter.h"
#include "Simd.h"

namespace wts
{
// The two filters of many voices at once. Every voice brings one or two channels ("lanes"); two lanes are computed side by side, and for every sample all
// lanes take their turn before the next sample starts. A filter waits for its own last result, so one voice alone leaves the processor idle most of the time;
// with several of them under way it is busy. Each lane does exactly the operations of Svf::process and Filter2::process, in the same order: the same bits.
class VoiceFilterBank
{
public:
    static constexpr int kMaxLanes = 32, kMaxSamples = 16;
    struct Lane { Svf* svf; Filter2* second; int type; float* io; };      // io: the samples of this stretch, filtered in place

    void clear() noexcept { count = 0; }
    void add (Svf& a, Filter2& b, int type, float* samples) noexcept { lanes[count++] = { &a, &b, type, samples }; }

    // Filter 2 alone, for sounds where something sits between the filters. Filter 1 alone is a lane of type Off.
    void processSecond (int from, int to) noexcept
    {
        if (to <= from) return;
        for (int type = 1; type <= Filter2::SallenKeyV2; ++type)
        {
            int n = 0; for (int k = 0; k < count; ++k) if (lanes[k].type == type) pick[n++] = &lanes[k];
            if ((n & 1) != 0) pick[n] = nullptr;
            const int pairs = (n + 1) / 2;
            for (int p = 0; p < pairs; ++p) load (p, pick[2 * p], pick[2 * p + 1], type, from, to);
            switch (type)
            {
                case Filter2::Ladder:    runSecond<Filter2::Ladder> (pairs, to - from); break;
                case Filter2::SallenKey: runSecond<Filter2::SallenKey> (pairs, to - from); break;
                case Filter2::LadderV2:  runSecond<Filter2::LadderV2> (pairs, to - from); break;
                default:                 runSecond<Filter2::SallenKeyV2> (pairs, to - from); break;
            }
            for (int p = 0; p < pairs; ++p) { store (p, 0, *pick[2 * p], from, to); if (pick[2 * p + 1] != nullptr) store (p, 1, *pick[2 * p + 1], from, to); }
        }
    }

    void process (Svf::Mode mode, int from, int to) noexcept
    {
        if (to <= from) return;
        unsigned kinds = 0; for (int k = 0; k < count; ++k) kinds |= 1u << lanes[k].type;
        for (int type = 0; kinds != 0; ++type, kinds >>= 1)
        {
            if ((kinds & 1u) == 0) continue;
            int n = 0; for (int k = 0; k < count; ++k) if (lanes[k].type == type) pick[n++] = &lanes[k];
            if ((n & 1) != 0) { pick[n] = nullptr; }
            const int pairs = (n + 1) / 2;
            for (int p = 0; p < pairs; ++p) load (p, pick[2 * p], pick[2 * p + 1], type, from, to);
            switch (mode)
            {
                case Svf::Highpass: byType<Svf::Highpass> (type, pairs, to - from); break;
                case Svf::Bandpass: byType<Svf::Bandpass> (type, pairs, to - from); break;
                default:            byType<Svf::Lowpass>  (type, pairs, to - from); break;
            }
            for (int p = 0; p < pairs; ++p) { store (p, 0, *pick[2 * p], from, to); if (pick[2 * p + 1] != nullptr) store (p, 1, *pick[2 * p + 1], from, to); }
        }
    }

private:
    struct First { D2 ic1, ic2, a1, a2, a3, kk; };
    struct Second
    {
        D2 s0, s1, s2, s3, satP, satZ, satF, dcX, dcY;                    // state (satZ, satF: last argument and value of the antiderivative)
        D2 G, one, k, c1, c2, c3, den, inGain, out, pre, preNorm, bias, biasT, dcR, clip, clipInvOne, Gk;      // constant during a stretch
    };
    static D2 tanhOf (D2 x) noexcept      // Filter2::fastTanh; at +-3 the quotient is exactly +-1, so clamping the argument replaces the two branches
    {
        x = D2::clamp (x, -3.0, 3.0); const D2 q = x * x;
        return x * (D2::all (27.0) + q) / (D2::all (27.0) + D2::all (9.0) * q);
    }

    WTS_INLINE void load (int p, const Lane* a, const Lane* b, int type, int from, int to) noexcept
    {
        First& f = first[p]; Second& g = second[p];
        const Lane* const l[2] { a, b != nullptr ? b : a };                // a lane without a partner runs twice, the copy is thrown away
        auto s1 = [&] (double Svf::* m) { return D2::of (l[0]->svf->*m, l[1]->svf->*m); };
        f.ic1 = s1 (&Svf::ic1); f.ic2 = s1 (&Svf::ic2); f.a1 = s1 (&Svf::a1); f.a2 = s1 (&Svf::a2); f.a3 = s1 (&Svf::a3); f.kk = s1 (&Svf::kk);
        const float *x = l[0]->io + from, *y = l[1]->io + from; for (int i = 0; i < to - from; ++i) { io[p][2 * i] = x[i]; io[p][2 * i + 1] = y[i]; }
        if (type == Filter2::Off) return;
        const Filter2 &u = *l[0]->second, &v = *l[1]->second;
        auto s2 = [&] (double Filter2::* m) { return D2::of (u.*m, v.*m); };
        g.s0 = D2::of (u.s[0], v.s[0]); g.s1 = D2::of (u.s[1], v.s[1]); g.s2 = D2::of (u.s[2], v.s[2]); g.s3 = D2::of (u.s[3], v.s[3]);
        const D2 one = D2::all (1.0), G = s2 (&Filter2::G), G2 = G * G; g.G = G; g.one = one - G; g.pre = s2 (&Filter2::pre);
        if (type == Filter2::Ladder || type == Filter2::LadderV2)
        {
            g.k = type == Filter2::Ladder ? s2 (&Filter2::kLadder) : s2 (&Filter2::kLadderV2);
            g.c3 = G2 * G * g.one; g.c2 = G2 * g.one; g.c1 = G * g.one; g.den = one + g.k * (G2 * G2); g.inGain = s2 (&Filter2::inGain); g.out = s2 (&Filter2::ladderOut);
        }
        if (type == Filter2::Ladder || type == Filter2::SallenKey) g.preNorm = D2::of (u.pre > 1.0 ? std::sqrt (u.pre) : 1.0, v.pre > 1.0 ? std::sqrt (v.pre) : 1.0);
        else
        {
            g.preNorm = s2 (&Filter2::preNorm); g.satP = s2 (&Filter2::satP); g.satZ = s2 (&Filter2::satZ); g.satF = s2 (&Filter2::satF);
            g.bias = type == Filter2::LadderV2 ? s2 (&Filter2::biasAdd) : D2::all (Filter2::kSkBias) + s2 (&Filter2::biasAdd); g.biasT = tanhOf (g.bias);
        }
        if (type == Filter2::SallenKey) { g.k = s2 (&Filter2::kSk); g.c1 = G * g.one * g.k; g.c2 = G * g.k * g.one; g.c3 = g.k * g.one; g.den = one - g.c1; }
        if (type == Filter2::SallenKeyV2)
        {
            g.k = D2::all (2.05) * s2 (&Filter2::r); g.Gk = G * g.k; g.clip = s2 (&Filter2::clipC) * D2::all (Filter2::kClipD); g.clipInvOne = s2 (&Filter2::clipInv) * g.one;
            g.dcX = s2 (&Filter2::dcX); g.dcY = s2 (&Filter2::dcY); g.dcR = s2 (&Filter2::dcR);
        }
    }
    void store (int p, int k, const Lane& l, int from, int to) noexcept
    {
        const First& f = first[p]; const Second& g = second[p];
        l.svf->ic1 = f.ic1.at (k); l.svf->ic2 = f.ic2.at (k);
        for (int i = 0; i < to - from; ++i) l.io[from + i] = io[p][2 * i + k];
        if (l.type == Filter2::Off) return;
        Filter2& u = *l.second; u.s[0] = g.s0.at (k); u.s[1] = g.s1.at (k); u.s[2] = g.s2.at (k); u.s[3] = g.s3.at (k);
        if (l.type == Filter2::LadderV2 || l.type == Filter2::SallenKeyV2) { u.satP = g.satP.at (k); u.satZ = g.satZ.at (k); u.satF = g.satF.at (k); }
        if (l.type == Filter2::SallenKeyV2) { u.dcX = g.dcX.at (k); u.dcY = g.dcY.at (k); }
    }

    template <Svf::Mode M> void byType (int type, int pairs, int n) noexcept
    {
        switch (type)
        {
            case Filter2::Ladder:      run<M, Filter2::Ladder> (pairs, n); break;
            case Filter2::SallenKey:   run<M, Filter2::SallenKey> (pairs, n); break;
            case Filter2::LadderV2:    run<M, Filter2::LadderV2> (pairs, n); break;
            case Filter2::SallenKeyV2: run<M, Filter2::SallenKeyV2> (pairs, n); break;
            default:                   run<M, Filter2::Off> (pairs, n); break;
        }
    }
    template <Svf::Mode M, int T> void run (int pairs, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
            for (int p = 0; p < pairs; ++p)
            {
                First& f = first[p]; float* const at = io[p] + 2 * i;
                const D2 x = D2::fromFloats (at), v3 = x - f.ic2, v1 = f.a1 * f.ic1 + f.a2 * v3, v2 = f.ic2 + f.a2 * f.ic1 + f.a3 * v3;
                f.ic2 = v2 + v2 - f.ic2;
                D2 b = f.kk * (v1 + v1 - f.ic1);
                if constexpr (Svf::kStateSat) { if (D2::anyAbsAbove (b, 1.5)) b = D2::of (Svf::stateSat (b.at (0)), Svf::stateSat (b.at (1))); f.ic1 = b / f.kk; }
                else f.ic1 = v1 + v1 - f.ic1;
                D2 y;
                if constexpr (M == Svf::Lowpass) y = v2; else if constexpr (M == Svf::Bandpass) y = f.kk * v1; else y = x - f.kk * v1 - v2;
                if constexpr (T != Filter2::Off) y = stage<T> (second[p], y.rounded());
                y.toFloats (at);
            }
    }

    template <int T> void runSecond (int pairs, int n) noexcept
    {
        for (int i = 0; i < n; ++i) for (int p = 0; p < pairs; ++p) { float* const at = io[p] + 2 * i; stage<T> (second[p], D2::fromFloats (at)).toFloats (at); }
    }

    static WTS_INLINE D2 drive (Second& g, D2 x) noexcept      // Filter2::driveV2
    {
        const D2 half = D2::all (0.5), p = g.pre * x * half, z = p + g.bias, z1 = g.satP + g.bias, dz = z - z1;
        const D2 F = D2::of (Filter2::fastTanhInt (z.at (0)), Filter2::fastTanhInt (z.at (1)));
        const D2 F1 = D2::allEqual (z1, g.satZ) ? g.satF : D2::of (Filter2::fastTanhInt (z1.at (0)), Filter2::fastTanhInt (z1.at (1)));
        D2 y = (F - F1) / dz;
        if (D2::anyAbsBelow (dz, 1.0e-4)) y = D2::absBelow (dz, 1.0e-4, tanhOf (half * (z + z1)), y);
        g.satP = p; g.satZ = z; g.satF = F;
        return D2::all (Filter2::kSatV) * (y - g.biasT) * g.preNorm;
    }

    template <int T> static WTS_INLINE D2 stage (Second& g, D2 xin) noexcept
    {
        const D2 one = D2::all (1.0), two = D2::all (2.0), half = D2::all (0.5);
        if constexpr (T == Filter2::Ladder || T == Filter2::LadderV2)
        {
            constexpr bool v2 = T == Filter2::LadderV2; static_assert (Filter2::kStageV == 2.0 && Filter2::kSatV == 2.0 && Filter2::kHeadroom == 0.5);
            const D2 x = v2 ? half * drive (g, xin) : tanhOf (g.pre * xin) / g.preNorm;
            const D2 S = g.c3 * g.s0 + g.c2 * g.s1 + g.c1 * g.s2 + g.one * g.s3, u = (x * g.inGain - g.k * S) / g.den;
            auto sat = [&] (D2 a) noexcept { return v2 ? two * tanhOf (a * half) : tanhOf (a); };
            auto pole = [&] (D2 in, D2& s) noexcept { const D2 v = (in - s) * g.G, y = v + s; s = y + v; return y; };
            const D2 y0 = pole (sat (u), g.s0), y1 = pole (sat (y0), g.s1), y2 = pole (sat (y1), g.s2), y3 = pole (sat (y2), g.s3);
            return v2 ? y3 * g.out : y3;
        }
        else if constexpr (T == Filter2::SallenKey)
        {
            const D2 x = tanhOf (g.pre * xin) / g.preNorm, v1 = (x - g.s0) * g.G, y1 = v1 + g.s0; g.s0 = y1 + v1;
            const D2 y2 = tanhOf ((g.G * y1 + g.one * g.s1 - g.c2 * g.s2) / g.den);
            const D2 v2 = (y1 + g.c3 * (y2 - g.s2) - g.s1) * g.G; g.s1 = v2 + g.s1 + v2;
            const D2 v3 = (y2 - g.s2) * g.G; g.s2 = v3 + g.s2 + v3;
            return y2;
        }
        else
        {
            const D2 A = D2::all (Filter2::kClipA), D = D2::all (Filter2::kClipD), F0 = D2::all (Filter2::kClipF0), S0 = D2::all (Filter2::kClipS0), c27 = D2::all (27.0), c9 = D2::all (9.0), c3 = D2::all (3.0);
            const D2 d = drive (g, xin), dc = d - g.dcX + g.dcR * g.dcY; g.dcX = d; g.dcY = dc;
            const D2 x = half * dc, v1 = (x - g.s0) * g.G, y1 = v1 + g.s0; g.s0 = y1 + v1;
            D2 y2 = g.s1 + g.G * (y1 - g.s1); const D2 base = g.G * y1 + g.one * g.s1;
            for (int it = 0; it < 2; ++it)
            {
                const D2 z = D2::clamp ((g.clipInvOne * (y2 - g.s2) + A) / D, -3.0, 3.0), q2 = z * z, q = c3 + q2, t9 = c9 - q2;      // at +-3: f = +-1 and df = 0, as outside
                const D2 f = z * (c27 + q2) / (c27 + c9 * q2), df = t9 * t9 / (c9 * q * q), dv = g.clip * (f - F0) / S0, slope = df / S0 * g.one;
                y2 = y2 - (y2 - base - g.Gk * dv) / (one - g.Gk * slope);
            }
            const D2 dv = g.clip * (tanhOf ((g.clipInvOne * (y2 - g.s2) + A) / D) - F0) / S0;
            const D2 v2 = (y1 + g.k * dv - g.s1) * g.G, y = v2 + g.s1; g.s1 = y + v2;
            const D2 v3 = (y - g.s2) * g.G; g.s2 = v3 + g.s2 + v3;
            return y * two;
        }
    }

    int count = 0; Lane lanes[kMaxLanes] {}; const Lane* pick[kMaxLanes + 1] {};
    First first[kMaxLanes / 2] {}; Second second[kMaxLanes / 2] {};
    alignas (16) float io[kMaxLanes / 2][2 * kMaxSamples] {};
};
}
