// Core rebuild (filter v2, second oscillator, Core wavetables, attack, timbre drift): engine-level tests.
//   WTSynthCoreTests            all checks (ctest "core_engine")
//   WTSynthCoreTests measure X  tables for docs/Messung-Kern.md (X = filter, osc2, tables, attack, drift, cpu)
// Every new control is checked 0 against 1 with a minimum difference: a control that cannot be measured is not there.
#include "SynthEngine.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <chrono>
#include <complex>
#include <cstdio>
#include <functional>
#include <random>
#include <string>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846, kFs = 48000.0;
int failures = 0;
void check (bool ok, const std::string& what) { std::printf ("  [%s] %s\n", ok ? "ok" : "FAIL", what.c_str()); if (! ok) ++failures; }
template <typename... A> std::string fmt (const char* f, A... a) { char b[400]; std::snprintf (b, sizeof b, f, a...); return b; }
double dB (double v) { return 20.0 * std::log10 (std::abs (v) + 1.0e-12); }
double hzOf (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }

using Vec = std::vector<float>;
struct Ev { int t; juce::uint8 b[3]; };

// amplitude of one partial, Hann window, samples [from, from + n)
double amp (const Vec& x, double hz, int from, int n, double fs = kFs)
{
    double re = 0, im = 0, sw = 0; const std::complex<double> step = std::polar (1.0, -2.0 * kPi * hz / fs); std::complex<double> z (1.0, 0.0);
    for (int i = 0; i < n; ++i, z *= step) { const double w = (0.5 - 0.5 * std::cos (2.0 * kPi * i / n)) * (double) x[(size_t) (from + i)]; re += w * z.real(); im += w * z.imag(); sw += 0.5 - 0.5 * std::cos (2.0 * kPi * i / n); }
    return 2.0 * std::sqrt (re * re + im * im) / sw;
}
double rms (const Vec& x, int from, int to) { double e = 0; for (int i = from; i < to; ++i) e += (double) x[(size_t) i] * x[(size_t) i]; return std::sqrt (e / (to - from)); }
bool finite (const Vec& x, float lim) { for (float v : x) if (! std::isfinite (v) || std::abs (v) > lim) return false; return true; }

struct Out { Vec l, r; bool operator== (const Out& o) const { return l == o.l && r == o.r; } };
Out render (const wts::Params& p, const std::vector<Ev>& ev, int total, const std::function<int()>& block = [] { return 512; }, double fs = kFs)
{
    auto eng = std::make_unique<wts::SynthEngine>(); eng->setParams (p); eng->prepare (fs);
    Out o; o.l.resize ((size_t) total); o.r.resize ((size_t) total);
    juce::AudioBuffer<float> buf (2, 8192); juce::MidiBuffer midi;
    for (int done = 0; done < total;)
    {
        const int n = std::min (std::min (block(), 8192), total - done);
        buf.clear(); midi.clear();
        for (const auto& e : ev) if (e.t >= done && e.t < done + n) midi.addEvent (e.b, 3, e.t - done);
        eng->setParams (p); eng->render (buf, midi, 0, n);
        for (int i = 0; i < n; ++i) { o.l[(size_t) (done + i)] = buf.getSample (0, i); o.r[(size_t) (done + i)] = buf.getSample (1, i); }
        done += n;
    }
    return o;
}
std::vector<Ev> note (int n, int vel = 100) { return { { 0, { 0x90, (juce::uint8) n, (juce::uint8) vel } } }; }

// plain open saw voice, nothing moving
wts::Params plain()
{
    wts::Params p; p.wtPos = 2.0f / 3.0f; p.cutoffHz = 20000.0f; p.resonance = 0.0f; p.filterEnvOct = 0.0f; p.amp = { 0.002f, 0.3f, 1.0f, 0.1f };
    return p;
}

bool blockInvariant (const wts::Params& p, const std::vector<Ev>& ev, int total)
{
    const auto ref = render (p, ev, total);
    for (int b : { 1, 17, 64, 480, 1000, 4096 }) if (! (render (p, ev, total, [b] { return b; }) == ref)) return false;
    std::mt19937 rng (99);
    return render (p, ev, total, [&] { return 1 + (int) (rng() % 700); }) == ref;
}
// notes with stealing, bend and releases
std::vector<Ev> busy()
{
    std::vector<Ev> e { { 100, { 0x90, 48, 100 } }, { 3000, { 0x90, 60, 90 } }, { 5000, { 0xE0, 0, 0x70 } }, { 7000, { 0x80, 60, 0 } } };
    for (int k = 0; k < 20; ++k) e.push_back ({ 9000 + 37 * k, { 0x90, (juce::uint8) (40 + k), 80 } });
    e.push_back ({ 15000, { 0xB0, 123, 0 } });
    return e;
}

