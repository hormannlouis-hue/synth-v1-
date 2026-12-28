// Messbank (Sound-Plan Paket 0): rendert Presets offline durch den echten Prozessor (48 kHz) und misst die Kennzahlen
// aus dem Neon-Bericht. Kein Test (keine Pass/Fail-Schwellen), sondern ein Werkzeug:
//   WTSynthMeasure <ausgabeordner> [markdown-datei] [schnell]
// Schreibt WAVs (stereo, 24 Bit) und eine Markdown-Tabelle. Alle Zahlen sind Messwerte, kein Hoerurteil.
// Die dB-Korridore der Tabellenkoepfe sind Richtwerte aus dem Bericht (abgeleitete QA-Werte, keine Normen).
#include "PluginProcessor.h"
#include "Presets.h"
#include "FactoryPresets.h"
#include "Dice.h"
#include "Loudness.h"
#include "ArpLevel.h"
#include "Wavetable.h"
#include "WtGen.h"
#include "Fft.h"
#include "Crossover.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>
#include <complex>
#include <chrono>
#include <fstream>
#include <ctime>
#include <cstring>
#include <algorithm>

static constexpr double kSr = 48000.0;
static constexpr double kPi = 3.14159265358979323846;

static void setParam (WTSynthProcessor& p, const char* id, float plain)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

struct FakeHead : juce::AudioPlayHead
{
    double bpm = 140.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setBpm (bpm); i.setPpqPosition (0.0); i.setIsPlaying (false); return i;
    }
};

struct Stereo { std::vector<float> l, r; };

static Stereo renderNote (WTSynthProcessor& p, int note, int vel, double holdSec, double totalSec, int blk)
{
    FakeHead head; p.setPlayHead (&head);
    Stereo o; juce::AudioBuffer<float> b (2, blk); juce::MidiBuffer m;
    const int total = (int) (totalSec * kSr), hold = (int) (holdSec * kSr);
    for (int pos = 0; pos < total; pos += blk)
    {
        m.clear();
        if (pos == 0) { const juce::uint8 on[3] = { 0x90, (juce::uint8) note, (juce::uint8) vel }; m.addEvent (on, 3, 0); }
        if (hold >= pos && hold < pos + blk) { const juce::uint8 off[3] = { 0x80, (juce::uint8) note, 0 }; m.addEvent (off, 3, hold - pos); }
        b.clear();
        p.processBlock (b, m);
        o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + blk);
        o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + blk);
    }
    p.setPlayHead (nullptr); o.l.resize ((size_t) total); o.r.resize ((size_t) total); return o;
}

static double db20 (double v) { return 20.0 * std::log10 (v + 1e-30); }
static double db10 (double v) { return 10.0 * std::log10 (v + 1e-30); }
static double midiHz (int n) { return 440.0 * std::pow (2.0, (n - 69) / 12.0); }

static double rmsOf (const std::vector<float>& x, int a, int b)
{ double s = 0; for (int i = a; i < b; ++i) s += (double) x[(size_t) i] * x[(size_t) i]; return std::sqrt (s / std::max (1, b - a)); }

struct Spec { std::vector<double> mag; };   // Amplitude je Bin in Voll-Skala-Einheiten (Sinus der Amplitude A -> A), Hann
static constexpr int kFftOrder = 15, kN = 1 << kFftOrder;
static std::vector<double> ampSpec (const std::vector<float>& x, int from)
{
    std::vector<float> d ((size_t) kN * 2, 0.0f);
    for (int i = 0; i < kN; ++i) d[(size_t) i] = x[(size_t) (from + i)] * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) kN));
    juce::dsp::FFT fft (kFftOrder); fft.performFrequencyOnlyForwardTransform (d.data());
    std::vector<double> a ((size_t) kN / 2);
    for (int i = 0; i < kN / 2; ++i) a[(size_t) i] = 4.0 * (double) d[(size_t) i] / (double) kN;   // 2 / sum(hann) = 4/N
    return a;
}
static double binHz (int i) { return (double) i * kSr / (double) kN; }

// Spitzenfrequenz nahe f0 (parabolisch) und Pegel (Spitze im Band +-3 %), Amplitude
static void peakNear (const std::vector<double>& a, double f0, double& fMeas, double& amp)
{
    int lo = std::max (2, (int) (f0 * 0.7 / (kSr / kN))), hi = std::min ((int) a.size() - 2, (int) (f0 * 1.4 / (kSr / kN)) + 1);
    int k = lo; for (int i = lo; i <= hi; ++i) if (a[(size_t) i] > a[(size_t) k]) k = i;
    const double y0 = a[(size_t) k - 1], y1 = a[(size_t) k], y2 = a[(size_t) k + 1];
    const double den = y0 - 2.0 * y1 + y2, d = std::abs (den) > 1e-30 ? 0.5 * (y0 - y2) / den : 0.0;
    fMeas = binHz (k) + d * kSr / kN; amp = y1;
}
static double bandMax (const std::vector<double>& a, double f0, double f1)
{ double m = 0; for (size_t i = 1; i < a.size(); ++i) { const double f = binHz ((int) i); if (f >= f0 && f < f1) m = std::max (m, a[i]); } return m; }

// True Peak: 4x Oversampling per gefenstertem Sinc (8 Stuetzstellen je Seite), nur die 3 Zwischenphasen
static double truePeak (const std::vector<float>& x)
{
    double pk = 0; for (float v : x) pk = std::max (pk, (double) std::abs (v));
    static double w[3][16]; static bool init = false;
    if (! init)
    {
        for (int ph = 0; ph < 3; ++ph) for (int k = 0; k < 16; ++k)
        {
            const double t = (double) (k - 7) - (ph + 1) * 0.25;           // Abstand der Stuetzstelle k vom Zielpunkt
            const double s = std::abs (t) < 1e-9 ? 1.0 : std::sin (kPi * t) / (kPi * t);
            w[ph][k] = s * (0.5 + 0.5 * std::cos (kPi * t / 8.5));
        }
        init = true;
    }
    for (size_t n = 8; n + 9 < x.size(); ++n)
    {
        if (std::abs (x[n]) < 0.25 * pk && std::abs (x[n + 1]) < 0.25 * pk) continue;   // nur in der Naehe der Spitzen suchen
        for (int ph = 0; ph < 3; ++ph) { double s = 0; for (int k = 0; k < 16; ++k) s += w[ph][k] * x[n + (size_t) k - 7]; pk = std::max (pk, std::abs (s)); }
    }
    return pk;
}

// 4. Ordnung Butterworth-Tiefpass (zwei RBJ-Biquads), double
struct Lp4
{
    double b0[2], b1[2], b2[2], a1[2], a2[2], z1[2] {}, z2[2] {};
    explicit Lp4 (double fc)
    {
        const double q[2] = { 0.5411961, 1.3065630 }, w = 2.0 * kPi * fc / kSr;
        for (int i = 0; i < 2; ++i)
        {
            const double al = std::sin (w) / (2.0 * q[i]), c = std::cos (w), a0 = 1.0 + al;
            b0[i] = (1.0 - c) / 2.0 / a0; b1[i] = (1.0 - c) / a0; b2[i] = b0[i]; a1[i] = -2.0 * c / a0; a2[i] = (1.0 - al) / a0;
        }
    }
    double process (double x)
    {
        for (int i = 0; i < 2; ++i) { const double y = b0[i] * x + z1[i]; z1[i] = b1[i] * x - a1[i] * y + z2[i]; z2[i] = b2[i] * x - a2[i] * y; x = y; }
        return x;
    }
};

static double pearson (const std::vector<double>& a, const std::vector<double>& b, int from, int to)
{
    double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0; const int n = to - from;
    for (int i = from; i < to; ++i) { sa += a[(size_t) i]; sb += b[(size_t) i]; saa += a[(size_t) i] * a[(size_t) i]; sbb += b[(size_t) i] * b[(size_t) i]; sab += a[(size_t) i] * b[(size_t) i]; }
    const double cov = sab / n - sa / n * sb / n, va = saa / n - sa / n * sa / n, vb = sbb / n - sb / n * sb / n;
    return (va < 1e-18 || vb < 1e-18) ? 1.0 : cov / std::sqrt (va * vb);
}

static void writeWav (const juce::File& f, const Stereo& s)
{
    f.deleteFile();
    juce::WavAudioFormat fmt;
    if (auto os = f.createOutputStream())
        if (std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), kSr, 2, 24, {}, 0)); w)
        {
            os.release();
            const float* d[2] = { s.l.data(), s.r.data() };
            w->writeFromFloatArrays (d, 2, (int) s.l.size());
        }
}

struct Result
{
    std::string name, noteName; int note = 0; double f0 = 0;
    double fMeasA = 0, driftCt = 0, f0LevelDiffDb = 0;
    double h2 = -99, h3 = -99;                 // dB rel. f0 (Fensterspitze)
    double peakDbfs = 0, truePeakDbtp = 0, rmsDbfs = 0, crestDb = 0, ldrDb = 0;
    double corrLow = 1, corrFull = 1, monoLossDb = 0, monoLossLowDb = 0, dcDbfs = -200;
    double centroid[4] {}, centroidSpan = 0;
    double sub150Share = 0;                    // Anteil Energie < 150 Hz an der Gesamtenergie (Fenster A)
    double earlyAbove = 0, lateAbove = 0;      // Energieanteil > 2*f0 (0..85 ms bzw. Fenster A)
    double pitchT[7] {};                       // Frequenz-Spur (Nulldurchgaenge) bei 10,20,40,80,150,300,600 ms
    double settleMs = -1;                      // ms bis Frequenz dauerhaft innerhalb +-3 % (nur sinnvoll fuer Sinus-Bass)
    bool blockOk = true;
    double band[6] {};                         // Energie je Band rel. Gesamt (dB), Fenster A (Mono): <45, 45-90, 90-150, 150-500, 500-2k, >2k Hz
    double sm[3] {};                           // Seite/Mitte (dB) in 150-500, 500-2k, >2k Hz, Fenster A
    double env[6] {};                          // 50-ms-RMS rel. Spitzen-50-ms-RMS (dB) bei 0,1/0,25/0,5/1,0/1,5/2,0 s
};

static double centroidAt (const std::vector<float>& x, int from)
{
    // 8192-Fenster, Hann, DFT ueber FFT-Order 13
    const int n = 8192; std::vector<float> d ((size_t) n * 2, 0.0f);
    for (int i = 0; i < n; ++i) d[(size_t) i] = x[(size_t) (from + i)] * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) n));
    juce::dsp::FFT fft (13); fft.performFrequencyOnlyForwardTransform (d.data());
    double s = 0, sf = 0; for (int i = 1; i < n / 2; ++i) { const double p = (double) d[(size_t) i] * d[(size_t) i]; s += p; sf += p * (double) i * kSr / n; }
    return s > 0 ? sf / s : 0.0;
}

static void zeroCrossTrace (const std::vector<float>& x, double* out /*7*/)
{
    static const double tms[7] = { 10, 20, 40, 80, 150, 300, 600 };
    std::vector<double> t;                                   // steigende Nulldurchgaenge, interpoliert (s)
    for (size_t i = 1; i < x.size() && i < (size_t) (0.9 * kSr); ++i)
        if (x[i - 1] < 0 && x[i] >= 0) t.push_back (((double) i - 1.0 + (double) (-x[i - 1]) / (double) (x[i] - x[i - 1])) / kSr);
    for (int k = 0; k < 7; ++k)
    {
        out[k] = 0;
        for (size_t i = 1; i + 1 < t.size(); ++i) if (t[i] >= tms[k] * 1e-3) { out[k] = 1.0 / (t[i + 1] - t[i]); break; }
    }
}

static Result measure (const std::string& name, int program, int note, int vel, const juce::File& wavDir, bool variantUnison1, int blk = 512)
{
    auto make = [&] (std::unique_ptr<WTSynthProcessor>& p)
    {
        p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 1024); p->prepareToPlay (kSr, 1024);
        p->setCurrentProgram (program);
        if (variantUnison1) { setParam (*p, "unison", 0.0f); setParam (*p, "spread", 0.0f); }
    };
    std::unique_ptr<WTSynthProcessor> p; make (p);
    const double hold = 2.0, total = 3.0;
    const auto o = renderNote (*p, note, vel, hold, total, blk);

    Result r; r.name = name; r.note = note; r.f0 = midiHz (note);
    static const char* nn[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    r.noteName = std::string (nn[note % 12]) + std::to_string (note / 12 - 1);

    // Fenster A = 0,30..0,98 s, B = 1,0..1,68 s
    const int wa = (int) (0.30 * kSr), wb = (int) (1.00 * kSr);
    const auto sa = ampSpec (o.l, wa), sb = ampSpec (o.l, wb);
    double fa, aa, fb, ab; peakNear (sa, r.f0, fa, aa); peakNear (sb, r.f0, fb, ab);
    r.fMeasA = fa; r.driftCt = 1200.0 * std::log2 (fb / fa); r.f0LevelDiffDb = db20 (ab / (aa + 1e-30));
    r.h2 = db20 (bandMax (sa, 2 * fa * 0.97, 2 * fa * 1.03) / (aa + 1e-30));
    r.h3 = db20 (bandMax (sa, 3 * fa * 0.97, 3 * fa * 1.03) / (aa + 1e-30));

    // Pegel (Mono-Mitte und Stereo-Energie)
    double pk = 0; for (size_t i = 0; i < o.l.size(); ++i) pk = std::max ({ pk, (double) std::abs (o.l[i]), (double) std::abs (o.r[i]) });
    r.peakDbfs = db20 (pk); r.truePeakDbtp = db20 (std::max (truePeak (o.l), truePeak (o.r)));
    const int s0 = (int) (0.5 * kSr), s1 = (int) (1.5 * kSr);
    const double rl = rmsOf (o.l, s0, s1), rr = rmsOf (o.r, s0, s1), rms = std::sqrt (0.5 * (rl * rl + rr * rr));
    r.rmsDbfs = db20 (rms);
    { double pks = 0; for (int i = s0; i < s1; ++i) pks = std::max ({ pks, (double) std::abs (o.l[(size_t) i]), (double) std::abs (o.r[(size_t) i]) }); r.crestDb = db20 (pks / (rms + 1e-30)); }
    // LDR (unbewertet): schnellstes 50-ms-RMS vs. 2-s-RMS ab Note-on
    {
        const int w = (int) (0.05 * kSr); double fast = 0;
        for (int i = 0; i + w < (int) (0.6 * kSr); i += w / 4)
        { double s = 0; for (int k = 0; k < w; ++k) s += 0.5 * ((double) o.l[(size_t) (i + k)] * o.l[(size_t) (i + k)] + (double) o.r[(size_t) (i + k)] * o.r[(size_t) (i + k)]); fast = std::max (fast, std::sqrt (s / w)); }
        const int n2 = (int) (2.0 * kSr); double s = 0; for (int i = 0; i < n2; ++i) s += 0.5 * ((double) o.l[(size_t) i] * o.l[(size_t) i] + (double) o.r[(size_t) i] * o.r[(size_t) i]);
        r.ldrDb = db20 (fast / (std::sqrt (s / n2) + 1e-30));
    }
    // Korrelation < 150 Hz und Mono-Verlust
    {
        Lp4 fl (150.0), fr (150.0); std::vector<double> ll (o.l.size()), rrv (o.l.size());
        for (size_t i = 0; i < o.l.size(); ++i) { ll[i] = fl.process (o.l[i]); rrv[i] = fr.process (o.r[i]); }
        r.corrLow = pearson (ll, rrv, (int) (0.1 * kSr), (int) (1.5 * kSr));
        { std::vector<double> a (o.l.begin(), o.l.end()), b (o.r.begin(), o.r.end()); r.corrFull = pearson (a, b, (int) (0.1 * kSr), (int) (1.5 * kSr)); }
        double sl = 0, sr2 = 0, sm = 0; const int a = (int) (0.1 * kSr), b = (int) (1.5 * kSr);
        for (int i = a; i < b; ++i) { sl += ll[(size_t) i] * ll[(size_t) i]; sr2 += rrv[(size_t) i] * rrv[(size_t) i]; const double m = 0.5 * (ll[(size_t) i] + rrv[(size_t) i]); sm += m * m; }
        r.monoLossLowDb = db10 (sm / (0.5 * (sl + sr2) + 1e-30));
        double fl2 = 0, fr2 = 0, fm = 0;
        for (int i = a; i < b; ++i) { fl2 += (double) o.l[(size_t) i] * o.l[(size_t) i]; fr2 += (double) o.r[(size_t) i] * o.r[(size_t) i]; const double m = 0.5 * ((double) o.l[(size_t) i] + o.r[(size_t) i]); fm += m * m; }
        r.monoLossDb = db10 (fm / (0.5 * (fl2 + fr2) + 1e-30));
    }
    // DC (Mittelwert beider Kanaele, 1,0 .. 2,0 s)
    { double s = 0; int n = 0; for (int i = (int) (1.0 * kSr); i < (int) (2.0 * kSr); ++i) { s += 0.5 * ((double) o.l[(size_t) i] + o.r[(size_t) i]); ++n; } r.dcDbfs = db20 (std::abs (s / n)); }
    // Spektralschwerpunkt ueber 2 s (Mono)
    {
        std::vector<float> mono (o.l.size()); for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (o.l[i] + o.r[i]);
        const double tt[4] = { 0.05, 0.4, 1.0, 1.8 }; double lo = 1e9, hi = 0;
        for (int k = 0; k < 4; ++k) { r.centroid[k] = centroidAt (mono, (int) (tt[k] * kSr)); lo = std::min (lo, r.centroid[k]); hi = std::max (hi, r.centroid[k]); }
        r.centroidSpan = hi / std::max (1.0, lo);
        // Energieanteile (Fenster A bzw. erste 85 ms)
        auto share = [&] (const std::vector<double>& a, double fFrom, double fTo)
        { double t = 0, s = 0; for (size_t i = 1; i < a.size(); ++i) { const double e = a[i] * a[i]; t += e; const double f = binHz ((int) i); if (f >= fFrom && f < fTo) s += e; } return t > 0 ? s / t : 0.0; };
        r.sub150Share = share (sa, 0, 150.0); r.lateAbove = share (sa, 2.0 * fa * 0.97, 1e9);
        std::vector<float> early (kN + 16, 0.0f); const int ne = (int) (0.085 * kSr); std::copy (mono.begin(), mono.begin() + ne, early.begin());
        // Hann nur ueber die 85 ms: ampSpec nutzt feste Fensterlaenge, daher eigenes Fenster
        std::vector<float> d ((size_t) kN * 2, 0.0f);
        for (int i = 0; i < ne; ++i) d[(size_t) i] = mono[(size_t) i] * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) ne));
        juce::dsp::FFT fft (kFftOrder); fft.performFrequencyOnlyForwardTransform (d.data());
        double t = 0, s = 0; for (int i = 1; i < kN / 2; ++i) { const double e = (double) d[(size_t) i] * d[(size_t) i]; t += e; if (binHz (i) >= 2.0 * r.f0 * 1.03) s += e; }
        r.earlyAbove = t > 0 ? s / t : 0.0;
    }
    // Bandverteilung (Mono, Fenster A) und Seite/Mitte je Band
    {
        std::vector<float> mono (o.l.size()), side (o.l.size()); for (size_t i = 0; i < mono.size(); ++i) { mono[i] = 0.5f * (o.l[i] + o.r[i]); side[i] = 0.5f * (o.l[i] - o.r[i]); }
        const auto am = ampSpec (mono, wa), as = ampSpec (side, wa);
        const double ed[7] = { 0, 45, 90, 150, 500, 2000, 1e9 }; double tot = 0, e[6] {}, es[3] {}, em[3] {};
        for (size_t i = 1; i < am.size(); ++i) { const double f = binHz ((int) i), pm = am[i] * am[i], ps = as[i] * as[i]; tot += pm; for (int b = 0; b < 6; ++b) if (f >= ed[b] && f < ed[b + 1]) { e[b] += pm; if (b >= 3) { es[b - 3] += ps; em[b - 3] += pm; } } }
        for (int b = 0; b < 6; ++b) r.band[b] = db10 (e[b] / (tot + 1e-30));
        for (int b = 0; b < 3; ++b) r.sm[b] = db10 (es[b] / (em[b] + 1e-30));
        const int w = (int) (0.05 * kSr); double mx = 1e-30; std::vector<double> lv;
        for (int i = 0; i + w < (int) (2.3 * kSr); i += w / 5) { double q = 0; for (int k = 0; k < w; ++k) q += (double) mono[(size_t) (i + k)] * mono[(size_t) (i + k)]; lv.push_back (std::sqrt (q / w)); mx = std::max (mx, lv.back()); }
        const double ts[6] = { 0.1, 0.25, 0.5, 1.0, 1.5, 2.0 };
        for (int k = 0; k < 6; ++k) r.env[k] = db20 (lv[(size_t) (ts[k] * kSr / (w / 5.0))] / mx);
    }
    // Frequenz-Spur + Einschwingzeit
    {
        std::vector<float> mono (o.l.size()); for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (o.l[i] + o.r[i]);
        zeroCrossTrace (mono, r.pitchT);
        r.settleMs = -1;
        std::vector<double> t; for (size_t i = 1; i < (size_t) (0.9 * kSr); ++i) if (mono[i - 1] < 0 && mono[i] >= 0) t.push_back (((double) i - 1.0 + (double) (-mono[i - 1]) / (double) (mono[i] - mono[i - 1])) / kSr);
        for (size_t i = t.size() < 2 ? 0 : t.size() - 2; i > 0; --i) { const double f = 1.0 / (t[i + 1] - t[i]); if (std::abs (f / r.f0 - 1.0) > 0.03) { r.settleMs = t[i + 1] * 1000.0; break; } }
        if (r.settleMs < 0) r.settleMs = 0;
    }
    // Blockgroessen-Kontrolle (Bit-Gleichheit gegen Block 64 und 1024)
    {
        std::unique_ptr<WTSynthProcessor> q; make (q); const auto o2 = renderNote (*q, note, vel, hold, 1.0, 64);
        std::unique_ptr<WTSynthProcessor> z; make (z); const auto o3 = renderNote (*z, note, vel, hold, 1.0, 1024);
        r.blockOk = true; for (size_t i = 0; i < o2.l.size(); ++i) if (o2.l[i] != o.l[i] || o3.l[i] != o.l[i] || o2.r[i] != o.r[i] || o3.r[i] != o.r[i]) { r.blockOk = false; break; }
    }
    if (wavDir != juce::File())
    {
        std::string fn = name + "_" + r.noteName + ".wav"; std::replace (fn.begin(), fn.end(), ' ', '_');
        writeWav (wavDir.getChildFile (juce::String (fn)), o);
    }
    return r;
}

// Aliasing-Sweep chromatisch C1..C5: schlechtester Bin ausserhalb von k*f0 (+-4 Bins um jede Harmonische), in dBFS
struct AliasRes { double worstDb = -200; int worstNote = 0; double worstHz = 0; double worstDbAbove = -200; };
static AliasRes aliasSweep (int program, bool unison1, bool fast)
{
    AliasRes ar;
    for (int note = 24; note <= 72; note += fast ? 6 : 1)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 1024); p->prepareToPlay (kSr, 1024);
        p->setCurrentProgram (program); if (unison1) { setParam (*p, "unison", 0.0f); setParam (*p, "spread", 0.0f); }
        setParam (*p, "flt_env_amt", 0.0f); setParam (*p, "amp_s", 1.0f); setParam (*p, "amp_a", 0.001f); setParam (*p, "pitch_env_amt", 0.0f);   // stationaer: sonst stehen Huellkurven-Seitenbaender im "Aliasing"
        const auto o = renderNote (*p, note, 110, 1.4, 1.4, 512);
        std::vector<float> mono (o.l.size()); for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (o.l[i] + o.r[i]);
        const auto a = ampSpec (mono, (int) (0.25 * kSr)); double fa, aa; peakNear (a, midiHz (note), fa, aa);
        const double binw = kSr / kN;
        for (size_t i = 3; i < a.size(); ++i)
        {
            const double f = binHz ((int) i); if (f > 20000.0) break;
            if (f < 1000.0) continue;                                       // Aliasing/Spiegelung interessiert oberhalb 1 kHz; darunter stehen Sub (f0/2), Seitenbaender
            const double k = f / (0.5 * fa); const double dist = std::abs (k - std::round (k)) * 0.5 * fa;
            if (dist < 4.0 * binw) continue;                                // Harmonische von f0 und von f0/2 (Sub -1 Okt.)
            const double v = db20 (a[i]);
            if (v > ar.worstDb) { ar.worstDb = v; ar.worstNote = note; ar.worstHz = f; }
        }
    }
    return ar;
}

