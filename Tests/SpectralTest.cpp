// Second engine, core (Source/SpectralModel, SpectralVoice): analysis and playback measured on artificial signals only (docs/Motor-2-Plan.md). No JUCE.
// Without arguments: all checks. "raw <file.f32>": spectral distances of a 48 kHz mono float file (to compare with the Python prototype). "cpu": cost of 16 voices.
#include "SpectralModel.h"
#include "SpectralVoice.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
using namespace wts::spec;

static int failures = 0;
static void check (bool ok, const std::string& what) { std::printf ("  [%s] %s\n", ok ? "ok" : "FAIL", what.c_str()); std::fflush (stdout); if (! ok) ++failures; }
template <typename... A> static std::string text (const char* f, A... a) { char b[400]; std::snprintf (b, sizeof b, f, a...); return b; }
static constexpr double kTau = 6.283185307179586;
struct Noise { uint32_t s = 12345; double u() { s = s * 1664525u + 1013904223u; return (double) (int32_t) s / 2147483648.0; } double n() { double x = 0; for (int i = 0; i < 12; ++i) x += u(); return 0.5 * x; } };      // n(): nearly normal, rms 1
static void bandPass (std::vector<double>& x, double f1, double f2) { for (int pass = 0; pass < 2; ++pass) { double lp = 0, hp = 0; const double a = 1 - std::exp (-kTau * f1 / kRate), b = 1 - std::exp (-kTau * f2 / kRate); for (double& v : x) { hp += a * (v - hp); lp += b * (v - hp - lp); v = lp; } } }