// worst inharmonic bin against the strongest partial (Blackman-Harris, 32768)
double aliasDb (const Vec& o, double f0, double fs = 44100.0, double sub = 1.0)
{
    constexpr int N = 32768; std::vector<float> d ((size_t) N * 2, 0.0f);
    for (int i = 0; i < N; ++i) d[(size_t) i] = o[o.size() - (size_t) N + (size_t) i];
    juce::dsp::WindowingFunction<float> w ((size_t) N, juce::dsp::WindowingFunction<float>::blackmanHarris); w.multiplyWithWindowingTable (d.data(), (size_t) N);
    juce::dsp::FFT fft (15); fft.performFrequencyOnlyForwardTransform (d.data());
    const double bin = fs / N, f = f0 * sub; std::vector<char> harm ((size_t) N / 2, 0);
    for (int k = 1; k * f < fs * 0.5 + 100; ++k) { const int c = (int) std::lround (k * f / bin); for (int j = c - 6; j <= c + 6; ++j) if (j >= 0 && j < N / 2) harm[(size_t) j] = 1; }
    double top = 0, bad = 0;
    for (int j = 12; j < N / 2; ++j) { top = std::max (top, (double) d[(size_t) j]); if (! harm[(size_t) j]) bad = std::max (bad, (double) d[(size_t) j]); }
    return dB (bad / top);
}

// ------------------------------------------------------------------------------------------------ step 1: filter
using F2 = wts::Filter2;
Vec sawVec (double f0, int n, double scale = 1.0)      // band-limited saw at the level of the oscillator (rms 0.5)
{
    Vec x ((size_t) n, 0.0f); const int H = (int) (20000.0 / f0); std::vector<double> acc ((size_t) n, 0.0);
    for (int h = 1; h <= H; ++h) { const double u = kPi * h / (H + 1), a = scale * 0.55 / h * std::sin (u) / u; const std::complex<double> st = std::polar (1.0, 2.0 * kPi * h * f0 / kFs); std::complex<double> z (1, 0); for (int i = 0; i < n; ++i, z *= st) acc[(size_t) i] += a * z.imag(); }
    for (int i = 0; i < n; ++i) x[(size_t) i] = (float) acc[(size_t) i];
    return x;
}
Vec runF2 (F2::Type t, const Vec& x, double hz, double res, double drive, double comp = 0.0)
{
    F2 f; f.setCoefficients (hz, res, drive, kFs, comp); Vec y (x.size());
    for (size_t i = 0; i < x.size(); ++i) y[i] = f.process (t, x[i]);
    return y;
}
struct Curve { double pass, peak; };       // dB against the input: mean of the partials 100..200 Hz, highest partial up to 1.3 kHz
Curve curve (F2::Type t, double res, double scale)
{
    static const Vec full = sawVec (hzOf (24), 96000); Vec x = full; for (auto& v : x) v *= (float) scale;
    const Vec y = runF2 (t, x, 500.0, res, 0.0); const double f0 = hzOf (24); double p = 0, pk = -200; int n = 0;
    for (int h = 1; h <= 40; ++h) { const double g = dB (amp (y, h * f0, 48000, 48000)) - dB (amp (x, h * f0, 48000, 48000)); pk = std::max (pk, g); if (h * f0 > 95 && h * f0 < 205) { p += g; ++n; } }
    return { p / n, pk };
}
struct Harm { double lev, thd, h2, h3; };
Harm harm (F2::Type t, double drive, double a)
{
    Vec s (48000); for (int i = 0; i < 48000; ++i) s[(size_t) i] = (float) (a * std::sin (2.0 * kPi * 110.0 * i / kFs));
    const Vec y = runF2 (t, s, 1000.0, 0.5, drive); double h[8], e = 0; for (int k = 1; k < 8; ++k) { h[k] = amp (y, 110.0 * k, 24000, 24000); if (k > 1) e += h[k] * h[k]; }
    return { dB (h[1]), dB (std::sqrt (e) / h[1]), dB (h[2] / h[1]), dB (h[3] / h[1]) };
}
double driveLevel (F2::Type t, double drive, double scale) { static const Vec x = sawVec (hzOf (36), 48000); Vec z = x; for (auto& v : z) v *= (float) scale; return dB (rms (runF2 (t, z, 2000.0, 0.3, drive), 24000, 48000)); }
double f2Alias (F2::Type t, double drive, int n)
{
    const Vec y = runF2 (t, sawVec (hzOf (n), 48000), 16000.0, 0.3, drive); return aliasDb (y, hzOf (n), kFs);
}
const char* typeName (int t) { static const char* const n[] = { "aus", "Ladder", "Sallen-Key", "Ladder v2", "Sallen-Key v2" }; return n[t]; }

