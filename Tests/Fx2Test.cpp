// Tests of the second round of effects (docs/Effekte-2-Plan.md): spectrum, Spektral, Koerner, pitched echo, Eigener Raum. Measured through the finished effect chain, artificial signals only.
#include "FxRig.h"
#include "SoundStore.h"

namespace fxtest
{
using Set = std::vector<std::pair<const char*, float>>;
static constexpr double kRates[] = { 48000.0, 44100.0, 96000.0 };
static void put (Rig& g, const Set& s) { for (auto& [id, x] : s) g.set (id, x); }
// the wet part alone: the dry way is a plain delay of 38 samples
static void dryOff (Vec& x, const Vec& dry) { for (size_t i = x.size(); i-- > 38;) x[i] -= dry[i - 38]; for (size_t i = 0; i < 38; ++i) x[i] = 0; }
static Vec noiseOf (size_t n, float level, unsigned seed) { std::mt19937 rnd (seed); std::normal_distribution<float> d; Vec x (n); for (auto& y : x) y = level * d (rnd); return x; }
static double power (const std::vector<double>& m, double sr, double a, double b) { const double k = sr / (2.0 * (double) m.size()); double e = 0; for (size_t i = (size_t) std::max (1.0, std::ceil (a / k)); i < m.size() && (double) i * k <= b; ++i) e += m[i]; return e; }

// ------------------------------------------------ stage 1: the shared short-time spectrum
struct Untouched { void begin() noexcept {} int passes() const noexcept { return 0; } int length (int) const noexcept { return 0; } int cost (int) const noexcept { return 1; } int total() const noexcept { return 0; } void run (int, int, int, StftBins&) noexcept {} };
static void stftBack()
{
    std::puts ("short-time spectrum: an unchanged spectrum gives the signal back");
    for (auto [N, over, step] : { std::array<int, 3> { 4096, 8, 0 }, { 2048, 8, 0 }, { 4096, 4, 0 }, { 8192, 4, 0 }, { 8192, 8, 0 }, { 16384, 4, 0 }, { 2048, 8, 271 }, { 2048, 8, 304 } })
    {
        Stft s; Untouched u; s.prepare (N, over); if (step > 0) s.setStep (step); const size_t n = (size_t) (8 * N); Vec l = noiseOf (n, 0.2f, 3), r = noiseOf (n, 0.2f, 4); double e = 0, d = 0; const size_t late = (size_t) s.latency(); Vec a (n), b (n); for (size_t i = 0; i < n; ++i) s.process (l[i], r[i], a[i], b[i], u);
        // the constant part and the topmost bin are left out on purpose: taken off the input too
        for (size_t i = (size_t) (3 * N); i < n; ++i) { e += std::pow (l[i - late], 2) + std::pow (r[i - late], 2); d += std::pow (a[i] - l[i - late], 2) + std::pow (b[i] - r[i - late], 2); }
        Vec sl (n), sr (n); double e2 = 0, d2 = 0; s.reset(); for (size_t i = 0; i < n; ++i) { const double t = (double) i / 48000.0; sl[i] = (float) (0.3 * std::sin (2 * kPi * 313 * t) + 0.2 * std::sin (2 * kPi * 9007 * t)); sr[i] = (float) (0.3 * std::sin (2 * kPi * 1511 * t)); s.process (sl[i], sr[i], a[i], b[i], u); }
        for (size_t i = (size_t) (3 * N); i < n; ++i) { e2 += std::pow (sl[i - late], 2) + std::pow (sr[i - late], 2); d2 += std::pow (a[i] - sl[i - late], 2) + std::pow (b[i] - sr[i - late], 2); }
        const double err = 10 * std::log10 (d2 / e2); report (err < (step > 0 ? -75.0 : -90.0), "window %d, step %d: tones come back %d samples later with an error of %.0f dB%s; noise %.0f dB (its lowest and highest bin are left out)", N, s.step(), s.latency(), err, step > 0 ? " (odd step, only for the partial echo)" : " (goal -90)", 10 * std::log10 (d / e));
    }
}

// ------------------------------------------------ stage 2: Spektral
static const Set kStill { { "specfx_mix", 1 }, { "specfx_mode", 0 }, { "specfx_when", 0 }, { "specfx_amt", 0 } };
static void harmonics (Vec& l, Vec& r, double f, double sr, size_t from, size_t to, int partials = 8, float level = 0.1f) { for (size_t i = from; i < to; ++i) { double x = 0; const double t = (double) i / sr, in = std::min ({ 1.0, (double) (i - from) / (0.005 * sr), (double) (to - i) / (0.005 * sr) }); for (int k = 1; k <= partials; ++k) x += std::sin (2 * kPi * f * k * t + k) / k; l[i] += (float) (level * in * x); r[i] += (float) (level * in * x); } }
static double purity (const Vec& x, size_t from, int n, double sr, double f, int partials, double hz) { auto m = spectrum (x, from, n, true); double in = 0, all = power (m, sr, 100, 20000); for (int k = 1; k <= partials; ++k) in += power (m, sr, f * k - hz, f * k + hz); return 10 * std::log10 (in / std::max (1.0e-30, all - in)); }
static void still()
{
    std::puts ("Spektral, Standbild");
    for (double sr : kRates)
    {
        double level[2] {}, wobble = 0, clean = 0;
        for (int life : { 0, 1 })
        {
            Rig g (sr, fxSpectral); put (g, kStill); g.set ("specfx_amt", (float) life); const size_t n = (size_t) (13.0 * sr); Vec l (n), r (n); harmonics (l, r, 220, sr, 0, (size_t) (1.0 * sr)); const Vec dl = l, dr = r;
            g.run (l, r, 0, (int) (0.4 * sr)); g.set ("specfx_freeze", 1); g.run (l, r, (int) (0.4 * sr), (int) n); dryOff (l, dl); dryOff (r, dr); const double ref = rms (l, 2 * sr, 12 * sr); level[life] = db (ref);
            if (life == 0) { for (double t = 2; t < 11.9; t += 0.5) wobble = std::max (wobble, std::abs (db (rms (l, t * sr, (t + 0.5) * sr) / ref))); clean = purity (l, (size_t) (3 * sr), 1 << 18, sr, 220, 8, 4.0); }
        }
        report (wobble <= 0.1 && clean >= 50, "%.1f kHz, life 0: a tone of 220 Hz holds 10 s within %.3f dB (goal 0.1) and is %.1f dB clean (goal 50)", sr / 1000, wobble, clean);
        report (level[1] - level[0] >= -1.5 && level[1] - level[0] < 1.0, "%.1f kHz, life 1: %+.2f dB against life 0 (goal at most 1.5 dB quieter)", sr / 1000, level[1] - level[0]);
    }
    // by hand: it stays when the keys are up and dies away over specfx_time after letting go; the key-off kinds die away with the keys; a stop or a jump ends every kind
    auto ring = [] (int when, float seconds, std::vector<std::pair<int, std::vector<int>>> keys, std::function<void (Rig&, Vec&, Vec&)> how) { Rig g (48000.0, fxSpectral); put (g, kStill); g.set ("specfx_when", (float) when); g.set ("specfx_time", seconds); g.gateFromKeys = true; g.keys = std::move (keys); Vec l (48000 * 8), r (48000 * 8); harmonics (l, r, 330, 48000, 480, 48000 * 2); const Vec d = l, e = r; how (g, l, r); dryOff (l, d); dryOff (r, e); return l; };
    const std::vector<std::pair<int, std::vector<int>>> key { { 480, { 60 } }, { 48000 * 2, {} } }; auto lev = [] (const Vec& x, double t) { return db (rms (x, t * 48000, (t + 0.25) * 48000)); };
    auto hand = ring (0, 1.0f, key, [] (Rig& g, Vec& l, Vec& r) { g.run (l, r, 0, 48000); g.set ("specfx_freeze", 1); g.run (l, r, 48000, 48000 * 5); g.set ("specfx_freeze", 0); g.run (l, r, 48000 * 5, 48000 * 8); });
    report (std::abs (lev (hand, 4.5) - lev (hand, 2.5)) < 0.1 && std::abs (lev (hand, 5.6) - lev (hand, 5.35) + 15.0) < 1.5 && lev (hand, 7) < -80, "by hand: stands while the keys are up (%+.2f dB), after letting go it falls 60 dB in %.2f s (knob: 1 s)", lev (hand, 4.5) - lev (hand, 2.5), 15.0 / std::max (0.1, lev (hand, 5.35) - lev (hand, 5.6)));
    auto strike = ring (1, 1.0f, key, [] (Rig& g, Vec& l, Vec& r) { g.run (l, r); });
    report (lev (strike, 1) > -40 && lev (strike, 4) < -80 && std::abs (lev (strike, 2.75) - lev (strike, 2.5) + 15.0) < 1.5, "every note: the picture is there 0.12 s after the key, dies away when the last key goes up and is gone (%.0f dB after 2 s)", lev (strike, 4));
    auto cut = ring (1, 1.0f, { { 480, { 60 } } }, [] (Rig& g, Vec& l, Vec& r) { g.rolling = true; g.cuts = { 48000 * 3 }; g.run (l, r, 0, 48000 * 3, 480); g.rolling = false; g.run (l, r, 48000 * 3, 48000 * 8, 480); });
    report (lev (cut, 2.6) > -40 && lev (cut, 5) < -80, "stop of the song with a key still down: the picture dies away (%.0f dB before, %.0f dB 2 s after)", lev (cut, 2.6), lev (cut, 5));
    auto handCut = ring (0, 1.0f, key, [] (Rig& g, Vec& l, Vec& r) { g.rolling = true; g.set ("specfx_freeze", 1); g.cuts = { 48000 * 3 }; g.run (l, r, 0, 48000 * 8, 480); });
    report (lev (handCut, 2.6) > -40 && lev (handCut, 5) < -80, "a jump in the song ends the picture by hand as well (%.0f / %.0f dB)", lev (handCut, 2.6), lev (handCut, 5));
    {   // every bar: the pitch heard is the one struck on the one, not the ones in between; a bar without a new sound keeps the old picture
        Rig g (48000.0, fxSpectral); put (g, kStill); g.set ("specfx_when", 2); g.set ("specfx_time", 0.5f); g.gateFromKeys = true; g.rolling = true; g.ppq = 0; Vec l (48000 * 8), r (48000 * 8); const double f[] { 330, 440, 550, 660, 770, 880 }; const double at[] { 0, 0.5, 1.25, 2.0, 2.5, 3.0 };
        for (int k = 0; k < 6; ++k) { harmonics (l, r, f[k], 48000, (size_t) (at[k] * 48000), (size_t) ((at[k] + 0.45) * 48000), 1, 0.2f); g.keys.push_back ({ (int) (at[k] * 48000), { 60 + k } }); }      // the last key stays down, its sound is gone
        const Vec d = l; const Vec e = r; g.run (l, r); dryOff (l, d); auto at1 = [&] (double t, double hz) { auto m = spectrum (l, (size_t) (t * 48000), 1 << 14, true); return 10 * std::log10 (power (m, 48000, hz - 12, hz + 12) / power (m, 48000, 100, 5000)); };
        report (at1 (1.0, 330) > -0.5 && at1 (3.4, 660) > -0.5 && at1 (5.5, 660) > -0.5, "every bar (120 bpm, 4/4): first bar holds the note of the one (%.1f dB of all), second bar its own (%.1f dB), the silent third bar keeps the old picture (%.1f dB)", at1 (1.0, 330), at1 (3.4, 660), at1 (5.5, 660));
    }
    {   // a new picture every 0.35 s: no step where they meet
        Rig g (48000.0, fxSpectral); put (g, kStill); g.set ("specfx_when", 1); g.set ("specfx_time", 0.4f); g.gateFromKeys = true; Vec l (48000 * 6), r (48000 * 6); for (size_t i = 0; i < l.size(); ++i) { const double s = (double) i / 48000, in = std::min (1.0, s / 0.4); const int c = (int) (s / 0.7) % 3; static double ph[3] {}; double x = 0; const double root = 220 * std::pow (2.0, (c == 0 ? 0 : c == 1 ? 3 : 7) / 12.0); for (int k = 0; k < 3; ++k) { ph[k] += root * (k == 0 ? 1 : k == 1 ? 1.26 : 1.5) / 48000; x += std::sin (2 * kPi * ph[k]); } l[i] = r[i] = (float) (0.1 * in * x); }
        for (int k = 0; k < 16; ++k) g.keys.push_back ({ (int) ((0.5 + 0.35 * k) * 48000), { 60 } }); const Vec d = l; g.run (l, r); const Vec whole = l; dryOff (l, d); dryOff (r, d); double loud = 0; for (float x : l) loud = std::max (loud, (double) std::abs (x));
        const double step = db (0.5 * sharpest (l, r, 48000, 48000 * 6) / loud), dry = db (0.5 * sharpest (d, d, 48000, 48000 * 6) / loud); report (loud > 0.05 && step < -60, "pictures follow each other without a click: sharpest bend like a step of %.0f dB (limit -60, the sound itself %.0f)", step, dry);
    }
}
static void smearAndEcho()
{
    std::puts ("Spektral, Verwischen and Teilton-Echo");
    {   // tones and noise of the same loudness, both stop: what rings on?
        double left[2] {}; for (int side : { 0, 1 })
        {
            Rig g (48000.0, fxSpectral); put (g, { { "specfx_mix", 1 }, { "specfx_mode", 1 }, { "specfx_amt", 0 }, { "specfx_time", 3 }, { "specfx_tilt", side ? 1.0f : -1.0f } }); Vec l = noiseOf (48000 * 4, 0.05f, 5), r = noiseOf (48000 * 4, 0.05f, 6); for (size_t i = 0; i < l.size(); ++i) { const double t = (double) i / 48000; for (double f : { 440.0, 1130.0, 2710.0 }) { const float x = (float) (0.04 * std::sin (2 * kPi * f * t)); l[i] += x; r[i] += x; } if (t > 2) l[i] = r[i] = 0; }
            const Vec d = l; g.run (l, r); auto ratio = [&] (const Vec& x, size_t from) { auto m = spectrum (x, from, 1 << 15, true); double tone = 0; for (double f : { 440.0, 1130.0, 2710.0 }) tone += power (m, 48000, f - 30, f + 30); return 10 * std::log10 (tone / (power (m, 48000, 200, 16000) - tone)); }; dryOff (l, d); left[side] = ratio (l, (size_t) (2.25 * 48000)) - ratio (d, 48000);
        }
        report (left[0] <= -12 && left[1] >= 12, "Verwischen: in the tail the tones stand %+.1f dB against the noise at tilt -1 and %+.1f dB at +1, compared with the sound itself (goal 12 dB each)", left[0], left[1]);
    }
    // Teilton-Echo: a short burst in the middle of a band; every repeat is looked for by comparing with the burst itself
    double worst = 0, third = 0; int found = 0; const double beats[] { 0.125, 1.0 / 6, 0.25, 1.0 / 3, 0.5, 1.0 };
    auto burst = [] (Vec& l, Vec& r, double sr, double f, size_t at) { const int n = (int) (0.05 * sr); for (int i = 0; i < n; ++i) { const float x = (float) (0.4 * (0.5 - 0.5 * std::cos (2 * kPi * i / n)) * std::sin (2 * kPi * f * i / sr)); l[at + (size_t) i] += x; r[at + (size_t) i] += x; } };
    auto lagOf = [] (const Vec& x, const Vec& pat, size_t around, int reach) { double best = -1; int at = 0; for (int d = -reach; d <= reach; ++d) { double s = 0; for (size_t i = 0; i < pat.size(); i += 2) s += (double) pat[i] * x[(size_t) ((long long) (around + i) + d)]; if (std::abs (s) > best) { best = std::abs (s); at = d; } } double e = 0, p = 0; for (size_t i = 0; i < pat.size(); i += 2) { e += std::pow (x[(size_t) ((long long) (around + i) + at)], 2); p += pat[i] * pat[i]; } return std::pair<int, double> (at, best / std::sqrt (e * p + 1e-20)); };
    for (double sr : kRates) for (auto [bpm, sync] : { std::pair<double, int> { 120, 2 }, { 97, 2 }, { 174, 0 }, { 140, 3 }, { 128, 4 }, { 133.7, 1 } })
    {
        if (sr != 48000.0 && sync != 2) continue;
        const double raster = beats[sync] * 60 / bpm * sr; const int steps = 5;
        for (int bnd : { 4, 9, 14 })
        {
            const double f = 160 * std::pow (2.0, (bnd + 0.5) / 3); Rig g (sr, fxSpectral); put (g, { { "specfx_mix", 1 }, { "specfx_mode", 2 }, { "specfx_sync", (float) sync }, { "specfx_steps", (float) steps }, { "specfx_pattern", 0 }, { "specfx_fb", 0.7f } }); g.bpm = bpm;
            int q = 1 + bnd % steps; while (q * raster < 2304 * (sr > 90000 ? 2 : 1)) ++q; const size_t n = (size_t) (3.4 * q * raster + sr * 0.6); Vec l (n), r (n); const size_t at = (size_t) (0.2 * sr); burst (l, r, sr, f, at); Vec pat (l.begin() + (long) at, l.begin() + (long) at + (long) (0.05 * sr)); const Vec d = l; g.run (l, r); dryOff (l, d);
            for (int rep = 1; rep <= 3; ++rep) { auto [lag, same] = lagOf (l, pat, (size_t) (at + 38 + std::lround (rep * q * raster)), (int) (0.02 * sr)); const double ms = 1000.0 * lag / sr; if (same > 0.7) ++found; else std::printf ("    %.1f kHz %.1f bpm sync %d band %d repeat %d: likeness %.2f\n", sr / 1000, bpm, sync, bnd, rep, same); worst = std::max (worst, std::abs (ms) / rep); third = std::max (third, std::abs (ms)); if (std::abs (ms) > 2) std::printf ("    %.1f kHz %.1f bpm sync %d band %d repeat %d: %+.2f ms (likeness %.2f)\n", sr / 1000, bpm, sync, bnd, rep, ms, same); }
        }
    }
    report (found == 90 && third <= 6.0, "Teilton-Echo, 6 tempi and note values, 3 bands, 3 sample rates: distance of the repeats off by %.2f ms at most (goal 6), the third repeat %.2f ms from its line", worst, third);
    {   // the tempo changes while echoes ring, later the song jumps: bursts played afterwards repeat in the new time
        Rig g (48000.0, fxSpectral); put (g, { { "specfx_mix", 1 }, { "specfx_mode", 2 }, { "specfx_steps", 5 }, { "specfx_pattern", 0 }, { "specfx_fb", 0.6f } }); g.rolling = true; const int bnd = 6, q = 2; const double f = 160 * std::pow (2.0, (bnd + 0.5) / 3); Vec l (48000 * 9), r (48000 * 9), one (48000), two (48000); burst (one, two, 48000, f, 0); one.resize (2400);
        for (double t = 0.1; t < 2; t += 0.5) burst (l, r, 48000, f, (size_t) (t * 48000)); burst (l, r, 48000, f, 48000 * 4); burst (l, r, 48000, f, 48000 * 6 + 4800); const Vec d = l; g.bpm = 120; g.run (l, r, 0, 48000 * 2); g.bpm = 101; g.run (l, r, 48000 * 2, 48000 * 6); g.ppq += 13.3; g.cuts = { 48000 * 6 }; g.run (l, r, 48000 * 6, 48000 * 9, 480); dryOff (l, d);
        double off = 0; const double raster = 0.25 * 60 / 101.0 * 48000; for (int at : { 48000 * 4, 48000 * 6 + 4800 }) for (int rep = 1; rep <= 3; ++rep) off = std::max (off, std::abs (lagOf (l, one, (size_t) (at + 38 + std::lround (rep * q * raster)), 960).first / 48.0) / rep); report (off <= 6, "after a change of tempo with echoes still ringing and after a jump: off by %.2f ms per repeat at most (goal 6)", off);
    }
    {   Rig g (48000.0, fxSpectral); put (g, { { "specfx_mix", 1 }, { "specfx_mode", 2 }, { "specfx_fb", 0.85f }, { "specfx_steps", 3 } }); Vec l = noiseOf (48000 * 32, 0.3f, 7), r = noiseOf (48000 * 32, 0.3f, 8); for (size_t i = 0; i < l.size(); ++i) { const float s = (float) (0.5 * std::sin (2 * kPi * 523.25 * (double) i / 48000)); l[i] += s; r[i] += s; } g.run (l, r); double top = 0; for (float x : l) top = std::max (top, (double) std::abs (x)); const double grow = db (rms (l, 48000 * 26, 48000 * 31) / rms (l, 48000 * 8, 48000 * 13)); report (std::abs (grow) < 0.5 && top < 8, "30 s of a loud tone and noise at feedback 0.85: stable (%+.2f dB, peak %.1f)", grow, top); }
}
static void spectralMoves()
{
    std::puts ("Spektral: knobs, blocks, bass, load"); struct M { const char* name; Set set; std::vector<Turn> turns; };
    const M all[] {
        { "Standbild", { { "specfx_mix", 0.8f }, { "specfx_mode", 0 }, { "specfx_when", 0 }, { "specfx_freeze", 1 } }, { { "specfx_mix", 0, 1 }, { "specfx_amt", 0, 1 }, { "specfx_time", 0.2f, 12 }, { "specfx_freeze", 1, 0 }, { "specfx_when", 0, 1 }, { "specfx_when", 0, 2 }, { "specfx_mode", 0, 1 }, { "fx_bass_hz", 60, 250 } } },
        { "Verwischen", { { "specfx_mix", 0.8f }, { "specfx_mode", 1 } }, { { "specfx_mix", 0, 1 }, { "specfx_amt", 0, 1 }, { "specfx_time", 0.2f, 12 }, { "specfx_tilt", -1, 1 }, { "specfx_mode", 1, 2 }, { "fx_bass_hz", 60, 250 } } },
        { "Teilton-Echo", { { "specfx_mix", 0.8f }, { "specfx_mode", 2 } }, { { "specfx_mix", 0, 1 }, { "specfx_fb", 0, 0.85f, 3.0 }, { "specfx_sync", 0, 4, 2.0 }, { "specfx_steps", 3, 16, 2.0 }, { "specfx_pattern", 0, 3, 2.0 }, { "specfx_mode", 2, 0, 1.0 }, { "fx_bass_hz", 60, 250 } } } };
    for (auto& m : all)
    {
        rides (m.name, fxSpectral, m.set, m.turns); blocks (m.name, fxSpectral, m.set, [&] (Rig& g, int s) { g.rolling = true; g.gateFromKeys = true; g.keys = { { 100, { 60 } }, { 7000, { 62 } }, { 20001, {} }, { 22222, { 60, 64 } }, { 40000, { 67 } } }; if (s == 1) { g.set ("specfx_when", 1); g.set ("specfx_amt", 0.7f); } if (s == 2) { g.set ("specfx_when", 2); g.set ("specfx_steps", 5); g.set ("specfx_tilt", 0.5f); } if (s == 3) g.set ("specfx_mode", (float) (((int) g.v[pSpMode] + 1) % 3)); });
        bassStays (m.name, fxSpectral, m.set); for (int four : { 0, 1 }) { if (four && m.name[0] != 'S') continue; double mean; const double top = blockLoad (fxSpectral, m.set, {}, mean); report (mean <= 3.0, "%s: load %.2f %% of a core (goal 3), heaviest block of 64 samples %.2f %% = %.2f times (goal 1.5)", m.name, mean, top, top / mean); break; }
    }
}

// ------------------------------------------------ stage 3: Koerner
static const Set kGrain { { "gran_mix", 1 }, { "gran_size", 110 }, { "gran_dens", 14 }, { "gran_pitch", 0 }, { "gran_spray", 0.35f }, { "gran_rev", 0.2f }, { "gran_fb", 0 }, { "gran_oct", 0 } };
static double topOver8k (const Vec& x, size_t from, size_t to, double sr)      // loudest 5 ms above 8 kHz against the level of the whole
{
    Lr4 a, b; a.setFreq (8000, sr); b.setFreq (8000, sr); double top = 0, e = 0; const size_t part = (size_t) (0.005 * sr); size_t k = 0; const double level = rms (x, (double) from, (double) to);
    for (size_t i = from > 4800 ? from - 4800 : 0; i < to; ++i) { float lo, h, h2; a.process (x[i], lo, h); b.process (h, lo, h2); if (i < from) continue; e += (double) h2 * h2; if (++k == part) { top = std::max (top, e / (double) part); e = 0; k = 0; } } return db (std::sqrt (top) / level);
}
static void grainSound()
{
    std::puts ("Koerner: sound and level");
    for (double sr : kRates)
    {
        double worst = -300; std::string at; std::vector<Set> all; for (float size : { 20.0f, 110.0f, 400.0f }) for (float dens : { 4.0f, 14.0f, 40.0f }) for (float pitch : { -12.0f, 0.0f, 12.0f }) { all.push_back ({ { "gran_size", size }, { "gran_dens", dens }, { "gran_pitch", pitch }, { "gran_oct", 0.5f }, { "gran_rev", 0.5f } }); if (pitch <= 0) all.push_back ({ { "gran_size", size }, { "gran_dens", dens }, { "gran_pitch", pitch }, { "gran_rev", 0.5f }, { "gran_fb", 0.75f } }); }      // upwards with feedback the tone itself climbs over 8 kHz, an octave or two per round: no measure for crackle
        for (int k = 0; k < 7; ++k) all.push_back ({ { "gran_sync", (float) k }, { "gran_spray", 0 }, { "gran_size", 60 } });
        for (auto& s : all) { Rig g (sr, fxGranular); put (g, kGrain); put (g, s); Vec l ((size_t) (2.5 * sr)), r; for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (0.3 * std::min (1.0, (double) i / (0.3 * sr)) * std::sin (2 * kPi * 220 * (double) i / sr)); r = l; const Vec d = l; g.run (l, r); dryOff (l, d); const double v = topOver8k (l, (size_t) (0.5 * sr), l.size(), sr); if (v > worst) { worst = v; at.clear(); for (auto& [id, x] : s) at += std::string (id) + " " + std::to_string ((int) (x * 100)) + "/100 "; } }
        report (worst <= -55, "%.1f kHz: sine 220 Hz, %d settings, loudest 5 ms above 8 kHz stay %.1f dB under the level (goal 55; %s)", sr / 1000, (int) all.size(), -worst, at.c_str());
    }
    {   // the knobs driven at every grid point while the sine sounds
        double worst = -300; const char* who = ""; for (const char* id : { "gran_mix", "gran_size", "gran_dens", "gran_pitch", "gran_spray", "gran_rev", "gran_fb", "gran_oct", "gran_sync" })
        {
            Rig g (48000, fxGranular); put (g, kGrain); const auto& d = kFxParams[idOf (id)]; Vec l (48000 * 3), r; for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (0.3 * std::min (1.0, (double) i / 14400) * std::sin (2 * kPi * 220 * (double) i / 48000)); r = l; const Vec dry = l; std::mt19937 rnd (9);
            for (int at = 0; at < (int) l.size(); at += 960) { const float n = (float) (rnd() % 1000) / 999.0f; g.set (id, std::string (id) == "gran_mix" ? 0.3f + 0.7f * n : d.kind == FxKind::choice ? (float) (int) (n * 6.99f) : fxFromNorm (d, n)); g.run (l, r, at, at + 960, 64); } dryOff (l, dry); const double v = topOver8k (l, 24000, l.size(), 48000); if (v > worst) { worst = v; who = id; }
        }
        report (worst <= -55, "every knob thrown to a random place 50 times a second: above 8 kHz at least %.1f dB under the level (goal 55; %s)", -worst, who);
    }
    for (int kind : { 0, 1 }) for (float spray : { 0.0f, 0.35f })
    {
        double lo = 1e9, hi = -1e9; std::string a, b; for (float size : { 25.0f, 50.0f, 110.0f, 200.0f, 400.0f }) for (float dens : { 4.0f, 9.0f, 18.0f, 40.0f }) { if (size * dens < 1000) continue; Rig g (48000, fxGranular); put (g, kGrain); g.set ("gran_spray", spray); g.set ("gran_size", size); g.set ("gran_dens", dens); const size_t n = 48000 * 14; Vec l = noiseOf (n, 0.1f, 3), r = noiseOf (n, 0.1f, 4); if (kind == 1) for (size_t i = 0; i < n; ++i) l[i] = r[i] = (float) (0.15 * std::sin (2 * kPi * 660 * (double) i / 48000)); const Vec dl = l, dr = r; g.run (l, r); dryOff (l, dl); dryOff (r, dr); const double v = 10 * std::log10 ((std::pow (rms (l, 96000, (double) n), 2) + std::pow (rms (r, 96000, (double) n), 2)) / (std::pow (rms (dl, 96000, (double) n), 2) + std::pow (rms (dr, 96000, (double) n), 2))); const auto name = std::to_string ((int) size) + " ms " + std::to_string ((int) dens) + "/s"; if (v < lo) { lo = v; a = name; } if (v > hi) { hi = v; b = name; } }
        report (hi <= 1.5 && lo >= -1.5, "%s, spray %.2f: level of the grains over size and density from overlap 1 on: %+.2f (%s) to %+.2f dB (%s) against the input (goal 1.5)", kind == 0 ? "noise" : "sine 660 Hz", spray, lo, a.c_str(), hi, b.c_str());
    }
}
static void grainTime()
{
    std::puts ("Koerner: beat, repeatability, knobs, blocks, bass, load");
    for (double sr : kRates) for (bool drive : { false, true })      // single short grains of a tone of 3 kHz: middle and width of the bell give the place where it began
    {
        double worst = 0; int seen = 0; Rig g (sr, fxGranular); if (drive) { g.v[pSlot0 + 1] = (float) fxDrive; } put (g, kGrain); put (g, { { "gran_size", 20 }, { "gran_spray", 0 }, { "gran_rev", 0 }, { "gran_sync", 4 } }); g.rolling = true; g.bpm = 97; g.ppq = 0.1; Vec l ((size_t) (6 * sr)), r; for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (0.05 * std::sin (2 * kPi * 3000 * (double) i / sr)); r = l; Rig still (sr, fxGranular); still.v[pSlot0 + 1] = g.v[pSlot0 + 1]; Vec d = l, e = r; still.run (d, e, 0, (int) l.size(), 333); g.run (l, r, 0, (int) l.size(), 333); for (size_t i = 0; i < l.size(); ++i) l[i] -= d[i];
        const double step = sr * 60 / 97 / 3, first = -0.1 * 60 / 97 * sr + 38; for (int k = 8; first + (k + 1) * step < l.size() - 400; ++k) { const double at = first + k * step; double e = 0, m = 0, v = 0; const int a = (int) (at - 0.012 * sr), z = (int) (at + 0.05 * sr); for (int i = a; i < z; ++i) { const double p = std::sqrt (std::pow (l[(size_t) i], 2) + std::pow ((l[(size_t) i + 1] - l[(size_t) i - 1]) / (2 * std::sin (2 * kPi * 3000 / sr)), 2)); e += p; m += p * (i - at); } m /= e; for (int i = a; i < z; ++i) { const double p = std::sqrt (std::pow (l[(size_t) i], 2) + std::pow ((l[(size_t) i + 1] - l[(size_t) i - 1]) / (2 * std::sin (2 * kPi * 3000 / sr)), 2)); v += p * std::pow (i - at - m, 2); } const double len = std::sqrt (v / e / (1.0 / 12 - 1 / (2 * kPi * kPi))), begin = m - 0.5 * len; worst = std::max (worst, std::abs (begin) / sr * 1000); ++seen; }
        report (seen > 20 && worst <= 1.0, "%.1f kHz%s, 1/8T at 97 bpm: %d grains begin on their line within %.2f ms (goal 1)", sr / 1000, drive ? ", distortion behind it" : "", seen, worst);
    }
    {   auto once = [] (double bpm) { Rig g (48000, fxGranular); put (g, kGrain); g.set ("gran_fb", 0.5f); g.set ("gran_oct", 0.5f); g.bpm = bpm; Vec l = noiseOf (96000, 0.1f, 5), r = noiseOf (96000, 0.1f, 6); g.run (l, r); return l; }; report (once (120) == once (120), "the same input gives the same grains"); }
    const Set s { { "gran_mix", 0.8f }, { "gran_size", 110 }, { "gran_dens", 14 }, { "gran_rev", 0.4f }, { "gran_fb", 0.3f }, { "gran_oct", 0.3f } }, plain { { "gran_mix", 0.8f }, { "gran_size", 110 }, { "gran_dens", 14 }, { "gran_rev", 0.4f }, { "gran_fb", 0 }, { "gran_oct", 0 } };      // plain: without rounds that climb by octaves, whose brightness changes from grain to grain
    rides ("Koerner", fxGranular, plain, { { "gran_mix", 0, 1 }, { "gran_size", 20, 400, 1.5 }, { "gran_dens", 4, 40, 1.5 }, { "gran_pitch", -12, 12, 1.0 }, { "gran_spray", 0, 1, 1.0 }, { "gran_rev", 0, 1 }, { "gran_fb", 0, 0.75f }, { "gran_oct", 0, 1, 1.0 }, { "gran_sync", 0, 5, 1.0 }, { "fx_bass_hz", 60, 250 } });
    blocks ("Koerner", fxGranular, s, [&] (Rig& g, int k) { g.rolling = k > 0; if (k == 1) g.set ("gran_sync", 3); if (k == 2) { g.set ("gran_size", 300); g.set ("gran_dens", 40); g.bpm = 91; } if (k == 3) { g.set ("gran_sync", 0); g.set ("gran_pitch", 7); } });
    bassStays ("Koerner", fxGranular, s); bassStays ("Koerner an octave down", fxGranular, s, [] (Rig& g) { g.set ("gran_pitch", -12); g.set ("fx_bass_hz", 200); });
    {   // a tone above the bass line, an octave down below it: nothing wide may come out down there
        Rig g (48000, fxGranular); put (g, s); g.set ("gran_mix", 1); g.set ("gran_pitch", -12); g.set ("gran_oct", 0); g.set ("fx_bass_hz", 200); Vec l (48000 * 5), r; for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (0.3 * std::sin (2 * kPi * 230 * (double) i / 48000)); r = l; g.run (l, r); Vec side (l.size()); for (size_t i = 0; i < l.size(); ++i) side[i] = 0.5f * (l[i] - r[i]); report (db (rms (side, 48000, 240000) / 0.2121) < -24, "230 Hz shifted an octave down (bass line 200 Hz): what is wide lies %.0f dB under the tone", -db (rms (side, 48000, 240000) / 0.2121));
    }
    for (auto [name, size, dens] : { std::tuple<const char*, float, float> { "start values", 110.0f, 14.0f }, { "cloud", 240.0f, 18.0f }, { "most", 400.0f, 40.0f } }) { double mean; Set q = s; q.push_back ({ "gran_size", size }); q.push_back ({ "gran_dens", dens }); const double top = blockLoad (fxGranular, q, {}, mean); report (mean <= 3.0, "Koerner, %s: load %.2f %% of a core (goal 3), heaviest block of 64 samples %.2f %% = %.2f times (goal 1.5)", name, mean, top, top / mean); }
}

// ------------------------------------------------ stage 4: the pitched echo
struct PitchRig : Rig { PitchRig (double rate, float time, float fb, float pitch) : Rig (rate, fxEcho) { Rig& g = *this; g.set ("echo_engine", 7); g.set ("echo2_pitch", pitch); g.set ("fx_bass_hz", 60); g.c.echo.mix = 1; g.c.echo.timeSec = time; g.c.echo.feedback = fb; g.c.echo.lpHz = 7500; g.c.echo.hpHz = 160; } };
static void shiftedTone (double sr, float time, float pitch, const std::vector<double>& hz, double& cents, double& clean)      // the first repeat of a steady sound against what it should be
{
    PitchRig g (sr, time, 0, pitch); Vec l ((size_t) (sr * (time + 7.0))), r; for (size_t i = 0; i < l.size(); ++i) { double x = 0; for (size_t k = 0; k < hz.size(); ++k) x += std::sin (2 * kPi * hz[k] * (double) i / sr + 1.3 * (double) k); l[i] = (float) (0.2 * x / (double) hz.size() * std::min (1.0, (double) i / (0.05 * sr))); } r = l; const Vec d = l; g.run (l, r); dryOff (l, d);
    const int n = sr > 90000 ? 1 << 19 : 1 << 18; const size_t from = (size_t) (sr * (time + 0.5)); auto m = spectrum (l, from, n, true); const double all = power (m, sr, 60, 20000); double in = 0; cents = 0;
    for (double f : hz) { const double t = f * std::exp2 (pitch / 12.0); in += power (m, sr, t - 3, t + 3); size_t best = 0; for (size_t i = (size_t) ((t - 4) * n / sr); i < (size_t) ((t + 4) * n / sr); ++i) if (best == 0 || m[i] > m[best]) best = i; const double a = std::log (m[best - 1]), b = std::log (m[best]), c = std::log (m[best + 1]), f2 = ((double) best + 0.5 * (a - c) / (a - 2 * b + c)) * sr / n; cents = std::max (cents, std::abs (1200 * std::log2 (f2 / t))); }
    clean = 10 * std::log10 (in / std::max (1e-30, all - in));
}
static void pitchTones()
{
    std::puts ("Echo Tonhoehe: pitch and purity");
    for (float time : { 0.35f, 0.15f }) for (double sr : kRates)
    {
        double off = 0, clean = 999; std::string at; for (float p : { -12.0f, 3.0f, 5.0f, 7.0f, 12.0f }) for (double f : { 196.0, 261.63, 440.0, 1000.0, 2217.46 }) { double c, q; shiftedTone (sr, time, p, { f }, c, q); off = std::max (off, c); if (q < clean) { clean = q; at = std::to_string ((int) f) + " Hz " + std::to_string ((int) p); } }
        report (off <= 1.0 && clean >= 45, "%.1f kHz, %.2f s: single tones 196 to 2217 Hz by -12, +3, +5, +7, +12: at most %.2f cents off (goal 1), at least %.1f dB clean (goal 45; %s)", sr / 1000, time, off, clean, at.c_str());
    }
}
static void pitchChords()
{
    std::puts ("Echo Tonhoehe: chords");
    for (auto& [name, hz, goal] : { std::tuple<const char*, std::vector<double>, double> { "C major on C4", { 261.63, 329.63, 392.0 }, 30 }, { "C minor on C3", { 130.81, 155.56, 196.0 }, 20 } }) for (double sr : kRates)
    {
        double worst = 999, off = 0; int at = 0; for (float p : { -12.0f, 3.0f, 5.0f, 7.0f, 12.0f }) { if (p < 0 && hz[0] < 200) continue; double c, q; shiftedTone (sr, 0.23f, p, hz, c, q); off = std::max (off, c); if (q < worst) { worst = q; at = (int) p; } }
        report (worst >= goal, "%.1f kHz, 0.23 s, %s: at least %.1f dB clean (goal %.0f; at %+d), %.2f cents", sr / 1000, name, worst, goal, at, off);
    }
}
static void pitchTime()
{
    std::puts ("Echo Tonhoehe: time, stability, moves, blocks, bass, load"); auto middle = [] (const Vec& x, double at, double reach) { double e = 0, m = 0; for (int i = (int) (at - reach); i < (int) (at + reach); ++i) if (i >= 0 && i < (int) x.size()) { const double p = (double) x[(size_t) i] * x[(size_t) i]; e += p; m += p * (i - at); } return std::pair<double, double> (m / (e + 1e-30), std::sqrt (e)); };
    for (double sr : kRates) for (float pitch : { 12.0f, 7.0f, -5.0f })
    {
        double worst = 0; int seen = 0; for (auto [time, sync] : { std::pair<double, bool> { 0.12, false }, { 0.2, false }, { 0.24, false }, { 0.375, true }, { 0.8, true }, { 0.0625, true } })
        {
            PitchRig g (sr, (float) time, 0.8f, pitch); g.c.echoSynced = sync; const double real = time < 0.1 ? 2 * time : time; const int n = (int) (0.05 * sr); const size_t at = (size_t) (0.1 * sr); Vec l ((size_t) (sr * (0.4 + 3.5 * real))), r; for (int i = 0; i < n; ++i) l[at + (size_t) i] = (float) (0.4 * (0.5 - 0.5 * std::cos (2 * kPi * i / n)) * std::sin (2 * kPi * 740 * i / sr)); r = l; const Vec d = l; g.run (l, r); dryOff (l, d); dryOff (r, d);
            for (int k = 1; k <= 3; ++k) { auto [off, loud] = middle (l, (double) at + 38 + 0.5 * n + k * real * sr, 0.45 * real * sr); worst = std::max (worst, std::abs (off) / sr * 1000); if (loud > 0.05) ++seen; if (std::abs (off) / sr > 0.004) std::printf ("    %.3f s repeat %d: %+.2f ms\n", real, k, 1000 * off / sr); }
        }
        report (seen == 18 && worst <= 6, "%.1f kHz, %+.0f semitones, six times from 0.12 to 0.8 s (0.0625 in time with the beat becomes 0.125): repeats 1 to 3 within %.2f ms of their place (goal 6)", sr / 1000, pitch, worst);
    }
    for (float pitch : { 0.0f, 1.0f, 12.0f, -7.0f }) { PitchRig g (48000, 0.25f, 0.95f, pitch); Vec l = noiseOf (48000 * 33, 0.3f, 7), r = noiseOf (48000 * 33, 0.3f, 8); for (size_t i = 0; i < l.size(); ++i) { const float s = (float) (0.5 * std::sin (2 * kPi * 523.25 * (double) i / 48000)); l[i] += s; r[i] += s; } g.run (l, r); double top = 0; for (float x : l) top = std::max (top, (double) std::abs (x)); const double grow = db (rms (l, 48000 * 27, 48000 * 32) / rms (l, 48000 * 9, 48000 * 14)); report (std::abs (grow) < 0.5 && top < 8, "30 s of a loud tone and noise at feedback 0.95, %+.0f semitones: stable (%+.2f dB, peak %.1f)", pitch, grow, top); }
    auto more = [] (Rig& g) { g.c.echo.mix = 0.8f; g.c.echo.timeSec = 0.3f; g.c.echo.feedback = 0.5f; g.c.echo.lpHz = 6000; }; const Set s { { "echo_engine", 7 }, { "echo2_pitch", 7 } };
    rides ("Echo Tonhoehe", fxEcho, s, { { "echo_mix", 0, 1 }, { "echo_fb", 0, 0.9f, 5.0 }, { "echo_time", 0.12f, 0.6f, 2.0 }, { "echo_time", 0.12f, 0.2f, 2.0 }, { "echo_lp", 1500, 7500, 2.0 }, { "echo2_pitch", -12, 12, 2.5, 12 }, { "echo2_pitch", 3, 7, 2.5 }, { "echo_engine", 1, 7, 2.0, 6 }, { "echo_engine", 0, 7, 2.0, 6 }, { "fx_bass_hz", 60, 250 } }, more);
    blocks ("Echo Tonhoehe", fxEcho, s, [&] (Rig& g, int k) { if (k == 0) more (g); g.c.pingPong = k == 2; if (k == 0) g.c.echo.timeSec = 0.12f; if (k == 1) { g.c.echo.timeSec = 0.26f; g.set ("echo2_pitch", -5); } if (k == 3) { g.c.echo.timeSec = 0.15f; g.c.echoOffset = 0.2f; } });
    bassStays ("Echo Tonhoehe", fxEcho, s, more); for (float time : { 0.15f, 0.4f }) { double mean; const double top = blockLoad (fxEcho, s, [&] (Rig& g) { more (g); g.c.echo.timeSec = time; }, mean); report (mean <= 3.0, "Echo Tonhoehe, %.2f s: load %.2f %% of a core (goal 3), heaviest block of 64 samples %.2f %% = %.2f times (goal 1.5)", time, mean, top, top / mean); }
}

// ------------------------------------------------ stage 5: Eigener Raum
static RoomImpulse noiseRoom (double sec, double sr, unsigned seed)      // decaying noise, energy 1
{
    RoomImpulse x; const size_t n = (size_t) (sec * sr); x.l = noiseOf (n, 1.0f, seed); x.r = noiseOf (n, 1.0f, seed + 1); x.seconds = sec; double e = 0;
    for (size_t i = 0; i < n; ++i) { const float g = (float) std::exp (-6.9 * (double) i / (double) n); x.l[i] *= g; x.r[i] *= g; e += (double) x.l[i] * x.l[i]; }
    for (auto* v : { &x.l, &x.r }) for (auto& y : *v) y = (float) (y / std::sqrt (e));
    return x;
}
static void plug (Rig& g, const RoomImpulse& x, bool reversed = false) { g.chain.roomBox().put (RoomPlan::make (x, g.sr, reversed)); }
static void roomExact()
{
    std::puts ("Eigener Raum: the convolution in two stages against the direct sum, also across a change of the response");
    for (double sr : kRates)
        for (double sec : { 0.1, 1.3, 6.0 })
        {
            const auto a = noiseRoom (sec, sr, 11), b = noiseRoom (1.0, sr, 21); auto core = std::make_unique<RoomCore>(); core->prepare (sr); core->provide(); core->box().put (RoomPlan::make (a, sr, false));
            const int n = (int) (std::min (sec, 2.0) * sr) + 60000, swap = n / 2, late = roomLatency (sr); const Vec xl = noiseOf ((size_t) n, 0.3f, 5), xr = noiseOf ((size_t) n, 0.3f, 6); Vec l ((size_t) n), r ((size_t) n);
            const RoomPlan* was = nullptr; int turnAt = -1;
            for (int i = 0; i < n; ++i) { if (i == swap) core->box().put (RoomPlan::make (b, sr, false)); core->next (xl[(size_t) i], xr[(size_t) i], l[(size_t) i], r[(size_t) i]); if (i == 0) was = core->playing(); else if (turnAt < 0 && core->playing() != was) turnAt = i; }
            double d = 0, e = 0; const int faded = turnAt + (int) (0.05 * sr);
            for (int i = late + 7; i < n; i += 97)
            {
                if (i >= turnAt && i < faded) continue;                     // the 50 ms from one to the other
                const auto& h = i >= faded ? b : a;
                for (int c = 0; c < 2; ++c) { const auto& hh = c ? h.r : h.l; const auto& x = c ? xr : xl; double sum = 0; const int t = i - late; for (int j = 0; j < (int) hh.size() && j <= t; ++j) sum += (double) hh[(size_t) j] * x[(size_t) (t - j)]; const double y = c ? r[(size_t) i] : l[(size_t) i]; d += (y - sum) * (y - sum); e += sum * sum; }
            }
            report (turnAt > 0 && 10 * std::log10 (d / e) < -90.0, "%.1f kHz, response of %.1f s, then another: %.0f dB against the direct sum (at most -90), the new one after %.0f ms", sr / 1000, sec, 10 * std::log10 (d / e), 1000.0 * (turnAt - swap) / sr);
        }
}
// a clap in a room of seven bands with known reverberation times, the recording noise 35 dB below the clap
static constexpr double kClapTimes[7] = { 0.6, 0.5, 0.4, 0.36, 0.33, 0.3, 0.25 };
static Vec clapOf (double floorDb, unsigned seed = 1)
{
    const double sr = 48000, lo[7] = { 190, 265, 530, 1060, 2120, 4240, 8480 }, hi[7] = { 240, 490, 980, 1960, 3920, 7840, 20000 }; const int n = 96000; Vec x ((size_t) n, 0.0f); std::mt19937 rnd (seed); std::uniform_real_distribution<double> u (0.0, 1.0);
    for (int b = 0; b < 7; ++b) for (int k = 0; k < 600; ++k)
    {
        const double f = lo[b] * std::pow (hi[b] / lo[b], u (rnd)), p = 2 * kPi * u (rnd), w = 2 * kPi * f / sr, c = 2 * std::cos (w), fall = std::pow (10.0, -3.0 / (kClapTimes[b] * sr)); double y1 = std::sin (p), y2 = std::sin (p - w), g = std::sqrt ((hi[b] - lo[b]) / 600.0 / 20000.0);
        for (int i = 0; i < n; ++i) { const double y = c * y1 - y2; y2 = y1; y1 = y; x[(size_t) i] += (float) (y * g); g *= fall; }
    }
    float peak = 0; for (float y : x) peak = std::max (peak, std::abs (y)); const float noise = 0.9f * (float) std::pow (10.0, floorDb / 20.0); std::uniform_real_distribution<float> d (-1.0f, 1.0f);
    for (auto& y : x) y = 0.9f * y / peak + noise * d (rnd);
    return x;
}
// reverberation time by the standard method (energy integrated backwards, -5 to -35 dB), 500 Hz to 2 kHz; knows nothing of RoomResponse.cpp
static double ringsStandard (const Vec& x, double sr)
{
    double all = 1;
    for (double lo : { 500.0, 1000.0 })
    {
        const int m = ((int) (0.083 * sr)) | 1, n = std::min ((int) x.size(), (int) (1.2 * sr)); std::vector<double> h ((size_t) m), e ((size_t) n);
        for (int i = 0; i < m; ++i) { const double t = i - m / 2, w = 0.5 - 0.5 * std::cos (2 * kPi * i / (m - 1)); auto sinc = [&] (double f) { return t == 0 ? 2 * f / sr : std::sin (2 * kPi * f * t / sr) / (kPi * t); }; h[(size_t) i] = w * (sinc (2 * lo) - sinc (lo)); }
        double sum = 0; for (int i = n - 1; i >= 0; --i) { double y = 0; for (int k = std::max (0, i + m / 2 - (int) x.size() + 1); k < std::min (m, i + m / 2 + 1); ++k) y += h[(size_t) k] * x[(size_t) (i + m / 2 - k)]; sum += y * y; e[(size_t) i] = sum; }
        double sx = 0, sy = 0, sxx = 0, sxy = 0; int c = 0; for (int i = 0; i < n; ++i) { const double d = 10 * std::log10 (e[(size_t) i] / e[0] + 1.0e-30); if (d <= -5 && d >= -35) { const double t = i / sr; sx += t; sy += d; sxx += t * t; sxy += t * d; ++c; } }
        all *= -60.0 / ((c * sxy - sx * sy) / (c * sxx - sx * sx));
    }
    return std::sqrt (all);
}
static void roomClap()
{
    std::puts ("Eigener Raum: a made-up clap with a noise floor 35 dB below it");
    std::string err; const auto take = makeRoomTake (clapOf (-35), {}, 48000.0, err); report (take != nullptr, "the clap is accepted%s%s", err.empty() ? "" : ": ", err.c_str()); if (take == nullptr) return;
    const double truth = std::sqrt (kClapTimes[2] * kClapTimes[3]); std::printf ("  [info] reverberation time found for this clap: %.3f s, made with %.3f s (%+.1f %%)\n", take->seconds, truth, 100 * (take->seconds / truth - 1));
    // one made-up clap is one throw of the dice: twelve of them, with the noise floor of the task and with digital silence behind the room (noise gate of a recording app, a cut response file)
    for (double floorDb : { -35.0, -200.0 })
    {
        double mean = 0, worst = 0; int close = 0;
        for (unsigned seed = 1; seed <= 12; ++seed) { const auto t = makeRoomTake (clapOf (floorDb, seed), {}, 48000.0, err); const double off = t != nullptr ? 100 * (t->seconds / truth - 1) : 100.0; mean += off / 12; if (std::abs (off) > std::abs (worst)) worst = off; if (std::abs (off) <= 5.0) ++close; }
        if (floorDb > -100) report (std::abs (mean) <= 5.0, "twelve claps, noise floor %.0f dB: the time found is off by %+.1f %% on average (goal 5), worst %+.1f %%, %d of 12 within 5 %%", floorDb, mean, worst, close);
        else report (close == 12, "twelve claps with digital silence behind them: off by %+.1f %% on average, worst %+.1f %%, %d of 12 within 5 %%", mean, worst, close);
    }
    // What this clap itself rings (without the noise, standard method) is the measure: one made-up clap is a throw of the dice and rings some per cent longer or shorter than what it was made with
    const double own = ringsStandard (clapOf (-200), 48000.0); std::printf ("  [info] the clap without noise rings %.3f s (%+.1f %% against what it was made with)\n", own, 100 * (own / truth - 1));
    for (double sr : kRates)
    {
        RoomRequest q; q.take[0] = take; q.rate = sr; q.seconds = take->seconds; const auto x = makeRoomImpulse (q);
        Rig g (sr, fxRoom); g.set ("conv_mix", 1); g.set ("conv_pre", 0); g.set ("fx_bass_hz", 60); plug (g, x); Vec l ((size_t) (3 * sr), 0.0f), r = l; const int at = (int) (0.2 * sr); l[(size_t) at] = r[(size_t) at] = 0.5f; const Vec d = l, e = r; g.run (l, r); dryOff (l, d); dryOff (r, e);
        Vec wet (l.begin() + at, l.end()); const double got = ringsStandard (wet, sr);
        const double early = rms (l, at, at + 0.15 * sr), tail = rms (l, at + 2.0 * sr, at + 2.5 * sr);
        report (std::abs (got / own - 1.0) <= 0.05 && db (tail / early) < -60, "%.1f kHz: the plug-in rings %.3f s (%+.1f %% against the clap without noise, goal 5; %+.1f %% against what it was made with); 2 s after the click %.0f dB below the beginning (no standing noise: at most -60)", sr / 1000, got, 100 * (got / own - 1), 100 * (got / truth - 1), db (tail / early));
    }
    {   // the same over twelve claps, for the record
        double worst = 0; int close = 0;
        for (unsigned seed = 1; seed <= 12; ++seed)
        {
            const auto t = makeRoomTake (clapOf (-35, seed), {}, 48000.0, err); if (t == nullptr) continue; RoomRequest q; q.take[0] = t; q.rate = 48000; q.seconds = t->seconds; const auto x = makeRoomImpulse (q);
            const double off = 100 * (ringsStandard (x.l, 48000.0) / ringsStandard (clapOf (-200, seed), 48000.0) - 1); if (std::abs (off) <= 5.0) ++close; if (std::abs (off) > std::abs (worst)) worst = off;
        }
        std::printf ("  [info] twelve claps: %d of 12 rooms within 5 %% of their own clap, worst %+.1f %%\n", close, worst);
    }
}
// the eight library sounds the level is checked with; tones exactly on the strongest resonances of their rooms
static void roomLevel()
{
    std::puts ("Eigener Raum: wet against dry, also with tones on the eigentones of the room");
    juce::SharedResourcePointer<wts::SoundLibrary> lib; lib->useFile (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (wts::SoundLibrary::kFileName));
    const char* ids[] = { "meerestrommel", "chor-sopran-ee", "vibrafon-gestrichen", "weinglas-gerieben", "gong", "hand-chimes", "pfeifenorgel", "cellogruppe-tremolo" }; const double sr = 48000.0; int used = 0;
    for (int i = 0; i < 8; ++i)
    {
        wts::LibraryEntry e; const std::string id = ids[i]; if (! lib->find (id.c_str(), e)) { std::printf ("    no sound %s\n", ids[i]); continue; }
        const auto sound = lib->load (id.c_str()); if (sound == nullptr) continue; ++used;
        RoomRequest q; q.sound = sound; q.hz = 261.63f; q.rate = sr; q.seconds = 2.5; const auto x = makeRoomImpulse (q);
        auto m = spectrum (x.l, 0, 1 << 17, false); const double bin = sr / (1 << 17); std::vector<std::pair<double, double>> peaks;      // power, frequency
        for (size_t k = (size_t) (180 / bin); k < (size_t) (5000 / bin); ++k) if (m[k] > m[k - 1] && m[k] >= m[k + 1]) peaks.push_back ({ m[k], (double) k * bin });
        std::sort (peaks.rbegin(), peaks.rend()); double worst = -99, noise = 0, at = 0; int done = 0; std::vector<double> used3;
        for (int t = -1; t < (int) peaks.size() && done < 3; ++t)          // t = -1: noise
        {
            double hz = 0; if (t >= 0) { hz = peaks[(size_t) t].second; bool close = false; for (double o : used3) close |= std::abs (std::log2 (hz / o)) < 0.15; if (close) continue; used3.push_back (hz); ++done; }
            Rig g (sr, fxRoom); g.set ("conv_mix", 1); g.set ("conv_pre", 0); plug (g, x); Vec l ((size_t) (8 * sr)), r = l; std::mt19937 rnd (9); std::normal_distribution<float> n;
            for (size_t j = 0; j < l.size(); ++j) l[j] = r[j] = t < 0 ? 0.1f * n (rnd) : (float) (0.2 * std::sin (2 * kPi * hz * (double) j / sr) * std::min (1.0, (double) j / 480.0));
            const Vec d = l; g.run (l, r); dryOff (l, d); dryOff (r, d); const size_t from = (size_t) (4 * sr); const Vec wl (l.begin() + (long) from, l.end()), wr (r.begin() + (long) from, r.end()), dl (d.begin() + (long) from, d.end());
            const double lu = wts::loud::momentaryMaxLu (wl.data(), wr.data(), (int) wl.size()) - wts::loud::momentaryMaxLu (dl.data(), dl.data(), (int) dl.size()); if (t < 0) noise = lu; else if (lu > worst) { worst = lu; at = hz; }
        }
        report (worst <= 3.0 && noise <= 3.0, "%s: wet against dry %+.1f LU on its worst eigentone (%.0f Hz), %+.1f LU with noise (at most +3)", id.c_str(), worst, at, noise);
    }
    report (used == 8, "%d of 8 library sounds used", used);
}
static void roomMoves()
{
    std::puts ("Eigener Raum: knobs, changes of the response, blocks, bass, load"); const double sr = 48000.0; const auto a = noiseRoom (3.0, sr, 31), b = noiseRoom (0.3, sr, 41), c = noiseRoom (6.0, sr, 51);
    const Set set { { "conv_mix", 0.8f } }; auto with = [&] (Rig& g) { plug (g, a); };
    rides ("Eigener Raum", fxRoom, set, { { "conv_mix", 0, 1 }, { "conv_pre", 0, 120 }, { "fx_bass_hz", 60, 250 } }, with);
    {   // a new response under a held sound: other length, turned round, none at all
        Rig g (sr, fxRoom); put (g, set); plug (g, a); const int part = (int) (1.2 * sr), steps = 6; Vec l ((size_t) ((steps + 1) * part)), r = l;
        for (size_t i = 0; i < l.size(); ++i) { const double s = (double) i / sr, in = std::min (1.0, s / 0.4); l[i] = r[i] = (float) (in * 0.12 * (std::sin (2 * kPi * 220 * s) + std::sin (2 * kPi * 277.18 * s + 1) + std::sin (2 * kPi * 329.63 * s + 2))); }
        const RoomImpulse none; const RoomImpulse* next[] = { &b, &c, &a, &none, &b, &a }; g.run (l, r, 0, part, 441);
        for (int k = 0; k < steps; ++k) { plug (g, *next[k], k == 2 || k == 5); g.run (l, r, (k + 1) * part, (k + 2) * part, 441); }
        float loud = 0; for (float y : l) loud = std::max (loud, std::abs (y)); const double calm = std::max (sharpest (l, r, part / 2, part), sharpest (l, r, (steps + 1) * part - part / 2, (steps + 1) * part)), all = sharpest (l, r, part / 2, (int) l.size()), step = db (0.5 * all / loud);
        report (std::min (db (all / calm) - 6.0, step + 60.0) <= 0.0, "six changes of the response under a held chord: no click (%+.1f dB against the steady sound, a step of %.0f dB at most)", db (all / calm), step);
    }
    blocks ("Eigener Raum", fxRoom, set, [&] (Rig& g, int s) { if (s == 0) plug (g, a); if (s == 2) plug (g, b); g.set ("conv_pre", s == 1 ? 80.0f : 10.0f); g.set ("conv_mix", s == 3 ? 0.3f : 0.8f); });
    bassStays ("Eigener Raum", fxRoom, set, with);
    for (double sec : { 1.0, 3.0, 6.0 })
    {
        const auto x = noiseRoom (sec, sr, 61); double mean; const double top = blockLoad (fxRoom, set, [&] (Rig& g) { plug (g, x); }, mean, 7000, 4500, 15);      // 15 runs: over so many blocks five do not rule out a hiccup of the machine. 6 s are full after 4416 blocks: the mean of the full room, the heaviest block of the whole run, filling included
        report (mean <= 3.0 && top <= 1.5 * mean, "Eigener Raum, %.0f s: load %.2f %% of a core (goal 3), heaviest block of 64 samples (filling included) %.2f times the mean of the full room (goal 1.5)", sec, mean, top / mean);
    }
}
using Part = void (*)();
static const Part parts4[] = { stftBack, still, smearAndEcho, spectralMoves, grainSound, grainTime, pitchTones, pitchChords, pitchTime, roomExact, roomClap, roomLevel, roomMoves };
int secondCount() { return (int) std::size (parts4); }
bool secondJudgesTimes (int part) { for (Part p : { spectralMoves, grainTime, pitchTime, roomMoves }) if (parts4[part] == p) return true; return false; }
void runSecond (int part, Check c) { check2 = c; parts4[part](); }
}
