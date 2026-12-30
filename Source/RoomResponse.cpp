#include "RoomResponse.h"
#include <algorithm>
#include <cmath>

namespace wts
{
namespace
{
constexpr double kPi = 3.141592653589793;
struct Spectrum                                                            // plain transform of a power-of-two length, not normalised
{
    int n = 1; std::vector<double> re, im, c, s; const std::atomic<bool>* stop = nullptr;      // stop: true = the result is not wanted any more, the rest is left undone
    bool stopped() const noexcept { return stop != nullptr && stop->load (std::memory_order_relaxed); }
    explicit Spectrum (int atLeast, const std::atomic<bool>* stopIn = nullptr) : stop (stopIn)
    {
        while (n < atLeast) n <<= 1; re.assign ((size_t) n, 0.0); im = re; c.resize ((size_t) (n / 2) + 1); s = c;
        for (int k = 0; k <= n / 2; ++k) { if ((k & 4095) == 0 && stopped()) return; c[(size_t) k] = std::cos (2.0 * kPi * k / n); s[(size_t) k] = std::sin (2.0 * kPi * k / n); }
    }
    void run (bool back)
    {
        for (int i = 1, j = 0; i < n; ++i) { if ((i & 4095) == 0 && stopped()) return; int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { std::swap (re[(size_t) i], re[(size_t) j]); std::swap (im[(size_t) i], im[(size_t) j]); } }
        const double sign = back ? 1.0 : -1.0;
        part (0, n, sign);
        if (back && ! stopped()) { const double q = 1.0 / n; for (int i = 0; i < n; ++i) { re[(size_t) i] *= q; im[(size_t) i] *= q; } }
    }
    // the steps of one piece, small pieces first: the same sums as stage by stage over everything, but a long transform stays in the cache
    void part (int from, int len, double sign)
    {
        int half = 1; if (stop != nullptr && len >= 8192 && stop->load (std::memory_order_relaxed)) return; if (len > 8192) { part (from, len / 2, sign); part (from + len / 2, len / 2, sign); half = len / 2; }
        for (; half < len; half <<= 1)
        {
            const int hop = n / (2 * half);
            for (int base = from; base < from + len; base += 2 * half)
            {
                double *ar = re.data() + base, *ai = im.data() + base, *br = ar + half, *bi = ai + half; const double *cc = c.data(), *ss = s.data();
                for (int k = 0; k < half; ++k, cc += hop, ss += hop) { const double w = sign * *ss, x = br[k] * *cc - bi[k] * w, y = br[k] * w + bi[k] * *cc; br[k] = ar[k] - x; bi[k] = ai[k] - y; ar[k] += x; ai[k] += y; }
            }
        }
    }
    // a real gain per frequency, the same for both halves: the real and the imaginary part stay two separate signals
    template <typename G> void gains (double rate, G&& g) { for (int k = 0; k <= n / 2; ++k) { const double v = g (k * rate / n); re[(size_t) k] *= v; im[(size_t) k] *= v; if (k > 0 && k < n / 2) { re[(size_t) (n - k)] *= v; im[(size_t) (n - k)] *= v; } } }
};

std::vector<float> resampled (const std::vector<float>& x, double from, double to)
{
    if (std::abs (from - to) < 0.01 || x.empty()) return x;
    const double ratio = from / to, cut = 0.96 * std::min (1.0, to / from); const int half = (int) std::ceil (24.0 / cut), steps = 512, m = (int) ((double) x.size() / ratio), n = (int) x.size();
    std::vector<float> h ((size_t) ((2 * half + 1) * steps + 2)); for (size_t i = 0; i < h.size(); ++i) { const double d = (double) i / steps - half, u = d / half; h[i] = std::abs (u) >= 1.0 ? 0.0f : (float) ((std::abs (d) < 1e-9 ? cut : std::sin (kPi * cut * d) / (kPi * d)) * (0.42 + 0.5 * std::cos (kPi * u) + 0.08 * std::cos (2 * kPi * u))); }
    std::vector<float> y ((size_t) m);
    for (int i = 0; i < m; ++i)
    {
        const double p = i * ratio; const int c = (int) p; const double at = (p - c) * steps; const int f0 = (int) at; const float fr = (float) (at - f0); float s = 0;
        for (int k = std::max (0, c - half + 1); k <= std::min (n - 1, c + half); ++k) { const size_t q = (size_t) ((c - k + half) * steps + f0); s += x[(size_t) k] * (h[q] + fr * (h[q + 1] - h[q])); }
        y[(size_t) i] = s;
    }
    return y;
}
std::vector<float> floats (const std::vector<int16_t>& x) { std::vector<float> y (x.size()); for (size_t i = 0; i < x.size(); ++i) y[i] = (float) x[i] / 32768.0f; return y; }

constexpr double kEdge[kRoomBands + 1] = { 180, 250, 500, 1000, 2000, 4000, 8000, 1.0e9 };
// Steep bands (a sixth of an octave from one to the next, no phase), together the signal above 180 Hz again. Gentle ones will not do: a neighbour that rings longer leaks in
double edge (double f, double g) { const double x = std::min (1.0, std::max (0.0, 6.0 * std::log2 (std::max (f, 1.0) / g) + 0.5)), s = std::sin (0.5 * kPi * x); return s * s; }
double bandGain (int b, double f) { return edge (f, kEdge[b]) - (b + 1 < kRoomBands ? edge (f, kEdge[b + 1]) : 0.0); }

struct Dice { uint32_t s; explicit Dice (uint32_t seed) : s (seed * 747796405u + 2891336453u) {} float next() noexcept { s = s * 1664525u + 1013904223u; return (float) (int32_t) s * (1.7320508f / 2147483648.0f); } };

// Decay plus noise as the most likely curve A * 10^(-6 t/T) + p. Averaging decibels instead would put the level of a narrow band about 3 dB too low.
RoomDecay decayOf (const double* y, int n, double rate)
{
    const int blk = std::max (8, (int) (0.001 * rate)), m = std::max (1, (n - 1) / blk); std::vector<double> e ((size_t) m); int top = 0;
    for (int i = 0; i < m; ++i) { double s = 0; for (int k = 0; k < blk; ++k) { const double v = y[i * blk + k]; s += v * v; } e[(size_t) i] = s / blk + 1.0e-14; if (e[(size_t) i] > e[(size_t) top]) top = i; }
    double tail = 0; { const int from = m - std::max (1, m / 3); for (int i = from; i < m; ++i) tail += e[(size_t) i]; tail /= m - from; }
    const int a = std::min (m - 1, top + std::max (1, (int) (0.01 * rate / blk))), k = m - a; const double dt = blk / rate, t0 = (a + 0.5) * dt; RoomDecay best; double bestQ = 1.0e300;
    bool loose = false;                                                    // the noise is only looked for as well where the last third still rings
    auto fit = [&] (double T)
    {
        const int early = std::min (k, (int) (T / 6.0 / dt)); if (early < 3) return; const double q = std::pow (10.0, -6.0 * dt / T); double h = std::pow (10.0, -6.0 * t0 / T), se = 0, sh = 0, p = tail; const double h0 = h;
        for (int i = 0; i < early; ++i) { se += e[(size_t) (a + i)]; sh += h; h *= q; }
        double A = std::max (1.0e-12, (se / early - p) / (sh / early));
        for (int round = 0; round < 25; ++round)      // a recording that was cut early does not show the noise on its own
        {
            double n1 = 0, d1 = 0, n2 = 0, d2 = 0; h = h0; for (int i = 0; i < k; ++i) { const double v = A * h + p, w = 1.0 / v, x = (e[(size_t) (a + i)] - v) * w * w; n1 += x * h; d1 += h * h * w * w; n2 += x; d2 += w * w; h *= q; }
            A = std::max (1.0e-13, A + n1 / d1); if (loose) p = std::min (1.3 * tail, std::max (0.02 * tail, p + n2 / d2));
        }
        double like = 0; h = h0; for (int i = 0; i < k; ++i) { const double v = A * h + p; like += std::log (v) + e[(size_t) (a + i)] / v; h *= q; }
        if (like < bestQ) { bestQ = like; best.seconds = T; best.power = A; best.noise = p; }
    };
    const int coarse = 34; const double lo = 0.06, hi = 8.0, step = std::pow (hi / lo, 1.0 / (coarse - 1));
    auto search = [&] { bestQ = 1.0e300; best = {}; for (int i = 0; i < coarse; ++i) fit (lo * std::pow (step, i)); if (best.seconds > 0) for (double w = std::sqrt (step); w > 1.004; w = std::sqrt (w)) { const double c = best.seconds; fit (std::min (hi, c * w)); fit (std::max (lo, c / w)); } };
    search(); if (best.seconds > 0 && best.power * std::pow (10.0, -6.0 * (0.67 * n / rate) / best.seconds) > 0.03 * tail) { loose = true; search(); }
    if (best.seconds <= 0) { best.seconds = 0.1; best.power = 1.0e-12; best.noise = tail; }
    best.usable = (int) (rate * best.seconds / 6.0 * std::max (0.5, std::log10 (best.power / best.noise) - 0.8)); return best;
}

void roomDecaysStop (const std::vector<float>& x, double rate, RoomDecay (&out)[kRoomBands], const std::atomic<bool>* stop)
{
    // The fit of decayOf expects some noise. Digital silence behind the room (a noise gate, a cut response file) made it find 18 % too much, so a noise 74 dB below
    // the loudest sample is mixed in here, for the estimate only; what is played does not hold it
    const int n = (int) x.size(); Spectrum f (n + 16384, stop); if (f.stopped()) return;
    double pk = 0; for (float v : x) pk = std::max (pk, std::abs ((double) v)); Dice dice (12); for (int i = 0; i < n; ++i) f.re[(size_t) i] = x[(size_t) i] + 2.0e-4 * pk * dice.next(); f.run (false); if (f.stopped()) return;
    const auto keepRe = f.re, keepIm = f.im;
    for (int b = 0; b < kRoomBands; ++b) { if (f.stopped()) return; if (b > 0) { f.re = keepRe; f.im = keepIm; } f.gains (rate, [b] (double hz) { return bandGain (b, hz); }); f.run (true); if (f.stopped()) return; out[b] = decayOf (f.re.data(), n, rate); }
}

// One side of a recorded room: per octave the recording as far as it is good, then noise with the same decay. longer: 1 = as recorded, 2 = every octave rings twice as long
std::vector<double> roomSide (const std::vector<float>& x, const RoomDecay (&d)[kRoomBands], double rate, int n, double longer, uint32_t seed, const std::atomic<bool>* stop)
{
    const int len = std::min ((int) x.size(), n); Spectrum f (std::max (n, len) + 16384, stop); if (f.stopped()) return {};
    Dice dice (seed); std::vector<double> out ((size_t) n, 0.0);
    for (int i = 0; i < len; ++i) f.re[(size_t) i] = x[(size_t) i];
    for (int i = 0; i < n; ++i) f.im[(size_t) i] = dice.next();
    f.run (false); if (f.stopped()) return {};
    const auto keepRe = f.re, keepIm = f.im; const int join = (int) (0.010 * rate);
    for (int b = 0; b < kRoomBands; ++b)
    {
        if (f.stopped()) return {};
        if (b > 0) { f.re = keepRe; f.im = keepIm; } f.gains (rate, [b] (double hz) { return bandGain (b, hz); }); f.run (true); if (f.stopped()) return {};
        double p = 0; for (int i = 0; i < n; ++i) p += f.im[(size_t) i] * f.im[(size_t) i]; const double w = std::sqrt (d[b].power * n / std::max (1.0e-30, p)), T = d[b].seconds;
        const int s = std::max (std::min (join + 10, n), std::min (d[b].usable, std::max (1, len - 1))); const int jn = std::min (join, s);
        double fall = 1.0, grow = 1.0, tail = 1.0;
        const double q = std::pow (10.0, -3.0 / (T * rate)), qTail = std::pow (10.0, -3.0 / (T * longer * rate)), up = std::pow (10.0, 3.0 / (T * rate) - 3.0 / (T * longer * rate));
        for (int i = 0; i < n; ++i)
        {
            const bool direct = i >= s && (grow > 1.0e100 || fall < 1.0e-100 || ! std::isfinite (grow));
            if (direct) out[(size_t) i] += f.im[(size_t) i] * w * tail;
            else
            {
                const double noise = f.im[(size_t) i] * w * fall; double v = i >= s ? noise : f.re[(size_t) i];
                if (i < s && jn > 0 && i >= s - jn) { const double u = (double) (i - s + jn) / jn; v = v * std::sqrt (1.0 - u) + noise * std::sqrt (u); }
                out[(size_t) i] += v * grow;
            }
            fall *= q; grow *= up; tail *= qTail;
        }
    }
    return out;
}

// Half of the colour goes, so that the room sounds like a room and not like the clap or the choir; the tone knob leans it to one side; nothing below 180 Hz
void colour (std::vector<double>& l, std::vector<double>& r, double rate, float tone, bool turnRight, const std::atomic<bool>* stop)
{
    const int n = (int) l.size(); Spectrum f (n + 8192, stop); if (f.stopped()) return;
    for (int i = 0; i < n; ++i) { f.re[(size_t) i] = l[(size_t) i]; f.im[(size_t) i] = r[(size_t) i]; } f.run (false); if (f.stopped()) return;
    const int half = f.n / 2; std::vector<double> sum ((size_t) half + 2, 0.0); for (int k = 0; k <= half; ++k) { const size_t a = (size_t) k, b = (size_t) ((f.n - k) & (f.n - 1)); sum[(size_t) k + 1] = sum[(size_t) k] + 0.5 * (f.re[a] * f.re[a] + f.im[a] * f.im[a] + f.re[b] * f.re[b] + f.im[b] * f.im[b]); }
    const int points = 124; const double low = std::log2 (20.0); std::vector<double> sm ((size_t) points); double mid = 0; int mids = 0;       // third-octave averages, twelve per octave
    auto at = [&] (double o) { const double hz = std::exp2 (low + o), a = hz * std::exp2 (-1.0 / 6.0), b = hz * std::exp2 (1.0 / 6.0); const int i = std::min (half, std::max (0, (int) std::ceil (a * f.n / rate))), j = std::min (half + 1, std::max (i + 1, (int) std::ceil (b * f.n / rate))); return std::sqrt ((sum[(size_t) j] - sum[(size_t) i]) / (j - i)); };
    for (int k = 0; k < points; ++k) { sm[(size_t) k] = at (k / 12.0) + 1.0e-12; const double hz = 20.0 * std::exp2 (k / 12.0); if (hz > 300 && hz < 4000) { mid += sm[(size_t) k]; ++mids; } } mid /= std::max (1, mids);
    const double lean = 4.5 * (double) tone;
    f.gains (rate, [&] (double hz)
    {
        const double o = std::min ((double) points - 1.001, std::max (0.0, 12.0 * (std::log2 (std::max (hz, 20.0)) - low))); const int k = (int) o; const double v = sm[(size_t) k] + (sm[(size_t) k + 1] - sm[(size_t) k]) * (o - k);
        const double db = std::min (18.0, std::max (-30.0, -0.6 * 20.0 * std::log10 (v / mid + 1.0e-12))) + std::min (14.0, std::max (-14.0, lean * std::log2 (std::max (hz, 20.0) / 1000.0))); return std::pow (10.0, db / 20.0);
    });
    if (turnRight)                                                        // only one recording for both sides: the right one gets other phases (at most 2 ms this way or that), the loudness of every tone stays
    {
        Dice dice (97); const double hop = 250.0; std::vector<double> ph ((size_t) (0.5 * rate / hop) + 3); for (auto& p : ph) p = 0.9 * kPi / 1.7320508 * dice.next();
        for (int k = 1; k < half; ++k)
        {
            const size_t a = (size_t) k, b = (size_t) (f.n - k); const double o = k * rate / f.n / hop; const int i = (int) o; const double u = 0.5 - 0.5 * std::cos (kPi * (o - i)), p = ph[(size_t) i] + (ph[(size_t) i + 1] - ph[(size_t) i]) * u, c = std::cos (p), s = std::sin (p);
            const double lr = 0.5 * (f.re[a] + f.re[b]), li = 0.5 * (f.im[a] - f.im[b]), rr = 0.5 * (f.im[a] + f.im[b]), ri = 0.5 * (f.re[b] - f.re[a]), tr = rr * c - ri * s, ti = rr * s + ri * c;
            f.re[a] = lr - ti; f.im[a] = li + tr; f.re[b] = lr + ti; f.im[b] = tr - li;
        }
    }
    f.run (true); if (f.stopped()) return;
    for (int i = 0; i < n; ++i) { l[(size_t) i] = f.re[(size_t) i]; r[(size_t) i] = f.im[(size_t) i]; }
    const double k = std::tan (kPi * 180.0 / rate), a0 = 1.0 / (1.0 + k * std::sqrt (2.0) + k * k), b1 = 2.0 * (k * k - 1.0) * a0, b2 = (1.0 - k * std::sqrt (2.0) + k * k) * a0;
    for (auto* x : { &l, &r }) { double z1 = 0, z2 = 0; for (auto& v : *x) { const double y = a0 * v + z1; z1 = -2.0 * a0 * v - b1 * y + z2; z2 = a0 * v - b2 * y; v = y; } }
}

int onset (const std::vector<float>& a, const std::vector<float>& b, double share, double most, double rate)      // the loudest peak counts; its sound begins at most `most` seconds before it
{
    const int n = (int) a.size(); int top = 0; double pk = 0; auto level = [&] (int i) { return std::max (std::abs ((double) a[(size_t) i]), b.empty() ? 0.0 : std::abs ((double) b[(size_t) i])); };
    for (int i = 0; i < n; ++i) if (const double v = level (i); v > pk) { pk = v; top = i; }
    int s = std::max (0, top - (int) (most * rate)); while (s < top && level (s) <= share * pk) ++s; return std::max (0, s - 20);
}
}

void roomDecays (const std::vector<float>& x, double rate, RoomDecay (&out)[kRoomBands]) { roomDecaysStop (x, rate, out, nullptr); }
double roomSeconds (const RoomDecay (&d)[kRoomBands]) { return std::pow (d[2].seconds * d[3].seconds, 0.5); }      // 500 Hz to 2 kHz, as rooms are usually described

RoomTakePtr makeRoomTake (const std::vector<float>& left, const std::vector<float>& right, double rate, std::string& error)
{
    error.clear(); const bool two = right.size() == left.size() && ! right.empty(); auto l = left, r = two ? right : std::vector<float>(); const int raw = (int) l.size();
    for (auto* x : { &l, &r }) for (auto& v : *x) if (! std::isfinite (v)) v = 0.0f;
    double pk = 0; for (int i = 0; i < raw; ++i) pk = std::max ({ pk, std::abs ((double) l[(size_t) i]), two ? std::abs ((double) r[(size_t) i]) : 0.0 });
    if (raw == 0 || rate < 8000.0 || ! (pk >= 0.002)) { error = "Die Aufnahme ist leer oder viel zu leise. Bitte n\xc3\xa4her am Ger\xc3\xa4t klatschen."; return {}; }
    int flat = 0; for (auto* x : { &l, &r })                               // the same highest value several samples in a row: cut off
        for (int i = 1, run = 1; i <= (int) x->size(); ++i) { const bool same = i < (int) x->size() && std::abs (std::abs ((double) (*x)[(size_t) i]) - pk) < 1.5e-4 * pk && std::abs ((double) (*x)[(size_t) i] - (*x)[(size_t) i - 1]) < 1.0e-4 * pk; if (same) ++run; else { if (run >= 3) flat += run; run = 1; } }
    // cut off and then smoothed (a phone does that): no value repeats any more, but the loudest 5 ms are hardly quieter than the peak. Made-up claps: 2.3 and more when clean, 1.7 and less when far too loud
    double crest = 100; { const int w = std::max (8, (int) (0.005 * rate)); for (auto* x : { &l, &r }) { double s = 0, most = 0; for (int i = 0; i < (int) x->size(); ++i) { const double a = (*x)[(size_t) i], b = i >= w ? (double) (*x)[(size_t) (i - w)] : 0.0; s += a * a - b * b; most = std::max (most, s); } if (most > 0) crest = std::min (crest, pk / std::sqrt (most / w)); } }
    const char* clipped = "Die Aufnahme ist \xc3\xbc" "bersteuert: Der Klatscher ist oben abgeschnitten. Bitte leiser klatschen oder das Ger\xc3\xa4t weiter weg legen."; if (flat >= 6) { error = clipped; return {}; }
    { const int s = onset (l, r, 0.1, 0.03, rate), e = std::min (raw, s + (int) ((RoomTake::kMostSeconds + 0.1) * rate)); l = resampled ({ l.begin() + s, l.begin() + e }, rate, spec::kRate); if (two) r = resampled ({ r.begin() + s, r.begin() + e }, rate, spec::kRate); }
    int n = std::min ((int) l.size(), (int) (RoomTake::kMostSeconds * spec::kRate));
    {   // a second clap is not part of the room: stop in front of it
        const int blk = 480; double low = 1.0e300, first = 0; for (int i = 0; i + blk <= n; i += blk) { double e = 1.0e-14; for (int k = i; k < i + blk; ++k) e += l[(size_t) k] * (double) l[(size_t) k] + (two ? r[(size_t) k] * (double) r[(size_t) k] : 0.0); first = std::max (first, e); if (i > 2880 && e > 30.0 * low && e > 0.003 * first) { n = std::max (0, i - blk); break; } if (i >= blk) low = std::min (low, e); }
    }
    if (n < 12000) { error = "Die Aufnahme ist zu kurz. Nach dem Klatscher bitte noch ein, zwei Sekunden weiter aufnehmen."; return {}; }
    auto take = std::make_shared<RoomTake>(); l.resize ((size_t) n); if (two) r.resize ((size_t) n); pk = 0; for (int i = 0; i < n; ++i) pk = std::max ({ pk, std::abs ((double) l[(size_t) i]), two ? std::abs ((double) r[(size_t) i]) : 0.0 });
    double same = 0, all = 0; if (two) for (int i = 0; i < n; ++i) { same += std::pow ((double) l[(size_t) i] - r[(size_t) i], 2); all += std::pow ((double) l[(size_t) i], 2); }
    auto keep = [&] (const std::vector<float>& x, std::vector<int16_t>& y) { y.resize ((size_t) n); for (int i = 0; i < n; ++i) y[(size_t) i] = (int16_t) std::lround (x[(size_t) i] * 0.95 / pk * 32767.0); };
    keep (l, take->l); if (two && same > 1.0e-5 * all) keep (r, take->r);      // two equal sides are one
    double begin = 0, end = 0; { const int a = std::min (n, 1440), q = n / 4; for (int i = 0; i < a; ++i) begin += (double) l[(size_t) i] * l[(size_t) i] / a; for (int i = n - q; i < n; ++i) end += (double) l[(size_t) i] * l[(size_t) i] / q; }      // steady noise does not get quieter, whatever its octaves look like
    RoomDecay d[kRoomBands]; roomDecays (floats (take->l), spec::kRate, d); double clear = 0; for (int b = 1; b < 6; ++b) clear = std::max (clear, d[b].power / d[b].noise);
    if (clear < 6.0 || begin < 4.0 * end) { error = "In der Aufnahme ist kein Nachhall zu finden, nur Rauschen. Bitte lauter klatschen, in einem halligen Raum."; return {}; }
    if (crest < 1.75) { error = clipped; return {}; }
    take->seconds = roomSeconds (d); return take;
}

// Over the logarithm of the levels: its transform folded to one side belongs to the response with the least delay. Two real sides go through every transform as one complex one.
void toFront (std::vector<double>& l, std::vector<double>& r, const std::atomic<bool>* stop)
{
    const int n = (int) l.size(), pad = n <= 65536 ? 8 : (n <= 262144 ? 4 : 2); Spectrum f (pad * n, stop); if (f.stopped()) return;
    for (int i = 0; i < n; ++i) { f.re[(size_t) i] = l[(size_t) i]; f.im[(size_t) i] = r[(size_t) i]; } f.run (false);
    if (f.stopped()) return;
    const int N = f.n, half = N / 2; double top[2] { 1.0e-300, 1.0e-300 }; auto split = [&] (int k, double (&p)[2]) { const size_t a = (size_t) k, b = (size_t) ((N - k) & (N - 1)); const double lr = 0.5 * (f.re[a] + f.re[b]), li = 0.5 * (f.im[a] - f.im[b]), rr = 0.5 * (f.im[a] + f.im[b]), ri = 0.5 * (f.re[b] - f.re[a]); p[0] = lr * lr + li * li; p[1] = rr * rr + ri * ri; };
    for (int k = 0; k <= half; ++k) { double p[2]; split (k, p); for (int c = 0; c < 2; ++c) top[c] = std::max (top[c], p[c]); }
    for (int k = 0; k <= half; ++k) { if ((k & 4095) == 0 && f.stopped()) return; double p[2]; split (k, p); const size_t a = (size_t) k, b = (size_t) ((N - k) & (N - 1)); f.re[a] = f.re[b] = 0.5 * std::log (std::max (p[0], 1.0e-14 * top[0])); f.im[a] = f.im[b] = 0.5 * std::log (std::max (p[1], 1.0e-14 * top[1])); }      // 140 dB below the loudest place is nothing
    f.run (true); if (f.stopped()) return;
    for (int i = 1; i < half; ++i) { f.re[(size_t) i] *= 2.0; f.im[(size_t) i] *= 2.0; f.re[(size_t) (N - i)] = f.im[(size_t) (N - i)] = 0.0; } f.run (false);
    if (f.stopped()) return;
    for (int k = 0; k <= half; ++k)
    {
        if ((k & 4095) == 0 && f.stopped()) return;
        const size_t a = (size_t) k, b = (size_t) ((N - k) & (N - 1)); const double lr = 0.5 * (f.re[a] + f.re[b]), li = 0.5 * (f.im[a] - f.im[b]), rr = 0.5 * (f.im[a] + f.im[b]), ri = 0.5 * (f.re[b] - f.re[a]);
        const double gl = std::exp (lr), gr = std::exp (rr), a1 = gl * std::cos (li), b1 = gl * std::sin (li), a2 = gr * std::cos (ri), b2 = gr * std::sin (ri); f.re[a] = a1 - b2; f.im[a] = b1 + a2; f.re[b] = a1 + b2; f.im[b] = a2 - b1;
    }
    f.run (true); if (f.stopped()) return;
    for (int i = 0; i < n; ++i) { l[(size_t) i] = f.re[(size_t) i]; r[(size_t) i] = f.im[(size_t) i]; }
}

RoomImpulse makeRoomImpulse (const RoomRequest& q, const std::atomic<bool>* stop)
{
    auto stopped = [stop] { return stop != nullptr && stop->load (std::memory_order_relaxed); };
    RoomImpulse out; if (! q.any() || stopped()) return out; const double sr = q.rate, tune = std::exp2 ((double) q.tune / 12.0); std::vector<double> l, r; bool turn = false; int n;
    if (q.sound != nullptr)
    {
        n = q.samples > 0 ? q.samples : (int) (q.seconds * sr); n = std::max (n, 512); const int more = (int) (0.25 * sr), all = (n + more + 63) & ~63;
        double natural = 0; for (auto& z : q.sound->zones) natural = std::max (natural, z.seconds());
        // the sound once, both sides, never a loop; where it is too short it walks more slowly instead of standing still at its end
        spec::Settings s; s.hz = q.hz * (float) tune; s.width = 1.0f; s.tempo = (float) std::min (1.0, natural / std::max (0.01, all / sr)); spec::Sound once = *q.sound; for (auto& z : once.zones) z.loopA = z.loopB = 0;
        spec::NoiseBank bank; bank.prepare (sr); auto voice = std::make_unique<spec::Voice>(); voice->start (5); std::vector<float> a ((size_t) all), b ((size_t) all); voice->process (&once, nullptr, s, bank, sr, a.data(), b.data(), all);
        if (stopped()) return {};
        double pk = 0; for (int i = 0; i < all; ++i) pk = std::max ({ pk, std::abs ((double) a[(size_t) i]), std::abs ((double) b[(size_t) i]) }); int from = 0; while (from < more && std::max (std::abs ((double) a[(size_t) from]), std::abs ((double) b[(size_t) from])) <= 0.05 * pk) ++from; from = std::max (0, from - 20);
        l.resize ((size_t) n); r = l; double g = 1.0; const double fall = std::exp (-6.21 / n); for (int i = 0; i < n; ++i) { l[(size_t) i] = a[(size_t) (from + i)] * g; r[(size_t) i] = b[(size_t) (from + i)] * g; g *= fall; } out.seconds = 1.1 * n / sr;
    }
    else
    {
        const bool both = q.take[0] != nullptr && q.take[1] != nullptr; const RoomTake& first = q.take[0] != nullptr ? *q.take[0] : *q.take[1]; auto middle = [] (const RoomTake& t) { auto x = floats (t.l); for (size_t i = 0; i < t.r.size(); ++i) x[i] = 0.5f * (x[i] + (float) t.r[i] / 32768.0f); return x; };
        std::vector<float> x[2]; x[0] = both ? middle (first) : floats (first.l); if (both) x[1] = middle (*q.take[1]); else if (! first.r.empty()) x[1] = floats (first.r);
        turn = x[1].empty(); RoomDecay d[2][kRoomBands]; for (int c = 0; c < (turn ? 1 : 2); ++c) { x[c] = resampled (x[c], spec::kRate * tune, sr); roomDecaysStop (x[c], sr, d[c], stop); if (stopped()) return {}; } if (turn) { x[1] = x[0]; std::copy (std::begin (d[0]), std::end (d[0]), std::begin (d[1])); }
        const double found = std::sqrt (roomSeconds (d[0]) * roomSeconds (d[1])), want = q.samples > 0 ? q.samples / sr / 1.05 : q.seconds, longer = want / found; double last = 0; for (auto& c : d) for (auto& b : c) last = std::max (last, b.seconds * longer);
        n = q.samples > 0 ? q.samples : (int) (std::min (RoomTake::kMostSeconds, 1.05 * last) * sr); n = std::max (n, 512);
        l = roomSide (x[0], d[0], sr, n, longer, 3, stop); if (stopped()) return {}; r = roomSide (x[1], d[1], sr, n, longer, 11, stop); if (stopped()) return {}; out.seconds = want;
        const int still = (int) (0.0025 * sr), soft = still; for (int i = 0; i < std::min (n, still + soft); ++i) { const double u = i < still ? 0.0 : (double) (i - still) / soft, g = 0.2 + 0.8 * (0.5 - 0.5 * std::cos (kPi * u)); l[(size_t) i] *= g; r[(size_t) i] *= g; }      // the clap itself
    }
    colour (l, r, sr, q.tone, turn, stop); if (stopped()) return {}; if (q.front) toFront (l, r, stop); if (stopped()) return {};
    const int a = std::min (n / 4, (int) (0.03 * sr)); for (int i = 0; i < a; ++i) { const double g = (double) i / a; l[(size_t) (n - 1 - i)] *= g; r[(size_t) (n - 1 - i)] *= g; }
    if (q.reverse) { std::reverse (l.begin(), l.end()); std::reverse (r.begin(), r.end()); }
    // each side to the energy 1 (at 48 kHz): white noise comes back as loud as it went in, and the room does not lean to one side
    for (auto* x : { &l, &r }) { double e = 1.0e-30; for (double v : *x) e += v * v; const double g = std::sqrt (48000.0 / sr / e); auto& y = x == &l ? out.l : out.r; y.resize ((size_t) n); for (int i = 0; i < n; ++i) y[(size_t) i] = (float) ((*x)[(size_t) i] * g); }
    return out;
}
}
