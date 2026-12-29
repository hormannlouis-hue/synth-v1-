#pragma once
// Two of the plugin's own effects (docs/Neon_WT-Synth_Effekt-Architektur.pdf 4.1 and 4.2, docs/Effekte-Plan.md 3 and 6): reverbs made of single ringing partials ("modes"). Own code.
// - BodyReverb ("Klangkoerper"): the sound excites the partials of a library sound or an own recording like a room; while it dies away the room wanders from sound A to sound B.
// - ChordReverb ("Akkordhall"): the partials belong to the notes that are being played.
// A mode is one complex number that turns and shrinks: y = y * p + g * x. Its loss is fixed by the wanted decay, nothing is fed back between modes, so it cannot run away.
// The level: a mode answers a tone on its own pitch far louder (up to 45 dB) than noise. Two things hold that down: the gain rule between "same energy" and "same peak" (norm),
// and ModeLevel, which follows the loudness of the input and lets the tail fall at its own speed.
#include "FxModule.h"
#include "SpectralVoice.h"
#include <array>
#include <atomic>

namespace wts
{
inline constexpr int kBodyModes = 32, kChordModes = 8;       // chord: 6 modes per note in use, 8 for whole vectors
struct ModalTable { int n = 0; float hz[kBodyModes] {}, amp[kBodyModes] {}; };      // ascending in pitch, sum of squares 1

// ---- message thread: the partials of a sound
struct ModePick { double f, a; };
inline ModalTable modalTable (std::vector<ModePick> all)
{
    // the strongest ones between 155 Hz and 11 kHz, at least 3 per cent apart
    std::sort (all.begin(), all.end(), [] (const ModePick& x, const ModePick& y) { return x.a > y.a; });
    std::vector<ModePick> got;
    for (auto& m : all)
    {
        if ((int) got.size() == kBodyModes) break;
        if (m.a <= 0.0 || m.f < 155.0 || m.f > 11000.0) continue;
        if (std::all_of (got.begin(), got.end(), [&] (const ModePick& o) { return std::max (m.f / o.f, o.f / m.f) >= 1.03; })) got.push_back (m);
    }
    std::sort (got.begin(), got.end(), [] (const ModePick& x, const ModePick& y) { return x.f < y.f; });
    ModalTable t; t.n = (int) got.size(); double e = 0.0; for (auto& m : got) e += m.a * m.a;
    for (int k = 0; k < t.n; ++k) { t.hz[k] = (float) got[(size_t) k].f; t.amp[k] = (float) (got[(size_t) k].a / std::sqrt (e)); }
    return t;
}
// what is used while slot A is empty: partials of a low string through the broad resonances of a wooden body (own numbers)
inline ModalTable woodenBody()
{
    std::vector<ModePick> m;
    for (int h = 2; h <= 33; ++h)
    {
        const double f = 130.81 * h; double a = std::pow ((double) h, -0.75);
        for (auto [c, w, g] : { std::array<double, 3> { 290.0, 0.25, 1.4 }, { 480.0, 0.20, 1.0 }, { 1150.0, 0.30, 0.8 }, { 2500.0, 0.35, 1.2 } }) { const double x = std::log2 (f / c) / w; a *= 1.0 + g * std::exp (-0.5 * x * x); }
        m.push_back ({ f, a });
    }
    return modalTable (m);
}
inline ModalTable modalTableOf (const spec::Sound* s)
{
    if (s == nullptr || s->zones.empty()) return {};
    const auto& z = s->zones[s->zones.size() / 2]; const bool freeOne = (z.preferFree && z.nFree > 0) || z.nHarm == 0; const int n = freeOne ? z.nFree : z.nHarm; const auto& level = freeOne ? z.freeAmp : z.harm;
    if (n <= 0 || z.frames <= 0 || level.size() < (size_t) z.frames * (size_t) n) return {};
    std::vector<ModePick> m;
    for (int k = 0; k < n; ++k)
    {
        double e = 0.0; for (int f = 0; f < z.frames; ++f) { const auto v = level[(size_t) (f * n + k)]; if (v > 0) e += std::pow (10.0, 0.1 * (double) spec::dbOf (v)); }
        m.push_back ({ freeOne ? (double) z.freeHz[(size_t) k] : (k + 1) * (double) z.rootHz, std::sqrt (e / z.frames) });
    }
    return modalTable (m);
}

// one writer (under the processor's lock), one reader (audio thread): never a half-written table
struct BodyTables { ModalTable a, b; };
class BodyExchange
{
public:
    void put (const BodyTables& t) noexcept { box[writeIdx] = t; writeIdx = mid.exchange (writeIdx | 4) & 3; }
    const BodyTables* take() noexcept { if ((mid.load() & 4) == 0) return nullptr; readIdx = mid.exchange (readIdx) & 3; return &box[readIdx]; }
private:
    BodyTables box[3]; std::atomic<int> mid { 1 }; int writeIdx = 0, readIdx = 2;
};

// ---- audio thread
// The reverb follows the loudness of what goes in (rises at once, falls at the speed of its own decay), so it is as loud as the dry sound on every pitch. After proc.cpp.
struct ModeLevel
{
    float mean = 0, ei = 0, ew = 0, g = 0, a = 0.001f, rel = 0.999f, down = 0.004f, up = 0.0004f, cap = 8.0f, slowIn = 0, slowWet = 0, held = 0, slow = 0.0001f, mid = 0.0004f, shelf = 0.2f, lp[4] {};
    static constexpr float kMost = 1.35f;                                // the reverb over the note as the ear takes it: 1.3 dB
    void prepare (double sr) noexcept { down = fxCoef (0.0052, sr); up = fxCoef (0.052, sr); slow = fxCoef (0.4, sr); mid = fxCoef (0.05, sr); shelf = (float) (1.0 - std::exp (-2.0 * 3.14159265 * 1500.0 / sr)); }
    void reset() noexcept { mean = ei = ew = g = slowIn = slowWet = held = 0; for (auto& x : lp) x = 0; }
    void decay (double sec, double sr) noexcept { rel = (float) std::exp (-13.8155106 / (sec * sr)); a = fxCoef (std::min (0.03, std::max (0.005, sec / 40.0)), sr); }      // the ear of the level has to be quicker than the tail
    void noise (float power, float modes = 1.0f) noexcept { cap = 4.0f + modes * (std::min (64.0f, std::max (2.0f, 2.2f / std::sqrt (power + 1.0e-9f))) - 4.0f); }      // power: what the modes make of noise of power 1. Noise is what they answer least, so no more gain is ever needed
    float ear (int k, float x) noexcept { lp[k] += shelf * (x - lp[k]); const float y = 1.585f * x - 0.585f * lp[k]; return y * y; }      // power as the ear weighs it: 4 dB more for the highs
    float next (float l, float r, float wl, float wr) noexcept
    {
        const float in2 = 0.5f * (l * l + r * r), wet2 = 0.5f * (wl * wl + wr * wr);
        mean += a * (in2 - mean); ei = std::max (ei * rel, mean); ew += a * (wet2 - ew);
        float t = std::min (cap, std::sqrt ((ei + 1.0e-12f) / (ew + 1.0e-9f))); const bool tail = mean < 0.5f * ei; if (tail && t >= 0.7f * g) t = g;      // in the tail the gain stands still, or the decay would not be the one of the modes; it only gives way if the modes get 3 dB too loud
        // A plucked note is over long before its reverb. As loud as the peak of the note, the reverb would be up to 8 LU louder for the ear, which listens over about 0.4 s.
        // So it may only be as loud as the note has been over that time. Under a held note it builds up like a real room (half in 0.19 s), then this limit is out of the way
        slowIn += slow * (0.5f * (ear (0, l) + ear (1, r)) - slowIn); held = std::max (held * rel, slowIn); slowWet += mid * (0.5f * (ear (2, wl) + ear (3, wr)) - slowWet); t = std::min (t, std::sqrt ((kMost * held + 1.0e-12f) / (slowWet + 1.0e-9f)));
        g += (t - g) * (t < g ? down : up); return g;
    }
};

// Turns the picture of the reverb once around in 4 s, at the same loudness. A held tone next to its mode, or in a room that stands still, would otherwise stay to one side of the dry sound for as long as it sounds (up to 5.6 dB).
// Not for the body: far from its modes both sides are opposite in phase, and turning that would throw the sound from one side to the other.
struct StereoTurn
{
    float c = 1, s = 0, dc = 1, ds = 0;
    void prepare (double sr) noexcept { dc = (float) std::cos (1.5707963 / sr); ds = (float) std::sin (1.5707963 / sr); reset(); }
    void reset() noexcept { c = 1; s = 0; }
    void tick() noexcept { const float n = 1.0f / std::sqrt (c * c + s * s); c *= n; s *= n; }                                    // every 16 samples
    void next (float& l, float& r) noexcept { const float a = l, b = c; l = a * c - r * s; r = a * s + r * c; c = b * dc - s * ds; s = b * ds + s * dc; }
};

// Small diffuse room beside the modes: two all-passes per side into a loop of eight lines
class SmallRoom
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate; static const int len[8] = { 1129, 1361, 1543, 1777, 1949, 2203, 2473, 2719 }, ap[2][2] = { { 142, 379 }, { 157, 421 } }; const double k = sr / 48000.0;
        fresh = true; for (int j = 0; j < 8; ++j) { n[j] = (int) (len[j] * k); line[j].assign ((size_t) n[j], 0.0f); }
        for (int c = 0; c < 2; ++c) for (int q = 0; q < 2; ++q) { apN[c][q] = (int) (ap[c][q] * k); apLine[c][q].assign ((size_t) apN[c][q], 0.0f); }
        dampK = fxCoef (1.0 / (2.0 * 3.14159265 * 5200.0), sr); restart();
    }
    template <typename F> void eachLine (F&& f) { for (auto& l : line) f (l); for (auto& c : apLine) for (auto& l : c) f (l); }
    void restart() noexcept { fresh = true; for (auto& x : lp) x = 0; for (auto& x : at) x = 0; for (auto& c : apAt) for (auto& x : c) x = 0; }
    void tick (double sec) noexcept                                      // every 16 samples; the losses run in straight lines, or a turn of the knob would be a step
    {
        if (! fresh && sec == was) { for (auto& x : lossD) x = 0; inD = 0; return; }
        double e = 0; float to[8]; for (int j = 0; j < 8; ++j) { to[j] = (float) std::pow (10.0, -3.0 * n[j] / (sec * sr)); e += 1.0 - (double) to[j] * to[j]; }
        const float g = (float) std::sqrt (e / 8.0); if (fresh) { std::copy_n (to, 8, loss); in = g; }
        for (int j = 0; j < 8; ++j) lossD[j] = (to[j] - loss[j]) / 16.0f; inD = (g - in) / 16.0f; if (std::all_of (lossD, lossD + 8, [] (float x) { return x == 0.0f; })) was = sec; fresh = false;
    }
    void next (float x, float y, float& l, float& r) noexcept
    {
        float s[2] { x, y };
        for (int c = 0; c < 2; ++c) for (int q = 0; q < 2; ++q) { auto& b = apLine[c][q]; int& i = apAt[c][q]; const float d = b[(size_t) i], v = s[c] + 0.6f * d; b[(size_t) i] = v; s[c] = d - 0.6f * v; if (++i >= apN[c][q]) i = 0; }
        float o[8], sum = 0; for (int j = 0; j < 8; ++j) { const float v = line[j][(size_t) at[j]]; lp[j] += dampK * (v - lp[j]); loss[j] += lossD[j]; o[j] = loss[j] * lp[j]; sum += o[j]; } in += inD;
        sum *= 0.25f; l = o[0] - o[2] + o[4] - o[6]; r = o[1] - o[3] + o[5] - o[7];
        for (int j = 0; j < 8; ++j) { line[j][(size_t) at[j]] = fxFlush (o[j] - sum + in * s[j & 1]); if (++at[j] >= n[j]) at[j] = 0; }
    }
