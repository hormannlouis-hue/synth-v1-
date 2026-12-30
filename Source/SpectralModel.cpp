#include "SpectralModel.h"
#include "SpectralVoice.h"
#include "Fft.h"
#include <algorithm>
#include <complex>
#include <cstring>

namespace wts::spec
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
using Cx = std::complex<double>;

// FFT with stored twiddles: the analysis runs thousands of the same size
class Fft
{
public:
    explicit Fft (int size) : n (size), w ((size_t) size / 2), rev ((size_t) size)
    {
        for (int i = 0; i < n / 2; ++i) w[(size_t) i] = Cx (std::cos (2.0 * kPi * i / n), -std::sin (2.0 * kPi * i / n));
        for (int i = 1, j = 0; i < n; ++i) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; rev[(size_t) i] = j; }
    }
    void run (Cx* a) const
    {
        for (int i = 0; i < n; ++i) if (i < rev[(size_t) i]) std::swap (a[i], a[rev[(size_t) i]]);
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, stride = n / len;
            for (int i = 0; i < n; i += len) for (int k = 0; k < half; ++k)
            {
                const double* t = reinterpret_cast<const double*> (&w[(size_t) (k * stride)]); double* x = reinterpret_cast<double*> (a + i + k); double* y = reinterpret_cast<double*> (a + i + k + half);
                const double vr = y[0] * t[0] - y[1] * t[1], vi = y[0] * t[1] + y[1] * t[0]; y[0] = x[0] - vr; y[1] = x[1] - vi; x[0] += vr; x[1] += vi;
            }
        }
    }
    void inverse (Cx* a) const { for (int i = 0; i < n; ++i) a[i] = std::conj (a[i]); run (a); for (int i = 0; i < n; ++i) a[i] = std::conj (a[i]) / (double) n; }
    const int n;
private:
    std::vector<Cx> w; std::vector<int> rev;
};

double median (std::vector<double> v) { if (v.empty()) return 0.0; const size_t m = v.size() / 2; std::nth_element (v.begin(), v.begin() + (long) m, v.end()); return v[m]; }
double rms (const float* x, int n) { double s = 0; for (int i = 0; i < n; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / std::max (1, n)); }

std::vector<double> blackmanHarris (int m)
{
    std::vector<double> w ((size_t) m); for (int i = 0; i < m; ++i) { const double t = 2.0 * kPi * i / m; w[(size_t) i] = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t); } return w;
}

// Spectra of all frames with one window size: magnitudes scaled so that a sine of amplitude a reads a at its peak
struct Frames
{
    int M = 0, nf = 0, bins = 0, count = 0; double df = 0.0, wsum = 0.0, w2 = 0.0; std::vector<double> win, lobe; const std::vector<float>* x = nullptr; std::unique_ptr<Fft> fft; std::vector<Cx> buf;
    Frames (const std::vector<float>& sig, int window, int frames) : M (window), nf (2 * window), bins (window + 1), count (frames), df (kRate / (2.0 * window)), win (blackmanHarris (window)), x (&sig), fft (std::make_unique<Fft> (2 * window)), buf ((size_t) (2 * window))
    {
        for (double v : win) { wsum += v; w2 += v * v; }
        // shape of the main lobe, 16 steps per bin, over +-10 bins
        lobe.resize (10 * 16 + 1);
        for (int i = 0; i <= 160; ++i) { const double f = i / 16.0 / nf; Cx s = 0; for (int k = 0; k < M; ++k) s += win[(size_t) k] * std::polar (1.0, -2.0 * kPi * f * k); lobe[(size_t) i] = std::abs (s) / wsum; }
    }
    double lobeAt (double d) const { d = std::abs (d) * 16.0; const int i = (int) d; if (i >= 160) return 0.0; return lobe[(size_t) i] + (lobe[(size_t) i + 1] - lobe[(size_t) i]) * (d - i); }
    // X: magnitudes of frame m, centred on sample m * hop. A window that reaches in front of the first sample is scaled up by the part it misses, so attacks keep their level.
    void at (int m, std::vector<double>& X, std::vector<Cx>* full = nullptr) { atSample (m * kHop, X, full); }
    void atSample (int centre, std::vector<double>& X, std::vector<Cx>* full = nullptr)
    {
        const int c = centre - M / 2, n = (int) x->size(); std::fill (buf.begin(), buf.end(), Cx (0.0)); double got = 0.0;
        for (int i = 0; i < M; ++i) { const int p = c + i; if (p >= 0 && p < n) { buf[(size_t) i] = (double) (*x)[(size_t) p] * win[(size_t) i]; got += win[(size_t) i]; } else if (p >= n) got += win[(size_t) i]; }
        fft->run (buf.data()); const double g = 2.0 / std::max (0.35 * wsum, got); X.resize ((size_t) bins);
        for (int i = 0; i < bins; ++i) X[(size_t) i] = std::abs (buf[(size_t) i]) * g;
        if (full != nullptr) { full->assign (buf.begin(), buf.end()); }
    }
};

struct Peak { double hz = 0.0, amp = 0.0; };
Peak peakIn (const std::vector<double>& X, double df, double lo, double hi)
{
    const int n = (int) X.size(), a = std::max (1, (int) (lo / df)), b = std::min (n - 1, (int) (hi / df) + 2); if (a >= b) return {};
    int i = a; for (int k = a; k < b; ++k) if (X[(size_t) k] > X[(size_t) i]) i = k; i = std::max (1, std::min (n - 2, i));
    const double l0 = 20 * std::log10 (X[(size_t) i - 1] + 1e-9), l1 = 20 * std::log10 (X[(size_t) i] + 1e-9), l2 = 20 * std::log10 (X[(size_t) i + 1] + 1e-9), q = l0 - 2 * l1 + l2;
    const double p = std::abs (q) > 1e-6 ? std::max (-0.5, std::min (0.5, 0.5 * (l0 - l2) / q)) : 0.0;
    return { (i + p) * df, std::pow (10.0, (l1 - 0.25 * (l0 - l2) * p) / 20.0) };
}