static std::string f1 (double v) { char b[32]; std::snprintf (b, sizeof b, "%.1f", v); return b; }
static std::string f2 (double v) { char b[32]; std::snprintf (b, sizeof b, "%.2f", v); return b; }
static std::string f0s (double v) { char b[32]; std::snprintf (b, sizeof b, "%.0f", v); return b; }

// Neon-Review Teil A.4: Hard-Sync x1.5, Saege (wt_pos 0.667), Filter offen, Unisono 1, C2..C6. Alles was nicht auf k*f0 liegt, ist Aliasing:
// schlechtester Bin und Energieanteil (dB re Gesamtenergie), jeweils oberhalb 1 kHz.
static void syncReport (double ratio)
{
    std::printf ("hard sync x%.2f, saw, filter open, unison 1: note | f0 | worst inharmonic bin (dBFS, >1 kHz) @ Hz | inharmonic energy re total (dB, >1 kHz)\n", ratio);
    for (int note : { 36, 48, 60, 72, 84 })
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 1024); p->prepareToPlay (kSr, 1024);
        p->setCurrentProgram (0);
        for (auto kv : { std::pair<const char*, float> { "wt_pos", 0.667f }, { "cutoff", 20000.0f }, { "resonance", 0.0f }, { "flt_env_amt", 0.0f }, { "sub_level", 0.0f }, { "drive", 0.0f },
                         { "unison", 0.0f }, { "spread", 0.0f }, { "amp_s", 1.0f }, { "amp_a", 0.001f }, { "pitch_env_amt", 0.0f }, { "sync_ratio", (float) ratio }, { "master", -6.0f }, { "xover_dry", 0.0f }, { "dist_comp", 0.0f } })
            setParam (*p, kv.first, kv.second);
        const auto o = renderNote (*p, note, 110, 1.4, 1.4, 512);
        std::vector<float> mono (o.l.size()); for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (o.l[i] + o.r[i]);
        const auto a = ampSpec (mono, (int) (0.25 * kSr)); const double f0 = midiHz (note), binw = kSr / kN;
        double worst = -200, worstHz = 0, inh = 0, all = 0;
        for (size_t i = 3; i < a.size(); ++i)
        {
            const double f = binHz ((int) i); if (f > 20000.0) break;
            const double e = (double) a[i] * a[i]; if (f < 1000.0) continue; all += e;
            const double k = f / f0, dist = std::abs (k - std::round (k)) * f0;
            if (dist < 4.0 * binw) continue;
            inh += e; if (db20 (a[i]) > worst) { worst = db20 (a[i]); worstHz = f; }
        }
        std::printf ("  note %d | %.1f Hz | %.1f @ %.0f | %.1f\n", note, f0, worst, worstHz, db10 (inh / (all + 1e-30)));
    }
}

// Neon-Review Teil A.5: (1) Betragsgang des Seiten-Hochpasses (wts::Lr4, derselbe wie sideLr) mit Sinus, (2) echtes Seite/Mitte je Oktavband des Fat Saw
// (spread 0.6, Unisono 3, Verzerrung aus, xover_dry aus, Sub aus), Fenster 0,3..1,0 s. Spalte "ohne Filter" = Seite/Mitte oberhalb 2,9 kHz (dort ist der Hochpass 0 dB).
static void sideReport (double spreadVal)
{
    std::printf ("LR4 high-pass magnitude (wts::Lr4, as sideLr), xover 150 Hz, sine measurement (dB):");
    for (double f : { 65.0, 131.0, 150.0, 200.0, 300.0, 500.0, 1000.0, 2000.0 })
    {
        wts::Lr4 lr; lr.setFreq (150.0, kSr); double acc = 0; const int n = (int) kSr;
        for (int i = 0; i < n; ++i) { float lo, hi; lr.process ((float) std::sin (2.0 * kPi * f * i / kSr), lo, hi); if (i > n / 2) acc += (double) hi * hi; }
        std::printf ("  %.0f Hz: %+.2f", f, db10 (acc / (n / 2 - 1) / 0.5));
    }
    std::printf ("\n");
    const double edges[] = { 45, 90, 180, 360, 720, 1440, 2880 };
    for (int note : { 36, 48 })
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 1024); p->prepareToPlay (kSr, 1024);
        p->setCurrentProgram (0);
        for (auto kv : { std::pair<const char*, float> { "drive", 0.0f }, { "xover_dry", 0.0f }, { "sub_level", 0.0f }, { "spread", (float) spreadVal }, { "cutoff", 20000.0f }, { "resonance", 0.0f },
                         { "flt_env_amt", 0.0f }, { "amp_s", 1.0f }, { "pitch_env_amt", 0.0f }, { "dist_comp", 0.0f }, { "fund_remove", 0.0f }, { "master", -6.0f } })
            setParam (*p, kv.first, kv.second);
        const auto o = renderNote (*p, note, 110, 1.4, 1.4, 512);
        std::vector<float> mid (o.l.size()), sd (o.l.size());
        for (size_t i = 0; i < mid.size(); ++i) { mid[i] = 0.5f * (o.l[i] + o.r[i]); sd[i] = 0.5f * (o.l[i] - o.r[i]); }
        const auto am = ampSpec (mid, (int) (0.3 * kSr)), as = ampSpec (sd, (int) (0.3 * kSr));
        std::printf ("Fat Saw note %d spread %.2f unison 3, side/mid per octave band (dB):", note, spreadVal);
        for (int b = 0; b < 6; ++b)
        {
            double em = 0, es = 0; for (size_t i = 1; i < am.size(); ++i) { const double f = binHz ((int) i); if (f >= edges[b] && f < edges[b + 1]) { em += am[i] * am[i]; es += as[i] * as[i]; } }
            std::printf ("  %.0f-%.0f Hz: %+.1f", edges[b], edges[b + 1], db10 (es / (em + 1e-30)));
        }
        double em = 0, es = 0; for (size_t i = 1; i < am.size(); ++i) { const double f = binHz ((int) i); if (f >= 2880 && f < 12000) { em += am[i] * am[i]; es += as[i] * as[i]; } }
        std::printf ("  2880-12000 Hz: %+.1f\n", db10 (es / (em + 1e-30)));
    }
}

// Roadmap Schritt 1a: Rechenzeit. nNotes gehaltene Noten, Unisono 7, Filter 2 (Ladder), Verzerrung, Echo, Chorus, Disperser; Block 512, 48 kHz.
// Ausgabe: Rechenzeit pro Sekunde Audio (ms) und Anteil eines Kerns (%), bester von 3 Laeufen. Nicht deterministisch (Wanduhr), nur ein Richtwert.
static void cpuReport()
{
    for (int nNotes : { 1, 4, 8, 12, 16 })
    {
        double best = 1e9; int audible = 0;
        for (int run = 0; run < 3; ++run)
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512);
            p->setCurrentProgram (0);
            for (auto kv : { std::pair<const char*, float> { "unison", 6.0f }, { "f2_type", 1.0f }, { "f2_cutoff", 2500.0f }, { "f2_res", 0.3f }, { "drive", 0.4f }, { "echo_mix", 0.3f }, { "echo_sync", 3.0f },
                             { "chorus_mode", 1.0f }, { "chorus_mix", 0.5f }, { "disp_amt", 0.5f }, { "sub_level", 0.4f }, { "amp_s", 1.0f }, { "amp_r", 2.0f }, { "voice_mode", 0.0f }, { "spread", 0.7f } })
                setParam (*p, kv.first, kv.second);
            if (const char* extra = std::getenv ("WT_SET"))        // e.g. WT_SET="pre_sat=1,noise_level=0.5": extra settings for the measurement
                for (auto& kv : juce::StringArray::fromTokens (juce::String (extra), ",", ""))
                    setParam (*p, kv.upToFirstOccurrenceOf ("=", false, false).toRawUTF8(), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
            FakeHead head; p->setPlayHead (&head);
            juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
            for (int k = 0; k < nNotes; ++k) { const juce::uint8 on[3] = { 0x90, (juce::uint8) (36 + 3 * k), 100 }; m.addEvent (on, 3, k); }
            const int blocks = (int) (4.0 * kSr / 512);
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < blocks; ++i) { b.clear(); p->processBlock (b, m); m.clear(); }
            const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            best = std::min (best, sec / 4.0); audible = (int) (b.getRMSLevel (0, 0, 512) > 1e-5f);
            p->setPlayHead (nullptr);
        }
        std::printf ("cpu: %2d held notes (unison 7, filter 2, drive, echo, chorus, disperser): %.1f ms per second of audio = %.1f %% of one core (output audible: %d)\n", nNotes, best * 1000.0, best * 100.0, audible);
    }
}

// leftright <program> <note> [id=value,...]: level left against right for one held note (4 s, 2 s after it), three starts one second apart with the free phases of the preset and one with fixed ones
static void sideReport (int program, int note, const char* extra)
{
    std::printf ("side: program %d note %d %s:", program, note, extra);
    for (int run = 0; run < 4; ++run)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512); p->setCurrentProgram (program); setParam (*p, "limiter", 0); if (run == 3) for (auto kv : { std::pair<const char*, float> { "phase_mode", 1 }, { "uni_rand_phase", 0 }, { "timbre_drift", 0 } }) setParam (*p, kv.first, kv.second);
        for (auto& kv : juce::StringArray::fromTokens (juce::String (extra), ",", "")) setParam (*p, kv.upToFirstOccurrenceOf ("=", false, false).toRawUTF8(), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; double l = 1e-12, r = 1e-12; for (int i = 0; i < (run == 3 ? 4 : run * 94); ++i) { b.clear(); p->processBlock (b, m); }
        m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 110), 0);
        for (int i = 0; i < 562; ++i) { if (i == 375) m.addEvent (juce::MidiMessage::noteOff (1, note), 0); b.clear(); p->processBlock (b, m); m.clear(); l += std::pow (b.getRMSLevel (0, 0, 512), 2); r += std::pow (b.getRMSLevel (1, 0, 512), 2); }
        std::printf (" %+.2f", db10 (l / r));
    }
    std::printf (" dB\n");
}

// Effects order: 16 held notes with and without six of the newer effects at once, 64-sample blocks at 48 kHz: mean, the block at 99.9 % and the longest one (wall clock, only a guide).
static void fxLoadReport()
{
    struct Chain { const char* name; int id[6]; };
    static const Chain chains[] = { { "hall 2 with shimmer, body, chord reverb, melody echo, rotor, multiband distortion", { wts::fxMelody, wts::fxBody, wts::fxChord, wts::fxMultiDrive, wts::fxRotor, wts::fxHall } },
                                    { "tube, tape echo, phaser, shifter, 3-band press, hall 2", { wts::fxDrive, wts::fxEcho, wts::fxPhaser, wts::fxShifter, wts::fxPress, wts::fxHall } },
                                    { "the first chain with Spektral (smear) and Eigener Raum (6 s) instead of body and chord reverb", { wts::fxMelody, wts::fxSpectral, wts::fxRoom, wts::fxMultiDrive, wts::fxRotor, wts::fxHall } },
                                    { "the second chain with Spektral (smear) and Eigener Raum (6 s) instead of shifter and press", { wts::fxDrive, wts::fxEcho, wts::fxPhaser, wts::fxSpectral, wts::fxRoom, wts::fxHall } } };
    for (int program : { 136, 219 }) for (int c = -1; c < 4; ++c)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 64); p->prepareToPlay (kSr, 64); p->setCurrentProgram (program); setParam (*p, "voice_mode", 0); setParam (*p, "amp_s", 1);
        for (int k = 0; k < 6; ++k) setParam (*p, wts::kFxParams[wts::pSlot0 + k].id, (float) (c < 0 ? 0 : chains[c].id[k]));
        for (auto kv : { std::pair<const char*, float> { "rev_engine", 1 }, { "rev2_char", 5 }, { "rev2_shim", 0.5f }, { "reverb_mix", 0.4f }, { "body_mix", 0.4f }, { "chord_mix", 0.4f }, { "mecho_mix", 0.5f }, { "mecho_fb", 0.6f }, { "rotor_mix", 0.8f }, { "mbd_on", 1 }, { "mbd_mix", 0.5f },
                         { "drive_ext", 1 }, { "drive", 0.3f }, { "echo_engine", 1 }, { "echo_mix", 0.3f }, { "phaser_mix", 0.5f }, { "fshift_mix", 0.4f }, { "fshift_fine", 2 }, { "mbc_depth", 0.5f }, { "specfx_mix", 0.5f }, { "specfx_mode", 1 }, { "conv_mix", 0.4f }, { "conv_len", 6 } }) setParam (*p, kv.first, kv.second);
        p->chooseRoomSound (WTSynthProcessor::kRoomStartSound); p->prepareToPlay (kSr, 64);      // no message loop here: preparing fetches the memory of the new effects and builds the room
        FakeHead head; p->setPlayHead (&head); juce::AudioBuffer<float> b (2, 64); juce::MidiBuffer m; std::vector<double> t; double sum = 0;
        for (int i = 0; i < 6000; ++i)
        {
            if (i % 750 == 0) for (int k = 0; k < 16; ++k) { if (i > 0) m.addEvent (juce::MidiMessage::noteOff (1, 40 + 3 * k), 0); m.addEvent (juce::MidiMessage::noteOn (1, 40 + 3 * k, (juce::uint8) 100), 1 + k); }
            b.clear(); const auto t0 = std::chrono::steady_clock::now(); p->processBlock (b, m); const double d = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(); m.clear(); if (i >= 750) { t.push_back (d); sum += d; }
        }
        p->setPlayHead (nullptr); std::sort (t.begin(), t.end()); const double full = 100.0 * kSr / 64.0;
        std::printf ("fxload: program %d, 16 notes, %s: mean %.1f %%, 99.9 %% of the blocks below %.1f %%, longest %.1f %% of the time of a 64 block\n", program, c < 0 ? "no effects" : chains[c].name, full * sum / (double) t.size(), full * t[(size_t) (0.999 * (double) t.size())], full * t.back());
    }
}

// tempo [runs] [case]: the time of every single block as the minimum over many identical runs, so that disturbances of the machine drop out and the block that is
// really the heaviest one stays. Prints the heaviest block, the 99 % one and the mean as a share of the time the block may take, plus a checksum of the sound
// (two versions may only be compared while it is the same). The cases are those of "cpu" and "fxload" in 64 sample blocks and the ones that could get slower;
// "p<from>-<to>" instead of case names takes the programs with these numbers as they are, with 16 notes.
struct TempoCase { const char* name; int program, notes, block; double rate; int chain; const char* set; bool together = false; };      // together: all notes at the same sample, as from a piano roll; otherwise one sample apart, as in fxload
static const TempoCase kTempoCases[] = {
    { "cpu16",      0,   16, 64, 48000.0, -1, "unison=6,f2_type=1,f2_cutoff=2500,f2_res=0.3,drive=0.4,echo_mix=0.3,echo_sync=3,chorus_mode=1,chorus_mix=0.5,disp_amt=0.5,sub_level=0.4,amp_s=1,amp_r=2,voice_mode=0,spread=0.7" },
    { "fx136-3",    136, 16, 64, 48000.0, 2, "" },
    { "fx219-1",    219, 16, 64, 48000.0, 0, "" },
    { "fx219-4",    219, 16, 64, 48000.0, 3, "" },
    { "dry136",     136, 16, 64, 48000.0, -2, "" },
    { "dry219",     219, 16, 64, 48000.0, -2, "" },
    { "cpu16-tog",  0,   16, 64, 48000.0, -1, "unison=6,f2_type=1,f2_cutoff=2500,f2_res=0.3,drive=0.4,echo_mix=0.3,echo_sync=3,chorus_mode=1,chorus_mix=0.5,disp_amt=0.5,sub_level=0.4,amp_s=1,amp_r=2,voice_mode=0,spread=0.7", true },
    { "fx219-1-tog", 219, 16, 64, 48000.0, 0, "", true },
    { "steal",      219, 16, 64, 48000.0, -2, "amp_r=2", true },
    { "one-voice",  0,   1,  64, 48000.0, -1, "unison=0,voice_mode=0,amp_s=1" },
    { "one-uni7",   0,   1,  64, 48000.0, -1, "unison=6,voice_mode=0,amp_s=1,spread=0.7" },
    { "uni1-16",    0,   16, 64, 48000.0, -1, "unison=0,voice_mode=0,amp_s=1,f2_type=4,f2_cutoff=2500" },
    { "uni2-16",    0,   16, 64, 48000.0, -1, "unison=1,voice_mode=0,amp_s=1,spread=0.7" },
    { "cpu16-96k",  0,   16, 64, 96000.0, -1, "unison=6,f2_type=1,f2_cutoff=2500,f2_res=0.3,drive=0.4,echo_mix=0.3,echo_sync=3,chorus_mode=1,chorus_mix=0.5,disp_amt=0.5,sub_level=0.4,amp_s=1,amp_r=2,voice_mode=0,spread=0.7" },
    { "cpu16-b17",  0,   16, 17, 48000.0, -1, "unison=6,f2_type=1,f2_cutoff=2500,f2_res=0.3,drive=0.4,echo_mix=0.3,echo_sync=3,chorus_mode=1,chorus_mix=0.5,disp_amt=0.5,sub_level=0.4,amp_s=1,amp_r=2,voice_mode=0,spread=0.7" },
    { "cpu16-b1",   0,   16, 1,  48000.0, -1, "unison=6,f2_type=1,f2_cutoff=2500,f2_res=0.3,drive=0.4,echo_mix=0.3,echo_sync=3,chorus_mode=1,chorus_mix=0.5,disp_amt=0.5,sub_level=0.4,amp_s=1,amp_r=2,voice_mode=0,spread=0.7" },
    { "fx219-1-b1", 219, 16, 1,  48000.0, 0, "" },
    { "idle",       0,   0,  64, 48000.0, -1, "" },
};
static void setList (WTSynthProcessor& p, const char* list)
{
    for (auto& kv : juce::StringArray::fromTokens (juce::String (list), ",", ""))
        setParam (p, kv.upToFirstOccurrenceOf ("=", false, false).toRawUTF8(), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
}
static void tempoReport (int runs, const std::string& only)
{
    static const int chains[4][6] = { { wts::fxMelody, wts::fxBody, wts::fxChord, wts::fxMultiDrive, wts::fxRotor, wts::fxHall }, { wts::fxDrive, wts::fxEcho, wts::fxPhaser, wts::fxShifter, wts::fxPress, wts::fxHall },
                                      { wts::fxMelody, wts::fxSpectral, wts::fxRoom, wts::fxMultiDrive, wts::fxRotor, wts::fxHall }, { wts::fxDrive, wts::fxEcho, wts::fxPhaser, wts::fxSpectral, wts::fxRoom, wts::fxHall } };      // as in fxload
    static const char* fxSet = "rev_engine=1,rev2_char=5,rev2_shim=0.5,reverb_mix=0.4,body_mix=0.4,chord_mix=0.4,mecho_mix=0.5,mecho_fb=0.6,rotor_mix=0.8,mbd_on=1,mbd_mix=0.5,drive_ext=1,drive=0.3,echo_engine=1,echo_mix=0.3,phaser_mix=0.5,fshift_mix=0.4,fshift_fine=2,mbc_depth=0.5,specfx_mix=0.5,specfx_mode=1,conv_mix=0.4,conv_len=6";
    std::vector<TempoCase> cases (std::begin (kTempoCases), std::end (kTempoCases)); std::vector<std::string> names; int from = 0, to = -1;
    if (std::sscanf (only.c_str(), "p%d-%d", &from, &to) == 2) { cases.clear(); names.reserve ((size_t) std::max (0, to - from + 1)); for (int k = from; k <= to; ++k) { names.push_back ("p" + std::to_string (k)); cases.push_back ({ names.back().c_str(), k, 16, 64, 48000.0, -1, "" }); } }
    for (const auto& c : cases)
    {
        if (to < from && ! only.empty() && ("," + only + ",").find (std::string (",") + c.name + ",") == std::string::npos) continue;
        const int warm = (int) (0.25 * c.rate / c.block), again = (int) (1.0 * c.rate / c.block), blocks = c.block == 1 ? again / 3 : 2 * again + warm;      // the chord again after one second: note starts and stolen voices are part of it
        std::vector<double> best ((size_t) blocks, 1.0e9); uint64_t h = 0; bool same = true;
        for (int run = 0; run < runs; ++run)
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, c.rate, c.block); p->prepareToPlay (c.rate, c.block); p->setCurrentProgram (c.program);
            setList (*p, c.set);
            if (c.chain != -1)
            {
                setParam (*p, "voice_mode", 0); setParam (*p, "amp_s", 1);
                for (int k = 0; k < 6; ++k) setParam (*p, wts::kFxParams[wts::pSlot0 + k].id, (float) (c.chain < 0 ? 0 : chains[c.chain][k]));
                setList (*p, fxSet); p->chooseRoomSound (WTSynthProcessor::kRoomStartSound);
            }
            p->syncWavetable(); p->prepareToPlay (c.rate, c.block);
            FakeHead head; p->setPlayHead (&head); juce::AudioBuffer<float> b (2, c.block); juce::MidiBuffer m; uint64_t x = 1469598103934665603ull;
            for (int i = 0; i < blocks; ++i)
            {
                m.clear();
                if (c.notes > 0 && (i == warm / 2 || i == warm / 2 + again)) for (int k = 0; k < c.notes; ++k) { const bool later = i > warm / 2; const int old = 36 + 3 * k, note = old + (later && std::string (c.name) == "steal" ? 1 : 0); if (later) m.addEvent (juce::MidiMessage::noteOff (1, old), 0); m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), c.together ? 0 : std::min (c.block - 1, 1 + k)); }
                const auto t0 = std::chrono::steady_clock::now(); p->processBlock (b, m); const double d = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
                best[(size_t) i] = std::min (best[(size_t) i], d);
                for (int ch = 0; ch < 2; ++ch) for (int k = 0; k < c.block; ++k) { uint32_t u; const float v = b.getSample (ch, k); std::memcpy (&u, &v, 4); x = (x ^ u) * 1099511628211ull; }
            }
            p->setPlayHead (nullptr); if (run > 0 && x != h) same = false; h = x;
        }
        size_t at = (size_t) (std::max_element (best.begin() + warm / 2, best.end()) - best.begin()); double sum = 0; std::vector<double> t (best.begin() + warm / 2, best.end()); for (double d : t) sum += d; std::sort (t.begin(), t.end());
        const double full = 100.0 * c.rate / c.block;
        std::printf ("tempo;%s;runs %d;heaviest %.2f;p99 %.2f;mean %.2f;block %d;%016llx%s\n", c.name, runs, full * best[at], full * t[(size_t) (0.99 * (double) t.size())], full * sum / (double) t.size(), (int) at, (unsigned long long) h, same ? "" : ";RUNS DIFFER"); std::fflush (stdout);
    }
}