void measureFilter()
{
    std::puts ("Saege C1 (rms 0,5), Cutoff 500 Hz, Drive 0. Durchlass = Mittel der Teiltoene 100-200 Hz, Spitze = lautester Teilton, dB gegen den Eingang; in Klammern linear (1/1000 Pegel).\n");
    std::puts ("| Filter | Res 0 | 0,3 | 0,6 | 0,9 | 1,0 |\n|---|---|---|---|---|---|");
    for (int t = 1; t <= 4; ++t)
    {
        std::string a, b;
        for (double r : { 0.0, 0.3, 0.6, 0.9, 1.0 }) { const auto c = curve ((F2::Type) t, r, 1.0), l = curve ((F2::Type) t, r, 0.001); a += fmt (" %.1f (%.1f) |", c.pass, l.pass); b += fmt (" %.1f (%.1f) |", c.peak, l.peak); }
        std::printf ("| %s Durchlass |%s\n| %s Spitze |%s\n", typeName (t), a.c_str(), typeName (t), b.c_str());
    }
    std::puts ("\nDrive (Resonanz 0,3, Cutoff 2 kHz): Pegel einer Saege C2 in dB gegen Drive 0; Klirr mit Sinus 110 Hz, Spitze 0,5, Cutoff 1 kHz, Resonanz 0,5.\n");
    std::puts ("| Filter | Drive | Pegel | Pegel (halb so laut) | THD | H2 | H3 |\n|---|---|---|---|---|---|---|");
    for (int t = 1; t <= 4; ++t) for (double d : { 0.0, 0.25, 0.5, 0.75, 1.0 })
    { const auto h = harm ((F2::Type) t, d, 0.5); std::printf ("| %s | %.2f | %+.1f | %+.1f | %.0f | %.0f | %.0f |\n", typeName (t), d, driveLevel ((F2::Type) t, d, 1) - driveLevel ((F2::Type) t, 0, 1), driveLevel ((F2::Type) t, d, 0.5) - driveLevel ((F2::Type) t, 0, 0.5), h.thd, h.h2, h.h3); }
    std::puts ("\nAliasing: schlechtester Bin neben den Teiltoenen in dB gegen den staerksten Teilton (Saege, Cutoff 16 kHz, 48 kHz).\n");
    std::puts ("| Filter | Drive | C5 | C6 | C7 |\n|---|---|---|---|---|");
    for (int t = 1; t <= 4; ++t) for (double d : { 0.0, 0.5, 1.0 }) std::printf ("| %s | %.1f | %.0f | %.0f | %.0f |\n", typeName (t), d, f2Alias ((F2::Type) t, d, 72), f2Alias ((F2::Type) t, d, 84), f2Alias ((F2::Type) t, d, 96));
    std::puts ("\nSelbstschwingung (Impuls, Resonanz 1, rms nach 1,5 s):\n");
    std::puts ("| Filter | 60 Hz | 500 Hz | 2 kHz | 8 kHz | 21,6 kHz |\n|---|---|---|---|---|---|");
    for (int t = 3; t <= 4; ++t) { Vec x (96000, 0.0f); x[0] = 1.0f; std::string s; for (double hz : { 60.0, 500.0, 2000.0, 8000.0, 21600.0 }) s += fmt (" %.2f |", rms (runF2 ((F2::Type) t, x, hz, 1.0, 0.0), 72000, 96000)); std::printf ("| %s |%s\n", typeName (t), s.c_str()); }
    std::puts ("\nFilter 1, svf_res_comp: Pegel (rms) einer Saege C2, Cutoff 400 Hz, in dB gegen Resonanz 0.\n\n| svf_res_comp | Res 0,3 | 0,6 | 0,9 |\n|---|---|---|---|");
    for (float c : { 0.0f, 0.5f, 1.0f })
    {
        auto p = plain(); p.cutoffHz = 400.0f; p.svfResComp = c; const double ref = rms (render (p, note (36), 48000).l, 24000, 48000); std::string s;
        for (float q : { 0.3f, 0.6f, 0.9f }) { p.resonance = q; s += fmt (" %+.1f |", dB (rms (render (p, note (36), 48000).l, 24000, 48000) / ref)); }
        std::printf ("| %.1f |%s\n", c, s.c_str());
    }
}