// What is left of a frame when the partials are taken out: rms per noise band
void residual (const Frames& fr, const std::vector<double>& X, const std::vector<Peak>& peaks, std::vector<double>& S, uint8_t* bands)
{
    S.assign (X.size(), 0.0); const int n = (int) X.size();
    for (const auto& p : peaks) if (p.amp > 0.0) { const double c = p.hz / fr.df; const int i = (int) (c + 0.5); for (int j = std::max (0, i - 10); j < std::min (n, i + 11); ++j) { const double v = p.amp * fr.lobeAt (j - c); S[(size_t) j] += v * v; } }
    // noise of rms r in a band reads r * sqrt (2 * 2 * w2) / wsum per bin; the bins overlap by nf / M
    const double scale = 1.0 / (2.0 * (double) fr.nf / fr.M * fr.w2 * fr.M / (fr.wsum * fr.wsum));
    for (int b = 0; b < kNoiseBands; ++b)
    {
        double s = 0.0; const int a = (int) std::ceil (bandEdge (b) / fr.df), e = std::min (n, (int) std::ceil (bandEdge (b + 1) / fr.df)); for (int i = a; i < e; ++i) s += std::max (0.0, X[(size_t) i] * X[(size_t) i] - S[(size_t) i]);
        bands[b] = byteOf (std::sqrt (s * scale));
    }
}

// The first 90 ms without the partials: every bin is turned down to the share the partials do not explain, phases kept.
// Own, tighter frames (at least four per window; the model's frames may stand side by side without overlap) and a second window on the way back: otherwise every seam clicks.
void attackResidual (Frames& fr, const std::vector<std::vector<Peak>>& peaks, std::vector<int16_t>& out, float& gain)
{
    constexpr int len = 4320; const int hop = std::min (kHop, fr.M / 4), coarse = std::min ((int) peaks.size(), fr.count); std::vector<double> back ((size_t) fr.M); for (int i = 0; i < fr.M; ++i) back[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * i / fr.M);
    std::vector<double> y ((size_t) (len + 2 * fr.nf), 0.0), norm (y.size(), 0.0), X, S; std::vector<Cx> full;
    if (coarse == 0) { out.clear(); gain = 0.0f; return; }
    const int last = std::min ((fr.count - 1) * kHop / hop + 1, (len + fr.M / 2) / hop + 1); std::vector<Peak> now;
    for (int m = 0; m < last; ++m)
    {
        fr.atSample (m * hop, X, &full); const int c0 = std::min (m * hop / kHop, coarse - 1), c1 = std::min (c0 + 1, coarse - 1); const double t = std::min (1.0, (double) (m * hop - c0 * kHop) / kHop);
        const auto &p0 = peaks[(size_t) c0], &p1 = peaks[(size_t) c1]; now.assign (std::max (p0.size(), p1.size()), {});
        for (size_t k = 0; k < now.size(); ++k) { const Peak a = k < p0.size() ? p0[k] : Peak {}, b = k < p1.size() ? p1[k] : Peak {}; now[k] = { a.amp <= 0.0 ? b.hz : b.amp <= 0.0 ? a.hz : a.hz + (b.hz - a.hz) * t, a.amp + (b.amp - a.amp) * t }; }
        S.assign (X.size(), 0.0); for (const auto& p : now) if (p.amp > 0.0) { const double c = p.hz / fr.df; const int i = (int) (c + 0.5); for (int j = std::max (0, i - 10); j < std::min (fr.bins, i + 11); ++j) { const double v = p.amp * fr.lobeAt (j - c); S[(size_t) j] += v * v; } }
        for (int i = 0; i < fr.bins; ++i)
        {
            const double g = X[(size_t) i] > 1e-9 && i * fr.df > 40.0 ? std::sqrt (std::max (0.0, 1.0 - 1.1 * S[(size_t) i] / (X[(size_t) i] * X[(size_t) i]))) : 0.0; full[(size_t) i] *= g; if (i > 0 && i < fr.nf / 2) full[(size_t) (fr.nf - i)] *= g;
        }
        fr.fft->inverse (full.data());
        for (int i = 0; i < fr.M; ++i) { const int p = m * hop - fr.M / 2 + i; if (p >= 0 && p < len) { y[(size_t) p] += full[(size_t) i].real() * back[(size_t) i]; norm[(size_t) p] += fr.win[(size_t) i] * back[(size_t) i]; } }
    }
    double pk = 0.0; std::vector<double> z ((size_t) len); for (int i = 0; i < len; ++i) { z[(size_t) i] = norm[(size_t) i] > 1e-3 ? y[(size_t) i] / norm[(size_t) i] : 0.0; z[(size_t) i] *= Voice::attackShare (i / kRate); pk = std::max (pk, std::abs (z[(size_t) i])); }
    out.clear(); gain = 0.0f; if (pk < 1.0e-4) return;
    out.resize ((size_t) len); gain = (float) (pk / 32767.0); for (int i = 0; i < len; ++i) out[(size_t) i] = (int16_t) std::lround (z[(size_t) i] / pk * 32767.0);
}

// Low confidence, octave jumps and silence at the edges: take the pitch from the reliable neighbours
std::vector<double> cleanPitch (std::vector<double> f, const std::vector<double>& c, double root)
{
    const int n = (int) f.size(); std::vector<char> ok ((size_t) n, 0);
    for (int i = 0; i < n; ++i)
    {
        double& v = f[(size_t) i]; if (v <= 0.0) continue;
        if (std::abs (std::log2 (v / root) - 1.0) < 0.12) v *= 0.5; else if (std::abs (std::log2 (v / root) + 1.0) < 0.12) v *= 2.0;
        ok[(size_t) i] = c[(size_t) i] > 0.5 && v > root * 0.7 && v < root * 1.4;
    }
    int before = -1;
    for (int i = 0; i < n; ++i)
        if (ok[(size_t) i]) { for (int k = before + 1; k < i; ++k) f[(size_t) k] = before < 0 ? f[(size_t) i] : f[(size_t) before] + (f[(size_t) i] - f[(size_t) before]) * (k - before) / (i - before); before = i; }
    for (int k = before + 1; k < n; ++k) f[(size_t) k] = before < 0 ? root : f[(size_t) before];
    return f;
}

