// Messbank (Sound-Plan Paket 0): rendert Presets offline durch den echten Prozessor (48 kHz) und misst die Kennzahlen
// aus dem Neon-Bericht. Kein Test (keine Pass/Fail-Schwellen), sondern ein Werkzeug:
//   WTSynthMeasure <ausgabeordner> [markdown-datei] [schnell]
// Schreibt WAVs (stereo, 24 Bit) und eine Markdown-Tabelle. Alle Zahlen sind Messwerte, kein Hoerurteil.
// Die dB-Korridore der Tabellenkoepfe sind Richtwerte aus dem Bericht (abgeleitete QA-Werte, keine Normen).
#include "PluginProcessor.h"
#include "Presets.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>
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

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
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
