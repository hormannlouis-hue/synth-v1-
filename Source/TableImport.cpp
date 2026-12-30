#include "TableImport.h"
#include "Fft.h"
#include <algorithm>
#include <cmath>

namespace wts::own
{
namespace
{
constexpr double kPi = 3.14159265358979323846, kBeta = 7.0;
constexpr int N = WavetableSet::kFrameSize, kTaps = 16;
constexpr double kShortestHz = 4000.0, kLongestHz = 30.0;

double bessel0 (double x) { double sum = 1.0, term = 1.0; for (int k = 1; k < 32; ++k) { term *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += term; if (term < sum * 1.0e-12) break; } return sum; }

// The value at position `at` (samples), the sinc cut off at `cut` times half the rate of the recording
double readAt (const std::vector<float>& x, double at, double cut)
{
    static const double norm = bessel0 (kBeta);
    const int n = (int) x.size(), mid = (int) std::floor (at); double sum = 0.0, weight = 0.0;
    // cutting off below the rate of the recording widens the sinc: as many more points
    const int half = (int) std::ceil (kTaps / 2 / cut);
    for (int i = mid - half + 1; i <= mid + half; ++i)
    {
        const double d = (double) i - at, w = d / (double) half; if (std::abs (w) >= 1.0) continue;
        const double a = kPi * cut * d, s = std::abs (a) < 1.0e-12 ? 1.0 : std::sin (a) / a;
        const double g = s * bessel0 (kBeta * std::sqrt (1.0 - w * w)) / norm; weight += g;
        sum += g * (double) x[(size_t) std::clamp (i, 0, n - 1)];
    }
    return std::abs (weight) > 1.0e-12 ? sum / weight : 0.0;
}

// One pass of YIN: difference function, its cumulative mean, the first dip below the threshold (else the deepest)
double yinOnce (const std::vector<float>& x, int from, int window, int shortest, int longest, double& sure)
{
    const int n = (int) x.size(); double running = 0.0;
    std::vector<double> c ((size_t) longest + 2, 1.0);
    for (int tau = 1; tau <= longest + 1; ++tau)
    {
        double sum = 0.0; const int m = std::min (window, n - from - tau); if (m < 16) { c[(size_t) tau] = 1.0; continue; }
        const float* a = x.data() + from; const float* b = a + tau;
        for (int i = 0; i < m; ++i) { const double e = (double) a[i] - (double) b[i]; sum += e * e; }
        sum *= (double) window / m; running += sum; c[(size_t) tau] = running > 1.0e-18 ? sum * tau / running : 1.0;
    }
    int best = 0;
    for (int tau = std::max (2, shortest); tau <= longest; ++tau)
        if (c[(size_t) tau] < 0.15) { while (tau + 1 <= longest && c[(size_t) tau + 1] < c[(size_t) tau]) ++tau; best = tau; break; }
    if (best == 0) for (int tau = std::max (2, shortest); tau <= longest; ++tau) if (best == 0 || c[(size_t) tau] < c[(size_t) best]) best = tau;
    if (best == 0) { sure = 0.0; return 0.0; }
    sure = std::clamp (1.0 - c[(size_t) best], 0.0, 1.0);
    // the parabola through the dip and its neighbours gives the fraction of a sample
    const double p = c[(size_t) best - 1], q = c[(size_t) best], r = c[(size_t) best + 1], k = p - 2.0 * q + r;
    return (double) best + (k > 1.0e-12 ? std::clamp (0.5 * (p - r) / k, -0.5, 0.5) : 0.0);
}
}

double yinPeriod (const std::vector<float>& x, double at, double shortest, double longest, double& sure)
{
    sure = 0.0; const int n = (int) x.size(); if (n < 64 || ! (longest > shortest) || shortest < 2.0) return 0.0;
    longest = std::min (longest, 0.5 * n - 2.0); if (longest <= shortest) return 0.0;
    const int window = (int) std::ceil (longest), from = std::clamp ((int) (at - window), 0, std::max (0, n - 2 * window - 2));
    return yinOnce (x, from, window, (int) std::floor (shortest), (int) std::ceil (longest), sure);
}

std::vector<float> cycleOf (const std::vector<float>& x, double from, double length)
{
    std::vector<float> y ((size_t) N, 0.0f); if (x.empty() || ! (length >= 2.0)) return y;
    const double cut = std::min (1.0, (double) N / length);
    for (int i = 0; i < N; ++i) y[(size_t) i] = (float) readAt (x, from + length * i / N, cut);
    return y;
}

double risingZero (const std::vector<float>& x, double at, double reach)
{
    const int n = (int) x.size(); if (n < 2) return at;
    const int lo = std::clamp ((int) std::floor (at - reach), 0, n - 2), hi = std::clamp ((int) std::ceil (at + reach), 0, n - 2);
    double best = at, off = reach + 1.0;
    for (int i = lo; i <= hi; ++i)
    {
        if (! (x[(size_t) i] <= 0.0f && x[(size_t) i + 1] > 0.0f)) continue;
        const double z = (double) i - (double) x[(size_t) i] / ((double) x[(size_t) i + 1] - (double) x[(size_t) i]);
        if (std::abs (z - at) < off) { off = std::abs (z - at); best = z; }
    }
    return off <= reach ? best : at;
}

void silenceTrim (const std::vector<float>& x, double& start, double& end)
{
    constexpr int kBlock = 256; const int n = (int) x.size(); std::vector<double> level; double top = 0.0;
    for (int i = 0; i < n; i += kBlock) { double e = 0.0; const int m = std::min (kBlock, n - i); for (int k = 0; k < m; ++k) e += (double) x[(size_t) (i + k)] * x[(size_t) (i + k)]; level.push_back (e / m); top = std::max (top, e / m); }
    size_t a = 0, b = level.size(); while (a + 1 < b && level[a] < top * 1.0e-4) ++a; while (b > a + 1 && level[b - 1] < top * 1.0e-4) --b;      // 40 dB under the loudest part
    size_t first = a * kBlock, last = std::min ((size_t) n, b * kBlock);      // and inside those blocks to the sample: a cycle that begins in silence is none
    const float least = (float) (std::sqrt (top) * 0.02);
    while (first + 1 < last && std::abs (x[first]) < least) ++first;
    while (last > first + 2 && std::abs (x[last - 1]) < least) --last;
    start = (double) first; end = (double) last;
}

Imported importTable (const ImportClip& clip, const ImportSettings& s)
{
    Imported out; const auto& x = clip.x; const int n = (int) x.size(); const double rate = clip.rate;
    double top = 0.0; for (float v : x) top = std::max (top, (double) std::abs (v));
    if (! (rate >= 8000.0) || n < (int) (0.02 * rate) || top < 1.0e-5) { out.error = "Die Aufnahme ist zu kurz oder still."; return out; }
    silenceTrim (x, out.start, out.end);
    if (s.start >= 0.0) out.start = std::min (s.start, (double) n - 2.0);
    if (s.end >= 0.0) out.end = std::clamp (s.end, out.start + 2.0, (double) n);
    const double shortest = rate / kShortestHz, longest = rate / kLongestHz;

    // the period of the whole: the median of what YIN finds in up to 32 places
    double period = s.period;
    if (! (period >= 2.0))
    {
        std::vector<std::pair<double, double>> found; double sum = 0.0; constexpr int kPlaces = 32;
        for (int k = 0; k < kPlaces; ++k)
        {
            double sure = 0.0; const double p = yinPeriod (x, out.start + (out.end - out.start) * (k + 0.5) / kPlaces, shortest, longest, sure);
            if (p > 0.0) { found.push_back ({ p, sure }); sum += sure; }
        }
        if (found.empty()) { out.error = "Zu kurz, um eine Tonh\xc3\xb6he zu messen."; return out; }
        out.sure = sum / kPlaces;
        std::vector<double> good; for (auto& f : found) if (f.second > 0.5) good.push_back (f.first);
        if (good.empty()) for (auto& f : found) good.push_back (f.first);
        std::sort (good.begin(), good.end()); period = good[good.size() / 2];
    }
    else out.sure = 1.0;
    period = std::clamp (period, 4.0, std::max (4.0, 0.5 * n)); out.period = period;

    if (s.mode == imSpectral)      // the harmonic analysis there already is, on the trimmed part at 48 kHz
    {
        const double step = rate / 48000.0, cut = std::min (1.0, 1.0 / step); const int m = (int) ((out.end - out.start) / step);
        std::vector<float> y ((size_t) std::max (0, m)); for (int i = 0; i < m; ++i) y[(size_t) i] = (float) readAt (x, out.start + step * i, cut);
        out.table = fromSound (y, rate / period, out.error); if (out.table != nullptr) out.sure = out.table->sure;
        return out;
    }

    const int frames = std::clamp (s.frames, 1, kFrames);
    const bool fixed = s.mode == imFixedPitch;
    const double last = std::max (out.start, out.end - period * 1.02 - 1.0);
    using C = std::complex<double>; constexpr size_t P = (size_t) kPartials;
    std::vector<C> taken ((size_t) frames * P), F ((size_t) N); const C* before = nullptr;
    for (int k = 0; k < frames; ++k)
    {
        const double anchor = out.start + (last - out.start) * (frames > 1 ? (double) k / (frames - 1) : 0.0);
        double here = period;
        if (! fixed)      // the pitch may drift: look again near the cycle, but never an octave away
        {
            double sure = 0.0; const double p = yinPeriod (x, anchor + 0.5 * period, period * 0.85, period * 1.18, sure);
            if (p > period * 0.86 && p < period * 1.17 && sure > 0.5) here = p;
        }
        double from = risingZero (x, anchor, s.snap * here);
        double length = here;
        if (! fixed)
        {
            const double z = risingZero (x, from + here, s.snap * here);
            if (z - from > 0.75 * here && z - from < 1.25 * here && std::abs (z - from - here) <= std::max (1.0, 0.06 * here)) length = z - from;      // a crossing of an overtone is not the end of the cycle
        }
        out.cuts.push_back ({ from, length });

        auto y = cycleOf (x, from, length);
        if (s.seam > 0.0 && from - length >= 0.0)      // the end leads into the beginning: it is faded into what came before the beginning
        {
            const int fade = std::clamp ((int) std::lround (s.seam * N), 2, N / 4); const auto ahead = cycleOf (x, from - length, length);
            for (int i = N - fade; i < N; ++i) { const double w = 0.5 - 0.5 * std::cos (kPi * (double) (i - (N - fade) + 1) / fade); y[(size_t) i] = (float) ((1.0 - w) * y[(size_t) i] + w * ahead[(size_t) i]); }
        }
        std::vector<C> t ((size_t) N); for (int i = 0; i < N; ++i) t[(size_t) i] = { (double) y[(size_t) i], 0.0 };
        fft (t, false); C* const now = taken.data() + (size_t) k * P; for (int h = 1; h <= kPartials; ++h) now[h - 1] = t[(size_t) h] * (2.0 / N);      // partial 0, the offset, is left out

        double e = 0.0; for (int h = 0; h < kPartials; ++h) e += std::norm (now[h]); if (e < 1.0e-14 || s.phase == ipOriginal) continue;
        if (s.phase == ipZero) { for (int h = 0; h < kPartials; ++h) now[h] = C (0.0, -std::abs (now[h])); continue; }      // every partial a sine from the start
        double by = 0.0;
        if (before == nullptr) by = -std::arg (now[0]) - 0.5 * kPi;      // the first one: its fundamental is a sine
        else      // turned so that it fits the one before best
        {
            std::fill (F.begin(), F.end(), C()); for (int h = 1; h <= kPartials; ++h) F[(size_t) h] = now[h - 1] * std::conj (before[h - 1]); fft (F, true);
            int best = 0; for (int i = 1; i < N; ++i) if (F[(size_t) i].real() > F[(size_t) best].real()) best = i;
            const double p = F[(size_t) ((best + N - 1) % N)].real(), c = F[(size_t) best].real(), q = F[(size_t) ((best + 1) % N)].real(), d = p - 2.0 * c + q;
            by = 2.0 * kPi / N * (best + (d < -1.0e-15 ? 0.5 * (p - q) / d : 0.0));
        }
        for (int h = 1; h <= kPartials; ++h) now[h - 1] *= std::polar (1.0, by * h);
        before = now;
    }

    std::vector<C> all ((size_t) kFrames * P);
    for (int f = 0; f < kFrames; ++f)
    {
        const double at = (double) f * (frames - 1) / (kFrames - 1); const int a = std::min ((int) at, frames - 1), b = std::min (a + 1, frames - 1); const double m = at - a;
        for (size_t h = 0; h < P; ++h) all[(size_t) f * P + h] = taken[(size_t) a * P + h] * (1.0 - m) + taken[(size_t) b * P + h] * m;
    }
    auto t = fromWaves (std::move (all), s.perFrame, kOriginal);
    if (t == nullptr) { out.error = "Der Klang ist zu leise."; return out; }
    auto named = std::make_shared<OwnTable> (*t); named->sure = (float) out.sure; out.table = named;
    return out;
}
}
