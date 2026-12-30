#pragma once
// Player of the second engine, one per synth voice: reads a finished model (SpectralModel.h) and sums partials, noise bands and the attack residual.
// Audio thread: no allocation, no lock, no latency. Copyable, fixed size. Works in chunks of 64 samples on its own counter; process() may be called with any block size.
// With the default settings it plays the recording as it was; everything else bends it.
#include "SpectralModel.h"
#include "Simd.h"
#include <algorithm>
#include <cstring>

namespace wts::spec
{
using wts::F4;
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
inline F4 fastExp2 (F4 x) noexcept             // the same to the bit
{
    x = x.atMost (F4::all (120.0f)).atLeast (F4::all (-120.0f));
    const F4 i = (x + F4::all (256.0f)).whole() - F4::all (256.0f), f = x - i;
    return F4::powerOf2 (i) * (F4::all (1.0f) + f * (F4::all (0.695976f) + f * (F4::all (0.224940f) + f * F4::all (0.0790844f))));
}
inline F4 dbToLin (F4 db) noexcept { return fastExp2 (db * F4::all (0.16609640474f)); }
inline uint32_t hash32 (uint32_t x) noexcept { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }

// 16 band filters (fourth-order Butterworth band passes) for the noise, scaled so that white noise of the voice comes out with rms 1 in every band
struct NoiseBank
{
    float b[2][kNoiseBands][3] {}, a[2][kNoiseBands][2] {}; double rate = 0.0;      // band passes: b is always g, 0, -g (Voice::noise relies on it)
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
        F4 sums = F4::zero();                                  // added up partial by partial: side * power, power, power without and with tilt / even-odd (the shaping changes the colour, not the level)
        const float turnOE[4] { odd, even, odd, even }; const F4 one = F4::all (1.0f), zero = F4::zero(), oddEven = F4::load (turnOE);
        // up to four partials from an even slot on: their pitch and level
        auto place = [&] (int slot, int n, F4 f, F4 lin)
        {
            if (n < 4) { float in[4] {}; for (int j = 0; j < n; ++j) in[j] = 1.0f; lin = lin * F4::load (in); }
            lin = lin * ((F4::all (0.95f * nyq) - f) / F4::all (0.1f * nyq)).atMost (one).atLeast (zero);
            F4 side = zero, tilted = zero, plain = zero, lean4 = zero, all4 = zero;
            if (shaped)
            {
                plain = lin * lin;
                if (s.tilt != 0.0f) { float x[4]; f.store (x); for (float& q : x) q = std::log2 (std::max (q, 20.0f) * 0.001f); lin = lin * (oddEven * fastExp2 (F4::all (0.16609640474f * s.tilt) * F4::load (x))); } else lin = lin * oddEven;
                tilted = lin * lin;
            }
            if (wide)                                          // every partial leans slowly to one side; left + right stays what it was
            {
                const F4 turn = F4::leaning (kLean.from + slot, kLean.speed + slot, sideClock), x = turn - turn.whole(), tri = (F4::all (6.0f) * (x - F4::all (0.5f)).abs() - F4::all (1.5f)).atMost (one).atLeast (F4::all (-1.0f));
                side = (F4::all (w * 0.95f) * tri * ((f - F4::all (120.0f)) / F4::all (130.0f)).atMost (one)).keep (f.above (F4::all (120.0f)));
                lean4 = side * lin * lin; all4 = lin * lin;
            }
            if (breath > 0.0f)
            {
                float power[4], hz[4]; int32_t band[4]; const uint32_t sure = noiseBand (f, band); (F4::all (0.5f) * lin * lin * F4::all (breath)).store (power); f.store (hz);
                for (int j = 0; j < n; ++j) moved[(sure >> j) & 1u ? band[j] : std::max (0, std::min (kNoiseBands - 1, (int) (std::log2 (std::max (hz[j], 60.0f) / (float) kBandLo) * (kNoiseBands / 8.3808217f))))] += power[j];
            }
            lin.store (tL + slot); side.store (lean + slot);
            if (wide || shaped) { F4::turned (lean4, all4, plain, tilted); sums = sums + lean4 + all4 + plain + tilted; }
        };
        const float tone = dbToLin (toneDb);
        // --- partials of the harmonic models: one set of partials, the colour is read from all of them
        int nH = 0;
        if (wHarm > 0.0f)
        {
            const float top = std::min (20000.0f, 0.95f * nyq); const float few = std::min (64.0f, top / f1), many = 12000.0f / f1;       // up to 12 kHz; high notes need few partials and get the whole range
            const float want = std::max (1.0f, std::min ((float) s.partials, std::max (few, many)));
            nH = std::min (kMaxPartials, (int) want + 1);
            struct Colour { const uint8_t *a, *b; float idx, base, share, fr, n; uint8_t only[2][2]; } hp[4]; int m = 0;       // a, b: the two frames around the place
            for (int i = 0; i < np; ++i) if (! part[i].free)
            {
                const auto& p = part[i]; const float x = p.m->dev[(size_t) p.f0], y = p.m->frames > 1 ? p.m->dev[(size_t) p.f0 + 1] : x, ratio = s.hz / p.m->rootHz; Colour& c = hp[m++]; const int nk = p.m->nHarm;
                c.idx = std::exp2 (-(x + (y - x) * p.fr) - s.formant / 12.0f) / (p.m->rootHz * std::pow (ratio, s.track));
                c.base = 20.0f * std::log10 (std::max (1.0e-6f, p.m->gain)) + 10.0f * (1.0f - s.track) * std::log10 (ratio);        // higher notes have fewer partials under the same colour: equal energy
                c.share = p.w / wHarm; c.fr = p.fr; c.n = (float) nk; c.a = p.m->harm.data() + (size_t) p.f0 * (size_t) nk; c.b = p.m->frames > 1 ? c.a + nk : c.a;
                if (nk < 2) { c.only[0][0] = c.only[0][1] = *c.a; c.only[1][0] = c.only[1][1] = *c.b; c.a = c.only[0]; c.b = c.only[1]; }
            }
            const float all = std::sqrt (wHarm), first[4] { 0, 1, 2, 3 }; const F4 low = F4::all (kFloorDb), unit = F4::all (kDbStep);
            for (int k = 0; k < nH; k += 4)
            {
                const F4 k4 = F4::load (first) + F4::all ((float) k), f = s.stretch == 1.0f ? F4::all (f1) * (k4 + one) : F4::all (f1) * fastExp2 (F4::all (s.stretch) * F4::load (kLogTable.v + k)); F4 db = zero, any = zero;
                for (int i = 0; i < m; ++i)
                {
                    const Colour& c = hp[i]; const F4 nk = F4::all (c.n), raw = f * F4::all (c.idx) - one, u = raw.atMost (F4::all (c.n - 1.001f)).atLeast (zero), fr = F4::all (c.fr);
                    int32_t j[4]; u.storeInt (j); F4 a0, a1, b0, b1; F4::bytePairs (c.a, j, a0, a1); F4::bytePairs (c.b, j, b0, b1);
                    const F4 x = low + unit * (a0 + (b0 - a0) * fr), y = low + unit * (a1 + (b1 - a1) * fr), d = (x + (y - x) * (u - u.whole())).orElse (nk.above (raw), low);
                    any = any.either (d.above (F4::all (kFloorDb + 1.0f))); db = db + F4::all (c.share) * (d + F4::all (c.base));
                }
                place (k, std::min (4, nH - k), f, (F4::all (all) * dbToLin (db) * (F4::all (want) - k4).atMost (one).atLeast (zero)).keep (any));
                if (s.stretch != 1.0f) { float x[4]; f.store (x); for (int j = 0; j < 4 && k + j < nH; ++j) inc[k + j] = step (x[j], sr); }
            }
            if (s.stretch == 1.0f) { const uint32_t one1 = step (f1, sr); for (int k = 0; k < nH; ++k) inc[k] = (uint32_t) (k + 1) * one1; }
        }
        // --- free models: their own partials, moved with the key
        int layer = 0, nF[kFreeLayers] {};
        for (int i = 0; i < np; ++i) if (part[i].free)
        {
            const auto& p = part[i]; const float ratio = s.hz / p.m->rootHz, all = std::sqrt (p.w) * p.m->gain; const int n = std::min (p.m->nFree, kFreeMax), s0 = kMaxPartials + layer * kFreeMax; const int cap = std::min (n, s.partials);
            const F4 fr = F4::all (p.fr);
            for (int k = 0; k < n; k += 4)
            {
                const int m = std::min (4, n - k); float hz[4] {}, at[4] {}, shift[4] {}; uint8_t now[4] {}, then[4] {}; const uint8_t* row = p.m->freeAmp.data() + (size_t) p.f0 * (size_t) p.m->nFree + k;
                for (int j = 0; j < m; ++j)
                {
                    const float own = p.m->freeHz[(size_t) (k + j)]; hz[j] = s.stretch != 1.0f ? p.m->freeHz[0] * ratio * std::pow (own / p.m->freeHz[0], s.stretch) : own * ratio;
                    now[j] = row[j]; then[j] = p.m->frames > 1 ? row[p.m->nFree + j] : row[j]; if (s.formant != 0.0f) shift[j] = colourShift (*p.m, own, s.formant); at[j] = k + j < cap ? 1.0f : 0.0f;
                }
                const F4 x = F4::bytes (now), y = F4::bytes (then), d = F4::all (kFloorDb) + F4::all (kDbStep) * (x + (y - x) * fr) + F4::load (shift);
                place (s0 + k, m, F4::load (hz), F4::all (all) * dbToLin (d) * F4::load (at)); for (int j = 0; j < m; ++j) inc[s0 + k + j] = step (std::min (hz[j], nyq), sr);
            }
            nF[layer++] = n;
        }
        float sum[4]; sums.store (sum); const float leanSum = sum[0], leanAll = sum[1], before = sum[2], after = sum[3];
        const float level = tone * (shaped && after > 1.0e-12f ? std::min (4.0f, std::sqrt (before / after)) : 1.0f);
        const float middle = leanAll > 1.0e-12f ? leanSum / leanAll : 0.0f;      // both sides equally loud, whatever the strongest partials do
        auto spread = [&] (int s0, int n) { if (wide) for (int k = s0; k < s0 + n; k += 4) { const F4 lin = F4::load (tL + k) * F4::all (wNorm), x = F4::load (lean + k) - F4::all (middle); (lin * (one + x)).store (tL + k); (lin * (one - x)).store (tR + k); } bankOf (s0, n, level); };
        spread (0, nH); for (int j = 0; j < kFreeLayers; ++j) spread (kMaxPartials + j * kFreeMax, nF[j]);
        noise (part, np, bank, noiseGain, moved, w, wNorm);
        attack (part, np, noiseGain, sr);
        if (! wide) std::memcpy (outR, outL, sizeof outL);
        shownAt = part[0].t * kFrameSec;
        travelled += (double) s.tempo * kChunk / sr; sideClock += 0.13 * kChunk / sr; if (sideClock > 4096.0) sideClock -= 4096.0;
        fresh = false;
    }