// hybrid [runs] [name]: what the functions of the order "Hybrid 1" cost per voice, 16 held notes in 64 sample blocks: mean of the minimum of every block over the runs, against the same sound without them
struct HybridCase { const char* name; const char* set; const char* base = ""; };
static const HybridCase kHybridCases[] = {
    { "doubled rate alone", "o1_w1=1,o1_w1a=0" }, { "bent to the middle", "o1_w1=1,o1_w1a=0.7" }, { "pulse width", "o1_w1=3,o1_w1a=0.7" }, { "skew", "o1_w1=4,o1_w1a=0.7" }, { "mirror", "o1_w1=5,o1_w1a=0.7" }, { "flip", "o1_w1=6,o1_w1a=0.4" }, { "steps", "o1_w1=7,o1_w1a=0.5" },
    { "sync with window", "o1_w1=8,o1_w1a=0.5" }, { "reorder", "o1_w1=9,o1_w1a=0.7" }, { "sine folder", "o1_w1=10,o1_w1a=0.6" }, { "triangle folder", "o1_w1=11,o1_w1a=0.6" }, { "tube", "o1_w1=12,o1_w1a=0.6" }, { "hard", "o1_w1=13,o1_w1a=0.6" }, { "darker", "o1_w1=14,o1_w1a=0.6" }, { "brighter", "o1_w1=15,o1_w1a=0.6" },
    { "bent and folded", "o1_w1=1,o1_w1a=0.7,o1_w2=10,o1_w2a=0.5" }, { "oscillator 2, bent and folded", "o2_w1=1,o2_w1a=0.7,o2_w2=10,o2_w2a=0.5", "osc2_level=0.7,osc2_table=1,osc2_semi=7" }, { "unison 7, bent and folded", "o1_w1=1,o1_w1a=0.7,o1_w2=10,o1_w2a=0.5", "unison=6,detune=20,spread=0.6" },
    { "note drive, tube", "vs_type=1,vs_amt=0.56" }, { "note drive, tape", "vs_type=2,vs_amt=0.56" }, { "note drive, diode", "vs_type=3,vs_amt=0.56" }, { "note drive, hard", "vs_type=4,vs_amt=0.56" }, { "note drive, tube, stereo", "vs_type=1,vs_amt=0.56", "unison=1,detune=12,spread=0.6" }, { "high-pass alone", "vs_hp=110" },
    { "notch", "f1_ext=1" }, { "bell", "f1_ext=2" }, { "low-pass 24 dB", "f1_ext=3" }, { "high-pass 24 dB", "f1_ext=4" }, { "band-pass 24 dB", "f1_ext=5" }, { "morph", "f1_ext=6" }, { "comb", "f1_ext=7" }, { "diffusor, 28 stages", "f1_ext=9,f1_var=0.545" }, { "vowel", "f1_ext=10" }, { "diode", "f1_ext=11" },
    { "phaser", "f1_ext=12" }, { "sampler", "f1_ext=13" }, { "ring", "f1_ext=14" },
    { "table A to B", "wt_table=4,o1_tbl_b=11,o1_morph=0.4" }, { "table A to B, unison 7", "wt_table=4,o1_tbl_b=11,o1_morph=0.4", "unison=6,detune=12,spread=0.6" }, { "fundamental away", "o_fund=1" }, { "fundamental away, bend and fold", "o_fund=1,o1_w1=1,o1_w1a=0.5,o1_w2=10,o1_w2a=0.4", "o1_w1=1,o1_w1a=0.5,o1_w2=10,o1_w2a=0.4" }, { "sub triangle", "sub_level=0.5,sub_ext=1" },
    { "side by side", "flt_route=1" }, { "one source past the filters", "way_o1=4" }, { "three sources, three ways", "way_o1=1,way_o2=2,way_o3=4", "osc2_level=0.5,osc3_level=0.5" },
};
static void hybridCostReport (int runs, const std::string& only)
{
    auto cost = [&] (const char* a, const char* b)
    {
        std::vector<double> best (700, 1.0e9);
        for (int run = 0; run < runs; ++run)
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 64); p->prepareToPlay (48000.0, 64); p->setCurrentProgram (0); setList (*p, "unison=0,detune=0,spread=0,voice_mode=0,amp_s=1,wt_pos=0.5,out_trim=-12"); setList (*p, a); setList (*p, b);
            p->syncWavetable(); p->prepareToPlay (48000.0, 64); juce::AudioBuffer<float> buf (2, 64); juce::MidiBuffer m;
            for (int i = -200; i < (int) best.size(); ++i) { m.clear(); if (i == -200) for (int k = 0; k < 16; ++k) m.addEvent (juce::MidiMessage::noteOn (1, 36 + 3 * k, (juce::uint8) 100), k); const auto t0 = std::chrono::steady_clock::now(); p->processBlock (buf, m); if (i >= 0) best[(size_t) i] = std::min (best[(size_t) i], std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count()); }
        }
        double sum = 0; for (double x : best) sum += x; return 100.0 * sum / (double) best.size() * 750.0;
    };
    for (auto& c : kHybridCases) { if (! only.empty() && only != c.name) continue; const double off = cost (c.base, ""), on = cost (c.base, c.set); std::printf ("hybrid;%s;without %.2f;with %.2f;per voice %+.3f %%\n", c.name, off, on, (on - off) / 16.0); std::fflush (stdout); }
}

// notes <program> <note file: start length note velocity, in seconds> <out.f32> <seconds> [k=v,...]: a preset plays a part of the heard examples (Tools/hybrid_prototyp/notes.py)
// at 130 bpm, 48 kHz, stereo float32. Out to compare with the prototype: Tools/hybrid_vergleich.py
static int notesReport (int program, const char* part, const char* to, double seconds, const std::string& set)
{
    struct Head : juce::AudioPlayHead { double ppq = 0; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (130.0); i.setPpqPosition (ppq); i.setIsPlaying (true); return i; } } head;
    constexpr int block = 256; auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, block); p->setPlayHead (&head); p->prepareToPlay (48000.0, block); p->setCurrentProgram (program); if (! set.empty()) setList (*p, set.c_str());
    p->syncWavetable(); p->prepareToPlay (48000.0, block); const int late = p->getLatencySamples(), total = (int) (seconds * 48000.0);
    struct Ev { int at; juce::MidiMessage m; }; std::vector<Ev> evs; std::ifstream in (part); double t, d; int n, v;
    while (in >> t >> d >> n >> v) { evs.push_back ({ (int) (t * 48000.0), juce::MidiMessage::noteOn (1, n, (juce::uint8) v) }); evs.push_back ({ (int) ((t + d) * 48000.0), juce::MidiMessage::noteOff (1, n) }); }
    if (evs.empty()) { std::printf ("no notes in %s\n", part); return 2; }
    std::stable_sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.at != b.at ? a.at < b.at : a.m.isNoteOff() && ! b.m.isNoteOff(); });
    std::vector<float> out; juce::AudioBuffer<float> buf (2, block); size_t next = 0; double worst = 0, sum = 0; int blocks = 0;
    for (int i = 0; i < total + late; i += block, ++blocks)
    {
        juce::MidiBuffer m; for (; next < evs.size() && evs[next].at < i + block; ++next) m.addEvent (evs[next].m, evs[next].at - i);
        head.ppq = (double) i / 48000.0 * 130.0 / 60.0; const auto t0 = std::chrono::steady_clock::now(); p->processBlock (buf, m); const double e = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() * 48000.0 / block * 100.0; worst = std::max (worst, e); sum += e;
        for (int k = 0; k < block; ++k) if (i + k >= late) { out.push_back (buf.getSample (0, k)); out.push_back (buf.getSample (1, k)); }
    }
    p->setPlayHead (nullptr); std::ofstream (to, std::ios::binary).write (reinterpret_cast<const char*> (out.data()), (std::streamsize) (out.size() * sizeof (float)));
    std::printf ("notes;%d;mean %.1f %%;heaviest block %.1f %%\n", program, sum / blocks, worst); return 0;
}

// raw <sound of the library>: every zone as mono float32 at 48 kHz, as grains and own tables read it, for the prototype (Tools/hybrid_prototyp): <folder>/<sound>_<zone>.f32, its root is printed
static int rawReport (const juce::File& dir, const char* id)
{
    juce::SharedResourcePointer<wts::SoundLibrary> lib; const auto s = lib->load (id); if (s == nullptr) { std::printf ("no sound %s\n", id); return 2; } dir.createDirectory();
    for (size_t k = 0; k < s->zones.size(); ++k) { const auto x = wts::spec::renderNatural (s->zones[k], 0); const auto f = dir.getChildFile (juce::String (id) + "_" + juce::String ((int) k) + ".f32"); f.replaceWithData (x.data(), x.size() * sizeof (float)); std::printf ("raw;%s;%d;%.2f;%.2f\n", f.getFullPathName().toRawUTF8(), (int) k, s->zones[k].rootHz, (double) x.size() / 48000.0); }
    return 0;
}

// ui <uiPage> <0 at rest, 1 a note is held, 2 the melody runs> [seconds]: processor time the open window takes while nobody touches it (needs a display: xvfb-run; std::clock counts processor time on Linux only)
static void uiReport (int page, int what, double seconds)
{
    struct Feeder : juce::Timer      // the audio of the note or the melody on the message thread; its time is measured and taken out
    {
        WTSynthProcessor& p; juce::AudioBuffer<float> b { 2, 1600 }; juce::MidiBuffer m; double spent = 0; const bool sound;
        Feeder (WTSynthProcessor& pr, int s) : p (pr), sound (s != 0) { if (s == 1) m.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0); startTimerHz (30); }
        void timerCallback() override { if (! sound) return; const auto t0 = std::clock(); p.processBlock (b, m); m.clear(); spent += (double) (std::clock() - t0) / CLOCKS_PER_SEC; }
    };
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 1600); p->prepareToPlay (kSr, 1600); p->setCurrentProgram (219); p->uiPage.store (page); if (what == 2) for (const char* id : { "gen_on", "gen_build" }) p->apvts.getParameter (id)->setValueNotifyingHost (1.0f);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded()); ed->addToDesktop (0); ed->setVisible (true);
    Feeder feed (*p, what); std::clock_t c0 = 0; double t0 = 0;
    juce::Timer::callAfterDelay (700, [&] { feed.spent = 0; c0 = std::clock(); t0 = juce::Time::getMillisecondCounterHiRes(); });
    juce::Timer::callAfterDelay (700 + (int) (1000.0 * seconds), [&]
    {
        const double cpu = (double) (std::clock() - c0) / CLOCKS_PER_SEC - feed.spent, wall = 0.001 * (juce::Time::getMillisecondCounterHiRes() - t0);
        std::printf ("ui;page %d;%s;%.1f %% of one core\n", page, what == 2 ? "melody runs" : what == 1 ? "note held" : "at rest", 100.0 * cpu / wall); juce::MessageManager::getInstance()->stopDispatchLoop();
    });
    juce::MessageManager::getInstance()->runDispatchLoop();      // the loop runs only once per process: one page per call
    feed.stopTimer(); ed->removeFromDesktop(); p->editorBeingDeleted (ed.get()); ed.reset();
}

// Neon-Review Teil A.2: Pegel am Eingang des Verzerrers. Verzerrung aus (drive 0, bias 0, comp 0), Master 0 dB, kein Limiter:
// der Ausgang ist dann der Verzerrer-Eingang (bis auf den 10-Hz-DC-Blocker). Ausgabe: Spitze je 50-ms-Fenster und Fenster A (0,30..0,98 s).
static void probeShaperInput (int program, const char* name, const std::vector<int>& notes)
{
    for (int note : notes)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 1024); p->prepareToPlay (kSr, 1024);
        p->setCurrentProgram (program);
        setParam (*p, "drive", 0.0f); setParam (*p, "dist_bias", 0.0f); setParam (*p, "dist_comp", 0.0f); setParam (*p, "master", 0.0f); setParam (*p, "limiter", 0.0f);
        const auto o = renderNote (*p, note, 110, 2.0, 3.0, 512);
        std::printf ("%s note %d: peak per 50 ms @ 0.05/0.1/0.2/0.3/0.5/1.0/1.5/2.0 s:", name, note);
        for (double t : { 0.05, 0.1, 0.2, 0.3, 0.5, 1.0, 1.5, 2.0 })
        { const int a = (int) (t * kSr), b = a + (int) (0.05 * kSr); float pk = 0; for (int i = a; i < b; ++i) pk = std::max (pk, std::abs (o.l[(size_t) i])); std::printf (" %.3f", pk); }
        float pkA = 0; for (int i = (int) (0.30 * kSr); i < (int) (0.98 * kSr); ++i) pkA = std::max (pkA, std::abs (o.l[(size_t) i]));
        float pkAll = 0; for (size_t i = 0; i < o.l.size(); ++i) pkAll = std::max (pkAll, std::abs (o.l[i]));
        std::printf ("  | window A peak %.3f, overall peak %.3f\n", pkA, pkAll);
    }
}


// Neon review part C: 808 presets on E1/A1/C1/C2. Settle time of the pitch (last cycle outside +-0.3 semitone), level, H2/H3 re H1 (0.3 s .. 0.98 s),
// envelope decay (time to -20 dB after the peak, T60 estimate = 3 x that), pitch offset at t = pitch_env_ms (time-constant check).
static int programByName (WTSynthProcessor& p, const char* name)
{ for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == juce::String (name)) return i; return -1; }

static void report808()
{
    const char* names[] = { "Sub 808", "808 Classic Allround", "808 Tight Punch", "808 Long Tail" };
    std::printf ("preset | note | f0 | pitch_env amt st / ms | amp_d s | peak dBFS | rms 0.3-0.98 dBFS | H2 / H3 re H1 dB | pitch settle ms (+-0.3 st) | offset at t=tau st (expected amt/e) | t-20dB s -> T60 est s\n");
    for (const char* nm : names)
        for (int note : { 28, 33, 24, 36 })
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512);
            const int prog = programByName (*p, nm); if (prog < 0) { std::printf ("%s: not found\n", nm); break; }
            p->setCurrentProgram (prog);
            if (std::getenv ("WT_CLEAN") != nullptr) { setParam (*p, "glide", 0.0f); setParam (*p, "drive", 0.0f); setParam (*p, "dist_bias", 0.0f); setParam (*p, "dist_comp", 0.0f); setParam (*p, "limiter", 0.0f); }   // WT_CLEAN: isolate envelope and pitch law (no glide, no shaper)
            auto val = [&] (const char* id) { return (double) p->apvts.getParameter (id)->convertFrom0to1 (p->apvts.getParameter (id)->getValue()); };
            const double amt = val ("pitch_env_amt"), tau = val ("pitch_env_ms"), ampD = val ("amp_d");
            const auto o = renderNote (*p, note, 110, 2.5, 4.0, 512);
            const double f0 = midiHz (note);
            double pk = 0; for (float v : o.l) pk = std::max (pk, (double) std::abs (v));
            const double lvl = db20 (rmsOf (o.l, (int) (0.3 * kSr), (int) (0.98 * kSr)));
            const auto sp = ampSpec (o.l, (int) (0.3 * kSr));
            double fm, a1, a2, a3; peakNear (sp, f0, fm, a1); peakNear (sp, 2 * f0, fm, a2); peakNear (sp, 3 * f0, fm, a3);
            // rising zero crossings -> cycle frequencies (the clean sub dominates)
            std::vector<double> tz; for (size_t i = 1; i < o.l.size() && i < (size_t) (2.4 * kSr); ++i) if (o.l[i - 1] < 0 && o.l[i] >= 0) tz.push_back (((double) i - 1.0 + (double) (-o.l[i - 1]) / (double) (o.l[i] - o.l[i - 1])) / kSr);
            double lastBad = 0; double atTau = 0; bool gotTau = false;
            for (size_t i = 0; i + 1 < tz.size(); ++i)
            {
                const double f = 1.0 / (tz[i + 1] - tz[i]), st = 12.0 * std::log2 (f / f0);
                if (tz[i] > 0.02 && std::abs (st) > 0.3) lastBad = tz[i + 1];
                if (! gotTau && tz[i] >= tau * 1e-3) { atTau = st; gotTau = true; }
            }
            // fit st(t) = A exp(-t/tau_fit) on cycles between 0.2 tau and 3 tau (cycle mid-points, offset above 0.05 st)
            double sx = 0, sy = 0, sxx = 0, sxy = 0; int nf = 0;
            for (size_t i = 0; i + 1 < tz.size(); ++i)
            {
                const double tm = 0.5 * (tz[i] + tz[i + 1]), st = 12.0 * std::log2 ((1.0 / (tz[i + 1] - tz[i])) / f0);
                if (tm >= 0.2 * tau * 1e-3 && tm <= 3.0 * tau * 1e-3 && st > 0.05) { const double y = std::log (st); sx += tm; sy += y; sxx += tm * tm; sxy += tm * y; ++nf; }
            }
            const double slope = nf > 2 ? (nf * sxy - sx * sy) / (nf * sxx - sx * sx) : 0.0, tauFit = slope < 0 ? -1000.0 / slope : 0.0, aFit = nf > 2 ? std::exp ((sy - slope * sx) / nf) : 0.0;
            std::printf ("   fit: A %.1f st, tau %.1f ms (set %.0f st / %.0f ms, %d cycles)\n", aFit, tauFit, amt, tau, nf);
            // envelope: 20 ms RMS windows; time from the peak window to -20 dB
            const int w = (int) (0.02 * kSr); double bestE = 0; int bestI = 0; std::vector<double> e;
            for (int i = 0; i + w < (int) (2.4 * kSr); i += w) { const double r = rmsOf (o.l, i, i + w); e.push_back (r); if (r > bestE) { bestE = r; bestI = (int) e.size() - 1; } }
            double t20 = -1; for (size_t i = (size_t) bestI; i < e.size(); ++i) if (e[i] < bestE * 0.1) { t20 = (double) (i - (size_t) bestI) * 0.02; break; }
            std::printf ("%s | %d | %.1f | %.0f / %.0f | %.2f | %.1f | %.1f | %.1f / %.1f | %.0f | %+.2f (%.2f) | %s\n", nm, note, f0, amt, tau, ampD, db20 (pk), lvl,
                         db20 (a2 / (a1 + 1e-30)), db20 (a3 / (a1 + 1e-30)), lastBad * 1000.0, atTau, amt / 2.718281828,
                         t20 < 0 ? "not within 2.4 s" : (std::to_string (t20).substr (0, 4) + " -> " + std::to_string (3 * t20).substr (0, 4)).c_str());
        }
}


// Neon review part D: Fat Saw family on C2/C3. Crest (peak / rms over 0.3..1.3 s), H2/H3 re H1 of the mid signal, band energy shares, side/mid per band,
// L/R correlation below 150 Hz (spectral, bins < 150 Hz), mono loss.
static void reportFat()
{
    const char* names[] = { "Fat Saw Bass", "SAW Wide Core", "SAW Tight Core", "SAW Split 250", "SAW Wide Stack" };
    struct Band { double lo, hi; };
    const Band bands[] = { { 20, 150 }, { 150, 600 }, { 600, 2000 }, { 2000, 8000 } };
    std::printf ("preset | note | crest dB | peak dBFS | H2 / H3 re H1 dB (mid) | energy share <150/150-600/600-2k/2k-8k %% | side/mid dB per band | corr <150 Hz | mono loss dB\n");
    for (const char* nm : names)
        for (int note : { 36, 48 })
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512);
            const int prog = programByName (*p, nm); if (prog < 0) { std::printf ("%s: not found\n", nm); break; }
            p->setCurrentProgram (prog);
            const auto o = renderNote (*p, note, 110, 2.0, 2.5, 512);
            const int a0 = (int) (0.3 * kSr), n = (int) (1.0 * kSr);
            double pk = 0, s2 = 0; for (int i = a0; i < a0 + n; ++i) { const double v = std::max (std::abs (o.l[(size_t) i]), std::abs (o.r[(size_t) i])); pk = std::max (pk, v); s2 += 0.5 * ((double) o.l[(size_t) i] * o.l[(size_t) i] + (double) o.r[(size_t) i] * o.r[(size_t) i]); }
            const double rms = std::sqrt (s2 / n), crest = db20 (pk / (rms + 1e-30));
            std::vector<std::complex<double>> L ((size_t) kN), R ((size_t) kN);
            for (int i = 0; i < kN; ++i) { const double w = 0.5 - 0.5 * std::cos (6.283185307179586 * i / kN); L[(size_t) i] = { w * o.l[(size_t) (a0 + i)], 0.0 }; R[(size_t) i] = { w * o.r[(size_t) (a0 + i)], 0.0 }; }
            wts::fft (L, false); wts::fft (R, false);
            std::vector<double> mid ((size_t) kN / 2);
            double eb[4] = { 0, 0, 0, 0 }, es[4] = { 0, 0, 0, 0 }, em[4] = { 0, 0, 0, 0 }, cLR = 0, cLL = 0, cRR = 0, eTot = 0;
            for (int k = 1; k < kN / 2; ++k)
            {
                const auto m = 0.5 * (L[(size_t) k] + R[(size_t) k]), sd = 0.5 * (L[(size_t) k] - R[(size_t) k]);
                mid[(size_t) k] = std::abs (m) * 4.0 / kN; const double f = binHz (k), pm = std::norm (m), ps = std::norm (sd);
                for (int b = 0; b < 4; ++b) if (f >= bands[b].lo && f < bands[b].hi) { eb[b] += pm + ps; em[b] += pm; es[b] += ps; }
                if (f < 150.0 && f >= 20.0) { cLR += (L[(size_t) k] * std::conj (R[(size_t) k])).real(); cLL += std::norm (L[(size_t) k]); cRR += std::norm (R[(size_t) k]); }
                if (f >= 20.0 && f < 8000.0) eTot += pm + ps;
            }
            const double f0 = midiHz (note); double fm, a1, a2, a3; peakNear (mid, f0, fm, a1); peakNear (mid, 2 * f0, fm, a2); peakNear (mid, 3 * f0, fm, a3);
            double monoEnergy = 0, lrEnergy = 0; for (int i = a0; i < a0 + n; ++i) { const double mm = 0.5 * ((double) o.l[(size_t) i] + o.r[(size_t) i]); monoEnergy += mm * mm; } lrEnergy = s2;
            std::printf ("%s | %d | %.1f | %.1f | %.1f / %.1f | %.1f/%.1f/%.1f/%.1f | %.1f/%.1f/%.1f/%.1f | %.2f | %.2f\n", nm, note, crest, db20 (pk), db20 (a2 / (a1 + 1e-30)), db20 (a3 / (a1 + 1e-30)),
                         100 * eb[0] / eTot, 100 * eb[1] / eTot, 100 * eb[2] / eTot, 100 * eb[3] / eTot,
                         db10 (es[0] / (em[0] + 1e-30)), db10 (es[1] / (em[1] + 1e-30)), db10 (es[2] / (em[2] + 1e-30)), db10 (es[3] / (em[3] + 1e-30)),
                         cLR / std::sqrt (cLL * cRR + 1e-30), db10 (monoEnergy / (lrEnergy + 1e-30)));
        }
}

// Neon-Review Teil A.3: Spektrum der Tabellen auf Level 0. Klassisch Saege/Rechteck gegen das ideale 1/h-Spektrum (dB je Oberton),
// erzeugte Tabelle: Verhaeltnis Tabelle/Quellframe und Ueberschwingen (Gibbs) der Saege.
static std::vector<double> harmSpec (const float* x)
{
    std::vector<std::complex<double>> a (2048); for (int i = 0; i < 2048; ++i) a[(size_t) i] = { (double) x[i], 0.0 };
    wts::fft (a, false); std::vector<double> m (1024); for (int h = 0; h < 1024; ++h) m[(size_t) h] = std::abs (a[(size_t) h]) / 1024.0; return m;
}
static void tablesReport()
{
    {   // Teil E: per-table median RMS (C2/C3 levels, all frames) before the gain, and the gain applied
        std::vector<float> fr0; std::printf("table  medianRms  gain(dB)\n");
        for (int ti = 0; ti < wts::wtgen::kNumTables; ++ti)
        { wts::wtgen::generate (ti, wts::wtgen::kDefaultSeed, fr0); wts::WavetableSet w (false); w.buildFromFrames (fr0.data(), wts::wtgen::kFrames);
          std::printf ("%2d  %.4f  %+.2f\n", ti, w.tableMedianRms, 20 * std::log10 (w.tableGain)); }
    }
    wts::WavetableSet cl (true);
    const int hs[] = { 1, 10, 100, 300, 500, 700, 900, 1000 };
    for (int fr : { 2, 3 })
    {
        const auto m = harmSpec (cl.table (fr, 0));
        std::printf ("classic %s level 0, deviation from ideal 1/h (dB, ref h=1):", fr == 2 ? "saw" : "square");
        for (int h0 : hs) { const int h = fr == 3 ? (h0 | 1) : h0; std::printf ("  h%d:%+.2f", h, db20 (m[(size_t) h] / m[1]) - db20 (1.0 / h)); }
        float pk = 0; for (int i = 0; i < 2048; ++i) pk = std::max (pk, std::abs (cl.table (fr, 0)[i]));
        std::printf ("  | peak %.4f\n", pk);
    }
    std::vector<float> fr; int ti = 0;
    for (ti = 0; ti < wts::wtgen::kNumTables; ++ti)      // first table whose frame 16 has real energy above harmonic 700 (otherwise the ratio is noise/noise)
    { wts::wtgen::generate (ti, wts::wtgen::kDefaultSeed, fr); const auto m = harmSpec (fr.data() + 16 * 2048); double hi = 0; for (int h = 700; h < 1000; ++h) hi += m[(size_t) h]; if (hi > 1e-3 * m[1]) break; }
    std::printf ("generated table %d (first with broadband content)\n", ti);
    wts::WavetableSet gs (false); gs.buildFromFrames (fr.data(), wts::wtgen::kFrames);
    for (int f : { 16 })
    {
        const auto mf = harmSpec (fr.data() + (size_t) f * 2048), mt = harmSpec (gs.table (f, 0));
        std::printf ("  frame %d: set/frame (dB):", f);
        for (int h : hs) std::printf ("  h%d:%+.2f", h, db20 (mt[(size_t) h] / (mf[(size_t) h] + 1e-30)));
        std::printf ("   frame h/h1 (dB):"); for (int h : hs) std::printf ("  h%d:%+.1f", h, db20 (mf[(size_t) h] / (mf[1] + 1e-30)));
        std::printf ("\n");
    }
}

