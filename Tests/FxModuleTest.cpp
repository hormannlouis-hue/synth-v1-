// The new effect modules, measured through the finished effect chain of the plugin (FxChain with the parameters as the processor hands them over), at 44.1, 48 and 96 kHz.
#include "FxTest.h"
#include "FxChain.h"
#include "Fft.h"
#include "Loudness.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <new>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

// every request for memory while `counting` is on (the audio thread must not make any)
#if defined (__GNUC__) && ! defined (__clang__)
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
static thread_local bool counting = false; static thread_local long long heapCalls = 0;
void* operator new (std::size_t n) { if (counting) ++heapCalls; if (void* q = std::malloc (n > 0 ? n : 1)) return q; throw std::bad_alloc(); }
void operator delete (void* q) noexcept { if (counting && q != nullptr) ++heapCalls; std::free (q); }
void operator delete (void* q, std::size_t) noexcept { if (counting && q != nullptr) ++heapCalls; std::free (q); }

namespace fxtest
{
using namespace wts; using Vec = std::vector<float>; static constexpr double kPi = 3.14159265358979;
static Check check2;
void countMemory (bool on) { counting = on; }
long long memoryCalls() { return heapCalls; }
template <typename... A> static void report (bool ok, const char* f, A... a) { char b[600]; std::snprintf (b, sizeof b, f, a...); check2 (ok, b); }
static double db (double v) { return 20.0 * std::log10 (v + 1.0e-15); }
static int idOf (const char* id) { for (int k = 0; k < kNumFxParams; ++k) if (std::string (kFxParams[k].id) == id) return k; std::printf ("no parameter %s\n", id); return 0; }

struct Rig      // the chain with the default values, one module alone on place 1
{
    float v[kNumFxParams]; FxClassic c; FxChain chain; double sr; bool gateOn = true; double bpm = 120.0; double ppq = 0; bool rolling = false; std::vector<std::pair<int, std::vector<int>>> keys; Vec melody;
    explicit Rig (double rate, int module) : sr (rate) { for (int k = 0; k < kNumFxParams; ++k) v[k] = kFxParams[k].def; for (int k = 0; k < 6; ++k) v[k] = (float) fxOff; v[pSlot0] = (float) module; c.echo.mix = 0.0f; chain.prepare (sr, 150.0f); }
    void set (const char* id, float x) { v[idOf (id)] = x; }
    void run (Vec& l, Vec& r, int from, int to, int blk = 512, const float* const* mod = nullptr)
    {
        Vec gate ((size_t) blk, gateOn ? 1.0f : 0.0f);
        for (int at = from; at < to; at += blk)
        {
            FxBlock b; b.l = l.data() + at; b.r = r.data() + at; b.n = std::min (blk, to - at); b.v = v; b.bpm = bpm; b.gate = gate.data(); b.rolling = rolling; b.ppq = ppq + at * bpm / (60.0 * sr);
            // keys: a list of (sample, notes), handed over like the engine does it
            std::vector<ChordEvent> ev; for (auto& [when, notes] : keys) if (when >= at && when < at + b.n) { ChordEvent e; e.at = when - at; for (int k : notes) if (e.n < kChordNotes) e.note[e.n++] = (int8_t) k; ev.push_back (e); }
            b.chord = ev.data(); b.chordEvents = (int) ev.size(); if (! melody.empty()) b.melodyL = b.melodyR = melody.data() + at;
            if (mod != nullptr) for (int m = 0; m < kNumFxMod; ++m) if (mod[m] != nullptr) { b.mod[m] = mod[m] + at; b.modUsed |= 1u << m; }
            chain.process (b, c);
        }
    }
    void run (Vec& l, Vec& r, int blk = 512) { run (l, r, 0, (int) l.size(), blk); }
};
static double rms (const Vec& x, double a, double b) { double e = 0; for (size_t i = (size_t) a; i < (size_t) b; ++i) e += (double) x[i] * x[i]; return std::sqrt (e / (b - a) + 1.0e-30); }
static double reverbTime (const Vec& x, size_t from, double sr)      // energy still to come, from -5 to -35 dB, times two
{
    std::vector<double> c (x.size() + 1); for (size_t i = x.size(); i-- > from;) c[i] = c[i + 1] + (double) x[i] * x[i];
    size_t a = 0, b = 0; for (size_t i = from; i < x.size(); ++i) { const double d = 10.0 * std::log10 (c[i] / c[from] + 1e-30); if (a == 0 && d < -5) a = i; if (d < -35) { b = i; break; } } return 2.0 * (double) (b - a) / sr;
}
static std::vector<double> spectrum (const Vec& x, size_t from, int n, bool window)
{
    std::vector<std::complex<double>> a ((size_t) n); for (int i = 0; i < n && from + (size_t) i < x.size(); ++i) { const double t = 2 * kPi * i / n; a[(size_t) i] = x[from + (size_t) i] * (window ? 0.355768 - 0.487396 * std::cos (t) + 0.144232 * std::cos (2 * t) - 0.012604 * std::cos (3 * t) : 1.0); }
    fft (a, false); std::vector<double> m ((size_t) n / 2); for (size_t k = 0; k < m.size(); ++k) m[k] = std::norm (a[k]); return m;
}

// ------------------------------------------------ a knob is turned hard while a dark, steady sound runs: no click
struct Turn { const char* id; float a, b; double sec = 0.6, more = 0; };      // more: a sound that slides up an octave bends 18 dB sharper all by itself. sec: how long each position is held; long enough for the sound to settle, or the last third is no steady sound. more: extra dB where the knob slides the pitch by design
static double sharpest (const Vec& l, const Vec& r, int from, int to) { double m = 0; for (auto* x : { &l, &r }) for (int i = std::max (3, from); i < to; ++i) { const auto& y = *x; const size_t j = (size_t) i; m = std::max (m, std::abs ((double) y[j] - 3.0 * y[j - 1] + 3.0 * y[j - 2] - y[j - 3])); } return m; }
static double where (const Vec& l, const Vec& r, int from, int to) { double m = 0; int at = 0; for (int i = from; i + 16 < to; i += 16) { const double v = sharpest (l, r, i, i + 16); if (v > m) { m = v; at = i; } } return at; }
static void rides (const char* what, int module, std::vector<std::pair<const char*, float>> setup, std::vector<Turn> turns, std::function<void (Rig&)> more = {})
{
    const double sr = 48000.0; const int calm = (int) (1.2 * sr); double worst = -200; std::string at; int bad = 0;
    for (auto& t : turns)
        for (int blk : { 64, 441 })
        {
            const int part = (int) (t.sec * sr);
            Rig g (sr, module); for (auto& [id, x] : setup) g.set (id, x); if (more) more (g);
            auto put = [&] (float x) { const std::string id = t.id; if (id == "reverb_mix") g.c.revMix = x; else if (id == "reverb_time") g.c.revTime = x; else if (id == "reverb_pre") g.c.revPre = x; else if (id == "reverb_low") g.c.revLow = x; else if (id == "reverb_damp") g.c.revDamp = x;
                else if (id == "echo_mix") g.c.echo.mix = x; else if (id == "echo_fb") g.c.echo.feedback = x; else if (id == "echo_time") g.c.echo.timeSec = x; else if (id == "echo_lp") g.c.echo.lpHz = x; else if (id == "drive") g.c.drive = x; else if (id == "chorus_mix") g.c.chorusMix = x; else g.set (t.id, x); };
            put (t.a); const int total = calm + 3 * part; Vec l ((size_t) total), r ((size_t) total);
            for (int i = 0; i < total; ++i) { const double s = i / sr, in = std::min (1.0, s / 0.4); l[(size_t) i] = (float) (in * 0.12 * (std::sin (2 * kPi * 220 * s) + std::sin (2 * kPi * 277.18 * s + 1) + std::sin (2 * kPi * 329.63 * s + 2))); r[(size_t) i] = (float) (in * 0.12 * (std::sin (2 * kPi * 220 * s + 0.6) + std::sin (2 * kPi * 277.18 * s) + std::sin (2 * kPi * 329.63 * s + 1))); }
            g.run (l, r, 0, calm, blk); put (t.b); g.run (l, r, calm, calm + part, blk); put (t.a); g.run (l, r, calm + part, calm + 2 * part, blk); put (0.5f * (t.a + t.b)); g.run (l, r, calm + 2 * part, total, blk);
            // the sound may well become sharper with the new setting; a click is sharper than both the old and the new steady state
            const double quiet = std::max (sharpest (l, r, calm / 2, calm), std::max (sharpest (l, r, calm + part * 2 / 3, calm + part), sharpest (l, r, total - part / 3, total))), all = sharpest (l, r, calm / 2, total), k = db (all / quiet);
            // a step of height h bends the curve by 2 h: how high would the step be, against the loudest sample? Below a thousandth (-60 dB) nothing is heard, however dark the sound is
            double loud = 0; for (float x : l) loud = std::max (loud, (double) std::abs (x)); const double step = db (0.5 * all / loud), bend = std::min (k - 6.0 - t.more, step + 60.0);
            if (bend > worst) { worst = bend; at = t.id; } if (bend > 0.0) { ++bad; std::printf ("    %s %g > %g (blocks of %d): %+.1f dB, a step of %.0f dB at %.4f s\n", t.id, t.a, t.b, blk, k, step, where (l, r, calm / 2, total) / sr); }
        }
    report (bad == 0, "%s: %d knobs turned hard, no click; closest is %s, %.1f dB below the limit (6 dB over the steady sound and a step of -60 dB)", what, (int) turns.size(), at.c_str(), -worst);
}
static void blocks (const char* what, int module, std::vector<std::pair<const char*, float>> setup, std::function<void (Rig&, int)> change)      // change (rig, step 0..3) at 0.25 s each
{
    std::vector<std::pair<Vec, Vec>> all; const int part = 12000;
    for (int blk : { 480, 1, 17, 64, 1000, 0 })
    {
        Rig g (48000.0, module); for (auto& [id, x] : setup) g.set (id, x); std::mt19937 rnd (3); std::normal_distribution<float> n; Vec l ((size_t) (4 * part)), r = l; for (size_t i = 0; i < l.size(); ++i) { l[i] = 0.1f * n (rnd); r[i] = 0.1f * n (rnd); }
        for (int s = 0; s < 4; ++s) { change (g, s); for (int at = s * part; at < (s + 1) * part;) { const int m = std::min ((s + 1) * part - at, blk > 0 ? blk : 1 + (int) (rnd() % 700)); g.run (l, r, at, at + m, m); at += m; } }
        all.push_back ({ l, r });
    }
    double worst = 0, loud = 0; for (auto& a : all) for (size_t i = 0; i < a.first.size(); ++i) { worst = std::max ({ worst, (double) std::abs (a.first[i] - all[0].first[i]), (double) std::abs (a.second[i] - all[0].second[i]) }); loud = std::max (loud, (double) std::abs (a.first[i])); }
    report (worst == 0.0 && loud > 0.01, "%s: blocks of 1, 17, 64, 480, 1000 and random give the same samples (difference %g)", what, worst);
}
// below fx_bass_hz the effect adds nothing: a deep sine comes out as it went in (both channels alike)
static void bassStays (const char* what, int module, std::vector<std::pair<const char*, float>> setup, std::function<void (Rig&)> more = {})
{
    Rig g (48000.0, module); for (auto& [id, x] : setup) g.set (id, x); if (more) more (g); Vec l (96000), r (96000); for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = (float) (0.3 * std::sin (2 * kPi * 45 * (double) i / 48000.0));
    g.run (l, r); double side = 0, mid = 0; for (size_t i = 48000; i < l.size(); ++i) { side += std::pow (0.5 * (l[i] - r[i]), 2); mid += std::pow (0.5 * (l[i] + r[i]), 2); }
    const double level = db (std::sqrt (mid / 48000) / (0.3 / std::sqrt (2.0))), s = 10 * std::log10 (side / mid + 1e-30); report (std::abs (level) < 0.5 && s < -40.0, "%s: 45 Hz stays dry and mono (level %+.2f dB, side %.0f dB)", what, level, s);
}
static double blockLoad (int module, std::vector<std::pair<const char*, float>> setup, std::function<void (Rig&)> more, double& mean)     // the heaviest single block of 64 samples in per cent of its time (median over repeats, so a hiccup of the machine does not count)
{
    const int blocks64 = 3000, repeats = 5; std::vector<std::vector<double>> t ((size_t) blocks64); mean = 0;
    for (int q = 0; q < repeats; ++q)
    {
        Rig g (48000.0, module); for (auto& [id, x] : setup) g.set (id, x); if (more) more (g); std::mt19937 rnd (3); std::normal_distribution<float> n; Vec noise (64 * 64); for (auto& x : noise) x = 0.1f * n (rnd);
        for (int b = 0; b < blocks64; ++b)
        {
            float l[64], r[64]; for (int i = 0; i < 64; ++i) { l[i] = noise[(size_t) ((b % 64) * 64 + i)]; r[i] = noise[(size_t) (((b + 7) % 64) * 64 + i)]; }
            FxBlock x; x.l = l; x.r = r; x.n = 64; x.v = g.v; ChordEvent ev; if (b == 0 && ! g.keys.empty()) { for (int k : g.keys[0].second) ev.note[ev.n++] = (int8_t) k; x.chord = &ev; x.chordEvents = 1; } const auto a = std::chrono::steady_clock::now(); g.chain.process (x, g.c); t[(size_t) b].push_back (std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count());
        }
    }
    double top = 0; for (int b = 0; b < blocks64; ++b) { auto& x = t[(size_t) b]; std::sort (x.begin(), x.end()); const double m = x[0]; mean += m / blocks64; if (b > 100) top = std::max (top, m); }
    const double time = 64.0 / 48000.0; mean *= 100.0 / time; return 100.0 * top / time;
}

// ------------------------------------------------ stage 2: Hall 2
static const char* kChar[] = { "Raum", "Platte", "Halle", "Wolke", "Feder", "Shimmer", "Freeze" };
static void open (Rig& g) { g.c.revMix = 1.0f; g.c.revDamp = 0.0f; g.c.revPre = 0.0f; g.c.revLow = 20.0f; g.set ("rev_engine", 1); g.set ("fx_bass_hz", 60); }
static void hall2()
{
    std::puts ("Hall 2 through the effect chain");
    for (double sr : { 48000.0, 44100.0, 96000.0 })
        for (double T : { 2.0, 8.0 })
        {
            double m = 0; const int lat = 38;
            for (int ch = 0; ch < 2; ++ch) { Rig g (sr, fxHall); open (g); g.c.revTime = (float) T; g.set ("rev2_lo_rt", 1.1f / 1.15f); Vec l ((size_t) (sr * T * 1.3)), r = l; (ch ? r : l)[0] = 1; g.run (l, r); l[(size_t) lat] = 0; r[(size_t) lat] = 0; m += 0.25 * (reverbTime (l, (size_t) lat + 1, sr) + reverbTime (r, (size_t) lat + 1, sr)); }
            report (std::abs (m / T - 1.0) <= 0.02, "%.1f kHz: reverb time %.0f s measured %.3f s (%+.2f %%, goal 2 %%)", sr / 1000, T, m, 100 * (m / T - 1));
        }
    for (int c : { 0, 1, 2, 3, 4, 5 })
    {
        double e[2] {}; for (int side = 0; side < 2; ++side) { Rig g (48000.0, fxHall); open (g); g.set ("rev2_char", (float) c); std::mt19937 rnd (5); std::normal_distribution<float> n; Vec l (144000), r (144000); for (size_t i = 0; i < 96000; ++i) { l[i] = 0.1f * n (rnd); r[i] = side ? -l[i] : l[i]; } Vec dl = l, dr = r; g.run (l, r); for (size_t i = 38; i < l.size(); ++i) e[side] += std::pow (l[i] - dl[i - 38], 2) + std::pow (r[i] - dr[i - 38], 2); }
        Rig g (48000.0, fxHall); open (g); g.set ("rev2_char", (float) c); g.c.revDamp = 0.4f; g.c.revLow = 200; Vec l (1 << 18), r (1 << 18); l[0] = r[0] = 1; g.run (l, r); l[38] = r[38] = 0;      // density: as delivered (low cut 200 Hz, damping 0.4), a click in the middle
        // share of samples above the standard deviation, 1 = as dense as noise; one window of 20 ms scatters by 5 per cent, so nine windows around the time in both channels are averaged
        auto density = [&] (double t) { double sum = 0; int count = 0; for (auto* x : { &l, &r }) for (int off = -4; off <= 4; ++off) { const int n = 960, a = 38 + (int) ((t + 0.0025 * off) * 48000) - n / 2; double s = 0; for (int i = 0; i < n; ++i) s += (double) (*x)[(size_t) (a + i)] * (*x)[(size_t) (a + i)]; s = std::sqrt (s / n); int k = 0; for (int i = 0; i < n; ++i) k += std::abs ((*x)[(size_t) (a + i)]) > s; sum += k / (double) n / 0.3173; ++count; } return sum / count; };
        Rig h (48000.0, fxHall); open (h); h.set ("rev2_char", (float) c); Vec a (1 << 18), b (1 << 18); a[0] = 1; h.run (a, b); a[38] = 0; auto m = spectrum (a, 38, 1 << 17, false); std::vector<double> part (m.begin() + (int) (200 * (1 << 17) / 48000.0), m.begin() + (int) (4000 * (1 << 17) / 48000.0)); std::sort (part.begin(), part.end());
        const double peak = 10 * std::log10 (part[part.size() * 99 / 100] / part[part.size() / 2]), keep = 10 * std::log10 (e[1] / e[0]), d60 = density (0.06), d120 = density (0.12);
        if (c == 2) { report (std::abs (keep) <= 0.5, "%s: side signal against middle signal %+.2f dB (goal 0.5)", kChar[c], keep); report (peak <= 12.0, "%s: resonance peaks %.1f dB over the median (goal 12)", kChar[c], peak); report (d60 >= 0.8 && d120 >= 0.9, "%s: echo density %.2f at 60 ms, %.2f at 120 ms (goal 0.80 / 0.90)", kChar[c], d60, d120); }
        else std::printf ("  [info] %-8s side %+.2f dB, peaks %.1f dB, density %.2f / %.2f\n", kChar[c], keep, peak, d60, d120);
    }
}
static void hall2Shimmer()
{
    std::puts ("Hall 2: shimmer, freeze, movement of the knobs");
    for (double sr : { 48000.0, 44100.0, 96000.0 })
    {
        Rig g (sr, fxHall); open (g); g.set ("rev2_char", 5); g.c.revTime = 6; g.c.revDamp = 0.4f; Vec l ((size_t) (sr * 9)), r = l, d; for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = (float) (0.2 * std::sin (2 * kPi * 440 * (double) i / sr)); d = l; g.run (l, r); for (size_t i = 38; i < l.size(); ++i) l[i] -= d[i - 38];
        const int n = 1 << 18; auto m = spectrum (l, l.size() - (size_t) n, n, true); double in = 0, out = 0, oct = 0; for (size_t k = 1; k < m.size(); ++k) { const double f = (double) k * sr / n; bool h = false; for (int q = 0; q < 6; ++q) { const double c = 440.0 * (1 << q); if (std::abs (1200 * std::log2 (f / c)) < 10) { h = true; if (q == 1) oct += m[k]; } } (h ? in : out) += m[k]; }
        report (10 * std::log10 (in / out) >= 40 && oct > 0.05 * in, "%.1f kHz: shimmer of 440 Hz: octaves %.1f dB over everything else (goal 40)", sr / 1000, 10 * std::log10 (in / out));
    }
    {
        Rig g (48000.0, fxHall); open (g); g.set ("rev2_char", 5); g.set ("rev2_shim", 1); g.c.revTime = 12; std::mt19937 rnd (5); std::normal_distribution<float> n; Vec l (48000 * 60), r = l; for (size_t i = 0; i < l.size(); ++i) { l[i] = 0.1f * n (rnd); r[i] = 0.1f * n (rnd); } g.run (l, r); double top = 0; for (float x : l) top = std::max (top, (double) std::abs (x));
        const double a = db (rms (l, 48000 * 15, 48000 * 25) / rms (l, 48000 * 50, 48000 * 60)); report (std::abs (a) < 0.5 && top < 8, "60 s of noise with full shimmer and 12 s: level stays (%+.2f dB between 20 s and 55 s, peak %.1f)", -a, top);
    }
    for (int way : { 0, 1 })
    {
        Rig g (48000.0, fxHall); open (g); if (way == 1) { g.set ("rev2_char", 6); g.set ("rev2_mod", 1); } std::mt19937 rnd (5); std::normal_distribution<float> n; Vec l (48000 * 64), r = l; for (size_t i = 0; i < 96000; ++i) { l[i] = 0.1f * n (rnd); r[i] = 0.1f * n (rnd); }
        g.run (l, r, 0, 94000); if (way == 0) g.set ("rev2_freeze", 1); g.run (l, r, 94000, (int) l.size()); const double ref = rms (l, 48000 * 3, 48000 * 6); double lo = 200, hi = -200; for (int t = 3; t < 63; t += 3) { const double e = db (rms (l, 48000.0 * t, 48000.0 * (t + 3)) / ref); lo = std::min (lo, e); hi = std::max (hi, e); }
        report (lo > -0.5 && hi < 0.5 && ref > 1e-3, "%s holds 60 s (%+.2f ... %+.2f dB, goal 0.5)", way == 0 ? "freeze switch" : "character Freeze (fills from the first sound on)", lo, hi);
    }
    auto wet = [] (Rig& g) { g.c.revMix = 0.8f; g.c.revTime = 3; g.set ("rev_engine", 1); };
    rides ("Hall 2", fxHall, {}, { { "rev2_size", 0.35f, 1.8f }, { "rev2_size", 1.8f, 0.8f }, { "rev2_char", 2, 0 }, { "rev2_char", 0, 4 }, { "rev2_char", 5, 3 }, { "rev2_char", 2, 6 }, { "rev2_char", 1, 2 }, { "rev2_er", 0, 1 }, { "rev2_mod", 0, 1 }, { "rev2_lo_rt", 0.3f, 2 }, { "rev2_hi_hz", 1000, 12000 }, { "rev2_shim", 0, 1, 1.8 }, { "rev2_freeze", 0, 1 },
        { "reverb_mix", 1, 0 }, { "reverb_time", 0.3f, 12 }, { "reverb_pre", 0, 100 }, { "reverb_low", 20, 1000 }, { "reverb_damp", 0, 1 }, { "rev_engine", 1, 0 }, { "fx_bass_hz", 60, 250 } }, wet);
    {   // size driven by the matrix, up and down once a second
        Rig g (48000.0, fxHall); wet (g); Vec l (48000 * 5), r = l, m (l.size()), z = l; for (size_t i = 0; i < l.size(); ++i) { const double s = (double) i / 48000; l[i] = r[i] = (float) (0.15 * std::min (1.0, s / 0.4) * (std::sin (2 * kPi * 220 * s) + std::sin (2 * kPi * 329.63 * s))); m[i] = s < 2 ? 0.0f : (float) std::sin (2 * kPi * (s - 2)); }
        const float* mod[kNumFxMod] {}; mod[fmSize] = m.data(); g.run (l, r, 0, (int) l.size(), 64, mod); const double all = sharpest (l, r, 96000, (int) l.size()), k = db (all / sharpest (l, r, 48000, 96000)); double loud = 0; for (float x : l) loud = std::max (loud, (double) std::abs (x));
        report (k < 6 || db (0.5 * all / loud) < -60, "size driven up and down by two octaves: sharpest bend %+.1f dB over the steady sound, like a step of %.0f dB", k, db (0.5 * all / loud));
    }
    blocks ("Hall 2", fxHall, {}, [&] (Rig& g, int s) { wet (g); if (s == 1) { g.set ("rev2_size", 1.5f); g.set ("rev2_shim", 0.5f); g.c.revPre = 40; } if (s == 2) g.set ("rev2_char", 4); if (s == 3) { g.set ("rev2_char", 2); g.set ("rev2_freeze", 1); } });
    bassStays ("Hall 2", fxHall, {}, [&] (Rig& g) { wet (g); g.set ("rev2_char", 5); });
    for (int c : { 2, 4, 5 }) { double mean; const double top = blockLoad (fxHall, { { "rev2_char", (float) c } }, wet, mean); std::printf ("  [info] load %-8s: mean %.2f %% of a core, heaviest block of 64 samples %.2f %%\n", kChar[c], mean, top); if (c == 5) report (top < 4.0 * mean, "shimmer: the transform is spread out, the heaviest block costs %.1f times the average", top / mean); }
}

// every knob at random, places and engines changing all the time, the matrix targets driven: no memory request, no NaN, nothing runs away
static void storm()
{
    std::puts ("all effects, all knobs at random: memory, NaN, level");
    for (double sr : { 48000.0, 96000.0 })
    {
        Rig g (sr, fxOff); std::mt19937 rnd (11); std::normal_distribution<float> n; auto u = [&] { return (float) (rnd() % 10001) / 10000.0f; }; float top = 0; bool finite = true; long long calls = 0; Vec l (512), r (512), noise (1 << 16), gate (512, 1.0f); for (auto& x : noise) x = 0.12f * n (rnd);
        std::vector<Vec> mod ((size_t) kNumFxMod, Vec (512)); std::set<int> used;
        for (int b = 0; b < 6000; ++b)
        {
            if (b % 40 == 0) for (int k = 0; k < kNumFxParams; ++k) if (u() < 0.4f) { const auto& d = kFxParams[k]; g.v[k] = d.kind == FxKind::choice ? (float) (rnd() % (unsigned) d.listLength) : d.kind == FxKind::toggle ? (float) (rnd() & 1u) : fxFromNorm (d, u()); }
            if (b % 160 == 0) { for (int k = 0; k < 6; ++k) { g.v[pSlot0 + k] = (float) (rnd() % (unsigned) kNumFxModules); g.v[pOn0 + k] = 1; used.insert ((int) g.v[pSlot0 + k]); } }
            if (b % 60 == 0) { auto& c = g.c; c.revMix = u(); c.revTime = 0.3f + 11 * u(); c.revDamp = u(); c.revPre = 100 * u(); c.revLow = 20 + 900 * u(); c.echo.mix = u(); c.echo.timeSec = 0.02f + u(); c.echo.feedback = 0.95f * u(); c.echo.lpHz = 500 + 17000 * u(); c.echo.hpHz = 20 + 900 * u(); c.pingPong = u() > 0.5f; c.echoOffset = 0.5f * u(); c.duckDb = 12 * u(); c.drive = u(); c.driveMode = (int) (rnd() % 3u); c.chorusMode = (int) (rnd() % 5u); c.chorusMix = u(); c.disp = u(); }
            const int m = 1 + (int) (rnd() % 512u), at = (int) (rnd() % 60000u); for (int i = 0; i < m; ++i) { const float a = (b / 200) % 3 == 2 ? 0.0f : 1.0f; l[(size_t) i] = a * noise[(size_t) (at + i)]; r[(size_t) i] = a * noise[(size_t) (at / 2 + i)]; }
            FxBlock x; x.l = l.data(); x.r = r.data(); x.n = m; x.v = g.v; x.bpm = 90 + 90 * u(); x.gate = gate.data(); ChordEvent ev[3]; for (auto& e : ev) { e.at = (int) (rnd() % (unsigned) m); e.n = (int) (rnd() % 7u); for (int k = 0; k < e.n; ++k) e.note[k] = (int8_t) (rnd() % 128u); } std::sort (ev, ev + 3, [] (const ChordEvent& a1, const ChordEvent& a2) { return a1.at < a2.at; }); x.chord = ev; x.chordEvents = b % 3; x.melodyL = x.melodyR = noise.data(); for (int k = 0; k < kNumFxMod; ++k) if ((b / 100 + k) % 3 == 0) { std::fill_n (mod[(size_t) k].begin(), m, (float) std::sin (0.05 * b + k)); x.mod[k] = mod[(size_t) k].data(); x.modUsed |= 1u << k; } if (b % 500 == 0) { BodyTables t; t.a = b % 1000 == 0 ? woodenBody() : ModalTable {}; t.b = modalTable ({ { 200.0 + b, 1 }, { 900.0 + b, 0.5 } }); g.chain.setBody (t); }
            heapCalls = 0; counting = true; g.chain.process (x, g.c); counting = false; calls += heapCalls;
            for (int i = 0; i < m; ++i) { finite = finite && std::isfinite (l[(size_t) i]) && std::isfinite (r[(size_t) i]); top = std::max ({ top, std::abs (l[(size_t) i]), std::abs (r[(size_t) i]) }); }
        }
        report (calls == 0 && finite && top < 200.0f, "%.0f kHz: %d modules in random chains, %lld memory requests, %s, highest peak %.1f", sr / 1000, (int) used.size() - 1, calls, finite ? "no NaN" : "NaN", (double) top);
    }
}

// ------------------------------------------------ stage 3: Echo 2
static const char* kEcho[] = { "Classic", "Band", "Eimerkette", "Digital", "Diffus", "Rueckwaerts", "Mehrkopf" };
static std::vector<std::pair<const char*, float>> echoKind (int k) { return { { "echo_engine", (float) k }, { "echo2_age", 0.6f }, { "echo2_diff", 0.5f } }; }
static void echo2()
{
    std::puts ("Echo 2 through the effect chain");
    for (int k = 1; k < 7; ++k)
    {
        // a loud, lopsided sound (it carries even harmonics and an offset once it is bent), then silence
        Rig g (48000.0, fxEcho); for (auto& [id, x] : echoKind (k)) g.set (id, x); g.set ("echo2_sat", 1); g.c.echo.mix = 1; g.c.echo.timeSec = 0.3f; g.c.echo.feedback = 0.8f; g.c.echo.lpHz = 8000; g.c.echo.hpHz = 100;
        Vec l (48000 * 8), r = l; for (size_t i = 0; i < 96000; ++i) { const double s = (double) i / 48000; l[i] = r[i] = (float) (0.35 * std::sin (2 * kPi * 330 * s) + 0.2 * std::sin (2 * kPi * 660 * s + 1.2)); }
        g.run (l, r); double dc = 0, most = 0, power = 0; const int win = 48000; for (int a = 48000 * 2 + 2400; a + win < (int) l.size(); a += win / 4) { double m = 0, w = 0; for (int i = 0; i < win; ++i) { const double q = 2 * kPi * i / win, h = 0.355768 - 0.487396 * std::cos (q) + 0.144232 * std::cos (2 * q) - 0.012604 * std::cos (3 * q); m += h * l[(size_t) (a + i)]; w += h; } dc = std::max (dc, std::abs (m / w)); if (a < 48000 * 3) power = std::max (power, rms (l, a, a + win)); } (void) most;
        report (db (dc) < -70 && power > 1.0e-3, "%s: offset in the tail %.0f dBFS (goal below -70), tail %.0f dBFS", kEcho[k], db (dc), db (power));
    }
    for (int k = 1; k < 7; ++k)
    {
        Rig g (48000.0, fxEcho); for (auto& [id, x] : echoKind (k)) g.set (id, x); g.set ("echo2_age", 0.3f); g.c.echo.mix = 1; g.c.echo.timeSec = 0.21f; g.c.echo.feedback = 0.95f; g.c.echo.lpHz = 18000; g.c.echo.hpHz = 20; g.set ("fx_send_lvl", 0);
        // what the loop itself does: a loud second, then 30 s alone
        std::mt19937 rnd (5); std::normal_distribution<float> n; Vec l (48000 * 31), r = l; for (size_t i = 0; i < 48000; ++i) { l[i] = 0.25f * n (rnd); r[i] = 0.25f * n (rnd); } g.run (l, r);
        double top = 0; for (size_t i = 48000 + 480; i < l.size(); ++i) top = std::max (top, (double) std::max (std::abs (l[i]), std::abs (r[i]))); const double a = rms (l, 48000 * 2, 48000 * 4), b = rms (l, 48000 * 28, 48000 * 31);
        report (db (top) <= 1.0 && b < a, "%s: 30 s at feedback 0.95: peak %+.1f dBFS (goal +1.0), level %+.1f dB from 3 s to 30 s", kEcho[k], db (top), db (b / a));
    }
    for (double sr : { 44100.0, 48000.0, 96000.0 }) for (int k : { 1, 2, 3, 4, 6 })
    {
        Rig g (sr, fxEcho); g.set ("echo_engine", (float) k); g.set ("fx_bass_hz", 60); g.c.echo.mix = 1; g.c.echo.timeSec = 0.25f; g.c.echo.feedback = 0; g.c.echo.lpHz = 20000; g.c.echo.hpHz = 20; Vec l ((size_t) (sr / 2)), r = l; l[0] = r[0] = 1; g.run (l, r); l[38] = 0;
        size_t at = 100; for (size_t i = 100; i < l.size(); ++i) if (std::abs (l[i]) > std::abs (l[at])) at = i; const double ms = 1000.0 * ((double) at - 38) / sr, want = k == 6 ? 250.0 / 3 : 250.0; if (k != 6 || sr == 48000.0) report (std::abs (ms - want) < (k == 2 ? 0.4 : 0.05), "%.1f kHz %s: a click of 250 ms comes back after %.2f ms (%.2f expected)", sr / 1000, kEcho[k], ms, want);
    }
    {   // the tape gets older with every round
        Rig g (48000.0, fxEcho); for (auto& [id, x] : echoKind (1)) g.set (id, x); g.c.echo.mix = 1; g.c.echo.timeSec = 0.5f; g.c.echo.feedback = 0.8f; g.c.echo.lpHz = 18000; std::mt19937 rnd (5); std::normal_distribution<float> n; Vec l (48000 * 3), r = l; for (size_t i = 0; i < 9600; ++i) l[i] = r[i] = 0.1f * n (rnd); g.run (l, r);
        auto bright = [&] (double t) { auto m = spectrum (l, (size_t) (t * 48000), 8192, true); double lo = 0, hi = 0; for (size_t k = 40; k < m.size(); ++k) (k * 48000.0 / 8192 < 3000 ? lo : hi) += m[k]; return 10 * std::log10 (hi / lo); };
        const double a = bright (0.51), b = bright (1.01), c = bright (1.51); report (b < a - 3 && c < b - 2, "tape: every round is darker (share above 3 kHz %.1f, %.1f, %.1f dB)", a, b, c);
    }
    {   // backwards: a rising ramp of loudness comes back falling
        Rig g (48000.0, fxEcho); g.set ("echo_engine", 5); g.c.echo.mix = 1; g.c.echo.timeSec = 1.0f; g.c.echo.feedback = 0; std::mt19937 rnd (5); std::normal_distribution<float> n; Vec l (48000 * 3), r = l, d; for (size_t i = 0; i < 48000; ++i) l[i] = r[i] = 0.2f * n (rnd) * (float) std::pow ((double) i / 48000, 3.0); d = l; g.run (l, r); for (size_t i = 38; i < l.size(); ++i) l[i] -= d[i - 38];
        // second pass alone: heads start every half second, so the loud end of the ramp comes back first
        const double a = rms (l, 48000 * 1.05, 48000 * 1.25), b = rms (l, 48000 * 1.6, 48000 * 1.8); report (a > 1.5 * b, "backwards: the loud end of a swell comes first (%.3f, later %.3f)", a, b);
    }
    {
        double e[4] {}; for (int h = 0; h < 4; ++h) { Rig g (48000.0, fxEcho); g.set ("echo_engine", 6); g.set ("echo2_heads", (float) h); g.set ("fx_bass_hz", 60); g.c.echo.mix = 1; g.c.echo.timeSec = 0.6f; g.c.echo.feedback = 0; g.c.echo.hpHz = 20; std::mt19937 rnd (5); std::normal_distribution<float> n; Vec l (48000 * 2), r = l, d; for (auto& x : l) x = 0.1f * n (rnd); r = l; d = l; g.run (l, r); for (size_t i = 38; i < l.size(); ++i) { l[i] -= d[i - 38]; r[i] -= d[i - 38]; }
            Vec m (l.size()); for (size_t i = 0; i < l.size(); ++i) m[i] = 0.5f * (l[i] + r[i]); const double st = std::sqrt (0.5 * (std::pow (rms (l, 48000, 96000), 2) + std::pow (rms (r, 48000, 96000), 2))); e[h] = db (st / rms (d, 48000, 96000)); const double loss = db (rms (m, 48000, 96000) / st); report (loss > -3.0, "heads pattern %d: %.1f dB against dry, mono costs %.1f dB (goal below 3)", h, e[h], -loss); }
    }
}
static void echo2Moves()
{
    std::puts ("Echo 2: knobs, blocks, bass, load");
    auto wet = [] (Rig& g) { g.c.echo.mix = 0.7f; g.c.echo.timeSec = 0.25f; g.c.echo.feedback = 0.6f; };
    for (int k = 1; k < 7; ++k)
        rides (kEcho[k], fxEcho, echoKind (k), { { "echo_mix", 1, 0 }, { "echo_time", 0.12f, 0.31f, 0.6, k <= 2 ? 14.6 : 0.0 }, { "echo_time", 0.31f, 0.3f }, { "echo_fb", 0, 0.95f, 4.0 }, { "echo_lp", 500, 18000 }, { "echo2_age", 0, 1 }, { "echo2_diff", 0, 1 }, { "echo2_sat", 0, 1 }, { "echo2_heads", 0, 3 }, { "echo_engine", (float) k, (float) (k == 6 ? 1 : k + 1) }, { "echo_engine", (float) k, 0 }, { "fx_bass_hz", 60, 250 } }, wet);
    for (int k = 1; k < 7; ++k) blocks (kEcho[k], fxEcho, echoKind (k), [&] (Rig& g, int s) { if (s == 0) wet (g); if (s == 1) { g.c.echo.timeSec = 0.18f; g.c.pingPong = true; } if (s == 2) { g.set ("echo_engine", (float) (k == 6 ? 2 : k + 1)); g.set ("echo2_age", 0.2f); } if (s == 3) g.set ("echo_engine", (float) k); });
    for (int k : { 1, 2, 5, 6 }) bassStays (kEcho[k], fxEcho, echoKind (k), wet);
    for (int k = 1; k < 7; ++k) { double mean; const double top = blockLoad (fxEcho, echoKind (k), wet, mean); std::printf ("  [info] load %-11s: mean %.2f %% of a core, heaviest block of 64 samples %.2f %%\n", kEcho[k], mean, top); }
}

// ------------------------------------------------ stage 4: the reverbs made of modes
static ModalTable bell() { std::vector<ModePick> m; for (auto [q, a] : { std::pair<double, double> { 0.5, 0.5 }, { 1, 1 }, { 1.19, 0.8 }, { 1.5, 0.6 }, { 2, 0.9 }, { 2.51, 0.4 }, { 2.66, 0.45 }, { 3.01, 0.4 }, { 4.1, 0.3 }, { 5.4, 0.25 }, { 6.8, 0.2 }, { 8.2, 0.15 }, { 9.7, 0.1 } }) m.push_back ({ 440 * q, a }); return modalTable (m); }
static double lufs (const Vec& l, const Vec& r, double a, double b) { return loud::momentaryMaxLu (l.data() + (size_t) a, r.data() + (size_t) a, (int) (b - a)); }
struct Played { double at, len, hz; };
static void playNotes (Vec& l, Vec& r, const std::vector<Played>& notes, int partials, double sr)      // plucked, bright tones with a little width
{
    for (auto& p : notes) for (int h = 1; h <= partials; ++h) { const double f = p.hz * h; if (f > 9000) break; for (size_t i = (size_t) (p.at * sr); i < std::min (l.size(), (size_t) ((p.at + p.len + 0.1) * sr)); ++i) { const double t = (double) i / sr - p.at, e = std::min (1.0, t / 0.004) * std::exp (-1.2 * t) * (t > p.len ? std::exp (-(t - p.len) / 0.02) : 1.0), x = 0.12 / h * e; l[i] += (float) (x * std::sin (2 * kPi * f * t + 0.2 * h)); r[i] += (float) (x * std::sin (2 * kPi * f * t + 0.2 * h + 0.5)); } }
}
static void lateDry (Vec& wetL, Vec& wetR, const Vec& l, const Vec& r) { for (size_t i = 38; i < l.size(); ++i) { wetL[i] -= l[i - 38]; wetR[i] -= r[i - 38]; } for (size_t i = 0; i < 38; ++i) wetL[i] = wetR[i] = 0; }
static void modeReverbs()
{
    std::puts ("Klangkoerper and Akkordhall through the effect chain"); const double sr = 48000.0; const ModalTable wood = woodenBody();
    {   // notes exactly on the partials of the body, noise, a melody beside the partials: wet against dry
        double worst = -99, least = 99, worstN = 0; std::string what;
        for (int kind = 0; kind < 6; ++kind) for (float T : { 0.6f, 1.2f, 3.2f }) for (float di : { 0.0f, 0.45f, 1.0f })
        {
            Rig g (sr, fxBody); g.set ("body_mix", 1); g.set ("body_decay", T); g.set ("body_diffuse", di); BodyTables t; t.b = bell(); g.chain.setBody (t); Vec l ((size_t) (sr * 8)), r = l; std::vector<Played> n;
            if (kind == 0) for (int k = 0; k < 12; ++k) n.push_back ({ k * 0.5, 0.45, (double) wood.hz[k % wood.n] }); if (kind == 1) for (int k = 0; k < 3; ++k) n.push_back ({ k * 2.0, 1.9, (double) wood.hz[k] }); if (kind == 2) for (int k = 0; k < 12; ++k) n.push_back ({ k * 0.5, 0.45, 220 * std::exp2 ((k * 5 % 12) / 12.0) });
            if (kind == 3) for (int k = 0; k < 3; ++k) for (int j = 0; j < 3; ++j) n.push_back ({ k * 2.0, 1.9, (double) wood.hz[2 * j + k] }); if (kind == 4) { std::mt19937 rnd (5); std::normal_distribution<float> q; for (size_t i = 0; i < (size_t) (6 * sr); ++i) { l[i] = 0.05f * q (rnd); r[i] = 0.05f * q (rnd); } } if (kind == 5) for (int k = 0; k < 4; ++k) n.push_back ({ k * 1.5, 1.4, (double) bell().hz[k] });
            playNotes (l, r, n, kind == 1 || kind == 5 ? 1 : 12, sr); Vec dl = l, dr = r; const double dry = lufs (l, r, 0, 6 * sr); g.run (l, r); lateDry (l, r, dl, dr); const double d = lufs (l, r, 0, 6 * sr) - dry; if (d > worst) { worst = d; what = std::to_string (kind) + " / " + std::to_string (T); } least = std::min (least, d); if (kind == 4) worstN = std::max (worstN, std::abs (d));
        }
        report (worst <= 3.0, "Klangkoerper: wet against dry %+.1f to %+.1f LU over notes exactly on its partials, chords, a melody and noise (goal at most +3; loudest: sound %s s)", least, worst, what.c_str()); (void) worstN;
    }
    {   // the level does not depend on the decay (noise)
        double lo = 99, hi = -99; for (float T : { 0.2f, 0.5f, 1.2f, 2.5f, 4.0f }) { Rig g (sr, fxBody); g.set ("body_mix", 1); g.set ("body_decay", T); g.set ("body_diffuse", 0); std::mt19937 rnd (5); std::normal_distribution<float> q; Vec l ((size_t) (sr * 14)), r = l; for (size_t i = 0; i < l.size(); ++i) { l[i] = 0.05f * q (rnd); r[i] = 0.05f * q (rnd); } Vec dl = l, dr = r; g.run (l, r); lateDry (l, r, dl, dr); const double v = db (std::hypot (rms (l, 4 * sr, 14 * sr), rms (r, 4 * sr, 14 * sr))); lo = std::min (lo, v); hi = std::max (hi, v); }
        report (hi - lo <= 2.0, "Klangkoerper: level of the reverb over a decay of 0.2 to 4 s: %.2f dB from lowest to highest (goal +-1)", hi - lo);
    }
    {   // it wanders from A to B: early the partials of A are the strong ones, late those of B
        Rig g (sr, fxBody); g.set ("body_mix", 1); g.set ("body_decay", 4); g.set ("body_diffuse", 0); g.set ("body_auto_morph", 1); BodyTables t; std::vector<ModePick> a, b; for (int k = 1; k <= 8; ++k) { a.push_back ({ 300.0 * k, 1.0 / k }); b.push_back ({ 417.0 * k, 1.0 / k }); } t.a = modalTable (a); t.b = modalTable (b); g.chain.setBody (t);
        std::mt19937 rnd (5); std::normal_distribution<float> q; Vec l ((size_t) (sr * 6)), r = l; for (size_t i = 0; i < (size_t) (sr * 1.5); ++i) l[i] = r[i] = 0.05f * q (rnd); Vec dl = l, dr = r; g.run (l, r); lateDry (l, r, dl, dr);
        auto first = [&] (double at) { auto m = spectrum (l, (size_t) (at * sr), 32768, true); size_t k = 180; for (size_t q = 180; q < 310; ++q) if (m[q] > m[k]) k = q; return (double) k * sr / 32768; };      // first partial: 300 Hz in A, 417 Hz in B
        const double a0 = first (0.6), a1 = first (2.5), a2 = first (5.2); report (std::abs (a0 - 300) < 20 && a1 > a0 + 15 && a2 > a1 + 15 && a2 > 365, "Klangkoerper: first partial (A 300 Hz, B 417 Hz): %.0f Hz while the sound lasts, %.0f Hz one second into the tail, %.0f Hz at its end", a0, a1, a2);
    }
    {   // the decay is the one that is set
        double worst = 0; for (float T : { 0.6f, 2.0f, 5.0f }) { Rig g (sr, fxBody); g.set ("body_mix", 1); g.set ("body_decay", T); g.set ("body_diffuse", 0); g.set ("body_auto_morph", 0); BodyTables t; t.a = modalTable ({ { 300.0, 1.0 } }); g.chain.setBody (t); std::mt19937 rnd (5); std::normal_distribution<float> q; Vec l ((size_t) (sr * (1 + 1.4 * T))), r = l; for (size_t i = 0; i < 48000; ++i) l[i] = r[i] = 0.05f * q (rnd); g.run (l, r); worst = std::max (worst, std::abs (reverbTime (l, 48000 + 200, sr) / T - 1)); }
        report (worst < 0.05, "Klangkoerper: decay of a partial at 300 Hz is met to %.1f %%", 100 * worst);
    }
    {   // chord reverb: level against dry, with the played notes themselves (they sit exactly on the partials)
        double worst = -99, least = 99, one = 0, four = 0; std::string what;
        for (int kind = 0; kind < 4; ++kind) for (float T : { 0.8f, 2.2f, 6.0f }) for (float sy : { 0.0f, 0.6f, 1.0f })
        {
            const std::vector<std::vector<int>> chords = kind == 0 ? std::vector<std::vector<int>> { { 57 }, { 60 }, { 64 }, { 69 } } : kind == 1 ? std::vector<std::vector<int>> { { 57, 60, 64, 67 }, { 53, 57, 60, 64 }, { 55, 59, 62, 65 }, { 57, 60, 64, 67 } } : kind == 2 ? std::vector<std::vector<int>> { { 36, 43, 48 }, { 41, 48, 53 }, { 31, 43, 47 }, { 36, 43, 48 } } : std::vector<std::vector<int>> { { 72, 76, 79 }, { 77, 81, 84 }, { 79, 83, 86 }, { 84, 88, 91 } };
            Rig g (sr, fxChord); g.set ("chord_mix", 1); g.set ("chord_decay", T); g.set ("chord_symp", sy); Vec l ((size_t) (sr * 8)), r = l; std::vector<Played> n; for (int k = 0; k < 4; ++k) { g.keys.push_back ({ (int) (k * 1.5 * sr), chords[(size_t) k] }); g.keys.push_back ({ (int) ((k * 1.5 + 1.4) * sr), {} }); for (int m : chords[(size_t) k]) n.push_back ({ k * 1.5, 1.4, 440 * std::exp2 ((m - 69) / 12.0) }); }
            playNotes (l, r, n, 12, sr); Vec dl = l, dr = r; const double dry = lufs (l, r, 0, 6 * sr); g.run (l, r); lateDry (l, r, dl, dr); const double d = lufs (l, r, 0, 6 * sr) - dry; if (d > worst) { worst = d; what = std::to_string (kind) + " / " + std::to_string (T) + " / " + std::to_string (sy); } least = std::min (least, d); if (T == 2.2f && sy == 1.0f) { if (kind == 0) one = d; if (kind == 1) four = d; }
        }
        report (worst <= 3.0, "Akkordhall: wet against dry %+.1f to %+.1f LU over single notes, four-note, deep and high chords (goal at most +3; loudest: sound %s)", least, worst, what.c_str());
        std::printf ("  [info] Akkordhall, played notes: one note %+.1f LU, four notes %+.1f LU against the dry sound\n", one, four);
    }
    {   // one note against four with the same noise; every key from C0 to C8 rings above 150 Hz
        double v[2] {}; for (int k : { 0, 1 }) { double e = 0; for (unsigned seed : { 5u, 6u, 7u, 8u }) { Rig g (sr, fxChord); g.set ("chord_mix", 1); g.set ("chord_symp", 1); g.keys = { { 0, k ? std::vector<int> { 48, 55, 60, 64 } : std::vector<int> { 48 } } }; std::mt19937 rnd (seed); std::normal_distribution<float> q; Vec l ((size_t) (sr * 23)), r = l; for (size_t i = 0; i < l.size(); ++i) { l[i] = 0.05f * q (rnd); r[i] = 0.05f * q (rnd); } Vec dl = l, dr = r; g.run (l, r); lateDry (l, r, dl, dr); e += std::pow (rms (l, 3 * sr, 23 * sr), 2) + std::pow (rms (r, 3 * sr, 23 * sr), 2); } v[k] = db (std::sqrt (e)); }
        report (std::abs (v[1] - v[0]) <= 1.0, "Akkordhall: four notes against one %+.2f dB (goal +-1)", v[1] - v[0]);
        float low = 1e9f; ChordReverb c; c.prepare (sr); Vec l (64), r (64); ChordParams p; p.mix = 1; for (int k = 12; k <= 108; ++k) { ChordEvent e; e.n = 1; e.note[0] = (int8_t) k; c.keys (e); c.process (l.data(), r.data(), 64, p); low = std::min (low, c.lowestHz()); } report (low >= 150.0f, "Akkordhall: lowest partial over all keys C0 to C8 %.1f Hz (goal 150)", (double) low);
    }
    {   // the reverb sings the chord: noise in, partials of the chord out; and with "hold" it keeps doing so after the keys are up
        for (float hold : { 0.0f, 1.0f })
        {
            Rig g (sr, fxChord); g.set ("chord_mix", 1); g.set ("chord_symp", 1); g.set ("chord_stiff", 0); g.set ("chord_decay", 1); g.set ("chord_hold", hold); g.keys = { { 0, { 57, 61, 64 } }, { 96000, {} } }; std::mt19937 rnd (5); std::normal_distribution<float> q; Vec l ((size_t) (sr * 6)), r = l; for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = 0.05f * q (rnd); Vec dl = l, dr = r; g.run (l, r); lateDry (l, r, dl, dr);
            auto m = spectrum (l, 48000, 32768, true); double in = 0, all = 0; for (size_t k = 100; k < 3000; ++k) { all += m[k]; const double hz = (double) k * sr / 32768; for (int n : { 57, 61, 64 }) for (int h = 1; h <= 6; ++h) if (std::abs (hz - h * 440 * std::exp2 ((n - 69) / 12.0)) < 7) { in += m[k]; n = 99; break; } }
            const double late = db (rms (l, 4.5 * sr, 6 * sr) / rms (l, sr, 2 * sr)); if (hold < 0.5f) report (in / all > 0.9 && late < -60, "Akkordhall: %.0f %% of the reverb lies on the partials of the chord; after the keys are up it dies away (%.0f dB)", 100 * in / all, late); else report (late > -2, "Akkordhall, hold: the chord goes on singing after the keys are up (%+.1f dB)", late);
        }
    }
}
static void modeMoves()
{
    std::puts ("Klangkoerper and Akkordhall: knobs, chord changes, blocks, bass, load");
    auto body = [] (Rig& g) { g.set ("body_mix", 0.8f); g.set ("body_decay", 2); BodyTables t; t.b = bell(); g.chain.setBody (t); }; auto chord = [] (Rig& g) { g.set ("chord_mix", 0.8f); g.keys = { { 0, { 57, 61, 64 } } }; };
    rides ("Klangkoerper", fxBody, {}, { { "body_mix", 1, 0 }, { "body_decay", 0.15f, 6, 1.5 }, { "body_morph", 0, 1, 1.0 }, { "body_auto_morph", -1, 1, 1.0 }, { "body_tune", -24, 24, 1.0, 30 }, { "body_tune", 0, 7, 1.0, 10.5 }, { "body_diffuse", 0, 1 }, { "fx_bass_hz", 60, 250 } }, body);
    rides ("Akkordhall", fxChord, {}, { { "chord_mix", 1, 0 }, { "chord_decay", 0.3f, 8, 2.0 }, { "chord_symp", 0, 1 }, { "chord_stiff", 0, 1, 1.0 }, { "chord_hold", 0, 1 }, { "fx_bass_hz", 60, 250 } }, chord);
    {   // chords change every 0.4 s under a steady sound; and as fast as an arpeggio
        for (int step : { 19200, 3000 })
        {
            Rig g (48000.0, fxChord); g.set ("chord_mix", 1); g.set ("chord_symp", 1); g.set ("chord_decay", 4); std::mt19937 rnd (7); g.keys = { { 0, { 57, 61, 64 } } }; for (int at = 96000; at < 48000 * 8; at += step) { std::vector<int> n; if (step == 3000) n.push_back (45 + (int) (rnd() % 36)); else for (int k = 0; k < 3 + (int) (rnd() % 4); ++k) n.push_back (45 + (int) (rnd() % 36)); g.keys.push_back ({ at, n }); }
            Vec l (48000 * 8), r (48000 * 8); for (size_t i = 0; i < l.size(); ++i) { const double s = (double) i / 48000; l[i] = r[i] = (float) (0.12 * std::min (1.0, s / 0.4) * (std::sin (2 * kPi * 220 * s) + std::sin (2 * kPi * 277.18 * s + 1) + std::sin (2 * kPi * 329.63 * s + 2))); }
            g.run (l, r); const double all = sharpest (l, r, 90000, (int) l.size()), k = db (all / sharpest (l, r, 48000, 96000)); double loud = 0; for (float x : l) loud = std::max (loud, (double) std::abs (x)); const double st = db (0.5 * all / loud); report (k < 6 || st < -60, "Akkordhall: a new chord every %.0f ms: sharpest bend %+.1f dB over the steady sound, like a step of %.0f dB (goal of the plan's source: below -55)", step / 48.0, k, st);
        }
    }
    {   // another sound is loaded while it rings
        Rig g (48000.0, fxBody); body (g); g.set ("body_mix", 1); Vec l (48000 * 4), r = l; for (size_t i = 0; i < l.size(); ++i) { const double s = (double) i / 48000; l[i] = r[i] = (float) (0.12 * std::min (1.0, s / 0.4) * (std::sin (2 * kPi * 220 * s) + std::sin (2 * kPi * 329.63 * s))); }
        g.run (l, r, 0, 96000); BodyTables t; t.a = bell(); t.b = woodenBody(); g.chain.setBody (t); g.run (l, r, 96000, (int) l.size()); const double all = sharpest (l, r, 48000, (int) l.size()), k = db (all / std::max (sharpest (l, r, 48000, 96000), sharpest (l, r, 48000 * 3, 48000 * 4))); double loud = 0; for (float x : l) loud = std::max (loud, (double) std::abs (x)); report (k < 6 || db (0.5 * all / loud) < -60, "Klangkoerper: another sound loaded while it rings: sharpest bend %+.1f dB over the steady sound, like a step of %.0f dB", k, db (0.5 * all / loud));
    }
    blocks ("Klangkoerper", fxBody, {}, [&] (Rig& g, int s) { if (s == 0) body (g); if (s == 1) { g.set ("body_tune", 5); g.set ("body_decay", 0.5f); } if (s == 2) { g.set ("body_morph", 1); g.set ("body_diffuse", 1); } if (s == 3) g.set ("body_mix", 0); });
    blocks ("Akkordhall", fxChord, {}, [&] (Rig& g, int s) { if (s == 0) { chord (g); g.keys = { { 0, { 57 } }, { 5000, { 57, 61 } }, { 5000, { 57, 61, 64 } }, { 13001, {} }, { 20000, { 50, 53 } }, { 30011, { 71 } }, { 40000, {} } }; } if (s == 1) g.set ("chord_stiff", 1); if (s == 2) { g.set ("chord_hold", 1); g.set ("chord_symp", 0.2f); } if (s == 3) g.set ("chord_decay", 0.5f); });
    bassStays ("Klangkoerper", fxBody, {}, body); bassStays ("Akkordhall", fxChord, {}, [&] (Rig& g) { chord (g); g.keys = { { 0, { 28, 30, 45 } } }; });
    double mean; double top = blockLoad (fxBody, {}, body, mean); std::printf ("  [info] load Klangkoerper: mean %.2f %% of a core, heaviest block of 64 samples %.2f %%\n", mean, top); top = blockLoad (fxChord, {}, [&] (Rig& g) { chord (g); g.keys = { { 0, { 45, 48, 52, 57, 60, 64 } } }; g.chain.reset(); }, mean); std::printf ("  [info] load Akkordhall  : mean %.2f %% of a core, heaviest block of 64 samples %.2f %%\n", mean, top);
}

// ------------------------------------------------ stage 5: pressure, tone, dirt
using Set = std::vector<std::pair<const char*, float>>;
static Vec sine (double hz, double amp, double sec, double sr) { Vec x ((size_t) (sec * sr)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (amp * std::sin (2 * kPi * hz * (double) i / sr)); return x; }
static double amplitude (const Vec& x, size_t from, size_t n, double hz, double sr) { std::complex<double> c; double w = 0; for (size_t i = 0; i < n; ++i) { const double g = 0.5 - 0.5 * std::cos (2 * kPi * (double) i / (double) n); c += g * (double) x[from + i] * std::polar (1.0, -2 * kPi * hz * (double) i / sr); w += g; } return 2.0 * std::abs (c) / w; }
// steady sine through one module: gain in dB, left
static double sineGain (int module, const Set& set, double hz, double amp, double sr = 48000.0) { Rig g (sr, module); for (auto& [id, x] : set) g.set (id, x); Vec l = sine (hz, amp, 2.0, sr), r = l; g.run (l, r); return db (amplitude (l, (size_t) sr, (size_t) (0.9 * sr), hz, sr) / amp); }
static double flatness (int module, const Set& set, std::function<void (Rig&)> more = {}) // impulse response against flat, 20 Hz to 20 kHz, worst deviation in dB
{
    Rig g (48000.0, module); for (auto& [id, x] : set) g.set (id, x); if (more) more (g); Vec l (1 << 17), r (1 << 17); l[0] = r[0] = 1.0e-4f; g.run (l, r); auto m = spectrum (l, 0, 1 << 17, false); double w = 0; for (size_t k = 55; k < 54613; ++k) w = std::max (w, std::abs (10 * std::log10 (m[k] / 1.0e-8))); return w;
}
static void pressure()
{
    std::puts ("compressor, 3-band press, transients, EQ");
    {   // compressor: curve, release, balance
        double worst = 0; for (double hz : { 200.0, 1000.0, 5000.0 }) for (double ratio : { 2.0, 4.0, 20.0 }) for (double in = -40; in <= 0; in += 4)
        {
            const double d = in + 16.0, want = 2 * d < -6 ? 0 : 2 * d > 6 ? (1 / ratio - 1) * d : (1 / ratio - 1) * (d + 3) * (d + 3) / 12; Set s { { "comp_mix", 1 }, { "comp_ratio", (float) ratio }, { "comp_sc_hp", 20 } }; worst = std::max (worst, std::abs (sineGain (fxComp, s, hz, std::pow (10.0, in / 20)) - want));
        }
        report (worst <= 0.1, "compressor: curve met within %.3f dB (goal 0.1; 200 Hz to 5 kHz, ratio 2 to 20, -40 to 0 dBFS)", worst);
        double off = 0; for (double rel : { 20.0, 120.0, 1000.0 })
        {
            Rig g (48000.0, fxComp); g.set ("comp_mix", 1); g.set ("comp_rel", (float) rel); g.set ("comp_sc_hp", 20); const int turn = 48000; Vec l ((size_t) (turn + 48000 * 4)), r; for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (((int) i < turn ? 0.8 : 0.01) * std::sin (2 * kPi * 3000 * (double) i / 48000)); r = l; const Vec d = l; g.run (l, r);
            auto gain = [&] (int at) { double a = 0, b = 0; for (int i = at - 16; i < at + 16; ++i) { a += std::pow (l[(size_t) (i + 38)], 2); b += std::pow (d[(size_t) i], 2); } return 10 * std::log10 (a / b); };
            const double first = gain (turn - 200); int t = turn + 20; while (gain (t) < first * (1 - 0.632)) ++t; off = std::max (off, std::abs ((t - turn) / 48.0 / rel - 1));
        }
        report (off <= 0.05, "compressor: release of 20, 120 and 1000 ms met within %.1f %% (goal 5)", 100 * off);
        Rig g (48000.0, fxComp); g.set ("comp_mix", 1); std::mt19937 rnd (2); std::normal_distribution<float> n; Vec l (96000), r; for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (0.25 * n (rnd) * (1 + std::sin (i * 1e-3))); r = l; g.run (l, r); report (l == r, "compressor: left and right stay the same");
        const double low = sineGain (fxComp, { { "comp_mix", 1 }, { "comp_rel", 60 }, { "comp_sc_hp", 20 } }, 80, 0.9), clean = [] { Rig h (48000.0, fxComp); h.set ("comp_mix", 1); h.set ("comp_sc_hp", 20); Vec a = sine (110, 0.9, 2, 48000), b = a; h.run (a, b); return db (amplitude (a, 48000, 43636, 330, 48000) / amplitude (a, 48000, 43636, 110, 48000)); }(); (void) low;
        report (clean < -50, "compressor: a steady 110 Hz tone stays clean (third partial %.0f dB)", clean);
    }
    {   // press: silence, neutral, level, against the version that was heard
        const Set heard { { "mbc_depth", 0.75f }, { "mbc_up", 1 }, { "mbc_dn", 1 } }, start { { "mbc_depth", 0.75f } }; double quiet = 0, loud = 0;
        for (double in : { -70.0, -80.0, -100.0 }) for (double hz : { 60.0, 800.0, 8000.0 }) { Rig g (48000.0, fxPress); for (auto& [id, x] : heard) g.set (id, x); Vec l = sine (hz, std::pow (10.0, in / 20), 2, 48000), r = l; g.run (l, r); const double a = db (rms (l, 48000, 96000) / std::pow (10.0, in / 20) * std::sqrt (2.0)); quiet = std::max (quiet, std::abs (a)); }
        report (quiet <= 0.01, "press: -70, -80 and -100 dBFS at 60, 800 and 8000 Hz: %.4f dB (goal exactly 0)", quiet);
        const double flat = flatness (fxPress, { { "mbc_depth", 1 }, { "mbc_up", 0 }, { "mbc_dn", 0 } }); report (flat <= 0.01, "press: neutral sum flat within %.4f dB (goal 0.01)", flat);
        std::string t; for (double hz : { 60.0, 800.0, 8000.0 }) { const double a = sineGain (fxPress, start, hz, 0.1); loud = std::max (loud, std::abs (a)); char b[30]; std::snprintf (b, sizeof b, " %+.2f", a); t += b; } report (loud <= 1.0, "press: switched on at -20 dBFS the level changes by%s dB (60, 800, 8000 Hz; goal 1)", t.c_str());
        // the heard version, written down once more after Tools/effekt_prototyp/proc.cpp
        std::mt19937 rnd (2); std::normal_distribution<float> n; Vec l (96000), r (96000); for (size_t i = 0; i < l.size(); ++i) { const float e = 0.3f * std::exp (-(float) (i % 24000) / 5000); l[i] = e * n (rnd); r[i] = e * n (rnd); } Vec o = l, q = r, x = l, y = r; Rig g (48000.0, fxPress); for (auto& [id, v] : heard) g.set (id, v); g.run (x, y);
        Lr4 A[2], C[2], X[2]; for (int c = 0; c < 2; ++c) { A[c].setFreq (150, 48000); C[c].setFreq (2500, 48000); X[c].setFreq (2500, 48000); } double gg[3] {}, diff = 0, all = 0; const double hi[3] { -18, -18, -20 }, lo[3] { -34, -36, -38 }, at[3] { .02, .012, .006 }, re[3] { .16, .11, .08 };
        for (size_t i = 0; i < l.size(); ++i) { double z[3][2]; for (int c = 0; c < 2; ++c) { float a, b, d, e, f, h; A[c].process (c ? q[i] : o[i], a, b); C[c].process (b, d, e); X[c].process (a, f, h); z[0][c] = f + h; z[1][c] = d; z[2][c] = e; } double s = 0; for (int k = 0; k < 3; ++k) { const double v = k == 0 ? std::abs (.5 * (z[0][0] + z[0][1])) : std::max (std::abs (z[k][0]), std::abs (z[k][1])), d = 20 * std::log10 (std::max (v, 1e-6)), u = std::min (1., std::max (0., (d + 60) / 12)); const double gc = .75 * (d > hi[k] ? -.75 * (d - hi[k]) : d < lo[k] ? u * u * (3 - 2 * u) * std::min (18., .75 * (lo[k] - d)) : 0); gg[k] += (gc - gg[k]) * (1 - std::exp (-1 / ((gc < gg[k] ? at[k] : re[k]) * 48000))); s += z[k][0] * std::pow (10, gg[k] / 20); } if (i + 38 < x.size()) { diff += std::pow (x[i + 38] - s, 2); all += s * s; } }
        report (10 * std::log10 (diff / all) < -80, "press: with up and down at full it is the version that was heard (difference %.0f dB)", 10 * std::log10 (diff / all));
    }
    {   // transients: no matter how loud, neutral, steady sounds stay
        auto shaped = [] (double amp, float att, float sus, Vec& gain) { Rig g (48000.0, fxTransient); g.set ("trans_on", 1); g.set ("trans_att", att); g.set ("trans_sus", sus); Vec l (48000), r; for (size_t i = 0; i < l.size(); ++i) { const double t = ((double) i - 9600) / 48000; l[i] = t < 0 ? 0.0f : (float) (amp * std::exp (-t / 0.12) * std::sin (2 * kPi * 330 * t + 0.3)); } r = l; const Vec d = l; g.run (l, r); gain.clear(); for (size_t i = 9700; i + 138 < 38000; i += 96) { double a = 0, b = 0; for (size_t k = 0; k < 145; ++k) { a += std::pow (l[i + k + 38 < l.size() ? i + k + 38 : i], 2); b += std::pow (d[i + k], 2); } gain.push_back ((float) (10 * std::log10 (a / b))); } };
        double worst = 0, top = 0, keep = 0; for (float w : { 100.0f, -100.0f }) { Vec a, b; shaped (0.5, w, w, a); shaped (0.063, w, w, b); for (size_t i = 0; i < a.size(); ++i) { worst = std::max (worst, (double) std::abs (a[i] - b[i])); top = std::max (top, (double) std::abs (a[i])); } } { Vec a; shaped (0.5, 0, 0, a); for (float x : a) keep = std::max (keep, (double) std::abs (x)); }
        report (worst <= 0.5 && top > 6, "transients: 18 dB softer gives the same shape within %.2f dB (goal 0.5; the shape itself reaches %.1f dB)", worst, top); report (keep == 0.0, "transients: both knobs at 0 change nothing (%.4f dB)", keep);
        double steady = 0; for (double hz : { 60.0, 200.0, 2000.0 }) steady = std::max (steady, std::abs (sineGain (fxTransient, { { "trans_on", 1 }, { "trans_att", 100 }, { "trans_sus", 100 } }, hz, 0.3))); report (steady < 0.1, "transients: a held tone keeps its level (%.3f dB at 60, 200 and 2000 Hz)", steady);
    }
    {   // EQ: the four bands on their frequency
        double worst = 0; for (double sr : { 44100.0, 48000.0, 96000.0 }) for (double d : { -15.0, 6.0, 15.0 }) { worst = std::max ({ worst, std::abs (sineGain (fxEq, { { "eq_on", 1 }, { "eq_b2_db", (float) d }, { "eq_b2_q", 3 } }, 500, 0.05, sr) - d), std::abs (sineGain (fxEq, { { "eq_on", 1 }, { "eq_b3_db", (float) d } }, 2500, 0.05, sr) - d), std::abs (sineGain (fxEq, { { "eq_on", 1 }, { "eq_b1_db", (float) d } }, 100, 0.05, sr) - d / 2), std::abs (sineGain (fxEq, { { "eq_on", 1 }, { "eq_b4_db", (float) d } }, 8000, 0.05, sr) - d / 2) }); }
        report (worst <= 0.01, "EQ: gain at the frequency of each band within %.4f dB (goal 0.01; shelves: half their gain there)", worst); const double flat = flatness (fxEq, { { "eq_on", 1 } }); report (flat < 0.001, "EQ: all bands at 0 dB: flat within %.5f dB", flat);
    }
    const Set comp { { "comp_mix", 1 }, { "comp_thresh", -24 } }, press { { "mbc_depth", 0.75f } }, tr { { "trans_on", 1 }, { "trans_att", 80 }, { "trans_sus", 60 } }, eq { { "eq_on", 1 }, { "eq_b1_db", 6 }, { "eq_b2_db", -8 }, { "eq_b3_db", 5 }, { "eq_b4_db", -6 } };
    rides ("compressor", fxComp, comp, { { "comp_mix", 0, 1 }, { "comp_thresh", 0, -48 }, { "comp_ratio", 1, 20 }, { "comp_att", 0.5f, 100 }, { "comp_rel", 20, 1000 }, { "comp_sc_hp", 20, 300 }, { "comp_makeup", -6, 18 } });
    rides ("press", fxPress, press, { { "mbc_depth", 0, 1 }, { "mbc_time", 0.25f, 4 }, { "mbc_up", 0, 1 }, { "mbc_dn", 0, 1 }, { "mbc_lo_gain", -12, 12 }, { "mbc_mid_gain", -12, 12 }, { "mbc_hi_gain", -12, 12 } });
    rides ("transients", fxTransient, tr, { { "trans_on", 0, 1 }, { "trans_att", -100, 100 }, { "trans_sus", -100, 100 }, { "trans_speed", 0.5f, 2 } });
    rides ("EQ", fxEq, eq, { { "eq_on", 0, 1 }, { "eq_b1_hz", 30, 400 }, { "eq_b1_db", -15, 15 }, { "eq_b2_hz", 150, 2000 }, { "eq_b2_db", -15, 15 }, { "eq_b2_q", 0.4f, 8 }, { "eq_b3_hz", 800, 8000 }, { "eq_b3_db", -15, 15 }, { "eq_b3_q", 0.4f, 8 }, { "eq_b4_hz", 2000, 16000 }, { "eq_b4_db", -15, 15 } });
    struct M { const char* name; int id; const Set& set; const char* knob; float a, b; }; const M all[] { { "compressor", fxComp, comp, "comp_thresh", -10, -40 }, { "press", fxPress, press, "mbc_time", 0.5f, 2 }, { "transients", fxTransient, tr, "trans_att", -50, 90 }, { "EQ", fxEq, eq, "eq_b2_hz", 200, 1500 } };
    for (auto& m : all) { blocks (m.name, m.id, m.set, [&] (Rig& g, int s) { g.set (m.knob, s & 1 ? m.a : m.b); }); double mean; const double top = blockLoad (m.id, m.set, {}, mean); std::printf ("  [info] load %-11s: mean %.2f %% of a core, heaviest block of 64 samples %.2f %%\n", m.name, mean, top); }
}

// Share of everything that is no multiple of the tone, against the multiples. The tone lies on a bin of the transform
static double aliasing (Rig& g, double hz, double amp, double sr, double* dc = nullptr, const std::vector<double>& alsoWanted = {})
{
    const int n = 1 << 16; const double bin = sr / n, f = std::round (hz / bin) * bin; Vec l = sine (f, amp, 2.6, sr), r = l; g.run (l, r); auto m = spectrum (l, l.size() - (size_t) n - 8, n, true); std::vector<char> good (m.size(), 0);
    auto mark = [&] (double x) { const int k = (int) std::lround (x / bin); for (int j = k - 4; j <= k + 4; ++j) if (j >= 0 && j < (int) good.size()) good[(size_t) j] = 1; }; mark (0); for (double x = f; x < sr / 2; x += f) mark (x); for (double w : alsoWanted) for (double x = 0; x < sr / 2; x += f) { if (w + x < sr / 2) mark (w + x); if (std::abs (w - x) < sr / 2) mark (std::abs (w - x)); }
    double in = 0, out = 0; for (size_t k = 5; k < m.size(); ++k) if ((double) k * bin < 20000) (good[k] ? in : out) += m[k]; if (dc != nullptr) { double s = 0; for (size_t i = l.size() - (size_t) sr; i < l.size(); ++i) s += l[i]; *dc = db (std::abs (s / sr)); } return 10 * std::log10 (in / out);
}
static void dirt()
{
    std::puts ("distortion characters, 3-band distortion, bit crusher"); const char* const names[] { "", "tube", "tape", "diode" };
    for (int k = 1; k < 4; ++k)
    {
        double least = 999, dc = -300, d; std::string t; for (double sr : { 44100.0, 48000.0, 96000.0 }) { Rig g (sr, fxDrive); g.set ("drive_ext", (float) k); g.c.drive = 5.0f / 9.0f; const double a = aliasing (g, 1512, 0.9, sr, &d); least = std::min (least, a); dc = std::max (dc, d); char b[20]; std::snprintf (b, sizeof b, " %.1f", a); t += b; }
        report (least >= 50, "%s: 1.5 kHz at 6x drive: wanted partials over aliasing%s dB (44.1 / 48 / 96 kHz, goal 50)", names[k], t.c_str()); report (dc < -70, "%s: direct current %.0f dBFS (goal below -70)", names[k], dc);
    }
    {
        Rig g (48000.0, fxDrive); g.c.drive = 0.5f; Vec l = sine (220, 0.3, 1, 48000), r = l, a = l, b = l; g.run (l, r); Rig h (48000.0, fxDrive); h.c.drive = 0.5f; h.set ("drive_ext", 9); h.run (a, b); report (l == a && r == b, "a reserved entry of the character list sounds like Classic");
    }
    const Set multi { { "mbd_on", 1 }, { "mbd_mix", 1 }, { "mbd_lo_drv", 0.3f }, { "mbd_mid_drv", 0.6f }, { "mbd_hi_drv", 0.5f } }, crush { { "crush_mix", 1 }, { "crush_bits", 5 }, { "crush_rate", 9000 } };
    {
        const double flat = flatness (fxMultiDrive, { { "mbd_on", 1 }, { "mbd_mix", 1 }, { "mbd_lo_drv", 0 }, { "mbd_mid_drv", 0 }, { "mbd_hi_drv", 0 } }); report (flat <= 0.01, "3-band distortion: all drives at 0: flat within %.4f dB (goal 0.01)", flat);
        double least = 999, dc = -300, d; std::string t; for (double sr : { 44100.0, 48000.0, 96000.0 }) for (double hz : { 1512.0, 5000.0 }) { Rig g (sr, fxMultiDrive); g.set ("mbd_on", 1); g.set ("mbd_mix", 1); g.set ("mbd_mid_drv", 5.0f / 9.0f); g.set ("mbd_hi_drv", 5.0f / 9.0f); const double a = aliasing (g, hz, 0.9, sr, &d); if (hz < 2000) least = std::min (least, a); dc = std::max (dc, d); char b[20]; std::snprintf (b, sizeof b, " %.1f", a); t += b; }
        report (least >= 50, "3-band distortion, 6x drive: wanted partials over aliasing at 1.5 kHz and 5 kHz%s dB (44.1, 48, 96 kHz; goal 50 at 1.5 kHz)", t.c_str()); report (dc < -70, "3-band distortion: direct current %.0f dBFS (goal below -70)", dc);
        std::string v; for (double in : { -30.0, -18.0, -9.0 }) { Rig g (48000.0, fxMultiDrive); for (auto& [id, x] : multi) g.set (id, x); std::mt19937 rnd (3); std::normal_distribution<float> n; Vec l (96000), r (96000); const float a = (float) std::pow (10.0, in / 20); for (size_t i = 0; i < l.size(); ++i) { l[i] = a * n (rnd); r[i] = a * n (rnd); } const double before = lufs (l, r, 48000, 96000); g.run (l, r); char b[20]; std::snprintf (b, sizeof b, " %+.1f", lufs (l, r, 48000, 96000) - before); v += b; } std::printf ("  [info] 3-band distortion, level against dry with noise of -30, -18, -9 dBFS:%s LU\n", v.c_str());
        const double low = sineGain (fxMultiDrive, { { "mbd_on", 1 }, { "mbd_mix", 1 }, { "mbd_mid_drv", 1 }, { "mbd_hi_drv", 1 } }, 45, 0.3); report (std::abs (low) < 0.5, "3-band distortion: low drive 0 leaves 45 Hz alone (%+.2f dB)", low);
    }
    {
        Rig a (48000.0, fxCrush); a.set ("crush_mix", 1); a.set ("crush_bits", 4); a.set ("crush_dither", 0); const double bits = aliasing (a, 1512, 0.9, 48000); report (bits >= 35, "bit crusher: 4 bits: wanted partials over aliasing %.1f dB (goal 35)", bits);
        std::vector<double> images; for (int k = 1; k < 8; ++k) images.push_back (6500.0 * k); Rig b (48000.0, fxCrush); b.set ("crush_mix", 1); b.set ("crush_rate", 6500); const double rate = aliasing (b, 1512, 0.9, 48000, nullptr, images); report (rate >= 28, "bit crusher: 6.5 kHz: wanted images over the rest %.1f dB (goal 28)", rate);
        double still = 0; for (float d : { 0.3f, 1.0f }) { Rig g (48000.0, fxCrush); g.set ("crush_mix", 1); g.set ("crush_bits", 3); g.set ("crush_dither", d); Vec l (96000), r (96000); for (size_t i = 0; i < 4800; ++i) l[i] = r[i] = 0.3f; g.run (l, r); for (size_t i = 72000; i < l.size(); ++i) still = std::max (still, (double) std::abs (l[i])); } report (still < 1e-4, "bit crusher: silent in pauses (%.0f dBFS)", db (still));
        const double low = sineGain (fxCrush, crush, 45, 0.3); report (std::abs (low) < 0.5, "bit crusher: clean bass: 45 Hz %+.2f dB", low); const double open2 = sineGain (fxCrush, { { "crush_mix", 1 } }, 18000, 0.3); report (std::abs (open2) < 0.2, "bit crusher wide open (16 bits, 48 kHz): 18 kHz %+.2f dB", open2);
    }
    for (int k = 1; k < 4; ++k) rides (names[k], fxDrive, { { "drive_ext", (float) k } }, { { "drive", 0, 1 }, { "drive_ext", (float) k, 0 }, { "drive_ext", (float) k, (float) (k % 3 + 1) } }, [] (Rig& g) { g.c.drive = 0.5f; });
    rides ("3-band distortion", fxMultiDrive, multi, { { "mbd_on", 0, 1 }, { "mbd_mix", 0, 1 }, { "mbd_lo_drv", 0, 1 }, { "mbd_mid_drv", 0, 1 }, { "mbd_hi_drv", 0, 1 }, { "mbd_f2", 800, 6000 } });
    rides ("bit crusher", fxCrush, crush, { { "crush_mix", 0, 1 }, { "crush_bits", 2, 16 }, { "crush_rate", 500, 48000, 0.6, 3 /* on the way it passes rates that are sharper than both ends */ }, { "crush_dither", 0, 1 }, { "crush_bass_clean", 0, 1 }, { "fx_bass_hz", 60, 250 } });
    
    blocks ("distortion characters", fxDrive, {}, [] (Rig& g, int s) { g.c.drive = 0.4f + 0.1f * (float) s; g.set ("drive_ext", (float) s); }); blocks ("3-band distortion", fxMultiDrive, multi, [] (Rig& g, int s) { g.set ("mbd_mid_drv", 0.2f * (float) s); g.set ("mbd_f2", s & 1 ? 1200 : 4000); }); blocks ("bit crusher", fxCrush, crush, [] (Rig& g, int s) { g.set ("crush_bits", 3.0f + (float) s); g.set ("crush_rate", s & 1 ? 5000 : 20000); });
    double mean, top = blockLoad (fxDrive, { { "drive_ext", 1 } }, [] (Rig& g) { g.c.drive = 0.5f; }, mean); std::printf ("  [info] load distortion tube : mean %.2f %% of a core, heaviest block of 64 samples %.2f %%\n", mean, top); top = blockLoad (fxMultiDrive, multi, {}, mean); std::printf ("  [info] load 3-band distortion: mean %.2f %%, heaviest %.2f %%\n", mean, top); top = blockLoad (fxCrush, crush, {}, mean); std::printf ("  [info] load bit crusher: mean %.2f %%, heaviest %.2f %%\n", mean, top);
}

// ------------------------------------------------ stage 6: movement
static const Set kPhaser { { "phaser_mix", 1 } }, kFlanger { { "flang_mix", 1 } }, kRotor { { "rotor_mix", 1 } }, kShift { { "fshift_mix", 1 }, { "fshift_hz", 60 } }, kTrem { { "trem_depth", 0.8f } };
static void chordSound (Vec& l, Vec& r, double sr, double amp = 0.1) { for (size_t i = 0; i < l.size(); ++i) { const double s = (double) i / sr; double a = 0, b = 0; for (double f : { 220.0, 277.18, 329.63 }) for (int h = 1; h < 12; ++h) { a += std::sin (2 * kPi * f * h * s + h * h) / h; b += std::sin (2 * kPi * f * h * s + h * h + 0.4 * h) / h; } l[i] = (float) (amp * a); r[i] = (float) (amp * b); } }
static double levelChange (int module, const Set& set, std::function<void (Rig&)> more = {}, double* mono = nullptr)      // a rich held chord, 6 s, loudness over the last 5 s against dry; mono: loss of the sum of both channels
{
    Rig g (48000.0, module); for (auto& [id, x] : set) g.set (id, x); if (more) more (g); Vec l (48000 * 9), r = l; chordSound (l, r, 48000); const Vec dl = l, dr = r; g.run (l, r); const double a = 48000 * 1, b = 48000 * 9; const double all = 10 * std::log10 ((std::pow (rms (l, a, b), 2) + std::pow (rms (r, a, b), 2)) / (std::pow (rms (dl, a, b), 2) + std::pow (rms (dr, a, b), 2)));
    if (mono != nullptr) { Vec m = l, d = dl; for (size_t i = 0; i < m.size(); ++i) { m[i] = 0.5f * (l[i] + r[i]); d[i] = 0.5f * (dl[i] + dr[i]); } *mono = db (rms (m, a, b) / rms (d, a, b)) - all; } return all;
}
// pitch of the partial near hz over time, in cent: turn of the phase between neighbouring windows of 2 ms
static void pitchRange (const Vec& x, double hz, double sr, double from, double to, double& lo, double& hi)
{
    lo = 1e9; hi = -1e9; const int win = (int) (0.002 * sr), hop = (int) (std::min (0.002, 3.0 / hz) * sr); auto phase = [&] (int at) { std::complex<double> c; for (int i = 0; i < win; ++i) c += (0.5 - 0.5 * std::cos (2 * kPi * i / win)) * (double) x[(size_t) (at + i)] * std::polar (1.0, -2 * kPi * hz * (at + i) / sr); return std::arg (c); };
    double last = phase ((int) (from * sr)); for (int at = (int) (from * sr) + hop; at + win < (int) (to * sr); at += hop) { const double p = phase (at); double d = p - last; last = p; d -= 2 * kPi * std::round (d / (2 * kPi)); const double cent = 1200 * std::log2 (1 + d / (2 * kPi * hop / sr) / hz); lo = std::min (lo, cent); hi = std::max (hi, cent); }
}
static void motion()
{
    std::puts ("phaser, flanger, chorus 2, rotor, frequency shifter, tremolo");
    {   // phaser: depth of the notches while it stands still
        double least = 999; for (double sr : { 44100.0, 48000.0, 96000.0 }) for (float st : { 0.0f, 1.0f }) for (float fb : { 0.0f, 0.7f }) { Rig g (sr, fxPhaser); for (auto& [id, x] : kPhaser) g.set (id, x); g.set ("phaser_depth", 0); g.set ("phaser_fb", fb); g.set ("phaser_stages", st); g.set ("fx_bass_hz", 60); Vec l (1 << 17), r (1 << 17); l[0] = r[0] = 0.01f; g.run (l, r); auto m = spectrum (l, 0, 1 << 17, false); double lo = 1e9, hi = 0; for (size_t k = (size_t) (400 * (1 << 17) / sr); k < (size_t) (3000 * (1 << 17) / sr); ++k) { lo = std::min (lo, m[k]); hi = std::max (hi, m[k]); } least = std::min (least, 10 * std::log10 (hi / lo)); }
        report (least >= 40, "phaser: notches %.0f dB deep at least (6 and 12 stages, feedback 0 and 0.7, three rates; goal 40)", least);
        std::string t; double w = 0; for (float fb : { 0.0f, 0.5f, -0.9f }) { const double a = levelChange (fxPhaser, { { "phaser_mix", 1 }, { "phaser_fb", fb } }); w = std::max (w, std::abs (a)); char b[20]; std::snprintf (b, sizeof b, " %+.1f", a); t += b; } std::printf ("  [info] phaser, level of a chord with feedback 0 / 0.5 / -0.9:%s dB\n", t.c_str());
        Rig g (48000.0, fxPhaser); for (auto& [id, x] : Set { { "phaser_mix", 1 }, { "phaser_fb", 0.9f }, { "phaser_depth", 1 }, { "phaser_rate", 8 }, { "phaser_stages", 1 } }) g.set (id, x); std::mt19937 rnd (3); std::normal_distribution<float> n; Vec l (48000 * 20), r = l; for (size_t i = 0; i < l.size(); ++i) { l[i] = 0.3f * n (rnd); r[i] = 0.3f * n (rnd); } const double in = rms (l, 0, (double) l.size()); g.run (l, r); const double out = rms (l, 0, (double) l.size()); report (db (out / in) < 6, "phaser: 20 s of noise at feedback 0.9, 8 Hz: stays at %+.1f dB", db (out / in));
    }
    {   // flanger
        double worst = -300; for (double sr : { 44100.0, 48000.0, 96000.0 }) { Rig g (sr, fxFlanger); for (auto& [id, x] : Set { { "flang_mix", 1 }, { "flang_tzf", 1 }, { "flang_rate", 0.25f }, { "flang_fb", 0 }, { "flang_depth", 1 } }) g.set (id, x); std::mt19937 rnd (3); std::normal_distribution<float> n; Vec l ((size_t) (sr * 5)), r = l; Lr4 cut, cut2; cut.setFreq (800, sr); cut2.setFreq (800, sr); for (size_t i = 0; i < l.size(); ++i) { float a, h; cut.process (0.2f * n (rnd), a, h); cut2.process (h, a, h); l[i] = r[i] = h; } /* noise without the bass that goes round the effect */ const double in = rms (l, 0, (double) l.size()); g.run (l, r); double least = 1e9; for (size_t i = (size_t) sr; i + 16 < l.size(); i += 4) least = std::min (least, rms (l, (double) i, (double) i + 16)); worst = std::max (worst, db (least / in)); }
        std::mt19937 rnd (3); std::normal_distribution<float> n; Vec l (48000 * 9), r = l; for (size_t i = 0; i < l.size(); ++i) { l[i] = 0.2f * n (rnd); r[i] = 0.2f * n (rnd); } const double in = rms (l, 48000, 48000 * 9); std::string t; double most = 0; for (Set s : { Set { { "flang_tzf", 1 } }, Set { { "flang_tzf", 1 }, { "flang_fb", 0.9f } }, Set {}, Set { { "flang_fb", 0 } }, Set { { "flang_fb", 0.9f } }, Set { { "flang_fb", -0.9f } } }) { Rig g (48000.0, fxFlanger); g.set ("flang_mix", 1); for (auto& [id, x] : s) g.set (id, x); Vec a = l, b = r; g.run (a, b); const double d = db (rms (a, 48000, 48000 * 9) / in); most = std::max (most, std::abs (d)); char q[20]; std::snprintf (q, sizeof q, " %+.2f", d); t += q; }
        report (worst <= -35, "flanger through zero: the null is %.1f dB deep (16 samples of noise, goal -35)", worst); report (most <= 1.0, "flanger: level over the whole sweep, through zero and normal, feedback up to 0.9:%s dB (goal 1.0)", t.c_str());
    }
    for (int k : { 1, 2 })
    {
        double worst = 0, loss = 0; std::string t; for (float mix : { 0.3f, 0.6f, 1.0f }) for (float dep : { 0.2f, 0.5f, 1.0f }) { double m; const double a = levelChange (fxSpace, { { "chorus_ext", (float) k }, { "chorus2_depth", dep }, { "chorus2_tone", 16000 } }, [mix] (Rig& g) { g.c.chorusMix = mix; }, &m); worst = std::max (worst, std::abs (a)); loss = std::min (loss, m); char b[20]; std::snprintf (b, sizeof b, " %+.2f", a); t += b; }
        report (loss > -2.5, "chorus 2, kind %d: mono costs %.1f dB more than dry at most (goal 2.5)", k, -loss); report (worst <= 0.8, "chorus 2, kind %d: switched on, the level changes by%s dB (goal 0.8)", k, t.c_str());
    }
    {   // rotor
        Rig g (48000.0, fxRotor); for (auto& [id, x] : Set { { "rotor_mix", 1 }, { "rotor_speed", 1 }, { "rotor_drive", 0 }, { "rotor_bal", 1 } }) g.set (id, x); Vec l = sine (10000, 0.2, 3, 48000), r = l; g.run (l, r); double lo, hi; pitchRange (l, 10000, 48000, 1, 2.9, lo, hi);      /* high up, where the turning horn's own filter hardly bends the phase */
        report (std::abs (hi - 35.6) < 1 && std::abs (lo + 35.6) < 1, "rotor, quick: the horn bends the pitch by %+.1f and %+.1f cent (goal 35.6, 1 off)", lo, hi);
        Rig q (48000.0, fxRotor); for (auto& [id, x] : Set { { "rotor_mix", 1 }, { "rotor_speed", 1 } }) q.set (id, x); std::mt19937 rnd (3); std::normal_distribution<float> n; Vec a (48000 * 6), b = a; double s1 = 0, s2 = 0; for (size_t i = 0; i < a.size(); ++i) { s1 += (n (rnd) - s1) * 0.012; s2 += (s1 - s2) * 0.012; a[i] = b[i] = (float) (3 * s2); } q.run (a, b); Lr4 x, y; x.setFreq (120, 48000); y.setFreq (120, 48000); double aa = 0, bb = 0, ab = 0; for (size_t i = 0; i < a.size(); ++i) { float u, v, h; x.process (a[i], u, h); y.process (b[i], v, h); if (i > 9600) { aa += u * u; bb += v * v; ab += u * v; } } const double c = ab / std::sqrt (aa * bb); report (c >= 0.98, "rotor: bass left and right agree by %.4f (goal 0.98)", c);
        std::string t; double worst = 0; for (float sp : { 0.0f, 1.0f, 2.0f }) for (float d : { 0.0f, 0.2f }) { const double e = levelChange (fxRotor, { { "rotor_mix", 1 }, { "rotor_speed", sp }, { "rotor_drive", d } }); if (sp < 2) worst = std::max (worst, std::abs (e)); char w[20]; std::snprintf (w, sizeof w, " %+.2f", e); t += w; } report (worst <= 1.0, "rotor: switched on, the level changes by%s dB (slow, quick, brake with drive 0 and 0.2; goal 1.0 while it turns)", t.c_str());
    }
    {   // frequency shifter: the other side band, and the bass
        std::string t; for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            double least = 999; for (double hz : { 50.0, 100.0, 200.0, 1000.0, 5000.0, 12000.0, 19000.0 }) { Rig g (sr, fxShifter); for (auto& [id, x] : Set { { "fshift_mix", 1 }, { "fshift_hz", 20 } }) g.set (id, x); g.set ("fx_bass_hz", 60); Vec l = sine (hz, 0.3, 3, sr), r = l; if (hz < 60) continue; g.run (l, r); const size_t f = (size_t) sr, n = (size_t) (1.9 * sr); least = std::min (least, db (amplitude (l, f, n, hz + 20, sr) / amplitude (l, f, n, hz - 20, sr))); }
            char b[20]; std::snprintf (b, sizeof b, " %.1f", least); t += b; report (least >= 42, "frequency shifter, %.1f kHz: mirror tone %.1f dB down at least (100 Hz to 19 kHz, goal 42)", sr / 1000, least);
        }
        std::string u; for (float fb : { 0.0f, 0.5f, 0.85f }) { const double e = levelChange (fxShifter, { { "fshift_mix", 1 }, { "fshift_hz", 3 }, { "fshift_fb", fb } }); char b[20]; std::snprintf (b, sizeof b, " %+.1f", e); u += b; } std::printf ("  [info] frequency shifter, level of a chord with feedback 0 / 0.5 / 0.85:%s dB\n", u.c_str());
    }
    {   // tremolo
        double half = 0, all = 0; for (float mode : { 0.0f, 1.0f, 2.0f }) for (float shape : { 0.0f, 0.4f, 1.0f }) for (float d : { 0.5f, 1.0f }) { const double e = levelChange (fxTremolo, { { "trem_depth", d }, { "trem_shape", shape }, { "trem_mode", mode } }); (d < 0.9f ? half : all) = std::max (d < 0.9f ? half : all, std::abs (e)); } report (half <= 0.5, "tremolo: three modes, three shapes: level at depth 0.5 changes by %.2f dB at most (goal 0.5; at depth 1: %.2f)", half, all);
        // hard shape: no crackle far away from the tone
        Rig g (48000.0, fxTremolo); for (auto& [id, x] : Set { { "trem_depth", 1 }, { "trem_shape", 1 }, { "trem_rate", 8 } }) g.set (id, x); Vec l = sine (1000, 0.7, 6, 48000), r = l; g.run (l, r); auto m = spectrum (l, 96000, 1 << 17, true); double top = 0, far = 0; for (size_t k = 1; k < m.size(); ++k) { const double f = (double) k * 48000 / (1 << 17); top = std::max (top, m[k]); if (f > 6000) far = std::max (far, m[k]); } report (10 * std::log10 (far / top) < -60, "tremolo: hardest shape at 8 Hz: above 6 kHz nothing over %.0f dB (goal -60)", 10 * std::log10 (far / top));
        // in step with the beat: after a jump of the song it finds its place again
        Rig b (48000.0, fxTremolo); for (auto& [id, x] : Set { { "trem_depth", 1 }, { "trem_shape", 0 }, { "trem_sync", 4 } }) b.set (id, x); b.rolling = true; b.ppq = 7.3; Vec p (48000 * 4, 0.0f), q = p; for (size_t i = 0; i < p.size(); ++i) p[i] = q[i] = (float) (0.3 * std::sin (2 * kPi * 1000 * (double) i / 48000)); b.run (p, q); double at = 0, loud = 0; for (int i = 48000 * 3; i < 48000 * 3 + 24000; i += 48) { const double v = rms (p, i, i + 480); if (v > loud) { loud = v; at = (i + 240 - 38) / 48000.0; } } const double beat = 7.3 + at * 2, off = beat - 0.25 - std::floor (beat - 0.25 + 0.5); report (std::abs (off) < 0.03, "tremolo in quarters: loudest a quarter of a beat after the beat, as the song position says (%.3f beats off)", off);
    }
}
static void motionMoves()
{
    std::puts ("movement: knobs, blocks, bass, load"); struct M { const char* name; int id; Set set; std::vector<Turn> turns; const char* mod; };
    auto chorus = [] (Rig& g) { g.c.chorusMix = 0.8f; }; const Set c1 { { "chorus_ext", 1 } }, c2 { { "chorus_ext", 2 } };
    const M all[] {
        { "phaser", fxPhaser, kPhaser, { { "phaser_mix", 0, 1 }, { "phaser_rate", 0.05f, 8 }, { "phaser_depth", 0, 1 }, { "phaser_fb", -0.9f, 0.9f }, { "phaser_stages", 0, 1 }, { "phaser_freq", 150, 4000 }, { "phaser_sync", 0, 4 } }, "phaser_fb" },
        { "flanger", fxFlanger, kFlanger, { { "flang_mix", 0, 1 }, { "flang_rate", 0.05f, 6 }, { "flang_depth", 0, 1 }, { "flang_fb", -0.9f, 0.9f }, { "flang_tzf", 0, 1 }, { "flang_manual", 0.2f, 6 } }, "flang_fb" },
        { "chorus quadrature", fxSpace, c1, { { "chorus_mix", 0, 1 }, { "chorus_ext", 1, 2 }, { "chorus_ext", 1, 0 }, { "chorus2_rate", 0.1f, 5 }, { "chorus2_depth", 0, 1 }, { "chorus2_tone", 1500, 16000 } }, "chorus2_depth" },
        { "chorus ensemble", fxSpace, c2, { { "chorus_mix", 0, 1 }, { "chorus2_rate", 0.1f, 5 }, { "chorus2_depth", 0, 1 }, { "chorus2_tone", 1500, 16000 } }, "chorus2_depth" },
        { "rotor", fxRotor, kRotor, { { "rotor_mix", 0, 1 }, { "rotor_speed", 0, 1 }, { "rotor_speed", 1, 2 }, { "rotor_drive", 0, 1 }, { "rotor_bal", 0, 1 }, { "rotor_spread", 0, 1 } }, "rotor_bal" },
        { "frequency shifter", fxShifter, kShift, { { "fshift_mix", 0, 1 }, { "fshift_hz", -500, 500 }, { "fshift_fine", -10, 10 }, { "fshift_fb", -0.85f, 0.85f }, { "fshift_stereo", 0, 1 } }, "fshift_fb" },
        { "tremolo", fxTremolo, kTrem, { { "trem_depth", 0, 1 }, { "trem_rate", 0.1f, 20 }, { "trem_sync", 0, 3 }, { "trem_mode", 0, 1 }, { "trem_mode", 1, 2 }, { "trem_shape", 0, 1 } }, "trem_shape" } };
    for (auto& m : all)
    {
        const std::function<void (Rig&)> more = m.id == fxSpace ? std::function<void (Rig&)> (chorus) : std::function<void (Rig&)>(); auto t = m.turns; t.push_back ({ "fx_bass_hz", 60, 250 }); rides (m.name, m.id, m.set, t, more);
        blocks (m.name, m.id, m.set, [&] (Rig& g, int s) { if (more) more (g); g.set (m.mod, 0.15f + 0.2f * (float) s); }); bassStays (m.name, m.id, m.set, more); double mean; const double top = blockLoad (m.id, m.set, more, mean); std::printf ("  [info] load %-17s: mean %.2f %% of a core, heaviest block of 64 samples %.2f %%\n", m.name, mean, top);
    }
}

using Part = void (*)();
static const Part parts2[] = { storm, hall2, hall2Shimmer, echo2, echo2Moves, modeReverbs, modeMoves, pressure, dirt, motion, motionMoves };
int moduleCount() { return (int) std::size (parts2); }
void runModule (int part, Check c) { check2 = c; parts2[part](); }
}
