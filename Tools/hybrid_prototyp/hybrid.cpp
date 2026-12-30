#include "hybrid.h"
#include "SpectralModel.h"
#include "Crossover.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
using namespace hy; using wts::WavetableSet;
struct Note { double t, d; int n; double v; }; struct Out { V l, r; explicit Out (double s) : l ((size_t) (s * SR), 0.f), r (l) {} };
static std::vector<Note> notes (const char* f) { std::vector<Note> x; std::ifstream i (f); Note n; int v; while (i >> n.t >> n.d >> n.n >> v) { n.v = v / 127.; x.push_back (n); } return x; }
static V rd (const char* f) { FILE* p = std::fopen (f, "rb"); if (p == nullptr) { std::printf ("no %s\n", f); std::exit (3); } std::fseek (p, 0, 2); long n = std::ftell (p); std::rewind (p); V v ((size_t) n / 4); if (std::fread (v.data(), 4, v.size(), p) != v.size()) std::exit (3); std::fclose (p); return v; }
static void wr (const char* f, const Out& o) { FILE* p = std::fopen (f, "wb"); for (size_t i = 0; i < o.l.size(); ++i) { float x[2] { o.l[i], o.r[i] }; std::fwrite (x, 4, 2, p); } std::fclose (p); }
static const WavetableSet& classic() { static WavetableSet t; return t; }
static double rdT (const WavetableSet& t, double p, double pos, double inc) { return t.readMorphMip (p - std::floor (p), (float) pos, t.mipFor (inc)); }
// one voice after the other into the mix; f (i, time, gate, env) adds to l, r
template <typename F> static void each (const std::vector<Note>& ns, Out& o, double tail, F&& f) { int id = 0; for (auto& n : ns) { const int a = (int) (n.t * SR), g = (int) (n.d * SR), e = std::min ((int) o.l.size(), a + g + (int) (tail * SR)); f (n, id++, a, g, e); } }

// ---- a sound becomes a wavetable: levels of the partials along the recording over ONE common phase vector
static std::vector<float> toTable (const V& x, int frames, double& root, double& conf)
{
    std::vector<double> f0, cf; wts::spec::trackPitch (x, f0, cf); std::vector<double> s; for (size_t i = 0; i < f0.size(); ++i) if (cf[i] > .5) s.push_back (f0[i]); if (s.empty()) s = f0; std::sort (s.begin(), s.end()); root = s[s.size() / 2]; conf = 0; for (double c : cf) conf += c / cf.size();
    const int H = std::min (1000, (int) (20000 / root)); std::vector<std::vector<double>> A ((size_t) frames, std::vector<double> ((size_t) H)); std::vector<double> ph ((size_t) H, 0.0), best ((size_t) H, 0.0);
    double pk = 0; std::vector<double> lev; const int win = (int) (6 * SR / root); for (size_t i = 0; i + (size_t) win < x.size(); i += 512) { double e = 0; for (int k = 0; k < win; ++k) e += x[i + k] * x[i + k]; lev.push_back (e); pk = std::max (pk, e); }
    size_t a = 0, b = lev.size(); while (a < b && lev[a] < pk * 1e-3) ++a; while (b > a + 2 && lev[b - 1] < pk * 1e-4) --b; const double t0 = a * 512., t1 = (b - 1) * 512.;
    for (int k = 0; k < frames; ++k)
    {
        const double c = t0 + (t1 - t0) * k / (frames - 1); const size_t fi = std::min (f0.size() - 1, (size_t) ((c + win / 2) / x.size() * f0.size())); double f = root; if (cf[fi] > .5 && std::abs (std::log2 (f0[fi] / root)) < .3) f = f0[fi];
        for (int h = 1; h <= H; ++h) { double re = 0, im = 0; const double w = 2 * PI * h * f / SR; const double cw = std::cos (w), sw = std::sin (w); double cc = 1, ss = 0; for (int i = 0; i < win; ++i) { const double g = (.5 - .5 * std::cos (2 * PI * i / win)) * x[(size_t) std::min ((double) x.size() - 1, c + i)]; re += g * cc; im += g * ss; const double t = cc * cw - ss * sw; ss = ss * cw + cc * sw; cc = t; } A[(size_t) k][(size_t) h - 1] = 4 / (double) win * std::sqrt (re * re + im * im); }
    }
    Rnd r (99); for (int h = 0; h < H; ++h) ph[(size_t) h] = h == 0 ? 0 : 2 * PI * r.one();                         // feste, gestreute Phasen: kleiner Scheitelwert, nichts loescht sich beim Ueberblenden aus
    std::vector<float> fr ((size_t) frames * 2048); for (int k = 0; k < frames; ++k) { double e = 0; std::vector<double> y (2048, 0.0); for (int h = 0; h < H; ++h) { const double am = A[(size_t) k][(size_t) h]; if (am < 1e-7) continue; for (int i = 0; i < 2048; ++i) y[(size_t) i] += am * std::sin (2 * PI * (h + 1) * i / 2048. + ph[(size_t) h]); } for (double v : y) e += v * v / 2048; const double g = .5 / std::sqrt (e + 1e-20); for (int i = 0; i < 2048; ++i) fr[(size_t) (k * 2048 + i)] = (float) (g * y[(size_t) i]); }
    return fr;
}
static double tracker (double t, double bpm, int div, const std::vector<double>& s) { const double p = t * bpm / 60 * div; const long k = (long) p; const double f = p - k, a = s[(size_t) (k % (long) s.size())], b = s[(size_t) ((k + (long) s.size() - 1) % (long) s.size())]; return b + (a - b) * std::min (1.0, f * 6); }

