#pragma once
// Player of the second engine, one per synth voice: reads a finished model (SpectralModel.h) and sums partials, noise bands and the attack residual.
// Audio thread: no allocation, no lock, no latency. Copyable, fixed size. Works in chunks of 64 samples on its own counter; process() may be called with any block size.
// With the default settings it plays the recording as it was; everything else bends it.
#include "SpectralModel.h"
#include <algorithm>
#include <cstring>
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
 #include <emmintrin.h>
 #define WTS_SPEC_SSE 1
#endif

namespace wts::spec
{
// four floats at a time; plain arrays where SSE2 is missing
#if WTS_SPEC_SSE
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
    static F4 turns (const uint32_t* p, uint32_t add) noexcept { return make ([&] (int i) { return (float) (int32_t) (p[i] + add) * (1.0f / 4294967296.0f); }); }
};
#endif

// sin (2 pi x) for x = -0.5 .. 0.5 turns, error about 1e-7
inline F4 sinTurns (F4 x) noexcept
{
    const F4 q = F4::all (0.25f), a = q - (x.abs() - q).abs(), z = a * a;
    const F4 p = ((((F4::all (39.572232f) * z + F4::all (-76.555028f)) * z + F4::all (81.601268f)) * z + F4::all (-41.34166f)) * z + F4::all (6.2831852f)) * a;
    return p.withSignOf (x);
}
inline float fastExp2 (float x) noexcept       // relative error below 1e-4 (0.001 dB)
{
    x = std::max (-120.0f, std::min (120.0f, x));
    const int i = (int) (x + 256.0f) - 256; const float f = x - (float) i;
    const uint32_t b = (uint32_t) (i + 127) << 23; float s; std::memcpy (&s, &b, 4);
    return s * (1.0f + f * (0.695976f + f * (0.224940f + f * 0.0790844f)));
}
inline float dbToLin (float db) noexcept { return fastExp2 (db * 0.16609640474f); }
inline uint32_t hash32 (uint32_t x) noexcept { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }

// 16 band filters (fourth-order Butterworth band passes) for the noise, scaled so that white noise of the voice comes out with rms 1 in every band
struct NoiseBank
{
    float b[2][kNoiseBands][3] {}, a[2][kNoiseBands][2] {}; double rate = 0.0;
    void prepare (double sr);                        // not the audio thread's business in practice, but it does not allocate
};

struct LogTable { float v[kMaxPartials]; LogTable() noexcept { for (int i = 0; i < kMaxPartials; ++i) v[i] = std::log2 ((float) (i + 1)); } };
inline const LogTable kLogTable;              // built when the plugin is loaded, not on the audio thread

struct Settings
{
    float hz = 261.63f;                              // pitch of the voice (bend, glide, vibrato included)
    float pos = 0.0f, tempo = 1.0f;                  // where in the recording 0..1, and how fast it walks on (0 = freeze)
    float balance = 0.5f;                            // 0 only the tone, 0.5 as recorded, 1 only breath (in the colour of the sound)
    float formant = 0.0f, track = 0.0f;              // colour moved by semitones; 0 = the colour stays when the key changes, 1 = it moves along
    float nature = 1.0f;                             // how much of the recorded pitch movement stays
    float width = 0.0f;                              // 0 = mono
    float stretch = 1.0f, evenOdd = 0.0f, tilt = 0.0f;   // k^stretch; -1 only even .. +1 only odd partials; dB per octave around 1 kHz
    float morph = 0.0f;                              // 0 = sound A, 1 = sound B
    int partials = kMaxPartials, mode = 0;           // upper limit; 0 = the better model, 1 harmonic, 2 free
};

class Voice
{
public:
    static constexpr int kChunk = 64, kFreeLayers = 4, kFreeMax = 64, kSlots = kMaxPartials + kFreeLayers * kFreeMax;