    // Noise band of four pitches. The logarithm is only estimated (off by less than 0.004 bands); where that could change the answer the bit stays 0 and the caller has to ask std::log2
    static uint32_t noiseBand (F4 f, int32_t* band) noexcept
    {
        F4 e, m; (f.atLeast (F4::all (60.0f)) / F4::all ((float) kBandLo)).split (e, m);
        const F4 o = (e + (((F4::all (kLog3) * m + F4::all (kLog2)) * m + F4::all (kLog1)) * m + F4::all (kLog0))) * F4::all (kNoiseBands / 8.3808217f), i = o.whole(), part = o - i; float x[4]; part.store (x);
        i.atMost (F4::all ((float) (kNoiseBands - 1))).storeInt (band); uint32_t sure = 0; for (int j = 0; j < 4; ++j) if (x[j] > 0.01f && x[j] < 0.99f) sure |= 1u << j;
        return sure;
    }
    static constexpr float kLog0 = -2.1449406f, kLog1 = 3.0294782f, kLog2 = -1.0392582f, kLog3 = 0.15544586f;      // log2 of 1 .. 2, off by less than 0.0008
    static uint32_t step (float f, double sr) noexcept { return (uint32_t) (int64_t) ((double) f / sr * 4294967296.0); }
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
        float gainDb[4] {}; for (int i = 0; i < np; ++i) gainDb[i] = 20.0f * std::log10 (std::max (1.0e-6f, part[i].m->gain));
        for (int b = 0; b < kNoiseBands; ++b)
        {
            float db = 0.0f; for (int i = 0; i < np; ++i) db += part[i].w * (readDb ((part[i].free ? part[i].m->noiseF : part[i].m->noiseH).data(), kNoiseBands, part[i], b) + gainDb[i]);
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
            // Two groups of four bands side by side: every section waits for its own last sample, so the second group costs hardly any time. With b = g, 0, -g the two states
            // are kept with the sign turned: y = g x - n0, n0 = a1 y + n1, n1 = g x + a2 y gives the same bits as the usual form with half the multiplications
            struct Section { F4 g, a1, a2, n0, n1; F4 run (F4 x) noexcept { const F4 in = g * x, y = in - n0; n0 = a1 * y + n1; n1 = in + a2 * y; return y; } };
            for (int q = 0; q < kNoiseBands; q += 8)
            {
                Section s[2][2]; F4 a[2], d[2];
                for (int u = 0; u < 2; ++u)
                {
                    const int p = q + 4 * u;
                    for (int st = 0; st < 2; ++st)
                    {
                        float co[3][4]; for (int j = 0; j < 4; ++j) { co[0][j] = bank.b[st][p + j][0]; co[1][j] = bank.a[st][p + j][0]; co[2][j] = bank.a[st][p + j][1]; }
                        s[u][st] = { F4::load (co[0]), F4::load (co[1]), F4::load (co[2]), F4::load (nz[c][2 * st] + p), F4::load (nz[c][2 * st + 1] + p) };
                    }
                    a[u] = F4::load (cur + p); const F4 e = F4::load (amp[c] + p); d[u] = (e - a[u]) * F4::all (1.0f / kChunk); e.store (cur + p);
                }
                Section s00 = s[0][0], s01 = s[0][1], s10 = s[1][0], s11 = s[1][1]; F4 a0 = a[0], a1 = a[1]; const F4 d0 = d[0], d1 = d[1];
                for (int i = 0; i < kChunk; ++i)
                {
                    const F4 x = F4::all (white[i]), v0 = s01.run (s00.run (x)), v1 = s11.run (s10.run (x));
                    a0 = a0 + d0; a1 = a1 + d1; sum[i] = sum[i] + v0 * a0 + v1 * a1;
                }
                s00.n0.store (nz[c][0] + q); s00.n1.store (nz[c][1] + q); s01.n0.store (nz[c][2] + q); s01.n1.store (nz[c][3] + q);
                s10.n0.store (nz[c][0] + q + 4); s10.n1.store (nz[c][1] + q + 4); s11.n0.store (nz[c][2] + q + 4); s11.n1.store (nz[c][3] + q + 4);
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

    struct Lean { double from[kSlots], speed[kSlots]; Lean() noexcept { for (int k = 0; k < kSlots; ++k) { from[k] = (double) (hash32 ((uint32_t) k + 5u) & 0xffffu) / 65536.0; speed[k] = 0.6 + 0.8 * (double) (hash32 ((uint32_t) k + 9u) & 0xffu) / 256.0; } } };
    inline static const Lean kLean;                                          // where and how fast every partial leans to one side; built when the plugin is loaded
    uint32_t ph[kSlots] {}, inc[kSlots] {}, rng = 1;
    float aL[kSlots] {}, aR[kSlots] {}, tL[kSlots] {}, tR[kSlots] {}, lean[kSlots] {};          // amplitudes now and at the end of the chunk
    int used[kSlots / kFreeMax + 1] {};
    float nz[2][4][kNoiseBands] {}, nL[kNoiseBands] {}, nR[kNoiseBands] {};
    float outL[kChunk] {}, outR[kChunk] {};
    int at = kChunk; double travelled = 0.0, atk = 0.0, sideClock = 0.0, shownAt = 0.0; float atkOn = 0.0f; bool fresh = true, noiseOn = false, wide = false;
};
}
