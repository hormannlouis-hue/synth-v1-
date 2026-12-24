#pragma once
// The bench the tests of the effect modules share: the finished effect chain with the parameters as the processor hands them over, one module alone on place 1, knobs turned hard, all block sizes, load.
#include "FxTest.h"
#include "FxChain.h"
#include "Fft.h"
#include "Loudness.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace fxtest
{
using namespace wts; using Vec = std::vector<float>; inline constexpr double kPi = 3.14159265358979;
inline Check check2;
template <typename... A> inline void report (bool ok, const char* f, A... a) { char b[600]; std::snprintf (b, sizeof b, f, a...); check2 (ok, b); }
inline double db (double v) { return 20.0 * std::log10 (v + 1.0e-15); }
inline int idOf (const char* id) { for (int k = 0; k < kNumFxParams; ++k) if (std::string (kFxParams[k].id) == id) return k; std::printf ("no parameter %s\n", id); return 0; }

struct Rig      // the chain with the default values, one module alone on place 1
{
    float v[kNumFxParams]; FxClassic c; FxChain chain; double sr; bool gateOn = true; double bpm = 120.0; double ppq = 0; bool rolling = false; std::vector<std::pair<int, std::vector<int>>> keys; Vec melody; bool gateFromKeys = false; int held = 0;      // gateFromKeys: the gate follows the list of keys instead of standing open
    std::vector<int> cuts;                                                  // samples where the song stops or jumps
    explicit Rig (double rate, int module) : sr (rate) { for (int k = 0; k < kNumFxParams; ++k) v[k] = kFxParams[k].def; for (int k = 0; k < 6; ++k) v[k] = (float) fxOff; v[pSlot0] = (float) module; c.echo.mix = 0.0f; chain.prepare (sr, 150.0f); }
    void set (const char* id, float x) { v[idOf (id)] = x; }
    void run (Vec& l, Vec& r, int from, int to, int blk = 512, const float* const* mod = nullptr)
    {
        Vec gate ((size_t) blk, gateOn ? 1.0f : 0.0f); chain.provide (v);
        for (int at = from; at < to; at += blk)
        {
            FxBlock b; b.l = l.data() + at; b.r = r.data() + at; b.n = std::min (blk, to - at); b.v = v; b.bpm = bpm; b.gate = gate.data(); b.rolling = rolling; b.ppq = ppq + at * bpm / (60.0 * sr);
            // keys: a list of (sample, notes), handed over like the engine does it
            std::vector<ChordEvent> ev; for (auto& [when, notes] : keys) if (when >= at && when < at + b.n) { ChordEvent e; e.at = when - at; for (int k : notes) if (e.n < kChordNotes) e.note[e.n++] = (int8_t) k; ev.push_back (e); }
            std::vector<int> starts; if (gateFromKeys) for (int i = 0; i < b.n; ++i) { for (auto& [when, notes] : keys) if (when == at + i) { held = (int) notes.size(); if (held > 0) starts.push_back (i); } gate[(size_t) i] = held > 0 ? 1.0f : 0.0f; }
            b.starts = starts.data(); b.startEvents = (int) starts.size(); b.songOn = rolling; b.song = b.ppq; for (int c1 : cuts) b.cut = b.cut || c1 == at;
            b.chord = ev.data(); b.chordEvents = (int) ev.size(); if (! melody.empty()) b.melodyL = b.melodyR = melody.data() + at;
            if (mod != nullptr) for (int m = 0; m < kNumFxMod; ++m) if (mod[m] != nullptr) { b.mod[m] = mod[m] + at; b.modUsed |= 1u << m; }
            chain.process (b, c);
        }
    }
    void run (Vec& l, Vec& r, int blk = 512) { run (l, r, 0, (int) l.size(), blk); }
};
inline double rms (const Vec& x, double a, double b) { double e = 0; for (size_t i = (size_t) a; i < (size_t) b; ++i) e += (double) x[i] * x[i]; return std::sqrt (e / (b - a) + 1.0e-30); }
inline double reverbTime (const Vec& x, size_t from, double sr)      // energy still to come, from -5 to -35 dB, times two
{
    std::vector<double> c (x.size() + 1); for (size_t i = x.size(); i-- > from;) c[i] = c[i + 1] + (double) x[i] * x[i];
    size_t a = 0, b = 0; for (size_t i = from; i < x.size(); ++i) { const double d = 10.0 * std::log10 (c[i] / c[from] + 1e-30); if (a == 0 && d < -5) a = i; if (d < -35) { b = i; break; } } return 2.0 * (double) (b - a) / sr;
}
inline std::vector<double> spectrum (const Vec& x, size_t from, int n, bool window)
{
    std::vector<std::complex<double>> a ((size_t) n); for (int i = 0; i < n && from + (size_t) i < x.size(); ++i) { const double t = 2 * kPi * i / n; a[(size_t) i] = x[from + (size_t) i] * (window ? 0.355768 - 0.487396 * std::cos (t) + 0.144232 * std::cos (2 * t) - 0.012604 * std::cos (3 * t) : 1.0); }
    fft (a, false); std::vector<double> m ((size_t) n / 2); for (size_t k = 0; k < m.size(); ++k) m[k] = std::norm (a[k]); return m;
}

// ------------------------------------------------ a knob is turned hard while a dark, steady sound runs: no click
struct Turn { const char* id; float a, b; double sec = 0.6, more = 0; };      // more: a sound that slides up an octave bends 18 dB sharper all by itself. sec: how long each position is held; long enough for the sound to settle, or the last third is no steady sound. more: extra dB where the knob slides the pitch by design
inline double sharpest (const Vec& l, const Vec& r, int from, int to) { double m = 0; for (auto* x : { &l, &r }) for (int i = std::max (3, from); i < to; ++i) { const auto& y = *x; const size_t j = (size_t) i; m = std::max (m, std::abs ((double) y[j] - 3.0 * y[j - 1] + 3.0 * y[j - 2] - y[j - 3])); } return m; }
inline double where (const Vec& l, const Vec& r, int from, int to) { double m = 0; int at = 0; for (int i = from; i + 16 < to; i += 16) { const double v = sharpest (l, r, i, i + 16); if (v > m) { m = v; at = i; } } return at; }
inline void rides (const char* what, int module, std::vector<std::pair<const char*, float>> setup, std::vector<Turn> turns, std::function<void (Rig&)> more = {})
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
inline void blocks (const char* what, int module, std::vector<std::pair<const char*, float>> setup, std::function<void (Rig&, int)> change)      // change (rig, step 0..3) at 0.25 s each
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
inline void bassStays (const char* what, int module, std::vector<std::pair<const char*, float>> setup, std::function<void (Rig&)> more = {})
{
    Rig g (48000.0, module); for (auto& [id, x] : setup) g.set (id, x); if (more) more (g); Vec l (96000), r (96000); for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = (float) (0.3 * std::sin (2 * kPi * 45 * (double) i / 48000.0));
    g.run (l, r); double side = 0, mid = 0; for (size_t i = 48000; i < l.size(); ++i) { side += std::pow (0.5 * (l[i] - r[i]), 2); mid += std::pow (0.5 * (l[i] + r[i]), 2); }
    const double level = db (std::sqrt (mid / 48000) / (0.3 / std::sqrt (2.0))), s = 10 * std::log10 (side / mid + 1e-30); report (std::abs (level) < 0.5 && s < -40.0, "%s: 45 Hz stays dry and mono (level %+.2f dB, side %.0f dB)", what, level, s);
}
inline double blockLoad (int module, std::vector<std::pair<const char*, float>> setup, std::function<void (Rig&)> more, double& mean, int blocks64 = 3000, int meanFrom = 0, int repeats = 5)     // the heaviest single block of 64 samples in per cent of its time (median over repeats, so a hiccup of the machine does not count)
{
    std::vector<std::vector<double>> t ((size_t) blocks64); mean = 0;
    for (int q = 0; q < repeats; ++q)
    {
        Rig g (48000.0, module); for (auto& [id, x] : setup) g.set (id, x); if (more) more (g); g.chain.provide (g.v); std::mt19937 rnd (3); std::normal_distribution<float> n; Vec noise (64 * 64); for (auto& x : noise) x = 0.1f * n (rnd);
        for (int b = 0; b < blocks64; ++b)
        {
            float l[64], r[64]; for (int i = 0; i < 64; ++i) { l[i] = noise[(size_t) ((b % 64) * 64 + i)]; r[i] = noise[(size_t) (((b + 7) % 64) * 64 + i)]; }
            FxBlock x; x.l = l; x.r = r; x.n = 64; x.v = g.v; ChordEvent ev; if (b == 0 && ! g.keys.empty()) { for (int k : g.keys[0].second) ev.note[ev.n++] = (int8_t) k; x.chord = &ev; x.chordEvents = 1; } const auto a = std::chrono::steady_clock::now(); g.chain.process (x, g.c); t[(size_t) b].push_back (std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count());
        }
    }
    double top = 0; for (int b = 0; b < blocks64; ++b) { auto& x = t[(size_t) b]; std::sort (x.begin(), x.end()); const double m = x[0]; if (b >= meanFrom) mean += m / (blocks64 - meanFrom); if (b > 100) top = std::max (top, m); }
    const double time = 64.0 / 48000.0; mean *= 100.0 / time; return 100.0 * top / time;
}
}