// The signals of the prototype (test_kunstsignale.py), noise from an own generator
static std::vector<float> artVoice (double seconds = 3.0, double f0 = 140.0)
{
    const int n = (int) (seconds * kRate); std::vector<double> v ((size_t) n, 0.0), z ((size_t) n); Noise r; double ph = 0, top = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / kRate, f = f0 * std::exp2 (0.25 / 12 * std::sin (kTau * 5.2 * t)), mix = t / seconds; ph += f / kRate;
        const double F[4][3] { { 800 - 350 * mix, 90, 1.0 }, { 1150 - 350 * mix, 110, 0.6 }, { 2900 - 70 * mix, 170, 0.25 }, { 3500, 220, 0.12 } };
        for (int k = 1; k < 150 && k * f < 22000; ++k) { double a = 0; for (auto& q : F) a += q[2] * std::sqrt (q[1] * q[1] / ((k * f - q[0]) * (k * f - q[0]) + q[1] * q[1])); v[(size_t) i] += a / std::pow (k, 0.8) * std::sin (kTau * std::fmod (k * ph, 1.0)); }
        top = std::max (top, std::abs (v[(size_t) i])); z[(size_t) i] = r.n();
    }
    bandPass (z, 1500, 9000); double e = 0; for (double q : z) e += q * q; const double g = 0.55 * 0.03 / std::sqrt (e / n);
    std::vector<float> x ((size_t) n); for (int i = 0; i < n; ++i) { const double t = i / kRate; x[(size_t) i] = (float) ((v[(size_t) i] / top + g * z[(size_t) i]) * std::min (1.0, t / 0.04) * std::max (0.0, std::min (1.0, (seconds - t) / 0.1))); }
    return x;
}
static std::vector<float> artGlass (double seconds = 3.0)
{
    const double P[5][3] { { 1210, 1, 0.9 }, { 2790, 0.6, 0.6 }, { 4915, 0.4, 0.4 }, { 7480, 0.3, 0.25 }, { 10350, 0.15, 0.15 } }; const int n = (int) (seconds * kRate); std::vector<float> x ((size_t) n); Noise r;
    for (int i = 0; i < n; ++i) { const double t = i / kRate; double y = 0; for (int k = 0; k < 5; ++k) y += P[k][1] * std::exp (-t / P[k][2]) * std::sin (kTau * P[k][0] * t + k); x[(size_t) i] = (float) (y + r.n() * std::exp (-t / 0.004) * 0.6); }
    return x;
}
// A plucked string: partials that die away faster the higher they are, a short knock at the start
static std::vector<float> artPluck (double f0 = 196.0, double seconds = 2.5)
{
    const int n = (int) (seconds * kRate); std::vector<float> x ((size_t) n); Noise r; double top = 0;
    for (int i = 0; i < n; ++i) { const double t = i / kRate; double y = 0; for (int k = 1; k * f0 < 9000; ++k) y += std::sin (0.6 * k) / k * std::exp (-t * (1.2 + 0.5 * k)) * std::sin (kTau * k * f0 * t); y = y * std::min (1.0, t / 0.002) + 0.35 * r.n() * std::exp (-t / 0.006); x[(size_t) i] = (float) y; top = std::max (top, std::abs (y)); }
    return x;
}
static double db (double v) { return 20.0 * std::log10 (v + 1e-12); }
static double level (const std::vector<float>& x, double a, double b) { double e = 0; const int i0 = (int) (a * kRate), i1 = std::min ((int) x.size(), (int) (b * kRate)); for (int i = i0; i < i1; ++i) e += (double) x[(size_t) i] * x[(size_t) i]; return db (std::sqrt (e / std::max (1, i1 - i0))); }
static double pitchOf (const std::vector<float>& x, double a, double b) { std::vector<float> y (x.begin() + (long) (a * kRate), x.begin() + (long) (b * kRate)); std::vector<double> f, c; trackPitch (y, f, c); std::nth_element (f.begin(), f.begin() + (long) f.size() / 2, f.end()); return f[f.size() / 2]; }
static double bandLevel (const std::vector<float>& x, double lo, double hi, double from = 0.3)
{
    double e = 0; int c = 0; const int N = 2048;                       // plain DFT bins on a few windows would do; a Goertzel grid is enough here
    for (double f = lo; f < hi; f += 23.4375) { double s = 0; for (int q = 0; q < 4; ++q) { double re = 0, im = 0; const int o = (int) (from * kRate) + q * 6000; for (int i = 0; i < N; ++i) { const double w = 0.5 - 0.5 * std::cos (kTau * i / N), y = w * x[(size_t) (o + i)]; re += y * std::cos (kTau * f * i / kRate); im += y * std::sin (kTau * f * i / kRate); } s += re * re + im * im; } e += s; ++c; }
    return 10 * std::log10 (e + 1e-20);
}
struct Run { std::vector<float> l, r; };
static Run play (const Sound* a, const Sound* b, double seconds, const Settings& s, double sr = kRate, const std::vector<int>& blocks = { 512 }, const std::function<void (Settings&, double)>& move = {})
{
    static NoiseBank bank; bank.prepare (sr); auto v = std::make_unique<Voice>(); v->start (7); const int n = (int) (seconds * sr); Run o; o.l.resize ((size_t) n); o.r.resize ((size_t) n); Settings q = s;
    for (int i = 0, k = 0; i < n; ++k) { const int m = std::min (n - i, blocks[(size_t) k % blocks.size()]); if (move) move (q, i / sr); v->process (a, b, q, bank, sr, o.l.data() + i, o.r.data() + i, m); i += m; }
    return o;
}
static Sound soundOf (const std::vector<float>& x, AnalysisInfo* info = nullptr, bool trim = false) { Sound s; s.zones.resize (1); AnalysisInfo i; AnalysisOptions o; o.trim = trim; analyse (x.data(), (int) x.size(), kRate, s.zones[0], i, o); if (info != nullptr) *info = i; return s; }