bool stop (Progress* p, float done) { if (p == nullptr) return false; p->done.store (done, std::memory_order_relaxed); return p->cancel.load (std::memory_order_relaxed); }

// Strongest partials of the whole sound (fixed frequencies)
std::vector<double> fixedPeaks (const std::vector<float>& x, int most)
{
    const int n = (int) x.size(), s0 = (int) (0.08 * n), len = std::min (32768, n - s0), nf = 131072; std::vector<Cx> a ((size_t) nf, Cx (0.0));
    for (int i = 0; i < len; ++i) a[(size_t) i] = (double) x[(size_t) (s0 + i)] * (0.5 - 0.5 * std::cos (2.0 * kPi * i / std::max (1, len - 1)));
    Fft (nf).run (a.data()); const int bins = nf / 2; std::vector<double> X ((size_t) bins); double top = 0.0; for (int i = 0; i < bins; ++i) { X[(size_t) i] = std::abs (a[(size_t) i]); top = std::max (top, X[(size_t) i]); }
    const double df = kRate / nf; std::vector<std::pair<double, double>> found;
    for (int i = 61; i < bins - 61; ++i)
    {
        const double v = X[(size_t) i]; if (v <= top * 1.0e-3 || i * df <= 25.0 || i * df > 20000.0) continue;
        bool best = true; for (int k = i - 60; k <= i + 60 && best; ++k) best = X[(size_t) k] <= v; if (! best) continue;
        const double l0 = std::log (X[(size_t) i - 1] + 1e-12), l1 = std::log (v), l2 = std::log (X[(size_t) i + 1] + 1e-12), q = l0 - 2 * l1 + l2;
        found.push_back ({ v, (i + (std::abs (q) > 1e-9 ? std::max (-0.5, std::min (0.5, 0.5 * (l0 - l2) / q)) : 0.0)) * df });
    }
    std::sort (found.begin(), found.end(), [] (auto& p, auto& q) { return p.first > q.first; }); if ((int) found.size() > most) found.resize ((size_t) most);
    std::vector<double> hz; for (auto& f : found) hz.push_back (f.second); std::sort (hz.begin(), hz.end()); return hz;
}

int windowFor (double hz) { int m = 2048; while (m < 6.0 * kRate / hz && m < 16384) m *= 2; return m; }

// Held notes walk to and fro in the steady middle; a sound that has died away by then has no loop
void findLoop (const std::vector<float>& x, Model& m)
{
    m.loopA = m.loopB = 0; const int n = (int) x.size(), w = (int) (0.05 * kRate), k = n / w; if (k < 8) return;
    std::vector<double> e ((size_t) k); double top = -200.0; for (int i = 0; i < k; ++i) { e[(size_t) i] = 20 * std::log10 (rms (x.data() + i * w, w) + 1e-9); top = std::max (top, e[(size_t) i]); }
    for (double v : e) top = std::max (top, v);
    auto level = [&] (double from, double to) { std::vector<double> v; for (int i = (int) (from * k); i < std::min (k, (int) (to * k) + 1); ++i) v.push_back (e[(size_t) i]); return median (v); };
    const double mid = level (0.35, 0.5), late = level (0.65, 0.8); if (mid < top - 14.0 || late < mid - 7.0) return;          // decays
    int a = (int) (0.30 * k), b = (int) (0.85 * k); const double ref = level (0.35, 0.8);
    while (a < k / 2 && e[(size_t) a] < ref - 6.0) ++a;
    while (b > k / 2 && e[(size_t) b] < ref - 4.0) --b;
    const int fa = (int) (a * w / (double) kHop), fb = std::min (m.frames - 2, (int) (b * w / (double) kHop)); if (fb - fa > 12) { m.loopA = fa; m.loopB = fb; }
}
}

double bandEdge (int b) noexcept { return kBandLo * std::pow (kBandHi / kBandLo, b / (double) kNoiseBands); }

std::vector<float> resampleTo48k (const float* x, int n, double sr)
{
    if (std::abs (sr - kRate) < 0.01) return std::vector<float> (x, x + n);
    const double ratio = sr / kRate, cut = std::min (1.0, 1.0 / ratio) * 0.96; const int half = (int) std::ceil (24.0 / cut), m = (int) (n / ratio); std::vector<float> y ((size_t) std::max (0, m));
    for (int i = 0; i < m; ++i)
    {
        const double p = i * ratio; const int c = (int) p; double s = 0.0, g = 0.0;
        for (int k = c - half + 1; k <= c + half; ++k) { const double d = p - k, u = d / half; if (std::abs (u) >= 1.0) continue; const double h = (std::abs (d) < 1e-9 ? cut : std::sin (kPi * cut * d) / (kPi * d)) * (0.42 + 0.5 * std::cos (kPi * u) + 0.08 * std::cos (2 * kPi * u)); g += h; if (k >= 0 && k < n) s += h * x[k]; }
        y[(size_t) i] = (float) (s / g);
    }
    return y;
}