// Roadmap step 4: extended bench. Single notes C3/C4/C5 (7 s, 5 s held), the chord C3-E3-G3-B3 (8 s, 5 s held), long time windows for pads.
// `programs` = program indices (0..2 legacy, 3.. factory). Reports peak, true peak, RMS in four windows, centroid early/late, L/R correlation and mono loss.
static Stereo renderNotes (WTSynthProcessor& p, const std::vector<int>& notes, int vel, double holdSec, double totalSec, int blk, double bpm = 140.0)
{
    FakeHead head; head.bpm = bpm; p.setPlayHead (&head);
    Stereo o; juce::AudioBuffer<float> b (2, blk); juce::MidiBuffer m;
    const int total = (int) (totalSec * kSr), hold = (int) (holdSec * kSr);
    for (int pos = 0; pos < total; pos += blk)
    {
        m.clear();
        if (pos == 0) for (int n : notes) { const juce::uint8 on[3] = { 0x90, (juce::uint8) n, (juce::uint8) vel }; m.addEvent (on, 3, 0); }
        if (hold >= pos && hold < pos + blk) for (int n : notes) { const juce::uint8 off[3] = { 0x80, (juce::uint8) n, 0 }; m.addEvent (off, 3, hold - pos); }
        b.clear(); p.processBlock (b, m);
        o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + blk); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + blk);
    }
    p.setPlayHead (nullptr); o.l.resize ((size_t) total); o.r.resize ((size_t) total); return o;
}
static std::string extRow (const std::string& name, const std::string& what, const Stereo& o, double total)
{
    double pk = 0; for (size_t i = 0; i < o.l.size(); ++i) pk = std::max (pk, std::max ((double) std::abs (o.l[i]), (double) std::abs (o.r[i])));
    auto rms = [&] (double a, double b2) { const int i0 = (int) (a * kSr), i1 = std::min ((int) (b2 * kSr), (int) o.l.size()); const double l = rmsOf (o.l, i0, i1), r = rmsOf (o.r, i0, i1); return std::max (-120.0, db20 (std::sqrt (0.5 * (l * l + r * r)))); };
    std::vector<float> mono (o.l.size()); for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (o.l[i] + o.r[i]);
    double sl = 0, sr2 = 0, slr = 0; const int i0 = (int) (0.5 * kSr), i1 = std::min ((int) (total * kSr) - 1, (int) o.l.size());
    for (int i = i0; i < i1; ++i) { sl += (double) o.l[(size_t) i] * o.l[(size_t) i]; sr2 += (double) o.r[(size_t) i] * o.r[(size_t) i]; slr += (double) o.l[(size_t) i] * o.r[(size_t) i]; }
    const double corr = slr / std::sqrt (sl * sr2 + 1e-30), monoLoss = db10 ((rmsOf (mono, i0, i1) * rmsOf (mono, i0, i1)) / (0.5 * (sl + sr2) / std::max (1, i1 - i0) + 1e-30));
    const int cA = (int) (0.5 * kSr), cB = std::min ((int) ((total - 2.5) * kSr), (int) mono.size() - kN);
    const double c1 = centroidAt (mono, cA), c2 = cB > cA ? centroidAt (mono, cB) : 0.0;
    return "| " + name + " | " + what + " | " + f1 (db20 (pk)) + " | " + f1 (db20 (std::max (truePeak (o.l), truePeak (o.r)))) + " | " + f1 (rms (0.5, 1.5)) + " | " + f1 (rms (2.0, 3.0)) + " | " + f1 (rms (4.0, 5.0)) + " | " + f1 (rms (6.0, std::min (7.0, total))) + " | "
         + f0s (c1) + " → " + f0s (c2) + " | " + f2 (corr) + " | " + f2 (monoLoss) + " |\n";
}
static void extReport (const std::vector<int>& programs)
{
    std::string md = "| Preset | Material | Spitze dBFS | True Peak dBTP | RMS 0,5–1,5 s | 2–3 s | 4–5 s | 6–7 s | Schwerpunkt früh → spät (Hz) | Korrelation L/R | Mono-Verlust dB |\n|---|---|---|---|---|---|---|---|---|---|---|\n";
    for (int prog : programs)
    {
        juce::String nm; { auto q = std::make_unique<WTSynthProcessor>(); nm = q->getProgramName (prog); }
        for (int note : { 48, 60, 72 })
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512); p->setCurrentProgram (prog);
            md += extRow (nm.toStdString(), "Note " + std::to_string (note), renderNotes (*p, { note }, 110, 6.5, 8.0, 512), 8.0); std::fprintf (stderr, "ext %s %d\n", nm.toRawUTF8(), note);
        }
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512); p->setCurrentProgram (prog);
        md += extRow (nm.toStdString(), "Akkord C3-E3-G3-B3", renderNotes (*p, { 48, 52, 55, 59 }, 100, 7.5, 9.0, 512), 9.0);
    }
    std::puts (md.c_str());
}


// Neon-Nachtrag Punkt 2: reales 2x-Oversampling der Oszillator-Extras. Gleiche Methode wie der RenderTest-Aliastest (Engine direkt, wt 2/3,
// Filter offen, FFT 32768 Blackman-Harris, schlechtester Nicht-Partial-Bin relativ zum staerksten Partial), Vorher = osc_os aus, Nachher = an.
static std::vector<float> renderEngine (const wts::Params& sp, const std::vector<int>& notes, int total, int blk = 480, double fs = kSr)
{
    wts::SynthEngine eng; eng.setParams (sp); eng.prepare (fs);
    std::vector<float> out ((size_t) total, 0.0f);
    juce::AudioBuffer<float> buf (2, blk); juce::MidiBuffer midi;
    for (int done = 0; done < total; done += blk)
    {
        const int n = std::min (blk, total - done);
        buf.clear(); midi.clear();
        if (done == 0) { int t = 0; for (int nt : notes) { const juce::uint8 on[3] = { 0x90, (juce::uint8) nt, 127 }; midi.addEvent (on, 3, t++); } }
        eng.setParams (sp);
        eng.render (buf, midi, 0, n);
        for (int i = 0; i < n; ++i) out[(size_t) (done + i)] = buf.getSample (0, i);
    }
    return out;
}

static double aliasDb (wts::Params sp, int note, bool half)
{
    sp.wtPos = 2.0f / 3.0f; sp.cutoffHz = 20000.0f;
    constexpr double fs = 44100.0;   // wie der RenderTest und Messung-Paket2.md
    const auto o = renderEngine (sp, { note }, kN + 8192, 480, fs);
    std::vector<float> fd ((size_t) kN * 2, 0.0f);
    for (int i = 0; i < kN; ++i) fd[(size_t) i] = o[(size_t) (8192 + i)];
    juce::dsp::WindowingFunction<float> win ((size_t) kN, juce::dsp::WindowingFunction<float>::blackmanHarris);   // wie der RenderTest
    win.multiplyWithWindowingTable (fd.data(), (size_t) kN);
    juce::dsp::FFT fft (kFftOrder); fft.performFrequencyOnlyForwardTransform (fd.data());
    std::vector<double> a ((size_t) kN / 2); for (int i = 0; i < kN / 2; ++i) a[(size_t) i] = (double) fd[(size_t) i];
    const double f0 = midiHz (note);
    std::vector<char> nearB ((size_t) kN / 2, 0);
    for (int k = 1; k * f0 < fs * 0.5 + 100; ++k) for (int hh = 0; hh <= (half ? 1 : 0); ++hh) { const int c = (int) std::lround ((k - 0.5 * hh) * f0 / (fs / kN)); for (int j = c - 6; j <= c + 6; ++j) if (j >= 0 && j < kN / 2) nearB[(size_t) j] = 1; }
    double top = 0, rest = 0;
    for (int j = 1; j < kN / 2; ++j) { const double pw = a[(size_t) j] * a[(size_t) j]; if (nearB[(size_t) j]) top = std::max (top, pw); else rest = std::max (rest, pw); }
    return db10 (rest / (top + 1e-30));
}

// Option measurement for Neon's target (Warp alias <= -50 dB at C4/C5): worst inharmonic bin against the Warp depth, 2x on (default) and off. Measurement only, no feature.
static void warpScanReport()
{
    std::printf("| Warp-Tiefe | osc_os | C3 | C4 | C5 | C6 |\n|---|---|---|---|---|---|\n");
    for (float w : { 1.0f, 0.9f, 0.8f, 0.7f, 0.6f, 0.5f, 0.4f })
        for (int os = 1; os >= 0; --os)
        {
            wts::Params q; q.warpAmt = w; q.oscOs = os == 1;
            std::string row = "| " + f1 (w) + " | " + (os ? "2x" : "aus") + " |";
            for (int note : { 48, 60, 72, 84 }) row += " " + f1 (aliasDb (q, note, false)) + " |";
            std::printf ("%s\n", row.c_str());
        }
}

static void settle (WTSynthProcessor& p);
static double loudnessLU (const Stereo& o, int from, int to);
// Diagnosis of the dice re-level: the probe against the real chain for one roll, with variants of the measuring procedure.
static void levelDiag (int cls, int rollSeed, int smart)
{
    auto a = std::make_unique<WTSynthProcessor>(); a->setPlayConfigDetails (0, 2, kSr, 512); a->prepareToPlay (kSr, 512); a->setCurrentProgram (3 + 20 + cls); a->syncWavetable(); settle (*a);
    a->setDiceTarget (cls + 1); a->diceSeed ((uint32_t) rollSeed); if (smart) a->diceSmart(); else a->diceMutate();
    for (int rep = 0; rep < 3; ++rep) { a->setCurrentProgram (3 + 20 + cls); a->diceSeed ((uint32_t) rollSeed); if (smart) a->diceSmart(); else a->diceMutate(); std::printf ("repeat %d: probe lu0 %.2f peak0 %.2f chord %.2f\n", rep, a->diceLevelInfo.lu0, a->diceLevelInfo.peak0, a->diceLevelInfo.chordPeak0); }
    a->setCurrentProgram (3 + 20 + cls); a->diceSeed ((uint32_t) rollSeed); if (smart) a->diceSmart(); else a->diceMutate();
    const auto inf = a->diceLevelInfo; std::printf ("probe: lu0 %.2f peak0 %.2f trim %+.2f note %d chord %d\n", inf.lu0, inf.peak0, inf.trim, inf.note, (int) inf.chord);
    auto lu = [&] (WTSynthProcessor& w, bool trimZero, int settleBlocks, bool resetFirst)
    {
        setParam (w, "master", -6.0f); setParam (w, "arp_on", 0.0f); if (trimZero) { setParam (w, "out_trim", 0.0f); setParam (w, "limiter", 0.0f); }
        w.setPlayHead (nullptr); w.syncWavetable(); if (resetFirst) w.reset (); juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; for (int i = 0; i < settleBlocks; ++i) { b.clear(); w.processBlock (b, m); }
        const double aS = w.apvts.getRawParameterValue ("amp_a")->load(), aSlow = aS > 0.25 ? aS : 0.0, hold = 4.0 + aSlow;
        const auto o = renderNote (w, inf.note, 110, hold, hold, 512); std::printf ("  [hold %.2f s, shared meter %.2f LU, peak %.1f dBFS] ", hold, wts::loud::momentaryMaxLu (o.l.data(), o.r.data(), (int) (hold * kSr)), 20.0 * std::log10 (wts::loud::samplePeak (o.l.data(), (int) o.l.size()) + 1e-12)); return loudnessLU (o, 0, (int) (hold * kSr));
    };
    // variant 1: the rolled processor itself, as the HostTest measures it
    std::printf ("real a (trim 0, limiter off), settle 4 + reset + settle 4: %.2f LU\n", [&] { setParam (*a, "out_trim", 0.0f); setParam (*a, "limiter", 0.0f); a->setPlayHead (nullptr); settle (*a); a->reset (); settle (*a); return lu (*a, true, 0, false); }());
    // variant 2: a fresh processor with all parameters copied (what the probe is)
    auto f = std::make_unique<WTSynthProcessor>(); f->setPlayConfigDetails (0, 2, kSr, 512); f->prepareToPlay (kSr, 512);
    for (auto* q : a->getParameters()) if (auto* src = dynamic_cast<juce::AudioProcessorParameterWithID*> (q)) if (auto* dst = f->apvts.getParameter (src->paramID)) dst->setValueNotifyingHost (src->getValue());
    std::printf ("fresh copy, settle 12 + reset... : %.2f LU\n", lu (*f, true, 12, true));
    std::printf ("fresh copy again (same object, 2nd note after reset): %.2f LU\n", lu (*f, true, 12, true));
    auto f2 = std::make_unique<WTSynthProcessor>(); f2->setPlayConfigDetails (0, 2, kSr, 512); f2->prepareToPlay (kSr, 512);
    for (auto* q : a->getParameters()) if (auto* src = dynamic_cast<juce::AudioProcessorParameterWithID*> (q)) if (auto* dst = f2->apvts.getParameter (src->paramID)) dst->setValueNotifyingHost (src->getValue());
    { juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; for (int i = 0; i < 4; ++i) { b.clear(); f2->processBlock (b, m); } f2->reset (); }
    std::printf ("fresh copy, 4 blocks, reset, then 4 blocks settle: %.2f LU\n", lu (*f2, true, 4, false));
    for (int k = 0; k < 4; ++k) std::printf ("a again (note %d after reset, same procedure): %.2f LU\n", k, lu (*a, true, 12, true));
}

static void osReport()
{
    struct Case { const char* name; wts::Params p; bool half; };
    std::vector<Case> cs;
    { wts::Params q; q.warpAmt = 1.0f; cs.push_back ({ "Phase Warp 1,0", q, false }); }
    { wts::Params q; q.syncRatio = 1.5f; cs.push_back ({ "Hard Sync x1,5", q, true }); }
    { wts::Params q; q.pmDepth = 0.6f; q.pmRatio = 1; cs.push_back ({ "PM 2:1 Tiefe 0,6", q, false }); }
    { wts::Params q; q.pmDepth = 1.0f; q.pmRatio = 0; cs.push_back ({ "PM 1:1 Tiefe 1,0", q, false }); }
    { wts::Params q; q.syncRatio = 2.0f; cs.push_back ({ "Hard Sync x2", q, false }); }
    { wts::Params q; q.ringMix = 1.0f; q.ringRatio = 2; cs.push_back ({ "Ring x2", q, false }); }
    std::printf ("| Extra | Variante | C2 | C3 | C4 | C5 | C6 | schlechtester Bin C2..C4 |\n|---|---|---|---|---|---|---|---|---|\n");
    for (auto& c : cs)
        for (int os = 0; os < 2; ++os)
        {
            wts::Params q = c.p; q.oscOs = os == 1;
            std::string row = std::string ("| ") + (os == 0 ? c.name : "") + " | " + (os == 0 ? "vorher (aus)" : "nachher (2x)") + " |";
            double worst = -300;
            for (int note : { 36, 48, 60, 72, 84 }) { const double a = aliasDb (q, note, c.half); if (note <= 60) worst = std::max (worst, a); row += " " + f1 (a) + " |"; }
            std::printf ("%s %s |\n", row.c_str(), f1 (worst).c_str());
        }
}

// CPU: nur die Engine (kein FX), 16 Stimmen x Unisono 7, Block 512, 48 kHz. Bester von 3 Laeufen, Wanduhr, nicht deterministisch.
static void osCpuReport()
{
    struct Cs { const char* name; wts::Params p; };
    std::vector<Cs> cs;
    wts::Params b; b.unison = 7; b.detuneCents = 20.0f;
    cs.push_back ({ "keine Extras", b });
    { wts::Params q = b; q.warpAmt = 1.0f; cs.push_back ({ "nur Warp 1,0", q }); }
    { wts::Params q = b; q.syncRatio = 1.5f; cs.push_back ({ "nur Sync x1,5", q }); }
    { wts::Params q = b; q.pmDepth = 0.6f; q.pmRatio = 1; cs.push_back ({ "nur PM 2:1", q }); }
    { wts::Params q = b; q.warpAmt = 1.0f; q.syncRatio = 1.5f; q.pmDepth = 0.6f; q.pmRatio = 1; q.ringMix = 0.5f; q.ringRatio = 1; cs.push_back ({ "alle Extras", q }); }
    std::printf ("| Konfiguration | osc_os | ms pro s Audio | Kern-Anteil |\n|---|---|---|---|\n");
    for (auto& c : cs)
        for (int os = 0; os < 2; ++os)
        {
            if (std::string (c.name) == "keine Extras" && os == 1) continue;       // identischer Pfad, nur der Schalter aendert nichts
            wts::Params q = c.p; q.oscOs = os == 1;
            double best = 1e9;
            for (int run = 0; run < 3; ++run)
            {
                wts::SynthEngine eng; eng.setParams (q); eng.prepare (kSr);
                juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; std::vector<float> sb (512);
                for (int k = 0; k < 16; ++k) { const juce::uint8 on[3] = { 0x90, (juce::uint8) (36 + 2 * k), 100 }; midi.addEvent (on, 3, k); }
                const int blocks = (int) (4.0 * kSr / 512);
                const auto t0 = std::chrono::steady_clock::now();
                for (int i = 0; i < blocks; ++i) { buf.clear(); eng.setParams (q); eng.render (buf, midi, 0, 512, sb.data()); midi.clear(); }
                best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 4.0);
            }
            std::printf ("| %s | %s | %.1f | %.1f %% |\n", c.name, (std::string (c.name) == "keine Extras") ? "-" : (os ? "2x" : "aus"), best * 1000.0, best * 100.0);
        }
}

// ---- Neon-Nachtrag Punkt 1 (Messung-Paket4): alle Programme bei Master in der Mitte (-6 dB = Voreinstellung, Regler-Mitte ca. -7,1 dB), voller Effektweg ----
// Trim und Master gleiten nach einem Programmwechsel ~20 ms: stille Bloecke vorweg, damit die Messung den echten Pegel ab dem ersten Sample sieht.
static void settle (WTSynthProcessor& p) { juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; for (int i = 0; i < 4; ++i) { b.clear(); p.processBlock (b, m); } }

