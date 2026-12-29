#pragma once
// Echo kind "Tonhoehe" (echo_engine 7, docs/Effekte-2-Plan.md section 5): every repeat is shifted once more by echo2_pitch semitones. Own code.
// Method: Laroche and Dolson, "New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects" (1999). The peaks of the spectrum are looked for, the exact
// frequency of each comes from how far its phase has turned since the last step, its surroundings move by whole bins and what is missing is made up by a phase that keeps turning.
// Left and right share the peaks and the turning, so the stereo image stays as it is.
// The window follows the echo time: 8192 (at 48 kHz) from 230 ms on, 4096 below. Its delay is taken off the echo time.
// One step is 7/32 of the window: with a quarter a single tone is 44 to 47 dB clean, so 55 dB and more, and at 44.1 kHz the long window still fits into 230 ms.
#include "FxModule.h"
#include "Stft.h"

namespace wts
{
struct PitchShift      // an Op for Stft
{
    double ratio = 1.0;
    void prepare (const Stft& s) { bins = s.bins(); pad = (bins + 7) & ~3; hop = s.step(); window = s.window(); mem.assign ((size_t) (12 * pad), 0.0f); peak.assign ((size_t) (bins / 2 + 4), 0); restart(); }
    void restart() noexcept { std::fill (mem.begin(), mem.end(), 0.0f); resetMeta(); }
    void resetMeta() noexcept { peaks = 0; at = -1; }
    std::vector<float>& memory() noexcept { return mem; }
    void begin() noexcept { q = ratio; peaks = 0; at = -1; }
    int passes() const noexcept { return 4; }
    int length (int p) const noexcept { return p == 1 || p == 2 ? bins : pad / 4; }
    int cost (int p) const noexcept { return p == 0 ? 14 : p == 1 ? 10 : p == 2 ? 48 : 10; }
    int total() const noexcept { return cost (0) * length (0) + cost (1) * length (1) + cost (2) * length (2) + cost (3) * length (3); }
    void run (int p, int from, int n, StftBins& b) noexcept
    {
        if (p == 0)      // loudness of every bin and how far it has turned, both channels together
            for (int k = 4 * from; k < 4 * (from + n); k += 4)
            {
                F4 power = F4::zero(), cr = F4::zero(), ci = F4::zero();
                for (int c = 0; c < 2; ++c)
                {
                    const F4 x = F4::load (b.re[c] + k), y = F4::load (b.im[c] + k), u = F4::load (row (2 * c) + k), v = F4::load (row (2 * c + 1) + k);
                    power = power + x * x + y * y; cr = cr + x * u + y * v; ci = ci + y * u - x * v; x.store (row (2 * c) + k); y.store (row (2 * c + 1) + k);
                }
                power.store (row (4) + k); cr.store (row (5) + k); ci.store (row (6) + k);
            }
        else if (p == 1)
        {
            const float* a = row (4); for (int k = std::max (2, from); k < std::min (bins - 2, from + n); ++k) if (a[k] > a[k - 1] && a[k] >= a[k + 1] && a[k] > a[k - 2] && a[k] >= a[k + 2] && peaks < (int) peak.size()) peak[(size_t) peaks++] = k;
        }
        else if (p == 2)
        {
            float* rot = row (7); int k = from; const int end = from + n; if (peaks == 0) return;
            while (k < end)
            {
                if (at < 0 || k >= until) next (at + 1);
                const int z = std::min (end, until), lo = std::max (k, 1 - shift), hi = std::min (z, bins - 1 - shift);
                for (int j = k; j < z; ++j) rot[j] = turn;
                for (int c = 0; c < 2; ++c) { const float *x = row (2 * c), *y = row (2 * c + 1); float *u = row (8 + 2 * c) + shift, *v = row (9 + 2 * c) + shift; for (int j = lo; j < hi; ++j) { u[j] += x[j] * co - y[j] * si; v[j] += x[j] * si + y[j] * co; } }
                k = z;
            }
        }
        else for (int k = 4 * from; k < 4 * (from + n); k += 4) for (int c = 0; c < 2; ++c) { F4::load (row (8 + 2 * c) + k).store (b.re[c] + k); F4::load (row (9 + 2 * c) + k).store (b.im[c] + k); F4::zero().store (row (8 + 2 * c) + k); F4::zero().store (row (9 + 2 * c) + k); }
    }
private:
    float* row (int k) noexcept { return mem.data() + (size_t) (k * pad); }      // 0-3 the spectrum as it came (until the next step: the last one), 4 loudness, 5-6 turning, 7 phase added so far, 8-11 the new spectrum
    static double wrap (double x) noexcept { return x - 6.283185307179586 * std::floor (x / 6.283185307179586 + 0.5); }
    void next (int i) noexcept                                              // on to the i-th peak; its realm reaches half way to its neighbours
    {
        at = i; const int k = peak[(size_t) i]; until = i + 1 < peaks ? (k + peak[(size_t) i + 1] + 1) / 2 : bins;
        const double tau = 6.283185307179586, even = tau * k * hop / window, w = even + wrap (std::atan2 ((double) row (6)[k], (double) row (5)[k]) - even), more = w * (q - 1.0);
        shift = (int) std::lround (more * window / (tau * hop)); const double t = wrap ((double) row (7)[k] + more); turn = (float) t;
        const double sign = (shift & 1) != 0 ? -1.0 : 1.0; co = (float) (sign * std::cos (t)); si = (float) (sign * std::sin (t));      // the phase counts from the middle of the window: moving by an odd number of bins turns it over
    }
    int bins = 0, pad = 0, hop = 0, window = 0, peaks = 0, at = -1, until = 0, shift = 0; double q = 1.0; float turn = 0, co = 1, si = 0; std::vector<float> mem; std::vector<int> peak;
};

struct PitchEchoParams
{
    float time = 0.35f, fb = 0.35f, lp = 5000, hp = 120, mix = 0, offset = 0, bassHz = 150, pitch = 12; bool pingPong = false, wetOnly = false, synced = false;
    const float *duck = nullptr, *mixMod = nullptr, *fbMod = nullptr, *timeMod = nullptr, *pitchMod = nullptr;      // pitchMod: 1 = an octave
};

class PitchEcho
{
public:
    static constexpr double kMaxSeconds = 8.0, kLong = 0.230, kShort = 0.110;
    void prepare (double sampleRate)
    {
        sr = sampleRate; int n = 1; while (n < (int) (kMaxSeconds * sr) + 4096) n <<= 1; for (auto& b : line) b.assign ((size_t) n, 0.0f); mask = n - 1;
        for (int k = 0; k < 2; ++k) { st[k].prepare (Stft::windowFor (k == 0 ? 4096 : 8192, sr), 4); st[k].setStep (st[k].window() / 32 * 7); op[k].prepare (st[k]); } fadeLen = (int) (0.025 * sr) & ~15; split.prepare (sr); out.prepare (sr); restart();
    }
    template <typename F> void eachLine (F&& f) { for (auto& b : line) f (b); for (auto& s : st) f (s.memory()); }
    void restart() noexcept
    {
        w = count = 0; fresh = true; use = coming = cleaning = -1; cleanAt = 0; run = 0; fadeAt = -1; blend = blendStep = 0; mixCur = -1; split.reset(); out.reset(); for (auto& s : st) s.restart(); for (auto& o : op) o.restart();
        for (auto* g : { &gFb, &gPing, &gLp, &gHp }) g->reset(); rFb = rPing = {}; for (int c = 0; c < 2; ++c) { back[c] = 0; fLp[c].reset(); fHp[c].reset(); }
    }
    void process (float* l, float* r, int n, const PitchEchoParams& p) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (count == 0) tick (p, i);
            count = (count + 1) & 15; if (cleaning >= 0) cleanStep();
            float lowL, lowR, x[2], y[2]; split.process (l[i], r[i], lowL, lowR, x[0], x[1]);
            shifted (use, y); if (coming >= 0) { float z[2]; shifted (coming, z); const float g = run < warm ? 0.0f : fxSmoothstep ((float) (run - warm) / (float) fadeLen); y[0] += g * (z[0] - y[0]); y[1] += g * (z[1] - y[1]); if (++run >= warm + fadeLen) { use = coming; coming = -1; } }
            // round again: high-pass, low-pass, the sides change places. tanh keeps it from ever running away
            for (int c = 0; c < 2; ++c) { double lo, hi; fHp[c].process ((double) y[c], h[0], h[1], h[2], lo, hi); fLp[c].process (hi, t[0], t[1], t[2], lo, hi); back[c] = fxFlush ((float) std::tanh ((double) rFb.v * lo)); }
            const float m = 0.5f * (x[0] + x[1]); x[0] += rPing.v * (m - x[0]); x[1] -= rPing.v * x[1];
            line[0][(size_t) w] = x[0] + back[1]; line[1][(size_t) w] = x[1] + back[0]; w = (w + 1) & mask; if (fadeAt >= 0) blend += blendStep; rFb.next(); rPing.next();
            float deep[2]; out.process (y[0], y[1], deep[0], deep[1], y[0], y[1]);      // shifted down it would reach below the bass line
            mixCur += (mixTo - mixCur) * mixC; const float g = (p.wetOnly ? 1.0f : mixCur) * (p.duck != nullptr ? p.duck[i] : 1.0f); if (p.wetOnly) l[i] = r[i] = 0.0f;
            l[i] += g * y[0]; r[i] += g * y[1];
        }
    }