// Silence in front and behind: everything more than 45 dB under the loudest 10 ms, and close to the noise floor of the recording. 5 ms in front and 60 ms behind stay.
void trimSilence (std::vector<float>& x, double& cutFront, double& cutBack)
{
    cutFront = cutBack = 0.0; const int w = 480, k = (int) x.size() / w; if (k < 4) return;
    std::vector<double> e ((size_t) k); for (int i = 0; i < k; ++i) e[(size_t) i] = 20 * std::log10 (rms (x.data() + i * w, w) + 1e-9);
    const double top = *std::max_element (e.begin(), e.end()); std::vector<double> sorted = e; std::sort (sorted.begin(), sorted.end());
    const double floor = sorted[(size_t) (k / 20)], gate = std::max (top - 45.0, std::min (floor + 8.0, top - 25.0));
    int a = 0; while (a < k - 1 && (e[(size_t) a] < gate || (a + 2 < k && e[(size_t) a + 1] < gate && e[(size_t) a + 2] < gate))) ++a;      // a single click is not the start
    int b = k - 1; while (b > a && (e[(size_t) b] < gate || (b > a + 2 && e[(size_t) b - 1] < gate && e[(size_t) b - 2] < gate))) --b;
    // exact start: first sample above a fifth of the level of this block
    int s = std::max (0, a * w - w); const double lim = 0.12 * std::pow (10.0, e[(size_t) a] / 20.0) + 2.0 * std::pow (10.0, floor / 20.0); while (s < a * w + w && std::abs (x[(size_t) s]) < lim) ++s;
    s = std::max (0, s - 96); const int t = std::min ((int) x.size(), (b + 1) * w + 2880);
    cutFront = s / kRate; cutBack = ((int) x.size() - t) / kRate; x = std::vector<float> (x.begin() + s, x.begin() + t);
}

void trackPitch (const std::vector<float>& x, std::vector<double>& f0, std::vector<double>& conf, double lo, double hi)
{
    constexpr int W = 4096, n = W / 2; const int count = (int) x.size() / kHop + 1; Fft fft (2 * W); std::vector<Cx> F ((size_t) (2 * W)), G ((size_t) (2 * W)); std::vector<double> f ((size_t) W), e ((size_t) W + 1), d ((size_t) n), cm ((size_t) n);
    f0.assign ((size_t) count, 0.0); conf.assign ((size_t) count, 0.0);
    const int a = std::max (2, (int) (kRate / hi)), b = std::min (n - 2, (int) (kRate / lo));
    for (int m = 0; m < count; ++m)
    {
        const int c = std::max (0, std::min ((int) x.size() - W, m * kHop - W / 2));             // the window stays inside the recording: at the edges it leans inwards
        for (int i = 0; i < W; ++i) f[(size_t) i] = c + i < (int) x.size() ? (double) x[(size_t) (c + i)] : 0.0;
        // two real transforms in one: the whole window (real part) and its first half (imaginary part)
        for (int i = 0; i < 2 * W; ++i) F[(size_t) i] = i < W ? Cx (f[(size_t) i], i < n ? f[(size_t) i] : 0.0) : Cx (0.0);
        fft.run (F.data()); for (int i = 0; i < 2 * W; ++i) { const Cx p = F[(size_t) i], q = std::conj (F[(size_t) ((2 * W - i) % (2 * W))]); const Cx A = 0.5 * (p + q), B = Cx (0.0, -0.5) * (p - q); G[(size_t) i] = A * std::conj (B); }
        fft.inverse (G.data());
        e[0] = 0.0; for (int i = 0; i < W; ++i) e[(size_t) i + 1] = e[(size_t) i] + f[(size_t) i] * f[(size_t) i];
        for (int t = 0; t < n; ++t) d[(size_t) t] = e[(size_t) n] + e[(size_t) (t + n)] - e[(size_t) t] - 2.0 * G[(size_t) t].real();
        cm[0] = 1.0; double s = 0.0; for (int t = 1; t < n; ++t) { s += d[(size_t) t]; cm[(size_t) t] = d[(size_t) t] * t / (s + 1e-12); }
        int t = -1; for (int i = a; i < b && t < 0; ++i) if (cm[(size_t) i] < 0.15 && cm[(size_t) i] <= cm[(size_t) i + 1]) t = i;
        if (t < 0) { t = a; for (int i = a; i < b; ++i) if (cm[(size_t) i] < cm[(size_t) t]) t = i; }
        const double y0 = cm[(size_t) t - 1], y1 = cm[(size_t) t], y2 = cm[(size_t) t + 1], q = y0 - 2 * y1 + y2;
        const double off = q > 1e-9 ? std::max (-0.5, std::min (0.5, 0.5 * (y0 - y2) / q)) : 0.0;
        f0[(size_t) m] = kRate / (t + off); conf[(size_t) m] = e[(size_t) W] > 1e-7 ? 1.0 - y1 : 0.0;
    }
    const auto raw = f0; for (int i = 0; i < count; ++i) { std::vector<double> v; for (int k = std::max (0, i - 2); k <= std::min (count - 1, i + 2); ++k) v.push_back (raw[(size_t) k]); f0[(size_t) i] = median (v); }
}

double spectralDistance (const std::vector<float>& a, const std::vector<float>& b, double lo, double hi)
{
    constexpr int N = 4096; const int n = (int) std::min (a.size(), b.size()); Fft fft (N); std::vector<Cx> F ((size_t) N); double edge[41]; for (int i = 0; i <= 40; ++i) edge[i] = lo * std::pow (hi / lo, i / 40.0);
    int from[40], to[40]; for (int i = 0; i < 40; ++i) { from[i] = (int) std::ceil (edge[i] * N / kRate); to[i] = (int) std::ceil (std::max (edge[i + 1], edge[i] + 13.0) * N / kRate); }
    double total = 0.0; int count = 0; const int first = n >= 4096 + 8192 + 2048 ? 4096 : 0, last = n >= 4096 + 8192 + 2048 ? n - 8192 : n - N;        // short sounds: from the first sample
    for (int s = first; s < std::max (first + 1, last); s += 2048)
    {
        if (s + N > n && s > 0) break;
        for (int i = 0; i < N; ++i) { const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * i / (N - 1)); F[(size_t) i] = s + i < n ? Cx (a[(size_t) (s + i)] * w, b[(size_t) (s + i)] * w) : Cx (0.0); }
        fft.run (F.data()); double A[40], B[40], top = -1e9;
        for (int k = 0; k < 40; ++k)
        {
            double p = 0.0, q = 0.0; for (int i = from[k]; i < to[k]; ++i) { const Cx u = F[(size_t) i], v = std::conj (F[(size_t) (N - i)]); p += std::norm (0.5 * (u + v)); q += std::norm (0.5 * (u - v)); }
            A[k] = 10 * std::log10 (p + 1e-6); B[k] = 10 * std::log10 (q + 1e-6); top = std::max (top, A[k]);
        }
        double e = 0.0; int used = 0; for (int k = 0; k < 40; ++k) if (A[k] > top - 50.0) { e += (A[k] - B[k]) * (A[k] - B[k]); ++used; }
        total += std::sqrt (e / std::max (1, used)); ++count;
    }
    return count > 0 ? total / count : 0.0;
}