    void start (uint32_t seed) noexcept
    {
        at = kChunk; travelled = 0.0; atk = 0.0; fresh = true; noiseOn = false; rng = seed * 747796405u + 2891336453u; sideClock = (double) (hash32 (seed) & 0xffffu) / 1024.0;
        std::memset (aL, 0, sizeof aL); std::memset (aR, 0, sizeof aR); std::memset (used, 0, sizeof used); std::memset (inc, 0, sizeof inc);       // inc: a partial that joins later must not carry the phase of the note before
        std::memset (nz, 0, sizeof nz); std::memset (nL, 0, sizeof nL); std::memset (nR, 0, sizeof nR);
        for (int k = 0; k < kMaxPartials; ++k) ph[k] = (uint32_t) (int32_t) ((double) (int32_t) hash32 ((uint32_t) k + 77u) * (0.7 / 3.14159265358979));      // partials start together, at most 0.7 rad apart
        for (int k = kMaxPartials; k < kSlots; ++k) ph[k] = hash32 ((uint32_t) k + 977u);                                                                              // free partials have no common start
    }
    void restart() noexcept { travelled = 0.0; atk = 0.0; fresh = true; }        // while sounding: the current stretch is finished, then the partials glide to the beginning
    void next (const Sound* a, const Sound* b, const Settings& s, const NoiseBank& bank, double sr, float& l, float& r) noexcept      // one sample
    {
        if (at >= kChunk) { chunk (a, b, s, bank, sr); at = 0; }
        l = outL[at]; r = outR[at]; ++at;
    }
    bool started() const noexcept { return ! fresh; }
    double seconds() const noexcept { return shownAt; }          // place in the recording right now (for the display)

    // Adds nothing: writes n samples to l and r (r may be null: mono). a: the sound, b: the one it changes into (or null).
    void process (const Sound* a, const Sound* b, const Settings& s, const NoiseBank& bank, double sr, float* l, float* r, int n) noexcept
    {
        for (int i = 0; i < n;)
        {
            if (at >= kChunk) { chunk (a, b, s, bank, sr); at = 0; }
            const int m = std::min (n - i, kChunk - at);
            std::memcpy (l + i, outL + at, sizeof (float) * (size_t) m); if (r != nullptr) std::memcpy (r + i, outR + at, sizeof (float) * (size_t) m);
            at += m; i += m;
        }
    }
    bool stereo() const noexcept { return wide; }

private:
    struct Part { const Model* m = nullptr; float w = 0.0f; double t = 0.0; int f0 = 0; float fr = 0.0f; bool free = false; };       // one model with its share, frame position

    static double fold (const Model& m, double startSec, double walked) noexcept       // seconds -> frame, walking to and fro in the loop
    {
        const double end = m.frames - 1; double p = startSec + walked / kFrameSec;
        if (p < 0.0) p = 0.0;
        if (m.loopB > m.loopA)
        {
            const double hi = std::min (end, std::max ((double) m.loopB, startSec)), lo = m.loopA, len = hi - lo;
            if (p > hi && len > 1.0) { double q = std::fmod (p - hi, 2.0 * len); p = q < len ? hi - q : lo + (q - len); }
        }
        return std::min (p, end);
    }
    static int choose (const Sound* s, float share, const Settings& c, double walked, Part* out) noexcept      // the one or two zones around the pitch
    {
        if (s == nullptr || s->zones.empty() || share <= 0.0f) return 0;
        const int n = (int) s->zones.size(); int i = 0; while (i + 1 < n && s->zones[(size_t) i + 1].rootHz <= c.hz) ++i;
        float w = 0.0f;
        if (i + 1 < n && c.hz > s->zones[(size_t) i].rootHz) w = std::log2 (c.hz / s->zones[(size_t) i].rootHz) / std::log2 (s->zones[(size_t) i + 1].rootHz / s->zones[(size_t) i].rootHz);
        int k = 0;
        for (int j = 0; j < 2; ++j)
        {
            const float q = share * (j == 0 ? 1.0f - w : w); if (q <= 1.0e-4f || i + j >= n) continue;
            const Model& m = s->zones[(size_t) (i + j)]; Part& p = out[k++];
            p.m = &m; p.w = q; p.free = m.usesFree (c.mode); p.t = fold (m, (double) std::max (0.0f, std::min (1.0f, c.pos)) * (m.frames - 1), walked);
            p.f0 = std::min ((int) p.t, m.frames - 2); p.f0 = std::max (0, p.f0); p.fr = m.frames > 1 ? (float) (p.t - p.f0) : 0.0f;
        }
        return k;
    }
    static float readDb (const uint8_t* rows, int stride, const Part& p, int k) noexcept
    {
        const uint8_t* a = rows + (size_t) p.f0 * (size_t) stride + k; const float x = (float) a[0], y = p.m->frames > 1 ? (float) a[stride] : x;
        return kFloorDb + kDbStep * (x + (y - x) * p.fr);
    }