void testFilter()
{
    std::puts ("step 1: filter v2");
    double gap = 0; for (double r : { 0.0, 0.3, 0.6, 0.9, 1.0 }) gap = std::max (gap, curve (F2::LadderV2, r, 0.001).pass - curve (F2::LadderV2, r, 1.0).pass);
    check (gap <= 1.0, fmt ("ladder v2: passband at normal level at most 1 dB below the linear filter (worst %.2f dB)", gap));
    { const auto c = curve (F2::LadderV2, 1.0, 1.0), o = curve (F2::Ladder, 1.0, 1.0); check (c.peak - c.pass >= 22.0, fmt ("ladder v2, resonance 1: peak %.1f dB above the passband (type 1: %.1f)", c.peak - c.pass, o.peak - o.pass)); }
    { const auto c = curve (F2::SallenKeyV2, 1.0, 1.0), n = curve (F2::SallenKeyV2, 0.9, 1.0), o = curve (F2::SallenKey, 1.0, 1.0); check (c.peak >= 22.0 && n.peak >= 12.0, fmt ("Sallen-Key v2: peak %.1f dB at resonance 1, %.1f dB at 0.9 (type 2: %.1f at 1)", c.peak, n.peak, o.peak)); }
    for (auto t : { F2::LadderV2, F2::SallenKeyV2 })
    {
        const std::string n = t == F2::LadderV2 ? "ladder v2" : "Sallen-Key v2";
        // a static curve cannot hold two input levels at once: the match is made for the normal oscillator level (span 2 dB = +-1 dB), a signal half as loud may rise a little more
        double span[2]; int k = 0;
        for (double s : { 1.0, 0.5 }) { double lo = 0, hi = 0; for (double d : { 0.25, 0.5, 0.75, 1.0 }) { const double v = driveLevel (t, d, s) - driveLevel (t, 0.0, s); lo = std::min (lo, v); hi = std::max (hi, v); } span[k++] = hi - lo; }
        check (span[0] <= 2.0 && span[1] <= 3.0, n + fmt (": drive 0..1 moves the level by %.1f dB in total (%.1f dB with half the input)", span[0], span[1]));
        const auto h0 = harm (t, 0.0, 0.5), h5 = harm (t, 0.5, 0.5), h1 = harm (t, 1.0, 0.5);
        check (h1.thd - h0.thd >= 15.0, n + fmt (": drive 0 against 1: distortion %.0f -> %.0f dB", h0.thd, h1.thd));
        if (t == F2::SallenKeyV2) check (h5.h2 >= -35.0, n + fmt (": second harmonic %.0f dB at drive 0.5", h5.h2));
        const double a5 = f2Alias (t, 1.0, 72), a6 = f2Alias (t, 1.0, 84), old5 = f2Alias (t == F2::LadderV2 ? F2::Ladder : F2::SallenKey, 1.0, 72);
        check (a5 <= -47.0 && a5 <= old5 - 8.0, n + fmt (": aliasing at drive 1: C5 %.0f, C6 %.0f dB (old type C5 %.0f)", a5, a6, old5));
        std::mt19937 g (1); std::uniform_real_distribution<float> u (-1, 1); double mx = 0; bool ok = true;
        for (float a : { 1.0f, 4.0f }) for (double hz : { 20.0, 500.0, 5000.0, 21600.0, 30000.0 }) for (double r : { 0.0, 0.9, 1.0 }) for (double d : { 0.0, 1.0 })
        { Vec x (24000); for (auto& v : x) v = a * u (g); const Vec y = runF2 (t, x, hz, r, d, 1.0); ok = ok && finite (y, 20.0f); for (float v : y) mx = std::max (mx, (double) std::abs (v)); }
        check (ok, n + fmt (": stable with noise at 20 Hz .. 0.45 fs, resonance and drive up to 1 (highest %.1f)", mx));
        Vec x (72000, 0.0f); x[0] = 1.0f; double osc = 1e9; for (double hz : { 500.0, 2000.0, 21600.0 }) osc = std::min (osc, rms (runF2 (t, x, hz, 1.0, 0.0), 60000, 72000));
        check (osc > 0.05, n + fmt (": self-oscillates at resonance 1 (rms at least %.2f)", osc));
        auto p = plain(); p.f2Type = (int) t; p.f2Hz = 900.0f; p.f2Res = 0.7f; p.f2Drive = 0.6f; p.f2EnvOct = 2.0f; p.unison = 3; p.detuneCents = 12.0f; p.stereoSpread = 0.7f; p.svfResComp = 0.2f; p.resonance = 0.4f;
        const auto o = render (p, busy(), 24000); check (finite (o.l, 4.0f) && blockInvariant (p, busy(), 24000), n + " in the voice: finite, bit-identical at all block sizes");
    }
    {
        auto p = plain(); p.cutoffHz = 400.0f; p.resonance = 0.9f; p.svfResComp = 0.0f; const double a = rms (render (p, note (36), 48000).l, 24000, 48000);
        p.svfResComp = 1.0f; const double b = rms (render (p, note (36), 48000).l, 24000, 48000);
        check (dB (a / b) >= 6.0, fmt ("svf_res_comp 0 against 1 at resonance 0.9: %.1f dB", dB (a / b)));
    }
}