std::vector<float> renderNatural (const Model& m, int mode, int partials)
{
    Sound s; s.zones.push_back (m); s.zones[0].gain = 1.0f; s.zones[0].loopA = s.zones[0].loopB = 0; NoiseBank bank; bank.prepare (kRate); auto v = std::make_unique<Voice>(); v->start (1);
    Settings q; q.hz = m.rootHz; q.mode = mode; q.partials = partials; std::vector<float> y ((size_t) (m.frames * kHop)); v->process (&s, nullptr, q, bank, kRate, y.data(), nullptr, (int) y.size()); return y;
}

// Several notes at once: after the partials of the strongest harmonic series are taken away, what is left forms another complete series. A bell leaves partials behind too, but they do not line up.
bool looksLikeChord (const Model& m, float* share)
{
    struct P { double f, p; bool used; }; std::vector<P> v; double total = 0.0, top = 0.0; if (share != nullptr) *share = 0.0f;
    for (int k = 0; k < m.nFree; ++k) { double p = 0; for (int f = 0; f < m.frames; ++f) p += std::pow (10.0, dbOf (m.freeAmp[(size_t) (f * m.nFree + k)]) / 10.0); v.push_back ({ (double) m.freeHz[(size_t) k], p, false }); top = std::max (top, p); }
    v.erase (std::remove_if (v.begin(), v.end(), [top] (const P& q) { return q.p < top * 1.0e-4; }), v.end()); for (auto& q : v) total += q.p; if (v.size() < 6 || total <= 0.0) return false;
    auto series = [&] (double f0, int& hits, int& low) { double e = 0; hits = low = 0; for (auto& q : v) { if (q.used) continue; const double k = std::round (q.f / f0); if (k >= 1.0 && k <= 16.0 && std::abs (q.f - k * f0) < std::max (3.0, 0.012 * q.f)) { e += q.p; ++hits; low += k <= 6.0; } } return e; };
    auto best = [&] (double& e, int& hits, int& low) { double f = 0, s = 0; e = 0; hits = low = 0; for (auto& q : v) if (! q.used && q.f > 50.0 && q.f < 1200.0) { int h, l; const double en = series (q.f, h, l), sc = en * std::min (1.0, h / 5.0); if (sc > s * 1.001) { s = sc; f = q.f; e = en; hits = h; low = l; } } return f; };
    double e1, e2; int h1, h2, l1, l2; const double f1 = best (e1, h1, l1); if (f1 <= 0.0 || h1 < 4) return false;
    for (auto& q : v) { const double k = std::round (q.f / f1); if (k >= 1.0 && std::abs (q.f - k * f1) < std::max (3.0, 0.012 * q.f)) q.used = true; }
    const double f2 = best (e2, h2, l2); if (f2 <= 0.0) return false; const double sh = e2 / total; if (share != nullptr) *share = (float) sh;
    if (! (sh > 0.06 && h2 >= 4 && l2 >= 3)) return false;
    // Vibrato, a choir or a weak fundamental leave a second series behind as well (28 of 120 recorded single notes did). A chord differs in the pitch that was found: it is the common divisor
    // of its notes, so that series has no fundamental and more holes; or the notes have no common divisor and the tracker is unsure (surer than in noise).
    double low[7] {}, strongest = 1.0e-30; for (int k = 0; k < m.nHarm; ++k) { double p = 0; for (int f = 0; f < m.frames; ++f) p += std::pow (10.0, dbOf (m.harm[(size_t) (f * m.nHarm + k)]) / 10.0); if (k < 7) low[k] = p; strongest = std::max (strongest, p); }
    int holes = 0; for (int k = 0; k < std::min (7, m.nHarm); ++k) holes += low[k] < strongest * 0.01;
    return (m.nHarm >= 7 && low[0] < strongest * 0.01 && holes >= 2) || (m.conf > 0.38f && m.conf < 0.65f && sh > 0.1);
}

