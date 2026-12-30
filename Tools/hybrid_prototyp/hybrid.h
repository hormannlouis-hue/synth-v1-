#pragma once
// Rechenvorlage zu docs/Hybrid-Plan.md. Eigener Code, kein GPL. Kein Plugin-Code: 48 kHz fest, jede Stimme einzeln, nichts geglättet, das nicht hier steht.
#include "Wavetable.h"
#include "SvfFilter.h"
#include "Filter2.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
namespace hy
{
using V = std::vector<float>; constexpr double SR = 48000, PI = 3.14159265358979323846;
struct Rnd { uint32_t s; explicit Rnd (uint32_t x = 1) : s (x * 2654435761u | 1u) {} double one() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s >> 8) / 16777216.0; } double both() { return 2 * one() - 1; } };
inline double hz (double n) { return 440 * std::exp2 ((n - 69) / 12); }
struct Env { double a, d, s, r, v = 0; bool dec = false; double next (bool gate) { if (gate && ! dec) { v += (1.3 - v) * (1 - std::exp (-1.466 / (std::max (a, .0005) * SR))); if (v >= 1) { v = 1; dec = true; } } else if (gate) v = s + (v - s) * std::exp (-6.9078 / (d * SR)); else v *= std::exp (-6.9078 / (r * SR)); return v; } };
// Halbband 2:1, dieselbe Bauart wie im Motor (31 Koeffizienten, Kaiser 7)
struct Half { double h[31], z[64] {}; int w = 0; Half() { auto i0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= x / (2. * k) * x / (2. * k); s += t; } return s; }; double tot = 0; for (int i = 0; i < 31; ++i) { const int n = i - 15; const double r = n / 16.0; h[i] = (n == 0 ? .5 : std::sin (PI * n / 2) / (PI * n)) * i0 (7 * std::sqrt (1 - r * r)) / i0 (7); tot += h[i]; } for (auto& x : h) x /= tot; }
    double run (double a, double b) { z[w] = a; w = (w + 1) & 63; z[w] = b; w = (w + 1) & 63; double y = 0; for (int i = 0; i < 31; ++i) y += h[i] * z[(w - 1 - i) & 63]; return y; } };