// ------------------------------------------------------------------------------------------------ step 2: oscillator 2
wts::Params osc2 (int route, float level, float semi, bool pulse = true)
{
    auto p = plain(); p.osc2Route = route; p.osc2Level = level; p.osc2Semi = semi; p.osc2Pulse = pulse; return p;
}
const char* const kRoutes[4] = { "Mix", "PM", "Ring", "Sync" };
double o2Alias (wts::Params p, int n, double sub) { return aliasDb (render (p, note (n, 127), 32768 + 8192, [] { return 512; }, 44100.0).l, hzOf (n), 44100.0, sub); }
// rms of the difference against the rms of a, in dB (0 = as different as the signal is loud)
double diffDb (const Vec& a, const Vec& b, int from) { double d = 0, e = 0; for (size_t i = (size_t) from; i < a.size(); ++i) { d += ((double) a[i] - b[i]) * ((double) a[i] - b[i]); e += (double) a[i] * a[i]; } return 10.0 * std::log10 (d / e + 1e-30); }
// partial levels 1..n of a held note, 0.5 s window
std::vector<double> partials (const Vec& x, double f0, int n, int from, int len = 24000) { std::vector<double> v; for (int h = 1; h <= n; ++h) v.push_back (dB (amp (x, h * f0, from, len))); return v; }
double partialChange (const std::vector<double>& a, const std::vector<double>& b, double floorDb = -60.0)      // mean level difference of the partials (each one counted from floorDb below the strongest)
{
    double ma = -300, mb = -300, d = 0; for (double v : a) ma = std::max (ma, v); for (double v : b) mb = std::max (mb, v);
    for (size_t i = 0; i < a.size(); ++i) d += std::abs (std::max (a[i], ma + floorDb) - std::max (b[i], mb + floorDb)); return d / (double) a.size();
}

double cpuMs (const wts::Params& p, int notes)       // engine only, block 512, ms per second of audio, best of 3
{
    double best = 1e9;
    for (int run = 0; run < 3; ++run)
    {
        auto eng = std::make_unique<wts::SynthEngine>(); eng->setParams (p); eng->prepare (kFs);
        juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; Vec sub (512);
        for (int k = 0; k < notes; ++k) { const juce::uint8 on[3] = { 0x90, (juce::uint8) (36 + 2 * k), 100 }; midi.addEvent (on, 3, k); }
        const int blocks = (int) (1.5 * kFs / 512); const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < blocks; ++i) { buf.clear(); eng->setParams (p); eng->render (buf, midi, 0, 512, sub.data()); midi.clear(); }
        best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / (blocks * 512.0 / kFs));
    }
    return best * 1000.0;
}

