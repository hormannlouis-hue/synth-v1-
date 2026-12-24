#pragma once
// "Eigener Raum": a real or an imagined room by convolution (docs/Effekte-2-Plan.md section 6). RoomResponse.h makes the impulse response, this file plays it. Own code.
// - Two sizes of partitions. The first 8192 samples of the response in pieces of 128, the rest in pieces of 4096. A piece is complete, then there is a whole piece of time for its arithmetic, which is
//   spread evenly as in Stft.h. Only the pieces that already hold input are planned and computed, so a room that is still filling is no heavier per tick. So the wet sound comes 256 samples late, and no block is much heavier than the others. All of it twice as large at 88.2 / 96 kHz.
// - Left and right have a response each and share every transform (left = real part, right = imaginary part).
// - A new response is handed over without a lock (RoomExchange). It is worked out next to the old one for one large piece, unheard, and is complete from its first sample on: it sees the same past
//   of the input as the old one. Then 50 ms from one to the other.
// - The loudness follows the input (ModeLevel): a tone that meets a resonance of the room would come back far too loud.
#include "Stft.h"
#include "ModalFx.h"
#include "RoomResponse.h"
#include <atomic>
#include <memory>

namespace wts
{
inline int roomScale (double sampleRate) noexcept { int k = 1; while ((double) k * 48000.0 < 0.75 * sampleRate) k <<= 1; return k; }
inline constexpr int kRoomSmall = 128, kRoomLarge = 4096, kRoomHead = 2 * (kRoomLarge - kRoomSmall);      // the large pieces begin at kRoomHead of the response

inline int roomLatency (double sampleRate) noexcept { return 2 * kRoomSmall * roomScale (sampleRate); }

// A response, cut into pieces and transformed. Per piece: left real, left imaginary, right real, right imaginary, each `pad` long. Not made on the audio thread
struct RoomPlan
{
    double rate = 0, seconds = 1; bool reverse = false; int length = 0, parts[2] {}; std::vector<float> h[2];
    static int pad (int piece) noexcept { return (piece + 1 + 7) & ~3; }
    static int mostParts (int stage, double sr) noexcept { const int k = roomScale (sr); return stage == 0 ? kRoomHead / kRoomSmall : (int) std::ceil ((RoomTake::kMostSeconds * sr + 16.0 - kRoomHead * k) / (kRoomLarge * k)); }
    static std::unique_ptr<RoomPlan> make (const RoomImpulse& x, double sr, bool reversed)
    {
        auto p = std::make_unique<RoomPlan>(); p->rate = sr; p->seconds = x.seconds; p->reverse = reversed; p->length = (int) x.l.size(); const int k = roomScale (sr);
        for (int s = 0; s < 2; ++s)
        {
            const int piece = (s == 0 ? kRoomSmall : kRoomLarge) * k, from = s == 0 ? 0 : kRoomHead * k, to = s == 0 ? std::min (p->length, kRoomHead * k) : p->length, n = std::max (0, std::min (mostParts (s, sr), (to - from + piece - 1) / piece)), q = pad (piece); p->parts[s] = n; if (n == 0) continue;
            FftRounds f; f.size (2 * piece); p->h[s].assign ((size_t) (n * 4 * q), 0.0f); const float scale = 0.5f / (float) piece;
            for (int j = 0; j < n; ++j)
            {
                for (int i = 0; i < 2 * piece; ++i) { const int at = from + j * piece + i; const size_t t = (size_t) f.order[(size_t) i]; const bool in = i < piece && at < to; f.re[t] = in ? scale * x.l[(size_t) at] : 0.0f; f.im[t] = in ? scale * x.r[(size_t) at] : 0.0f; }
                FftRounds::four (f.re.data(), f.im.data(), 1.0f, 0, f.N / 4); for (int b = 2; b < f.bits; ++b) f.pass (1.0f, 1 << b, 0, f.N / 8);
                float* o = p->h[s].data() + (size_t) (j * 4 * q); for (int i = 0; i <= piece; ++i) { const size_t a = (size_t) i, b = (size_t) ((f.N - i) & (f.N - 1)); o[i] = 0.5f * (f.re[a] + f.re[b]); o[q + i] = 0.5f * (f.im[a] - f.im[b]); o[2 * q + i] = 0.5f * (f.im[a] + f.im[b]); o[3 * q + i] = 0.5f * (f.re[b] - f.re[a]); }
            }
        }
        return p;
    }
};

// One writer (message thread or worker, one at a time), one reader (audio thread). What the reader no longer needs comes back and is deleted by the writer
class RoomExchange
{
public:
    ~RoomExchange() { delete box.load(); clean(); }
    void put (std::unique_ptr<const RoomPlan> p) noexcept { delete box.exchange (p.release()); clean(); }
    void clean() noexcept { for (auto& g : gone) delete g.exchange (nullptr); }
    const RoomPlan* take() noexcept { return box.load (std::memory_order_relaxed) == nullptr ? nullptr : box.exchange (nullptr); }      // audio thread
    bool giveBack (const RoomPlan* p) noexcept { for (auto& g : gone) { const RoomPlan* none = nullptr; if (g.compare_exchange_strong (none, p)) return true; } return p == nullptr; }      // audio thread; false: no room at the moment
private:
    std::atomic<const RoomPlan*> box { nullptr }, gone[4] { nullptr, nullptr, nullptr, nullptr };
};

// Convolution with pieces of one size, for up to two responses at a time ("voices") over the same past of the input
class RoomStage
{
public:
    void prepare (int which, int piece, int most)
    {
        P = piece; number = which; places = most; q = RoomPlan::pad (P); groups = (P + 1 + 3) / 4; f.size (2 * P); in.assign ((size_t) (2 * 4 * P), 0.0f); acc.assign ((size_t) (2 * 4 * q), 0.0f); out.assign ((size_t) (2 * 2 * 2 * P), 0.0f);
        mulPrice = P >= 4096 ? 16 : 7; loadPrice = P >= 4096 ? 36 : 9; joinPrice = P >= 4096 ? 24 : 5;     // measured: sorting a large piece jumps through the memory
        first = f.N / 4 * (loadPrice + FftRounds::kFour) + (P + 1) * kSplit; back = P * joinPrice + f.N / 4 * FftRounds::kFour + P * kOut; for (int k = 2; k < f.bits; ++k) { first += f.N / 8 * FftRounds::passCost (k); back += f.N / 8 * FftRounds::passCost (k); } restart();
    }
    size_t need() const noexcept { return (size_t) places * (size_t) (4 * q); }
    void restart() noexcept { cnt = w = head = filled = 0; stage = kDone; side = 0; unit = 0; }
    template <typename F> void eachLine (F&& fn) { fn (in); fn (acc); fn (out); }
    void use (int v, const RoomPlan* p) noexcept { h[v] = p == nullptr ? nullptr : p->h[number].data(); parts[v] = p == nullptr ? 0 : std::min (places, p->parts[number]); }
    void work (int v, bool on) noexcept { active[v] = on; }
    // the past of the input lies in `x` (need() floats)
    void next (float l, float r, float* x, float (&yl)[2], float (&yr)[2]) noexcept
    {
        const float* o = out.data() + side * 4 * P; for (int v = 0; v < 2; ++v) { yl[v] = o[2 * v * P + cnt]; yr[v] = o[(2 * v + 1) * P + cnt]; }
        const int m = 4 * P - 1; in[(size_t) w] = l; in[(size_t) (4 * P + w)] = r; w = (w + 1) & m;
        if (++cnt == P)
        {
            cnt = 0; start = (w - 2 * P) & m; head = head + 1 >= places ? 0 : head + 1; if (filled < places) ++filled; side ^= 1;
            stage = unit = budget = 0;
        }
        else if ((cnt & 15) == 0 && stage != kDone) { if (budget == 0) budget = share(); run (x, budget); }
    }

private:
    static constexpr int kSplit = 4, kOut = 3, kDone = 1000;
    int share() const noexcept
    {
        int all = first; for (int v = 0; v < 2; ++v) if (active[v]) all += back + std::min (parts[v], filled) * groups * mulPrice;
        return all / (P / 16 - 1) + 1;                                     // the last tick of the piece takes what is left over
    }
    // acc += X[newest piece - p] * H[p] for one group of four frequencies after the other, both channels
    void multiply (int v, const float* x, int p, int g, int n) noexcept
    {
        if (p >= filled) return; int i = head - p; if (i < 0) i += places;
        const float *a = x + (size_t) i * (size_t) (4 * q), *b = h[v] + (size_t) p * (size_t) (4 * q); float* c = acc.data() + v * 4 * q;
        for (int ch = 0; ch < 2; ++ch, a += 2 * q, b += 2 * q, c += 2 * q)
            for (int k = 4 * g; k < 4 * (g + n); k += 4)
            {
                const F4 ar = F4::load (a + k), ai = F4::load (a + q + k), br = F4::load (b + k), bi = F4::load (b + q + k);
                (F4::load (c + k) + ar * br - ai * bi).store (c + k); (F4::load (c + q + k) + ar * bi + ai * br).store (c + q + k);
            }
    }
    void run (float* x, int left) noexcept
    {
        const int rounds = f.bits - 1, N = f.N;                             // 0 load, 1 .. rounds, split; then per voice: products, join, rounds, out
        while (left > 0 && stage != kDone)
        {
            const int per = rounds + 3, v = stage <= rounds + 1 ? -1 : (stage - rounds - 2) / per, s = v < 0 ? 0 : (stage - rounds - 2) % per; int len, cost;
            if (v > 1) { stage = kDone; break; }
            if (v < 0) { len = stage == 0 || stage == 1 ? N / 4 : stage <= rounds ? N / 8 : P + 1; cost = stage == 0 ? loadPrice : stage == 1 ? FftRounds::kFour : stage <= rounds ? FftRounds::passCost (stage) : kSplit; }
            else if (! active[v]) { len = 0; cost = 1; }
            else { len = s == 0 ? std::min (parts[v], filled) * groups : s == 1 ? P : s == 2 ? N / 4 : s <= rounds + 1 ? N / 8 : P; cost = s == 0 ? mulPrice : s == 1 ? joinPrice : s == 2 ? FftRounds::kFour : s <= rounds + 1 ? FftRounds::passCost (s - 1) : kOut; }
            int n = std::min (len - unit, std::max (1, left / cost));
            if (n > 0)
            {
                if (v < 0)
                {
                    if (stage == 0) { const float *a = in.data(), *b = a + 4 * P; for (int i = 4 * unit; i < 4 * (unit + n); ++i) { const int j = (start + i) & (4 * P - 1); const size_t t = (size_t) f.order[(size_t) i]; f.re[t] = a[j]; f.im[t] = b[j]; } }
                    else if (stage == 1) FftRounds::four (f.re.data(), f.im.data(), 1.0f, unit, n);
                    else if (stage <= rounds) f.pass (1.0f, 1 << stage, unit, n);
                    else { float* o = x + (size_t) head * (size_t) (4 * q); for (int k = unit; k < unit + n; ++k) { const size_t a = (size_t) k, b = (size_t) ((N - k) & (N - 1)); o[k] = 0.5f * (f.re[a] + f.re[b]); o[q + k] = 0.5f * (f.im[a] - f.im[b]); o[2 * q + k] = 0.5f * (f.im[a] + f.im[b]); o[3 * q + k] = 0.5f * (f.re[b] - f.re[a]); } }
                }
                else if (s == 0) { const int g = unit % groups; n = std::min (n, groups - g); multiply (v, x, unit / groups, g, n); }
                else if (s == 1)                                            // both channels into one transform again; what was added up is cleared on the way
                {
                    float* c = acc.data() + v * 4 * q;
                    for (int k = unit; k < unit + n; ++k)
                    {
                        if (k == 0) { const size_t a = (size_t) f.order[0], b = (size_t) f.order[(size_t) P]; f.re[a] = c[0]; f.im[a] = c[2 * q]; f.re[b] = c[P]; f.im[b] = c[2 * q + P]; for (int j = 0; j < 4; ++j) c[j * q] = c[j * q + P] = 0.0f; continue; }
                        const size_t a = (size_t) f.order[(size_t) k], b = (size_t) f.order[(size_t) (N - k)]; const float lr = c[k], li = c[q + k], rr = c[2 * q + k], ri = c[3 * q + k]; c[k] = c[q + k] = c[2 * q + k] = c[3 * q + k] = 0.0f;
                        f.re[a] = lr - ri; f.im[a] = li + rr; f.re[b] = lr + ri; f.im[b] = rr - li;
                    }
                }
                else if (s == 2) FftRounds::four (f.re.data(), f.im.data(), -1.0f, unit, n);
                else if (s <= rounds + 1) f.pass (-1.0f, 1 << (s - 1), unit, n);
                else { float* o = out.data() + (side ^ 1) * 4 * P + 2 * v * P; for (int i = unit; i < unit + n; ++i) { o[i] = f.re[(size_t) (P + i)]; o[P + i] = f.im[(size_t) (P + i)]; } }
            }
            left -= std::max (0, n) * cost; if ((unit += std::max (0, n)) >= len) { unit = 0; ++stage; if (v == 1 && s == per - 1) stage = kDone; }
        }
    }
    FftRounds f; std::vector<float> in, acc, out; const float* h[2] {}; int parts[2] {}; bool active[2] {};
    int P = 128, number = 0, places = 1, q = 260, groups = 65, cnt = 0, w = 0, start = 0, head = 0, filled = 0, stage = kDone, unit = 0, side = 0, budget = 1, first = 1, back = 1, loadPrice = 9, joinPrice = 5, mulPrice = 7;
};

// The two stages, the response in use and the change to the next one
class RoomCore
{
public:
    ~RoomCore() { delete plan[0]; delete plan[1]; delete keep; }
    void prepare (double sampleRate)
    {
        sr = sampleRate; const int k = roomScale (sr); large = kRoomLarge * k; fadeLen = std::min (large - 16, (int) (0.050 * sr)); for (int j = 0; j < 2; ++j) stage[j].prepare (j, (j == 0 ? kRoomSmall : kRoomLarge) * k, RoomPlan::mostParts (j, sr));
        near0.assign (stage[0].need(), 0.0f); memory.store (nullptr); std::vector<float>().swap (far0); restart();
    }
    void provide() { if (memory.load() == nullptr) { far0.assign (stage[1].need(), 0.0f); memory.store (far0.data(), std::memory_order_release); } }      // 5 MB, only when the effect is plugged in. Never on the audio thread
    RoomExchange& box() noexcept { return exchange; }
    template <typename F> void eachLine (F&& f) { for (auto& s : stage) s.eachLine (f); }
    void restart() noexcept { for (auto& s : stage) s.restart(); pos = 0; fresh = true; if (phase != 0) { drop (cur); cur ^= 1; phase = 0; } wire(); }
    void next (float l, float r, float& wl, float& wr) noexcept
    {
        if (pos == 0) turn();
        float a[2], b[2], c[2], d[2]; stage[0].next (l, r, near0.data(), a, b); if (float* past = memory.load (std::memory_order_acquire); past != nullptr) stage[1].next (l, r, past, c, d); else c[0] = c[1] = d[0] = d[1] = 0.0f;
        const int o = cur ^ 1; wl = a[cur] + c[cur]; wr = b[cur] + d[cur]; if (phase == 2) { const float g = pos >= fadeLen ? 1.0f : fxSmoothstep ((float) pos / (float) fadeLen); wl += g * (a[o] + c[o] - wl); wr += g * (b[o] + d[o] - wr); }
        if (++pos >= large) pos = 0;
    }
    const RoomPlan* playing() const noexcept { return plan[phase == 2 ? cur ^ 1 : cur]; }      // changes only where turned() is true
    bool turned() const noexcept { return pos == 1; }

private:
    void drop (int v) noexcept { if (plan[v] != nullptr && ! exchange.giveBack (plan[v])) keep = plan[v]; plan[v] = nullptr; }      // keep: no room to give it back, the next response waits until there is
    const RoomPlan* fetch() noexcept { if (keep != nullptr) { if (! exchange.giveBack (keep)) return nullptr; keep = nullptr; } const auto* p = exchange.take(); if (p != nullptr && p->rate != sr) { if (! exchange.giveBack (p)) keep = p; p = nullptr; } return p; }
    void wire() noexcept { for (int v = 0; v < 2; ++v) { for (auto& s : stage) s.use (v, plan[v]); stage[0].work (v, v == cur || phase != 0); stage[1].work (v, phase == 2 ? v != cur : v == cur || phase == 1); } }
    void turn() noexcept                                                  // where a large piece begins
    {
        if (phase == 1) { phase = 2; wire(); return; }                     // the new one is complete: over to it
        if (phase == 2) { drop (cur); cur ^= 1; phase = 0; }
        if (plan[cur] != nullptr && plan[cur]->rate != sr) drop (cur);
        if (const auto* p = fetch(); p != nullptr) { if (fresh) { drop (cur); plan[cur] = p; } else { plan[cur ^ 1] = p; phase = 1; } }
        fresh = false; wire();
    }
    double sr = 48000; RoomStage stage[2]; std::vector<float> near0, far0; std::atomic<float*> memory { nullptr }; RoomExchange exchange; const RoomPlan *plan[2] {}, *keep = nullptr;
    int large = kRoomLarge, pos = 0, cur = 0, phase = 0, fadeLen = 2400; bool fresh = true;
};

struct RoomParams { float mix = 0, pre = 0, bassHz = 150; bool wetOnly = false; const float* mixMod = nullptr; };      // pre: seconds. Everything else is in the response

class RoomReverb
{
public:
    static constexpr double kMostPre = 0.25;
    void prepare (double sampleRate)
    {
        sr = sampleRate; core.prepare (sr); int n = 1; while (n < (int) (kMostPre * sr) + 64) n <<= 1; for (auto& b : line) b.assign ((size_t) n, 0.0f); mask = n - 1;
        split.prepare (sr); level.prepare (sr); level.noise (1.0f); tapLen = (int) (0.025 * sr) & ~15; restart();
    }
    void provide() { core.provide(); }
    RoomExchange& box() noexcept { return core.box(); }
    template <typename F> void eachLine (F&& f) { core.eachLine (f); for (auto& b : line) f (b); }
    void restart() noexcept { core.restart(); split.reset(); level.reset(); mix.reset(); count = w = 0; fresh = true; tapAt = -1; tap = tapStep = 0; }
    void process (float* l, float* r, int n, const RoomParams& p) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (count == 0)
            {
                split.tick (p.bassHz); mix.to (p.wetOnly ? 1.0f : p.mix, fxCoef (0.008, sr, 16)); const int want = std::min (mask - 32, std::max (0, (int) std::lround ((double) p.pre * sr)));
                if (fresh) { fresh = false; tap0 = tap1 = want; }
                if (tapAt < 0 && want != tap0) { tap1 = want; tapAt = 0; }
                if (tapAt >= 0) { if (tapAt >= tapLen) { tapAt = -1; tap0 = tap1; tap = tapStep = 0; } else { tap = fxSmoothstep ((float) tapAt / (float) tapLen); tapAt += 16; tapStep = (fxSmoothstep ((float) tapAt / (float) tapLen) - tap) / 16.0f; } }
            }
            count = (count + 1) & 15; float loL, loR, h[2], x[2]; split.process (l[i], r[i], loL, loR, h[0], h[1]);
            for (int c = 0; c < 2; ++c) { line[c][(size_t) w] = h[c]; const float a = line[c][(size_t) ((w - tap0) & mask)]; x[c] = tapAt < 0 ? a : a + tap * (line[c][(size_t) ((w - tap1) & mask)] - a); } w = (w + 1) & mask; if (tapAt >= 0) tap += tapStep;
            float wl, wr; core.next (x[0], x[1], wl, wr); if (core.turned()) if (const auto* q = core.playing(); q != nullptr) level.decay (q->reverse ? 20.0 * q->length / sr : q->seconds, sr);      // backwards the loud part comes at the end: how loud the input was is remembered as long as the response lasts
            const float loud = level.next (h[0], h[1], wl, wr), m = p.wetOnly ? 1.0f : std::min (1.5f, std::max (0.0f, mix.v + (p.mixMod != nullptr ? p.mixMod[i] : 0.0f))); mix.next(); if (p.wetOnly) l[i] = r[i] = 0.0f;
            l[i] += m * loud * wl; r[i] += m * loud * wr;
        }
    }
    bool ready() const noexcept { return core.playing() != nullptr; }         // tests

private:
    double sr = 48000; RoomCore core; std::vector<float> line[2]; FxSplit split; ModeLevel level; FxSlide mix; int mask = 0, w = 0, count = 0, tapLen = 1200, tapAt = -1, tap0 = 0, tap1 = 0; float tap = 0, tapStep = 0; bool fresh = true;
};
}