    void chunk (const Sound* a, const Sound* b, const Settings& s, const NoiseBank& bank, double sr) noexcept
    {
        std::memset (outL, 0, sizeof outL); std::memset (outR, 0, sizeof outR);
        Part part[4]; const float mu = b == nullptr ? 0.0f : a == nullptr ? 1.0f : std::max (0.0f, std::min (1.0f, s.morph));
        int np = choose (a, 1.0f - mu, s, travelled, part); np += choose (b, mu, s, travelled, part + np);
        if (np == 0) { fresh = false; wide = false; return; }
        const float nyq = (float) (0.5 * sr), still = std::min (1.0f, std::abs (s.tempo) * 4.0f) * s.nature;     // a frozen sound stands on its key, not on the deviation of one moment
        // --- pitch and shares
        float dev = 0.0f, wHarm = 0.0f; for (int i = 0; i < np; ++i) if (! part[i].free) { const auto& p = part[i]; wHarm += p.w; const float x = p.m->dev[(size_t) p.f0], y = p.m->frames > 1 ? p.m->dev[(size_t) p.f0 + 1] : x; dev += p.w * (x + (y - x) * p.fr); }
        if (wHarm > 0.0f) dev /= wHarm;
        const float f1 = std::max (8.0f, s.hz * std::exp2 (dev * still));
        const float toneDb = s.balance <= 0.5f ? 0.0f : 20.0f * std::log10 (std::max (1.0e-6f, std::cos (1.5707963f * std::min (1.0f, (s.balance - 0.5f) * 2.0f))));
        const float breath = s.balance <= 0.5f ? 0.0f : 1.0f - dbToLin (2.0f * toneDb), noiseGain = std::min (1.0f, s.balance * 2.0f);        // share of the tone's power that turns into noise
        float moved[kNoiseBands] {};
        const float w = std::max (0.0f, std::min (1.0f, s.width)), wNorm = 1.0f / std::sqrt (1.0f + 0.4f * w * w); wide = w > 0.0f;
        const float even = std::sin (1.5707963f * std::max (0.0f, std::min (1.0f, 1.0f - s.evenOdd))), odd = std::sin (1.5707963f * std::max (0.0f, std::min (1.0f, 1.0f + s.evenOdd)));
        const bool shaped = s.tilt != 0.0f || s.evenOdd != 0.0f;
        float leanSum = 0.0f, leanAll = 0.0f, before = 0.0f, after = 0.0f;                     // power without and with tilt / even-odd: the shaping changes the colour, not the level
        auto place = [&] (int slot, float f, float lin, bool isOdd)
        {
            lin *= std::max (0.0f, std::min (1.0f, (0.95f * nyq - f) / (0.1f * nyq)));
            if (shaped) { before += lin * lin; lin *= (isOdd ? odd : even) * (s.tilt != 0.0f ? fastExp2 (0.16609640474f * s.tilt * std::log2 (std::max (f, 20.0f) * 0.001f)) : 1.0f); after += lin * lin; }
            float side = 0.0f;
            if (wide && f > 120.0f)                            // every partial leans slowly to one side; left + right stays what it was
            {
                const float turn = (float) ((double) (hash32 ((uint32_t) slot + 5u) & 0xffffu) / 65536.0 + sideClock * (0.6 + 0.8 * (double) (hash32 ((uint32_t) slot + 9u) & 0xffu) / 256.0));
                const float x = turn - std::floor (turn), tri = std::max (-1.0f, std::min (1.0f, 6.0f * std::abs (x - 0.5f) - 1.5f));
                side = w * 0.95f * tri * std::min (1.0f, (f - 120.0f) / 130.0f);
            }
            if (breath > 0.0f) { const float o = std::log2 (std::max (f, 60.0f) / (float) kBandLo) * (kNoiseBands / 8.3808217f); moved[std::max (0, std::min (kNoiseBands - 1, (int) o))] += 0.5f * lin * lin * breath; }
            tL[slot] = lin; lean[slot] = side; if (wide) { leanSum += side * lin * lin; leanAll += lin * lin; }
        };
        const float tone = dbToLin (toneDb);
        // --- partials of the harmonic models: one set of partials, the colour is read from all of them
        int nH = 0;
        if (wHarm > 0.0f)
        {
            const float top = std::min (20000.0f, 0.95f * nyq); const float few = std::min (64.0f, top / f1), many = 12000.0f / f1;       // up to 12 kHz; high notes need few partials and get the whole range
            const float want = std::max (1.0f, std::min ((float) s.partials, std::max (few, many)));
            nH = std::min (kMaxPartials, (int) want + 1); float idx[4], base[4]; int m = 0; const Part* hp[4];
            for (int i = 0; i < np; ++i) if (! part[i].free)
            {
                const auto& p = part[i]; const float x = p.m->dev[(size_t) p.f0], y = p.m->frames > 1 ? p.m->dev[(size_t) p.f0 + 1] : x, ratio = s.hz / p.m->rootHz;
                hp[m] = &p; idx[m] = std::exp2 (-(x + (y - x) * p.fr) - s.formant / 12.0f) / (p.m->rootHz * std::pow (ratio, s.track));
                base[m] = 20.0f * std::log10 (std::max (1.0e-6f, p.m->gain)) + 10.0f * (1.0f - s.track) * std::log10 (ratio); ++m;        // higher notes have fewer partials under the same colour: equal energy
            }
            const float all = std::sqrt (wHarm);
            for (int k = 0; k < nH; ++k)
            {
                const float f = s.stretch == 1.0f ? f1 * (float) (k + 1) : f1 * fastExp2 (s.stretch * logK (k)); float db = 0.0f; bool any = false;
                for (int i = 0; i < m; ++i)
                {
                    const auto& p = *hp[i]; const int nk = p.m->nHarm; float u = f * idx[i] - 1.0f; float d = kFloorDb;
                    if (u < (float) nk) { u = std::max (0.0f, std::min (u, (float) nk - 1.001f)); const int j = std::max (0, (int) u); const float x = readDb (p.m->harm.data(), nk, p, j), y = nk > 1 ? readDb (p.m->harm.data(), nk, p, j + 1) : x; d = x + (y - x) * (u - (float) j); any = any || d > kFloorDb + 1.0f; }
                    db += p.w / wHarm * (d + base[i]);
                }
                place (k, f, any ? all * dbToLin (db) * std::max (0.0f, std::min (1.0f, want - (float) k)) : 0.0f, (k & 1) == 0);
                inc[k] = s.stretch == 1.0f ? (uint32_t) (k + 1) * step (f1, sr) : step (f, sr);
            }
        }
        // --- free models: their own partials, moved with the key
        int layer = 0, nF[kFreeLayers] {};
        for (int i = 0; i < np; ++i) if (part[i].free)
        {
            const auto& p = part[i]; const float ratio = s.hz / p.m->rootHz, all = std::sqrt (p.w) * p.m->gain; const int n = std::min (p.m->nFree, kFreeMax), s0 = kMaxPartials + layer * kFreeMax; const int cap = std::min (n, s.partials);
            for (int k = 0; k < n; ++k)
            {
                float f = p.m->freeHz[(size_t) k] * ratio; if (s.stretch != 1.0f) f = p.m->freeHz[0] * ratio * std::pow (p.m->freeHz[(size_t) k] / p.m->freeHz[0], s.stretch);
                const float d = readDb (p.m->freeAmp.data(), p.m->nFree, p, k) + (s.formant != 0.0f ? colourShift (*p.m, p.m->freeHz[(size_t) k], s.formant) : 0.0f);
                place (s0 + k, f, k < cap ? all * dbToLin (d) : 0.0f, (k & 1) == 0); inc[s0 + k] = step (std::min (f, nyq), sr);
            }
            nF[layer++] = n;
        }
        const float level = tone * (shaped && after > 1.0e-12f ? std::min (4.0f, std::sqrt (before / after)) : 1.0f);
        const float middle = leanAll > 1.0e-12f ? leanSum / leanAll : 0.0f;      // both sides equally loud, whatever the strongest partials do
        auto spread = [&] (int s0, int n) { if (wide) for (int k = s0; k < s0 + n; ++k) { const float lin = tL[k] * wNorm, x = lean[k] - middle; tL[k] = lin * (1.0f + x); tR[k] = lin * (1.0f - x); } bankOf (s0, n, level); };
        spread (0, nH); for (int j = 0; j < kFreeLayers; ++j) spread (kMaxPartials + j * kFreeMax, nF[j]);
        noise (part, np, bank, noiseGain, moved, w, wNorm);
        attack (part, np, noiseGain, sr);
        if (! wide) std::memcpy (outR, outL, sizeof outL);
        shownAt = part[0].t * kFrameSec;
        travelled += (double) s.tempo * kChunk / sr; sideClock += 0.13 * kChunk / sr; if (sideClock > 4096.0) sideClock -= 4096.0;
        fresh = false;
    }