// ---- 1. Phasenformer: Phase 0..1 -> Phase. a = Staerke 0..1. Alle stetig, ausser den mit * gekennzeichneten (die brauchen 2x und klingen absichtlich rau)
enum Warp { wOff, wBendP, wBendM, wPulse, wAsym, wMirror, wFlip, wQuant, wSyncWin, wRemap, wNum };
inline double warp (int type, double p, double a, double& gain)
{
    gain = 1;
    switch (type)
    {
        case wBendP: { const double k = std::exp2 (3 * a); return p < .5 ? .5 * std::pow (2 * p, k) : 1 - .5 * std::pow (2 - 2 * p, k); }          // zur Mitte gestaucht
        case wBendM: { const double k = std::exp2 (-3 * a); return p < .5 ? .5 * std::pow (2 * p, k) : 1 - .5 * std::pow (2 - 2 * p, k); }         // zu den Raendern
        case wPulse: { const double w = 1 - .95 * a; return p < w ? p / w : 1.0 - 1e-9; }                                                          // Welle kuerzer, dann Halt
        case wAsym:  { const double m = .5 - .48 * a; return p < m ? .5 * p / m : .5 + .5 * (p - m) / (1 - m); }
        case wMirror:{ const double q = p < .5 ? 2 * p : 2 - 2 * p; return p + (q - p) * a; }
        case wFlip:  { const double m = 1 - a; const double w = .5 / 64; const double x = (p - m) / w; gain = x <= -1 ? 1 : x >= 1 ? -1 : -x; return p; }     // * Vorzeichenwechsel, 1/64 breit verschliffen
        case wQuant: { const double n = std::exp2 (8 - 6.5 * a); return (std::floor (p * n) + .5) / n; }                                            // * Phasentreppe
        case wSyncWin: { const double r = 1 + 7 * a; double q = p * r; const double f = q - std::floor (q); gain = .5 + .5 * std::cos (PI * std::pow (p, 3.0)); gain = 1 + (gain - 1) * std::min (1.0, 6 * a); return f; }     // Sync mit Fenster: am Zyklusende steht die Lautstaerke auf null
        case wRemap: return p + a * (std::sin (2 * PI * p) * .16 + std::sin (4 * PI * p) * .08);
        default: return p;
    }
}
// ---- 2. Wellenformer je Stimme, erste Stammfunktion gegen Aliasing (ADAA)
enum Shape { sSine, sTanh, sTri, sHard, sNum };
inline double shape (int t, double x) { switch (t) { case sSine: return std::sin (x); case sTanh: return std::tanh (x); case sTri: { const double q = x / (2 * PI) + .25, f = q - std::floor (q); return 1 - 4 * std::abs (f - .5); } default: return std::max (-1.0, std::min (1.0, x)); } }
inline double anti (int t, double x)
{
    switch (t) { case sSine: return -std::cos (x); case sTanh: { const double a = std::abs (x); return a + std::log1p (std::exp (-2 * a)) - .69314718056; }
        case sTri: { const double q = x / (2 * PI) + .25, f = q - std::floor (q), u = f - .5; return 2 * PI * (f < .5 ? 2 * f * f - f : u - 2 * u * u); }
        default: { const double a = std::abs (x); return a <= 1 ? .5 * x * x : a - .5; } }
}
struct Adaa { double x1 = 0; int type = 0; double run (double x) { const double d = x - x1, y = std::abs (d) < 1e-6 ? shape (type, .5 * (x + x1)) : (anti (type, x) - anti (type, x1)) / d; x1 = x; return y; } };
// ---- 3. Filter
struct Diffusor { double z1[64] {}, z2[64] {}, a1 = 0, a2 = 0; int n = 24; void set (double f, double q, int stages) { n = std::min (64, stages); const double w = 2 * PI * std::min (f, .45 * SR) / SR, al = std::sin (w) / (2 * q), a0 = 1 + al; a1 = -2 * std::cos (w) / a0; a2 = (1 - al) / a0; }
    double run (double x) { for (int k = 0; k < n; ++k) { const double y = a2 * x + z1[k]; z1[k] = a1 * x - a1 * y + z2[k]; z2[k] = x - a2 * y; x = y; } return x; } };
struct Comb { V b = V (8192, 0.f); int w = 0; double lp = 0, dc = 0; double run (double x, double f, double fb, double damp)      // damp 0..1; die Laufzeit des Tiefpasses wird von der Kammlaenge abgezogen
    { const double c = 1 - .85 * damp, om = 2 * PI * f / SR, ph = std::atan2 ((1 - c) * std::sin (om), 1 - (1 - c) * std::cos (om)) / om, D = std::max (3.0, SR / f - ph + std::atan (6.112 / f) / om); const int k = (int) D; const double r = D - k; auto at = [&] (int j) { return (double) b[(size_t) ((w - j) & 8191)]; };
      const double y0 = at (k - 1), y1 = at (k), y2 = at (k + 1), y3 = at (k + 2), y = y1 + .5 * r * (y2 - y0 + r * (2 * y0 - 5 * y1 + 4 * y2 - y3 + r * (3 * (y1 - y2) + y3 - y0)));
      lp += c * (y - lp); dc += .0008 * (lp - dc); /* 6,1 Hz, sonst sammelt die Schleife Gleichspannung; seine Phase steckt in D */ const double o = x + std::tanh (fb * (lp - dc)); b[(size_t) w] = (float) o; w = (w + 1) & 8191; return o; } };
struct Vocal { double z[3][2] {}; double run (double x, double v, double shift, double q)      // v 0..4: a e i o u; Sopran waere hoeher, shift in Halbtoenen
    { static const double F[5][3] { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } }, G[5][3] { { 1, .5, .25 }, { 1, .45, .3 }, { 1, .25, .2 }, { 1, .55, .1 }, { 1, .3, .08 } };
      v = std::max (0.0, std::min (4.0, v)); const int k = std::min (3, (int) v); const double t = v - k; double o = 0; for (int j = 0; j < 3; ++j) { const double f = F[k][j] * std::pow (F[k + 1][j] / F[k][j], t) * std::exp2 (shift / 12), g = std::tan (PI * std::min (f, 20000.) / SR), d = 1 / (q * (1 + .5 * j)), a1 = 1 / (1 + g * (g + d)); const double v3 = x - z[j][1], v1 = a1 * z[j][0] + g * a1 * v3, v2 = z[j][1] + g * v1; z[j][0] = 2 * v1 - z[j][0]; z[j][1] = 2 * v2 - z[j][1]; o += d * v1 * (G[k][j] * (1 - t) + G[k + 1][j] * t); } return o; } };