struct KWeight   // ITU-R BS.1770 K-Gewichtung, Koeffizienten fuer 48 kHz
{
    double z[2][2][2] {};   // [stage][channel][state]
    double step (int st, int ch, double x)
    {
        static const double b[2][3] = { { 1.53512485958697, -2.69169618940638, 1.19839281085285 }, { 1.0, -2.0, 1.0 } };
        static const double a[2][2] = { { -1.69065929318241, 0.73248077421585 }, { -1.99004745483398, 0.99007225036621 } };
        double* s = z[st][ch]; const double y = b[st][0] * x + s[0]; s[0] = b[st][1] * x - a[st][0] * y + s[1]; s[1] = b[st][2] * x - a[st][1] * y; return y;
    }
};
static double loudnessLU (const Stereo& o, int from, int to)   // groesste Momentan-Lautheit (400-ms-Bloecke, 100 ms Schritt, K-gewichtet, ohne Gating), LU = dB re 1 LUFS
{
    KWeight k; std::vector<double> e ((size_t) to, 0.0);
    for (int i = 0; i < to; ++i) { const double l = k.step (1, 0, k.step (0, 0, o.l[(size_t) i])), r = k.step (1, 1, k.step (0, 1, o.r[(size_t) i])); e[(size_t) i] = l * l + r * r; }
    const int blk = (int) (0.4 * kSr), hop = (int) (0.1 * kSr); double best = -200;
    for (int a0 = from; a0 + blk <= to; a0 += hop) { double ms = 0; for (int i = a0; i < a0 + blk; ++i) ms += e[(size_t) i]; best = std::max (best, -0.691 + db10 (ms / blk)); }
    return best;
}
struct PresetMeas { double peak = -200, tp = -200, rmsShort = -200, lu = -200, crest = 0, monoLoss = 0, corrLow = 1.0, corrLowMin = 1.0, lowDb = -200; };
static PresetMeas measureStereo (const Stereo& o, double attackSec, double holdSec)
{
    PresetMeas r; double pk = 0; for (size_t i = 0; i < o.l.size(); ++i) pk = std::max (pk, std::max ((double) std::abs (o.l[i]), (double) std::abs (o.r[i])));
    r.peak = db20 (pk); r.tp = db20 (std::max (truePeak (o.l), truePeak (o.r)));
    const int a0 = (int) ((attackSec + 0.05) * kSr), a1 = a0 + (int) (0.5 * kSr), h = (int) (holdSec * kSr);
    const double rl = rmsOf (o.l, a0, a1), rr = rmsOf (o.r, a0, a1);
    std::vector<float> mono ((size_t) (a1 - a0)); for (int i = a0; i < a1; ++i) mono[(size_t) (i - a0)] = 0.5f * (o.l[(size_t) i] + o.r[(size_t) i]);
    const double rm = rmsOf (mono, 0, a1 - a0), mean = 0.5 * (rl + rr);
    r.rmsShort = db20 (mean); r.crest = r.peak - r.rmsShort; r.monoLoss = -db20 (rm / (mean + 1e-12));
    r.lu = loudnessLU (o, 0, h);
    Lp4 fl (150.0), fr (150.0); std::vector<double> bl (o.l.size()), br (o.l.size());
    for (size_t i = 0; i < o.l.size(); ++i) { bl[i] = fl.process (o.l[i]); br[i] = fr.process (o.r[i]); }
    const int c0 = (int) ((attackSec + 0.05) * kSr), c1 = std::max (c0 + 4800, h);
    r.corrLow = pearson (bl, br, c0, std::min (c1, (int) bl.size()));
    { double sq = 0, tot = 0; const int e = std::min (c1, (int) bl.size()); for (int i = c0; i < e; ++i) { sq += 0.5 * (bl[(size_t) i] * bl[(size_t) i] + br[(size_t) i] * br[(size_t) i]); tot += 0.5 * ((double) o.l[(size_t) i] * o.l[(size_t) i] + (double) o.r[(size_t) i] * o.r[(size_t) i]); } r.lowDb = db10 (sq / (tot + 1e-30)); }   // Anteil der Energie unter 150 Hz
    return r;
}
static const char* const* const kCatNames = wts::kPresetCategories;
static bool isBass (const std::string& nm) { return wts::dice::classOfName (nm.c_str()) == wts::dice::kClsBass; }
static bool isChordPreset (const std::string& nm) { for (const char* pf : { "PAD", "SPC", "KEY", "BEL" }) if (nm.rfind (pf, 0) == 0) return true; return false; }
static int originOf (int prog) { return prog < 3 ? -1 : wts::kFactoryPresets[prog - 3].origin; }      // category of the level calibration (archive: the old one)
static void presetsReport (float masterDb, const char* csvPath, int from = 0, int to = 1 << 20)
{
    std::FILE* csv = csvPath ? std::fopen (csvPath, "w") : nullptr;
    std::printf ("| # | Preset | Kat. | Material | master | out_trim | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |\n|---|---|---|---|---|---|---|---|---|---|---|---|---|---|\n");
    for (int prog = from, nProg = std::min (to, std::make_unique<WTSynthProcessor>()->getNumPrograms()); prog < nProg; ++prog)
    {
        std::string nm; int cat = -1;
        { auto q = std::make_unique<WTSynthProcessor>(); nm = q->getProgramName (prog).toStdString(); }
        if (prog >= 3) cat = wts::kFactoryPresets[prog - 3].category;
        if ((std::getenv ("WT_FROM") != nullptr && prog < std::atoi (std::getenv ("WT_FROM"))) || (std::getenv ("WT_TO") != nullptr && prog >= std::atoi (std::getenv ("WT_TO")))) continue;      // a range of programs, for runs side by side
        if (std::getenv ("WT_CAT") != nullptr && cat != std::atoi (std::getenv ("WT_CAT"))) continue;      // one category only (calc_trims.py keeps the trims of the others)
        const int note = std::getenv ("WT_NOTE") != nullptr ? std::atoi (std::getenv ("WT_NOTE")) : (prog >= 3 && wts::playsHigh (originOf (prog), isBass (nm))) ? 60 : 36;   // WT_NOTE: diagnosis only
        for (int pass = 0; pass < 2; ++pass)
        {
            if (pass == 1 && ! (prog >= 3 && isChordPreset (nm))) break;
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512); p->setCurrentProgram (prog); setParam (*p, "arp_on", 0.0f); p->syncWavetable(); settle (*p);   // level reference = one held note: arpeggiator off
            setParam (*p, "master", masterDb); settle (*p);
            if (const char* extra = std::getenv ("WT_SET"))        // override settings, e.g. WT_SET="chorus_mode=0" (diagnosis only; without it the measurement is unchanged)
            {
                for (auto& kv : juce::StringArray::fromTokens (juce::String (extra), ",", ""))
                    setParam (*p, kv.upToFirstOccurrenceOf ("=", false, false).toRawUTF8(), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
                settle (*p);
            }
            const double aS = p->apvts.getRawParameterValue ("amp_a")->load(), aSlow = aS > 0.25 ? aS : 0.0;
            const double hold = 4.0 + aSlow, total = 6.0 + aSlow;
            const auto o = pass == 0 ? renderNote (*p, note, 110, hold, total, 512) : renderNotes (*p, { 48, 52, 55, 59 }, 110, hold, total, 512);
            const auto m = measureStereo (o, aSlow, hold);
            if (std::getenv ("WT_SET") != nullptr) std::fprintf (stderr, "lowband,%s,%d,%.3f,%.1f\n", nm.c_str(), pass, m.corrLow, m.lowDb);
            const float trim = p->apvts.getRawParameterValue ("out_trim")->load(), mst = p->apvts.getRawParameterValue ("master")->load();
            const std::string mat = pass == 0 ? std::string ("Note ") + std::to_string (note) : std::string ("Akkord C3-E3-G3-B3");
            std::printf ("| %d | %s | %s | %s | %.1f | %+.1f | %.1f | %.1f | %.1f | %.1f | %.1f | %.2f | %.3f |\n", prog, nm.c_str(), cat < 0 ? "Legacy" : kCatNames[cat], mat.c_str(), (double) mst, (double) trim, m.peak, m.tp, m.rmsShort, m.lu, m.crest, m.monoLoss, m.corrLow);
            double dryPeak = -200;    // wie der HostTest-Spitzentest: trocken (ohne Echo/Chorus/Disperser), Velocity 100, drei Noten
            if (pass == 0)
            {
                static const int bassN[3] = { 24, 36, 48 }, playN[3] = { 48, 60, 72 };
                for (int q = 0; q < 3; ++q)
                {
                    auto d = std::make_unique<WTSynthProcessor>(); d->setPlayConfigDetails (0, 2, kSr, 512); d->prepareToPlay (kSr, 512); d->setCurrentProgram (prog); setParam (*d, "arp_on", 0.0f); d->syncWavetable(); settle (*d);
                    setParam (*d, "echo_mix", 0.0f); setParam (*d, "chorus_mode", 0.0f); setParam (*d, "disp_amt", 0.0f); setParam (*d, "master", masterDb); settle (*d);
                    const auto od = renderNote (*d, (prog >= 3 && wts::playsHigh (originOf (prog), isBass (nm))) ? playN[q] : bassN[q], 100, 1.0 + aSlow, 1.4 + aSlow, 512);
                    float pk = 0; for (size_t i = 0; i < od.l.size(); ++i) pk = std::max (pk, std::max (std::abs (od.l[i]), std::abs (od.r[i])));
                    dryPeak = std::max (dryPeak, db20 (pk));
                }
            }
            if (csv) std::fprintf (csv, "%d,%s,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f,%.3f\n", prog, nm.c_str(), cat, pass, (double) trim, m.peak, m.tp, m.rmsShort, m.lu, m.crest, m.monoLoss, m.corrLow, dryPeak);
            std::fflush (stdout);
        }
    }
    if (csv) std::fclose (csv);
}

// ---- Hallanteil gegen trocken: Wet = Render mit Hall minus Render ohne (reverb_mix 0), Begrenzer/Echo/Rauschen aus, kurzer Akkord, RMS der ersten 0,5 s. ----
// WT_RT=4 ueberschreibt die Hallzeit; WT_NOTES="48,52,55" Akkordtoene, WT_ARP=1 Arpeggiator wie im Preset (sonst aus), Zusatzspalte: Akkord bis Attack + 2 s gehalten, letzte Sekunde (eingeschwungen, fuer langsame Attacks).
static void wetReport()
{
    std::vector<int> notes { 60, 64, 67 };
    if (const char* n = std::getenv ("WT_NOTES")) { notes.clear(); for (auto& t : juce::StringArray::fromTokens (juce::String (n), ",", "")) notes.push_back (t.getIntValue()); }
    const bool keepArp = std::getenv ("WT_ARP") != nullptr;
    std::printf ("| # | Preset | reverb_mix | RT60 s | Hallanteil dB (0..0,5 s) | bei Mix 1,0 | eingeschwungen | Attack s |\n|---|---|---|---|---|---|---|---|\n");
    for (int prog = 0, nProg = std::make_unique<WTSynthProcessor>()->getNumPrograms(); prog < nProg; ++prog)
    {
        const std::string nm = std::make_unique<WTSynthProcessor>()->getProgramName (prog).toStdString();
        float mix = 0.0f, rt = 0.0f; double aS = 0.0;
        { auto q = std::make_unique<WTSynthProcessor>(); q->setCurrentProgram (prog); mix = q->apvts.getRawParameterValue ("reverb_mix")->load(); rt = q->apvts.getRawParameterValue ("reverb_time")->load(); aS = q->apvts.getRawParameterValue ("amp_a")->load(); }
        if (mix <= 0.0f) continue;
        auto render = [&] (float m, double hold, double total)
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512); p->setCurrentProgram (prog); p->syncWavetable();
            if (! keepArp) setParam (*p, "arp_on", 0.0f);
            if (const char* t = std::getenv ("WT_RT")) setParam (*p, "reverb_time", (float) std::atof (t));
            setParam (*p, "limiter", 0.0f); setParam (*p, "echo_mix", 0.0f); setParam (*p, "noise_level", 0.0f); setParam (*p, "reverb_mix", m); settle (*p);
            return renderNotes (*p, notes, 100, hold, total, 512);
        };
        auto share = [&] (const Stereo& w, const Stereo& d, double a, double b)
        {
            double ew = 0, ed = 0; for (int i = (int) (a * kSr); i < (int) (b * kSr); ++i)
            { const double x = (double) w.l[(size_t) i] - d.l[(size_t) i], y = (double) w.r[(size_t) i] - d.r[(size_t) i]; ew += x * x + y * y; ed += (double) d.l[(size_t) i] * d.l[(size_t) i] + (double) d.r[(size_t) i] * d.r[(size_t) i]; }
            return db10 (ew / (ed + 1e-30));
        };
        const auto dry = render (0.0f, 0.25, 0.5), wet = render (mix, 0.25, 0.5), full = render (1.0f, 0.25, 0.5), dryS = render (0.0f, aS + 2.0, aS + 2.0), wetS = render (mix, aS + 2.0, aS + 2.0);
        std::printf ("| %d | %s | %.2f | %.1f | %.1f | %.1f | %.1f | %.2f |\n", prog, nm.c_str(), mix, rt, share (wet, dry, 0.0, 0.5), share (full, dry, 0.0, 0.5), share (wetS, dryS, aS + 1.0, aS + 2.0), aS);
        std::fflush (stdout);
    }
}

// ---- Hall 2 statt des alten Halls in den Werk-Presets (Schalter "Werk-Presets mit Hall 2"): Nasspegel beider Motoren, Dreiklang C4, nur das Hallsignal, K-gewichtet.
// hall2mix <von> <bis> [Datei]: Reglerwert, mit dem Hall 2 so laut ist wie der alte Hall. Beide bauen sich verschieden schnell auf, deshalb drei Spielweisen (Akkord 0,5 / 2 / 4 s gehalten)
// und die Mitte daraus; "Rest" ist der groesste Abstand, der dann in einer Spielweise bleibt. Datei: eine Zeile "Index Wert Rest" je Preset.
static void hall2MixReport (int from, int to, const char* file)
{
    std::FILE* out = file != nullptr ? std::fopen (file, "w") : nullptr;
    const int last = std::min (to, std::make_unique<WTSynthProcessor>()->getNumPrograms() - 1); static constexpr double holds[3] = { 0.5, 2.0, 4.0 };
    std::printf ("| # | Preset | Mix alt | Mix Hall 2 | alt LU (0,5 / 2 / 4 s) | mit gleichem Regler leiser um dB | Rest LU | mit Schalter: Abstand LU |\n|---|---|---|---|---|---|---|---|\n");
    for (int prog = std::max (3, from); prog <= last; ++prog)
    {
        float mix = 0.0f; { auto q = std::make_unique<WTSynthProcessor>(); q->setCurrentProgram (prog); mix = q->apvts.getRawParameterValue ("reverb_mix")->load(); }
        if (mix <= 0.0f) continue;
        double old[3] {}, gap[3] {}, sw[3] {}, gap2[3] {};      // gap2: at 120 bpm; echoes in time with the beat feed the reverb differently at another tempo
        for (int h = 0; h < 3; ++h) for (double bpm : { 140.0, 120.0 })
        {
            if (h == 0 && bpm < 130.0) continue;
            auto render = [&] (int way, bool wet)      // way 0 old, 1 Hall 2 with the same knob, 2 as the switch loads it
            {
                auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512);
                setParam (*p, "fx_hall2_presets", way == 2 ? 1.0f : 0.0f); p->setCurrentProgram (prog); p->syncWavetable();
                setParam (*p, "arp_on", 0.0f); setParam (*p, "limiter", 0.0f); setParam (*p, "noise_level", 0.0f); if (way == 1) setParam (*p, "rev_engine", 1.0f); if (! wet) setParam (*p, "reverb_mix", 0.0f); settle (*p);
                return renderNotes (*p, { 60, 64, 67 }, 100, holds[h], holds[h] + 1.0, 512, bpm);
            };
            const auto d = render (0, false);
            auto wetLu = [&] (int way) { auto w = render (way, true); for (size_t i = 0; i < w.l.size(); ++i) { w.l[i] -= d.l[i]; w.r[i] -= d.r[i]; } return wts::loud::momentaryMaxLu (w.l.data(), w.r.data(), (int) w.l.size()); };
            if (bpm < 130.0) { gap2[h] = wetLu (0) - wetLu (1); continue; }
            old[h] = wetLu (0); gap[h] = old[h] - wetLu (1); sw[h] = wetLu (2) - old[h];
        }
        const double way[4] = { gap[1], gap[2], gap2[1], gap2[2] };      // the two halls build up at different speeds: the middle between a chord held 2 s and 4 s, over both tempos
        const double hi = *std::max_element (way, way + 4), lo = *std::min_element (way, way + 4), mid = 0.25 * (way[0] + way[1] + way[2] + way[3]);
        const float m2 = std::min (1.0f, mix * (float) std::pow (10.0, mid / 20.0));
        std::printf ("| %d | %s | %.2f | %.3f | %.1f / %.1f / %.1f | %+.1f / %+.1f / %+.1f | %.2f | %+.2f / %+.2f / %+.2f |\n", prog, wts::kFactoryPresets[prog - 3].name, mix, m2, old[0], old[1], old[2], gap[0], gap[1], gap[2], 0.5 * (hi - lo), sw[0], sw[1], sw[2]); std::fflush (stdout);
        if (out != nullptr) { std::fprintf (out, "%d %.4f %.3f\n", prog - 3, m2, 0.5 * (hi - lo)); std::fflush (out); }
    }
    if (out != nullptr) std::fclose (out);
}

// ---- Rauschen: Oktavbaender eines Vierklangs gegen denselben Klang mit noise_level 0. WT_ONLY="PAD Atem neu" Preset, WT_VAR="a=1,b=2;a=3" zusaetzliche Varianten. ----
static void noiseReport()
{
    const std::string preset = std::getenv ("WT_ONLY") != nullptr ? std::getenv ("WT_ONLY") : "PAD Atem neu";
    auto render = [&] (const juce::String& set)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512);
        p->setCurrentProgram (programByName (*p, preset.c_str())); p->syncWavetable(); setParam (*p, "arp_on", 0.0f);
        for (auto& kv : juce::StringArray::fromTokens (set, ",", "")) setParam (*p, kv.upToFirstOccurrenceOf ("=", false, false).toRawUTF8(), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        settle (*p);
        return renderNotes (*p, { 48, 52, 55, 59 }, 100, 4.0, 4.0, 512);
    };
    static const double edge[7] = { 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0 };
    auto bands = [&] (const Stereo& o)
    {
        std::vector<double> e (7, 0.0);
        for (const auto* ch : { &o.l, &o.r }) for (double t : { 1.0, 1.7, 2.4, 3.1 })
        {
            const auto a = ampSpec (*ch, (int) (t * kSr));
            for (size_t i = 1; i < a.size(); ++i) { const double f = binHz ((int) i); for (int b = 0; b < 6; ++b) if (f >= edge[b] && f < edge[b + 1]) e[(size_t) b] += a[i] * a[i]; e[6] += a[i] * a[i]; }
        }
        return e;
    };
    const auto refO = render ("noise_level=0"); const auto ref = bands (refO); const double refLu = loudnessLU (refO, 0, (int) (4.0 * kSr));
    std::printf ("%s, Vierklang: Band gegen noise_level 0 in dB (Referenz-Bandpegel in Klammern, dB re Gesamt)\n| Einstellung | 250-500 | 0,5-1k | 1-2k | 2-4k | 4-8k | 8-16k | Lautheit LU |\n|---|---|---|---|---|---|---|---|\n| Referenz |", preset.c_str());
    for (int b = 0; b < 6; ++b) std::printf (" (%.1f) |", db10 (ref[(size_t) b] / ref[6]));
    std::printf (" (%.1f) |\n", refLu);
    juce::StringArray vars { "" };
    if (const char* v = std::getenv ("WT_VAR")) vars.addTokens (juce::String (v), ";", "");
    for (const auto& v : vars)
    {
        const auto o = render (v); const auto e = bands (o);
        std::printf ("| %s |", v.isEmpty() ? "wie im Preset" : v.toRawUTF8());
        for (int b = 0; b < 6; ++b) std::printf (" %+.1f |", db10 (e[(size_t) b] / (ref[(size_t) b] + 1e-30)));
        std::printf (" %+.2f |\n", loudnessLU (o, 0, (int) (4.0 * kSr)) - refLu); std::fflush (stdout);
    }
}

// ---- ACD-Muster (wie der Paar-Test): Anteil je Band an der Gesamtenergie. WT_VAR="a=1,b=2;..." Varianten auf "ACD Bass neu". ----
static void acdReport()
{
    struct Note { double on, off; int note; };
    static const Note pat[] = { { 0, 0.3, 36 }, { 0.25, 0.6, 48 }, { 0.75, 1.0, 36 }, { 1.0, 1.4, 39 }, { 1.5, 1.8, 36 }, { 2.0, 2.3, 36 }, { 2.25, 2.6, 48 }, { 3.0, 3.4, 43 } };
    auto render = [&] (const char* preset, const juce::String& set)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512);
        p->setCurrentProgram (programByName (*p, preset)); p->syncWavetable();
        for (auto& kv : juce::StringArray::fromTokens (set, ",", "")) setParam (*p, kv.upToFirstOccurrenceOf ("=", false, false).toRawUTF8(), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        settle (*p);
        FakeHead head; p->setPlayHead (&head);
        Stereo o; juce::AudioBuffer<float> b (2, 512);
        for (int at = 0; at < (int) (5 * kSr); at += 512)
        {
            juce::MidiBuffer m;
            for (const auto& n : pat)
            {
                const int on = (int) (n.on * kSr), off = (int) (n.off * kSr);
                if (on >= at && on < at + 512)   { const juce::uint8 d[3] = { 0x90, (juce::uint8) n.note, 100 }; m.addEvent (d, 3, on - at); }
                if (off >= at && off < at + 512) { const juce::uint8 d[3] = { 0x80, (juce::uint8) n.note, 0 }; m.addEvent (d, 3, off - at); }
            }
            b.clear(); p->processBlock (b, m);
            o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + 512);
        }
        p->setPlayHead (nullptr); return o;
    };
    static const double edge[6] = { 20.0, 250.0, 1000.0, 4000.0, 8000.0, 20000.0 };
    auto line = [&] (const std::string& label, const char* preset, const juce::String& set)
    {
        const auto o = render (preset, set);
        double e[6] {};
        for (const auto* ch : { &o.l, &o.r }) for (int from = 0; from + kN <= (int) o.l.size(); from += kN / 2)
        {
            const auto a = ampSpec (*ch, from);
            for (size_t i = 1; i < a.size(); ++i) { const double f = binHz ((int) i); for (int b = 0; b < 5; ++b) if (f >= edge[b] && f < edge[b + 1]) e[b] += a[i] * a[i]; e[5] += a[i] * a[i]; }
        }
        std::printf ("| %s | %.1f | %.1f | %.1f | %.1f | %.1f | %.1f |\n", label.c_str(), db10 (e[0] / e[5]), db10 (e[1] / e[5]), db10 (e[2] / e[5]), db10 (e[3] / e[5]), db10 (e[4] / e[5]), loudnessLU (o, 0, (int) (4.0 * kSr)));
        std::fflush (stdout);
    };
    std::printf ("| ACD-Muster | 20-250 | 0,25-1k | 1-4k | 4-8k | 8-20k (je dB re Gesamtenergie) | Lautheit LU |\n|---|---|---|---|---|---|---|\n");
    line ("ACD Bass alt", "ACD Bass alt", "");
    line ("ACD Bass neu", "ACD Bass neu", "");
    { auto q = std::make_unique<WTSynthProcessor>(); if (programByName (*q, "ACD Bass neu hell") >= 0) line ("ACD Bass neu hell", "ACD Bass neu hell", ""); }
    if (const char* v = std::getenv ("WT_VAR")) for (const auto& s : juce::StringArray::fromTokens (juce::String (v), ";", "")) line (s.toStdString(), "ACD Bass neu", s);
}

// ---- Mono-Summe wie der HostTest (ohne Echo/Chorus/Disperser, 0,05..0,5 s nach der Attack, kleinster Wert aus drei Noten) in Abhaengigkeit vom Hall-Mix. WT_ONLY="Name;Name" ----
// monoloss <from> <to>: what a preset loses when the output is summed to mono, as the button "Mono" shows it (power of the middle against the mean of left and right), over whole notes as played:
// three keys, 3 s held and 1 s after, arpeggio and song running. The worst of the three keys, that key, all three together, and the lowest reading of the display (about 1 s) on the way
static void monoLossReport (int from, int to)
{
    int count = 0; { auto q = std::make_unique<WTSynthProcessor>(); count = q->getNumPrograms(); }
    for (int prog = std::max (0, from); prog < std::min (count, to); ++prog)
    {
        static const int bassN[3] = { 29, 36, 43 }, playN[3] = { 48, 60, 72 }; double worst = 100.0, shown = 100.0, mids = 0, alls = 0; int at = 0; juce::String name;
        for (int q = 0; q < 3; ++q)
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512); p->setCurrentProgram (prog); p->syncWavetable(); name = p->getProgramName (prog); FakeHead head; p->setPlayHead (&head);
            const int note = wts::playsHigh (originOf (prog), isBass (name.toStdString())) ? playN[q] : bassN[q]; juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; double mid = 0, all = 0, gm = 0, ga = 0, top = 0; const double keep = std::exp (-512.0 / kSr);
            for (int i = 0; i < 375 + 20; ++i)
            {
                m.clear(); if (i == 20) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0); if (i == 20 + 281) m.addEvent (juce::MidiMessage::noteOff (1, note), 0); p->processBlock (b, m);
                double bm = 0, ba = 0; for (int k = 0; k < 512; ++k) { const double l = b.getSample (0, k), r = b.getSample (1, k); bm += 0.25 * (l + r) * (l + r); ba += 0.5 * (l * l + r * r); }
                mid += bm; all += ba; gm = gm * keep + bm; ga = ga * keep + ba; top = std::max (top, ga); if (ga > 0.01 * top) shown = std::min (shown, 10.0 * std::log10 ((gm + 1e-20) / (ga + 1e-20)));      // the reading while the sound is within 20 dB of its loudest second
            }
            p->setPlayHead (nullptr); const double loss = 10.0 * std::log10 ((mid + 1e-20) / (all + 1e-20)); if (loss < worst) { worst = loss; at = note; } mids += mid; alls += all;
        }
        std::printf ("%d;%s;%.1f;%d;%.1f;%.1f\n", prog, name.toRawUTF8(), worst, at, 10.0 * std::log10 ((mids + 1e-20) / (alls + 1e-20)), shown); std::fflush (stdout);
    }
}
static void monoReport()
{
    for (const auto& name : juce::StringArray::fromTokens (juce::String (std::getenv ("WT_ONLY") != nullptr ? std::getenv ("WT_ONLY") : ""), ";", ""))
    {
        int prog = -1; float mix = 0.0f; int cat = 0; double aS = 0.0;
        { auto q = std::make_unique<WTSynthProcessor>(); prog = programByName (*q, name.toRawUTF8()); if (prog < 3) continue; q->setCurrentProgram (prog); mix = q->apvts.getRawParameterValue ("reverb_mix")->load(); aS = q->apvts.getRawParameterValue ("amp_a")->load(); cat = wts::kFactoryPresets[prog - 3].category; }
        const double aSlow = aS > 0.25 ? aS : 0.0;
        std::printf ("%s (Mix %.2f):", name.toRawUTF8(), mix);
        for (float k : { 0.0f, 1.0f, 0.9f, 0.8f, 0.7f, 0.6f })
        {
            double worst = 10.0;
            static const int bassN[3] = { 24, 36, 48 }, playN[3] = { 48, 60, 72 };
            for (int q = 0; q < 3; ++q)
            {
                auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512); p->setCurrentProgram (prog); setParam (*p, "arp_on", 0.0f); p->syncWavetable(); settle (*p);
                setParam (*p, "echo_mix", 0.0f); setParam (*p, "chorus_mode", 0.0f); setParam (*p, "disp_amt", 0.0f); setParam (*p, "reverb_mix", mix * k); settle (*p);
                const auto o = renderNote (*p, wts::playsHigh (originOf (prog), isBass (name.toStdString())) ? playN[q] : bassN[q], 100, 1.0 + aSlow, 1.4 + aSlow, 512);
                const int a = 2400 + (int) (aSlow * kSr), b = 24000 + (int) (aSlow * kSr);
                std::vector<float> mono ((size_t) (b - a)); for (int i = a; i < b; ++i) mono[(size_t) (i - a)] = 0.5f * (o.l[(size_t) i] + o.r[(size_t) i]);
                worst = std::min (worst, rmsOf (mono, 0, b - a) / (0.5 * (rmsOf (o.l, a, b) + rmsOf (o.r, a, b)) + 1e-12));
            }
            std::printf ("  x%.1f=%.2f", k, worst); std::fflush (stdout);
        }
        std::printf ("\n");
    }
}