    static uint32_t step (float f, double sr) noexcept { return (uint32_t) (int64_t) ((double) f / sr * 4294967296.0); }
    static float logK (int k) noexcept { return kLogTable.v[k]; }
    static float colourShift (const Model& m, float hz, float semis) noexcept      // free partials: how much louder the (averaged) colour is where the shift reads it
    {
        auto at = [&m] (float f) { const float o = std::max (0.0f, std::min ((float) Model::kColour - 1.001f, std::log2 (std::max (f, 30.0f) / 60.0f) * 3.0f)); const int i = (int) o; return m.colour[i] + (m.colour[i + 1] - m.colour[i]) * (o - (float) i); };
        return std::max (-24.0f, std::min (24.0f, at (hz * std::exp2 (-semis / 12.0f)) - at (hz)));
    }

    // Partials slot0 .. slot0+n: constant frequency and straight amplitude over the chunk, phases exact at its start
    void bankOf (int slot0, int n, float level) noexcept
    {
        const int cur = std::max (n, used[slot0 / kFreeMax]); if (cur == 0) return;
        for (int k = n; k < ((cur + 7) & ~7); ++k) { tL[slot0 + k] = tR[slot0 + k] = 0.0f; }          // partials that fell away fade out over one chunk (their step stays)
        const F4 g = F4::all (level), d = F4::all (1.0f / kChunk); F4 sumL[kChunk], sumR[kChunk]; for (int i = 0; i < kChunk; ++i) sumL[i] = sumR[i] = F4::zero();
        for (int k = slot0; k < slot0 + cur; k += 8)                                       // eight at a time: two groups of four side by side
        {
            F4 im[2], re[2], si[2], co[2], al[2], dl[2], ar[2], dr[2];
            for (int j = 0; j < 2; ++j)
            {
                const int q = k + 4 * j; im[j] = sinTurns (F4::turns (ph + q, 0)); re[j] = sinTurns (F4::turns (ph + q, 0x40000000u)); si[j] = sinTurns (F4::turns (inc + q, 0)); co[j] = sinTurns (F4::turns (inc + q, 0x40000000u));
                al[j] = F4::load (aL + q); const F4 e = F4::load (tL + q) * g; dl[j] = (e - al[j]) * d; e.store (aL + q); ar[j] = F4::load (aR + q); const F4 h = wide ? F4::load (tR + q) * g : e; dr[j] = (h - ar[j]) * d; h.store (aR + q);
            }
            F4 i0 = im[0], i1 = im[1], r0 = re[0], r1 = re[1], a0 = al[0], a1 = al[1], b0 = ar[0], b1 = ar[1]; const F4 s0 = si[0], s1 = si[1], c0 = co[0], c1 = co[1], d0 = dl[0], d1 = dl[1], e0 = dr[0], e1 = dr[1];
            if (wide) for (int i = 0; i < kChunk; ++i) { a0 = a0 + d0; a1 = a1 + d1; b0 = b0 + e0; b1 = b1 + e1; sumL[i] = sumL[i] + i0 * a0 + i1 * a1; sumR[i] = sumR[i] + i0 * b0 + i1 * b1; F4 x = r0 * c0 - i0 * s0; i0 = i0 * c0 + r0 * s0; r0 = x; x = r1 * c1 - i1 * s1; i1 = i1 * c1 + r1 * s1; r1 = x; }
            else for (int i = 0; i < kChunk; ++i) { a0 = a0 + d0; a1 = a1 + d1; sumL[i] = sumL[i] + i0 * a0 + i1 * a1; F4 x = r0 * c0 - i0 * s0; i0 = i0 * c0 + r0 * s0; r0 = x; x = r1 * c1 - i1 * s1; i1 = i1 * c1 + r1 * s1; r1 = x; }
        }
        for (int i = 0; i < kChunk; ++i) outL[i] += sumL[i].sum();
        if (wide) for (int i = 0; i < kChunk; ++i) outR[i] += sumR[i].sum();
        for (int k = slot0; k < slot0 + ((cur + 7) & ~7); ++k) ph[k] += inc[k] * (uint32_t) kChunk;
        used[slot0 / kFreeMax] = n;
    }