private:
    static constexpr size_t kCleanRate = 256;
    void cleanStep() noexcept
    {
        auto& a = st[cleaning].memory(); auto& b = op[cleaning].memory();
        const size_t na = a.size(), total = na + b.size();
        const size_t end = std::min (total, cleanAt + kCleanRate);
        if (cleanAt < na) { const size_t hi = std::min (na, end); std::fill (a.begin() + (ptrdiff_t) cleanAt, a.begin() + (ptrdiff_t) hi, 0.0f); }
        if (end > na) { const size_t lo = cleanAt > na ? cleanAt - na : 0; std::fill (b.begin() + (ptrdiff_t) lo, b.begin() + (ptrdiff_t) (end - na), 0.0f); }
        cleanAt = end;
        if (cleanAt >= total) { st[cleaning].restart(); op[cleaning].resetMeta(); coming = cleaning; cleaning = -1; cleanAt = 0; run = 0; warm = st[coming].latency() + st[coming].window(); }
    }
    void shifted (int k, float* y) noexcept { float in[2]; for (int c = 0; c < 2; ++c) { auto tap = [&] (int d) { return line[c][(size_t) ((w - std::max (1, d - st[k].latency())) & mask)]; }; const float a = tap (at0[c]); in[c] = fadeAt < 0 ? a : a + blend * (tap (at1[c]) - a); } st[k].process (in[0], in[1], y[0], y[1], op[k]); }
    void tick (const PitchEchoParams& p, int i) noexcept
    {
        const float c = fxCoef (0.03, sr, 16); split.tick (p.bassHz); out.tick (p.bassHz); mixC = fxCoef (0.01, sr);
        rFb.to (gFb.step (std::min (0.95f, std::max (0.0f, p.fb + (p.fbMod != nullptr ? p.fbMod[i] : 0.0f))), c)); rPing.to (gPing.step (p.pingPong ? 1.0f : 0.0f, c)); mixTo = std::max (0.0f, p.mix + (p.mixMod != nullptr ? p.mixMod[i] : 0.0f)); if (mixCur < 0.0f) mixCur = mixTo;
        auto coefs = [this] (double hz, double* a) { const double k = std::tan (3.141592653589793 * std::min (hz, 0.45 * sr) / sr); a[0] = 1.0 / (1.0 + k * (k + 1.41421356237)); a[1] = k * a[0]; a[2] = k * a[1]; };
        coefs ((double) gLp.step (std::min (7500.0f, p.lp), c), t); coefs ((double) gHp.step (std::max (160.0f, p.hp), c), h);
        const double semis = std::min (12.0, std::max (-12.0, (double) p.pitch + (p.pitchMod != nullptr ? 12.0 * (double) p.pitchMod[i] : 0.0))); op[0].ratio = op[1].ratio = std::exp2 (semis / 12.0);
        // --- time: never shorter than the small window takes. In time with the beat a value that is too short is doubled until it fits
        const double least = std::max (kShort * sr, (double) st[0].latency() + 8.0), longest = kMaxSeconds * sr; double d = std::max (0.005 * sr, (double) p.time * sr); if (p.synced) while (d < least) d *= 2.0;
        if (p.timeMod != nullptr && p.timeMod[i] != 0.0f) d *= std::exp2 ((double) p.timeMod[i]);
        const int want[2] = { (int) std::lround (std::min (longest, std::max (least, d))), (int) std::lround (std::min (longest, std::max (least, d * (p.pingPong ? 1.0 : 1.0 + (double) p.offset)))) };
        if (fresh) { fresh = false; use = fits (want) ? 1 : 0; for (int q = 0; q < 2; ++q) at0[q] = at1[q] = want[q]; }
        if (fadeAt < 0 && (at0[0] != want[0] || at0[1] != want[1])) { for (int q = 0; q < 2; ++q) at1[q] = want[q]; fadeAt = 0; }
        if (fadeAt >= 0)
        {
            if (fadeAt >= fadeLen) { fadeAt = -1; for (int q = 0; q < 2; ++q) at0[q] = at1[q]; blend = blendStep = 0.0f; }
            else { blend = fxSmoothstep ((float) fadeAt / (float) fadeLen); fadeAt += 16; blendStep = (fxSmoothstep ((float) fadeAt / (float) fadeLen) - blend) / 16.0f; }
        }
        // --- window: the other one is cleared incrementally and runs along unheard until it is full, then 25 ms from one to the other
        if (coming < 0 && cleaning < 0)
        {
            const bool big = fits (want), room = std::min (want[0], want[1]) > st[1].latency();
            if (use == 0 && big) start (1); else if (use == 1 && ! room) start (0);
        }
    }
    bool fits (const int* want) const noexcept { return std::min (want[0], want[1]) >= std::max ((int) (kLong * sr), st[1].latency() + 32); }
    void start (int k) noexcept { cleaning = k; cleanAt = 0; }

    double sr = 48000, t[3] {}, h[3] {}; int mask = 0, w = 0, count = 0, use = 0, coming = -1, cleaning = -1, run = 0, warm = 0, fadeLen = 1200, fadeAt = -1, at0[2] {}, at1[2] {}; size_t cleanAt = 0; bool fresh = true; std::vector<float> line[2]; Stft st[2]; PitchShift op[2];
    FxSplit split, out; FxGlide gFb, gPing, gLp, gHp; FxRamp rFb, rPing; Tpt2 fLp[2], fHp[2]; float back[2] {}, blend = 0, blendStep = 0, mixCur = -1, mixTo = 0, mixC = 0.01f;
};
}