// ---- Spitzen ohne Begrenzer (Knie bei -2,2 dBFS). "arppeak": ARP Raum alt/neu, alle Dur- und Moll-Dreiklaenge auf den Grundtoenen C2..C5, Velocity 127, 8 s.
// "holdpeak": jedes Preset mit Hall, Akkorde lang gehalten (12 s), Velocity 110 ----
static double peakNoLimiter (const char* name, const std::vector<int>& notes, int vel, double seconds)
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512);
    p->setCurrentProgram (programByName (*p, name)); p->syncWavetable(); setParam (*p, "limiter", 0.0f); settle (*p);
    FakeHead head; p->setPlayHead (&head);
    juce::AudioBuffer<float> b (2, 512); float pk = 0.0f;
    for (int at = 0; at < (int) (seconds * kSr); at += 512)
    {
        juce::MidiBuffer m; if (at == 0) for (int n : notes) m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) vel), 0);
        b.clear(); p->processBlock (b, m);
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i) pk = std::max (pk, std::abs (b.getSample (ch, i)));
    }
    p->setPlayHead (nullptr);
    return 20.0 * std::log10 (pk + 1e-12);
}
static void arpPeakReport()
{
    for (const char* name : { "ARP Raum alt", "ARP Raum neu" })
    {
        double worst = -200.0, best = 200.0; std::string at; int n = 0, over = 0;
        for (int root = 36; root <= 72; ++root)
            for (int third : { 3, 4 })
            {
                const double db = peakNoLimiter (name, { root, root + third, root + 7 }, 127, 8.0); ++n; best = std::min (best, db);
                if (db > -2.24) ++over;
                if (db > worst) { worst = db; at = std::to_string (root) + (third == 4 ? " Dur" : " Moll"); }
            }
        std::printf ("%s: %d Dreiklaenge, Spitze %.2f .. %.2f dBFS (lautester: Grundton %s), ueber dem Knie: %d\n", name, n, best, worst, at.c_str(), over); std::fflush (stdout);
    }
}
// "arpvar <Preset>": where the level and the left/right balance of one preset come from
static void arpVariants (const char* name)
{
    int prog = 0; { auto q = std::make_unique<WTSynthProcessor>(); prog = programByName (*q, name); }
    auto row = [&] (const char* what, arplevel::Options o) { const auto a = arplevel::measure (prog, { 60 }, o); std::printf ("| %s | %.1f | %+.1f | %.1f |\n", what, a.lufs, a.balance(), a.peak); std::fflush (stdout); };
    arplevel::Options o; row ("wie Preset, Vel 100, 10 s", o); o.velocity = 127; row ("Vel 127", o); o.seconds = 4; row ("Vel 127, 4 s", o); o.playing = false; row ("Vel 127, 4 s, Host steht", o); o.velocity = 100; o.seconds = 10; row ("Host steht", o);
    for (auto& s : std::vector<std::pair<juce::String, float>> { { "echo_mix", 0 }, { "echo_mode", 0 }, { "voice_width", 0 }, { "timbre_drift", 0 }, { "osc2_unison", 1 }, { "osc2_level", 0 }, { "voice_spread", 0 }, { "osc2_spread", 0 }, { "phase_mode", 0 }, { "arp_oct", 0 } }) { arplevel::Options v; v.set = { s }; row ((s.first + " " + juce::String (s.second)).toRawUTF8(), v); }
}
// "arpset <Preset> id=v,id=v ...": the same measurement with own settings, one line per argument
static void arpSets (const char* name, int argc, char** argv, int from)
{
    int prog = 0; { auto q = std::make_unique<WTSynthProcessor>(); prog = programByName (*q, name); }
    for (int a = from; a < argc; ++a)
    {
        arplevel::Options o; for (auto& t : juce::StringArray::fromTokens (argv[a], ",", "")) if (t.contains ("=")) o.set.push_back ({ t.upToFirstOccurrenceOf ("=", false, false), t.fromFirstOccurrenceOf ("=", false, false).getFloatValue() });
        const auto x = arplevel::measure (prog, { 60 }, o), y = arplevel::measure (prog, { 60, 64, 67 }, o), z = arplevel::measure (prog, { 48 }, o);
        std::printf ("%-60s C4 %.1f LUFS %+.1f dB | Dreiklang %.1f %+.1f | C3 %.1f %+.1f\n", argv[a], x.lufs, x.balance(), y.lufs, y.balance(), z.lufs, z.balance()); std::fflush (stdout);
    }
}
// "arplevel": every preset that switches the arpeggiator on, measured with the arpeggiator RUNNING (120 BPM, 10 s): integrated loudness, left/right, peak
static void arpLevelReport()
{
    auto q = std::make_unique<WTSynthProcessor>();
    std::printf ("| Preset | C4: LUFS | links - rechts dB | Spitze dBFS | C4-E4-G4: LUFS | links - rechts dB | Spitze dBFS |\n|---|---|---|---|---|---|---|\n");
    for (int i = 0; i < q->getNumPrograms(); ++i)
    {
        q->setCurrentProgram (i); if (q->apvts.getRawParameterValue ("arp_on")->load() < 0.5f) continue;
        const auto a = arplevel::measure (i, { 60 }), c = arplevel::measure (i, { 60, 64, 67 });
        std::printf ("| %s | %.1f | %+.1f | %.1f | %.1f | %+.1f | %.1f |\n", q->getProgramName (i).toRawUTF8(), a.lufs, a.balance(), a.peak, c.lufs, c.balance(), c.peak); std::fflush (stdout);
    }
}
static void holdPeakReport()
{
    auto q = std::make_unique<WTSynthProcessor>();
    for (int i = 3; i < q->getNumPrograms(); ++i)
    {
        q->setCurrentProgram (i); if (q->apvts.getRawParameterValue ("reverb_mix")->load() <= 0.0f) continue;
        const juce::String name = q->getProgramName (i);
        const double a = peakNoLimiter (name.toRawUTF8(), { 48, 52, 55, 59 }, 110, 12.0), b = peakNoLimiter (name.toRawUTF8(), { 60, 64, 67 }, 110, 12.0);
        std::printf ("%-22s C3-E3-G3-B3 %6.1f   C4-E4-G4 %6.1f dBFS\n", name.toRawUTF8(), a, b); std::fflush (stdout);
    }
}

// ---- Runde 4: Pruefsumme je Programm (bitgleich-Nachweis). Feste MIDI-Folge mit Ueberlappung, Akkord, Bend, Mod-Rad, Kanal- und Tastendruck; 2 Durchlaeufe: Makros 0 / 1 ----
// The passage behind the checksums: chords, wheel, bend and pressure, 2.5 s
static uint64_t hashPassage (WTSynthProcessor& p, uint64_t h, int blk, double rate)
{
    struct E { int at; uint8_t b[3]; };
    const int s = (int) rate;
    const E ev[] = { { 0, { 0x90, 48, 100 } }, { s / 4, { 0x90, 55, 127 } }, { s / 3, { 0xB0, 1, 90 } }, { s / 2, { 0xA0, 55, 100 } }, { s * 6 / 10, { 0x80, 48, 0 } }, { s * 7 / 10, { 0x90, 60, 60 } },
                     { s * 8 / 10, { 0xE0, 0, 96 } }, { s * 9 / 10, { 0xD0, 80, 0 } }, { s, { 0x80, 55, 0 } }, { s * 11 / 10, { 0x80, 60, 0 } }, { s * 12 / 10, { 0x90, 36, 120 } }, { s * 12 / 10, { 0x90, 36 + 12, 110 } },
                     { s * 13 / 10, { 0x90, 52, 110 } }, { s * 13 / 10, { 0x90, 59, 110 } }, { s * 18 / 10, { 0x80, 36, 0 } }, { s * 18 / 10, { 0x80, 48, 0 } }, { s * 18 / 10, { 0x80, 52, 0 } }, { s * 18 / 10, { 0x80, 59, 0 } } };
    juce::AudioBuffer<float> b (2, blk);
    for (int pos = 0; pos < s * 5 / 2; pos += blk)
    {
        b.clear(); juce::MidiBuffer m;
        for (const auto& e : ev) if (e.at >= pos && e.at < pos + blk) m.addEvent (e.b, (e.b[0] & 0xF0) == 0xD0 ? 2 : 3, e.at - pos);
        p.processBlock (b, m);
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < blk; ++i) { uint32_t u; const float v = b.getSample (ch, i); std::memcpy (&u, &v, 4); h = (h ^ u) * 1099511628211ull; }
    }
    return h;
}
static void hashReport (int from, int to, bool noDrift, int blk = 512, double rate = kSr)       // programs from..to-1 (parallel runs); noDrift: timbre_drift forced to 0; blk, rate: other block sizes and sample rates ("hashat")
{
    for (int prog = from, nProg = std::min (to, std::make_unique<WTSynthProcessor>()->getNumPrograms()); prog < nProg; ++prog)
    {
        const std::string nm = std::make_unique<WTSynthProcessor>()->getProgramName (prog).toStdString();
        uint64_t h = 1469598103934665603ull;
        for (int pass = 0; pass < 2; ++pass)
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, rate, blk); p->prepareToPlay (rate, blk); p->setCurrentProgram (prog); if (noDrift) setParam (*p, "timbre_drift", 0.0f); p->syncWavetable(); settle (*p);
            if (pass == 1) { setParam (*p, "macro_grit", 1.0f); setParam (*p, "macro_motion", 1.0f); settle (*p); }
            h = hashPassage (*p, h, blk, rate);
        }
        std::printf ("%d,%s,%016llx\n", prog, nm.c_str(), (unsigned long long) h); std::fflush (stdout);
    }
}
// The same for the effect templates from..to-1, each on a bass, a lead and a pad
// Hybrid 5a: 24 held notes on 16 voices, so eight of them are taken over, then more notes over the same pedal. The passage above never takes a voice over. Entries: the programs, then the effect templates on program 40.
static void stealHashReport (int from, int to)
{
    const int nProg = 331, blk = 512, s = (int) kSr;      // the programs of the stand before this order keep their places in the list
    for (int k = from; k < std::min (to, nProg + wts::kNumFxTemplates); ++k)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, blk); p->prepareToPlay (kSr, blk); p->setNonRealtime (true); p->setCurrentProgram (k < nProg ? k : 40);
        const std::string nm = k < nProg ? p->getProgramName (k).toStdString() : wts::kFxTemplates[k - nProg].name; if (k >= nProg) p->loadEffects (wts::fxSetOf (wts::kFxTemplates[k - nProg])); p->syncWavetable(); settle (*p);
        uint64_t h = 1469598103934665603ull; juce::AudioBuffer<float> b (2, blk);
        for (int pos = 0; pos < s * 5 / 4; pos += blk)
        {
            b.clear(); juce::MidiBuffer m;
            for (int i = 0; i < 24; ++i) if (const int at = i * 911 + (i % 3) * 5; at >= pos && at < pos + blk) m.addEvent (juce::MidiMessage::noteOn (1, 36 + (i * 7) % 48, (juce::uint8) (60 + (i * 13) % 60)), at - pos);
            for (int i = 0; i < 8; ++i) if (const int at = s * 3 / 4 + i * 700; at >= pos && at < pos + blk) m.addEvent (juce::MidiMessage::noteOn (1, 40 + (i * 5) % 40, (juce::uint8) 100), at - pos);
            p->processBlock (b, m);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < blk; ++i) { uint32_t u; const float v = b.getSample (ch, i); std::memcpy (&u, &v, 4); h = (h ^ u) * 1099511628211ull; }
        }
        std::printf ("%d,%s,%016llx\n", k, nm.c_str(), (unsigned long long) h); std::fflush (stdout);
    }
}
static void fxHashReport (int from, int to)
{
    for (int k = from; k < std::min (to, wts::kNumFxTemplates); ++k)
    {
        uint64_t h = 1469598103934665603ull;
        for (const int prog : { 40, 91, 180 })
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512); p->setNonRealtime (true); p->setCurrentProgram (prog); p->loadEffects (wts::fxSetOf (wts::kFxTemplates[k]));
            p->syncWavetable(); settle (*p); h = hashPassage (*p, h, 512, kSr);
        }
        std::printf ("%d,%s,%016llx\n", k, wts::kFxTemplates[k].name, (unsigned long long) h); std::fflush (stdout);
    }
}

// ---- How long something is heard after the keys are let go (above -80 dBFS, windows of 50 ms, at most 70 s) against getTailLengthSeconds().
// Entries from..to-1: the programs, then the effect templates on "INIT Saw". A chord of three notes, held for 2 s.
static void tailReport (int from, int to)
{
    const int nProg = std::make_unique<WTSynthProcessor>()->getNumPrograms();
    for (int k = from; k < std::min (to, nProg + wts::kNumFxTemplates); ++k)
    {
        auto p = std::make_unique<WTSynthProcessor>(); constexpr int blk = 480;      // 10 ms
        p->setPlayConfigDetails (0, 2, kSr, blk); p->prepareToPlay (kSr, blk); p->setNonRealtime (true); std::string name;
        if (k < nProg) { p->setCurrentProgram (k); name = p->getProgramName (k).toStdString(); }
        else
        {
            for (int i = 0; i < nProg; ++i) if (p->getProgramName (i) == "INIT Saw") p->setCurrentProgram (i);
            const auto& t = wts::kFxTemplates[k - nProg]; wts::FxSet set;
            for (int s = 0; s < wts::kFxSlots; ++s) set.values.push_back ({ juce::String ("fx_slot") + juce::String (s), (float) t.slot[s] });
            for (const auto& v : t.p) if (v.id != nullptr && v.id[0] != 0) set.values.push_back ({ v.id, v.v });
            if (t.soundA != nullptr) set.soundA = t.soundA; if (t.soundB != nullptr) set.soundB = t.soundB; if (t.room != nullptr) set.room = t.room;
            p->loadEffects (set); name = std::string ("Vorlage ") + t.name;
        }
        if (const char* extra = std::getenv ("WT_SET"))      // "id=value,id=value": what no factory sound covers
            for (const auto& one : juce::StringArray::fromTokens (extra, ",", "")) { setParam (*p, one.upToFirstOccurrenceOf ("=", false, false).toRawUTF8(), one.fromFirstOccurrenceOf ("=", false, false).getFloatValue()); name += " " + one.toStdString(); }
        p->syncWavetable(); p->waitForRoom(); settle (*p);
        const int up = std::getenv ("WT_UP") != nullptr ? std::atoi (std::getenv ("WT_UP")) : 0;      // the chord moved by semitones
        juce::AudioBuffer<float> b (2, blk); juce::MidiBuffer m; const int hold = 200, most = hold + 7000; int last = hold, quiet = 0; double reported = 0;
        for (int w = 0; w < most; ++w)
        {
            float peak = 0;
            for (int q = 0; q < 1; ++q)
            {
                m.clear(); if (w == 0) for (int n : { 48, 55, 64 }) m.addEvent (juce::MidiMessage::noteOn (1, n + up, (juce::uint8) 100), 0); if (w == hold) for (int n : { 48, 55, 64 }) m.addEvent (juce::MidiMessage::noteOff (1, n + up), 0);
                b.clear(); p->processBlock (b, m); peak = std::max (peak, b.getMagnitude (0, blk));
            }
            if (w == hold) reported = p->getTailLengthSeconds();
            if (w < hold) continue;
            if (peak > 1.0e-4f) { last = w + 1; quiet = 0; } else if (++quiet > 1200) break;      // 12 s of silence: the longest echo is 8 s
        }
        std::printf ("tail;%d;%s;%.2f;%.2f\n", k, name.c_str(), 0.01 * (last - hold), reported); std::fflush (stdout);
    }
}

// ---- Runde 4: Drive-Makro. Lautheitssprung bei Makro Grit 0 -> 1: (A) mit den eigenen Strecken des Presets, (B) mit zusaetzlicher Strecke Grit -> Dist Drive 0,8 ----
static void driveMacroReport (float masterDb)
{
    std::printf ("| # | Preset | Material | out_trim | A: dLU | A: Spitze | B: dLU | B: Spitze | B: Mono-Verlust Makro 0 | Makro 1 |\n|---|---|---|---|---|---|---|---|---|---|---|\n");
    double worstA = -100, worstB = -100; int overA = 0, overB = 0;
    for (int prog = 3, nProg = std::make_unique<WTSynthProcessor>()->getNumPrograms(); prog < nProg; ++prog)
    {
        const std::string nm = std::make_unique<WTSynthProcessor>()->getProgramName (prog).toStdString();
        const int cat = wts::kFactoryPresets[prog - 3].category;
        const bool chord = isChordPreset (nm);
        if (const char* only = std::getenv ("WT_ONLY")) if (std::string (only).find (nm) == std::string::npos) continue;
        double lu[4], pk[4], ml[4], trim = 0;
        for (int v = 0; v < 4; ++v)       // 0: grit 0, 1: grit 1 (own routes), 2: grit 0 + added route, 3: grit 1 + added route
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512); p->setCurrentProgram (prog); setParam (*p, "arp_on", 0.0f); p->syncWavetable(); settle (*p);
            setParam (*p, "master", masterDb); setParam (*p, "macro_grit", (v & 1) ? 1.0f : 0.0f);
            if (v >= 2) { int free = 8; while (free > 1 && p->apvts.getRawParameterValue (("m" + juce::String (free) + "_src"))->load() > 0.5f) --free;
                          const std::string pre = "m" + std::to_string (free); setParam (*p, (pre + "_src").c_str(), 9); setParam (*p, (pre + "_dst").c_str(), 10); setParam (*p, (pre + "_amt").c_str(), 0.8f); }
            settle (*p); settle (*p);
            trim = p->apvts.getRawParameterValue ("out_trim")->load();
            const double aS = p->apvts.getRawParameterValue ("amp_a")->load(), aSlow = aS > 0.25 ? aS : 0.0, hold = 4.0 + aSlow, total = 4.5 + aSlow;
            const int note = wts::playsHigh (originOf (prog), isBass (nm)) ? 60 : 36;
            const auto o = chord ? renderNotes (*p, { 48, 52, 55, 59 }, 110, hold, total, 512) : renderNote (*p, note, 110, hold, total, 512);
            const auto m = measureStereo (o, aSlow, hold); lu[v] = m.lu; pk[v] = m.peak; ml[v] = m.monoLoss;
        }
        const double a = lu[1] - lu[0], b = lu[3] - lu[2];
        std::printf ("| %d | %s | %s | %+.1f | %+.1f | %.1f | %+.1f | %.1f | %.2f | %.2f |\n", prog, nm.c_str(), chord ? "Akkord" : "Note", trim, a, pk[1], b, pk[3], ml[2], ml[3]); std::fflush (stdout);
        worstA = std::max (worstA, a); worstB = std::max (worstB, b); overA += a > 6.0; overB += b > 6.0;
    }
    std::printf ("\nschlechtester Sprung A %+.1f LU (%d Presets ueber +6), B %+.1f LU (%d Presets ueber +6)\n", worstA, overA, worstB, overB);
}

// ---- Messung-Paket3: Modulation / Filter 2 / Hall / Arp, Funktion aus gegen an, Referenz-Presets, Master -6 dB, Trim wie im Preset ----
struct FeatSet { const char* label; std::vector<std::pair<const char*, float>> sets; };
static void featReport()
{
    struct Ref { const char* name; std::vector<int> notes; const char* mat; };
    const std::vector<Ref> refs { { "Fat Saw Bass", { 36 }, "Note 36" }, { "PAD Warm Analog", { 48, 52, 55, 59 }, "Akkord C3-E3-G3-B3" }, { "KEY Warm Tine", { 60 }, "Note 60" } };
    const std::vector<std::pair<const char*, std::vector<FeatSet>>> groups {
        { "Modulation", { { "LFO 1 -> Cutoff, Tiefe 0,7", { { "lfo_dest", 1 }, { "lfo_depth", 0.7f }, { "lfo_rate", 2.0f } } }, { "LFO 1 -> Welle, Tiefe 0,7", { { "lfo_dest", 3 }, { "lfo_depth", 0.7f }, { "lfo_rate", 2.0f } } },
                          { "Makro Grit 1,0 -> Dist Drive 0,8 (Matrix)", { { "macro_grit", 1.0f }, { "m1_src", 9 }, { "m1_dst", 10 }, { "m1_amt", 0.8f } } }, { "Makro Motion 1,0 -> WT-Position 0,6 (Matrix)", { { "macro_motion", 1.0f }, { "m1_src", 10 }, { "m1_dst", 2 }, { "m1_amt", 0.6f } } },
                          { "LFO 2 -> Cutoff 0,5 (Matrix)", { { "m1_src", 4 }, { "m1_dst", 7 }, { "m1_amt", 0.5f } } }, { "Velocity > Cutoff +2", { { "mod_vel_cut", 2.0f } } } } },
        { "Filter 2", { { "Filter 2 Ladder 1200 Hz, Res 0,5", { { "f2_type", 1 }, { "f2_cutoff", 1200.0f }, { "f2_res", 0.5f } } }, { "Filter 2 Sallen-Key 1200 Hz, Res 0,5", { { "f2_type", 2 }, { "f2_cutoff", 1200.0f }, { "f2_res", 0.5f } } },
                        { "Filter 2 Ladder 400 Hz, Res 0,8, Drive 0,5", { { "f2_type", 1 }, { "f2_cutoff", 400.0f }, { "f2_res", 0.8f }, { "f2_drive", 0.5f } } } } },
        { "Hall", { { "Hall Mix 0,3, 2 s", { { "reverb_mix", 0.3f }, { "reverb_time", 2.0f } } }, { "Hall Mix 0,5, 6 s", { { "reverb_mix", 0.5f }, { "reverb_time", 6.0f } } }, { "Hall Mix 0,8, 12 s", { { "reverb_mix", 0.8f }, { "reverb_time", 12.0f } } } } },
        { "Arpeggiator", { { "Arp Up 1/16, Gate 0,6", { { "arp_on", 1 }, { "arp_mode", 0 }, { "arp_rate", 2 }, { "arp_gate", 0.6f } } }, { "Arp Random 1/16, 2 Oktaven", { { "arp_on", 1 }, { "arp_mode", 3 }, { "arp_rate", 2 }, { "arp_oct", 1 } } },
                           { "Arp Up-Down 1/32, 4 Oktaven", { { "arp_on", 1 }, { "arp_mode", 2 }, { "arp_rate", 0 }, { "arp_oct", 3 } } } } } };
    std::printf("| Funktion | Referenz | Material | Variante | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |\n|---|---|---|---|---|---|---|---|---|---|---|---|\n");
    for (auto& g : groups)
        for (auto& r : refs)
        {
            auto run = [&] (const FeatSet* fs)
            {
                auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512);
                const int prog = programByName (*p, r.name); p->setCurrentProgram (prog); p->syncWavetable(); settle (*p); setParam (*p, "master", -6.0f);
                if (fs) for (auto& kv : fs->sets) setParam (*p, kv.first, kv.second);
                const double aS = p->apvts.getRawParameterValue ("amp_a")->load(), aSlow = aS > 0.25 ? aS : 0.0, hold = 4.0 + aSlow;
                return measureStereo (renderNotes (*p, r.notes, 110, hold, 6.0 + aSlow, 512), aSlow, hold);
            };
            auto row = [&] (const char* var, const PresetMeas& m) { std::printf ("| %s | %s | %s | %s | %.1f | %.1f | %.1f | %.1f | %.1f | %.2f | %.3f |\n", g.first, r.name, r.mat, var, m.peak, m.tp, m.rmsShort, m.lu, m.crest, m.monoLoss, m.corrLow); };
            row ("aus (Preset)", run (nullptr));
            for (auto& fs : g.second) row (fs.label, run (&fs));
            std::fflush (stdout);
        }
}