bool analyse (const float* mono, int n, double sr, Model& out, AnalysisInfo& info, const AnalysisOptions& opt, Progress* prog)
{
    info = {}; out = {}; auto fail = [&info] (const char* why) { info.error = why; return false; }; auto cancelled = [&info] { info.cancelled = true; return false; };
    if (mono == nullptr || n < 256 || ! (sr >= 4000.0 && sr <= 400000.0)) return fail ("Die Datei enth\xc3\xa4lt keinen brauchbaren Ton.");
    std::vector<float> clean (mono, mono + n); for (float& v : clean) if (! std::isfinite (v)) v = 0.0f;
    auto x = resampleTo48k (clean.data(), n, sr); if (stop (prog, 0.05f)) return cancelled();
    { double mean = 0; for (float v : x) mean += v; mean /= (double) x.size(); for (float& v : x) v -= (float) mean; }
    if (opt.trim) trimSilence (x, info.cutFront, info.cutBack);
    if (x.size() > (size_t) (opt.maxSeconds * kRate)) { x.resize ((size_t) (opt.maxSeconds * kRate)); const int fade = std::min ((int) x.size(), 2400); for (int i = 0; i < fade; ++i) x[x.size() - 1 - (size_t) i] *= (float) i / 2400.0f; }
    float pk = 0.0f; for (float v : x) pk = std::max (pk, std::abs (v)); if (pk < 0.002f) return fail ("Die Aufnahme ist stumm oder viel zu leise."); if (x.size() < 2400) return fail ("Die Aufnahme ist zu kurz (unter 0,05 Sekunden).");
    for (float& v : x) v *= 0.7f / pk;
    info.seconds = (double) x.size() / kRate;
    std::vector<double> f0, conf; trackPitch (x, f0, conf); if (stop (prog, 0.2f)) return cancelled();
    std::vector<double> sure; for (size_t i = 0; i < f0.size(); ++i) if (conf[i] > 0.5) sure.push_back (f0[i]);
    double root = sure.empty() ? 220.0 : median (sure); if (opt.rootHint > 0.0) { if (sure.empty() || std::abs (std::log2 (root / opt.rootHint)) > 0.5) root = opt.rootHint; }
    if (opt.rootFixed > 0.0) root = opt.rootFixed;
    f0 = cleanPitch (f0, conf, root);
    out.frames = (int) x.size() / kHop + 1; out.rootHz = (float) root; { auto c = conf; out.conf = (float) median (c); } info.conf = out.conf;

    std::vector<double> X, S; std::vector<Peak> peaks; std::vector<std::vector<Peak>> early;
    // Harmonic model, measured with two or three windows: the long one separates the partials cleanly, a short one follows
    // vibrato, choirs and swells better. Whichever comes closer to the recording stays.
    auto harmonic = [&] (Model& to, int window, float from, float share)
    {
        const int nh = std::max (1, std::min (kMaxPartials, (int) (21000.0 / root))); Frames fr (x, window, to.frames); to.nHarm = nh; to.harm.assign ((size_t) (to.frames * nh), 0); to.dev.resize ((size_t) to.frames); to.noiseH.assign ((size_t) (to.frames * kNoiseBands), 0); early.clear();
        for (int m = 0; m < to.frames; ++m)
        {
            fr.at (m, X); peaks.clear(); const double f = f0[(size_t) m]; to.dev[(size_t) m] = (float) std::log2 (f / root);
            for (int k = 0; k < nh; ++k) { const double ft = (k + 1) * f; if (ft > 0.46 * kRate) break; const auto p = peakIn (X, fr.df, ft - 0.25 * f, ft + 0.25 * f); peaks.push_back (p); to.harm[(size_t) (m * nh + k)] = byteOf (p.amp); }
            residual (fr, X, peaks, S, to.noiseH.data() + m * kNoiseBands); if (m < 64) early.push_back (peaks);
            if ((m & 15) == 0 && stop (prog, from + share * (float) m / (float) to.frames)) return false;
        }
        attackResidual (fr, early, to.atkH, to.atkGainH); to.distH = (float) spectralDistance (x, renderNatural (to, 1)); return ! stop (prog, from + share);
    };
    if (! harmonic (out, windowFor (root), 0.2f, 0.12f)) return cancelled();
    float from = 0.32f;
    for (int w = windowFor (root) / 2; w >= 512 && w * root / kRate >= 3.0; w /= 2, from += 0.09f)
    {
        Model fast; fast.frames = out.frames; fast.rootHz = out.rootHz; fast.conf = out.conf; if (! harmonic (fast, w, from, 0.09f)) return cancelled(); if (fast.distH < out.distH) out = std::move (fast);
    }
    {   // free model
        const auto hz = fixedPeaks (x, Voice::kFreeMax);
        if (! hz.empty())
        {
            const int nf = (int) hz.size(); Frames fr (x, windowFor (root), out.frames); out.nFree = nf; out.freeHz.resize ((size_t) nf); for (int k = 0; k < nf; ++k) out.freeHz[(size_t) k] = (float) hz[(size_t) k];
            out.freeAmp.assign ((size_t) (out.frames * nf), 0); out.noiseF.assign ((size_t) (out.frames * kNoiseBands), 0); early.clear();
            for (int m = 0; m < out.frames; ++m)
            {
                fr.at (m, X); peaks.clear(); for (int k = 0; k < nf; ++k) { const auto p = peakIn (X, fr.df, hz[(size_t) k] - 12.0, hz[(size_t) k] + 12.0); peaks.push_back (p); out.freeAmp[(size_t) (m * nf + k)] = byteOf (p.amp); }
                residual (fr, X, peaks, S, out.noiseF.data() + m * kNoiseBands); if (m < 64) early.push_back (peaks);
                if ((m & 15) == 0 && stop (prog, 0.5f + 0.25f * (float) m / (float) out.frames)) return cancelled();
            }
            attackResidual (fr, early, out.atkF, out.atkGainF);
        }
    }
    // the better of the two, by the same measure as everything else here: distance of the played sound to the recording
    if (stop (prog, 0.8f)) return cancelled();
    if (out.hasFree()) out.distF = (float) spectralDistance (x, renderNatural (out, 2));
    out.preferFree = out.hasFree() && out.distF < out.distH; info.distance = out.preferFree ? out.distF : out.distH; info.chord = looksLikeChord (out); info.poorFit = info.distance > 6.0f || info.chord;
    if (out.preferFree)       // the pitch tracker averages over inharmonic partials: the key belongs to the partial next to its result
    {
        int best = -1; double most = 0.0; for (int k = 0; k < out.nFree; ++k) if (std::abs (std::log2 (out.freeHz[(size_t) k] / root)) < 1.0 / 12.0) { double p = 0; for (int m = 0; m < out.frames; ++m) p += std::pow (10.0, dbOf (out.freeAmp[(size_t) (m * out.nFree + k)]) / 10.0); if (p > most) { most = p; best = k; } }
        if (best >= 0) { const float d = (float) std::log2 (out.freeHz[(size_t) best] / root); out.rootHz = out.freeHz[(size_t) best]; for (float& v : out.dev) v -= d; }
    }
    // averaged colour of the free partials
    if (out.hasFree())
    {
        std::vector<double> f, a; for (int k = 0; k < out.nFree; ++k) { double p = 0; for (int m = 0; m < out.frames; ++m) { const double v = std::pow (10.0, dbOf (out.freeAmp[(size_t) (m * out.nFree + k)]) / 20.0); p += v * v; } f.push_back (std::log2 (out.freeHz[(size_t) k] / 60.0) * 3.0); a.push_back (10 * std::log10 (p / out.frames + 1e-12)); }
        for (int i = 0; i < Model::kColour; ++i) { double s = 0, w = 0; for (size_t k = 0; k < f.size(); ++k) { const double q = std::exp (-0.5 * std::pow ((f[k] - i) / 1.5, 2.0)) + 1e-9; s += q * a[k]; w += q; } out.colour[i] = (float) (s / w); }
    }
    findLoop (x, out);
    {   // common playing level: the loudest 400 ms (or the whole of a shorter sound) at rms 0.25
        const int w = std::min ((int) x.size(), 19200); double top = 0.0; for (int i = 0; i + w <= (int) x.size(); i += 2400) top = std::max (top, rms (x.data() + i, w)); out.gain = (float) std::min (8.0, 0.25 / std::max (1.0e-4, top));
    }
    if (! opt.keepBoth)
    {
        if (out.preferFree) { out.nHarm = 0; out.harm.clear(); out.noiseH.clear(); out.atkH.clear(); out.atkGainH = 0.0f; }
        else { out.nFree = 0; out.freeHz.clear(); out.freeAmp.clear(); out.noiseF.clear(); out.atkF.clear(); out.atkGainF = 0.0f; }
    }
    info.ok = out.valid(); stop (prog, 1.0f); return info.ok ? true : fail ("Die Analyse ist fehlgeschlagen.");
}

