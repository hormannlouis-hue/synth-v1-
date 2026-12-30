#pragma once
// Four floats or two doubles at a time for the audio thread: SSE2 where it exists (every x86-64 machine), plain arrays elsewhere. Every operation is one IEEE operation per value, no fused or approximate ones,
// so code written with it gives the same bits as the scalar form as long as the order of the operations is the same.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
 #include <emmintrin.h>
 #define WTS_SSE2 1
#else
 #define WTS_SSE2 0
#endif

// For small functions of the audio path that the compiler stops inlining as soon as a second place uses them; it costs a few percent of the whole render time
#if defined(_MSC_VER)
 #define WTS_INLINE __forceinline
#else
 #define WTS_INLINE inline __attribute__ ((always_inline))
#endif

namespace wts
{
// four floats at a time; plain arrays where SSE2 is missing
#if WTS_SSE2
struct F4
{
    __m128 v;
    static F4 load (const float* p) noexcept { return { _mm_loadu_ps (p) }; }
    static F4 all (float x) noexcept { return { _mm_set1_ps (x) }; }
    static F4 zero() noexcept { return { _mm_setzero_ps() }; }
    void store (float* p) const noexcept { _mm_storeu_ps (p, v); }
    F4 operator+ (F4 o) const noexcept { return { _mm_add_ps (v, o.v) }; }
    F4 operator- (F4 o) const noexcept { return { _mm_sub_ps (v, o.v) }; }
    F4 operator* (F4 o) const noexcept { return { _mm_mul_ps (v, o.v) }; }
    F4 abs() const noexcept { return { _mm_andnot_ps (_mm_set1_ps (-0.0f), v) }; }
    F4 withSignOf (F4 s) const noexcept { const auto m = _mm_set1_ps (-0.0f); return { _mm_or_ps (_mm_andnot_ps (m, v), _mm_and_ps (m, s.v)) }; }
    float sum() const noexcept { const auto a = _mm_add_ps (v, _mm_movehl_ps (v, v)); return _mm_cvtss_f32 (_mm_add_ss (a, _mm_shuffle_ps (a, a, 1))); }
    F4 operator/ (F4 o) const noexcept { return { _mm_div_ps (v, o.v) }; }
    F4 atLeast (F4 o) const noexcept { return { _mm_max_ps (v, o.v) }; }                                      // std::max (o, *this) and std::min (o, *this), to the bit
    F4 atMost (F4 o) const noexcept { return { _mm_min_ps (v, o.v) }; }
    F4 above (F4 o) const noexcept { return { _mm_cmpgt_ps (v, o.v) }; }                                     // masks: only for the three below
    F4 either (F4 o) const noexcept { return { _mm_or_ps (v, o.v) }; }
    F4 flushed (F4 least) const noexcept { return { _mm_andnot_ps (_mm_cmplt_ps (abs().v, least.v), v) }; }   // 0 where it is smaller than `least`
    F4 keep (F4 mask) const noexcept { return { _mm_and_ps (v, mask.v) }; }                                   // 0 where the mask is off
    F4 orElse (F4 mask, F4 o) const noexcept { return { _mm_or_ps (_mm_and_ps (mask.v, v), _mm_andnot_ps (mask.v, o.v)) }; }
    F4 whole() const noexcept { return { _mm_cvtepi32_ps (_mm_cvttps_epi32 (v)) }; }                          // towards zero
    void storeInt (int32_t* p) const noexcept { _mm_storeu_si128 (reinterpret_cast<__m128i*> (p), _mm_cvttps_epi32 (v)); }
    static F4 bytes (const uint8_t* p) noexcept { int32_t x; std::memcpy (&x, p, 4); const auto z = _mm_setzero_si128(); return { _mm_cvtepi32_ps (_mm_unpacklo_epi16 (_mm_unpacklo_epi8 (_mm_cvtsi32_si128 (x), z), z)) }; }
    static void bytePairs (const uint8_t* p, const int32_t* at, F4& a, F4& b) noexcept                        // a = p[at], b = p[at + 1]
    {
        auto two = [p] (int32_t i) { uint16_t x; std::memcpy (&x, p + i, 2); return (int) x; };
        const auto x = _mm_insert_epi16 (_mm_insert_epi16 (_mm_insert_epi16 (_mm_cvtsi32_si128 (two (at[0])), two (at[1]), 2), two (at[2]), 4), two (at[3]), 6);
        a.v = _mm_cvtepi32_ps (_mm_and_si128 (x, _mm_set1_epi32 (255))); b.v = _mm_cvtepi32_ps (_mm_srli_epi32 (x, 8));
    }
    static F4 powerOf2 (F4 i) noexcept { return { _mm_castsi128_ps (_mm_slli_epi32 (_mm_add_epi32 (_mm_cvttps_epi32 (i.v), _mm_set1_epi32 (127)), 23)) }; }      // of whole numbers
    void split (F4& exponent, F4& mantissa) const noexcept                                                    // positive numbers: 2^exponent * mantissa (1 .. 2)
    {
        const auto i = _mm_castps_si128 (v); exponent.v = _mm_cvtepi32_ps (_mm_sub_epi32 (_mm_srli_epi32 (i, 23), _mm_set1_epi32 (127)));
        mantissa.v = _mm_castsi128_ps (_mm_or_si128 (_mm_and_si128 (i, _mm_set1_epi32 (0x7fffff)), _mm_set1_epi32 (0x3f800000)));
    }
    static F4 leaning (const double* a, const double* b, double x) noexcept                                   // (float) (a + x * b)
    {
        const auto q = _mm_set1_pd (x); return { _mm_movelh_ps (_mm_cvtpd_ps (_mm_add_pd (_mm_loadu_pd (a), _mm_mul_pd (q, _mm_loadu_pd (b)))), _mm_cvtpd_ps (_mm_add_pd (_mm_loadu_pd (a + 2), _mm_mul_pd (q, _mm_loadu_pd (b + 2))))) };
    }
    static void turned (F4& a, F4& b, F4& c, F4& d) noexcept { _MM_TRANSPOSE4_PS (a.v, b.v, c.v, d.v); }
    static F4 of (float a, float b, float c, float d) noexcept { return { _mm_unpacklo_ps (_mm_unpacklo_ps (_mm_set_ss (a), _mm_set_ss (c)), _mm_unpacklo_ps (_mm_set_ss (b), _mm_set_ss (d))) }; }
    // rearranging: (a, b) is one row of eight
    static F4 evens (F4 a, F4 b) noexcept { return { _mm_shuffle_ps (a.v, b.v, _MM_SHUFFLE (2, 0, 2, 0)) }; }      // a0 a2 b0 b2
    static F4 odds (F4 a, F4 b) noexcept { return { _mm_shuffle_ps (a.v, b.v, _MM_SHUFFLE (3, 1, 3, 1)) }; }       // a1 a3 b1 b3
    static F4 zipLow (F4 a, F4 b) noexcept { return { _mm_unpacklo_ps (a.v, b.v) }; }                              // a0 b0 a1 b1
    static F4 zipHigh (F4 a, F4 b) noexcept { return { _mm_unpackhi_ps (a.v, b.v) }; }                             // a2 b2 a3 b3
    static F4 lowHalves (F4 a, F4 b) noexcept { return { _mm_movelh_ps (a.v, b.v) }; }                             // a0 a1 b0 b1
    static F4 highHalves (F4 a, F4 b) noexcept { return { _mm_movehl_ps (b.v, a.v) }; }                            // a2 a3 b2 b3
    static F4 shifted (F4 a, F4 b) noexcept { return { _mm_shuffle_ps (_mm_move_ss (a.v, b.v), _mm_move_ss (a.v, b.v), _MM_SHUFFLE (0, 3, 2, 1)) }; }      // a1 a2 a3 b0
    static F4 turns (const uint32_t* p, uint32_t add) noexcept { return { _mm_mul_ps (_mm_cvtepi32_ps (_mm_add_epi32 (_mm_loadu_si128 (reinterpret_cast<const __m128i*> (p)), _mm_set1_epi32 ((int) add))), _mm_set1_ps (1.0f / 4294967296.0f)) }; }
};
#else
struct F4
{
    float v[4];
    template <typename Fn> static F4 make (Fn f) noexcept { F4 r; for (int i = 0; i < 4; ++i) r.v[i] = f (i); return r; }
    static F4 load (const float* p) noexcept { return make ([&] (int i) { return p[i]; }); }
    static F4 all (float x) noexcept { return make ([&] (int) { return x; }); }
    static F4 zero() noexcept { return all (0.0f); }
    void store (float* p) const noexcept { for (int i = 0; i < 4; ++i) p[i] = v[i]; }
    F4 operator+ (F4 o) const noexcept { return make ([&] (int i) { return v[i] + o.v[i]; }); }
    F4 operator- (F4 o) const noexcept { return make ([&] (int i) { return v[i] - o.v[i]; }); }
    F4 operator* (F4 o) const noexcept { return make ([&] (int i) { return v[i] * o.v[i]; }); }
    F4 abs() const noexcept { return make ([&] (int i) { return std::abs (v[i]); }); }
    F4 withSignOf (F4 s) const noexcept { return make ([&] (int i) { return std::copysign (v[i], s.v[i]); }); }
    float sum() const noexcept { return v[0] + v[1] + v[2] + v[3]; }
    F4 operator/ (F4 o) const noexcept { return make ([&] (int i) { return v[i] / o.v[i]; }); }
    F4 atLeast (F4 o) const noexcept { return make ([&] (int i) { return std::max (o.v[i], v[i]); }); }
    F4 atMost (F4 o) const noexcept { return make ([&] (int i) { return std::min (o.v[i], v[i]); }); }
    F4 above (F4 o) const noexcept { return make ([&] (int i) { return v[i] > o.v[i] ? 1.0f : 0.0f; }); }      // masks are 1 or 0 here
    F4 either (F4 o) const noexcept { return make ([&] (int i) { return std::max (v[i], o.v[i]); }); }
    F4 flushed (F4 least) const noexcept { return make ([&] (int i) { return std::abs (v[i]) < least.v[i] ? 0.0f : v[i]; }); }
    F4 keep (F4 mask) const noexcept { return make ([&] (int i) { return mask.v[i] > 0.0f ? v[i] : 0.0f; }); }
    F4 orElse (F4 mask, F4 o) const noexcept { return make ([&] (int i) { return mask.v[i] > 0.0f ? v[i] : o.v[i]; }); }
    F4 whole() const noexcept { return make ([&] (int i) { return (float) (int32_t) v[i]; }); }
    void storeInt (int32_t* p) const noexcept { for (int i = 0; i < 4; ++i) p[i] = (int32_t) v[i]; }
    static F4 bytes (const uint8_t* p) noexcept { return make ([&] (int i) { return (float) p[i]; }); }
    static void bytePairs (const uint8_t* p, const int32_t* at, F4& a, F4& b) noexcept { for (int i = 0; i < 4; ++i) { a.v[i] = (float) p[at[i]]; b.v[i] = (float) p[at[i] + 1]; } }
    static F4 powerOf2 (F4 i) noexcept { return make ([&] (int k) { const uint32_t b = (uint32_t) ((int) i.v[k] + 127) << 23; float s; std::memcpy (&s, &b, 4); return s; }); }
    void split (F4& exponent, F4& mantissa) const noexcept { for (int i = 0; i < 4; ++i) { uint32_t b; std::memcpy (&b, v + i, 4); exponent.v[i] = (float) ((int) (b >> 23) - 127); b = (b & 0x7fffffu) | 0x3f800000u; std::memcpy (mantissa.v + i, &b, 4); } }
    static F4 leaning (const double* a, const double* b, double x) noexcept { return make ([&] (int i) { return (float) (a[i] + x * b[i]); }); }
    static void turned (F4& a, F4& b, F4& c, F4& d) noexcept { F4* q[4] { &a, &b, &c, &d }; for (int i = 0; i < 4; ++i) for (int k = i + 1; k < 4; ++k) std::swap (q[i]->v[k], q[k]->v[i]); }
    static F4 of (float a, float b, float c, float d) noexcept { return { { a, b, c, d } }; }
    static F4 evens (F4 a, F4 b) noexcept { return of (a.v[0], a.v[2], b.v[0], b.v[2]); }
    static F4 odds (F4 a, F4 b) noexcept { return of (a.v[1], a.v[3], b.v[1], b.v[3]); }
    static F4 zipLow (F4 a, F4 b) noexcept { return of (a.v[0], b.v[0], a.v[1], b.v[1]); }
    static F4 zipHigh (F4 a, F4 b) noexcept { return of (a.v[2], b.v[2], a.v[3], b.v[3]); }
    static F4 lowHalves (F4 a, F4 b) noexcept { return of (a.v[0], a.v[1], b.v[0], b.v[1]); }
    static F4 highHalves (F4 a, F4 b) noexcept { return of (a.v[2], a.v[3], b.v[2], b.v[3]); }
    static F4 shifted (F4 a, F4 b) noexcept { return of (a.v[1], a.v[2], a.v[3], b.v[0]); }
    static F4 turns (const uint32_t* p, uint32_t add) noexcept { return make ([&] (int i) { return (float) (int32_t) (p[i] + add) * (1.0f / 4294967296.0f); }); }
};
#endif

// two doubles at a time
#if WTS_SSE2
struct D2
{
    __m128d v;
    static D2 of (double a, double b) noexcept { return { _mm_set_pd (b, a) }; }
    static D2 all (double a) noexcept { return { _mm_set1_pd (a) }; }
    static D2 fromFloats (const float* p) noexcept { return { _mm_cvtps_pd (_mm_castpd_ps (_mm_load_sd (reinterpret_cast<const double*> (p)))) }; }
    void toFloats (float* p) const noexcept { _mm_store_sd (reinterpret_cast<double*> (p), _mm_castps_pd (_mm_cvtpd_ps (v))); }
    D2 rounded() const noexcept { return { _mm_cvtps_pd (_mm_cvtpd_ps (v)) }; }      // through float and back
    static D2 load (const double* p) noexcept { return { _mm_loadu_pd (p) }; }
    void store (double* p) const noexcept { _mm_storeu_pd (p, v); }
    double at (int k) const noexcept { return _mm_cvtsd_f64 (k == 0 ? v : _mm_unpackhi_pd (v, v)); }
    double low() const noexcept { return at (0); }
    double high() const noexcept { return at (1); }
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
    D2 abs() const noexcept { return { mag (*this) }; }
    D2 withSignOf (D2 s) const noexcept { const auto m = _mm_set1_pd (-0.0); return { _mm_or_pd (_mm_andnot_pd (m, v), _mm_and_pd (m, s.v)) }; }
    D2 atLeast (D2 o) const noexcept { return { _mm_max_pd (v, o.v) }; }
    D2 atMost (D2 o) const noexcept { return { _mm_min_pd (v, o.v) }; }
    D2 whole() const noexcept { return { _mm_cvtepi32_pd (_mm_cvttpd_epi32 (v)) }; }                         // towards zero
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
    static D2 load (const double* p) noexcept { return { { p[0], p[1] } }; }
    void store (double* p) const noexcept { p[0] = v[0]; p[1] = v[1]; }
    double at (int k) const noexcept { return v[k]; }
    double low() const noexcept { return at (0); }
    double high() const noexcept { return at (1); }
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
    D2 abs() const noexcept { return { { mag (v[0]), mag (v[1]) } }; }
    D2 withSignOf (D2 s) const noexcept { return { { std::copysign (v[0], s.v[0]), std::copysign (v[1], s.v[1]) } }; }
    D2 atLeast (D2 o) const noexcept { return { { v[0] > o.v[0] ? v[0] : o.v[0], v[1] > o.v[1] ? v[1] : o.v[1] } }; }
    D2 atMost (D2 o) const noexcept { return { { v[0] < o.v[0] ? v[0] : o.v[0], v[1] < o.v[1] ? v[1] : o.v[1] } }; }
    D2 whole() const noexcept { return { { (double) (int32_t) v[0], (double) (int32_t) v[1] } }; }
};
#endif
}