// ---- Messung-Paket4, Wuerfel: Pegel und Spitzen der Wuerfel-Ergebnisse je Klasse (Smart-Dice 30x, danach Mutate 15x), Master -6 dB, out_trim wie vom Wuerfel gesetzt ----
static void diceReport (const char* only)       // only: one class index, so that the classes can run side by side
{
    // 100 rolls per class (70 Smart + 30 Mutate), every roll twice with the same seed: "vorher" = the dice as before (keeps the trim of its archetype), "nachgepegelt" = with the re-level.
    // Both are measured through the real processBlock of the rolled processor (not through the probe), master -6 dB, same notes and window as the factory calibration.
    // WT_QUICK: only the re-levelled variant (the other one is the same sound with another trim), half the time.
    constexpr int kRolls = 100, kSmart = 70; const int firstV = std::getenv ("WT_QUICK") != nullptr ? 1 : 0;
    std::printf ("| Klasse | Material | Variante | n | Lautheit M-max LU min / Median / max | ausserhalb +-3 LU um %.1f (zu leise / zu laut) | davon Spitzenkorridor | Trim an der Grenze | True Peak max dBTP | TP > -0,3 dBTP | Spitze > -5 dBFS (Einzelnote) | Mono-Verlust max dB | Korr. < 150 Hz min (nur Anteil > -30 dB) | Probe ms Median / max |\n|---|---|---|---|---|---|---|---|---|---|---|---|---|---|\n", wts::loud::kRefLu);
    static const char* const cn[7] = { "Bass", "Lead", "Pad", "Spacey", "Arp", "Keys", "FX" };
    for (int cls = 0; cls < 7; ++cls)
    {
        if (only != nullptr && std::atoi (only) != cls) continue;
        const bool chordCls = cls == 2 || cls == 3 || cls == 5;
        auto p = std::make_unique<WTSynthProcessor>(), q = std::make_unique<WTSynthProcessor>();
        for (auto* w : { p.get(), q.get() }) { w->setPlayConfigDetails (0, 2, kSr, 512); w->prepareToPlay (kSr, 512); w->setCurrentProgram (3); w->syncWavetable(); settle (*w); w->setDiceTarget (cls + 1); }
        q->diceLevel = false;
        struct Row { std::vector<PresetMeas> ms; int capped = 0, clamped = 0; std::vector<double> ms_; };
        Row row[2][2];                                           // [variant 0 vorher, 1 nachgepegelt][material 0 note, 1 chord]
        for (int roll = 0; roll < kRolls; ++roll)
        {
            for (auto* w : { p.get(), q.get() }) w->diceSeed (5000 + (uint32_t) (cls * 1000 + roll));
            if (roll < kSmart) { p->diceSmart(); if (firstV == 0) q->diceSmart(); } else { p->diceMutate(); if (firstV == 0) q->diceMutate(); }
            const auto info = p->diceLevelInfo;
            for (int v = firstV; v < 2; ++v)
            {
                auto& w = v == 0 ? *q : *p;
                w.setPlayHead (nullptr); setParam (w, "master", -6.0f); setParam (w, "arp_on", 0.0f); w.syncWavetable(); settle (w);
                const double aS = w.apvts.getRawParameterValue ("amp_a")->load(), aSlow = aS > 0.25 ? aS : 0.0, hold = wts::loud::kHoldSec + aSlow;
                const int note = (roll < kSmart ? info.note : info.note);
                { w.setPlayHead (nullptr); w.reset(); settle (w); const auto o = renderNote (w, note, 110, hold, hold, 512); row[v][0].ms.push_back (measureStereo (o, aSlow, hold)); }
                if (chordCls) { w.setPlayHead (nullptr); w.reset(); settle (w); const auto o = renderNotes (w, { 48, 52, 55, 59 }, 110, hold, hold, 512); row[v][1].ms.push_back (measureStereo (o, aSlow, hold)); }
                if (v == 1) { row[1][0].capped += info.peakCapped; row[1][0].clamped += info.clamped; row[1][0].ms_.push_back (info.ms); }
            }
        }
        for (int mat = 0; mat < (chordCls ? 2 : 1); ++mat)
            for (int v = firstV; v < 2; ++v)
            {
                auto& R = row[v][mat]; auto& ms = R.ms; const size_t n = ms.size();
                auto col = [&] (auto fn) { std::vector<double> x; for (auto& m : ms) x.push_back (fn (m)); std::sort (x.begin(), x.end()); return x; };
                const auto lu = col ([] (const PresetMeas& m) { return m.lu; }), tp = col ([] (const PresetMeas& m) { return m.tp; }), pk = col ([] (const PresetMeas& m) { return m.peak; }), ml = col ([] (const PresetMeas& m) { return m.monoLoss; });
                int low = 0, high = 0, over = 0, pkOver = 0; for (double x : lu) { low += x < wts::loud::kRefLu - 3.0 ? 1 : 0; high += x > wts::loud::kRefLu + 3.0 ? 1 : 0; }
                for (double x : tp) over += x > -0.3 ? 1 : 0;
                if (mat == 0) for (double x : pk) pkOver += x > -5.0 ? 1 : 0;
                double crMin = 2.0; for (auto& m : ms) if (m.lowDb > -30.0) crMin = std::min (crMin, m.corrLow);
                auto med = R.ms_; std::sort (med.begin(), med.end());
                std::string capCol = "-", clampCol = "-", probe = "-";
                if (v == 1 && mat == 0) { capCol = std::to_string (R.capped); clampCol = std::to_string (R.clamped); char b[64]; std::snprintf (b, sizeof b, "%.0f / %.0f", med[med.size() / 2], med.back()); probe = b; }
                std::printf ("| %s | %s | %s | %zu | %.1f / %.1f / %.1f | %d (%d / %d) | %s | %s | %.1f | %d | %s | %.2f | %s | %s |\n", cn[cls], mat == 0 ? "Einzelnote" : "Akkord C3-E3-G3-B3", v == 0 ? "vorher (Trim des Archetyps)" : "nachgepegelt", n, lu.front(), lu[n / 2], lu.back(), low + high, low, high, capCol.c_str(), clampCol.c_str(), tp.back(), over, mat == 0 ? std::to_string (pkOver).c_str() : "-", ml.back(), crMin > 1.5 ? "-" : (std::to_string (crMin).substr (0, 6)).c_str(), probe.c_str());
            }
        std::fflush (stdout);
    }
}

// ---- "Lebendig" in echten Presets: dieselben sechs Noten (je 5 s, Zupfklaenge zwoelf zu 2 s) mit timbre_drift = v0 und = v1. Teilton 1-12 in 200-ms-Hann-Fenstern (Schritt 100 ms), nur Fenster, in denen der Teilton
// in beiden Fassungen hoechstens 50 dB unter dem staerksten Wert der Note liegt. "Unterschied" = Effektivwert von (Verlauf 1 - Verlauf 0) in dB, gemittelt ueber die Teiltoene;
// "ohne Mittel" = dasselbe ohne den festen Versatz. Lautheit: Momentanwerte (400 ms). Tonhoehe gegen Fassung 0: gemeinsame Verschiebung aller 12 Teiltoene
// ueber 0,5 s (Ausgleichsrechnung der Phasendrehungen, gewichtet mit der Leistung: was nur die Klangfarbe dreht, faellt heraus), 95-%-Wert. ----
struct Alive { double diff = 0, diffAc = 0, mov0 = 0, mov1 = 0, luStd0 = 0, luStd1 = 0, luDiff = 0, cents = 0; };
static Alive aliveOf (const Stereo& a, const Stereo& b, int note, int notes, double period, double hold)
{
    const double f0 = midiHz (note); const int N = 9600, hop = 4800; Alive r; int cnt = 0; std::vector<double> ct;
    auto part = [&] (const std::vector<float>& x, int at, double f) { std::complex<double> s = 0; for (int i = 0; i < N; ++i) s += (double) x[(size_t) (at + i)] * (0.5 - 0.5 * std::cos (2 * kPi * i / N)) * std::polar (1.0, -2 * kPi * f * (double) (at + i) / kSr); return s * (4.0 / N); };
    auto stdOf = [] (const std::vector<double>& v) { double m = 0, s = 0; for (double x : v) m += x; m /= (double) v.size(); for (double x : v) s += (x - m) * (x - m); return std::sqrt (s / (double) v.size()); };
    for (int n = 0; n < notes; ++n)
    {
        const int from = (int) ((n * period + (hold < 3 ? 0.02 : 0.15)) * kSr), nw = (int) ((hold - 0.4) * kSr) / hop;
        std::vector<std::vector<double>> A (12), B (12); double hiA = -300, hiB = -300; std::vector<std::vector<std::complex<double>>> pa (12), pb (12);
        for (int h = 0; h < 12; ++h) for (int w = 0; w < nw; ++w)
        {
            const auto x = part (a.l, from + w * hop, f0 * (h + 1)) , y = part (b.l, from + w * hop, f0 * (h + 1)); pa[(size_t) h].push_back (x); pb[(size_t) h].push_back (y);
            A[(size_t) h].push_back (db20 (std::abs (x))); B[(size_t) h].push_back (db20 (std::abs (y))); hiA = std::max (hiA, A[(size_t) h].back()); hiB = std::max (hiB, B[(size_t) h].back());
        }
        for (int h = 0; h < 12; ++h)
        {
            std::vector<double> d, x0, x1; for (int w = 0; w < nw; ++w) { const double x = A[(size_t) h][(size_t) w], y = B[(size_t) h][(size_t) w]; if (x > hiA - 50 && y > hiB - 50) { d.push_back (y - x); x0.push_back (x); x1.push_back (y); } }
            if ((int) d.size() < (hold < 3 ? 2 : 5)) continue;   // a pluck loses its upper partials within half a second: they count as well
            double s = 0; for (double v : d) s += v * v; r.diff += std::sqrt (s / (double) d.size()); r.diffAc += stdOf (d); r.mov0 += stdOf (x0); r.mov1 += stdOf (x1); ++cnt;
        }
        for (int w = 5; w < nw; ++w)
        {
            double num = 0, den = 0;
            for (size_t h = 0; h < 12; ++h)
            {
                double turn = 0, pw = 1e9; for (int k = w - 4; k <= w; ++k) { const auto x1 = pa[h][(size_t) k], x0 = pa[h][(size_t) k - 1], y1 = pb[h][(size_t) k], y0 = pb[h][(size_t) k - 1]; turn += std::arg (y1 * std::conj (y0) * std::conj (x1 * std::conj (x0))); pw = std::min (pw, std::min (std::norm (x1), std::norm (y1))); }
                num += pw * (double) (h + 1) * turn; den += pw * (double) ((h + 1) * (h + 1));
            }
            if (den > 1e-8) ct.push_back (std::abs (1200.0 * std::log2 (1.0 + num / den / (2 * kPi * 5 * hop / kSr) / f0)));
        }
        std::vector<double> l0, l1, ld; for (int w = 0; w + 4 <= nw; ++w) { const int p = from + w * hop; Stereo c, d; const int W = 2 * N; c.l.assign (a.l.begin() + p, a.l.begin() + p + W); c.r.assign (a.r.begin() + p, a.r.begin() + p + W); d.l.assign (b.l.begin() + p, b.l.begin() + p + W); d.r.assign (b.r.begin() + p, b.r.begin() + p + W);
            const double x = loudnessLU (c, 0, W), y = loudnessLU (d, 0, W); if (x < -60 || y < -60) continue; l0.push_back (x); l1.push_back (y); ld.push_back (y - x); }
        r.luStd0 += stdOf (l0) / notes; r.luStd1 += stdOf (l1) / notes; r.luDiff += stdOf (ld) / notes;
    }
    r.diff /= cnt; r.diffAc /= cnt; r.mov0 /= cnt; r.mov1 /= cnt; std::sort (ct.begin(), ct.end()); r.cents = ct.empty() ? -1.0 : ct[(size_t) (0.95 * (double) (ct.size() - 1))]; return r;
}
static Stereo renderAlive (const char* name, float drift, float rate, int note, int notes, double period, double hold)
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512); p->setCurrentProgram (programByName (*p, name));
    if (drift >= 0) setParam (*p, "timbre_drift", drift);
    if (p->apvts.getParameter ("timbre_rate") != nullptr) setParam (*p, "timbre_rate", rate);
    p->syncWavetable(); settle (*p); p->reset();
    FakeHead head; p->setPlayHead (&head); Stereo o; juce::AudioBuffer<float> b (2, 480); const int total = (int) (notes * period * kSr);
    for (int pos = 0; pos < total; pos += 480)
    {
        juce::MidiBuffer m; const int per = (int) (period * kSr), k = pos % per; if (k == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0); if (k == (int) (hold * kSr)) m.addEvent (juce::MidiMessage::noteOff (1, note), 0);
        b.clear(); p->processBlock (b, m); o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + 480); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + 480);
    }
    p->setPlayHead (nullptr); return o;
}
static void aliveReport (const std::string& names, float v0, float v1, float rate)
{
    std::printf ("Lebendig %.3f gegen %.3f, Tempo %.2f\n\n| Preset | Unterschied der Teiltonverlaeufe dB | ohne Mittel dB | Bewegung %.2f dB | Bewegung %.2f dB | Lautheit Std %.2f | Lautheit Std %.2f | Std des Unterschieds LU | Tonhoehe ct |\n|---|---|---|---|---|---|---|---|---|\n", v0, v1, rate, v0, v1, v0, v1);
    size_t pos = 0; Alive s; int n = 0;
    while (pos < names.size())
    {
        size_t q = names.find (',', pos); if (q == std::string::npos) q = names.size(); const std::string nm = names.substr (pos, q - pos); pos = q + 1;
        const int note = nm.rfind ("BAS", 0) == 0 ? 36 : 60; const bool plk = nm.rfind ("PLK", 0) == 0; const double hold = plk ? 2.0 : 5.0, period = plk ? 3.0 : nm.rfind ("PAD", 0) == 0 ? 8.0 : 6.0; const int nn = plk ? 12 : 6;
        const auto r = aliveOf (renderAlive (nm.c_str(), v0, 0.5f, note, nn, period, hold), renderAlive (nm.c_str(), v1, rate, note, nn, period, hold), note, nn, period, hold);
        std::printf ("| %s | %.2f | %.2f | %.2f | %.2f | %.2f | %.2f | %.2f | %.1f |\n", nm.c_str(), r.diff, r.diffAc, r.mov0, r.mov1, r.luStd0, r.luStd1, r.luDiff, r.cents); std::fflush (stdout); ++n;
        s.diff += r.diff; s.diffAc += r.diffAc; s.mov0 += r.mov0; s.mov1 += r.mov1; s.luStd0 += r.luStd0; s.luStd1 += r.luStd1; s.luDiff += r.luDiff; s.cents += r.cents;
    }
    std::printf ("| Mittel | %.2f | %.2f | %.2f | %.2f | %.2f | %.2f | %.2f | %.1f |\n", s.diff / n, s.diffAc / n, s.mov0 / n, s.mov1 / n, s.luStd0 / n, s.luStd1 / n, s.luDiff / n, s.cents / n);
}

// ---- "image": Raumbild ohne Effekte. Seite/Mitte, Mono-Verlust (Mono-Summe gegen mittleren Kanal), Korrelation unter 150 Hz; eine gehaltene Note, 1 bis 5 s nach dem Anschlag.
struct ImageNums { double sm = -200, mono = 0, low = 1, bal = 0; };
static ImageNums imageOf (const Stereo& o, int from, int to)      // correlation below 150 Hz from the spectrum (Hann), counted only where that band holds at least -40 dB of the sound
{
    double m2 = 0, s2 = 0, l2 = 0, r2 = 0;
    for (int i = from; i < to; ++i) { const double L = o.l[(size_t) i], R = o.r[(size_t) i], m = 0.5 * (L + R), s = 0.5 * (L - R); m2 += m * m; s2 += s * s; l2 += L * L; r2 += R * R; }
    int order = 15; while (order < 17 && (2 << order) <= to - from) ++order;
    const int n = 1 << order; juce::dsp::FFT fft (order); std::vector<float> a ((size_t) n * 2, 0.0f), b ((size_t) n * 2, 0.0f);
    for (int i = 0; i < std::min (n, to - from); ++i) { const float w = 0.5f - 0.5f * (float) std::cos (2.0 * kPi * i / n); a[(size_t) i] = w * o.l[(size_t) (from + i)]; b[(size_t) i] = w * o.r[(size_t) (from + i)]; }
    fft.performRealOnlyForwardTransform (a.data()); fft.performRealOnlyForwardTransform (b.data());
    double ll = 0, rr = 0, lr = 0, all = 0; const int top = (int) (150.0 * n / kSr);
    for (int k = 1; k < n / 2; ++k) { const double x = a[(size_t) (2 * k)], y = a[(size_t) (2 * k + 1)], u = b[(size_t) (2 * k)], v = b[(size_t) (2 * k + 1)]; all += x * x + y * y + u * u + v * v; if (k < top) { ll += x * x + y * y; rr += u * u + v * v; lr += x * u + y * v; } }
    auto p = [] (double x) { return 10.0 * std::log10 (x + 1e-30); };
    return { p (s2 / (m2 + 1e-30)), p (m2 / (0.5 * (l2 + r2) + 1e-30)), ll + rr > 1.0e-4 * all ? lr / std::sqrt (ll * rr + 1e-30) : 1.0, p ((l2 + 1e-30) / (r2 + 1e-30)) };
}
static std::unique_ptr<WTSynthProcessor> dryProgram (int prog, const juce::StringPairArray& set)
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512); p->setCurrentProgram (prog);
    setParam (*p, "arp_on", 0.0f); setParam (*p, "echo_mix", 0.0f); setParam (*p, "chorus_mode", 0.0f); setParam (*p, "disp_amt", 0.0f); setParam (*p, "reverb_mix", 0.0f);
    for (const auto& k : set.getAllKeys()) setParam (*p, k.toRawUTF8(), set[k].getFloatValue());
    p->syncWavetable(); settle (*p); return p;
}
static void imageReport (const juce::String& names, const juce::String& sets)      // names or "from-to"; sets: "id=value;id=value"
{
    juce::StringPairArray set; for (const auto& kv : juce::StringArray::fromTokens (sets, ";", "")) if (kv.contains ("=")) set.set (kv.upToFirstOccurrenceOf ("=", false, false), kv.fromFirstOccurrenceOf ("=", false, false));
    std::vector<int> progs; auto probe = std::make_unique<WTSynthProcessor>();
    if (names.containsOnly ("0123456789-")) for (int i = names.upToFirstOccurrenceOf ("-", false, false).getIntValue(); i <= names.fromFirstOccurrenceOf ("-", false, false).getIntValue(); ++i) progs.push_back (i);
    else for (const auto& n : juce::StringArray::fromTokens (names, ",", "")) progs.push_back (programByName (*probe, n.trim().toRawUTF8()));
    std::printf ("| Programm | Note | Seite/Mitte dB | Mono-Verlust dB | Korrelation < 150 Hz | links/rechts dB |\n|---|---|---|---|---|---|\n");
    for (int prog : progs) for (int n : { 36, 48, 60, 72 })
    {
        auto p = dryProgram (prog, set); const auto o = renderNote (*p, n, 100, 5.0, 5.0, 512); const auto m = imageOf (o, 48000, 240000);
        std::printf ("| %s | %d | %.1f | %.2f | %.3f | %+.1f |\n", p->getProgramName (prog).toRawUTF8(), n, m.sm, m.mono, m.low, m.bal); std::fflush (stdout);
    }
}


// ---- "check": the rules of wave 2 (docs/Messung-Motor-3.md, section 5) for the programs from..to-1, one line each, ';' separated:
// name; side/mid at C3, C4, C5 without effects; worst mono loss; lowest correlation < 150 Hz; loudness of a held note (C4, all effects, mean over 2 s after the attack, pads and spacey 4 s);
// five notes at velocity 127 (WT_ARP=1: with the arpeggiator running): peak without the limiter, share of the 10 ms windows above the knee of the limiter (-2.5 dBFS); velocity 30 -> 120: level and brightness (centre of the partials, octaves);
// mod wheel and Motion 0 -> 1: rms change of partials 1..16 ----
static double partialShift (const Stereo& a, const Stereo& b, int note, int from, double* cent)
{
    const auto x = ampSpec (a.l, from), y = ampSpec (b.l, from), xr = ampSpec (a.r, from), yr = ampSpec (b.r, from); const double f0 = midiHz (note);
    double A[24], B[24], hi = 1e-12; for (int h = 0; h < 24; ++h) { const double f = f0 * (h + 1); A[h] = std::hypot (bandMax (x, f * 0.985, f * 1.015), bandMax (xr, f * 0.985, f * 1.015)); B[h] = std::hypot (bandMax (y, f * 0.985, f * 1.015), bandMax (yr, f * 0.985, f * 1.015)); if (h < 16) hi = std::max (hi, std::max (A[h], B[h])); }
    if (cent != nullptr) { double na = 0, nb = 0, ea = 1e-30, eb = 1e-30; for (int h = 0; h < 24; ++h) { na += A[h] * std::log2 (h + 1.0); nb += B[h] * std::log2 (h + 1.0); ea += A[h]; eb += B[h]; } *cent = nb / eb - na / ea; }
    double e = 0; for (int h = 0; h < 16; ++h) { const double d = db20 ((B[h] + hi * 3e-3) / (A[h] + hi * 3e-3)); e += d * d; } return std::sqrt (e / 16);
}
static void checkReport (int from, int to)
{
    for (int prog = from; prog < std::min (to, std::make_unique<WTSynthProcessor>()->getNumPrograms()); ++prog)
    {
        const juce::StringPairArray none; std::string nm; double at = 0; auto make = [&] (bool dry, bool lim) { auto p = dry ? dryProgram (prog, none) : std::make_unique<WTSynthProcessor>(); if (! dry) { p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512); p->setCurrentProgram (prog); if (lim || std::getenv ("WT_ARP") == nullptr) setParam (*p, "arp_on", 0.0f); p->syncWavetable(); } if (! lim) setParam (*p, "limiter", 0.0f); settle (*p); return p; };
        { auto p = make (false, true); nm = p->getProgramName (prog).toStdString(); at = p->apvts.getRawParameterValue ("amp_a")->load(); }
        const int a0 = (int) ((at + 0.1) * kSr); std::printf ("%s", nm.c_str()); double mono = 0, low = 1;
        for (int n : { 48, 60, 72 }) { auto p = make (true, true); const auto o = renderNote (*p, n, 100, at + 4.1, at + 4.1, 512); const auto m = imageOf (o, a0, a0 + 4 * (int) kSr - 512); std::printf (";%.1f", m.sm); mono = std::max (mono, std::abs (m.mono)); low = std::min (low, m.low); }
        double held; { const double len = nm.rfind ("PAD", 0) == 0 || nm.rfind ("SPC", 0) == 0 ? 4.0 : 2.0; auto p = make (false, true); const auto o = renderNote (*p, 60, 100, at + len + 0.2, at + len + 0.2, 512); KWeight k; double e = 0; const int e0 = (int) (at * kSr), e1 = e0 + (int) (len * kSr); for (int i = 0; i < e1; ++i) { const double x = k.step (1, 0, k.step (0, 0, o.l[(size_t) i])), y = k.step (1, 1, k.step (0, 1, o.r[(size_t) i])); if (i >= e0) e += x * x + y * y; } held = -0.691 + db10 (e / (e1 - e0)); }
        double pk = 0, over = 0; { auto p = make (false, false); const auto o = renderNotes (*p, { 48, 55, 60, 64, 67 }, 127, at + 4.0, at + 4.5, 512); int nw = 0; for (size_t i = 0; i + 480 <= o.l.size(); i += 480) { float w = 0; for (size_t q = i; q < i + 480; ++q) w = std::max (w, std::max (std::abs (o.l[q]), std::abs (o.r[q]))); pk = std::max (pk, (double) w); over += w > 0.75f; ++nw; } over *= 100.0 / nw; }
        auto dry = [&] (int vel, float motion, float wheel) { auto p = make (true, true); setParam (*p, "macro_motion", motion); setParam (*p, "timbre_drift", 0.0f); setParam (*p, "phase_mode", 1.0f); setParam (*p, "uni_rand_phase", 0.0f); juce::AudioBuffer<float> b (2, 512); for (int i = 0; i < 40; ++i) { b.clear(); juce::MidiBuffer mm; if (i == 0) mm.addEvent (juce::MidiMessage::controllerEvent (1, 1, (int) (wheel * 127.0f)), 0); p->processBlock (b, mm); } return renderNote (*p, 60, vel, at + 1.0, at + 1.0, 512); };
        const int f0 = (int) ((std::min (at, 0.3) + 0.02) * kSr), f1 = (int) ((at + 0.1) * kSr); const auto soft = dry (30, 0, 0), hard = dry (120, 0, 0), base = dry (100, 0, 0), mo = dry (100, 1, 0), wh = dry (100, 0, 1);
        double c = 0; partialShift (soft, hard, 60, f0, &c); const double lv = db20 (rmsOf (hard.l, f0, f0 + 24000) / rmsOf (soft.l, f0, f0 + 24000));
        std::printf (";%.2f;%.2f;%.1f;%.1f;%.0f;%.1f;%.2f;%.1f;%.1f\n", mono, low, held, db20 (pk), over, lv, c, partialShift (base, wh, 60, f1, nullptr), partialShift (base, mo, 60, f1, nullptr)); std::fflush (stdout);
    }
}