// ------------------------------------------------------------------------------------------------ checks and storage
bool Model::valid() const noexcept
{
    const auto f = (size_t) frames; auto num = [] (float v, float lo, float hi) { return v >= lo && v <= hi; };          // false for NaN
    if (frames < 1 || frames > 2000 || ! num (rootHz, 10.0f, 12000.0f) || ! num (gain, 0.0f, 100.0f) || nHarm < 0 || nHarm > kMaxPartials || nFree < 0 || nFree > Voice::kFreeMax || (nHarm == 0 && nFree == 0)) return false;
    if (dev.size() != f) return false;
    for (float v : dev) if (! num (v, -2.0f, 2.0f)) return false;
    if (nHarm > 0 && (harm.size() != f * (size_t) nHarm || noiseH.size() != f * kNoiseBands)) return false;
    if (nFree > 0 && (freeAmp.size() != f * (size_t) nFree || noiseF.size() != f * kNoiseBands || freeHz.size() != (size_t) nFree)) return false;
    for (float v : freeHz) if (! num (v, 10.0f, 24000.0f)) return false;
    for (float v : colour) if (! num (v, -200.0f, 100.0f)) return false;
    if (atkH.size() > 48000 || atkF.size() > 48000 || ! num (atkGainH, 0.0f, 1.0f) || ! num (atkGainF, 0.0f, 1.0f)) return false;
    return loopA >= 0 && loopB >= 0 && loopA < frames && loopB < frames;
}
size_t Model::bytes() const noexcept { return sizeof (Model) + harm.size() + dev.size() * 4 + noiseH.size() + freeHz.size() * 4 + freeAmp.size() + noiseF.size() + 2 * (atkH.size() + atkF.size()); }
bool Sound::valid() const noexcept
{
    if (zones.empty() || zones.size() > (size_t) kMaxZones) return false;
    for (size_t i = 0; i < zones.size(); ++i) if (! zones[i].valid() || (i > 0 && zones[i].rootHz <= zones[i - 1].rootHz * 1.001f)) return false;
    return true;
}
size_t Sound::bytes() const noexcept { size_t s = sizeof (Sound); for (auto& z : zones) s += z.bytes(); return s; }

namespace
{
constexpr uint32_t kMagic = 0x314d5357u;      // "WSM1"
uint32_t crc (const uint8_t* p, size_t n) { uint32_t c = 0xffffffffu; for (size_t i = 0; i < n; ++i) { c ^= p[i]; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u))); } return ~c; }
struct Out
{
    std::vector<uint8_t>& b;
    void u32 (uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back ((uint8_t) (v >> (8 * i))); }
    void f32 (float v) { uint32_t u; std::memcpy (&u, &v, 4); u32 (u); }
    // rows of levels, column by column as differences in time: packs far better
    void rows (const std::vector<uint8_t>& v, int stride) { u32 ((uint32_t) v.size()); for (int k = 0; k < stride; ++k) { uint8_t last = 0; for (size_t i = (size_t) k; i < v.size(); i += (size_t) stride) { b.push_back ((uint8_t) (v[i] - last)); last = v[i]; } } }
    void wave (const std::vector<int16_t>& v) { u32 ((uint32_t) v.size()); for (int s : { 0, 8 }) for (int16_t x : v) b.push_back ((uint8_t) ((uint16_t) x >> s)); }
};
struct In
{
    const uint8_t* p; size_t left; bool ok = true;
    uint32_t u32() { if (left < 4) { ok = false; return 0; } uint32_t v = 0; for (int i = 0; i < 4; ++i) v |= (uint32_t) p[i] << (8 * i); p += 4; left -= 4; return v; }
    float f32() { const uint32_t u = u32(); float v; std::memcpy (&v, &u, 4); return v; }
    bool take (uint32_t n) { if (! ok || n > left) { ok = false; return false; } return true; }
    void rows (std::vector<uint8_t>& v, int stride, size_t want) { const uint32_t n = u32(); if (n != want || ! take (n)) { ok = false; return; } v.resize (n); size_t at = 0; for (int k = 0; k < stride; ++k) { uint8_t last = 0; for (size_t i = (size_t) k; i < n; i += (size_t) stride) { last = (uint8_t) (last + p[at++]); v[i] = last; } } p += n; left -= n; }
    void wave (std::vector<int16_t>& v) { const uint32_t n = u32(); if (n > 48000 || ! take (2 * n)) { ok = false; return; } v.resize (n); for (uint32_t i = 0; i < n; ++i) v[i] = (int16_t) (uint16_t) (p[i] | (p[n + i] << 8)); p += 2 * n; left -= 2 * n; }
};
}