static void cpuReport (bool limit)
{
    std::puts ("cost of 16 voices (this machine, 48 kHz, one core)");
    const auto voice = soundOf (artVoice()), glass = soundOf (artGlass()); static NoiseBank bank; bank.prepare (kRate);
    struct Case { const char* name; const Sound* a; const Sound* b; Settings s; };
    std::vector<Case> cs; { Settings s; s.hz = 65.4f; cs.push_back ({ "voice, C2, up to 192 partials", &voice, nullptr, s }); s.partials = 64; cs.push_back ({ "voice, C2, saving mode 64", &voice, nullptr, s }); s.partials = 192; s.hz = 130.8f; cs.push_back ({ "voice, C3", &voice, nullptr, s }); s.hz = 261.6f; cs.push_back ({ "voice, C4", &voice, nullptr, s });
        s.width = 1; cs.push_back ({ "voice, C4, full width", &voice, nullptr, s }); s.hz = 65.4f; s.tilt = 2; s.stretch = 1.05f; s.morph = 0.5f; s.formant = 3; s.balance = 0.7f; cs.push_back ({ "everything on, C2, two sounds", &voice, &glass, s }); s = {}; s.hz = 1210; cs.push_back ({ "glass", &glass, nullptr, s }); }
    for (auto& c : cs)
    {
        std::vector<Voice> v (16); for (int i = 0; i < 16; ++i) v[(size_t) i].start ((uint32_t) i); float l[512], r[512]; double best = 1e9, sum = 0;
        for (int rep = 0; rep < 3; ++rep) { const auto t0 = std::chrono::steady_clock::now(); for (int b = 0; b < 188; ++b) for (int i = 0; i < 16; ++i) { Settings q = c.s; q.hz *= 1.0f + 0.01f * (float) i; v[(size_t) i].process (c.a, c.b, q, bank, kRate, l, r, 512); sum += l[5]; } best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / (188 * 512 / kRate)); }
        std::printf ("  %-34s %5.1f %% of a core%s\n", c.name, 100 * best, sum == 1.23 ? "!" : "");
        if (limit) check (best < 1.0, "faster than real time");
    }
}