// ---- 4. Chaos: Lorenz und Roessler, auf dem 16er-Raster in festen Teilschritten, Ausgaenge etwa -1..1. rate = Umlaeufe je Sekunde
struct Chaos { double x = 1, y = 1, z = 20; bool ross = false; double carry = 0; static constexpr double H = .004;
    void step() { auto f = [&] (double X, double Y, double Z, double* d) { if (ross) { d[0] = -Y - Z; d[1] = X + .2 * Y; d[2] = .2 + Z * (X - 5.7); } else { d[0] = 10 * (Y - X); d[1] = X * (28 - Z) - Y; d[2] = X * Y - 8. / 3 * Z; } }; double a[3], b[3]; const double h = ross ? 5 * H : H; f (x, y, z, a); f (x + .5 * h * a[0], y + .5 * h * a[1], z + .5 * h * a[2], b); x += h * b[0]; y += h * b[1]; z += h * b[2]; }
    void run (double rate) { carry += rate * 16 / SR * (ross ? 5.9 / (5 * H) : .75 / H); int n = 0; while (carry >= 1 && n++ < 64) { carry -= 1; step(); } }
    double X() const { return ross ? x / 9.5 : x / 17; } double Y() const { return ross ? y / 9 : (z - 24) / 17; } };
// ---- 5. Koerner als Klangquelle: eine Stimme, feste Lautstaerke je Korn
struct GrainOsc { struct G { double p = 0, st = 0, c = 1, s = 0, co = 1, si = 0; float l = 0, r = 0; int n = 0; }; std::vector<G> g; Rnd rn { 7 }; double wait = 0; explicit GrainOsc (int places = 32, uint32_t seed = 1) : g ((size_t) places), rn (seed) {}
    // pos 0..1, ratio = Tonhoehe gegen die Aufnahme, dens Koerner/s, size s, spray 0..1 (0.5 s), oct = Anteil eine Oktave hoeher, rev = Anteil rueckwaerts, width 0..1
    void run (const V& src, double pos, double ratio, double dens, double size, double spray, double oct, double rev, double width, double& L, double& R)
    {
        if (wait <= 0) { wait += SR / dens * (1 + .6 * rn.both()); const double a = rn.one(), b = rn.one(), c = rn.both(), d = rn.both(), e = rn.both(); for (auto& q : g) if (q.n <= 0) { q.n = std::max (64, (int) (size * SR * (1 + .3 * e))); q.st = ratio * (a < oct ? 2 : 1); const double len = q.st * q.n, N = (double) src.size() - 4; q.p = 1 + std::max (0.0, std::min (N - len - 2, pos * (N - len) + c * (.004 + .5 * spray) * SR)); if (b < rev) { q.p += len; q.st = -q.st; } const double w = 2 * PI / q.n; q.c = 1; q.s = 0; q.co = std::cos (w); q.si = std::sin (w); const double th = PI / 4 * (1 + width * d), lv = 1 / std::sqrt (std::max (.375, .375 * dens * size)); q.l = (float) (lv * 1.4142 * std::cos (th)); q.r = (float) (lv * 1.4142 * std::sin (th)); break; } }
        wait -= 1; L = R = 0;
        for (auto& q : g) if (q.n > 0) { const int k = (int) q.p; const float f = (float) (q.p - k); const float* s = &src[(size_t) k]; const float y = s[0] + .5f * f * (s[1] - s[-1] + f * (2 * s[-1] - 5 * s[0] + 4 * s[1] - s[2] + f * (3 * (s[0] - s[1]) + s[2] - s[-1]))), h = (float) (.5 - .5 * q.c) * y; L += h * q.l; R += h * q.r; q.p += q.st; const double t = q.c * q.co - q.s * q.si; q.s = q.s * q.co + q.c * q.si; q.c = t; --q.n; }
    } };
}