void measureOsc2()
{
    std::puts ("Aliasing: schlechtester Bin neben den Teiltoenen in dB gegen den staerksten (44,1 kHz, Osz. 1 = Saege, Filter offen, Osz. 2 = Puls 50 %, Level 1).\n");
    std::puts ("| Weg | Osz. 2 | osc_os | C4 | C5 | C6 |\n|---|---|---|---|---|---|");
    struct C { int route; float semi; double sub; const char* n; bool pulse; float pos; };
    for (const C c : { C { 0, 12, 1, "Puls +12", true, 2.0f / 3.0f }, C { 1, 0, 1, "Sinus 0", false, 0.0f }, C { 1, 12, 1, "Sinus +12", false, 0.0f }, C { 1, 0, 1, "Puls 0", true, 2.0f / 3.0f }, C { 2, 12, 1, "Sinus +12", false, 0.0f }, C { 2, 12, 1, "Puls +12", true, 2.0f / 3.0f }, C { 3, 7, 1, "Puls +7", true, 2.0f / 3.0f }, C { 3, 7, 1, "Saege +7", false, 2.0f / 3.0f } })
        for (int os = 0; os < 2; ++os)
        {
            if (c.route == 0 && os == 1) continue;
            auto p = osc2 (c.route, 1.0f, c.semi, c.pulse); p.osc2Pos = c.pos; p.oscOs = os == 1; std::string s;
            for (int n : { 60, 72, 84 }) s += fmt (" %.0f |", o2Alias (p, n, c.sub));
            std::printf ("| %s | %s | %s |%s\n", kRoutes[c.route], c.n, c.route == 0 ? "-" : (os ? "2x" : "aus"), s.c_str());
        }
    std::puts ("\nCPU (nur Motor, 16 Stimmen, ms je s Audio, bester von 3; Richtwert dieses Containers).\n\n| Unisono | ohne | Mix | PM | Ring | Sync |\n|---|---|---|---|---|---|");
    for (int u : { 1, 7 }) { std::string s; for (int r = -1; r < 4; ++r) { auto p = osc2 (std::max (r, 0), r < 0 ? 0.0f : 0.7f, 7.0f); p.unison = u; p.detuneCents = 15.0f; s += fmt (" %.0f |", cpuMs (p, 16)); } std::printf ("| %d |%s\n", u, s.c_str()); }
}