private:
    double sr = 48000.0; std::vector<float> line[8], apLine[2][2]; int n[8] {}, at[8] {}, apN[2][2] {}, apAt[2][2] {}; float lp[8] {}, loss[8] {}, lossD[8] {}, dampK = 0.5f, in = 1.0f, inD = 0; double was = -1; bool fresh = true;
};

struct BodyParams { float mix = 0, decay = 1.2f, morph = 0, drift = 0.5f, tune = 0, diffuse = 0.45f, bassHz = 150; bool wetOnly = false; const float* morphMod = nullptr; };

class BodyReverb
{
public:
    static constexpr float kFull = 1.0f;                                  // mix 1: as loud as the dry sound
    void prepare (double sampleRate)
    {
        sr = sampleRate; split.prepare (sr); level.prepare (sr); room.prepare (sr); wood = woodenBody();
        mixCo = fxCoef (0.01, sr); envUp = fxCoef (0.005, sr); peakRel = (float) std::exp (-1.0 / (6.0 * sr));
        for (int k = 0; k < kBodyModes; ++k) { const float ph = 6.2831853f * (float) k / (float) kBodyModes; phC[k] = std::cos (ph); phS[k] = std::sin (ph); }
        have.a = have.b = wood; restart();
    }
    template <typename F> void eachLine (F&& f) { room.eachLine (f); }
    void put (const BodyTables& t) noexcept { box.put (t); }              // message thread
    void restart() noexcept
    {
        for (auto* p : { yr, yi }) std::fill_n (p, kBodyModes, 0.0f);
        split.reset(); level.reset(); room.restart(); env = 0; peak = 1.0e-4f; count = 0;
        for (auto* g : { &mix, &decay, &morph, &tune, &diff }) g->reset();
        wDiff.on = wMode.on = false; fresh = true; setT = -1.0f; modeCacheOn = false;
    }
    void process (float* l, float* r, int n, const BodyParams& p) noexcept
    {
        using spec::F4;
        if (const auto* t = box.take()) { have = *t; if (have.a.n == 0) have.a = wood; if (have.b.n == 0) have.b = have.a; modeCacheOn = false; }
        for (int i = 0; i < n; ++i)
        {
            if (count == 0) tick (p, i);
            count = (count + 1) & 15;
            float loL, loR, hL, hR; split.process (l[i], r[i], loL, loR, hL, hR);
            const float x = 0.5f * (hL + hR), ab = std::abs (x);
            peak = std::max (peak * peakRel, ab); env += (ab - env) * (ab > env ? envUp : envDown);
            F4 sr4 = F4::zero(), si4 = F4::zero(); const F4 xx = F4::all (x);
            for (int k = 0; k < kBodyModes; k += 4)
            {
                const F4 a = F4::load (yr + k), b = F4::load (yi + k), c = F4::load (pr + k), d = F4::load (pi + k), re = a * c - b * d + F4::load (gr + k) * xx, im = a * d + b * c + F4::load (gi + k) * xx;
                re.store (yr + k); im.store (yi + k); sr4 = sr4 + re; si4 = si4 + im;
            }
            float wl = wMode.v * 1.41421356f * sr4.sum(), wr = wMode.v * 1.41421356f * si4.sum(), dl, dr; room.next (hL, hR, dl, dr); wl += wDiff.v * dl; wr += wDiff.v * dr; wDiff.next(); wMode.next();
            const float g = level.next (hL, hR, wl, wr); mixV += (mixTo - mixV) * mixCo;
            const float q = p.wetOnly ? kFull : mixV * kFull; if (p.wetOnly) l[i] = r[i] = 0.0f;
            l[i] += q * g * wl; r[i] += q * g * wr;
        }
    }
private:
    void tick (const BodyParams& p, int i) noexcept
    {
        const float c = fxCoef (0.015, sr, 16); split.tick (p.bassHz);
        for (int k = 0; k < kBodyModes; ++k) { yr[k] = fxFlush (yr[k]); yi[k] = fxFlush (yi[k]); }
        mixTo = p.mix; if (fresh) mixV = mixTo;
        const float T = std::exp2 (decay.step (std::log2 (p.decay), c)), tu = tune.step (p.tune, fxCoef (0.05, sr, 16)), mo = morph.step (p.morph, c) + (p.morphMod != nullptr ? p.morphMod[i] : 0.0f), di = diff.step (p.diffuse, c);
        wDiff.to (std::sin (1.5707963f * di * 0.5f) * 1.3f); wMode.to (std::cos (1.5707963f * di * 0.5f));                   // at most half and half: the pitch of the body stays
        if (T != setT) { setT = T; level.decay (T, sr); envDown = fxCoef (0.5 * T, sr); } room.tick (T);
        const float mu = std::min (1.0f, std::max (0.0f, mo + p.drift * (1.0f - std::min (1.0f, 2.2f * env / std::max (peak, 1.0e-6f)))));
        if (! fresh && modeCacheOn && T == cachedT && tu == cachedTu && mu == cachedMu && split.set == cachedSplit) { return; }
        // where a table is shorter than the other one, the missing partial is a silent one on the pitch of its partner
        const int N = std::max (have.a.n, have.b.n); float sum = 0; bool settled = ! fresh;
        for (int k = 0; k < kBodyModes; ++k)
        {
            const bool inA = k < have.a.n, inB = k < have.b.n; const float hA = inA ? have.a.hz[k] : inB ? have.b.hz[k] : 440.0f, hB = inB ? have.b.hz[k] : hA, qA = inA && k < N ? have.a.amp[k] : 0.0f, qB = inB && k < N ? have.b.amp[k] : 0.0f;
            const float lA = std::log2 (hA), lB = std::log2 (hB);
            if (fresh) { a0[k] = qA; b0[k] = qB; fa[k] = lA; fb[k] = lB; }
            else
            {
                a0[k] += (qA - a0[k]) * c; b0[k] += (qB - b0[k]) * c; fa[k] += (lA - fa[k]) * c; fb[k] += (lB - fb[k]) * c;
                if (std::abs (qA - a0[k]) > 1.0e-6f || std::abs (qB - b0[k]) > 1.0e-6f || std::abs (lA - fa[k]) > 1.0e-6f || std::abs (lB - fb[k]) > 1.0e-6f) settled = false;
            }
            amp[k] = (1.0f - mu) * a0[k] + mu * b0[k]; sum += amp[k] * amp[k]; oct[k] = (1.0f - mu) * fa[k] + mu * fb[k] + tu / 12.0f;
            // nothing below the bass limit and nothing near the end of the range: a partial that is tuned out of it fades
            const float f = std::exp2 (oct[k]), low = std::max (150.0f, split.set), top = std::min (16000.0f, 0.42f * (float) sr);
            amp[k] *= fxSmoothstep ((f / low - 0.85f) * 6.6f) * fxSmoothstep ((top / f - 1.0f) * 8.0f); hz[k] = std::min (f, 0.45f * (float) sr);
        }
        const float norm = 1.0f / (std::sqrt (sum) + 1.0e-6f); float power = 0;
        for (int k = 0; k < kBodyModes; ++k)
        {
            const float tk = T * std::pow (300.0f / hz[k], 0.35f), r = (float) std::exp (-6.9077553 / ((double) tk * sr)), loss = 1.0f - r, w = 6.2831853f * hz[k] / (float) sr;
            const float e = std::sqrt (loss * (1.0f + r)), s = 2.0f * loss, g = amp[k] * norm * std::sqrt (e * s);      // norm 0.5: half way between "same energy" and "same peak"
            pr[k] = r * std::cos (w); pi[k] = r * std::sin (w); power += g * g / (e * e); gr[k] = g * phC[k]; gi[k] = g * phS[k];
        }
        level.noise (power); fresh = false;
        modeCacheOn = settled; cachedT = T; cachedTu = tu; cachedMu = mu; cachedSplit = split.set;
    }
    double sr = 48000.0; FxSplit split; ModeLevel level; SmallRoom room; ModalTable wood; BodyTables have; BodyExchange box;
    float yr[kBodyModes] {}, yi[kBodyModes] {}, pr[kBodyModes] {}, pi[kBodyModes] {}, gr[kBodyModes] {}, gi[kBodyModes] {}, phC[kBodyModes] {}, phS[kBodyModes] {}, a0[kBodyModes] {}, b0[kBodyModes] {}, fa[kBodyModes] {}, fb[kBodyModes] {}, amp[kBodyModes] {}, oct[kBodyModes] {}, hz[kBodyModes] {};
    float env = 0, peak = 1.0e-4f, peakRel = 1, envUp = 0.1f, envDown = 0.1f, mixV = 0, mixTo = 0, mixCo = 0.01f, setT = -1;
    float cachedT = -1, cachedTu = 0, cachedMu = -1, cachedSplit = -1; bool modeCacheOn = false;
    int count = 0; bool fresh = true; FxGlide mix, decay, morph, tune, diff; FxRamp wDiff, wMode;
};