void write (const Sound& s, std::vector<uint8_t>& out)
{
    out.clear(); Out o { out }; o.u32 (kMagic); o.u32 (0); o.u32 (0);                         // magic, length, checksum (filled in below)
    o.u32 ((uint32_t) std::min<size_t> (200, s.name.size())); for (size_t i = 0; i < std::min<size_t> (200, s.name.size()); ++i) out.push_back ((uint8_t) s.name[i]);
    o.u32 ((uint32_t) s.zones.size());
    for (const auto& m : s.zones)
    {
        o.u32 ((uint32_t) m.frames); o.f32 (m.rootHz); o.f32 (m.conf); o.f32 (m.distH); o.f32 (m.distF); o.u32 (m.preferFree ? 1 : 0); o.f32 (m.gain); o.u32 ((uint32_t) m.loopA); o.u32 ((uint32_t) m.loopB); o.u32 ((uint32_t) m.nHarm); o.u32 ((uint32_t) m.nFree);
        for (float v : m.colour) o.f32 (v);
        for (float v : m.dev) o.f32 (v);
        for (float v : m.freeHz) o.f32 (v);
        if (m.nHarm > 0) { o.rows (m.harm, m.nHarm); o.rows (m.noiseH, kNoiseBands); o.f32 (m.atkGainH); o.wave (m.atkH); }
        if (m.nFree > 0) { o.rows (m.freeAmp, m.nFree); o.rows (m.noiseF, kNoiseBands); o.f32 (m.atkGainF); o.wave (m.atkF); }
    }
    const uint32_t len = (uint32_t) (out.size() - 12), sum = crc (out.data() + 12, len); for (int i = 0; i < 4; ++i) { out[(size_t) (4 + i)] = (uint8_t) (len >> (8 * i)); out[(size_t) (8 + i)] = (uint8_t) (sum >> (8 * i)); }
}

bool read (const uint8_t* data, size_t size, Sound& out)
{
    out = {}; if (data == nullptr || size < 20) return false; In in { data, size }; if (in.u32() != kMagic) return false;
    const uint32_t len = in.u32(), sum = in.u32(); if (len != in.left || crc (in.p, len) != sum) return false;
    Sound s; const uint32_t nameLen = in.u32(); if (nameLen > 200 || ! in.take (nameLen)) return false; s.name.assign ((const char*) in.p, nameLen); in.p += nameLen; in.left -= nameLen;
    const uint32_t zones = in.u32(); if (zones < 1 || zones > (uint32_t) kMaxZones) return false;
    for (uint32_t z = 0; z < zones; ++z)
    {
        Model m; m.frames = (int) in.u32(); m.rootHz = in.f32(); m.conf = in.f32(); m.distH = in.f32(); m.distF = in.f32(); m.preferFree = in.u32() == 1; m.gain = in.f32(); m.loopA = (int) in.u32(); m.loopB = (int) in.u32(); m.nHarm = (int) in.u32(); m.nFree = (int) in.u32();
        if (! in.ok || m.frames < 1 || m.frames > 2000 || m.nHarm < 0 || m.nHarm > kMaxPartials || m.nFree < 0 || m.nFree > Voice::kFreeMax) return false;
        const auto f = (size_t) m.frames; if (! in.take ((uint32_t) (4 * (Model::kColour + m.frames + m.nFree)))) return false;
        for (float& v : m.colour) v = in.f32();
        m.dev.resize (f);
        for (float& v : m.dev) v = in.f32();
        m.freeHz.resize ((size_t) m.nFree);
        for (float& v : m.freeHz) v = in.f32();
        if (m.nHarm > 0) { in.rows (m.harm, m.nHarm, f * (size_t) m.nHarm); in.rows (m.noiseH, kNoiseBands, f * kNoiseBands); m.atkGainH = in.f32(); in.wave (m.atkH); }
        if (m.nFree > 0) { in.rows (m.freeAmp, m.nFree, f * (size_t) m.nFree); in.rows (m.noiseF, kNoiseBands, f * kNoiseBands); m.atkGainF = in.f32(); in.wave (m.atkF); }
        if (! in.ok) return false;
        s.zones.push_back (std::move (m));
    }
    if (in.left != 0 || ! s.valid()) return false;
    out = std::move (s); return true;
}

// ------------------------------------------------------------------------------------------------ noise bands: Butterworth band pass of order 2 (four poles), as in the prototype
void NoiseBank::prepare (double sr)
{
    if (sr == rate) return;
    rate = sr;
    for (int k = 0; k < kNoiseBands; ++k)
    {
        const double f1 = std::min (bandEdge (k), 0.40 * sr), f2 = std::min (std::min (bandEdge (k + 1), 23000.0), 0.47 * sr), w1 = std::tan (kPi * f1 / sr), w2 = std::tan (kPi * f2 / sr), bw = w2 - w1, w0 = w1 * w2;
        const Cx lp = std::polar (1.0, 0.75 * kPi) * (0.5 * bw), root = std::sqrt (lp * lp - w0), pole[2] { lp + root, lp - root };            // the two upper poles, their conjugates belong to the same section
        for (int s = 0; s < 2; ++s)
        {
            const Cx p = (1.0 + pole[s]) / (1.0 - pole[s]); a[s][k][0] = (float) (-2.0 * p.real()); a[s][k][1] = (float) std::norm (p);
            b[s][k][0] = 1.0f; b[s][k][1] = 0.0f; b[s][k][2] = -1.0f;
        }
        // rms gain for white noise: energy of the impulse response
        double z[4] {}, e = 0.0; const int len = (int) (sr * 0.25);
        auto step = [&] (double x) { const double y = x + z[0]; z[0] = -(double) a[0][k][0] * y + z[1]; z[1] = -x - (double) a[0][k][1] * y; const double v = y + z[2]; z[2] = -(double) a[1][k][0] * v + z[3]; z[3] = -y - (double) a[1][k][1] * v; return v; };
        for (int i = 0; i < len; ++i) { const double v = step (i == 0 ? 1.0 : 0.0); e += v * v; }
        const float g = (float) (1.0 / std::sqrt (std::sqrt (e))); for (int s = 0; s < 2; ++s) for (float& v : b[s][k]) v *= g;
    }
}
}