static void bench();
int main (int c, char** a)
{
    const std::string m = a[1]; if (m == "bench") { bench(); return 0; }
    auto ns = notes (a[2]); Out o (std::atof (a[4])); const std::string opt = c > 5 ? a[5] : ""; const auto& T = classic(); const double bpm = 130;
    if (m == "zerre")            // opt: summe | stimme   Saege-Akkord -> Filter -> Verzerrung
    {
        const bool per = opt == "stimme"; Out dry (std::atof (a[4]));
        each (ns, dry, .5, [&] (const Note& n, int id, int s, int g, int e) { Rnd r ((uint32_t) id + 3); double p[2] { r.one(), r.one() }; wts::Svf f; Env ae { .003, .35, .35, .12 }, fe { .001, .3, .1, .2 }; Adaa q; q.type = sTanh; double z = 0; for (int i = s; i < e; ++i) { const bool gate = i - s < g; const double A = ae.next (gate), F = fe.next (gate); if (((i - s) & 15) == 0) f.setCoefficients (500 * std::exp2 (3.2 * F), .9, SR); double x = 0; for (int u = 0; u < 2; ++u) { const double inc = hz (n.n + (u ? .06 : -.06)) / SR; x += .55 * rdT (T, p[u], .667, inc); p[u] += inc; p[u] -= std::floor (p[u]); } x = f.process<wts::Svf::Lowpass> ((float) x) * .8; if (per) x = q.run (6 * x) * .33; z = x * A * n.v; dry.l[(size_t) i] += (float) z; } });
        Adaa q; q.type = sTanh; for (size_t i = 0; i < o.l.size(); ++i) { double x = dry.l[i]; if (! per) x = q.run (6 * x) * .33; o.l[i] = o.r[i] = (float) x; }
    }
    else if (m == "falten")      // opt: ohne | mit   Dreieck, bei mit: Sinusfalter je Note, Tiefe folgt Huellkurve und Anschlag
    {
        const bool on = opt == "mit";
        each (ns, o, .6, [&] (const Note& n, int id, int s, int g, int e) { double p = 0, p2 = 0; Env ae { .001, .5, .12, .25 }, me { .001, .28, .05, .2 }; wts::Svf f; Half hb; Adaa q; q.type = sSine; const double inc = hz (n.n) / SR, pan = .3 * std::sin (id * 2.4); for (int i = s; i < e; ++i) { const bool gate = i - s < g; const double A = ae.next (gate), M = me.next (gate); double y[2]; for (int k = 0; k < 2; ++k) { const double x = rdT (T, p, .15, inc) + .25 * std::sin (2 * PI * p2); p += .5 * inc; p -= std::floor (p); p2 += .25 * inc; p2 -= std::floor (p2); y[k] = on ? q.run (x * (1.2 + (3 + 7 * n.v) * M)) : x; } double x = hb.run (y[0], y[1]); if (((i - s) & 15) == 0) f.setCoefficients (on ? 9000 : 700 * std::exp2 (3.5 * M), 1.2, SR); x = f.process<wts::Svf::Lowpass> ((float) x) * A * n.v * .5; o.l[(size_t) i] += (float) (x * (1 - pan)); o.r[(size_t) i] += (float) (x * (1 + pan)); } });
    }
    else if (m == "growl")       // opt: ohne | mit   Reese-Bass; mit: zwei Verformer + Falter, von Triolen bewegt, Sub sauber daneben
    {
        const bool on = opt == "mit"; const std::vector<double> st { .15, .7, .3, .95, .1, .55, .8, .25, .45, 1, .2, .6 };
        double ph[2] { 0, .3 }, sub = 0, cur = 0, A = 0, sm = 0; wts::Svf f[2], hp[2]; Half hb[2]; Adaa q[2]; for (auto& x : q) x.type = sSine; size_t k = 0; cur = ns[0].n;
        for (int i = 0; i < (int) o.l.size(); ++i) { const double t = i / SR; while (k + 1 < ns.size() && ns[k + 1].t <= t) ++k; const bool gate = t >= ns[k].t && t < ns[k].t + ns[k].d; A += ((gate ? 1. : 0.) - A) * (gate ? .01 : .0008); cur += (ns[k].n - cur) * .0009; sm += (tracker (t, bpm, 3, st) - sm) * .004; const double b = hz (cur) / SR; double L[2];
            for (int u = 0; u < 2; ++u) { const double inc = b * std::exp2 ((u ? 23 : -34) / 1200.); double y[2]; for (int j = 0; j < 2; ++j) { double gn = 1, x; if (on) { double p = warp (wBendP, ph[u], .75 * sm, gn); double g2; p = warp (wSyncWin, p - std::floor (p), .55 * (1 - sm), g2); x = rdT (T, p, .667, inc * 3) * g2; x = q[u].run (x * (1 + 3.2 * sm)); } else x = rdT (T, ph[u], .667, inc); ph[u] += .5 * inc; ph[u] -= std::floor (ph[u]); y[j] = x; } L[u] = hb[u].run (y[0], y[1]); if ((i & 15) == 0) { f[u].setCoefficients (on ? 700 * std::exp2 (3 * sm) : 350 * std::exp2 (3.2 * sm), .5, SR); hp[u].setCoefficients (110, 1.2, SR); } L[u] = hp[u].process<wts::Svf::Highpass> (f[u].process<wts::Svf::Lowpass> ((float) L[u])); }
            sub += b; sub -= std::floor (sub); const double S = .55 * std::sin (2 * PI * sub), mi = .5 * (L[0] + L[1]), sd = .35 * (L[0] - L[1]); o.l[(size_t) i] = (float) (A * (S + .7 * (mi + sd))); o.r[(size_t) i] = (float) (A * (S + .7 * (mi - sd))); }
    }
    else if (m == "koerner")     // opt: Datei, a[6]: Grundton
    {
        const V src = rd (a[5]); const double root = std::atof (a[6]), oct = c > 7 ? std::atof (a[7]) : .25;
        each (ns, o, 2.2, [&] (const Note& n, int id, int s, int g, int e) { GrainOsc go (32, (uint32_t) id + 11); Env ae { .5, 1, 1, 1.8 }; wts::Svf f[2]; for (auto& x : f) x.setCoefficients (6500, 1.2, SR); for (int i = s; i < e; ++i) { const double A = ae.next (i - s < g); double L, R; go.run (src, .15 + .5 * std::fmod ((i / SR) * .06 + .13 * id, 1.0), hz (n.n) / root, 26, .19, .22, oct, .25, .9, L, R); o.l[(size_t) i] += f[0].process<wts::Svf::Lowpass> ((float) (L * A * n.v)); o.r[(size_t) i] += f[1].process<wts::Svf::Lowpass> ((float) (R * A * n.v)); } });
    }
    else if (m == "tabelle")     // opt: saege | Datei
    {
        WavetableSet own (false); const bool mine = opt != "saege"; if (mine) { double root, conf; auto fr = toTable (rd (a[5]), 64, root, conf); own.buildFromFrames (fr.data(), 64, true); std::printf ("root %.1f Hz, conf %.2f\n", root, conf); }
        const WavetableSet& W = mine ? own : T; const std::vector<double> st { 0, .5, .15, .8, .3, 1, .1, .65 };
        each (ns, o, .7, [&] (const Note& n, int id, int s, int g, int e) { Rnd r ((uint32_t) id + 5); double p[2] { r.one(), r.one() }; Env ae { .002, .7, .25, .3 }, fe { .001, .35, .1, .3 }; wts::Svf f[2]; for (int i = s; i < e; ++i) { const bool gate = i - s < g; const double A = ae.next (gate), F = fe.next (gate), pos = mine ? std::min (1.0, .1 + .55 * st[(size_t) id % 8] + .3 * F) : .667; double x[2]; for (int u = 0; u < 2; ++u) { const double inc = hz (n.n + (u ? .05 : -.05)) / SR; x[u] = rdT (W, p[u], pos, inc); p[u] += inc; p[u] -= std::floor (p[u]); if (((i - s) & 15) == 0) f[u].setCoefficients (1100 * std::exp2 (2.6 * F * (.4 + n.v)), .9, SR); x[u] = f[u].process<wts::Svf::Lowpass> ((float) x[u]) * A * n.v * .5; } o.l[(size_t) i] += (float) (.85 * x[0] + .35 * x[1]); o.r[(size_t) i] += (float) (.35 * x[0] + .85 * x[1]); } });
    }
    else if (m == "diffusor")    // opt: ohne | mit   kurzer Bass-Zupfer
    {
        const bool on = opt == "mit"; const double lead[] { 220, 420, 300, 700 };
        each (ns, o, .5, [&] (const Note& n, int id, int s, int g, int e) { double p = 0; Env ae { .001, .3, .1, .12 }, fe { .001, .16, .0, .1 }; wts::Svf f; Diffusor d; d.set (lead[id % 4], .9, 28); for (int i = s; i < e; ++i) { const bool gate = i - s < g; const double A = ae.next (gate), F = fe.next (gate), inc = hz (n.n + 12 * std::exp (-(i - s) / (SR * .008))) / SR; if (((i - s) & 15) == 0) f.setCoefficients (260 * std::exp2 (5 * F), .55, SR); double x = f.process<wts::Svf::Lowpass> ((float) rdT (T, p, .667, inc)) * A * n.v; p += inc; p -= std::floor (p); if (on) x = d.run (x); o.l[(size_t) i] += (float) x; } }); o.r = o.l;
    }
    else if (m == "kamm")        // opt: ohne | mit   mit: gestimmter Kamm als Saite, angeregt von der ganz kurzen Saege + Rauschen
    {
        const bool on = opt == "mit";
        each (ns, o, 1.6, [&] (const Note& n, int id, int s, int g, int e) { Rnd r ((uint32_t) id + 9); double p = 0; Env ae { .001, on ? .02 : .45, on ? 0 : .1, on ? .02 : .2 }; Comb k[2]; wts::Svf f; Env re { .001, 1, 1, .9 }; const double fq = hz (n.n), pan = .35 * std::sin (id * 1.9); for (int i = s; i < e; ++i) { const bool gate = i - s < g; const double A = ae.next (gate), R = re.next (gate), inc = fq / SR; double x = (.6 * rdT (T, p, .667, inc) + (on ? .5 * r.both() : 0)) * A * n.v; p += inc; p -= std::floor (p); if (((i - s) & 15) == 0) f.setCoefficients (on ? 5000 : 2600, 1.2, SR); x = f.process<wts::Svf::Lowpass> ((float) x); double L = x, Q = x; if (on) { L = .5 * k[0].run (x, fq, .996 * std::pow (R, .02), .35); Q = .5 * k[1].run (x, fq * 1.0025, .996 * std::pow (R, .02), .35); L *= R; Q *= R; } o.l[(size_t) i] += (float) (L * (1 - pan)); o.r[(size_t) i] += (float) (Q * (1 + pan)); } });
    }
    else if (m == "vokal")       // opt: ohne | mit   Lead mit Formanten, Vokal wandert auf Achteln
    {
        const bool on = opt == "mit"; const std::vector<double> st { 0, 3.2, .8, 2, 0, 4, 1, 3 }; double ph[3] { 0, .3, .7 }, cur = ns[0].n, A = 0, sm = 0; Vocal vo[2]; wts::Svf f[2]; size_t k = 0; double age = 0;
        for (int i = 0; i < (int) o.l.size(); ++i) { const double t = i / SR; if (k + 1 < ns.size() && ns[k + 1].t <= t) { ++k; age = 0; } age += 1 / SR; const bool gate = t >= ns[k].t && t < ns[k].t + ns[k].d; A += ((gate ? ns[k].v : 0.) - A) * (gate ? .004 : .0004); cur += (ns[k].n - cur) * .0012; sm += (tracker (t, bpm, 2, st) - sm) * .0012; const double vib = .12 * std::min (1.0, age * 2) * std::sin (2 * PI * 5.2 * t); double x[2] { 0, 0 }; for (int u = 0; u < 3; ++u) { const double inc = hz (cur + vib + (u - 1) * .09) / SR, y = rdT (T, ph[u], .667, inc); ph[u] += inc; ph[u] -= std::floor (ph[u]); x[0] += y * (u == 0 ? .8 : u == 1 ? .6 : .2); x[1] += y * (u == 2 ? .8 : u == 1 ? .6 : .2); }
            for (int q = 0; q < 2; ++q) { double y = x[q] * .5; if ((i & 15) == 0) f[q].setCoefficients (2200, .9, SR); y = on ? 3.0 * vo[q].run (y, sm, 1.5, 7) + .05 * y : f[q].process<wts::Svf::Lowpass> ((float) y); (q ? o.r : o.l)[(size_t) i] = (float) (y * A); } }
    }
    else if (m == "chaos")       // opt: sinus | lorenz   Flaeche: Filter, Tabellenlage und Stimmung bewegen sich
    {
        const bool on = opt == "lorenz";
        each (ns, o, 2.0, [&] (const Note& n, int id, int s, int g, int e) { Rnd r ((uint32_t) id + 21); double p[2] { r.one(), r.one() }; Chaos ch; ch.x = 1 + r.both(); ch.y = r.both(); for (int k = 0; k < 800 + 137 * id; ++k) ch.step(); Env ae { .45, 1, 1, 1.6 }; wts::Svf f[2]; double x1 = ch.X(), y1 = ch.Y(); for (int i = s; i < e; ++i) { if (((i - s) & 15) == 0) { if (on) { ch.run (.9); x1 += (ch.X() - x1) * .05; y1 += (ch.Y() - y1) * .05; } else x1 = y1 = .7 * std::sin (2 * PI * .35 * i / SR); for (auto& q : f) q.setCoefficients (900 * std::exp2 (1.5 * x1), .55, SR); } const double A = ae.next (i - s < g); for (int u = 0; u < 2; ++u) { const double inc = hz (n.n + (u ? .06 : -.06) + .10 * y1 * (u ? 1 : -.6)) / SR; const float y = f[u].process<wts::Svf::Lowpass> ((float) rdT (T, p[u], .6 + .1 * y1, inc)); p[u] += inc; p[u] -= std::floor (p[u]); (u ? o.r : o.l)[(size_t) i] += (float) (.85 * y * A * n.v); (u ? o.l : o.r)[(size_t) i] += (float) (.35 * y * A * n.v); } } });
    }
    else { std::puts ("?"); return 1; }
    wr (a[3], o); return 0;
}
// ---- measurements: cost per voice, aliasing of the shapers and warps
static double alias (const std::vector<double>& y, double f)      // energy that is not on a harmonic, against the total, dB (bin-exact f)
{
    const int N = (int) y.size(); std::vector<std::complex<double>> a (y.begin(), y.end()); for (int i = 1, j = 0; i < N; ++i) { int b = N >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (a[(size_t) i], a[(size_t) j]); }
    for (int l = 2; l <= N; l <<= 1) { const std::complex<double> w = std::polar (1.0, -2 * PI / l); for (int i = 0; i < N; i += l) { std::complex<double> q = 1; for (int k = 0; k < l / 2; ++k) { auto u = a[(size_t) (i + k)], v = a[(size_t) (i + k + l / 2)] * q; a[(size_t) (i + k)] = u + v; a[(size_t) (i + k + l / 2)] = u - v; q *= w; } } }
    const int b = (int) std::lround (f * N); double in = 0, out = 0; for (int k = 1; k < (int) (N * 16000 / SR); ++k) (k % b == 0 ? in : out) += std::norm (a[(size_t) k]); return 10 * std::log10 (out / in + 1e-20);
}
static void bench()
{
    const auto& T = classic(); const int N = 65536; const char* wn[] { "aus", "Biegen+", "Biegen-", "Puls", "Asym", "Spiegel", "Umklapp", "Treppe", "Sync-Fenster", "Umordnen" }; const char* sn[] { "Sinusfalter", "tanh", "Dreieckfalter", "hart" };
    for (double note : { 48., 72., 96. })
    {
        const int b = (int) std::lround (hz (note) / SR * N) | 1; const double inc = (double) b / N; std::printf ("Note %.0f (%.0f Hz): Anteil neben den Obertoenen bis 16 kHz, dB: 1x / 2x\n", note, inc * SR);
        for (int w = 0; w < wNum; ++w) for (double amt : { .5 }) { double r[2]; for (int os = 1; os <= 2; ++os) { std::vector<double> y ((size_t) N); Half hb; double p = 0; for (int i = -4096; i < N; ++i) { double z[2]; for (int k = 0; k < os; ++k) { double g, q = warp (w, p, amt, g); z[k] = g * rdT (T, q, .667, inc / os * (w == wSyncWin ? 1 + 7 * amt : w == wOff ? 1 : 2)); p += inc / os; p -= std::floor (p); } const double v = os == 1 ? z[0] : hb.run (z[0], z[1]); if (i >= 0) y[(size_t) i] = v; } r[os - 1] = alias (y, inc); } std::printf ("  Phase %-13s %6.1f / %6.1f\n", wn[w], r[0], r[1]); }
        for (int s = 0; s < sNum; ++s) { double r[4]; for (int v = 0; v < 4; ++v) { const int os = v & 1 ? 2 : 1; const bool ad = v > 1; std::vector<double> y ((size_t) N); Half hb; Adaa q; q.type = s; double p = 0; for (int i = -4096; i < N; ++i) { double z[2]; for (int k = 0; k < os; ++k) { const double x = 5 * rdT (T, p, .0, inc / os); z[k] = ad ? q.run (x) : shape (s, x); p += inc / os; p -= std::floor (p); } const double u = os == 1 ? z[0] : hb.run (z[0], z[1]); if (i >= 0) y[(size_t) i] = u; } r[v] = alias (y, inc); } std::printf ("  Form %-14s roh %6.1f / %6.1f   mit ADAA %6.1f / %6.1f\n", sn[s], r[0], r[1], r[2], r[3]); }
    }
    volatile double sink = 0; auto cost = [&] (const char* n, auto&& f) { double best = 1e9; for (int k = 0; k < 7; ++k) { auto t = std::chrono::steady_clock::now(); double s = 0; for (int i = 0; i < 96000; ++i) s += f (i); sink = sink + s; best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count()); } std::printf ("  %-34s %6.1f ns je Sample = %.3f %% eines Kerns je Stimme\n", n, best / 96000 * 1e9, best / 2 * 100); };
    std::puts ("Kosten einer Mono-Stimme (ungebuendelt, Prototyp)"); double p = 0; const double inc = 220 / SR; auto adv = [&] { p += inc; if (p >= 1) p -= 1; }; auto mip = T.mipFor (inc);
    cost ("Tabelle lesen", [&] (int) { adv(); return (double) T.readMorphMip (p, .667f, mip); });
    { Half h; cost ("2x lesen, zwei Verformer", [&] (int) { double y[2]; for (auto& z : y) { p += .5 * inc; if (p >= 1) p -= 1; double g, g2; double q = warp (wBendP, p, .5, g); q = warp (wAsym, q, .4, g2); z = T.readMorphMip (q - std::floor (q), .667f, mip); } return h.run (y[0], y[1]); }); }
    { Adaa q; q.type = sSine; cost ("Sinusfalter ADAA 1x", [&] (int) { adv(); return q.run (6 * p); }); } { Adaa q; q.type = sTanh; cost ("tanh ADAA 1x", [&] (int) { adv(); return q.run (6 * p); }); }
    { wts::Svf f; f.setCoefficients (1000, .7, SR); cost ("Filter 1 (SVF)", [&] (int) { adv(); return (double) f.process<wts::Svf::Lowpass> ((float) p); }); } { wts::Filter2 f; f.setCoefficients (1000, .5, .3, SR); cost ("Filter 2 (Ladder v2)", [&] (int) { adv(); return (double) f.process (wts::Filter2::LadderV2, (float) p); }); }
    for (int n : { 12, 28, 64 }) { Diffusor d; d.set (400, .9, n); char t[40]; std::snprintf (t, sizeof t, "Diffusor, %d Stufen", n); cost (t, [&] (int) { adv(); return d.run (p); }); }
    { Comb k; cost ("Kamm", [&] (int) { adv(); return k.run (p * .1, 220, .95, .4); }); } { Vocal v; cost ("Vokal, 3 Formanten (tan je Sample)", [&] (int) { adv(); return v.run (p, 1.3, 0, 7); }); }
    V src (480000); Rnd r (3); for (auto& x : src) x = (float) r.both(); for (int d : { 12, 26, 60, 200 }) { GrainOsc g (64); char t[60]; std::snprintf (t, sizeof t, "Koerner %d/s x 0,19 s (~%.0f zugleich)", d, d * .19); cost (t, [&] (int) { double L, R; g.run (src, .4, 1.3, d, .19, .2, .2, .2, .8, L, R); return L + R; }); }
}