// ---------------------------------------------------------------- chord reverb

struct ChordParams { float mix = 0, decay = 2.2f, strings = 0.6f, stiff = 0.2f, bassHz = 150; bool hold = false, wetOnly = false; const float* mixMod = nullptr; const ChordEvent* e = nullptr; int events = 0, pos = 0; };      // pos: place of the first sample in the block the events count from

class ChordReverb
{
public:
    static constexpr float kFull = 0.92f; static constexpr int kGroups = 20, kFree = 6;                         // 6 notes held, up to 8 ringing on, 6 always free for the next chord
    void prepare (double sampleRate) { sr = sampleRate; split.prepare (sr); level.prepare (sr); room.prepare (sr); turn.prepare (sr); mixCo = fxCoef (0.01, sr); restart(); }
    template <typename F> void eachLine (F&& f) { room.eachLine (f); }
    void restart() noexcept { for (auto& g : group) g = {}; split.reset(); level.reset(); room.restart(); count = 0; fresh = true; turn.reset(); for (auto* g : { &decay, &stiff, &str }) g->reset(); wRoom.on = wStr.on = false; nLive = 0; applied = -1; decayV = -1.0f; }
    // keys down right now (called at the sample of the change, also while the effect does not run)
    void keys (const ChordEvent& e) noexcept
    {
        const bool more = e.n > down.n || std::any_of (e.note, e.note + e.n, [&] (int8_t k) { return std::find (down.note, down.note + down.n, k) == down.note + down.n; });
        down = e; if (! holdOn || more) { chord = e; ++version; }
    }
    void process (float* l, float* r, int n, const ChordParams& p) noexcept
    {
        using spec::F4;
        if (holdOn != p.hold) { holdOn = p.hold; if (! holdOn) { chord = down; ++version; } }
        int next = 0; while (next < p.events && p.e[next].at < p.pos) ++next;
        for (int i = 0; i < n; ++i)
        {
            while (next < p.events && p.e[next].at == i + p.pos) keys (p.e[next++]);
            if (count == 0) tick (p);
            if (applied != version) assign();
            count = (count + 1) & 15;
            float loL, loR, hL, hR; split.process (l[i], r[i], loL, loR, hL, hR); const float x = 0.5f * (hL + hR); float wl = 0, wr = 0;
            for (int q = 0; q < nLive; ++q)
            {
                auto& g = group[live[q]]; g.amp += (g.to - g.amp) * ampCo; if (g.dying) g.fade *= dieCo; const F4 xx = F4::all (x * g.amp); F4 a4 = F4::zero(), b4 = F4::zero();
                for (int k = 0; k < kChordModes; k += 4)
                {
                    const F4 a = F4::load (g.yr + k), b = F4::load (g.yi + k), c = F4::load (g.pr + k), d = F4::load (g.pi + k), re = a * c - b * d + F4::load (g.gr + k) * xx, im = a * d + b * c + F4::load (g.gi + k) * xx;
                    re.store (g.yr + k); im.store (g.yi + k); a4 = a4 + re; b4 = b4 + im;
                }
                wl += g.fade * a4.sum(); wr += g.fade * b4.sum();
            }
            float dl, dr; room.next (hL * any, hR * any, dl, dr); any += ((chord.n > 0 ? 1.0f : 0.0f) - any) * ampCo;
            wl = wStr.v * 1.41421356f * wl + wRoom.v * dl; wr = wStr.v * 1.41421356f * wr + wRoom.v * dr; wStr.next(); wRoom.next(); turn.next (wl, wr);
            const float on = any, g = level.next (on * hL, on * hR, wl, wr); mixV += (std::min (1.0f, std::max (0.0f, p.mix + (p.mixMod != nullptr ? p.mixMod[i] : 0.0f))) - mixV) * mixCo;
            const float q = kFull * (p.wetOnly ? 1.0f : mixV); if (p.wetOnly) l[i] = r[i] = 0.0f;
            l[i] += q * g * wl; r[i] += q * g * wr;
        }
    }
    int ringing() const noexcept { return nLive; }
    float lowestHz() const noexcept { float m = 1.0e9f; for (int q = 0; q < nLive; ++q) m = std::min (m, group[live[q]].hz0); return m; }
private:
    struct Group { int note = -1; bool used = false, dying = false; float hz0 = 0, amp = 0, to = 0, fade = 1, yr[kChordModes] {}, yi[kChordModes] {}, pr[kChordModes] {}, pi[kChordModes] {}, gr[kChordModes] {}, gi[kChordModes] {}; };
    static float energy (const Group& g) noexcept { float e = 0; for (int k = 0; k < kChordModes; ++k) e += g.yr[k] * g.yr[k] + g.yi[k] * g.yi[k]; return e * g.fade * g.fade; }
    void assign() noexcept
    {
        applied = version; const float to = chord.n > 0 ? 1.0f / std::sqrt ((float) chord.n) : 0.0f;
        for (auto& g : group) if (g.used) g.to = 0;
        for (int k = 0; k < chord.n; ++k)
        {
            Group* own = nullptr; for (auto& g : group) if (g.used && ! g.dying && g.note == chord.note[k]) own = &g;
            if (own == nullptr) for (auto& g : group) if (! g.used) { own = &g; break; }
            if (own == nullptr) for (auto& g : group) if (g.dying && (own == nullptr || g.fade < own->fade)) own = &g;
            if (own == nullptr) continue;
            if (! own->used || own->dying) { *own = {}; own->used = true; own->note = chord.note[k]; tune (*own); }
            own->to = to;
        }
        room6(); list();
    }
    void room6() noexcept                                                // the quietest ringing groups make room, over 20 ms
    {
        for (;;)
        {
            int ringOn = 0; Group* low = nullptr; float e = 0; for (auto& g : group) if (g.used && ! g.dying && g.to == 0.0f) { ++ringOn; const float x = energy (g); if (low == nullptr || x < e) { low = &g; e = x; } }
            if (ringOn <= kGroups - kChordNotes - kFree) break;
            low->dying = true;
        }
    }
    void list() noexcept { nLive = 0; for (int k = 0; k < kGroups; ++k) if (group[k].used) live[nLive++] = k; }
    void tune (Group& g) const noexcept
    {
        double f0 = 440.0 * std::exp2 (((double) g.note - 69.0) / 12.0); while (f0 < 150.0) f0 *= 2.0; g.hz0 = (float) f0; float a[kChordModes] {}, sum = 0;
        const double B = 0.0008 * (double) stiffV * (double) stiffV;
        for (int k = 0; k < kChordModes; ++k)
        {
            const double h = k + 1.0, f = h * f0 * std::sqrt (1.0 + B * h * h); const bool on = k < 6 && f < std::min (12000.0, 0.42 * sr); a[k] = on ? (float) std::pow (h, -0.6) : 0.0f; sum += a[k] * a[k]; a[k] *= fxSmoothstep (((float) f / std::max (150.0f, lowHz) - 0.85f) * 6.6f);
            const double T = decayV * std::pow (h, -0.45), r = std::exp (-6.9077553 / (T * sr)), w = 6.283185307 * (on ? f : 0.0) / sr; g.pr[k] = (float) (r * std::cos (w)); g.pi[k] = (float) (r * std::sin (w));
        }
        for (int k = 0; k < kChordModes; ++k)
        {
            const float r = std::sqrt (g.pr[k] * g.pr[k] + g.pi[k] * g.pi[k]), loss = std::max (1.0e-7f, 1.0f - r), e = std::sqrt (loss * (1.0f + r)), s = 2.0f * loss, q = a[k] / std::sqrt (sum + 1.0e-9f) * std::sqrt (std::sqrt (e)) * std::pow (s, 0.75f);      // norm 0.75
            g.gr[k] = g.gi[k] = (k & 1) != 0 ? -0.70710678f * q : 0.70710678f * q;       // 45 degrees to each side of the dry tone: a held note on the mode adds as much to the left as to the right
        }
    }
    void tick (const ChordParams& p) noexcept
    {
        const float c = fxCoef (0.015, sr, 16); split.tick (p.bassHz); ampCo = fxCoef (0.005, sr); dieCo = (float) std::exp (-1.0 / (0.004 * sr));
        const float T = std::exp2 (decay.step (std::log2 (p.decay), c)), st = stiff.step (p.stiff, c), sy = str.step (p.strings, c); wStr.to (std::sin (1.5707963f * sy)); wRoom.to (1.3f * std::cos (1.5707963f * sy));
        const bool newT = T != decayV; if (newT) { decayV = T; level.decay (T, sr); } level.noise (std::pow (13.815511f / (T * (float) sr), 0.75f), std::sin (1.5707963f * sy));      // s / e of norm 0.75, e = sqrt s
        room.tick (T); turn.tick();
        if (newT || st != stiffV || split.set != lowHz) { stiffV = st; lowHz = split.set; for (int q = 0; q < nLive; ++q) tune (group[live[q]]); }
        if (fresh) { mixV = p.mix; any = chord.n > 0 ? 1.0f : 0.0f; fresh = false; }
        for (int q = 0; q < nLive; ++q)
        {
            auto& g = group[live[q]]; for (int k = 0; k < kChordModes; ++k) { g.yr[k] = fxFlush (g.yr[k]); g.yi[k] = fxFlush (g.yi[k]); }
            if (g.to == 0.0f && ((g.dying && g.fade < 1.0e-3f) || (g.amp < 1.0e-4f && energy (g) < 1.0e-14f))) g.used = false;
        }
        list();
    }
    double sr = 48000.0; FxSplit split; ModeLevel level; SmallRoom room; Group group[kGroups]; int live[kGroups] {}, nLive = 0, count = 0; StereoTurn turn; ChordEvent down, chord; int version = 0, applied = -1; bool holdOn = false, fresh = true;
    float mixV = 0, mixCo = 0.01f, ampCo = 0.01f, dieCo = 0.99f, any = 0, decayV = -1, stiffV = 0.2f, lowHz = 150; FxGlide decay, stiff, str; FxRamp wRoom, wStr;
};
}