    void noise (const Part* part, int np, const NoiseBank& bank, float gain, const float* moved, float w, float wNorm) noexcept
    {
        float t[kNoiseBands], top = 0.0f; double fade = 1.0; const double sec = atk / kRate;
        if (atkOn > 0.0f) fade = 1.0 - (double) atkOn * attackShare (sec);
        for (int b = 0; b < kNoiseBands; ++b)
        {
            float db = 0.0f; for (int i = 0; i < np; ++i) db += part[i].w * (readDb ((part[i].free ? part[i].m->noiseF : part[i].m->noiseH).data(), kNoiseBands, part[i], b) + 20.0f * std::log10 (std::max (1.0e-6f, part[i].m->gain)));
            float x = db > kFloorDb + 3.0f ? dbToLin (db) * gain * (float) fade : 0.0f; if (moved[b] > 0.0f) x = std::sqrt (x * x + moved[b]);
            t[b] = x; top = std::max (top, x);
        }
        if (top < 1.0e-5f && ! noiseOn) { for (float& x : nL) x = 0.0f; for (float& x : nR) x = 0.0f; return; }
        noiseOn = top >= 1.0e-5f;
        const int chans = wide ? 2 : 1; float amp[2][kNoiseBands];
        for (int b = 0; b < kNoiseBands; ++b) { amp[0][b] = t[b] * wNorm; amp[1][b] = b < 3 ? 0.0f : t[b] * w * 0.63f * wNorm; }
        for (int c = 0; c < chans; ++c)                         // c = 0: middle, 1: side
        {
            float* cur = c == 0 ? nL : nR; float mono[kChunk], white[kChunk]; F4 sum[kChunk]; for (F4& x : sum) x = F4::zero();
            for (float& x : white) { rng = rng * 1664525u + 1013904223u; x = (float) (int32_t) rng * (1.7320508f / 2147483648.0f); }        // uniform, rms 1
            for (int q = 0; q < kNoiseBands; q += 4)
            {
                float co[2][5][4]; for (int st = 0; st < 2; ++st) for (int j = 0; j < 4; ++j) { for (int u = 0; u < 3; ++u) co[st][u][j] = bank.b[st][q + j][u]; for (int u = 0; u < 2; ++u) co[st][3 + u][j] = bank.a[st][q + j][u]; }
                F4 a = F4::load (cur + q); const F4 e = F4::load (amp[c] + q), d = (e - a) * F4::all (1.0f / kChunk);
                F4 z[4]; for (int u = 0; u < 4; ++u) z[u] = F4::load (nz[c][u] + q);
                const F4 b0 = F4::load (co[0][0]), b1 = F4::load (co[0][1]), b2 = F4::load (co[0][2]), a1 = F4::load (co[0][3]), a2 = F4::load (co[0][4]);
                const F4 e0 = F4::load (co[1][0]), e1 = F4::load (co[1][1]), e2 = F4::load (co[1][2]), g1 = F4::load (co[1][3]), g2 = F4::load (co[1][4]);
                for (int i = 0; i < kChunk; ++i)
                {
                    const F4 x = F4::all (white[i]), y = b0 * x + z[0]; z[0] = b1 * x - a1 * y + z[1]; z[1] = b2 * x - a2 * y;
                    const F4 v = e0 * y + z[2]; z[2] = e1 * y - g1 * v + z[3]; z[3] = e2 * y - g2 * v;
                    a = a + d; sum[i] = sum[i] + v * a;
                }
                e.store (cur + q); for (int u = 0; u < 4; ++u) z[u].store (nz[c][u] + q);
            }
            for (int i = 0; i < kChunk; ++i) mono[i] = sum[i].sum();
            if (c == 0) for (int i = 0; i < kChunk; ++i) { outL[i] += mono[i]; outR[i] += mono[i]; }
            else for (int i = 0; i < kChunk; ++i) { outL[i] += mono[i]; outR[i] -= mono[i]; }
        }
    }

public:
    static double attackShare (double sec) noexcept      // the residual of the attack carries the noise at first and hands over to the bands (50 .. 90 ms)
    {
        if (sec <= 0.05) return 1.0;
        if (sec >= 0.09) return 0.0;
        return 0.5 + 0.5 * std::cos (3.14159265358979 * (sec - 0.05) / 0.04);
    }
private:
    void attack (const Part* part, int np, float gain, double sr) noexcept
    {
        if (fresh) { atkOn = std::max (0.0f, 1.0f - (float) (part[0].t * kFrameSec) / 0.04f); }        // only when the sound starts at its beginning
        const double stepS = kRate / sr;
        if (atkOn > 0.0f)
            for (int i = 0; i < np; ++i)
            {
                const auto& v = part[i].free ? part[i].m->atkF : part[i].m->atkH; const float g = (part[i].free ? part[i].m->atkGainF : part[i].m->atkGainH) * part[i].m->gain * std::sqrt (part[i].w) * gain * atkOn;
                const int len = (int) v.size(); if (len < 2 || g <= 0.0f) continue;
                for (int q = 0; q < kChunk; ++q) { const double p = atk + q * stepS; const int j = (int) p; if (j + 1 >= len) break; const float f = (float) (p - j), y = g * ((float) v[(size_t) j] + f * (float) (v[(size_t) j + 1] - v[(size_t) j])); outL[q] += y; outR[q] += y; }
            }
        atk += kChunk * stepS; if (atk > 0.2 * kRate) { atk = 0.2 * kRate; atkOn = 0.0f; }
    }

    uint32_t ph[kSlots] {}, inc[kSlots] {}, rng = 1;
    float aL[kSlots] {}, aR[kSlots] {}, tL[kSlots] {}, tR[kSlots] {}, lean[kSlots] {};          // amplitudes now and at the end of the chunk
    int used[kSlots / kFreeMax + 1] {};
    float nz[2][4][kNoiseBands] {}, nL[kNoiseBands] {}, nR[kNoiseBands] {};
    float outL[kChunk] {}, outR[kChunk] {};
    int at = kChunk; double travelled = 0.0, atk = 0.0, sideClock = 0.0, shownAt = 0.0; float atkOn = 0.0f; bool fresh = true, noiseOn = false, wide = false;
};
}