// ---- "sound": wie bewegt und wie voll klingt jedes Programm ohne Hall und Echo (Auswahl fuer die Erneuerung der Bibliothek), und wie aehnlich sind sich zwei Programme.
// Eine gehaltene Note (Bass C2, sonst C4; Pads C3), 4 s nach dem Einschwingen, auf -22,5 LU gerechnet.
//   Bewegung   = Streuung der Teiltonpegel 1-12 (200-ms-Fenster) um eine Parabel (ein Ausklingen zaehlt nicht), gemittelt ueber die Teiltoene bis 40 dB unter dem staerksten
//   Fuelle     = Zahl der Terzbaender (40 Hz bis 16 kHz), die hoechstens 30 dB unter dem staerksten Terzband liegen
//   Praesenz   = Pegel 1 bis 4 kHz (dBFS bei -22,5 LU)
// Dahinter der Merkmalsvektor (Note C3, mit Hall und Echo): 26 Terzbaender in vier Zeitabschnitten, in dB unter dem Hoechstwert (Boden -50). Tools/similarity.py rechnet den mittleren Abstand in dB. ----
static std::vector<double> thirdBands (const std::vector<float>& l, const std::vector<float>& r, int from, int len)
{
    int order = 0; while ((1 << order) < len) ++order;
    const int N = 1 << order; std::vector<double> e (27, 0.0); juce::dsp::FFT fft (order);
    for (const auto* x : { &l, &r })
    {
        std::vector<float> d ((size_t) N * 2, 0.0f);
        for (int i = 0; i < len; ++i) d[(size_t) i] = (*x)[(size_t) (from + i)] * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) len));
        fft.performFrequencyOnlyForwardTransform (d.data());
        for (int k = 1; k < N / 2; ++k) { const double f = k * kSr / N; const int b = (int) std::floor (3.0 * std::log2 (f / 40.0) + 0.5); if (b >= 0 && b < 27) e[(size_t) b] += (double) d[(size_t) k] * d[(size_t) k] * 8.0 / 3.0 / ((double) len * len) * 2.0; }
    }
    return e;
}
static void soundReport (int from, int to)
{
    const int nProg = std::min (to, std::make_unique<WTSynthProcessor>()->getNumPrograms());
    for (int prog = from; prog < nProg; ++prog)
    {
        const std::string nm = std::make_unique<WTSynthProcessor>()->getProgramName (prog).toStdString();
        const int cat = prog < 3 ? 2 : wts::kFactoryPresets[prog - 3].category, cls = prog < 3 ? 0 : wts::dice::classOfName (nm.c_str());
        const int note = cls == wts::dice::kClsBass ? 36 : cls == wts::dice::kClsPad || cls == wts::dice::kClsSpacey ? 48 : 60;
        auto render = [&] (int n, bool dry, double& aS)
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 512); p->prepareToPlay (kSr, 512); p->setCurrentProgram (prog); setParam (*p, "arp_on", 0.0f); setParam (*p, "gen_on", 0.0f); setParam (*p, "limiter", 0.0f);
            if (dry) { setParam (*p, "reverb_mix", 0.0f); setParam (*p, "echo_mix", 0.0f); }
            p->syncWavetable(); settle (*p); const double a = p->apvts.getRawParameterValue ("amp_a")->load(); aS = a > 0.05 ? a : 0.0;
            return renderNote (*p, n, 100, 4.2 + aS, 4.2 + aS, 512);
        };
        double aS = 0; const auto o = render (note, true, aS); const double f0 = midiHz (note);
        const auto ms = measureStereo (o, aS, 4.2 + aS); const double toRef = wts::loud::kRefLu - ms.lu;
        // movement: partials 1..12 in 200 ms windows every 100 ms, residual around a parabola
        const int N = 9600, hop = 4800, nw = 38, at0 = (int) ((aS + 0.12) * kSr); std::vector<std::vector<double>> A (12, std::vector<double> ((size_t) nw)); double top = -300;
        for (int h = 0; h < 12; ++h) for (int w = 0; w < nw; ++w)
        {
            double pw = 0; for (const auto* x : { &o.l, &o.r }) { std::complex<double> s = 0; const std::complex<double> st = std::polar (1.0, -2 * kPi * f0 * (h + 1) / kSr); std::complex<double> ph = 1.0;
                for (int i = 0; i < N; ++i) { s += (double) (*x)[(size_t) (at0 + w * hop + i)] * (0.5 - 0.5 * std::cos (2 * kPi * i / N)) * ph; ph *= st; } pw += std::norm (s * (4.0 / N)); }
            A[(size_t) h][(size_t) w] = db10 (pw); top = std::max (top, db10 (pw));
        }
        double mov = 0; int nm2 = 0;
        for (auto& a : A)
        {
            int n = 0; while (n < nw && a[(size_t) n] > top - 40.0) ++n;
            if (n < 6) continue;
            double S[5] = {}, T[3] = {}; for (int i = 0; i < n; ++i) { const double x = (double) i / n - 0.5; double q = 1; for (int k = 0; k < 5; ++k) { S[k] += q; if (k < 3) T[k] += q * a[(size_t) i]; q *= x; } }
            double M[3][4] = { { S[0], S[1], S[2], T[0] }, { S[1], S[2], S[3], T[1] }, { S[2], S[3], S[4], T[2] } };
            for (int c = 0; c < 3; ++c) for (int r = 0; r < 3; ++r) if (r != c) { const double f = M[r][c] / M[c][c]; for (int k = c; k < 4; ++k) M[r][k] -= f * M[c][k]; }
            double e = 0; for (int i = 0; i < n; ++i) { const double x = (double) i / n - 0.5, d = a[(size_t) i] - M[0][3] / M[0][0] - M[1][3] / M[1][1] * x - M[2][3] / M[2][2] * x * x; e += d * d; }
            mov += std::sqrt (e / n); ++nm2;
        }
        const auto tb = thirdBands (o.l, o.r, (int) ((aS + 0.02) * kSr), 65536); const double hi = *std::max_element (tb.begin(), tb.end()); int full = 0; for (double e : tb) full += e > hi * 1.0e-3;
        double pres = 0; for (int b = 14; b < 20; ++b) pres += tb[(size_t) b];           // Terzen um 1016 .. 3225 Hz (905 .. 3620 Hz)
        std::printf ("%d;%s;%d;%d;%.2f;%d;%.1f;%.1f", prog, nm.c_str(), cat, cls, nm2 > 0 ? mov / nm2 : 0.0, full, db10 (pres) + toRef, ms.lu);
        double a2 = 0; const auto q = render (48, false, a2); const double segs[4][2] = { { 0.0, 0.17 }, { 0.17, 0.68 }, { 0.8, 1.36 }, { 2.4, 1.36 } }; std::vector<double> v; double vh = -300;
        for (auto& sg : segs) { const auto t = thirdBands (q.l, q.r, (int) (sg[0] * kSr), (int) (sg[1] * kSr)); for (int b = 0; b < 26; ++b) { v.push_back (db10 (t[(size_t) b])); vh = std::max (vh, v.back()); } }
        for (double x : v) std::printf (";%.1f", std::max (-50.0, x - vh)); std::printf ("\n"); std::fflush (stdout);
    }
}

// Library file of the second engine: size, time to open and to load, memory per sound, extrapolated to 150 sounds
static void libraryReport()
{
    juce::SharedResourcePointer<wts::SoundLibrary> lib; auto ms = [] { return juce::Time::getMillisecondCounterHiRes(); };
    double best = 1e9; size_t n = 0; for (int i = 0; i < 5; ++i) { lib->rescan(); const double t = ms(); n = lib->entries().size(); best = std::min (best, ms() - t); } if (n == 0) { std::puts ("no library file next to this program"); return; }
    const double file = (double) lib->file().getSize() / 1048576.0; double sum = 0, worst = 0, mem = 0, most = 0; std::vector<wts::SoundPtr> held; std::puts ("| Klang | Tonhoehen | im File (KB) | im Speicher (KB) | Laden (ms) |\n|---|---|---|---|---|");
    for (const auto& e : lib->entries()) { const double t = ms(); auto s = lib->load (e.id); const double d = ms() - t; if (s == nullptr) continue; held.push_back (s); const double kb = (double) s->bytes() / 1024.0; sum += d; worst = std::max (worst, d); mem += kb; most = std::max (most, kb); std::printf ("| %s | %d | %.0f | %.0f | %.1f |\n", e.name.toRawUTF8(), e.zones, (double) e.size / 1024.0, kb, d); }
    std::printf ("\n%d sounds: file %.1f MB, table of contents %.2f ms, one sound %.1f ms (slowest %.1f), %.0f KB in memory (largest %.0f), all together %.1f MB and %.0f ms\n", (int) n, file, best, sum / (double) n, worst, mem / (double) n, most, mem / 1024.0, sum);
    const double k = 150.0 / (double) n; std::printf ("150 sounds (scaled): file %.0f MB, table of contents %.2f ms, everything loaded at once %.0f MB\n", file * k, best * k, mem / 1024.0 * k);
    { const double t = ms(); auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); std::printf ("plugin start with the library present: %.0f ms\n", ms() - t); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 2 && std::string (argv[2]) == "sync") { syncReport (1.5); return 0; }
    if (argc > 2 && std::string (argv[2]) == "side") { sideReport (0.6); return 0; }
    if (argc > 2 && std::string (argv[2]) == "ext")
    {
        std::vector<int> progs; if (argc > 3) { std::string a = argv[3]; size_t pos = 0; while (pos < a.size()) { size_t q = a.find (',', pos); if (q == std::string::npos) q = a.size(); progs.push_back (std::atoi (a.substr (pos, q - pos).c_str())); pos = q + 1; } } else progs = { 0, 1, 2 };
        extReport (progs); return 0;
    }
    if (argc > 2 && std::string (argv[2]) == "presets") { presetsReport (argc > 3 ? (float) std::atof (argv[3]) : -6.0f, argc > 4 ? argv[4] : nullptr, argc > 5 ? std::atoi (argv[5]) : 0, argc > 6 ? std::atoi (argv[6]) : 1 << 20); return 0; }      // from and to: a part of the list
    if (argc > 5 && std::string (argv[2]) == "alive") { aliveReport (argv[3], (float) std::atof (argv[4]), (float) std::atof (argv[5]), argc > 6 ? (float) std::atof (argv[6]) : 0.5f); return 0; }
    if (argc > 3 && std::string (argv[2]) == "image") { imageReport (argv[3], argc > 4 ? argv[4] : ""); return 0; }
    if (argc > 2 && std::string (argv[2]) == "check") { checkReport (argc > 3 ? std::atoi (argv[3]) : 0, argc > 4 ? std::atoi (argv[4]) : 100000); return 0; }
    if (argc > 2 && std::string (argv[2]) == "sound") { soundReport (argc > 3 ? std::atoi (argv[3]) : 0, argc > 4 ? std::atoi (argv[4]) : 100000); return 0; }
    if (argc > 2 && std::string (argv[2]) == "hash") { hashReport (argc > 3 ? std::atoi (argv[3]) : 0, argc > 4 ? std::atoi (argv[4]) : 100000, argc > 5); return 0; }
    if (argc > 2 && std::string (argv[2]) == "stealhash") { stealHashReport (argc > 3 ? std::atoi (argv[3]) : 0, argc > 4 ? std::atoi (argv[4]) : 100000); return 0; }
    if (argc > 2 && std::string (argv[2]) == "fxhash") { fxHashReport (argc > 3 ? std::atoi (argv[3]) : 0, argc > 4 ? std::atoi (argv[4]) : 100000); return 0; }
    if (argc > 4 && std::string (argv[2]) == "tail") { tailReport (std::atoi (argv[3]), std::atoi (argv[4])); return 0; }
    if (argc > 6 && std::string (argv[2]) == "hashat") { hashReport (std::atoi (argv[3]), std::atoi (argv[4]), false, std::atoi (argv[5]), std::atof (argv[6])); return 0; }      // hashat <from> <to> <block> <rate>
    if (argc > 2 && std::string (argv[2]) == "tempo") { tempoReport (argc > 3 ? std::atoi (argv[3]) : 15, argc > 4 ? argv[4] : ""); return 0; }
    if (argc > 3 && std::string (argv[2]) == "raw") return rawReport (juce::File (argv[1]), argv[3]);
    if (argc > 6 && std::string (argv[2]) == "notes") return notesReport (std::atoi (argv[3]), argv[4], argv[5], std::atof (argv[6]), argc > 7 ? argv[7] : "");
    if (argc > 2 && std::string (argv[2]) == "hybrid") { hybridCostReport (argc > 3 ? std::atoi (argv[3]) : 5, argc > 4 ? argv[4] : ""); return 0; }
    if (argc > 2 && std::string (argv[2]) == "ui") { uiReport (argc > 3 ? std::atoi (argv[3]) : 0, argc > 4 ? std::atoi (argv[4]) : 0, argc > 5 ? std::atof (argv[5]) : 2.0); return 0; }
    if (argc > 4 && std::string (argv[2]) == "hall2mix") { hall2MixReport (std::atoi (argv[3]), std::atoi (argv[4]), argc > 5 ? argv[5] : nullptr); return 0; }
    if (argc > 2 && std::string (argv[2]) == "wet") { wetReport(); return 0; }
    if (argc > 2 && std::string (argv[2]) == "noise") { noiseReport(); return 0; }
    if (argc > 2 && std::string (argv[2]) == "acd") { acdReport(); return 0; }
    if (argc > 2 && std::string (argv[2]) == "mono") { monoReport(); return 0; }
    if (argc > 4 && std::string (argv[2]) == "monoloss") { monoLossReport (std::atoi (argv[3]), std::atoi (argv[4])); return 0; }
    if (argc > 2 && std::string (argv[2]) == "arppeak") { arpPeakReport(); return 0; }
    if (argc > 2 && std::string (argv[2]) == "arplevel") { arpLevelReport(); return 0; }
    if (argc > 3 && std::string (argv[2]) == "arpvar") { arpVariants (argv[3]); return 0; }
    if (argc > 4 && std::string (argv[2]) == "arpset") { arpSets (argv[3], argc, argv, 4); return 0; }
    if (argc > 2 && std::string (argv[2]) == "holdpeak") { holdPeakReport(); return 0; }
    if (argc > 2 && std::string (argv[2]) == "drivemacro") { driveMacroReport (-6.0f); return 0; }
    if (argc > 2 && std::string (argv[2]) == "feat") { featReport(); return 0; }
    if (argc > 2 && std::string (argv[2]) == "dice") { diceReport (argc > 3 ? argv[3] : nullptr); return 0; }
    if (argc > 2 && std::string (argv[2]) == "os") { osReport(); return 0; }
    if (argc > 5 && std::string (argv[2]) == "leveldiag") { levelDiag (std::atoi (argv[3]), std::atoi (argv[4]), std::atoi (argv[5])); return 0; }
    if (argc > 2 && std::string (argv[2]) == "warpscan") { warpScanReport(); return 0; }
    if (argc > 2 && std::string (argv[2]) == "oscpu") { osCpuReport(); return 0; }
    if (argc > 2 && std::string (argv[2]) == "808") { report808(); return 0; }
    if (argc > 2 && std::string (argv[2]) == "fat") { reportFat(); return 0; }
    if (argc > 2 && std::string (argv[2]) == "lib") { libraryReport(); return 0; }
    if (argc > 2 && std::string (argv[2]) == "cpu") { cpuReport(); return 0; }
    if (argc > 4 && std::string (argv[2]) == "leftright") { sideReport (std::atoi (argv[3]), std::atoi (argv[4]), argc > 5 ? argv[5] : ""); return 0; }
    if (argc > 2 && std::string (argv[2]) == "fxload") { fxLoadReport(); return 0; }
    if (argc > 2 && std::string (argv[2]) == "tables") { tablesReport(); return 0; }
    if (argc > 2 && std::string (argv[2]) == "probe") { probeShaperInput (2, "Sub 808", { 28, 33, 24, 36 }); return 0; }
    if (argc < 2) { std::puts ("usage: WTSynthMeasure <wavdir> [markdown] [fast]"); return 2; }
    const juce::File wavDir (argv[1]); wavDir.createDirectory();
    const juce::String mdPath = argc > 2 ? argv[2] : "";
    const bool fast = argc > 3 && std::string (argv[3]) == "fast";

    struct Case { const char* name; int program; int note; bool u1; };
    const Case cases[] = {
        { "Fat Saw Bass", 0, 24, false }, { "Fat Saw Bass", 0, 36, false }, { "Fat Saw Bass", 0, 48, false },
        { "Sub 808", 2, 28, false }, { "Sub 808", 2, 33, false }, { "Sub 808", 2, 24, false }, { "Sub 808", 2, 36, false },
    };
    std::vector<Result> rs;
    for (const auto& c : cases) { rs.push_back (measure (c.name, c.program, c.note, 110, wavDir, c.u1)); std::fprintf (stderr, "measured %s %s\n", c.name, rs.back().noteName.c_str()); }
    rs.push_back (measure ("Fat Saw Bass Unison 1", 0, 36, 110, wavDir, true));

    std::string md;
    md += "| Preset | Note | f0 Hz | f0-Drift 0,3→1,0 s (ct) | f0-Pegel B−A (dB) | H2 (dB) | H3 (dB) | Spitze dBFS | True Peak dBTP | RMS dBFS (0,5–1,5 s) | Crest Sustain dB | LDR dB |\n|---|---|---|---|---|---|---|---|---|---|---|---|\n";
    for (const auto& r : rs)
        md += "| " + r.name + " | " + r.noteName + " | " + f1 (r.f0) + " | " + f1 (r.driftCt) + " | " + f1 (r.f0LevelDiffDb) + " | " + f1 (r.h2) + " | " + f1 (r.h3) + " | " + f1 (r.peakDbfs) + " | " + f1 (r.truePeakDbtp) + " | " + f1 (r.rmsDbfs) + " | " + f1 (r.crestDb) + " | " + f1 (r.ldrDb) + " |\n";
    md += "\n| Preset | Note | Korrelation < 150 Hz | Korrelation breitbandig | Mono-Verlust gesamt dB | Mono-Verlust < 150 Hz dB | DC dBFS | Schwerpunkt 0,05/0,4/1,0/1,8 s (Hz) | Schwerpunkt max/min | Anteil < 150 Hz | Anteil > 2·f0 (0–85 ms) | Anteil > 2·f0 (Fenster A) | Block 64/512/1024 bitgleich |\n|---|---|---|---|---|---|---|---|---|---|---|---|---|\n";
    for (const auto& r : rs)
        md += "| " + r.name + " | " + r.noteName + " | " + f2 (r.corrLow) + " | " + f2 (r.corrFull) + " | " + f2 (r.monoLossDb) + " | " + f2 (r.monoLossLowDb) + " | " + f1 (r.dcDbfs) + " | " + f0s (r.centroid[0]) + " / " + f0s (r.centroid[1]) + " / " + f0s (r.centroid[2]) + " / " + f0s (r.centroid[3]) + " | " + f1 (r.centroidSpan) + " | " + f2 (r.sub150Share) + " | " + f2 (r.earlyAbove) + " | " + f2 (r.lateAbove) + " | " + (r.blockOk ? "ja" : "NEIN") + " |\n";
    md += "\n| Preset | Note | f0 Hz | Frequenz bei 10 / 20 / 40 / 80 / 150 / 300 / 600 ms (Hz, Nulldurchgänge) | ab ms dauerhaft ±3 % um f0 |\n|---|---|---|---|---|\n";
    for (const auto& r : rs)
    {
        if (r.name.find ("Sub 808") == std::string::npos) continue;
        md += "| " + r.name + " | " + r.noteName + " | " + f1 (r.f0) + " | ";
        for (int k = 0; k < 7; ++k) md += f0s (r.pitchT[k]) + (k < 6 ? " / " : "");
        md += " | " + f0s (r.settleMs) + " |\n";
    }
    md += "\n| Preset | Note | Energie <45 Hz | 45–90 | 90–150 | 150–500 | 500–2k | >2k (dB rel. Gesamt, Mono, Fenster A) | Seite/Mitte 150–500 | 500–2k | >2k Hz (dB) | Pegel-Verlauf rel. Spitze bei 0,1 / 0,25 / 0,5 / 1,0 / 1,5 / 2,0 s (dB) |\n|---|---|---|---|---|---|---|---|---|---|---|---|\n";
    for (const auto& r : rs)
    {
        md += "| " + r.name + " | " + r.noteName + " | "; for (int b = 0; b < 6; ++b) md += f1 (r.band[b]) + " | ";
        for (int b = 0; b < 3; ++b) md += f1 (r.sm[b]) + " | ";
        for (int k = 0; k < 6; ++k) md += f1 (r.env[k]) + (k < 5 ? " / " : " |\n");
    }
    // Aliasing
    const struct { const char* n; int prog; bool u1; } al[] = { { "Fat Saw Bass (Unison 7)", 0, false }, { "Fat Saw Bass (Unison 1)", 0, true }, { "Sub 808", 2, false } };
    md += "\n| Preset | stationär gerendert (Filter-Env, Pitch-Env aus, Amp-Sustain 1): schlechtester Nicht-Harmonischer > 1 kHz, C1–C5 (dBFS) | bei Note | bei Hz |\n|---|---|---|---|\n";
    for (const auto& a : al)
    {
        const auto x = aliasSweep (a.prog, a.u1, fast); std::fprintf (stderr, "alias %s\n", a.n);
        md += std::string ("| ") + a.n + " | " + f1 (x.worstDb) + " | " + std::to_string (x.worstNote) + " | " + f0s (x.worstHz) + " |\n";
    }
    // Pegel-Konstanz Unisono 1..7 (Fat Saw, C2, gleiche Einstellungen, nur Stimmenzahl): RMS 0,5-1,5 s, Stereo-Leistung
    {
        md += "\n| Unisono-Stimmen (Fat Saw, C2) | 1 | 2 | 3 | 4 | 5 | 6 | 7 | max−min dB |\n|---|---|---|---|---|---|---|---|---|\n| RMS dBFS | ";
        double lo = 1e9, hi = -1e9;
        for (int u = 0; u < 7; ++u)
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, kSr, 1024); p->prepareToPlay (kSr, 1024);
            p->setCurrentProgram (0); setParam (*p, "unison", (float) u); setParam (*p, "echo_mix", 0.0f);
            const auto o = renderNote (*p, 36, 110, 2.0, 2.0, 512);
            const double rl = rmsOf (o.l, (int) (0.5 * kSr), (int) (1.5 * kSr)), rr = rmsOf (o.r, (int) (0.5 * kSr), (int) (1.5 * kSr)), v = db20 (std::sqrt (0.5 * (rl * rl + rr * rr)));
            lo = std::min (lo, v); hi = std::max (hi, v); md += f1 (v) + " | ";
        }
        md += f1 (hi - lo) + " |\n";
    }
    std::puts (md.c_str());
    if (mdPath.isNotEmpty()) juce::File (mdPath).replaceWithText (juce::String (md));
    return 0;
}
