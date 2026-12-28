#include "OwnTable.h"
#include "Fft.h"
#include "Formula.h"
#include "SpectralModel.h"
#include <algorithm>
#include <cmath>

namespace wts::own
{
namespace
{
constexpr double kPi = 3.14159265358979323846, kStep = 0.4; constexpr int N = WavetableSet::kFrameSize; constexpr size_t P = (size_t) kPartials;
size_t idx (int frame, int h) { return (size_t) frame * P + (size_t) (h - 1); }
// Level and phase (of a sine) of the partials 1..H of a tone with w0 radians per sample, over a Hann window
void measure (const float* x, int win, double w0, int H, double* mag, double* ph)
{
    std::vector<double> g ((size_t) win); for (int i = 0; i < win; ++i) g[(size_t) i] = (0.5 - 0.5 * std::cos (2.0 * kPi * i / win)) * (double) x[i];
    for (int h = 1; h <= H; ++h)
    {
        const double cw = std::cos (w0 * h), sw = std::sin (w0 * h); double c = 1.0, s = 0.0, re = 0.0, im = 0.0;
        for (int i = 0; i < win; ++i) { re += g[(size_t) i] * c; im += g[(size_t) i] * s; const double t = c * cw - s * sw; s = s * cw + c * sw; c = t; }
        mag[h - 1] = 4.0 / win * std::sqrt (re * re + im * im); ph[h - 1] = std::atan2 (re, im);
    }
}
}

static void showLevels (OwnTable& t) { for (size_t k = 0; k < t.level.size(); ++k) t.level[k] = byteOf (std::hypot ((double) t.wave[2 * k], (double) t.wave[2 * k + 1]) / 32767.0); }

double levelOf (uint8_t b) noexcept { return b == 0 ? 0.0 : std::pow (10.0, ((double) b - 255.0) * kStep / 20.0); }
uint8_t byteOf (double a) noexcept
{
    if (! (a > 0.0)) return 0; const double b = 255.0 + 20.0 * std::log10 (a) / kStep; return b < 0.5 ? (uint8_t) 0 : (uint8_t) std::min (255.0, std::round (b));
}

OwnTablePtr fromPartials (std::vector<double> mag, const std::vector<double>& phase, const std::vector<double>* fixed, int kind)
{
    auto t = std::make_shared<OwnTable>(); t->kind = kind; std::array<double, P> ph {};
    for (int f = 0; f < kFrames; ++f)                                          // the same loudness in every frame (RMS 0.5), silence stays silence
    {
        double e = 0.0; for (int h = 1; h <= kPartials; ++h) { double& m = mag[idx (f, h)]; if (! std::isfinite (m) || m < 0.0) m = 0.0; e += 0.5 * m * m; }
        const double g = e > 1.0e-18 ? 0.5 / std::sqrt (e) : 0.0; for (int h = 1; h <= kPartials; ++h) mag[idx (f, h)] *= g;
    }
    for (int h = 1; h <= kPartials; ++h)
    {
        if (fixed != nullptr) { ph[(size_t) h - 1] = (*fixed)[(size_t) h - 1]; continue; }
        int best = 0; for (int f = 1; f < kFrames; ++f) if (mag[idx (f, h)] > mag[idx (best, h)] * (1.0 + 1.0e-9)) best = f;
        ph[(size_t) h - 1] = mag[idx (best, h)] > 0.0 ? phase[idx (best, h)] : 0.0;
    }
    for (size_t h = 0; h < P; ++h) t->phase[h] = (uint8_t) ((int) std::lround ((std::isfinite (ph[h]) ? ph[h] : 0.0) / (2.0 * kPi) * 256.0) & 255);
    for (size_t k = 0; k < mag.size(); ++k) t->level[k] = byteOf (mag[k]);
    return t;
}

OwnTablePtr fromSound (const std::vector<float>& x, double hint, std::string& error)
{
    double top = 0.0; for (float v : x) top = std::max (top, (double) std::abs (v));
    if (x.size() < 2400 || top < 1.0e-5) { error = "Der Klang ist zu kurz oder still."; return {}; }
    std::vector<double> f0, conf; spec::trackPitch (x, f0, conf); std::vector<double> s; double sure = 0.0; for (size_t i = 0; i < f0.size(); ++i) { if (conf[i] > 0.5) s.push_back (f0[i]); sure += conf[i] / (double) f0.size(); }
    double root = 0.0; if (! s.empty()) { std::sort (s.begin(), s.end()); root = s[s.size() / 2]; }
    if (s.empty() || sure < 0.5) { if (hint > 0.0) root = hint; else if (s.empty() && ! f0.empty()) { s = f0; std::sort (s.begin(), s.end()); root = s[s.size() / 2]; } }
    if (! (root >= 10.0)) root = 110.0;
    const int n = (int) x.size(), win = std::min (n - 1, (int) (6.0 * 48000.0 / root)), H = std::min (kPartials, (int) (20000.0 / root));
    // silence before and after does not count
    double pk = 0.0; std::vector<double> lev; for (int i = 0; i + win < n; i += 512) { double e = 0.0; for (int k = 0; k < win; ++k) e += (double) x[(size_t) (i + k)] * x[(size_t) (i + k)]; lev.push_back (e); pk = std::max (pk, e); }
    size_t a = 0, b = lev.size(); while (a + 1 < b && lev[a] < pk * 1.0e-3) ++a; while (b > a + 2 && lev[b - 1] < pk * 1.0e-4) --b; const double t0 = (double) a * 512.0, t1 = (double) (b - 1) * 512.0;
    std::vector<double> mag ((size_t) kFrames * P, 0.0), ph (mag.size(), 0.0), fixed (P, 0.0);
    for (int k = 0; k < kFrames; ++k)
    {
        const int at = std::min (n - win, (int) (t0 + (t1 - t0) * k / (kFrames - 1))); double f = root;
        if (! f0.empty()) { const size_t i = std::min (f0.size() - 1, (size_t) ((at + win / 2) / (double) n * (double) f0.size())); if (conf[i] > 0.5 && std::abs (std::log2 (f0[i] / root)) < 0.3) f = f0[i]; }
        measure (x.data() + at, win, 2.0 * kPi * f / 48000.0, std::min (H, (int) (23000.0 / f)), mag.data() + idx (k, 1), ph.data() + idx (k, 1));
    }
    uint32_t r = 99; for (size_t h = 1; h < P; ++h) { r = r * 1664525u + 1013904223u; fixed[h] = 2.0 * kPi * (double) (r >> 8) / 16777216.0; }      // fixed, scattered phases: no tall peak
    auto t = std::const_pointer_cast<OwnTable> (fromPartials (std::move (mag), ph, &fixed, kSound)); t->sure = (float) std::min (1.0, std::max (0.0, sure)); return t;
}

OwnTablePtr fromWaves (std::vector<std::complex<double>> x, bool even, int kind)
{
    auto power = [&] (int f) { double e = 0.0; for (int h = 1; h <= kPartials; ++h) { auto& c = x[idx (f, h)]; if (! std::isfinite (c.real()) || ! std::isfinite (c.imag())) c = {}; e += 0.5 * std::norm (c); } return e; };
    std::array<double, (size_t) kFrames> e {}; double top = 0.0; for (int f = 0; f < kFrames; ++f) top = std::max (top, e[(size_t) f] = power (f)); if (! (top > 1.0e-16)) return {};
    auto t = std::make_shared<OwnTable>(); t->kind = kind; t->wave.assign (2 * x.size(), 0);
    for (int f = 0; f < kFrames; ++f)
    {
        const double p = even ? e[(size_t) f] : top, g = p > top * 1.0e-9 ? 0.5 / std::sqrt (p) : 0.0;
        for (int h = 1; h <= kPartials; ++h) { const size_t k = idx (f, h); const auto c = g * x[k]; t->wave[2 * k] = (int16_t) std::lround (32767.0 * std::max (-1.0, std::min (1.0, c.real()))); t->wave[2 * k + 1] = (int16_t) std::lround (32767.0 * std::max (-1.0, std::min (1.0, c.imag()))); }
    }
    showLevels (*t); return t;
}

OwnTablePtr fromSoundOriginal (const std::vector<float>& x, double hint, std::string& error)
{
    using C = std::complex<double>; double top = 0.0; for (float v : x) top = std::max (top, (double) std::abs (v));
    if (x.size() < 2400 || top < 1.0e-5) { error = "Der Klang ist zu kurz oder still."; return {}; }
    std::vector<double> f0, conf; spec::trackPitch (x, f0, conf); std::vector<double> s; double sure = 0.0; for (size_t i = 0; i < f0.size(); ++i) { if (conf[i] > 0.5) s.push_back (f0[i]); sure += conf[i] / (double) f0.size(); }
    double root = 0.0; if (! s.empty() && ! (sure < 0.5 && hint > 0.0)) { std::sort (s.begin(), s.end()); root = s[s.size() / 2]; } else root = hint; if (! (root >= 25.0 && root <= 8000.0)) root = 110.0;
    auto pitchAt = [&] (double at)      // the search is an octave or a twelfth off here and there: whatever comes near the median that way is put right, the rest takes the median
    {
        const size_t i = std::min (f0.size() - 1, (size_t) std::max (0.0, at / (double) x.size() * (double) f0.size())); if (conf[i] <= 0.5) return root;
        for (double m : { 1.0, 2.0, 0.5, 3.0, 1.0 / 3.0 }) if (std::abs (std::log2 (f0[i] * m / root)) < 0.3) return f0[i] * m; return root;
    };
    const int n = (int) x.size(), hop = 512, look = std::min (n - 1, 2048); double pk = 0.0; std::vector<double> lev; for (int i = 0; i + look < n; i += hop) { double e = 0.0; for (int k = 0; k < look; ++k) e += (double) x[(size_t) (i + k)] * x[(size_t) (i + k)]; lev.push_back (e); pk = std::max (pk, e); }
    size_t a = 0, b = lev.size(); while (a + 1 < b && lev[a] < pk * 1.0e-3) ++a; while (b > a + 1 && lev[b - 1] < pk * 1.0e-4) --b; const double t0 = (double) a * hop, t1 = std::min ((double) n, (double) ((b - 1) * (size_t) hop + (size_t) look));      // silence before and after does not count
    std::vector<C> all ((size_t) kFrames * P), F ((size_t) N); const C* before = nullptr;
    for (int k = 0; k < kFrames; ++k)
    {
        double T = 48000.0 / pitchAt (t0 + (t1 - t0) * k / (kFrames - 1)); const double span = 3.2 * T; const int from = (int) std::max (0.0, std::min ((double) n - span - 2.0, t0 + std::max (0.0, t1 - t0 - span) * k / (kFrames - 1)));
        {   // the period to a fraction of a sample: where the wave fits its own copy best
            const int lo = std::max (2, (int) (0.96 * T)), hi = (int) std::ceil (1.04 * T) + 1, m = std::min ((int) (2.0 * T), n - from - hi - 1); std::vector<double> r; if (m > 8) for (int L = lo - 1; L <= hi + 1; ++L) { double c = 0, p = 1e-12, q = 1e-12; for (int i = from; i < from + m; ++i) { const double u = x[(size_t) i], v = i + L < n ? (double) x[(size_t) (i + L)] : 0.0; c += u * v; p += u * u; q += v * v; } r.push_back (c / std::sqrt (p * q)); }
            size_t g = 0; for (size_t i = 1; i + 1 < r.size(); ++i) if (g == 0 || r[i] > r[g]) g = i; if (g > 0 && r[g] >= r[g - 1] && r[g] >= r[g + 1]) { const double q = r[g - 1] - 2.0 * r[g] + r[g + 1]; T = (double) (lo - 1 + (int) g) + (q < -1e-12 ? 0.5 * (r[g - 1] - r[g + 1]) / q : 0.0); }
        }
        // two cycles under a window that lets them overlap into one: a real cycle of the sound, without a seam
        const int win = std::min (n - from, (int) (2.0 * T)), H = std::min (kPartials, (int) (20500.0 / 48000.0 * T)); C* const now = all.data() + idx (k, 1); std::vector<double> g ((size_t) std::max (0, win)); for (int i = 0; i < win; ++i) g[(size_t) i] = (0.5 - 0.5 * std::cos (kPi * i / T)) * (double) x[(size_t) (from + i)];
        for (int h = 1; h <= H; ++h) { const C turn = std::polar (1.0, -2.0 * kPi * h / T); C w = 1.0, sum = 0.0; for (int i = 0; i < win; ++i) { sum += g[(size_t) i] * w; w *= turn; } now[h - 1] = sum * (2.0 / T); }
        double e = 0.0; for (int h = 0; h < kPartials; ++h) e += std::norm (now[h]); if (e < 1.0e-14) continue;
        double by = 0.0; if (before == nullptr) by = -std::arg (now[0]) - 0.5 * kPi;      // the first one: its fundamental is a sine
        else
        {
            std::fill (F.begin(), F.end(), C()); for (int h = 1; h <= kPartials; ++h) F[(size_t) h] = now[h - 1] * std::conj (before[h - 1]); fft (F, true); int best = 0; for (int i = 1; i < N; ++i) if (F[(size_t) i].real() > F[(size_t) best].real()) best = i;
            const double p = F[(size_t) ((best + N - 1) % N)].real(), c = F[(size_t) best].real(), q = F[(size_t) ((best + 1) % N)].real(), d = p - 2.0 * c + q; by = 2.0 * kPi / N * (best + (d < -1e-15 ? 0.5 * (p - q) / d : 0.0));
        }
        for (int h = 1; h <= kPartials; ++h) now[h - 1] *= std::polar (1.0, by * h); before = now;
    }
    auto t = fromWaves (std::move (all), true, kOriginal); if (t == nullptr) { error = "Der Klang ist zu leise."; return {}; }
    auto out = std::make_shared<OwnTable> (*t); out->sure = (float) std::min (1.0, std::max (0.0, sure)); return out;
}

OwnTablePtr fromSteady (const std::vector<std::vector<float>>& x, double cycle)
{
    std::vector<double> mag ((size_t) kFrames * P, 0.0), ph (mag.size(), 0.0); const int win = (int) std::lround (6.0 * cycle), H = std::min (kPartials, (int) (20000.0 / 48000.0 * cycle));
    for (int k = 0; k < kFrames && k < (int) x.size(); ++k) if ((int) x[(size_t) k].size() >= win) measure (x[(size_t) k].data(), win, 2.0 * kPi / cycle, H, mag.data() + idx (k, 1), ph.data() + idx (k, 1));
    return fromPartials (std::move (mag), ph, nullptr, kFrozen);
}

OwnTablePtr fromFormula (const std::string& text, std::string& error, int& at, const std::vector<float>* now, int chosen)
{
    const auto p = formula::compile (text); if (! p.ok) { error = p.error; at = p.at; return {}; }
    std::vector<double> mag ((size_t) kFrames * P, 0.0), ph (mag.size(), 0.0), v ((size_t) N); std::vector<std::complex<double>> s ((size_t) N); bool any = false; const int n = p.partials ? kPartials : N;
    std::vector<double> is;      // `in`: the table as it was, highest peak 1, or its levels against the strongest partial
    if (p.reads && now != nullptr && now->size() == (size_t) (kFrames * N))
    {
        is.resize ((size_t) kFrames * (size_t) n); double top = 1.0e-9;
        for (int f = 0; f < kFrames; ++f) { const float* d = now->data() + (size_t) f * (size_t) N; double* o = is.data() + (size_t) f * (size_t) n; if (! p.partials) { for (int i = 0; i < N; ++i) o[i] = (double) d[i]; } else { for (int i = 0; i < N; ++i) s[(size_t) i] = { (double) d[i], 0.0 }; fft (s, false); for (int h = 1; h <= kPartials; ++h) o[h - 1] = std::abs (s[(size_t) h]); } }
        for (double q : is) top = std::max (top, std::abs (q)); for (double& q : is) q /= top;
    }
    const double* const sel = is.empty() ? nullptr : is.data() + (size_t) std::max (0, std::min (kFrames - 1, chosen)) * (size_t) n;
    for (int f = 0; f < kFrames; ++f)
    {
        const double* const in = is.empty() ? nullptr : is.data() + (size_t) f * (size_t) n; const double y = (double) f / (kFrames - 1); int good = formula::evaluate (p, y, f, n, v.data(), in, sel);
        for (double d = 1.0e-6; good == 0 && d < 0.02; d *= 10.0) good = formula::evaluate (p, y < 0.5 ? y + d : y - d, f, n, v.data(), in, sel);      // 0 / 0 in the whole frame: the value right beside it
        if (p.partials) { for (int h = 1; h <= kPartials; ++h) { mag[idx (f, h)] = std::abs (v[(size_t) h - 1]); ph[idx (f, h)] = v[(size_t) h - 1] < 0.0 ? kPi : 0.0; } }
        else
        {
            for (int i = 0; i < N; ++i) s[(size_t) i] = { v[(size_t) i], 0.0 }; fft (s, false); double most = 0.0; for (int h = 1; h <= kPartials; ++h) most = std::max (most, std::abs (s[(size_t) h]));
            for (int h = 1; h <= kPartials; ++h) { const double m = std::abs (s[(size_t) h]); if (m > most * 1.0e-9) { mag[idx (f, h)] = 2.0 * m / N; ph[idx (f, h)] = std::arg (s[(size_t) h]) + 0.5 * kPi; } }      // below that: rounding
        }
        double top = 0.0; for (int h = 1; h <= kPartials; ++h) top = std::max (top, std::isfinite (mag[idx (f, h)]) ? mag[idx (f, h)] : 0.0);
        if (top > 1.0e-9) { any = true; for (int h = 1; h <= kPartials; ++h) mag[idx (f, h)] /= top; } else for (int h = 1; h <= kPartials; ++h) mag[idx (f, h)] = 0.0;      // huge numbers first come down to 1
    }
    if (! any) { error = "Die Formel ergibt nur Stille."; at = 0; return {}; }
    auto t = std::const_pointer_cast<OwnTable> (fromPartials (std::move (mag), ph, nullptr, kFormula)); t->text = text; return t;
}

OwnTablePtr fromBars (std::vector<Bars> keys)
{
    if (keys.empty()) keys.push_back ({}); if ((int) keys.size() > kMaxKeys) keys.resize ((size_t) kMaxKeys);
    std::vector<double> mag ((size_t) kFrames * P, 0.0); const std::vector<double> sines (P, 0.0); const int n = (int) keys.size();
    for (int f = 0; f < kFrames; ++f)
    {
        const double at = n > 1 ? (double) f / (kFrames - 1) * (n - 1) : 0.0; const int a = std::min ((int) at, std::max (0, n - 2)), b = std::min (a + 1, n - 1); const double w = at - a;
        for (int h = 1; h <= kBars; ++h) { const double u = levelOf (keys[(size_t) a][(size_t) h - 1]); mag[idx (f, h)] = u + (levelOf (keys[(size_t) b][(size_t) h - 1]) - u) * w; }
    }
    auto t = std::const_pointer_cast<OwnTable> (fromPartials (std::move (mag), {}, &sines, kDrawn)); t->keys = std::move (keys); return t;
}

static Bars barsOf (const std::array<double, kBars>& m)       // the loudest partial becomes a full bar
{
    double top = 0.0; for (double v : m) top = std::max (top, v); Bars b {}; if (top > 0.0) for (size_t h = 0; h < (size_t) kBars; ++h) b[h] = byteOf (m[h] / top); return b;
}
std::vector<Bars> barsFrom (const OwnTable& t, int keys)
{
    if (! t.keys.empty()) return t.keys;
    std::vector<Bars> out; for (int k = 0; k < keys; ++k) { const int f = keys > 1 ? (int) std::lround ((double) k / (keys - 1) * (kFrames - 1)) : 0; std::array<double, kBars> m {}; for (int h = 1; h <= kBars; ++h) m[(size_t) h - 1] = levelOf (t.level[idx (f, h)]); out.push_back (barsOf (m)); }
    return out;
}
std::vector<Bars> barsFrom (const WavetableSet& s, int keys)
{
    std::vector<Bars> out; std::vector<std::complex<double>> x ((size_t) N); if (s.numFrames < 1) return out;
    for (int k = 0; k < keys; ++k)
    {
        const float* d = s.table (keys > 1 ? (int) std::lround ((double) k / (keys - 1) * (s.numFrames - 1)) : 0, 0); for (int i = 0; i < N; ++i) x[(size_t) i] = { (double) d[i], 0.0 };
        fft (x, false); std::array<double, kBars> m {}; for (int h = 1; h <= kBars; ++h) m[(size_t) h - 1] = std::abs (x[(size_t) h]); out.push_back (barsOf (m));
    }
    return out;
}

void toFrames (const OwnTable& t, std::vector<float>& frames)
{
    frames.assign ((size_t) (kFrames * N), 0.0f); std::vector<std::complex<double>> s ((size_t) N);
    for (int f = 0; f < kFrames; ++f)
    {
        std::fill (s.begin(), s.end(), std::complex<double>());
        if (! t.wave.empty()) for (int h = 1; h <= kPartials; ++h) { const size_t k = 2 * idx (f, h); s[(size_t) h] = { (double) t.wave[k] / 65534.0, (double) t.wave[k + 1] / 65534.0 }; s[(size_t) (N - h)] = std::conj (s[(size_t) h]); }
        else for (int h = 1; h <= kPartials; ++h) if (const double a = levelOf (t.level[idx (f, h)]); a > 0.0) { s[(size_t) h] = std::polar (0.5 * a, 2.0 * kPi * t.phase[(size_t) h - 1] / 256.0 - 0.5 * kPi); s[(size_t) (N - h)] = std::conj (s[(size_t) h]); }
        fft (s, true); double top = 0.0; for (auto& c : s) top = std::max (top, std::abs (c.real())); const double g = top > 2.0 ? 2.0 / top : 1.0;      // needles: not more than twice full scale
        for (int i = 0; i < N; ++i) frames[(size_t) (f * N + i)] = (float) (g * s[(size_t) i].real());
    }
}
void build (const OwnTable& t, WavetableSet& set) { std::vector<float> frames; toFrames (t, frames); set.buildFromFrames (frames.data(), kFrames, true); }

std::vector<uint8_t> toBytes (const OwnTable& t)
{
    if (! t.wave.empty()) { std::vector<uint8_t> b { 2, 0 }; b.reserve (2 + 2 * t.wave.size()); for (int16_t v : t.wave) { const auto u = (uint16_t) v; b.push_back ((uint8_t) (u & 255u)); b.push_back ((uint8_t) (u >> 8)); } return b; }      // version 2: with the phases of every frame
    std::vector<uint8_t> b { 1, (uint8_t) t.keys.size() }; b.insert (b.end(), t.level.begin(), t.level.end()); b.insert (b.end(), t.phase.begin(), t.phase.end()); for (auto& k : t.keys) b.insert (b.end(), k.begin(), k.end()); return b;
}
bool fromBytes (const std::vector<uint8_t>& b, OwnTable& t)
{
    const size_t levels = (size_t) kFrames * P;
    if (b.size() == 2 + 4 * levels && b[0] == 2 && b[1] == 0) { t.keys.clear(); t.wave.resize (2 * levels); for (size_t k = 0; k < t.wave.size(); ++k) t.wave[k] = (int16_t) (uint16_t) ((uint32_t) b[2 + 2 * k] | (uint32_t) b[3 + 2 * k] << 8); showLevels (t); return true; }
    t.wave.clear(); if (b.size() < 2 || b[0] != 1 || b[1] > kMaxKeys || b.size() != 2 + levels + P + (size_t) b[1] * (size_t) kBars) return false;
    auto at = b.begin() + 2; std::copy (at, at + (long) levels, t.level.begin()); at += (long) levels; std::copy (at, at + (long) P, t.phase.begin()); at += (long) P;
    t.keys.assign (b[1], {}); for (auto& k : t.keys) { std::copy (at, at + kBars, k.begin()); at += kBars; } return true;
}
}