void testOsc2()
{
    std::puts ("step 2: oscillator 2");
    {
        auto p = plain(); p.unison = 3; p.detuneCents = 12.0f; p.stereoSpread = 0.6f; p.warpAmt = 0.3f; const auto ref = render (p, busy(), 24000);
        p.osc2Semi = 7.0f; p.osc2Fine = 8.0f; p.osc2Pos = 0.2f; p.osc2Pw = 0.2f; p.osc2Phase = 0.4f; bool same = true;
        for (int r = 0; r < 4; ++r) { p.osc2Route = r; same = same && render (p, busy(), 24000) == ref; }
        check (same, "level 0: bit-identical on every route, whatever the other settings are");
    }
    for (int r = 0; r < 4; ++r)
    {
        const auto a = render (osc2 (r, 0.0f, 7.0f), note (48), 48000).l, b = render (osc2 (r, 1.0f, 7.0f), note (48), 48000).l;
        const double d = diffDb (a, b, 4800);
        check (d > -10.0 && finite (b, 4.0f), std::string (kRoutes[r]) + fmt (": osc2_level 0 against 1 changes the signal by %.1f dB re itself (level %+.1f dB)", d, dB (rms (b, 4800, 48000) / rms (a, 4800, 48000))));
        auto p = osc2 (r, 0.8f, 7.0f); p.unison = 3; p.detuneCents = 14.0f; p.stereoSpread = 0.7f; p.osc2Fine = 6.0f; p.driftCents = 5.0f; p.driftMode = 1; p.cutoffHz = 3000.0f;
        p.slots[0] = { 3, 22, 0, 0.3f }; p.slots[1] = { 2, 23, 0, 0.4f }; p.slots[2] = { 4, 24, 0, 0.5f }; p.slots[3] = { 3, 25, 0, 0.7f }; p.lfoHz = 5.0f;
        check (blockInvariant (p, busy(), 24000), std::string (kRoutes[r]) + ": with unison, drift, all four matrix targets and stealing bit-identical at all block sizes");
    }
    {   // pitch: oscillator 2 alone audible as the partial that oscillator 1 does not have
        auto p = osc2 (0, 1.0f, 7.0f, false); p.wtPos = 0.0f; p.osc2Pos = 0.0f; const double f = hzOf (57);
        const auto o = render (p, note (57), 72000).l; const double at7 = dB (amp (o, f * std::pow (2.0, 7.0 / 12.0), 24000, 48000) / amp (o, f, 24000, 48000));
        p.osc2Fine = 50.0f; const auto o2 = render (p, note (57), 72000).l; const double off = dB (amp (o2, f * std::pow (2.0, 7.5 / 12.0), 24000, 48000) / amp (o2, f, 24000, 48000));
        check (std::abs (at7) < 0.5 && std::abs (off) < 0.5, fmt ("two sines: +7 semitones sits at the fifth, level %.2f dB re oscillator 1; +50 ct moves it by 50 ct (%.2f dB)", at7, off));
    }
    {   // each remaining control 0 against 1 (or its two ends): mean change of the partial levels 1..16
        auto spec = [] (const std::function<void (wts::Params&)>& f) { auto p = plain(); p.osc2Level = 1.0f; f (p); return partials (render (p, note (48), 48000).l, hzOf (48), 16, 24000); };
        const double pos = partialChange (spec ([] (auto& p) { p.osc2Pulse = false; p.osc2Pos = 0.0f; }), spec ([] (auto& p) { p.osc2Pulse = false; p.osc2Pos = 1.0f; }));
        const double pw = partialChange (spec ([] (auto& p) { p.wtPos = 0.0f; p.osc2Pw = 0.05f; }), spec ([] (auto& p) { p.wtPos = 0.0f; p.osc2Pw = 0.5f; }));
        const double ph = partialChange (spec ([] (auto& p) { p.osc2Pulse = false; p.osc2Phase = 0.0f; }), spec ([] (auto& p) { p.osc2Pulse = false; p.osc2Phase = 0.5f; }));
        check (pos > 1.0, fmt ("osc2_pos 0 against 1: partials change by %.1f dB on average", pos));
        check (pw > 3.0, fmt ("osc2_pw 5 %% against 50 %%: partials change by %.1f dB on average", pw));
        check (ph > 3.0, fmt ("osc2_phase 0 against 180 degrees: partials change by %.1f dB on average", ph));
        // matrix targets 22..25 from the mod wheel (source 8)
        for (int t = 22; t < 26; ++t)
        {
            auto p = plain(); p.osc2Level = t == 22 ? 0.0f : 0.8f; p.osc2Pos = 0.3f; p.osc2Pulse = t == 25; p.osc2Pos = t == 25 ? 0.667f : 0.3f; p.slots[0] = { 8, t, 0, 0.9f };
            auto e = note (48); const auto a = render (p, e, 36000).l; e.insert (e.begin(), Ev { 0, { 0xB0, 1, 127 } }); const auto b = render (p, e, 36000).l;
            check (diffDb (a, b, 12000) > -20.0, fmt ("matrix target %d (oscillator 2 %s): wheel 0 against 1 changes the signal by %.1f dB re itself", t, t == 22 ? "level" : t == 23 ? "pitch" : t == 24 ? "position" : "pulse width", diffDb (a, b, 12000)));
        }
    }
    for (int n : { 72, 84 })
    {
        auto p = osc2 (0, 1.0f, 12.0f); p.osc2Pw = 0.3f; const double a = o2Alias (p, n, 1.0), one = o2Alias (plain(), n, 1.0);
        check (a <= -80.0, fmt ("pulse from two saw reads, note %d + 12: worst inharmonic bin %.0f dB (oscillator 1 alone %.0f)", n, a, one));
    }
    { const double a = o2Alias (osc2 (3, 1.0f, 7.0f, false), 72, 1.0); check (a <= -45.0, fmt ("sync route at C5: worst inharmonic bin %.0f dB", a)); }
}

} // namespace

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    if (argc > 2 && std::string (argv[1]) == "measure")
    {
        const std::string w = argv[2];
        if (w == "filter") measureFilter();
        if (w == "osc2") measureOsc2();
        return 0;
    }
    testFilter();
    testOsc2();
    std::printf (failures ? "FAILED (%d)\n" : "ALL PASSED\n", failures);
    return failures ? 1 : 0;
}
