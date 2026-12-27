#include "RawSound.h"
#include "Simd.h"
#include "SvfFilter.h"

namespace wts::korn
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
double bessel0 (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; }
float dot (const float* x, const float* h, int n) noexcept      // n divisible by 4
{
    F4 s = F4::zero(); for (int i = 0; i < n; i += 4) s = s + F4::load (x + i) * F4::load (h + i); return s.sum();
}
}

size_t RawSound::bytes() const noexcept { size_t b = sizeof *this; for (auto& z : zones) for (auto& l : z.level) b += (l.d[0].capacity() + l.d[1].capacity()) * sizeof (float); return b; }

std::vector<float> twiceTheRate (const std::vector<float>& x)
{
    constexpr int half = 32, taps = 2 * half; float h[taps]; double sum = 0.0;
    for (int k = 0; k < taps; ++k) { const double d = k - half + 0.5, u = d / half, v = std::sin (kPi * d) / (kPi * d) * bessel0 (8.0 * std::sqrt (std::max (0.0, 1.0 - u * u))); h[k] = (float) v; sum += v; }
    for (float& v : h) v = (float) ((double) v / sum);
    const int n = (int) x.size(); std::vector<float> in ((size_t) (n + taps)), y ((size_t) (2 * n)); std::copy (x.begin(), x.end(), in.begin() + half);
    for (int i = 0; i < n; ++i) { y[(size_t) (2 * i)] = x[(size_t) i]; y[(size_t) (2 * i + 1)] = dot (in.data() + i + 1, h, taps); }
    return y;
}
std::vector<float> halfTheRate (const std::vector<float>& x)
{
    constexpr int half = 208, taps = 2 * half + 4; float h[taps] {}; double sum = 0.0, v[taps] {};      // passes up to 0.12, stops from 0.13 of the rate it gets
    for (int k = 0; k <= 2 * half; ++k) { const double d = k - half, u = d / (half + 1); v[k] = (k == half ? 0.25 : std::sin (kPi * 0.25 * d) / (kPi * d)) * bessel0 (7.0 * std::sqrt (std::max (0.0, 1.0 - u * u))); sum += v[k]; }
    for (int k = 0; k < taps; ++k) h[k] = (float) (v[k] / sum);
    const int n = (int) x.size(), m = (n + 1) / 2; std::vector<float> in ((size_t) (n + taps + half)), y ((size_t) m); std::copy (x.begin(), x.end(), in.begin() + half);
    for (int i = 0; i < m; ++i) y[(size_t) i] = dot (in.data() + 2 * i, h, taps);
    return y;
}

// Strikes: the energy rises in at least one of three bands (below 200 Hz, up to 2 kHz, above). Frames of 256 samples; the place then moves back to where the rise began.
std::vector<float> findStrikes (const std::vector<float>& x)
{
    constexpr int hop = 256; const int n = (int) x.size(), frames = n / hop; std::vector<float> out { 0.0f }; if (frames < 8) return out;
    std::vector<float> e[3]; Svf low, high; low.setCoefficients (200.0, 1.414, 48000.0); high.setCoefficients (2000.0, 1.414, 48000.0); for (auto& b : e) b.assign ((size_t) frames, 0.0f);
    double top[3] { 0.0, 0.0, 0.0 };
    for (int f = 0; f < frames; ++f)
    {
        double p[3] { 0.0, 0.0, 0.0 };
        for (int i = 0; i < hop; ++i) { const float v = x[(size_t) (f * hop + i)], a = low.process<Svf::Lowpass> (v), c = high.process<Svf::Highpass> (v), b = v - a - c; p[0] += a * a; p[1] += b * b; p[2] += c * c; }
        for (int k = 0; k < 3; ++k) { e[k][(size_t) f] = (float) (p[k] / hop); top[k] = std::max (top[k], p[k] / hop); }
    }
    const double loudest = std::max ({ top[0], top[1], top[2] }); if (loudest < 1.0e-9) return out;
    std::vector<float> rise ((size_t) frames, 0.0f);      // dB, over two frames, only where the band matters
    for (int k = 0; k < 3; ++k)
        for (int f = 1; f < frames; ++f)
        {
            const double floor = loudest * 1.0e-4, now = std::max (floor, (double) e[k][(size_t) f]), was = std::max (floor, (double) std::min (e[k][(size_t) (f - 1)], f > 1 ? e[k][(size_t) (f - 2)] : e[k][(size_t) (f - 1)]));
            rise[(size_t) f] = std::max (rise[(size_t) f], (float) (10.0 * std::log10 (now / was)));
        }
    struct Hit { int frame; float size; }; std::vector<Hit> hits;
    for (int f = 1; f + 1 < frames; ++f)
        if (rise[(size_t) f] > 6.0f && rise[(size_t) f] >= rise[(size_t) (f - 1)] && rise[(size_t) f] > rise[(size_t) (f + 1)])
        {
            if (! hits.empty() && f - hits.back().frame < 10) { if (rise[(size_t) f] > hits.back().size + 6.0f) hits.back() = { f, rise[(size_t) f] }; continue; }      // 53 ms between two strikes
            hits.push_back ({ f, rise[(size_t) f] });
        }
    if ((int) hits.size() > kMaxStrikes - 1) { std::sort (hits.begin(), hits.end(), [] (const Hit& a, const Hit& b) { return a.size > b.size; }); hits.resize ((size_t) (kMaxStrikes - 1)); std::sort (hits.begin(), hits.end(), [] (const Hit& a, const Hit& b) { return a.frame < b.frame; }); }
    for (auto& h : hits)
    {
        // back to the first sample of the rise: the last one before the strike that is still small
        const int to = std::min (n, (h.frame + 1) * hop), from = std::max (0, (h.frame - 2) * hop); float pk = 0.0f; for (int i = from; i < to; ++i) pk = std::max (pk, std::abs (x[(size_t) i]));
        int at = from; while (at < to && std::abs (x[(size_t) at]) < 0.25f * pk) ++at; at = std::max (0, at - 48);
        if (at > 2400 && (float) at / (float) n > out.back() + 1.0e-4f) out.push_back ((float) at / (float) n);
    }
    return out;
}

std::shared_ptr<const RawSound> buildRaw (const std::string& name, const std::vector<RawTake>& takes)
{
    auto s = std::make_shared<RawSound>(); s->name = name;
    for (auto& t : takes)
    {
        if (t.l.size() < 480) continue;
        RawZone z; z.rootHz = t.rootHz; z.seconds = (double) t.l.size() / 48000.0; z.stereo = t.r.size() == t.l.size();
        std::vector<float> mono = t.l; if (z.stereo) for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (mono[i] + t.r[i]); z.strikes = findStrikes (mono);
        std::vector<float> now[2] { twiceTheRate (t.l), z.stereo ? twiceTheRate (t.r) : std::vector<float>() };
        for (int k = 0; k < kRawLevels; ++k)
        {
            if (k > 0) { if (now[0].size() < 1024) break; for (auto& c : now) if (! c.empty()) c = halfTheRate (c); }
            auto& l = z.level[k]; l.last = (int) now[0].size() - 1; ++z.levels;
            for (int ch = 0; ch < (z.stereo ? 2 : 1); ++ch) { l.d[ch].assign (now[ch].size() + 2 * (size_t) kRawPad, 0.0f); std::copy (now[ch].begin(), now[ch].end(), l.d[ch].begin() + kRawPad); }
        }
        s->zones.push_back (std::move (z));
    }
    return s->zones.empty() ? nullptr : s;
}
}
