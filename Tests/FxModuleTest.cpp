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
    float v[kNumFxParams]; FxClassic c; FxChain chain; double sr; bool gateOn = true; double bpm = 120.0; std::vector<std::pair<int, std::vector<int>>> keys; Vec melody;
    explicit Rig (double rate, int module) : sr (rate) { for (int k = 0; k < kNumFxParams; ++k) v[k] = kFxParams[k].def; for (int k = 0; k < 6; ++k) v[k] = (float) fxOff; v[pSlot0] = (float) module; c.echo.mix = 0.0f; chain.prepare (sr, 150.0f); }
    void set (const char* id, float x) { v[idOf (id)] = x; }
    void run (Vec& l, Vec& r, int from, int to, int blk = 512, const float* const* mod = nullptr)
    {
        Vec gate ((size_t) blk, gateOn ? 1.0f : 0.0f);
        for (int at = from; at < to; at += blk)
        {
            FxBlock b; b.l = l.data() + at; b.r = r.data() + at; b.n = std::min (blk, to - at); b.v = v; b.bpm = bpm; b.gate = gate.data();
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
            playNotes (l, r, n, kind == 1 || kind == 5 ? 1 : 12, sr); Vec dl = l, dr = r; const double dry = lufs (l, r, 0, 6 * sr); g.run (l, r); lateDry (l, r, dl, dr); const double d = lufs (l, r, 0, 6 * sr) - dry; if (d > worst) { worst = d; what = std::to_string (kind) + " / " + std::to_string (T); } least = std::min (least, d); if (std::getenv ("DBG")) std::printf ("  body kind %d T %.1f diff %.2f: %+.1f\n", kind, (double) T, (double) di, d); if (kind == 4) worstN = std::max (worstN, std::abs (d));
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
            playNotes (l, r, n, 12, sr); Vec dl = l, dr = r; const double dry = lufs (l, r, 0, 6 * sr); g.run (l, r); lateDry (l, r, dl, dr); const double d = lufs (l, r, 0, 6 * sr) - dry; if (d > worst) { worst = d; what = std::to_string (kind) + " / " + std::to_string (T) + " / " + std::to_string (sy); } least = std::min (least, d); if (std::getenv ("DBG")) std::printf ("  chord kind %d T %.1f strings %.2f: %+.1f\n", kind, (double) T, (double) sy, d); if (T == 2.2f && sy == 1.0f) { if (kind == 0) one = d; if (kind == 1) four = d; }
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

using Part = void (*)();
static const Part parts2[] = { storm, hall2, hall2Shimmer, echo2, echo2Moves, modeReverbs, modeMoves };
int moduleCount() { return (int) std::size (parts2); }
void runModule (int part, Check c) { check2 = c; parts2[part](); }
}