int main (int argc, char** argv)
{
    if (argc > 2 && std::string (argv[1]) == "raw")
    {
        for (int a = 2; a < argc; ++a)
        {
            std::FILE* f = std::fopen (argv[a], "rb"); if (f == nullptr) return 2; std::vector<float> x; float b[4096]; size_t k; while ((k = std::fread (b, 4, 4096, f)) > 0) x.insert (x.end(), b, b + k); std::fclose (f);
            const auto t0 = std::chrono::steady_clock::now(); AnalysisInfo i; const auto s = soundOf (x, &i); const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count(); const auto& m = s.zones[0];
            std::vector<uint8_t> bytes; write (s, bytes); std::printf ("%s: root %.1f Hz, confidence %.2f, harmonic %.2f dB, free %.2f dB, %.0f ms, %zu bytes, loop %d..%d of %d, attack %.3f\n", argv[a], (double) m.rootHz, (double) m.conf, (double) m.distH, (double) m.distF, ms, bytes.size(), m.loopA, m.loopB, m.frames, (double) m.atkGainH);
        }
        return 0;
    }
    if (argc > 1 && std::string (argv[1]) == "cpu") { cpuReport (false); return 0; }

    std::puts ("analysis of artificial signals"); const auto voiceX = artVoice(), glassX = artGlass(), pluckX = artPluck(); AnalysisInfo iv, ig, ip; const auto voice = soundOf (voiceX, &iv), glass = soundOf (glassX, &ig), pluck = soundOf (pluckX, &ip);
    {
        const auto &v = voice.zones[0], &g = glass.zones[0], &p = pluck.zones[0];
        check (iv.ok && std::abs (std::log2 (v.rootHz / 140.0) * 1200) < 10, text ("voice: root %.1f Hz (140), confidence %.2f", (double) v.rootHz, (double) v.conf));
        check (! v.preferFree && v.distH <= 4.0f, text ("voice: harmonic model wins, distance %.2f dB (<= 4; free %.2f)", (double) v.distH, (double) v.distF));
        check (std::abs (std::log2 (g.rootHz / 1210.0) * 1200) < 5, text ("glass: root %.1f Hz sits on its lowest partial (1210)", (double) g.rootHz));
        check (g.preferFree && g.distF <= 2.0f, text ("glass: free model wins, distance %.2f dB (<= 2; harmonic %.2f)", (double) g.distF, (double) g.distH));
        check (v.distH <= 3.1f + 1.0f && g.distF <= 0.1f + 1.0f, "both at most 1 dB further away than the Python prototype (voice 3.1, glass < 0.1)");
        check (ip.ok && ! p.preferFree && p.distH < 4.0f, text ("plucked string: root %.1f Hz, distance %.2f dB (free %.2f)", (double) p.rootHz, (double) p.distH, (double) p.distF));
        check (v.loopB > v.loopA && p.loopB == 0 && g.loopB == 0, text ("a held sound gets a loop (%d..%d of %d), string and glass die away", v.loopA, v.loopB, v.frames));
    }
    std::puts ("playback"); { NoiseBank b; b.prepare (kRate); }
    Settings def; def.hz = voice.zones[0].rootHz;
    {
        auto frz = def; frz.tempo = 0; frz.pos = 0.5f; const auto z = play (&voice, nullptr, 4.2, frz); const double d = level (z.l, 0.2, 1.2) - level (z.l, 3.2, 4.2); check (std::abs (d) <= 0.3, text ("freeze for 4 s: second 1 against second 4 %.2f dB (<= 0.3)", d));
        const auto lng = play (&voice, nullptr, 9.0, def); double lo = 99, hi = -99; for (double t = 1.0; t < 8.8; t += 0.2) { const double v = level (lng.l, t, t + 0.2); lo = std::min (lo, v); hi = std::max (hi, v); } check (hi - lo < 4.0, text ("a 3 s recording held for 9 s stays there (%.1f .. %.1f dB)", lo, hi));
        auto up = def; up.hz = 280; up.nature = 0; const auto a = play (&voice, nullptr, 2.0, up); check (std::abs (std::log2 (pitchOf (a.l, 0.5, 1.5) / 280) * 1200) < 5, text ("an octave up: %.1f Hz (280)", pitchOf (a.l, 0.5, 1.5)));
        check (std::abs (level (a.l, 0.5, 1.5) - level (play (&voice, nullptr, 2.0, def).l, 0.5, 1.5)) < 3.0, "and about as loud");
        auto mode = def; mode.mode = 2; const auto f = play (&voice, nullptr, 1.0, mode), h = play (&voice, nullptr, 1.0, def); check (f.l != h.l, "harmonic / free can be switched");
        // attack: energy in the first milliseconds against the recording
        const auto rn = renderNatural (pluck.zones[0], 0); std::vector<float> ref = pluckX; float pk = 0; for (float v : ref) pk = std::max (pk, std::abs (v)); for (float& v : ref) v *= 0.7f / pk; double worst = 0; for (double t : { 0.0, 0.01, 0.02, 0.04, 0.08, 0.16 }) { const double e = level (rn, t, t + 0.01) - level (ref, t, t + 0.01); std::printf ("    [info] pluck at %3.0f ms: %+.1f dB\n", t * 1000, e); worst = std::max (worst, std::abs (e)); }
        check (worst < 4.0, text ("plucked string: level of the first 170 ms within 4 dB of the recording (worst %.1f)", worst));
    }
    std::puts ("every control, 0 against 1");
    {
        auto d = [&] (const char* name, const Settings& a, const Settings& b, const Sound& s, double least) { const auto x = play (&s, nullptr, 2.0, a), y = play (&s, nullptr, 2.0, b); const double v = spectralDistance (x.l, y.l); check (v >= least, text ("%-22s %.1f dB apart (>= %.1f)", name, v, least)); };
        auto a = def, b = def; a.tempo = 0; a.pos = 0.1f; b.tempo = 0; b.pos = 0.8f; d ("position", a, b, voice, 2);
        a = b = def; a.tempo = 0; b.tempo = 1; d ("tempo", a, b, voice, 1.5); a = b = def; a.balance = 0; b.balance = 1; d ("tone / breath", a, b, voice, 5); a = b = def; b.formant = 7; d ("formant", a, b, voice, 3); a = b = def; a.formant = 0; b.formant = 7; a.hz = b.hz = glass.zones[0].rootHz; d ("formant, free model", a, b, glass, 1);
        a = b = def; a.hz = b.hz = 280; b.track = 1; d ("formant follows key", a, b, voice, 3); a = b = def; b.stretch = 1.1f; d ("stretch", a, b, voice, 3); a = b = def; a.evenOdd = -1; b.evenOdd = 1; d ("even / odd", a, b, voice, 5); a = b = def; a.tilt = -6; b.tilt = 6; d ("tilt", a, b, voice, 8);
        a = b = def; a.nature = 0; const auto q0 = play (&voice, nullptr, 2.0, a), q1 = play (&voice, nullptr, 2.0, b); auto wob = [] (const std::vector<float>& x) { std::vector<double> f, c; trackPitch (x, f, c); double lo = 1e9, hi = 0; for (size_t i = 30; i + 30 < f.size(); ++i) { lo = std::min (lo, f[i]); hi = std::max (hi, f[i]); } return 1200 * std::log2 (hi / lo); };
        check (wob (q0.l) < 8 && wob (q1.l) > 35, text ("natural pitch movement: 0 %% -> %.0f cent, 100 %% -> %.0f cent (recorded 50)", wob (q0.l), wob (q1.l)));
        b = def; b.width = 1; b.balance = 0; const auto w = play (&voice, nullptr, 2.0, b); std::vector<float> mid, side; for (size_t i = 0; i < w.l.size(); ++i) { mid.push_back (0.5f * (w.l[i] + w.r[i])); side.push_back (0.5f * (w.l[i] - w.r[i])); }
        check (level (side, 0.5, 1.9) > level (mid, 0.5, 1.9) - 14 && std::abs (level (w.l, 0.5, 1.9) - level (w.r, 0.5, 1.9)) < 1.5, text ("width: side %.1f dB, left - right %.2f dB", level (side, 0.5, 1.9) - level (mid, 0.5, 1.9), level (w.l, 0.5, 1.9) - level (w.r, 0.5, 1.9)));
        const auto n = play (&voice, nullptr, 2.0, def), dry = [&] { auto c = def; c.balance = 0; return play (&voice, nullptr, 2.0, c); }(); for (float& v : mid) v *= std::sqrt (1.4f);      // the wide sound is turned down by the power it gains
        check (n.l == n.r, "width 0 is mono"); check (spectralDistance (dry.l, mid) < 0.2, text ("the mono sum of the wide partials keeps its colour (%.2f dB)", spectralDistance (dry.l, mid)));
        for (float t : { -6.0f, 6.0f }) { b = def; b.tilt = t; check (std::abs (level (play (&voice, nullptr, 2.0, b).l, 0.5, 1.9) - level (n.l, 0.5, 1.9)) < 1.5, "tilt changes the colour, not the level"); }
        a = b = def; b.morph = 1; const auto m0 = play (&voice, &glass, 2.0, a), mh = [&] { auto c = def; c.morph = 0.5f; return play (&voice, &glass, 2.0, c); }(), m1 = play (&voice, &glass, 2.0, b); check (m0.l == n.l && spectralDistance (m0.l, m1.l) > 5 && spectralDistance (m0.l, mh.l) > 0.5 && spectralDistance (mh.l, m1.l) > 0.5, "sound A turns into sound B, the middle is neither");
    }
    std::puts ("several pitches of one sound");
    {
        Sound s; for (double f : { 110.0, 165.0, 247.0 }) { auto one = soundOf (artVoice (2.0, f)); s.zones.push_back (one.zones[0]); } check (s.valid(), "three zones, ascending"); double last = -99; bool smooth = true; std::string row;
        for (float hz = 100; hz < 270; hz *= 1.03f) { auto q = def; q.hz = hz; const double v = level (play (&s, nullptr, 0.8, q).l, 0.3, 0.8); if (last > -90 && std::abs (v - last) > 1.5) smooth = false; last = v; } check (smooth, "level across the keys without a step (3 % per step, <= 1.5 dB)");
        auto q = def; q.hz = 135; const auto g = play (&s, nullptr, 2.0, q, kRate, { 480 }, [] (Settings& c, double t) { c.hz = (float) (110 * std::exp2 (t * 0.6)); }); float jump = 0; for (size_t i = 1; i < g.l.size(); ++i) jump = std::max (jump, std::abs (g.l[i] - g.l[i - 1])); check (jump < 0.35f, text ("gliding through the zones: no click (largest step %.2f)", (double) jump));
    }
    std::puts ("block size, sample rates, extremes");
    {
        auto all = def; all.width = 0.7f; all.stretch = 1.03f; all.tilt = 2; all.formant = 2; all.balance = 0.6f; all.morph = 0.4f; const auto one = play (&voice, &glass, 1.0, all, kRate, { 1 }); bool same = true;
        for (auto& b : std::vector<std::vector<int>> { { 17 }, { 64 }, { 480 }, { 512 }, { 1000 }, { 4096 }, { 3, 700, 31, 32, 33, 1 } }) { const auto o = play (&voice, &glass, 1.0, all, kRate, b); same = same && o.l == one.l && o.r == one.r; } check (same, "bit-identical at block sizes 1, 17, 64, 480, 512, 1000, 4096 and mixed");
        for (double sr : { 44100.0, 96000.0 }) { const auto o = play (&voice, nullptr, 1.5, def, sr); const auto y = resampleTo48k (o.l.data(), (int) o.l.size(), sr); check (std::abs (pitchOf (y, 0.4, 1.2) - pitchOf (play (&voice, nullptr, 1.5, def).l, 0.4, 1.2)) < 0.6, text ("same pitch at %.0f Hz", sr)); }
        Noise r; bool fin = true; double top = 0; for (int k = 0; k < 60; ++k) { Settings q; q.hz = (float) (20 * std::exp2 (4.5 + 4.5 * r.u())); q.pos = (float) (0.5 + r.u()); q.tempo = (float) (4 * r.u()); q.balance = (float) (0.5 + 0.7 * r.u()); q.formant = (float) (24 * r.u()); q.track = (float) (0.5 + 0.5 * r.u()); q.width = (float) std::abs (r.u()); q.stretch = (float) (1.07 + 0.23 * r.u()); q.evenOdd = (float) r.u(); q.tilt = (float) (6 * r.u()); q.morph = (float) std::abs (r.u()); q.mode = k % 3; const auto o = play (k & 1 ? &voice : &glass, k & 2 ? &pluck : nullptr, 0.4, q); for (size_t i = 0; i < o.l.size(); ++i) { fin = fin && std::isfinite (o.l[i]) && std::isfinite (o.r[i]); top = std::max (top, (double) std::max (std::abs (o.l[i]), std::abs (o.r[i]))); } }
        check (fin && top < 8.0, text ("60 random settings with extremes: finite, peak %.1f", top));
        const auto hi = play (&voice, nullptr, 1.0, [&] { auto q = def; q.hz = 4000; q.balance = 0; return q; }(), 44100.0); const double k = kRate / 44100.0, under = bandLevel (hi.l, 500 * k, 3000 * k), tone = bandLevel (hi.l, 3900 * k, 4100 * k); check (under < tone - 40, text ("4 kHz note at 44.1 kHz: nothing folds back below it (%.0f dB)", under - tone));
        const auto none = play (nullptr, nullptr, 0.1, def); bool zero = true; for (float v : none.l) zero = zero && v == 0.0f; check (zero, "no sound loaded: silence");
    }
    std::puts ("silence, bad input, storage");
    {
        Noise r; std::vector<float> x ((size_t) (2.5 * kRate)); for (float& v : x) v = (float) (0.0004 * r.n()); x.insert (x.end(), voiceX.begin(), voiceX.end()); for (int i = 0; i < 3 * 48000; ++i) x.push_back ((float) (0.0004 * r.n())); AnalysisInfo i; const auto s = soundOf (x, &i, true);
        check (i.ok && std::abs (i.cutFront - 2.5) < 0.03 && std::abs (i.cutBack - 3.0) < 0.15, text ("2.5 s of silence in front (cut %.2f s) and 3 s behind (cut %.2f s)", i.cutFront, i.cutBack)); check (s.zones[0].distH < 4.5f, text ("and the model is as good as without (%.2f dB)", (double) s.zones[0].distH));
        Model m; std::vector<float> quiet (48000, 0.0f), tiny (100, 0.5f), nan (48000, std::nanf ("")); check (! analyse (quiet.data(), 48000, kRate, m, i) && ! i.error.empty() && ! analyse (tiny.data(), 100, kRate, m, i) && ! analyse (nan.data(), 48000, kRate, m, i) && ! analyse (nullptr, 0, kRate, m, i), "silence, 100 samples, NaN and nothing are refused with a message");
        std::vector<float> chord (voiceX.size()); { const auto a = artVoice (3, 140), b = artVoice (3, 176.4), c = artVoice (3, 209.8); for (size_t k = 0; k < chord.size(); ++k) chord[k] = a[k] + b[k] + c[k]; } soundOf (chord, &i); std::printf ("    [info] chord: distance %.1f dB, confidence %.2f\n", (double) i.distance, (double) i.conf);
        Progress p; p.cancel = true; check (! analyse (voiceX.data(), (int) voiceX.size(), kRate, m, i, {}, &p) && i.cancelled, "the analysis can be cancelled"); std::vector<float> lng; for (int k = 0; k < 5; ++k) lng.insert (lng.end(), voiceX.begin(), voiceX.end()); const auto t0 = std::chrono::steady_clock::now(); const auto big = soundOf (lng, &i); check (std::abs (i.seconds - 10.0) < 0.01, text ("15 s are shortened to %.1f s; analysis took %.1f s", i.seconds, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count()));
        Sound two; two.name = "Fl\xc3\xb6te"; two.zones = { voice.zones[0], glass.zones[0] }; std::vector<uint8_t> b; write (two, b); Sound back; check (read (b.data(), b.size(), back) && back.name == two.name && back.zones.size() == 2 && back.zones[0].harm == two.zones[0].harm && back.zones[1].freeAmp == two.zones[1].freeAmp && back.zones[0].atkH == two.zones[0].atkH && back.zones[1].gain == two.zones[1].gain, text ("written and read back unchanged (%zu bytes in storage, %zu in memory)", b.size(), two.bytes()));
        check (play (&two, nullptr, 0.5, def).l == play (&back, nullptr, 0.5, def).l, "and plays bit-identically"); int accepted = 0; for (int k = 0; k < 400; ++k) { auto c = b; const size_t at = (size_t) (std::abs (r.u()) * (double) (c.size() - 1)); if (k & 1) c.resize (at); else c[at] ^= (uint8_t) (1 << (k / 2 % 8)); Sound o; accepted += read (c.data(), c.size(), o); } check (accepted == 0, "400 damaged or cut blocks: all refused");
    }
    cpuReport (true);
    std::printf ("%s\n", failures == 0 ? "ALL PASSED" : "FAILURES"); return failures == 0 ? 0 : 1;
}
