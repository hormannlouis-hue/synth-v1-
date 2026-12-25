#pragma once
// SSE2 belongs to every x86-64 machine, so it is used without asking. No FMA, no AVX: the results have to be the same bits as the plain code,
// operation for operation. Everything built on this has a plain fallback for other processors.
#if defined (__SSE2__) || defined (_M_X64) || (defined (_M_IX86_FP) && _M_IX86_FP >= 2)
 #define WTS_SSE2 1
 #include <emmintrin.h>
#else
 #define WTS_SSE2 0
#endif

namespace wts
{
// Two doubles side by side, with the operations the voice filters need. Each lane gives the bits of the plain operation.
#if WTS_SSE2
struct D2
{
    __m128d v;
    static D2 of (double a, double b) noexcept { return { _mm_set_pd (b, a) }; }
    static D2 all (double a) noexcept { return { _mm_set1_pd (a) }; }
    static D2 fromFloats (const float* p) noexcept { return { _mm_cvtps_pd (_mm_castpd_ps (_mm_load_sd (reinterpret_cast<const double*> (p)))) }; }
    void toFloats (float* p) const noexcept { _mm_store_sd (reinterpret_cast<double*> (p), _mm_castps_pd (_mm_cvtpd_ps (v))); }
    D2 rounded() const noexcept { return { _mm_cvtps_pd (_mm_cvtpd_ps (v)) }; }      // through float and back
    double at (int k) const noexcept { return _mm_cvtsd_f64 (k == 0 ? v : _mm_unpackhi_pd (v, v)); }
    D2 operator+ (D2 o) const noexcept { return { _mm_add_pd (v, o.v) }; }
    D2 operator- (D2 o) const noexcept { return { _mm_sub_pd (v, o.v) }; }
    D2 operator* (D2 o) const noexcept { return { _mm_mul_pd (v, o.v) }; }
    D2 operator/ (D2 o) const noexcept { return { _mm_div_pd (v, o.v) }; }
    static D2 clamp (D2 x, double lo, double hi) noexcept { return { _mm_max_pd (_mm_set1_pd (lo), _mm_min_pd (_mm_set1_pd (hi), x.v)) }; }      // operands in this order: NaN stays NaN
    static __m128d mag (D2 x) noexcept { return _mm_andnot_pd (_mm_set1_pd (-0.0), x.v); }
    static bool anyAbsAbove (D2 x, double t) noexcept { return _mm_movemask_pd (_mm_cmpnle_pd (mag (x), _mm_set1_pd (t))) != 0; }                 // true for NaN, too
    static bool anyAbsBelow (D2 x, double t) noexcept { return _mm_movemask_pd (_mm_cmplt_pd (mag (x), _mm_set1_pd (t))) != 0; }
    static D2 absBelow (D2 x, double t, D2 yes, D2 no) noexcept { const __m128d m = _mm_cmplt_pd (mag (x), _mm_set1_pd (t)); return { _mm_or_pd (_mm_and_pd (m, yes.v), _mm_andnot_pd (m, no.v)) }; }
    static bool allEqual (D2 a, D2 b) noexcept { return _mm_movemask_pd (_mm_cmpeq_pd (a.v, b.v)) == 3; }
};
#else
struct D2
{
    double v[2];
    static D2 of (double a, double b) noexcept { return { { a, b } }; }
    static D2 all (double a) noexcept { return { { a, a } }; }
    static D2 fromFloats (const float* p) noexcept { return { { (double) p[0], (double) p[1] } }; }
    void toFloats (float* p) const noexcept { p[0] = (float) v[0]; p[1] = (float) v[1]; }
    D2 rounded() const noexcept { return { { (double) (float) v[0], (double) (float) v[1] } }; }
    double at (int k) const noexcept { return v[k]; }
    D2 operator+ (D2 o) const noexcept { return { { v[0] + o.v[0], v[1] + o.v[1] } }; }
    D2 operator- (D2 o) const noexcept { return { { v[0] - o.v[0], v[1] - o.v[1] } }; }
    D2 operator* (D2 o) const noexcept { return { { v[0] * o.v[0], v[1] * o.v[1] } }; }
    D2 operator/ (D2 o) const noexcept { return { { v[0] / o.v[0], v[1] / o.v[1] } }; }
    static double cl (double x, double lo, double hi) noexcept { return x < lo ? lo : (x > hi ? hi : x); }
    static D2 clamp (D2 x, double lo, double hi) noexcept { return { { cl (x.v[0], lo, hi), cl (x.v[1], lo, hi) } }; }
    static double mag (double x) noexcept { return x < 0.0 ? -x : x; }
    static bool anyAbsAbove (D2 x, double t) noexcept { return ! (mag (x.v[0]) <= t) || ! (mag (x.v[1]) <= t); }
    static bool anyAbsBelow (D2 x, double t) noexcept { return mag (x.v[0]) < t || mag (x.v[1]) < t; }
    static D2 absBelow (D2 x, double t, D2 yes, D2 no) noexcept { return { { mag (x.v[0]) < t ? yes.v[0] : no.v[0], mag (x.v[1]) < t ? yes.v[1] : no.v[1] } }; }
    static bool allEqual (D2 a, D2 b) noexcept { return a.v[0] == b.v[0] && a.v[1] == b.v[1]; }
};
#endif
}
