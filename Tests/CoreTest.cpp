// Core rebuild (filter v2, second oscillator, Core wavetables, attack, timbre drift): engine-level tests.
//   WTSynthCoreTests            all checks
//   WTSynthCoreTests part X     one part of them, side by side in ctest ("core_X"); X is a name from main()
//   WTSynthCoreTests except X,Y all parts but these (ctest "core_rest": a new part runs there without being entered anywhere)
//   WTSynthCoreTests measure X  tables for docs/Messung-Kern.md (X = filter, osc2, tables, attack, drift, cpu)
// Every new control is checked 0 against 1 with a minimum difference: a control that cannot be measured is not there.
#include "SynthEngine.h"
#include "WtGen.h"
#include "Fft.h"
#include "ArtSignals.h"
#include "Reverb2.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <functional>
#include <random>
#include <string>
#include <vector>

// counts the heap calls while the engine renders (the audio thread must not allocate)
#if defined(__GNUC__) && ! defined(__clang__)
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
static bool counting = false; static long long heapCalls = 0, heapInRender = 0;
void* operator new (std::size_t n) { if (counting) ++heapCalls; if (void* q = std::malloc (n > 0 ? n : 1)) return q; throw std::bad_alloc(); }
void operator delete (void* q) noexcept { if (counting && q != nullptr) ++heapCalls; std::free (q); }
void operator delete (void* q, std::size_t) noexcept { if (counting && q != nullptr) ++heapCalls; std::free (q); }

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
Out render (const wts::Params& p, const std::vector<Ev>& ev, int total, const std::function<int()>& block = [] { return 512; }, double fs = kFs, const std::function<void (wts::SynthEngine&)>& setup = {}, const std::function<void (wts::SynthEngine&, int)>& before = {})
{
    auto eng = std::make_unique<wts::SynthEngine>(); if (setup) setup (*eng); eng->setParams (p); eng->prepare (fs);
    Out o; o.l.resize ((size_t) total); o.r.resize ((size_t) total);
    juce::AudioBuffer<float> buf (2, 8192); juce::MidiBuffer midi;
    for (int done = 0; done < total;)
    {
        const int n = std::min (std::min (block(), 8192), total - done);
        buf.clear(); midi.clear();
        for (const auto& e : ev) if (e.t >= done && e.t < done + n) midi.addEvent (e.b, 3, e.t - done);
        const long long heap = heapCalls; counting = true;
        eng->setParams (p); if (before) before (*eng, done);
        eng->render (buf, midi, 0, n); counting = false; heapInRender += heapCalls - heap;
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

// Level of a held classic saw through filter 2 against the resonance: rms and highest sample from 0.5 s on, dBFS of the engine output (one voice, no limiter).
struct ResLevel { double rms, peak; };
ResLevel resLevel (F2::Type t, int nr, float hz, float drive, float res, float comp = 0.0f)
{
    auto p = plain(); p.f2Type = (int) t; p.f2Hz = hz; p.f2Res = res; p.f2Drive = drive; p.f2Comp = comp; p.f2EnvOct = 0.0f; const auto o = render (p, note (nr), 48000).l;
    double pk = 0; for (int i = 24000; i < 48000; ++i) pk = std::max (pk, (double) std::abs (o[(size_t) i])); return { dB (rms (o, 24000, 48000)), dB (pk) };
}
const float kResHz[] { 200.0f, 400.0f, 800.0f, 1500.0f, 3000.0f, 5000.0f, 8000.0f };
double resRise (F2::Type t, int nr, float hz, float drive, float comp = 0.0f)      // highest rise of the level anywhere above resonance 0.9
{
    const double b = resLevel (t, nr, hz, drive, 0.9f, comp).rms; double up = -99; for (float r : { 0.93f, 0.96f, 0.98f, 1.0f }) up = std::max (up, resLevel (t, nr, hz, drive, r, comp).rms - b); return up;
}
void scanResonance (F2::Type t, float comp)                                         // fine grid, one line
{
    double w = -99, below = -99; int na = 0, nb = 0; std::string at;         // below the note only the oscillation is left: there the absolute level counts
    for (float d : { 0.0f, 0.5f, 1.0f }) for (int nr : { 31, 36, 43, 48, 55, 60, 72 }) for (int k = 0; k <= 16; ++k) { const float hz = 200.0f * std::exp2 ((float) k * 5.3219f / 16.0f); if (hz < hzOf (nr)) { below = std::max (below, resLevel (t, nr, hz, d, 1.0f, comp).rms); ++nb; continue; } ++na; const double u = resRise (t, nr, hz, d, comp); if (u > w) { w = u; at = fmt ("Drive %.1f, Note %d, %.0f Hz", d, nr, hz); } }
    std::printf ("Typ %d, ladder_comp %.2f: hoechster Anstieg von Resonanz 0,9 bis 1,0 ueber %d Faelle (Cutoff ab dem Grundton) %.1f dB (%s); Cutoff unter dem Grundton (%d Faelle): Pegel bei 1,0 hoechstens %.1f dBFS, offenes Filter %.1f\n", (int) t, comp, na, w, at.c_str(), nb, below, resLevel (t, 48, 16000.0f, 0.0f, 0.0f, comp).rms);
}
void measureResonance()
{
    std::puts ("| Typ | Drive | Note | Cutoff | Pegel Res 0,6 | 0,8 | 0,9 | 0,95 | 1,0 | hoechster Anstieg ab 0,9 | Spitze 1,0 dBFS |\n|---|---|---|---|---|---|---|---|---|---|---|");
    for (auto t : { F2::LadderV2, F2::SallenKeyV2 }) for (float d : { 0.0f, 0.5f, 1.0f }) for (int nr : { 36, 48, 60 }) for (float hz : kResHz)
    {
        const double b = resLevel (t, nr, hz, d, 0.9f).rms; double up = 0; for (float r : { 0.92f, 0.94f, 0.95f, 0.96f, 0.98f, 1.0f }) up = std::max (up, resLevel (t, nr, hz, d, r).rms - b); const auto top = resLevel (t, nr, hz, d, 1.0f);
        std::printf ("| %s | %.1f | %d | %.0f | %.1f | %.1f | %.1f | %.1f | %.1f | %.1f | %.1f |\n", t == F2::LadderV2 ? "Ladder v2" : "Sallen-Key v2", d, nr, hz, resLevel (t, nr, hz, d, 0.6f).rms, resLevel (t, nr, hz, d, 0.8f).rms, b, resLevel (t, nr, hz, d, 0.95f).rms, top.rms, up, top.peak);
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
        double rise = -99, top = -99; for (float d : { 0.0f, 0.5f, 1.0f }) for (float hz : kResHz) { rise = std::max (rise, resRise (t, 48, hz, d)); top = std::max (top, resLevel (t, 48, hz, d, 1.0f).peak); }
        check (rise <= 4.0 && top <= -5.0, n + fmt (": from resonance 0.9 to 1 the level rises by at most %.1f dB (200 Hz .. 8 kHz, drive 0/0.5/1), highest sample %.1f dBFS", rise, top));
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

double cpuMs (const wts::Params& p, int notes)       // engine only, block 512, ms per second of audio, best of 5
{
    double best = 1e9;
    for (int run = 0; run < 5; ++run)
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
    std::puts ("\nCPU (nur Motor, 16 Stimmen, ms je s Audio, bester von 5; Richtwert dieses Containers).\n\n| Unisono | ohne | Mix | PM | Ring | Sync |\n|---|---|---|---|---|---|");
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

// ------------------------------------------------------------------------------------------------ step 3: bank Core
using Cx = std::complex<double>;
struct TableStats { std::vector<std::vector<double>> lev; std::vector<double> rms, peak; double way = 0, path = 0, step = 0, worstFade = 0, peakAll = 0; int stepAt = 0, frames = 0; };
double levelDist (const std::vector<double>& a, const std::vector<double>& b) { double d = 0; for (size_t i = 0; i < a.size(); ++i) d += std::abs (a[i] - b[i]); return d / (double) a.size(); }
TableStats statsOf (const wts::WavetableSet& w)
{
    TableStats s; s.frames = w.numFrames; constexpr int N = 2048; std::vector<std::vector<Cx>> sp;
    for (int f = 0; f < w.numFrames; ++f)
    {
        std::vector<Cx> a (N); double e = 0, pk = 0; const float* t = w.table (f, 0);
        for (int n = 0; n < N; ++n) { a[(size_t) n] = { (double) t[n], 0.0 }; e += (double) t[n] * t[n]; pk = std::max (pk, (double) std::abs (t[n])); }
        wts::fft (a, false); for (auto& c : a) c /= N / 2.0;
        s.rms.push_back (std::sqrt (e / N)); s.peak.push_back (pk);
        for (int l = 0; l < wts::WavetableSet::kNumLevels; ++l) { const float* q = w.table (f, l); for (int n = 0; n < N; ++n) s.peakAll = std::max (s.peakAll, (double) std::abs (q[n])); }
        double hi = 0; for (int h = 1; h < 1024; ++h) hi = std::max (hi, std::abs (a[(size_t) h]));
        std::vector<double> lv; for (int h = 1; h <= 64; ++h) lv.push_back (std::max (dB (std::abs (a[(size_t) h])), dB (hi) - 80.0) - dB (s.rms.back()));     // partials 1..64 re the frame's RMS, floor 80 dB below the strongest
        s.lev.push_back (lv); sp.push_back (a);
        if (f == 0) continue;
        const double d = levelDist (s.lev[(size_t) f], s.lev[(size_t) f - 1]); s.path += d; if (d > s.step) { s.step = d; s.stepAt = f; }
        // crossfade: how far does a partial that is above -40 dB in both frames sink below the level a phase-true fade would give it?
        const auto& b = sp[(size_t) f - 1]; double hb = 0; for (int h = 1; h < 1024; ++h) hb = std::max (hb, std::abs (b[(size_t) h]));
        for (int h = 1; h < 1024; ++h)
        {
            const Cx x = b[(size_t) h], y = a[(size_t) h]; if (std::abs (x) < 0.01 * hb || std::abs (y) < 0.01 * hi) continue;
            for (double m : { 0.25, 0.5, 0.75 }) s.worstFade = std::min (s.worstFade, dB (std::abs (x * (1 - m) + y * m)) - dB (std::abs (x) * (1 - m) + std::abs (y) * m));
        }
    }
    s.way = levelDist (s.lev.front(), s.lev.back()); return s;
}
double pairDist (const TableStats& a, const TableStats& b)       // as in docs/Messung-Herz.md: every 4th frame, mean distance to the nearest frame of the other table, mean of both directions
{
    auto one = [] (const TableStats& x, const TableStats& y) { double s = 0; int n = 0; const size_t dx = x.lev.size() > 4 ? 4 : 1, dy = y.lev.size() > 4 ? 4 : 1; for (size_t i = 0; i < x.lev.size(); i += dx, ++n) { double m = 1e9; for (size_t j = 0; j < y.lev.size(); j += dy) m = std::min (m, levelDist (x.lev[i], y.lev[j])); s += m; } return s / n; };
    return 0.5 * (one (a, b) + one (b, a));
}
wts::WavetableSet coreSet (int i) { std::vector<float> fr; const int n = wts::wtgen::generateCore (i, fr); wts::WavetableSet w (false); w.buildFromFrames (fr.data(), n, true); return w; }
std::vector<TableStats> allCore() { std::vector<TableStats> v; for (int i = 0; i < wts::wtgen::kNumCore; ++i) v.push_back (statsOf (coreSet (i))); return v; }

void measureTables()
{
    using namespace wts::wtgen;
    const auto st = allCore(); double crest;
    std::puts ("| Nr. | Tabelle | Frames | Weg (dB) | Summe aller Schritte (dB) | groesster Schritt (dB) | bei Frame | Crest min-max (dB) | RMS min-max | Ueberblendung, tiefste Senke (dB) | naechste Tabelle | Paarabstand (dB) |\n|---|---|---|---|---|---|---|---|---|---|---|---|");
    for (int i = 0; i < kNumCore; ++i)
    {
        const auto& s = st[(size_t) i]; double cl = 99, ch = 0; for (size_t f = 0; f < s.rms.size(); ++f) { crest = dB (s.peak[f] / s.rms[f]); cl = std::min (cl, crest); ch = std::max (ch, crest); }
        double bd = 1e9; int bi = 0; for (int j = 0; j < kNumCore; ++j) if (j != i) { const double d = pairDist (s, st[(size_t) j]); if (d < bd) { bd = d; bi = j; } }
        std::printf ("| %d | %s | %d | %.1f | %.0f | %.1f | %d | %.1f-%.1f | %.2f-%.2f | %.1f | %s | %.1f |\n", i, coreName (i), s.frames, s.way, s.path, s.step, s.stepAt, cl, ch, *std::min_element (s.rms.begin(), s.rms.end()), *std::max_element (s.rms.begin(), s.rms.end()), s.worstFade, coreName (bi), bd);
    }
}

void testTables()
{
    using namespace wts::wtgen;
    std::puts ("step 3: bank Core");
    const auto st = allCore();
    bool same = true, lv = true, pk = true; double lowest = 1, fade = 0, stepMax = 0, pair = 1e9; std::string lowName, fadeName, stepName, pairName;
    for (int i = 0; i < kNumCore; ++i)
    {
        const auto& s = st[(size_t) i]; std::vector<float> a, b; generateCore (i, a); generateCore (i, b); same = same && a == b;
        pk = pk && s.peakAll <= 1.0;
        const bool byDesign = i == 12;      // Phase Dispersed Saw: one saw spectrum, the peak is the point of the table
        for (size_t f = 0; f < s.rms.size(); ++f)
        {
            lv = lv && s.rms[f] <= 0.5005 && (s.rms[f] >= 0.4995 || s.peak[f] >= 0.85);      // RMS 0.50, or the peak limit is what holds it back
            if (! byDesign && s.rms[f] < lowest) { lowest = s.rms[f]; lowName = coreName (i); }
        }
        if (s.worstFade < fade) { fade = s.worstFade; fadeName = coreName (i); }
        if (i > 0 && s.step > stepMax) { stepMax = s.step; stepName = coreName (i); }
        for (int j = 0; j < i; ++j) { const double d = pairDist (s, st[(size_t) j]); if (d < pair) { pair = d; pairName = std::string (coreName (j)) + " / " + coreName (i); } }
    }
    check (same, "deterministic");
    double top = 0; for (auto& s : st) top = std::max (top, s.peakAll);
    check (pk, fmt ("peak at most 1.0 in every frame and at every mip level (highest %.3f)", top));
    check (lv && lowest >= 0.42, fmt ("every frame at RMS 0.50 unless the peak limit holds it back (lowest %.2f: %s)", lowest, lowName.c_str()));
    check (dB (st[12].peak[0] / st[12].rms[0]) - dB (st[12].peak[31] / st[12].rms[31]) >= 5.0 && st[12].way < 0.5, fmt ("Phase Dispersed Saw: crest %.1f dB at the start, %.1f in the middle, partial levels move %.2f dB", dB (st[12].peak[0] / st[12].rms[0]), dB (st[12].peak[31] / st[12].rms[31]), st[12].way));
    check (fade >= -3.0, fmt ("no crossfade between neighbours lowers a partial by more than 3 dB (worst %.1f dB: %s)", fade, fadeName.c_str()));
    check (pair >= 3.0, fmt ("no twins: closest pair %.1f dB (%s)", pair, pairName.c_str()));
    check (stepMax <= 10.0, fmt ("largest step between neighbours %.1f dB (%s)", stepMax, stepName.c_str()));
    auto put = [] (wts::SynthEngine& e, int i) { std::vector<float> fr; const int n = generateCore (i, fr); e.spareWavetables().buildFromFrames (fr.data(), n, true); e.publishSpareWavetables(); };
    double least = 1e9, aliasMax = -300; std::string leastName, aliasName;
    for (int i = 0; i < kNumCore; ++i)
    {
        auto run = [&] (float pos, int n, double fs, int total) { auto p = plain(); p.wtPos = pos; return render (p, note (n), total, [] { return 512; }, fs, [&] (wts::SynthEngine& e) { put (e, i); }).l; };
        if (i != 12) { const double d = partialChange (partials (run (0.0f, 48, kFs, 24000), hzOf (48), 24, 8000, 12000), partials (run (1.0f, 48, kFs, 24000), hzOf (48), 24, 8000, 12000)); if (d < least) { least = d; leastName = coreName (i); } }
        const double a = aliasDb (run (0.5f, 84, 44100.0, 32768 + 8192), hzOf (84), 44100.0, 1.0); if (a > aliasMax) { aliasMax = a; aliasName = coreName (i); }
    }
    check (least >= 4.0, fmt ("position 0 against 1 through the engine: partials change by at least %.1f dB on average (%s)", least, leastName.c_str()));
    check (aliasMax <= -80.0, fmt ("C6 through the engine: worst inharmonic bin of all tables %.0f dB (%s)", aliasMax, aliasName.c_str()));
}

// ------------------------------------------------------------------------------------------------ step 4: attack
wts::Params snap (float atk, int step) { auto p = plain(); p.cutoffHz = 100.0f; p.resonance = 0.4f; p.filterEnvOct = 5.0f; p.amp = { 0.0005f, 0.3f, 1.0f, 0.1f }; p.flt = { atk, 0.3f, 0.2f, 0.1f }; p.fltEnvStep = step; return p; }
double errDb (const Vec& a, const Vec& ref, int from, int to) { double d = 0, e = 0; for (int i = from; i < to; ++i) { d += ((double) a[(size_t) i] - ref[(size_t) i]) * ((double) a[(size_t) i] - ref[(size_t) i]); e += (double) ref[(size_t) i] * ref[(size_t) i]; } return 10.0 * std::log10 (d / e + 1e-30); }
double halfTime (const Vec& x, double part)       // ms until the running peak of the difference signal (brightness) reaches `part` of its maximum in the first 30 ms
{
    double top = 0; for (int i = 1; i < 1440; ++i) top = std::max (top, (double) std::abs (x[(size_t) i] - x[(size_t) i - 1]));
    for (int i = 1; i < 1440; ++i) if (std::abs (x[(size_t) i] - x[(size_t) i - 1]) >= part * top) return i / 48.0; return 30.0;
}
double centroid (const Vec& x, int from, int n) { std::vector<Cx> a (2048, Cx (0, 0)); for (int i = 0; i < n; ++i) a[(size_t) i] = { x[(size_t) (from + i)] * (0.5 - 0.5 * std::cos (2 * kPi * i / n)), 0.0 }; wts::fft (a, false); double s = 0, w = 0; for (int k = 1; k < 1024; ++k) { const double m = std::norm (a[(size_t) k]); s += m; w += m * k * kFs / 2048; } return s > 0 ? w / s : 0; }

// time in ms until the level (rms over one period) has fallen by `down` dB from the start of the decay
double fallTime (float shape, double down)
{
    auto p = plain(); p.wtPos = 0.0f; p.amp = { 0.0005f, 0.4f, 0.0f, 0.1f }; p.envDecayShape = shape; const auto o = render (p, note (81), 24000).l; const int per = 55; double top = 0;
    for (int i = 0; i + per < 24000; i += per / 5) { const double e = rms (o, i, i + per); top = std::max (top, e); if (e < top * std::pow (10.0, -down / 20.0)) return i / 48.0; } return 500.0;
}
// mean correlation of the first 10 ms between notes that are struck again and again (the attack transient)
double repeatCorr (int mode, int unison = 1)
{
    auto p = plain(); p.phaseMode = mode; p.unison = unison; p.detuneCents = 0.0f; p.amp.release = 0.005f; std::vector<Ev> e; const int gap = 9001;
    for (int k = 0; k < 12; ++k) { e.push_back ({ k * gap, { 0x90, 48, 100 } }); e.push_back ({ k * gap + 4000, { 0x80, 48, 0 } }); }
    const auto o = render (p, e, 12 * gap).l; double s = 0; int n = 0;
    for (int a = 0; a < 12; ++a) for (int b = a + 1; b < 12; ++b, ++n) { double xy = 0, xx = 0, yy = 0; for (int i = 0; i < 480; ++i) { const double x = o[(size_t) (a * gap + i)], y = o[(size_t) (b * gap + i)]; xy += x * y; xx += x * x; yy += y * y; } s += xy / std::sqrt (xx * yy); }
    return s / n;
}
void testAttack()
{
    std::puts ("step 4: attack");
    {
        const auto ref = render (snap (0.001f, 1), note (48), 4800).l; const double coarse = errDb (render (snap (0.001f, 16), note (48), 4800).l, ref, 0, 480), fine = errDb (render (snap (0.001f, 2), note (48), 4800).l, ref, 0, 480);
        check (coarse > -20.0 && fine < coarse - 15.0, fmt ("flt_env_fine, 1 ms / +5 octaves: error against per-sample tracking %.1f dB off, %.1f dB on", coarse, fine));
    }
    {
        auto p = snap (0.030f, 16); p.fltAttackCurve = 1; const auto a = render (p, note (48), 4800).l; p.fltAttackCurve = 2; const auto b = render (p, note (48), 4800).l; p.fltAttackCurve = 0; const auto c = render (p, note (48), 4800).l;
        check (a == c && diffDb (a, b, 0) > -15.0, fmt ("flt_attack_curve: 0 follows the amp curve bit for bit, analog against S-curve differ by %.1f dB re signal", diffDb (a, b, 0)));
        p.attackCurve = 1; const auto d = render (p, note (48), 4800).l; p.fltAttackCurve = 2; check (d == render (p, note (48), 4800).l, "flt_attack_curve 0 follows an S-shaped amp attack as well");
    }
    {
        const double m = fallTime (-1.0f, 6.0), z = fallTime (0.0f, 6.0), o = fallTime (1.0f, 6.0), end = fallTime (1.0f, 40.0);
        check (m < 0.6 * z && o > 4.0 * z && end <= 410.0, fmt ("env_decay_shape at 400 ms decay: -6 dB after %.0f / %.0f / %.0f ms at -1 / 0 / +1, +1 is 40 dB down after %.0f ms", m, z, o, end));
        auto p = plain(); p.amp = { 0.002f, 0.4f, 0.3f, 0.1f }; p.envDecayShape = 0.7f; const auto x = render (p, note (60), 48000).l; double jump = 0; for (size_t i = 1; i < x.size(); ++i) jump = std::max (jump, (double) std::abs (x[i] - x[i - 1]));
        const double level = rms (x, 40000, 48000) / rms (render ([&] { auto q = p; q.envDecayShape = 0.0f; return q; }(), note (60), 48000).l, 40000, 48000);
        check (std::abs (level - 1.0) < 0.01, fmt ("a shaped decay ends at the same sustain level (ratio %.3f)", level));
    }
    {
        const double c0 = repeatCorr (0), c1 = repeatCorr (1), c2 = repeatCorr (2), c3 = repeatCorr (3);
        check (c0 > 0.99 && c1 > 0.99 && std::abs (c2) < 0.5 && std::abs (c3) < 0.5, fmt ("phase_mode, correlation of repeated attacks: as before %.2f, reset %.2f, random %.2f, free-running %.2f", c0, c1, c2, c3));
        auto p = plain(); p.phaseMode = 1; p.wtPos = 0.0f; p.amp.attack = 0.0005f; const auto a = render (p, note (36), 2400).l; p.phaseAngle = 0.25f; const auto b = render (p, note (36), 2400).l;
        check (diffDb (a, b, 0) > -6.0 && std::abs (b[40]) > 2.0 * std::abs (a[40]), fmt ("phase_angle 0 against 90 degrees: %.1f dB re signal, level after 0.8 ms %.3f against %.3f", diffDb (a, b, 0), std::abs (a[40]), std::abs (b[40])));
    }
    for (int mode = 1; mode < 4; ++mode)
    {
        auto p = plain(); p.phaseMode = mode; p.phaseAngle = 0.3f; p.unison = 3; p.detuneCents = 12.0f; p.stereoSpread = 0.6f; p.osc2Level = 0.5f; p.osc2Semi = 7.0f; p.cutoffHz = 400.0f; p.filterEnvOct = 4.0f; p.fltEnvStep = 2; p.fltAttackCurve = 2; p.envDecayShape = mode - 2.0f + 0.3f; p.voiceVar = 0.5f;
        check (blockInvariant (p, busy(), 24000), fmt ("phase mode %d with fine filter envelope, shaped decay, oscillator 2 and stealing: bit-identical at all block sizes", mode));
    }
}
void measureAttack()
{
    std::puts ("Filterhuellkurve: Fehler gegen Nachfuehrung in jedem Sample (dB re Signal), Cutoff 100 Hz, +5 Oktaven, Saege.\n");
    std::puts ("| Anstieg | Note | Fenster | alle 16 (heute) | alle 8 | alle 4 | alle 2 |\n|---|---|---|---|---|---|---|");
    for (float atk : { 0.001f, 0.003f, 0.010f }) for (int n : { 36, 60 })
    {
        const int to = 480; const auto ref = render (snap (atk, 1), note (n), 9600).l; std::string s;
        for (int st : { 16, 8, 4, 2 }) s += fmt (" %.1f |", errDb (render (snap (atk, st), note (n), 9600).l, ref, 0, to));
        std::printf ("| %.0f ms | %d | 0-10 ms |%s\n", atk * 1000, n, s.c_str());
    }
    std::puts ("\n| Anstieg 1 ms, Note | Helligkeit (Schwerpunkt 0-4 ms) alle 16 | alle 4 | jedes Sample |\n|---|---|---|---|");
    for (int n : { 36, 48, 60 }) { std::string s; for (int st : { 16, 4, 1 }) s += fmt (" %.0f Hz |", centroid (render (snap (0.001f, st), note (n), 4800).l, 0, 192)); std::printf ("| %d |%s\n", n, s.c_str()); }
    std::puts ("\n| Abfall-Form (Decay 400 ms, Sustain 0) | -6 dB nach | -12 dB nach | -40 dB nach |\n|---|---|---|---|");
    for (float sh : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f }) std::printf ("| %+.1f | %.0f ms | %.0f ms | %.0f ms |\n", sh, fallTime (sh, 6.0), fallTime (sh, 12.0), fallTime (sh, 40.0));
    std::puts ("\n| Startphase | Korrelation wiederholter Anschlaege (10 ms, C3-Saege, 12 Noten) |\n|---|---|"); const char* const pm[4] = { "wie bisher", "Reset", "Zufall", "frei laufend" }; for (int m = 0; m < 4; ++m) std::printf ("| %s | %.2f |\n", pm[m], repeatCorr (m));
    std::puts ("\nCPU (16 Stimmen, Unisono 1, ms je s Audio)\n\n| alle 16 | alle 4 | jedes Sample |\n|---|---|---|");
    std::string s; for (int st : { 16, 4, 1 }) s += fmt (" %.0f |", cpuMs (snap (0.001f, st), 16)); std::printf ("|%s\n", s.c_str());
}

// ------------------------------------------------------------------------------------------------ step 5: a single note that lives
// Movement of a held C3 as in docs/Messung-Herz.md, section 3: standard deviation of the level of partials 1..12 over 4 s in 200 ms windows, mean of the partials
// (those within 50 dB of the strongest); one value per note, `notes` notes one after the other.
std::vector<double> movement (wts::Params p, int notes, const std::function<void (wts::SynthEngine&)>& setup = {}, int nr = 48)
{
    p.amp.release = 0.01f; std::vector<Ev> e; const int len = 211200; for (int k = 0; k < notes; ++k) { e.push_back ({ k * len, { 0x90, (juce::uint8) nr, 100 } }); e.push_back ({ k * len + 204000, { 0x80, (juce::uint8) nr, 0 } }); }
    const auto o = render (p, e, notes * len, [] { return 512; }, kFs, setup).l; std::vector<double> out;
    for (int k = 0; k < notes; ++k)
    {
        double hi = -300; std::vector<std::vector<double>> lv (12); std::vector<double> mean (12, 0.0);
        for (int h = 0; h < 12; ++h) { for (int w = 0; w < 20; ++w) lv[(size_t) h].push_back (dB (amp (o, hzOf (nr) * (h + 1), k * len + 9600 + w * 9600, 9600))); for (double x : lv[(size_t) h]) mean[(size_t) h] += x / 20; hi = std::max (hi, mean[(size_t) h]); }
        double s = 0; int n = 0; for (int h = 0; h < 12; ++h) if (mean[(size_t) h] > hi - 50.0) { double v = 0; for (double x : lv[(size_t) h]) v += (x - mean[(size_t) h]) * (x - mean[(size_t) h]); s += std::sqrt (v / 20); ++n; }
        out.push_back (s / n);
    }
    return out;
}
double meanOf (const std::vector<double>& v) { double s = 0; for (double x : v) s += x; return s / (double) v.size(); }
void loadCore (wts::SynthEngine& e, int i) { std::vector<float> fr; const int n = wts::wtgen::generateCore (i, fr); e.spareWavetables().buildFromFrames (fr.data(), n, true); e.publishSpareWavetables(); }
wts::Params alive (float amount, float pos) { auto p = plain(); p.wtPos = pos; p.timbreDrift = amount; return p; }

void testDrift()
{
    std::puts ("step 5: timbre drift");
    {
        auto p = plain(); p.unison = 3; p.detuneCents = 12.0f; p.stereoSpread = 0.6f; p.preSat = 0.4f; p.f2Type = 3; p.f2Drive = 0.4f; p.osc2Level = 0.4f; p.cutoffHz = 3000.0f; p.timbreDrift = 0.8f; p.warpAmt = 0.2f;
        check (blockInvariant (p, busy(), 24000), "with unison, saturation, ladder v2, warp, oscillator 2 and stealing: bit-identical at all block sizes");
    }
    {
        auto p = plain(); p.osc2Level = 0.6f; p.osc2Route = 1; p.osc2Pulse = false; p.osc2Pos = 0.3f; p.timbreDrift = 1.0f; p.timbreRate = 0.9f; p.cutoffHz = 900.0f; p.osc2Semi = 7.0f;
        check (blockInvariant (p, busy(), 24000), "oscillator 2 as phase modulator, full strength, fast: bit-identical at all block sizes");
    }
    double lo[3] { 1e9, 1e9, 1e9 }, hi[3] {}; std::string ln[3], hn[3]; const float amt[3] { 0.25f, 0.5f, 1.0f };
    for (int i = -1; i < wts::wtgen::kNumCore; ++i)
    {
        const std::function<void (wts::SynthEngine&)> set = i < 0 ? std::function<void (wts::SynthEngine&)>() : [i] (wts::SynthEngine& e) { loadCore (e, i); }; const float pos = i < 0 ? 2.0f / 3.0f : 0.5f; const std::string nm = i < 0 ? "Classic saw" : wts::wtgen::coreName (i);
        for (int k = 0; k < 3; ++k) { const double a = meanOf (movement (alive (amt[k], pos), 4, set)); if (a < lo[k]) { lo[k] = a; ln[k] = nm; } if (a > hi[k]) { hi[k] = a; hn[k] = nm; } }
    }
    const double wl[3] { 0.9, 1.6, 2.6 }, wh[3] { 3.0, 4.5, 6.5 };
    for (int k = 0; k < 3; ++k) check (lo[k] >= wl[k] && hi[k] <= wh[k], fmt ("timbre_drift %.2f, every Core table: partials move by %.2f (%s) to %.2f dB (%s), wanted %.1f to %.1f", amt[k], lo[k], ln[k].c_str(), hi[k], hn[k].c_str(), wl[k], wh[k]));
    check (meanOf (movement (alive (0.0f, 0.667f), 1)) < 0.01, "timbre_drift 0: a held saw does not move");
    {   // loudness stays put
        const auto o = render (alive (1.0f, 2.0f / 3.0f), note (48), 48000 * 8).l; std::vector<double> v; for (int i = 9600; i + 9600 < (int) o.size(); i += 9600) v.push_back (dB (rms (o, i, i + 9600)));
        double s = 0; for (double x : v) s += (x - meanOf (v)) * (x - meanOf (v)); s = std::sqrt (s / (double) v.size()); check (s < 0.8, fmt ("at 1.0 the level of the held note varies by %.2f dB (standard deviation), wanted < 0.8", s));
    }
    // level of one partial in 200 ms windows over 8 s, minus its mean
    auto track = [] (wts::Params p, int partial) { const auto o = render (p, note (48), 48000 * 9).l; std::vector<double> v; for (int w = 0; w < 80; ++w) v.push_back (dB (amp (o, hzOf (48) * partial, 9600 + w * 4800, 9600))); const double m = meanOf (v); for (double& x : v) x -= m; return v; };
    auto sd = [] (const std::vector<double>& v) { double s = 0; for (double x : v) s += x * x; return std::sqrt (s / (double) v.size()); };
    {   // oscillator 2 alone carries the partials 5 and 7 (oscillator 1 is a sine): it moves by itself
        auto p = plain(); p.wtPos = 0.0f; p.osc2Level = 0.7f; p.osc2Pulse = false; p.osc2Pos = 2.0f / 3.0f; const double a = sd (track (p, 5)); p.timbreDrift = 1.0f; const double b = sd (track (p, 5)), c = sd (track (p, 7));
        check (a < 0.01 && b > 2.0 && c > 2.0, fmt ("oscillator 2: its partials 5 and 7 stand still at 0 (%.2f dB) and move by %.1f and %.1f dB at 1", a, b, c));
        p.osc2Pulse = true; p.osc2Pw = 0.3f; const double d = sd (track (p, 5)); check (d > 1.5, fmt ("oscillator 2 as pulse: partial 5 moves by %.1f dB", d));
    }
    {   // a closed filter breathes, an open one does not: a sine at the corner of filter 1
        auto p = plain(); p.wtPos = 0.0f; p.timbreDrift = 1.0f; p.cutoffHz = 18000.0f; const double open = sd (track (p, 1)); p.cutoffHz = 110.0f; const double closed = sd (track (p, 1));
        check (closed > open + 0.5, fmt ("sine at filter 1: level moves by %.2f dB with the filter open, %.2f dB with it closed", open, closed));
    }
    {   // tempo: mean step between neighbouring windows against the spread
        double q[3]; for (int k = 0; k < 3; ++k) { auto p = alive (1.0f, 2.0f / 3.0f); p.timbreRate = 0.5f * (float) k; double st = 0, sp = 0; for (int h : { 3, 5, 7 }) { const auto v = track (p, h); for (size_t i = 1; i < v.size(); ++i) st += std::abs (v[i] - v[i - 1]) / 79; sp += 1; } q[k] = st / sp; }
        check (q[1] > 2.0 * q[0] && q[2] > 1.5 * q[1], fmt ("timbre_rate 0 / 0.5 / 1: partials change by %.2f / %.2f / %.2f dB per 100 ms", q[0], q[1], q[2]));
        auto p = alive (1.0f, 2.0f / 3.0f); p.timbreRate = 1.0f; const double s = sd (track (p, 5)); check (s > 1.5, fmt ("timbre_rate 1: the movement keeps its size (%.1f dB)", s));
    }
    {   // saturation bias: a pure sine through the saturation has no second partial unless the bias moves
        auto p = plain(); p.wtPos = 0.0f; p.preSat = 1.0f; const auto a = render (p, note (48), 48000).l; p.timbreDrift = 1.0f; const auto b = render (p, note (48), 48000).l; const double f = hzOf (48);
        const double h0 = dB (amp (a, 2 * f, 24000, 24000) / amp (a, f, 24000, 24000)), h1b = dB (amp (b, 2 * f, 24000, 24000) / amp (b, f, 24000, 24000));
        check (h1b > h0 + 10.0, fmt ("saturated sine, second partial: %.0f dB at 0, %.0f dB at 1", h0, h1b));
    }
}
void measureDrift()
{
    std::puts ("Mittel aus 8 Noten (kleinster-groesster Einzelton), C3, 4 s, 200-ms-Fenster, Teiltoene 1-12, dB\n\n| Tabelle | Position | 0 | 0,5 | 1,0 |\n|---|---|---|---|---|");
    auto row = [] (const char* name, float pos, const std::function<void (wts::SynthEngine&)>& set)
    {
        std::string s; for (float a : { 0.0f, 0.5f, 1.0f }) { const auto m = movement (alive (a, pos), a == 0.0f ? 1 : 6, set); s += a == 0.0f ? fmt (" %.2f |", meanOf (m)) : fmt (" %.2f (%.2f-%.2f) |", meanOf (m), *std::min_element (m.begin(), m.end()), *std::max_element (m.begin(), m.end())); }
        std::printf ("| %s | %.2f |%s\n", name, pos, s.c_str());
    };
    row ("Classic (Saege)", 2.0f / 3.0f, {});
    for (int i = 0; i < wts::wtgen::kNumCore; ++i) row (wts::wtgen::coreName (i), 0.5f, [i] (wts::SynthEngine& e) { loadCore (e, i); });
}

// ------------------------------------------------------------------------------------------------ step 6: everything new together against off
void measureCpu()
{
    std::puts ("Nur der Motor, Block 512, 48 kHz, ms je Sekunde Audio (10 ms = 1 % eines Kerns), bester von 3 Laeufen\n\n| Stimmen | Unisono | alles Neue aus | alter Filter 2 (Ladder) an | alles Neue an, Osz. 2 gemischt | alles Neue an, Osz. 2 als PM (2x) | nur Ladder v2 | nur Osz. 2 (Mix) | nur timbre_drift |\n|---|---|---|---|---|---|---|---|---|");
    for (int notes : { 8, 16 }) for (int u : { 1, 7 })
    {
        auto base = plain(); base.unison = u; base.detuneCents = 15.0f; base.stereoSpread = 0.6f; base.cutoffHz = 6000.0f; base.filterEnvOct = 1.0f; base.preSat = 0.3f;
        auto old = base; old.f2Type = 1; old.f2Hz = 2000.0f; old.f2Drive = 0.3f; old.f2Res = 0.3f;
        auto all = old; all.f2Type = 3; all.osc2Level = 0.6f; all.osc2Semi = 7.0f; all.osc2Pos = 0.5f; all.timbreDrift = 0.7f; all.fltEnvStep = 2; all.fltAttackCurve = 2; all.envDecayShape = 0.4f; all.phaseMode = 3;
        auto pm = all; pm.osc2Route = 1; auto lad = old; lad.f2Type = 3; auto o2 = base; o2.osc2Level = 0.6f; o2.osc2Semi = 7.0f; auto td = base; td.timbreDrift = 0.7f;
        std::string s; for (const auto& p : { base, old, all, pm, lad, o2, td }) s += fmt (" %.0f |", cpuMs (p, notes));
        std::printf ("| %d | %d |%s\n", notes, u, s.c_str()); std::fflush (stdout);
    }
}
} // namespace

// ------------------------------------------------------------------------------------------------ engine 3, step 1: unison of oscillator 2 and stereo image
struct Img { double sm, mono, low, bal; };       // side/mid dB, level of the mono sum re the mean channel dB, correlation below 150 Hz, left re right dB
Img imageOf (const Out& o, int from, int to)      // correlation below 150 Hz from the spectrum (Hann), counted only where that band holds at least -40 dB of the sound
{
    double m2 = 0, s2 = 0, l2 = 0, r2 = 0;
    for (int i = from; i < to; ++i) { const double L = o.l[(size_t) i], R = o.r[(size_t) i], m = 0.5 * (L + R), s = 0.5 * (L - R); m2 += m * m; s2 += s * s; l2 += L * L; r2 += R * R; }
    int order = 15; while (order < 17 && (2 << order) <= to - from) ++order;
    const int n = 1 << order; juce::dsp::FFT fft (order); std::vector<float> a ((size_t) n * 2, 0.0f), b ((size_t) n * 2, 0.0f);
    for (int i = 0; i < std::min (n, to - from); ++i) { const float w = 0.5f - 0.5f * (float) std::cos (2.0 * kPi * i / n); a[(size_t) i] = w * o.l[(size_t) (from + i)]; b[(size_t) i] = w * o.r[(size_t) (from + i)]; }
    fft.performRealOnlyForwardTransform (a.data()); fft.performRealOnlyForwardTransform (b.data());
    double ll = 0, rr = 0, lr = 0, all = 0; const int top = (int) (150.0 * n / kFs);
    for (int k = 1; k < n / 2; ++k) { const double x = a[(size_t) (2 * k)], y = a[(size_t) (2 * k + 1)], u = b[(size_t) (2 * k)], v = b[(size_t) (2 * k + 1)]; all += x * x + y * y + u * u + v * v; if (k < top) { ll += x * x + y * y; rr += u * u + v * v; lr += x * u + y * v; } }
    auto p = [] (double x) { return 10.0 * std::log10 (x + 1e-30); };
    return { p (s2 / (m2 + 1e-30)), p (m2 / (0.5 * (l2 + r2) + 1e-30)), ll + rr > 1.0e-4 * all ? lr / std::sqrt (ll * rr + 1e-30) : 1.0, p ((l2 + 1e-30) / (r2 + 1e-30)) };
}
wts::Params pairOf (float level, bool pulse = false) { auto p = plain(); p.osc2Level = level; p.osc2Pulse = pulse; p.osc2Pos = 2.0f / 3.0f; p.osc2Fine = 6.0f; p.osc2Phase = 0.3f; return p; }
void testImage()
{
    std::puts ("engine 3, step 1: unison of oscillator 2, width, voice spread");
    {
        auto p = pairOf (0.7f); p.unison = 3; p.detuneCents = 12.0f; p.stereoSpread = 0.6f; const auto a = render (p, busy(), 24000); p.osc2Detune = 40.0f; p.osc2Spread = 1.0f;
        check (render (p, busy(), 24000) == a, "one oscillator 2: its detune and spread change nothing (bit-identical)");
        auto q = pairOf (0.7f); const auto o = render (q, note (60), 48000), w = (q.voiceSpread = 1.0f, render (q, note (60), 48000)); check (o == w, "voice spread 1: a single note stays in the centre (bit-identical)");
    }
    for (int route = 0; route < 4; ++route)
    {
        auto p = pairOf (1.0f); p.osc2Route = route; p.osc2Semi = 7.0f; p.osc2Detune = 25.0f; const auto a = render (p, note (60), 96000).l; p.osc2Unison = 5; const auto b = render (p, note (60), 96000).l;
        check (diffDb (a, b, 4800) > (route == 3 ? -15.0 : -10.0) && std::abs (dB (rms (b, 4800, 96000) / rms (a, 4800, 96000))) < 2.0, std::string (kRoutes[route]) + fmt (": osc2_unison 1 against 5 changes the signal by %.1f dB re itself, level %+.1f dB", diffDb (a, b, 4800), dB (rms (b, 4800, 96000) / rms (a, 4800, 96000))));
    }
    {
        auto p = pairOf (1.0f); p.osc2Unison = 5; const auto a = render (p, note (60), 96000).l; p.osc2Detune = 25.0f; const auto b = render (p, note (60), 96000).l; p.osc2Spread = 1.0f; const auto c = render (p, note (60), 96000);
        const auto i = imageOf (c, 24000, 96000); check (diffDb (a, b, 4800) > -10.0, fmt ("osc2_detune 0 against 25 ct: %.1f dB", diffDb (a, b, 4800))); check (i.sm > -12.0 && i.mono > -2.0, fmt ("osc2_spread 1: side/mid %.1f dB (0: mono), mono sum %.2f dB", i.sm, i.mono));
        for (float pan : { -1.0f, 1.0f }) { auto q = pairOf (1.0f); q.osc2Pan = pan; const auto k = imageOf (render (q, note (72), 96000), 24000, 96000); check (k.bal * pan < -3.0, fmt ("osc2_pan %+.0f: left re right %+.1f dB", pan, k.bal)); }
    }
    struct Case { const char* name; wts::Params p; }; std::vector<Case> cs;
    cs.push_back ({ "one oscillator", plain() }); { auto p = plain(); p.warpAmt = 0.4f; p.wtPos = 1.0f; cs.push_back ({ "one oscillator, warp", p }); }
    cs.push_back ({ "pair, level 0.4", pairOf (0.4f) }); cs.push_back ({ "pair, level 0.7", pairOf (0.7f) }); cs.push_back ({ "pair, level 1", pairOf (1.0f) }); cs.push_back ({ "pair with pulse", pairOf (0.7f, true) });
    { auto p = pairOf (0.8f); p.osc2Route = 1; cs.push_back ({ "PM route", p }); } { auto p = pairOf (0.8f); p.osc2Route = 3; p.osc2Semi = 7.0f; cs.push_back ({ "sync route", p }); }
    { auto p = pairOf (0.6f); p.unison = 3; p.detuneCents = 12.0f; cs.push_back ({ "unison 3, no spread", p }); p.stereoSpread = 0.5f; cs.push_back ({ "unison 3, spread 0.5", p }); p.osc2Unison = 3; p.osc2Detune = 14.0f; p.osc2Spread = 0.6f; cs.push_back ({ "both in unison", p }); }
    { auto p = pairOf (0.7f); p.timbreDrift = 0.6f; p.f2Type = 3; p.f2Hz = 2500.0f; p.f2Drive = 0.4f; cs.push_back ({ "pair, drift, ladder v2", p }); }
    for (auto& c : cs)
    {
        for (int n : { 36, 48, 60, 72 })
        {
            auto p = c.p; p.voiceWidth = 1.0f; const auto o = render (p, note (n), 240000); const auto i = imageOf (o, 24000, 240000); p.voiceWidth = 0.0f; const auto z = render (p, note (n), 240000); const auto i0 = imageOf (z, 24000, 240000);
            const double lev = dB (std::hypot (rms (o.l, 24000, 240000), rms (o.r, 24000, 240000)) / std::hypot (rms (z.l, 24000, 240000), rms (z.r, 24000, 240000)));
            const double lo = n >= 60 ? -8.0 : n >= 48 ? -9.0 : -16.0;      // target -8..-4 dB; the fundamental of C3 (131 Hz) and below lies under the bass-mono corner (150 Hz) and stays in the middle
            check (i.sm >= lo && i.sm <= -4.0 && i.mono >= -2.0 && i.low >= 0.9 && std::abs (lev) < (n >= 48 ? 1.5 : 2.0), std::string (c.name) + fmt (", note %d: width 0 -> 1 side/mid %.0f -> %.1f dB, mono sum %.2f dB, below 150 Hz %.3f, left/right %+.1f dB, level %+.1f dB", n, i0.sm, i.sm, i.mono, i.low, i.bal, lev));
        }
    }
    {   // timbre per side, not only level: partial levels left against right, the common offset taken out
        for (int k = 0; k < 2; ++k)
        {
            auto p = k == 0 ? plain() : pairOf (0.7f); p.osc2Fine = 0.0f; p.voiceWidth = 1.0f; const auto o = render (p, note (60), 96000); const auto a = partials (o.l, hzOf (60), 24, 24000), b = partials (o.r, hzOf (60), 24, 24000);
            double mean = 0, sd = 0; for (size_t h = 0; h < a.size(); ++h) mean += (a[h] - b[h]) / (double) a.size(); for (size_t h = 0; h < a.size(); ++h) sd += std::pow (a[h] - b[h] - mean, 2) / (double) a.size();
            check (std::sqrt (sd) > 1.0, fmt (k == 0 ? "one oscillator: the partials of the two sides differ by %.1f dB rms" : "pair: the partials of the two sides differ by %.1f dB rms", std::sqrt (sd)));
        }
    }
    {
        auto p = pairOf (0.6f); std::vector<Ev> ch; for (int n : { 60, 64, 67, 71, 74 }) ch.push_back ({ 0, { 0x90, (juce::uint8) n, 90 } }); p.voiceSpread = 0.0f; const auto a = imageOf (render (p, ch, 96000), 12000, 96000); p.voiceSpread = 1.0f; const auto b = imageOf (render (p, ch, 96000), 12000, 96000);
        check (a.sm < -100.0 && b.sm > -12.0 && b.mono > -2.5 && std::abs (b.bal) < 2.0, fmt ("voice_spread 0 against 1, chord of five: side/mid %.0f -> %.1f dB, mono sum %.2f dB, left/right %+.1f dB", a.sm, b.sm, b.mono, b.bal));
    }
    for (int route = 0; route < 4; ++route)
    {
        auto p = pairOf (0.7f); p.osc2Route = route; p.osc2Unison = 4; p.osc2Detune = 18.0f; p.osc2Spread = 0.8f; p.osc2Pan = 0.3f; p.voiceWidth = 0.7f; p.voiceSpread = 0.8f; p.timbreDrift = 0.5f; p.driftCents = 3.0f; p.driftMode = 1; p.noiseLevel = 0.05f; p.unison = route == 2 ? 1 : 2; p.detuneCents = 9.0f; p.f2Type = 4;
        check (blockInvariant (p, busy(), 24000), std::string (kRoutes[route]) + ": unison, pan, width and voice spread with stealing bit-identical at all block sizes");
    }
}

// ------------------------------------------------------------------------------------------------ engine 3, step 2: oscillator 3, PM chain, PM envelope
const char* const kRoutes3[3] = { "Mix", "PM on 1", "PM on 2" };
wts::Params osc3 (int route, float level, float semi, float pos = 0.0f) { auto p = plain(); p.wtPos = 0.0f; p.osc3Route = route; p.osc3Level = level; p.osc3Semi = semi; p.osc3Pos = pos; if (route == 2) { p.osc2Level = 0.6f; p.osc2Pulse = false; p.osc2Pos = 0.0f; p.osc2Route = 1; } return p; }
double centroid (const Vec& x, double f0, int from, int len)      // power-weighted mean partial number 1..24
{
    double a = 0, b = 0; for (int h = 1; h <= 24 && h * f0 < 20000.0; ++h) { const double v = amp (x, h * f0, from, len); a += h * v * v; b += v * v; } return a / (b + 1e-30);
}

void measureOsc3()
{
    std::puts ("Aliasing: schlechtester Bin neben den Teiltoenen in dB gegen den staerksten (44,1 kHz, Traeger Sinus bzw. Saege, Filter offen).\n");
    std::puts ("| Aufbau | osc_os | C4 | C5 | C6 |\n|---|---|---|---|---|");
    struct C { const char* n; wts::Params p; }; std::vector<C> cs;
    cs.push_back ({ "Osz 3 Mix, Saege +12", osc3 (0, 1.0f, 12.0f, 0.667f) });
    cs.push_back ({ "3 auf 1, Sinus 1:1, Pegel 0,5", osc3 (1, 0.5f, 0.0f) }); cs.push_back ({ "3 auf 1, Sinus 1:1, Pegel 1", osc3 (1, 1.0f, 0.0f) });
    cs.push_back ({ "3 auf 1, Sinus 1:2, Pegel 1", osc3 (1, 1.0f, 12.0f) }); cs.push_back ({ "3 auf 1, Sinus 1:4, Pegel 0,5", osc3 (1, 0.5f, 24.0f) });
    { auto p = osc3 (1, 1.0f, 0.0f); p.wtPos = 2.0f / 3.0f; cs.push_back ({ "3 auf 1, Traeger Saege, 1:1, Pegel 1", p }); }
    { auto p = osc3 (2, 1.0f, 0.0f); p.osc2Route = 0; p.osc2Level = 1.0f; cs.push_back ({ "3 auf 2 (2 im Mix), Pegel 1", p }); }
    cs.push_back ({ "Kette 3-2-1, Pegel 0,6 / 0,5", osc3 (2, 0.5f, 0.0f) }); cs.push_back ({ "Kette 3-2-1, Pegel 0,6 / 1", osc3 (2, 1.0f, 12.0f) });
    for (auto& c : cs) for (int os = 0; os < 2; ++os)
    {
        if (os == 1 && c.p.osc3Route == 0) continue;
        auto p = c.p; p.oscOs = os == 1; std::string s; for (int n : { 60, 72, 84 }) s += fmt (" %.0f |", o2Alias (p, n, 1.0)); std::printf ("| %s | %s |%s\n", c.n, c.p.osc3Route == 0 ? "-" : (os ? "2x" : "aus"), s.c_str());
    }
    std::puts ("\nCPU (nur Motor, ms je s Audio, bester von 5; Richtwert dieses Containers).\n\n| Aufbau | 8 Stimmen | 16 Stimmen |\n|---|---|---|");
    auto row = [] (const char* n, const wts::Params& p) { std::printf ("| %s | %.0f | %.0f |\n", n, cpuMs (p, 8), cpuMs (p, 16)); };
    row ("Osz. 1 allein", plain()); { auto p = plain(); p.osc2Level = 0.5f; row ("+ Osz. 2 im Mix", p); p.osc3Level = 0.4f; row ("+ Osz. 3 im Mix", p); p.osc3Noise = true; row ("+ Osz. 3 als Rauschen", p); }
    row ("3 auf 1 (2x)", osc3 (1, 0.6f, 12.0f)); { auto p = osc3 (1, 0.6f, 12.0f); p.oscOs = false; row ("3 auf 1 (2x aus)", p); } row ("Kette 3-2-1 (2x)", osc3 (2, 0.6f, 12.0f));
    { auto p = osc3 (2, 0.6f, 12.0f); p.voiceWidth = 1.0f; p.timbreDrift = 0.4f; p.f2Type = (int) F2::LadderV2; row ("Kette + Breite + Lebendig + Leiter v2", p); }
}

void testOsc3()
{
    std::puts ("engine 3, step 2: oscillator 3 and the PM envelope");
    {
        auto p = plain(); p.osc2Level = 0.6f; p.unison = 2; p.detuneCents = 9.0f; p.stereoSpread = 0.5f; const auto ref = render (p, busy(), 24000); bool same = true;
        p.osc3Pos = 0.4f; p.osc3Semi = 19.0f; p.osc3Fine = 7.0f; p.pmEnvAmt = 1.0f; p.pmEnvDecayMs = 100.0f;
        for (int r = 0; r < 3; ++r) { p.osc3Route = r; p.osc3Noise = r == 1; same = same && render (p, busy(), 24000) == ref; }
        check (same, "level 0 and no phase modulation: bit-identical on every route, whatever the other settings are");
    }
    for (int r = 0; r < 3; ++r)
    {
        const auto a = render (osc3 (r, 0.0f, 12.0f), note (48), 48000).l, b = render (osc3 (r, 1.0f, 12.0f), note (48), 48000).l; const double d = diffDb (a, b, 4800);
        check (d > -10.0 && finite (b, 4.0f), std::string (kRoutes3[r]) + fmt (": osc3_level 0 against 1 changes the signal by %.1f dB re itself (level %+.1f dB)", d, dB (rms (b, 4800, 48000) / rms (a, 4800, 48000))));
        for (int noise = 0; noise < 2; ++noise)
        {
            auto p = osc3 (r, 0.8f, 7.0f, 0.4f); p.osc3Noise = noise == 1; p.osc3Fine = 4.0f; p.osc2Level = 0.6f; p.unison = 3; p.detuneCents = 14.0f; p.stereoSpread = 0.7f; p.driftCents = 5.0f; p.driftMode = 1; p.cutoffHz = 3000.0f; p.voiceWidth = 0.7f; p.pmDepth = 0.3f; p.pmEnvAmt = 0.8f; p.pmEnvAttackMs = 5.0f; p.pmEnvDecayMs = 150.0f; p.osc2Unison = 2;
            check (blockInvariant (p, busy(), 24000), std::string (kRoutes3[r]) + (noise ? ", noise" : ", table") + ": with unison, drift, width, PM envelope and stealing bit-identical at all block sizes");
        }
    }
    {   // each control at its two ends
        auto spec = [] (const std::function<void (wts::Params&)>& f) { auto p = osc3 (1, 0.8f, 12.0f); f (p); return partials (render (p, note (48), 48000).l, hzOf (48), 16, 24000); };
        const double pos = partialChange (spec ([] (auto&) {}), spec ([] (auto& p) { p.osc3Pos = 1.0f; })), semi = partialChange (spec ([] (auto& p) { p.osc3Semi = 0.0f; }), spec ([] (auto& p) { p.osc3Semi = 24.0f; }));
        const auto f0 = render (osc3 (0, 0.8f, 0.0f), note (48), 48000).l; auto q = osc3 (0, 0.8f, 0.0f); q.osc3Fine = 50.0f; const double fine = diffDb (f0, render (q, note (48), 48000).l, 4800);
        check (pos > 1.0, fmt ("osc3_pos 0 against 1: partials change by %.1f dB on average", pos)); check (semi > 3.0, fmt ("osc3_semi 0 against 24: partials change by %.1f dB on average", semi));
        check (fine > -10.0, fmt ("osc3_fine 0 against 50 ct changes the signal by %.1f dB re itself", fine));
        auto p = osc3 (0, 1.0f, 7.0f); const double f = hzOf (57); const auto o = render (p, note (57), 72000).l; const double at7 = dB (amp (o, f * std::pow (2.0, 7.0 / 12.0), 24000, 48000) / amp (o, f, 24000, 48000));
        check (std::abs (at7) < 0.5, fmt ("two sines: oscillator 3 at +7 semitones sits at the fifth, level %.2f dB re oscillator 1", at7));
    }
    {   // a chain is something else than either of its links
        auto c = osc3 (2, 0.7f, 12.0f), two = c, one = osc3 (1, 0.7f, 12.0f); two.osc3Level = 0.0f; one.osc2Level = 0.6f; one.osc2Pulse = false; one.osc2Pos = 0.0f; one.osc2Route = 1;
        auto sp = [] (const wts::Params& p) { return partials (render (p, note (48), 48000).l, hzOf (48), 16, 24000); };
        const double a = partialChange (sp (c), sp (two)), b = partialChange (sp (c), sp (one)); check (a > 3.0 && b > 3.0, fmt ("chain 3 on 2 on 1: partials differ by %.1f dB from 2 on 1 and by %.1f dB from 2 and 3 both on 1", a, b));
    }
    {   // noise: colour, level over the keyboard, follows the note
        auto n3 = [] (float pos, int n, float semi = 0.0f) { auto p = plain(); p.wtPos = 0.0f; p.osc3Noise = true; p.osc3Level = 1.0f; p.osc3Pos = pos; p.osc3Semi = semi; auto z = p; z.osc3Level = 0.0f; auto a = render (p, note (n), 72000).l; const auto b = render (z, note (n), 72000).l; for (size_t i = 0; i < a.size(); ++i) a[i] -= b[i]; return a; };
        auto zc = [] (const Vec& x) { int c = 0; for (size_t i = 24001; i < x.size(); ++i) c += (x[i] > 0) != (x[i - 1] > 0); return c * 0.5 / ((double) (x.size() - 24001) / kFs); };       // zero crossing rate, Hz: a measure of the colour
        const auto dark = n3 (0.0f, 60), white = n3 (1.0f, 60), low = n3 (0.0f, 48), up = n3 (0.0f, 60, 24.0f);
        const double rd = dB (rms (dark, 24000, 72000)), rw = dB (rms (white, 24000, 72000)), rl = dB (rms (low, 24000, 72000));
        check (zc (white) > 4.0 * zc (dark), fmt ("noise: osc3_pos 0 against 1 moves the mean frequency from %.0f to %.0f Hz", zc (dark), zc (white)));
        check (std::abs (rd - rw) < 2.0 && std::abs (rd - rl) < 2.0, fmt ("noise: level dark %.1f, white %.1f, an octave lower %.1f dB", rd, rw, rl));
        check (zc (dark) > 1.2 * zc (low) && zc (up) > 1.5 * zc (dark), fmt ("noise follows the note: C3 %.0f, C4 %.0f, C4 with osc3_semi +24 %.0f Hz", zc (low), zc (dark), zc (up)));
    }
    {   // PM envelope: bright attack, dark tail, on every kind of phase modulation
        for (int kind = 0; kind < 4; ++kind)
        {
            auto p = kind == 1 ? osc3 (1, 0.8f, 0.0f) : kind == 3 ? osc3 (2, 0.8f, 0.0f) : plain(); p.wtPos = 0.0f;
            if (kind == 0) { p.pmDepth = 0.8f; p.pmRatio = 0; } if (kind == 2) { p.osc2Level = 0.8f; p.osc2Pulse = false; p.osc2Pos = 0.0f; p.osc2Route = 1; }
            auto run = [&] (float amt, float a, float d) { p.pmEnvAmt = amt; p.pmEnvAttackMs = a; p.pmEnvDecayMs = d; const auto x = render (p, note (60), 72000).l; return std::array<double, 2> { centroid (x, hzOf (60), 240, 1835), centroid (x, hzOf (60), 60000, 9600) }; };
            const auto off = run (0.0f, 0.0f, 600.0f), on = run (1.0f, 0.0f, 600.0f), slow = run (1.0f, 0.0f, 10000.0f), swell = run (1.0f, 800.0f, 6000.0f);
            const char* const names[4] = { "built-in sine", "3 on 1", "2 on 1", "chain 3 on 2 on 1" };
            check (std::abs (off[0] - off[1]) < 0.05 && on[0] > on[1] + 0.2 && on[1] < 1.02, std::string (names[kind]) + fmt (": spectral centre (partial number) early / after 1.3 s: %.2f / %.2f without, %.2f / %.2f with the PM envelope", off[0], off[1], on[0], on[1]));
            check (slow[1] > on[1] + 0.1, std::string (names[kind]) + fmt (": pm_env_d 600 against 10000 ms: %.2f against %.2f after 1.3 s", on[1], slow[1]));
            check (swell[0] < slow[0] - 0.1, std::string (names[kind]) + fmt (": pm_env_a 0 against 800 ms: %.2f against %.2f at the start", slow[0], swell[0]));
        }
    }
    for (int n : { 60, 72, 84 })      // regression limits, set after measuring (docs/Messung-Motor-3.md, section 2)
    {
        const double a = o2Alias (osc3 (1, 1.0f, 0.0f), n, 1.0), b = o2Alias (osc3 (2, 0.5f, 0.0f), n, 1.0), m = o2Alias (osc3 (0, 1.0f, 12.0f, 0.667f), n, 1.0);
        check (a <= -50.0 && b <= -50.0 && m <= -80.0, fmt ("note %d: worst inharmonic bin 3 on 1 %.0f, chain %.0f, mix %.0f dB", n, a, b, m));
    }
}

// ------------------------------------------------------------------------------------------------ engine 3, step 3: movement
// a sine whose level follows one movement source (target 18): the envelope of the output shows the source
wts::Params mover (int src, float depth = 0.5f)
{
    auto p = plain(); p.wtPos = 0.0f; p.amp = { 0.001f, 0.3f, 1.0f, 0.05f }; p.slots[9] = { src, 18, 0, depth };
    p.moverClock[0] = { 0, 1.0f, 2.0f }; p.moverClock[1] = p.moverClock[2] = { 0, 4.0f, 0.5f }; p.moverClock[3] = { 0, 0.25f, 1.0f }; p.env3.sustain = 0.6f;
    for (int i = 0; i < wts::kMaxSteps; ++i) p.steps.v[i] = (i & 1) == 0 ? 1.0f : -1.0f;
    return p;
}
// level around a sample, back to the value of the source (level = 1 + depth * source); ref = level without modulation
double sourceAt (const Vec& x, int at, double ref, double depth = 0.5) { const int w = 183 * 2; const int a = std::max (0, at - w / 2); return (rms (x, a, a + w) / ref - 1.0) / depth; }
const std::vector<Ev> kHigh = note (84, 100);
double highRef() { auto p = mover (0, 0.0f); return rms (render (p, kHigh, 48000).l, 24000, 43000); }

void testMotion()
{
    std::puts ("engine 3, step 3: movement (LFO 3, envelopes 3 and 4, curves, steps, 16 slots, new targets)");
    using P = wts::Params; const double ref = highRef();
    {   // neutral without a slot; slots 9..16 do what slots 1..8 do
        auto p = plain(); p.osc2Level = 0.6f; p.unison = 2; p.stereoSpread = 0.5f; const auto a = render (p, busy(), 24000);
        p.lfo3Shape = 5; p.lfo3Phase = 0.3f; p.curve[0].n = 9; p.curveLoop[1] = 0.4f; p.steps.n = 7; p.steps.glide = 1.0f; p.moverClock[0] = { 1, 1.0f, 3.0f }; p.moverClock[3] = { 2, 0.5f, 1.0f }; p.env3 = { 1.0f, 2.0f, 0.5f, 1.0f };
        check (render (p, busy(), 24000) == a, "without a slot nothing of it is heard: bit-identical");
        bool same = true; for (int k : { 8, 11, 15 }) { auto q = plain(), z = plain(); q.slots[0] = { 3, 7, 0, 0.4f }; z.slots[k] = { 3, 7, 0, 0.4f }; q.cutoffHz = z.cutoffHz = 800.0f; same = same && render (q, busy(), 24000) == render (z, busy(), 24000); }
        check (same, "slots 9, 12 and 16 sound exactly like slot 1");
        auto q = plain(); q.cutoffHz = 300.0f; for (int k = 0; k < 16; ++k) q.slots[k] = { 8, 7, 0, 0.0625f }; auto one = q; for (int k = 1; k < 16; ++k) one.slots[k] = {}; one.slots[0].depth = 1.0f;
        std::vector<Ev> w { { 0, { 0xB0, 1, 127 } }, { 0, { 0x90, 48, 100 } } }; const double d = diffDb (render (q, w, 24000).l, render (one, w, 24000).l, 4800); check (d < -60.0, fmt ("16 slots of 1/16 add up to one full slot (difference %.0f dB)", d));
    }
    static const char* const kSrc[] = { "LFO 3", "envelope 3", "envelope 4", "curve 1", "curve 2", "steps" }; static const char* const kMode[] = { "running", "per note", "per note once" };
    for (int s = 12; s < 18; ++s)
    {
        const auto x = render (mover (s), kHigh, 48000).l, off = render (mover (s, 0.0f), kHigh, 48000).l; const double d = diffDb (off, x, 0); check (d > -20.0 && finite (x, 4.0f), std::string (kSrc[s - 12]) + fmt (": depth 0 against 0.5 changes the signal by %.1f dB re itself", d));
        for (int m = 0; m < 3; ++m)
        {
            if ((s == 13 || s == 14) && m > 0) continue;
            auto p = plain(); p.cutoffHz = 900.0f; p.unison = 2; p.detuneCents = 10.0f; p.stereoSpread = 0.6f; p.osc2Level = 0.5f; p.slots[8] = { s, 7, 0, 0.5f }; p.slots[12] = { s, 2, 5, 0.6f }; p.slots[15] = { 3, 1, s, 0.02f };
            for (auto& c : p.moverClock) { c.mode = m; c.beats = 0.21f; } p.moverClock[0].beats = 0.0f; p.moverClock[0].hz = 13.0f; p.lfo3Shape = 5; p.lfo3FadeMs = 90.0f; p.curveLoop[0] = p.curveLoop[1] = 0.3f; p.curve[0].bend[0] = 0.5f; p.steps.glide = 0.4f; p.steps.swingPct = 62.0f; p.env3 = p.env4 = { 0.03f, 0.05f, 0.4f, 0.02f };
            for (int i = 0; i < 32; ++i) p.steps.v[i] = std::sin (1.7f * (float) i);
            check (blockInvariant (p, busy(), 24000), std::string (kSrc[s - 12]) + ", " + kMode[m] + ": as source and as via, with stealing, bit-identical at all block sizes");
        }
    }
    {   // tied to the beat of the host: level steps at the right samples, whatever the start position, the tempo and the blocks
        for (double bpm : { 120.0, 133.7 }) for (double start : { 0.0, 3.37 })
        {
            const double spb = 60.0 * kFs / bpm; auto p = mover (17); auto host = [&] (wts::SynthEngine& e, int done) { e.setTransport (true, start + done / spb, bpm); };
            const auto ev = kHigh; const auto x = render (p, ev, 96000, [] { return 512; }, kFs, {}, host); bool same = true, right = true; double worst = 0.0;
            for (int b : { 1, 17, 1000 }) same = same && render (p, ev, 96000, [b] { return b; }, kFs, {}, host) == x;
            for (int k = 2; k < 200; ++k)
            {
                const double at = (k * 0.25 - start) * spb; if (at < 4000.0 || at > 90000.0) continue;
                const double before = sourceAt (x.l, (int) at - 400, ref), later = sourceAt (x.l, (int) at + 1500, ref), want = (k & 1) == 0 ? 1.0 : -1.0; worst = std::max ({ worst, std::abs (before + want), std::abs (later - want) }); right = worst < 0.08;
            }
            check (same && right, fmt ("steps at %.1f BPM from beat %.2f: every step starts on its sixteenth (largest error of the value 8 ms before / 31 ms after: %.3f), bit-identical at all block sizes", bpm, start, worst));
        }
        auto p = mover (15); p.moverClock[1].beats = 4.0f; p.curve[0].n = 2; p.curve[0].y[0] = -1.0f; p.curve[0].y[1] = 1.0f; const double spb = 24000.0;      // a ramp over one bar, then the host jumps back
        const auto x = render (p, kHigh, 96000, [] { return 480; }, kFs, {}, [&] (wts::SynthEngine& e, int done) { e.setTransport (true, done < 48000 ? 1.0 + done / spb : 0.5 + (done - 48000) / spb, 120.0); }).l;
        const double a = sourceAt (x, 24000, ref), b = sourceAt (x, 47000, ref), c = sourceAt (x, 72000, ref); check (std::abs (a - 0.0) < 0.05 && std::abs (b - 0.48) < 0.05 && std::abs (c + 0.25) < 0.05, fmt ("curve over a bar follows the position, also after a jump: %.2f / %.2f / %.2f (0.00 / 0.48 / -0.25)", a, b, c));
        auto q = mover (17); std::vector<Ev> late { { 31111, { 0x90, 84, 100 } } }; const auto y = render (q, late, 96000).l; double worst = 0.0;     // host stands still: the first note after a rest is beat 0
        for (int k = 1; k < 8; ++k) worst = std::max (worst, std::abs (sourceAt (y, 31111 + 6000 * k + 1500, ref) - ((k & 1) == 0 ? 1.0 : -1.0))); check (worst < 0.08, fmt ("host stopped: the pattern starts with the first note (largest error %.3f)", worst));
    }
    auto differ = [] (const char* what, const P& a, const P& b, double floor = -20.0, int total = 96000)
    { std::vector<Ev> ev { { 0, { 0x90, 84, 100 } }, { 60000, { 0x80, 84, 0 } } }; const double d = diffDb (render (a, ev, total).l, render (b, ev, total).l, 0); check (d > floor, std::string (what) + fmt (": changes the signal by %.1f dB re itself", d)); };
    {   // LFO 3
        auto with = [] (const std::function<void (P&)>& f) { auto p = mover (12); p.moverClock[0].beats = 0.0f; f (p); return p; };
        std::vector<Vec> shapes; double least = 100.0; for (int s = 0; s < 7; ++s) { shapes.push_back (render (with ([s] (P& p) { p.lfo3Shape = s; }), kHigh, 96000).l); for (int o = 0; o < s; ++o) least = std::min (least, diffDb (shapes[(size_t) o], shapes.back(), 0)); }
        check (least > -30.0, fmt ("lfo3_shape: all seven differ, the closest two by %.1f dB", least));
        differ ("lfo3_rate 0.5 against 5 Hz", with ([] (P& p) { p.moverClock[0].hz = 0.5f; }), with ([] (P& p) { p.moverClock[0].hz = 5.0f; }));
        differ ("lfo3_sync free against 1/4", with ([] (P&) {}), with ([] (P& p) { p.moverClock[0].beats = 1.0f / 1.7f; }));
        differ ("lfo3_phase 0 against 0.5", with ([] (P&) {}), with ([] (P& p) { p.lfo3Phase = 0.5f; }));
        differ ("lfo3_fade 0 against 4 s", with ([] (P&) {}), with ([] (P& p) { p.lfo3FadeMs = 4000.0f; }));
        const auto once = render (with ([] (P& p) { p.moverClock[0].mode = 2; p.lfo3Shape = 4; }), kHigh, 96000).l; const double a = sourceAt (once, 12000, ref), b = sourceAt (once, 40000, ref), c = sourceAt (once, 90000, ref);
        check (std::abs (a) < 0.05 && c > 0.9 && std::abs (b - c) < 0.05, fmt ("lfo3_mode once: a ramp of half a second runs through and holds its end: %.2f / %.2f / %.2f", a, b, c));
        std::vector<Ev> two { { 0, { 0x90, 84, 100 } }, { 17000, { 0x80, 84, 0 } }, { 31000, { 0x90, 84, 100 } } }; const auto free = render (with ([] (P&) {}), two, 60000).l, key = render (with ([] (P& p) { p.moverClock[0].mode = 1; }), two, 60000).l;
        double df = 0, dk = 0; for (int t = 2000; t < 16000; t += 1000) { df = std::max (df, std::abs (sourceAt (free, 31000 + t, ref) - sourceAt (free, t, ref))); dk = std::max (dk, std::abs (sourceAt (key, 31000 + t, ref) - sourceAt (key, t, ref))); }
        check (dk < 0.05 && df > 0.5, fmt ("lfo3_mode per note: the second note moves like the first (%.3f), running it does not (%.2f)", dk, df));
    }
    for (int e = 13; e < 15; ++e)      // envelopes
    {
        const std::string id = e == 13 ? "env3" : "env4"; auto with = [e] (float a, float d, float s, float r) { auto p = mover (e); p.amp.release = 1.0f; (e == 13 ? p.env3 : p.env4) = { a, d, s, r }; return p; }; const auto base = with (0.05f, 0.3f, 0.5f, 0.3f);
        differ ((id + "_a 1 ms against 1 s").c_str(), with (0.001f, 0.3f, 0.5f, 0.3f), with (1.0f, 0.3f, 0.5f, 0.3f)); differ ((id + "_d 0.05 against 2 s").c_str(), with (0.05f, 0.05f, 0.1f, 0.3f), with (0.05f, 2.0f, 0.1f, 0.3f), -25.0);
        differ ((id + "_s 0 against 1").c_str(), with (0.05f, 0.3f, 0.0f, 0.3f), with (0.05f, 0.3f, 1.0f, 0.3f)); differ ((id + "_r 0.01 against 5 s").c_str(), with (0.05f, 0.3f, 1.0f, 0.01f), with (0.05f, 0.3f, 1.0f, 5.0f), -30.0);
        const auto x = render (base, kHigh, 96000).l; const double hold = sourceAt (x, 90000, ref), top = sourceAt (x, 2700, ref); check (std::abs (hold - 0.5) < 0.03 && top > 0.85, id + fmt (": top %.2f, then the sustain level %.2f", top, hold));
    }
    for (int c = 0; c < 2; ++c)        // curves
    {
        const std::string id = "curve" + std::to_string (c + 1); auto with = [c] (const std::function<void (P&, wts::CurveShape&)>& f) { auto p = mover (15 + c); p.moverClock[1 + c].beats = 1.0f; f (p, p.curve[c]); return p; }; const auto base = with ([] (P&, auto&) {});
        differ ((id + "_sync 1/4 against 1/2").c_str(), base, with ([c] (P& p, auto&) { p.moverClock[1 + c].beats = 2.0f; }));
        differ ((id + "_rate 0.5 against 3 Hz").c_str(), with ([c] (P& p, auto&) { p.moverClock[1 + c].beats = 0.0f; }), with ([c] (P& p, auto&) { p.moverClock[1 + c] = { 0, 0.0f, 3.0f }; }));
        differ ((id + "_mode running against once").c_str(), base, with ([c] (P& p, auto&) { p.moverClock[1 + c].mode = 2; }));
        differ ((id + "_loop 0 against 0.9").c_str(), with ([c] (P& p, auto&) { p.moverClock[1 + c].mode = 1; }), with ([c] (P& p, auto&) { p.moverClock[1 + c].mode = 1; p.curveLoop[c] = 0.9f; }));
        differ ((id + "_n 2 against 3 points").c_str(), with ([] (P&, auto& k) { k.n = 2; }), base); differ ((id + ": middle point at 0.1 against 0.9").c_str(), with ([] (P&, auto& k) { k.x[1] = 0.1f; }), with ([] (P&, auto& k) { k.x[1] = 0.9f; }));
        differ ((id + ": middle point -1 against +1").c_str(), with ([] (P&, auto& k) { k.y[1] = -1.0f; }), base); differ ((id + ": bend -1 against +1").c_str(), with ([] (P&, auto& k) { k.bend[0] = -1.0f; }), with ([] (P&, auto& k) { k.bend[0] = 1.0f; }));
    }
    {   // the curve itself
        wts::CurveShape k; k.n = 4; const float xs[] { 0.0f, 0.25f, 0.5f, 1.0f }, ys[] { -1.0f, 0.5f, -0.25f, 1.0f }; for (int i = 0; i < 4; ++i) { k.x[i] = xs[i]; k.y[i] = ys[i]; } k.bend[1] = 0.8f; k.bend[2] = -0.8f; bool hit = true, inside = true;
        for (int i = 0; i < 4; ++i) hit = hit && std::abs (k.at (xs[i]) - ys[i]) < 1.0e-4f; for (int i = 0; i <= 1000; ++i) inside = inside && std::abs (k.at (0.001f * (float) i)) <= 1.0f; check (hit && inside, "curve: goes through its points and stays inside -1..1, whatever the bend");
        k.x[1] = 0.9f; k.x[2] = 0.2f; bool ok = true; for (int i = 0; i <= 1000; ++i) ok = ok && std::isfinite (k.at (0.001f * (float) i)); check (ok && k.xAt (2) >= k.xAt (1), "curve: points in the wrong order do no harm");
        k = {}; bool loops = true; for (double q : { 1.0, 1.3, 1.69 }) loops = loops && std::abs (wts::curveValue (k, q, false, 0.3f) - wts::curveValue (k, q + 0.7, false, 0.3f)) < 1.0e-4f; check (loops && std::abs (wts::curveValue (k, 1.0, false, 0.3f) - k.at (0.3f)) < 1.0e-5f, "loop start 0.3: after the first pass only the part behind it repeats");
    }
    {   // steps
        auto with = [] (const std::function<void (P&)>& f) { auto p = mover (17); for (int i = 0; i < 32; ++i) p.steps.v[i] = std::sin (2.3f * (float) i); f (p); return p; }; const auto base = with ([] (P&) {});
        differ ("step_rate 1/16 against 1/8", base, with ([] (P& p) { p.moverClock[3].beats = 0.5f; })); differ ("step_n 16 against 13", with ([] (P& p) { p.steps.n = 3; }), with ([] (P& p) { p.steps.n = 4; }));
        differ ("step_smooth 0 against 1", mover (17), [] { auto p = mover (17); p.steps.glide = 1.0f; return p; }()); differ ("step_swing 50 against 75 %", mover (17), [] { auto p = mover (17); p.steps.swingPct = 75.0f; return p; }());
        differ ("step_mode running against once", with ([] (P& p) { p.steps.n = 3; }), with ([] (P& p) { p.steps.n = 3; p.moverClock[3].mode = 2; }));
        differ ("one step -1 against +1", with ([] (P& p) { p.steps.v[2] = -1.0f; }), with ([] (P& p) { p.steps.v[2] = 1.0f; }), -25.0);
        float worst = 0.0f; auto g = base.steps; g.glide = 1.0f; for (int i = 1; i < 16000; ++i) worst = std::max (worst, std::abs (wts::stepValue (g, 0.001 * i, false, false) - wts::stepValue (g, 0.001 * (i - 1), false, false))); check (worst < 0.005f, fmt ("full glide has no jump (largest step in 1/1000 of a step: %.4f)", worst));
    }
    {   // suggestions and the shifted length
        std::vector<std::vector<float>> all; bool ok = true; static const char* const nm[] = { "Euclid", "Fibonacci", "Collatz", "pi" };
        for (int s = 0; s < 4; ++s) { int same = 0; std::vector<float> last; for (int v = 0; v < 12; ++v) { std::vector<float> x (32, 9.0f); wts::suggestSteps (s, v, 16, x.data()); float lo = 9, hi = -9; for (int i = 0; i < 16; ++i) { lo = std::min (lo, x[(size_t) i]); hi = std::max (hi, x[(size_t) i]); } ok = ok && lo >= -1.0f && hi <= 1.0f && hi - lo > 0.7f && x[16] == 9.0f; same += x == last; last = x; if (v == 0) all.push_back (x); } check (same == 0, std::string (nm[s]) + ": twelve variants in a row, each different from the one before"); }
        check (ok, "suggestions: values inside -1..1, with a real range, only the asked number of steps written"); check (all[0] != all[1] && all[1] != all[2] && all[2] != all[3], "the four sequences differ");
        const auto L = [] (int a, int b) { return wts::offsetLength (a, b); }; bool off = true; for (int m : { 8, 16, 32, 64, 128 }) for (int n = 1; n <= 32; ++n) { const int k = L (n, m); off = off && k >= 3 && k <= 32 && m % k != 0; }
        check (off && L (16, 16) == 13 && L (8, 16) == 5 && L (32, 32) == 29 && L (13, 16) == 13, fmt ("follow the melody: the length never divides the melody (16 -> %d, 8 -> %d, 32 -> %d)", L (16, 16), L (8, 16), L (32, 32)));
    }
    {   // new targets, moved by LFO 3
        struct T { const char* name; int dst; float depth; std::function<void (P&)> set; };
        const std::vector<T> ts { { "width", 26, 1.0f, [] (P& p) { p.osc2Level = 0.7f; } }, { "osc 3 level", 27, 1.0f, [] (P&) {} }, { "osc 3 pitch", 28, 0.5f, [] (P& p) { p.osc3Level = 0.7f; } }, { "osc 3 position", 29, 1.0f, [] (P& p) { p.osc3Level = 0.7f; } },
                                  { "PM depths", 30, 1.0f, [] (P& p) { p.osc3Level = 0.5f; p.osc3Route = 1; p.osc3Semi = 12.0f; } }, { "timbre drift", 31, 1.0f, [] (P& p) { p.wtPos = 0.4f; p.timbreRate = 1.0f; } } };
        for (const auto& t : ts)
        {
            auto p = plain(); p.lfo3Shape = 2; p.moverClock[0] = { 0, 0.0f, 3.0f }; t.set (p); auto z = p; p.slots[13] = { 12, t.dst, 0, t.depth }; const auto a = render (z, note (60), 48000), b = render (p, note (60), 48000);
            const double d = std::max (diffDb (a.l, b.l, 2400), diffDb (a.r, b.r, 2400)); check (d > -20.0 && finite (b.l, 4.0f), std::string ("target ") + t.name + fmt (": depth 0 against 1 changes the signal by %.1f dB re itself", d));
            p.unison = 2; p.detuneCents = 9.0f; p.stereoSpread = 0.5f; p.osc2Level = 0.5f; p.osc3Level = 0.4f; p.lfo3Shape = 0; p.moverClock[0].hz = 17.0f; check (blockInvariant (p, busy(), 24000), std::string ("target ") + t.name + ": bit-identical at all block sizes");
        }
        auto p = plain(); p.pmDepth = 0.4f; auto q = p; q.slots[8] = { 10, 30, 0, -1.0f }; q.macroMotion = 1.0f; auto z = p; z.pmDepth = 0.0f; const double d = diffDb (render (z, note (48), 48000).l, render (q, note (48), 48000).l, 9600); check (d < -40.0, fmt ("PM depths at -1 switch the modulation off (rest %.0f dB)", d));
    }
    check (heapInRender == 0, fmt ("no heap call inside setParams / setTransport / render in all of this (%lld)", heapInRender));
}

// ---- second engine inside the voice (docs/Messung-Motor-2.md); artificial signals only
static wts::spec::Sound modelOf (const std::vector<Vec>& recordings)
{
    wts::spec::Sound s; for (auto& x : recordings) { wts::spec::Model m; wts::spec::AnalysisInfo i; wts::spec::AnalysisOptions o; o.trim = false; if (wts::spec::analyse (x.data(), (int) x.size(), kFs, m, i, o)) s.zones.push_back (m); }
    std::sort (s.zones.begin(), s.zones.end(), [] (auto& a, auto& b) { return a.rootHz < b.rootHz; }); return s;
}
static void testSpectral()
{
    std::puts ("second engine: recording as a source of the voice"); using P = wts::Params; using S = wts::SpectralParams;
    const auto voiceX = art::artVoice (2.0, hzOf (48)); const auto sung = modelOf ({ voiceX, art::artVoice (2.0, hzOf (60)) }), glass = modelOf ({ art::artGlass (2.0) });
    check (sung.valid() && glass.valid(), "models built"); const long long before = heapInRender;
    auto load = [&] (const wts::spec::Sound* a, const wts::spec::Sound* b) { return [a, b] (wts::SynthEngine& e) { e.setSound (0, a); e.setSound (1, b); }; };
    const auto both = load (&sung, &glass), one = load (&sung, nullptr), none = load (nullptr, nullptr);
    auto spc = [] (float level = 1.0f) { auto p = plain(); p.osc1Level = 0.0f; p.spc.v[S::level] = level; return p; };
    auto run = [&] (const P& p, const std::vector<Ev>& ev, int n = 48000, const std::function<void (wts::SynthEngine&)>& s = {}) { return render (p, ev, n, [] { return 512; }, kFs, s ? s : both); };
    {   // off = nothing, and nothing loaded = nothing
        auto p = plain(); p.osc2Level = 0.4f; p.unison = 3; p.detuneCents = 8.0f; const auto a = render (p, busy(), 48000), b = run (p, busy()); check (a == b, "level 0: bit-identical, whether or not a sound is loaded");
        auto q = p; q.spc.v[S::level] = 1.0f; check (run (q, busy(), 48000, none) == a, "level 1 without a sound: bit-identical");
        const double lp = rms (run (plain(), note (48)).l, 9600, 48000), ls = rms (run (spc(), note (48)).l, 9600, 48000); check (std::abs (dB (ls / lp)) < 3.0, fmt ("level 1 is about as loud as oscillator 1 (%+.1f dB)", dB (ls / lp)));
        q = plain(); q.osc1Level = 0.0f; check (rms (run (q, note (48), 48000, none).l, 4800, 48000) < 1.0e-6, "osc1_level 0 silences oscillator 1"); q.osc1Level = 0.5f; check (std::abs (dB (rms (run (q, note (48)).l, 9600, 48000) / lp) + 6.02) < 0.05, "osc1_level 0.5 = -6 dB");
        q = plain(); q.osc1Level = 0.0f; q.osc2Level = 0.7f; q.voiceWidth = 1.0f; const auto w = run (q, note (60)); check (std::abs (dB (rms (w.l, 9600, 48000) / rms (w.r, 9600, 48000))) < 1.0, "width with oscillator 1 turned off stays in the centre");
    }
    {   // default = the recording: against the model played on its own, and against the signal
        auto p = spc(); p.amp = { 0.001f, 0.3f, 1.0f, 0.1f }; auto a = run (p, note (48), 96000); { const float g = (float) (rms (voiceX, 9600, 90000) / rms (a.l, 9600, 90000)); for (auto* x : { &a.l, &a.r }) for (float& v : *x) v *= g; } const double d = wts::spec::spectralDistance (voiceX, a.l), alone = wts::spec::spectralDistance (voiceX, wts::spec::renderNatural (sung.zones[0], 0));
        check (d < alone + 0.5, fmt ("default settings at the recorded pitch: %.1f dB from the recording (the model alone %.1f)", d, alone)); check (a.l == a.r, "and mono");
    }
    {   // every control 0 against 1, on the knob and through the matrix
        struct C { const char* name; int k; float lo, hi; bool glassOnly; }; const C cs[] { { "level", S::level, 0.2f, 1.0f, false }, { "pitch", S::semi, 0.0f, 7.0f, false }, { "position", S::pos, 0.1f, 0.8f, false }, { "tempo", S::tempo, 0.0f, 2.0f, false }, { "tone / breath", S::tone, 0.0f, 1.0f, false }, { "formant", S::formant, 0.0f, 7.0f, false }, { "formant follows key", S::track, 0.0f, 1.0f, false }, { "natural pitch", S::nature, 0.0f, 1.0f, false }, { "width", S::width, 0.0f, 1.0f, false }, { "stretch", S::stretch, 1.0f, 1.2f, false }, { "even / odd", S::evenOdd, -1.0f, 1.0f, false }, { "tilt", S::tilt, -6.0f, 6.0f, false }, { "A -> B", S::morph, 0.0f, 1.0f, false } };
        for (auto& c : cs)
        {
            auto p = spc(); p.spc.v[S::tempo] = 0.5f; auto q = p; p.spc.v[c.k] = c.lo; q.spc.v[c.k] = c.hi; const int n = c.k == S::track ? 54 : 48; const auto a = run (p, note (n)), b = run (q, note (n)); const double d = std::max (diffDb (a.l, b.l, 4800), diffDb (a.r, b.r, 4800));
            check (d > -14.0 && finite (b.l, 4.0f), std::string (c.name) + fmt (": 0 against 1 changes the signal by %.1f dB re itself", d));
            auto z = spc(); z.spc.v[S::tempo] = 0.5f; if (c.k == S::level) z.spc.v[0] = 0.0f; auto m = z; const float depth = c.k == S::nature ? -1.0f : 1.0f; m.lfo3Shape = 2; m.moverClock[0] = { 0, 0.0f, 3.0f }; z.lfo3Shape = 2; z.moverClock[0] = m.moverClock[0]; m.slots[13] = { 12, 34 + c.k, 0, depth };
            const auto za = run (z, note (n)), mb = run (m, note (n)); const double dm = std::max (diffDb (za.l, mb.l, 4800), diffDb (za.r, mb.r, 4800)); check (dm > -17.0 || c.k == S::level, std::string ("  as a target of the matrix") + fmt (": %.1f dB", dm)); if (c.k == S::level) check (rms (mb.l, 4800, 48000) > 0.005, "  the matrix alone can switch the engine on");
            m.lfo3Shape = 0; m.moverClock[0].hz = 17.0f; m.unison = 2; m.osc1Level = 0.4f; m.osc2Level = 0.3f; const auto ref = render (m, busy(), 24000, [] { return 1; }, kFs, both); bool same = true; unsigned r = 5; for (int bs : { 17, 64, 480, 512, 1000, 4096, 0 }) same = same && render (m, busy(), 24000, [&] { return bs > 0 ? bs : 1 + (int) ((r = r * 1103515245u + 12345u) >> 16) % 700; }, kFs, both) == ref; check (same, "  bit-identical at all block sizes");
        }
        auto p = plain(), q = p; q.osc1Level = 0.0f; q.slots[3] = { 10, 33, 0, 1.0f }; q.macroMotion = 1.0f; check (diffDb (run (p, note (48)).l, run (q, note (48)).l, 9600) < -60.0, "matrix target oscillator 1 level brings it back");
        p = spc(); q = p; q.spc.post = true; p.cutoffHz = q.cutoffHz = 400.0f; const auto a = run (p, note (48)), b = run (q, note (48)); check (dB (amp (b.l, 6 * hzOf (48), 9600, 32768) / amp (a.l, 6 * hzOf (48), 9600, 32768)) > 6.0, "behind the filters a closed filter does not touch it");
        q = p = spc(); q.spc.saving = true; p.spc.v[S::semi] = q.spc.v[S::semi] = -12.0f; check (! (run (p, note (48)) == run (q, note (48))), "saving mode uses fewer partials"); q = p = spc(); q.spc.mode = 2; check (diffDb (run (p, note (48)).l, run (q, note (48)).l, 4800) > -14.0, "harmonic / free can be switched");
    }
    {   // playing: mono, legato, stealing, retrigger, sample rates; no clicks; a sound exchanged while it sounds
        auto click = [] (const Vec& x, int from, int to) { float m = 0; for (int i = from; i < to; ++i) m = std::max (m, std::abs (x[(size_t) i] - 2 * x[(size_t) (i - 1)] + x[(size_t) (i - 2)])); return m; };
        for (int mode : { 0, 1, 2 })
        {
            auto p = spc(); p.voiceMode = mode; p.glideSec = 0.05f; std::vector<Ev> ev { { 0, { 0x90, 48, 100 } }, { 20000, { 0x90, (juce::uint8) (mode == 0 ? 48 : 55), 100 } } }; const auto a = run (p, ev, 40000);
            const float at = click (a.l, 19990, 20300), rest = std::max (click (a.l, 8000, 19000), click (a.l, 24000, 39000)); check (at < 1.6f * rest, std::string (mode == 0 ? "same key again" : mode == 1 ? "mono retrigger" : "legato") + fmt (": no click (%.4f against %.4f elsewhere)", (double) at, (double) rest));
        }
        auto p = spc (0.6f); p.spc.v[S::width] = 0.6f; std::vector<Ev> many; for (int i = 0; i < 24; ++i) many.push_back ({ i * 700, { 0x90, (juce::uint8) (36 + 2 * i), 100 } }); const auto big = run (p, many); check (finite (big.l, 1.01f) && finite (big.r, 1.01f), "24 notes on 16 voices: finite, below the ceiling");
        const auto swapped = render (spc(), note (48), 48000, [] { return 480; }, kFs, one, [&] (wts::SynthEngine& e, int at) { if (at == 24000) { const bool c = counting; counting = false; e.setSound (0, &glass); counting = c; } });
        check (click (swapped.l, 23900, 24200) < 2.0f * click (swapped.l, 25000, 47000) + 0.02f && diffDb (swapped.l, run (spc(), note (48), 48000, one).l, 30000) > -10.0, "another sound while a note is held: heard, no click");
        for (double fs : { 44100.0, 96000.0 }) { const auto a = render (spc(), note (48), (int) fs, [] { return 512; }, fs, one); const double e0 = amp (a.l, 2 * hzOf (48), (int) (0.2 * fs), (int) (0.5 * fs), fs); check (std::abs (dB (e0 / amp (run (spc(), note (48), 48000, one).l, 2 * hzOf (48), 9600, 24000))) < 1.5, fmt ("same sound at %.0f Hz", fs)); }
        wts::SynthEngine copy; copy.setSound (0, &sung); auto twin = std::make_unique<wts::SynthEngine> (copy); check (twin->sound (0) != nullptr && twin->sound (0)->zones.size() == 2, "a copied engine keeps its sounds");
    }
    check (heapInRender == before, fmt ("no heap call inside setParams / render (%lld)", heapInRender - before));
}
static void measureSpectralCpu()
{
    using S = wts::SpectralParams; const auto sung = modelOf ({ art::artVoice (2.0, hzOf (48)), art::artVoice (2.0, hzOf (60)) }), glass = modelOf ({ art::artGlass (2.0) }); std::puts ("16 voices, Block 512, 48 kHz: % eines Kerns");
    auto row = [&] (const char* name, const wts::Params& p, int base)
    {
        std::vector<Ev> ev; for (int i = 0; i < 16; ++i) ev.push_back ({ 0, { 0x90, (juce::uint8) (base + i), 100 } }); auto eng = std::make_unique<wts::SynthEngine>(); eng->setSound (0, &sung); eng->setSound (1, &glass); eng->setParams (p); eng->prepare (kFs);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; for (auto& e : ev) m.addEvent (e.b, 3, 0); double best = 1e9; for (int rep = 0; rep < 4; ++rep) { const auto t0 = std::chrono::steady_clock::now(); for (int k = 0; k < 94; ++k) { eng->render (b, m, 0, 512); m.clear(); } best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / (94 * 512 / kFs)); } std::printf ("  %-44s %5.1f\n", name, 100 * best);
    };
    auto p = plain(); row ("Osz. 1 allein (Motor aus)", p, 36); auto q = p; q.osc1Level = 0; row ("Osz. 1 auf 0", q, 36); q.spc.v[S::level] = 1; row ("Aufnahme allein, C2..", q, 36); row ("Aufnahme allein, C4..", q, 60); q.spc.saving = true; row ("  Sparmodus, C2..", q, 36); q.spc.saving = false; q.spc.v[S::width] = 0.7f; row ("  mit Breite, C2..", q, 36); q.spc.v[S::morph] = 0.5f; q.spc.v[S::tilt] = 2; q.spc.v[S::stretch] = 1.05f; row ("  A und B halb, verbogen, C2..", q, 36);
}

// Shared arithmetic of the recording voice and the effects: four floats or two doubles at a time have to give the bits of the plain form, for every block size and after a restart
static void testSameBits()
{
    std::puts ("side by side arithmetic: same bits as the plain form, every block size, restart"); std::mt19937 rnd (11); auto any = [&] (float a, float b) { return a + (b - a) * (float) (rnd() / 4294967296.0); }; constexpr int N = 24000;
    {
        { bool same = true; for (int k = 0; k < 20000; ++k) { float x[4], y[4]; for (float& q : x) q = any (-140.0f, 140.0f); wts::spec::fastExp2 (wts::F4::load (x)).store (y); for (int j = 0; j < 4; ++j) same = same && y[j] == wts::spec::fastExp2 (x[j]); } check (same, "2 to the x"); }
        wts::Tpt2Pair pair; wts::Tpt2 l, r; wts::Lr4 k; bool same = true; for (int i = 0; i < N; ++i) { if (i % 160 == 0) k.setFreq (any (60, 8000), kFs); const double x = any (-1, 1), y = any (-1, 1); double a[2], b[2], lp[2], hp[2]; wts::D2 p, q; pair.process (wts::D2::of (x, y), wts::D2::all (k.a1), wts::D2::all (k.a2), wts::D2::all (k.a3), p, q); p.store (a); q.store (b); l.process (x, k.a1, k.a2, k.a3, lp[0], hp[0]); r.process (y, k.a1, k.a2, k.a3, lp[1], hp[1]); same = same && a[0] == lp[0] && a[1] == lp[1] && b[0] == hp[0] && b[1] == hp[1]; } check (same, "filter section, left and right together");
    }
    Vec noise ((size_t) N * 2); for (size_t i = 0; i < noise.size(); ++i) noise[i] = i < noise.size() / 2 ? any (-0.5f, 0.5f) : 0.0f;
    // one render per block size; `use` gets the block and its place, `again` puts the module back to the start
    auto blocks = [&] (const std::string& name, const std::function<void (float*, float*, int, int)>& use, const std::function<void()>& again)
    {
        Vec first; bool same = true, sounds = false;
        for (int size : { 512, 1, 17, 64, 512 })
        {
            again(); Vec x (noise.begin(), noise.end()); for (int at = 0; at < N;) { int m = std::min (size, N - at); if (at < N / 2) m = std::min (m, N / 2 - at); use (x.data() + at, x.data() + N + at, m, at); at += m; }
            if (first.empty()) first = x; else same = same && x == first; for (float q : x) sounds = sounds || q != 0.0f;
        }
        check (same && sounds, name + ": blocks of 1, 17, 64 and 512 and a new start are the same");
    };
    const auto sung = modelOf ({ art::artVoice (2.0, hzOf (48)), art::artVoice (2.0, hzOf (60)) }), glass = modelOf ({ art::artGlass (2.0) }); static wts::spec::NoiseBank bank; bank.prepare (kFs); auto voice = std::make_unique<wts::spec::Voice>();
    blocks ("recording", [&] (float* l, float* r, int n, int at)
    {
        wts::spec::Settings q; q.hz = 150.0f; q.partials = at < N / 2 ? 192 : 6; q.width = at < N / 2 ? 0.0f : 0.7f; q.balance = 0.65f; q.tilt = -2.0f; std::fill (l, l + n, 0.0f); std::fill (r, r + n, 0.0f); voice->process (&sung, &glass, q, bank, kFs, l, r, n);      // most partials go silent half way
    }, [&] { voice->start (7); });
    auto hall = std::make_unique<wts::Reverb2>();
    blocks ("hall with octave", [&] (float* l, float* r, int n, int at) { wts::Reverb2Params q; q.mix = 0.6f; q.character = 5; q.shim = 0.6f; q.time = at < N / 2 ? 2.0f : 5.0f; hall->process (l, r, n, q); }, [&] { hall->prepare (kFs); });
}

// ------------------------------------------------------------------------------------------------ tempo: the bundled paths give the same bits as the plain ones
static bool same (double a, double b) { return a == b || (std::isnan (a) && std::isnan (b)); }

static void testTempo()
{
    std::puts ("\n== Tempo: bundled paths against the plain ones ==");
    std::mt19937 g (2026); auto rnd = [&] (double a, double b) { return a + (b - a) * ((double) (g() >> 5) / 134217728.0); };

    {   // table reads: four tables at once, and whole runs, against the read of a single table
        auto set = std::make_unique<wts::WavetableSet>(); set->buildClassic(); long long wrong = 0, wrongRun = 0;
        for (int k = 0; k < 20000; ++k)
        {
            const double ph = k % 50 == 0 ? 0.0 : (k % 50 == 1 ? std::nextafter (1.0, 0.0) : rnd (0, 1)); const float pos = k % 40 == 0 ? 0.0f : (k % 40 == 1 ? 1.0f : (float) rnd (-0.2, 1.2)); const bool nf = k % 3 == 0;
            const wts::WavetableSet::Mip m = set->mipFor (std::exp2 (rnd (-12, -1.1)));
            const float a = set->readMorph (ph, pos, m.level, nf); float want = a; if (m.w < 1.0f) { const float b = set->readMorph (ph, pos, m.level + 1, nf); want = b + (a - b) * m.w; }
            if (set->readMorphMip (ph, pos, m, nf) != want) ++wrong;
        }
        for (int k = 0; k < 3000; ++k)
        {
            using W = wts::WavetableSet; const int U = 1 + (int) (g() % 7), n = 1 + (int) (g() % W::kRun); const bool drift = k % 3 == 0, nf = k % 5 == 0; const double top = k % 7 == 0 ? 1.7 : 0.4;
            double phase[7], check1[7], ratio[7], mul[7], inc[W::kRun], back[W::kRun]; double* ph[7]; float pos[W::kRun] {};
            for (int u = 0; u < U; ++u) { phase[u] = check1[u] = k % 11 == 0 && u == 0 ? 1.0 : rnd (0, 1); ph[u] = &phase[u]; ratio[u] = rnd (0.9, 1.1); mul[u] = rnd (0.99, 1.01); }
            const double i0 = rnd (0.0001, top), i1 = rnd (0.0001, top); for (int i = 0; i < n; ++i) { inc[i] = i0 + (i1 - i0) * i / (double) W::kRun; back[i] = rnd (-0.2, 0.2); pos[i] = (float) rnd (-0.1, 1.1); }
            W::Places at[7], partner[7]; W::Frames fr; float o[W::kRun], o2[W::kRun]; W::runPhases (ph, ratio, mul, U, inc, n, at, drift ? back : nullptr, drift ? partner : nullptr); set->framesOf (pos, n, fr);
            for (int u = 0; u < U; ++u)
            {
                const W::Mip m = set->mipFor (std::min (0.49, i1)); set->readRun (at[u], fr, n, m, nf, o); if (drift) set->readRun (partner[u], fr, n, m, nf, o2);
                for (int i = 0; i < n; ++i)
                {
                    double q = check1[u]; if (drift) { q -= back[i]; q -= std::floor (q); }
                    if (o[i] != set->readMorphMip (q, pos[i], m, nf)) ++wrongRun;
                    if (drift) { q += W::kRippleShift; if (q >= 1.0) q -= 1.0; if (o2[i] != set->readMorphMip (q, pos[i], m, nf)) ++wrongRun; }
                    check1[u] += inc[i] * ratio[u] * mul[u]; check1[u] -= std::floor (check1[u]);
                }
                if (check1[u] != phase[u]) ++wrongRun;
            }
        }
        check (wrong == 0, fmt ("four tables at once = one after the other (20000 reads, %lld differ)", wrong));
        check (wrongRun == 0, fmt ("runs of samples = single samples, phases included (3000 runs, %lld differ)", wrongRun));
    }
    {   // filters: many lanes at once against Svf and Filter2 one by one
        long long wrong = 0; auto bank = std::make_unique<wts::VoiceFilterBank>(); constexpr int kLanes = 32;
        for (int round = 0; round < 60; ++round)
        {
            const int n = 1 + (int) (g() % kLanes), mode = round % 3; std::vector<wts::Svf> a ((size_t) n), a2; std::vector<F2> b ((size_t) n), b2; std::vector<int> type ((size_t) n); const double fs = round % 4 == 0 ? 96000.0 : 48000.0;
            auto tune = [&] (int k) { a[(size_t) k].setCoefficients (std::exp2 (rnd (4.4, 14.2)), rnd (0.02, 1.4), fs); b[(size_t) k].setCoefficients (std::exp2 (rnd (4.4, 14.2)), rnd (0, 1), rnd (0, 1), fs, rnd (0, 1)); b[(size_t) k].biasAdd = rnd (-0.2, 0.2); };
            for (int k = 0; k < n; ++k) { type[(size_t) k] = round % 6 == 5 ? (int) (g() % 5) : round % 6; a[(size_t) k].reset(); b[(size_t) k].reset(); tune (k); }
            a2 = a; b2 = b; const float loud = round % 5 == 0 ? 6.0f : 0.4f;
            for (int part = 0; part < 60; ++part)
            {
                float x[kLanes][16], want[kLanes][16]; const int from = (int) (g() % 8), to = from + 1 + (int) (g() % (unsigned) (16 - from));
                bank->clear();
                for (int k = 0; k < n; ++k)
                {
                    for (int i = 0; i < 16; ++i) x[k][i] = want[k][i] = part == 7 ? 0.0f : loud * (float) rnd (-1, 1);
                    const auto t = (F2::Type) type[(size_t) k]; const auto m = mode == 1 ? wts::Svf::Highpass : (mode == 2 ? wts::Svf::Bandpass : wts::Svf::Lowpass);
                    for (int i = from; i < to; ++i) { auto& f = a2[(size_t) k]; float y = m == wts::Svf::Highpass ? f.process<wts::Svf::Highpass> (x[k][i]) : (m == wts::Svf::Bandpass ? f.process<wts::Svf::Bandpass> (x[k][i]) : f.process<wts::Svf::Lowpass> (x[k][i])); if (t != F2::Off) y = b2[(size_t) k].process (t, y); want[k][i] = y; }
                    bank->add (a[(size_t) k], b[(size_t) k], type[(size_t) k], x[k]);
                }
                bank->process (mode == 1 ? wts::Svf::Highpass : (mode == 2 ? wts::Svf::Bandpass : wts::Svf::Lowpass), from, to);
                for (int k = 0; k < n; ++k) for (int i = 0; i < 16; ++i) if (! same (x[k][i], want[k][i])) ++wrong;
                if (part % 9 == 8) { const int k = (int) (g() % (unsigned) n); tune (k); a2[(size_t) k].copyCoefficients (a[(size_t) k]); b2[(size_t) k].copyCoefficients (b[(size_t) k]); b2[(size_t) k].biasAdd = b[(size_t) k].biasAdd; }
            }
        }
        check (wrong == 0, fmt ("filters of up to 32 lanes together = one by one (all types and modes, %lld samples differ)", wrong));
    }
    {   // what the engine keeps from one block to the next: against an engine that has to compute everything anew at every block, with changes in the middle of the control grid
        std::vector<std::pair<const char*, wts::Params>> cs; auto wide = [] { auto p = plain(); p.unison = 7; p.detuneCents = 14.0f; p.stereoSpread = 0.7f; p.cutoffHz = 1500.0f; p.filterEnvOct = 2.0f; p.resonance = 0.5f; return p; };
        { auto p = wide(); p.f2Type = 4; p.f2Drive = 0.5f; p.f2EnvOct = 2.0f; cs.push_back ({ "unison 7, Sallen-Key v2", p }); p.f2Type = 3; p.fltEnvStep = 2; p.driftCents = 3.0f; p.driftMode = 1; cs.push_back ({ "ladder v2, fine envelope, drift", p }); }
        { auto p = wide(); p.unison = 3; p.osc2Level = 0.7f; p.osc2Route = 1; p.osc3Level = 0.5f; p.osc3Route = 2; p.timbreDrift = 0.6f; p.voiceWidth = 0.5f; cs.push_back ({ "3 on 2 on 1, timbre drift, width", p }); }
        { auto p = wide(); p.warpAmt = 0.4f; p.syncRatio = 1.7f; p.ringMix = 0.3f; p.noiseLevel = 0.3f; p.clickLevel = 0.5f; p.subLevel = 0.4f; p.voiceSpread = 0.6f; cs.push_back ({ "warp, sync, ring, noise, click, sub", p }); }
        { auto p = wide(); p.voiceMode = 2; p.glideSec = 0.05f; p.lfoDest = 1; p.lfoDepth = 0.5f; p.lfoHz = 7.0f; p.slots[0] = { 1, 1, 0, 0.6f }; p.slots[1] = { 2, 3, 0, 0.5f }; p.preSat = 0.4f; cs.push_back ({ "legato, LFO, matrix", p }); }
        { auto p = plain(); p.voiceWidth = 0.7f; cs.push_back ({ "width alone", p }); }      // nothing moves: every kept value is asked for again
        for (int route = 0; route < 4; ++route)
        { auto p = wide(); p.unison = 1 + 2 * route; p.osc2Level = 0.6f; p.osc2Route = route; p.osc2Unison = 1 + route; p.osc2Detune = 12.0f; p.osc2Spread = 0.5f; p.osc2Pan = 0.2f; p.osc2Pulse = route == 0; p.osc3Level = 0.4f; p.osc3Route = route % 3; p.voiceWidth = route % 2 == 0 ? 0.6f : 0.0f; p.timbreDrift = route >= 2 ? 0.5f : 0.0f; p.warpAmt = route == 3 ? 0.3f : 0.0f; p.svfResComp = 0.7f; p.polyGlide = true; p.glideSec = 0.03f; p.slots[2] = { 2, 23, 0, 0.5f };
          static const char* const names[] { "oscillator 2 mixed, pulse, 3 mixed", "oscillator 2 on the phase of 1", "oscillator 2 as ring", "oscillator 2 synced" }; cs.push_back ({ names[route], p }); }
        std::vector<float> tab (2048 * 4); for (int f = 0; f < 4; ++f) for (int i = 0; i < 2048; ++i) { const double w = 2.0 * kPi * i / 2048.0; tab[(size_t) (f * 2048 + i)] = (float) (std::sin (w) + 0.3 * f * std::sin ((2.0 + f) * w)); }
        for (auto& [name, base] : cs)
        {
            auto run = [&, &base = base] (int block, bool anew)
            {
                auto eng = std::make_unique<wts::SynthEngine>(); eng->setParams (base); eng->prepare (kFs); eng->spareWavetables().buildFromFrames (tab.data(), 4);
                constexpr int total = 18000; const auto ev = busy(); Out o; o.l.resize (total); o.r.resize (total); juce::AudioBuffer<float> buf (2, 1024); juce::MidiBuffer midi; std::mt19937 r (5);
                for (int done = 0; done < total;)
                {
                    int n = std::min (block > 0 ? block : 1 + (int) (r() % 90), total - done); for (int stop : { 3001, 5005, 7003, 11111 }) if (done < stop) n = std::min (n, stop - done);      // both changes and swaps fall between two grid points
                    auto p = base; if (done >= 3001) { p.cutoffHz *= 0.6f; p.f2Res = 0.8f; p.uniWtSpread = 0.6f; } if (done >= 7003) { p.wtPos = 0.2f; p.stereoSpread = 0.2f; p.osc2Semi = 7.0f; }
                    if (done == 5005 || done == 11111) eng->publishSpareWavetables();
                    buf.clear(); midi.clear(); for (const auto& e : ev) if (e.t >= done && e.t < done + n) midi.addEvent (e.b, 3, e.t - done);
                    eng->setParams (p); if (anew) eng->forgetAll(); eng->render (buf, midi, 0, n);
                    for (int i = 0; i < n; ++i) { o.l[(size_t) (done + i)] = buf.getSample (0, i); o.r[(size_t) (done + i)] = buf.getSample (1, i); }
                    done += n;
                }
                return o;
            };
            const auto ref = run (512, true); bool ok = rms (ref.l, 0, 18000) > 1.0e-3; for (int b : { 512, 64, 17, 1, 0 }) ok = ok && run (b, false) == ref; ok = ok && run (1, true) == ref;
            check (ok, fmt ("%s: nothing stale at blocks of 512, 64, 17, 1 and mixed", name));
            auto rate = [&, &base = base] (bool anew)      // another sample rate on an engine that has already played
            {
                auto eng = std::make_unique<wts::SynthEngine>(); eng->setParams (base); juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; std::vector<float> out;
                for (auto [fs, up] : { std::pair { 48000.0, 0 }, { 96000.0, 0 }, { 48000.0, 0 }, { 96000.0, 12 }, { 44100.0, 0 } })      // an octave up at twice the rate: the same phase step per sample at another pitch
                {
                    eng->prepare (fs); if (anew) eng->forgetAll();
                    for (int k = 0; k < 12; ++k) { buf.clear(); midi.clear(); if (k == 0) for (int n : { 43, 55, 60 }) midi.addEvent (juce::MidiMessage::noteOn (1, n + up, (juce::uint8) 100), n - 40); if (k == 7) midi.addEvent (juce::MidiMessage::noteOff (1, 55 + up), 5); eng->render (buf, midi, 0, 512); out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 512); }
                }
                return out;
            };
            check (rate (false) == rate (true), fmt ("%s: nothing stale after another sample rate", name));
        }
    }
}

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    if (argc > 2 && std::string (argv[1]) == "measure")
    {
        const std::string w = argv[2];
        if (w == "filter") measureFilter();
        if (w == "res") measureResonance();
        if (w == "resscan") { const int t = argc > 3 ? std::atoi (argv[3]) : 4; scanResonance ((F2::Type) t, argc > 4 ? (float) std::atof (argv[4]) : 0.0f); }
        if (w == "osc2") measureOsc2();
        if (w == "tables") measureTables();
        if (w == "attack") measureAttack();
        if (w == "drift") measureDrift();
        if (w == "osc3") measureOsc3();
        if (w == "cpu") measureCpu();
        if (w == "spectral") measureSpectralCpu();
        return 0;
    }
    struct Choice      // "part <name>" or "except <names>"; without either every part runs
    {
        std::string mode, names; mutable int hits = 0;
        bool empty() const { return mode.empty(); }
        bool operator== (const char* part) const { const bool named = ("," + names + ",").find (std::string (",") + part + ",") != std::string::npos; hits += named; return named == (mode == "part"); }
    };
    const Choice only { argc > 2 ? argv[1] : "", argc > 2 ? argv[2] : "" };
    if (argc > 1 && (argc < 3 || (only.mode != "part" && only.mode != "except"))) { std::printf ("FAILED: unknown call \"%s\"\n", argv[1]); return 1; }
    if (only.empty() || only == "filter") testFilter();
    if (only.empty() || only == "osc2") testOsc2();
    if (only.empty() || only == "tables") testTables();
    if (only.empty() || only == "attack") testAttack();
    if (only.empty() || only == "drift") testDrift();
    if (only.empty() || only == "image") testImage();
    if (only.empty() || only == "osc3") testOsc3();
    if (only.empty() || only == "motion") testMotion();
    if (only.empty() || only == "spectral") testSpectral();
    if (only.empty() || only == "bits") testSameBits();
    if (only.empty() || only == "tempo") testTempo();
    if (only.mode == "part" && only.hits != 1) { std::printf ("FAILED: no part \"%s\"\n", only.names.c_str()); return 1; }
    std::printf (failures ? "FAILED (%d)\n" : "ALL PASSED\n", failures);
    return failures ? 1 : 0;
}
