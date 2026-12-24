#pragma once
// Prototyp: Spektral (Standbild, Verwischen, Teilton-Echo), Echo mit Tonhoehe, Koerner. 48 kHz fest. Eigener Code.
#include "fx2.h"
#include <complex>
#include <vector>
#include <algorithm>
#include <cstdint>
namespace fx
{
using C = std::complex<float>;
struct Zufall { uint32_t s = 1; float u() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s * (1.0 / 4294967296.0)); } float b() { return 2 * u() - 1; } };
struct Fft
{
    int n; std::vector<C> tw;
    void init (int N) { n = N; tw.resize (N / 2); for (int i = 0; i < N / 2; ++i) tw[i] = std::polar (1.f, (float) (-2 * PI * i / N)); }
    void run (C* x, bool inv) const
    {
        for (int i = 1, j = 0; i < n; ++i) { int b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (x[i], x[j]); }
        for (int l = 2; l <= n; l <<= 1) { const int s = n / l, h = l / 2; for (int i = 0; i < n; i += l) for (int k = 0; k < h; ++k) { const C t = tw[k * s]; const float ti = inv ? -t.imag() : t.imag(), a = x[i + k + h].real(), b = x[i + k + h].imag(); const C p (a * t.real() - b * ti, a * ti + b * t.real()), u = x[i + k]; x[i + k] = u + p; x[i + k + h] = u - p; } }
    }
};
// Kurzzeitspektrum, stereo; f (L, R) bekommt N/2+1 Bins je Kanal. Laufzeit N Proben.
struct Stft
{
    int N = 0, H = 0, w = 0, cnt = 0; Fft F; std::vector<float> in[2], out[2], win; std::vector<C> a, s[2]; float g = 1;
    void init (int n, int h) { N = n; H = h; F.init (N); win.resize (N); double e = 0; for (int i = 0; i < N; ++i) { win[i] = .5f - .5f * (float) std::cos (2 * PI * i / N); e += win[i] * win[i]; } g = (float) (H / e / N); a.resize (N); for (int c = 0; c < 2; ++c) { in[c].assign (N, 0); out[c].assign (N, 0); s[c].resize (N / 2 + 1); } w = cnt = 0; }
    template <typename P> void run (float l, float r, float& ol, float& orr, P&& f)
    {
        in[0][w] = l; in[1][w] = r; ol = out[0][w]; orr = out[1][w]; out[0][w] = out[1][w] = 0; w = (w + 1) & (N - 1);
        if (++cnt == H)
        {
            cnt = 0; for (int c = 0; c < 2; ++c) { for (int i = 0; i < N; ++i) a[i] = in[c][(w + i) & (N - 1)] * win[i]; F.run (a.data(), false); std::copy (a.begin(), a.begin() + N / 2 + 1, s[c].begin()); }
            f (s[0].data(), s[1].data());
            for (int c = 0; c < 2; ++c) { for (int k = 0; k <= N / 2; ++k) { a[k] = s[c][k]; if (k > 0 && k < N / 2) a[N - k] = std::conj (s[c][k]); } a[0] = a[N / 2] = 0; F.run (a.data(), true); for (int i = 0; i < N; ++i) out[c][(w + i) & (N - 1)] += a[i].real() * win[i] * g; }
        }
    }
};
inline float wrap (float x) { return x - (float) (2 * PI) * std::round (x / (float) (2 * PI)); }

// 1) Standbild: Betrag und Momentanfrequenz je Bin merken, Phase gleichmaessig weiterdrehen. Bis 4 Bilder, das neue blendet ein, alte klingen aus.
struct Standbild
{
    Stft S; int N = 4096, H = 512, M = 2049; std::vector<float> ph[2]; struct Bild { std::vector<float> m[2], w[2], p[2]; float g = 0, ziel = 0; } b[4]; std::vector<float> off[2]; int akt = -1; std::vector<float> am[2]; int mitteln = 0; Zufall z; float leben = .3f, halt = 3.f, aus = 0; int lo = 13;
    void init (float Leben, float Halt) { leben = Leben; halt = Halt; S.init (N, H); for (int c = 0; c < 2; ++c) { ph[c].assign (M, 0); am[c].assign (M, 0); off[c].assign (M, 0); for (auto& x : b) { x.m[c].assign (M, 0); x.w[c].assign (M, 0); x.p[c].assign (M, 0); } } }
    int warte = -1; void ausloesen() { warte = 0; }
    void run (float l, float r, float& L, float& R)
    {
        S.run (l, r, L, R, [&] (C* a, C* d)
        {
            C* s[2] = { a, d }; const bool fang = warte >= 0 && ++warte == 11;     // 11 Schritte = 117 ms: das Fenster liegt dann ganz hinter dem Anschlag
            if (fang) { warte = -1; for (auto& x : b) x.ziel = 0; akt = (akt + 1) & 3; b[akt].ziel = 1; b[akt].g = 0; }
            for (int c = 0; c < 2; ++c) for (int k = 0; k < M; ++k) { const float p = std::arg (s[c][k]); if (fang) { auto& x = b[akt]; x.m[c][k] = std::abs (s[c][k]); x.w[c][k] = (float) (2 * PI * k * H / N) + wrap (p - ph[c][k] - (float) (2 * PI * k * H / N)); x.p[c][k] = p; } ph[c][k] = p; s[c][k] = 0; }
            for (int c = 0; c < 2; ++c) for (int k = 0; k < M; ++k) off[c][k] = off[c][k] * .985f + leben * .22f * z.b();
            const float auf = 1 - std::exp (-H / (.12f * 48000)), ab = std::exp (-6.9f * H / (halt * 48000));
            for (auto& x : b) { if (x.ziel > 0) x.g += (1 - x.g) * auf; else x.g *= ab; if (x.g < 1e-4f) continue;
                for (int c = 0; c < 2; ++c) for (int k = lo; k < M; ++k) { x.p[c][k] = wrap (x.p[c][k] + x.w[c][k]); s[c][k] += std::polar (x.m[c][k] * x.g, x.p[c][k] + off[c][k]); } }
        });
    }
};

// 2) Verwischen: der Betrag jedes Bins klingt langsam nach. Toene und Rauschen getrennt: was < 0 nur Rauschen, > 0 nur Toene.
struct Verwischen
{
    std::vector<float> off[2]; Stft S; int N = 4096, H = 512, M = 2049; std::vector<float> ph[2], m[2], w[2], p[2]; Zufall z; float T = 2, was = 0, leben = .15f; int lo = 13;
    void init (float t, float Was, float Leben) { T = t; was = Was; leben = Leben; S.init (N, H); for (int c = 0; c < 2; ++c) for (auto* v : { &ph[c], &m[c], &w[c], &p[c], &off[c] }) v->assign (M, 0); }
    void run (float l, float r, float& L, float& R)
    {
        S.run (l, r, L, R, [&] (C* a, C* d)
        {
            C* s[2] = { a, d }; static thread_local std::vector<float> A, P; A.resize (M); P.resize (M);
            for (int c = 0; c < 2; ++c)
            {
                for (int k = 0; k < M; ++k) { A[k] = std::abs (s[c][k]); P[k] = std::arg (s[c][k]); }
                for (int k = lo; k < M; ++k)
                {
                    const int i0 = std::max (0, k - 12), i1 = std::min (M - 1, k + 12); float um = 0; for (int i = i0; i <= i1; i += 3) um += A[i]; um /= (i1 - i0) / 3 + 1; float ton = 0; for (int i = std::max (0, k - 2); i <= std::min (M - 1, k + 2); ++i) ton = std::max (ton, A[i]); ton = std::min (1.f, std::max (0.f, (ton / (um + 1e-9f) - 1.8f) / 1.5f));
                    const float an = was < 0 ? 1 + was * ton : 1 - was * (1 - ton), x = A[k] * an, f = std::exp (-6.9f * H / (T * 48000));
                    if (x >= m[c][k]) { m[c][k] += (x - m[c][k]) * .35f; w[c][k] = (float) (2 * PI * k * H / N) + wrap (P[k] - ph[c][k] - (float) (2 * PI * k * H / N)); p[c][k] = P[k]; }
                    else { m[c][k] *= f; p[c][k] = wrap (p[c][k] + w[c][k]); }
                    off[c][k] = off[c][k] * .985f + leben * .22f * z.b(); s[c][k] = std::polar (m[c][k], p[c][k] + off[c][k]);
                }
                for (int k = 0; k < lo; ++k) s[c][k] = 0; for (int k = 0; k < M; ++k) ph[c][k] = P[k];
            }
        });
    }
};

// 3) Teilton-Echo: jedes Frequenzband (Drittel-Oktave) hat seine eigene Echozeit auf dem Raster. Ganze Rahmen verschieben = exakte Zeitverschiebung.
struct TeiltonEcho
{
    Stft S; int N = 2048, H = 256, M = 1025, Z = 1024; std::vector<C> r[2]; int f = 0; std::vector<int> D[2]; float fb = .5f; int lo = 7;   // D: Ausgang (Laufzeit N abgezogen), Kreis: D + N/H, damit jede Wiederholung auf dem Raster bleibt

    // raster: Proben je Schritt; muster 0 auf, 1 ab, 2 auf und ab, 3 gewuerfelt; stufen: Anzahl Schritte
    void init (double raster, int stufen, int muster, float Fb)
    {
        fb = Fb; S.init (N, H); Zufall z; z.s = 77; for (int c = 0; c < 2; ++c) { r[c].assign ((size_t) Z * M, C()); D[c].resize (M); }
        int wuerfel[40][2]; for (auto& x : wuerfel) for (int& y : x) y = 1 + (int) (z.u() * stufen);
        for (int k = 0; k < M; ++k) { const int band = std::max (0, (int) std::floor (3 * std::log2 (std::max (1., k * SR / N) / 160))); int q[2]; for (int c = 0; c < 2; ++c) { const int i = band; const int t = muster == 0 ? 1 + i % stufen : muster == 1 ? stufen - i % stufen : muster == 2 ? 1 + std::abs ((i % (2 * stufen - 2)) - (stufen - 1)) : wuerfel[std::min (39, i)][c]; q[c] = t; }
            for (int c = 0; c < 2; ++c) D[c][k] = std::max (1, std::min (Z - 1 - N / H, (int) std::lround ((q[c] * raster - N) / H))); }
    }
    void run (float l, float rr, float& L, float& R)
    {
        S.run (l, rr, L, R, [&] (C* a, C* d) { C* s[2] = { a, d }; for (int c = 0; c < 2; ++c) { C* neu = &r[c][(size_t) f * M]; for (int k = 0; k < M; ++k) { const C y = k < lo ? C() : r[c][(size_t) ((f - D[c][k]) & (Z - 1)) * M + k], u = k < lo ? C() : r[c][(size_t) ((f - D[c][k] - N / H) & (Z - 1)) * M + k]; neu[k] = s[c][k] + fb * u; s[c][k] = y; } } f = (f + 1) & (Z - 1); });
    }
};

// 4) Tonhoehe: Spektralgipfel verschieben (Laroche / Dolson 1999, eigene Umsetzung). Exakt, jedes Intervall.
struct Tonhoehe
{
    Stft S; int N = 4096, H = 1024, M = 2049; double q = 1; std::vector<float> rot[2]; std::vector<C> y; std::vector<float> A, pr; std::vector<int> g;
    void init (double st, int fenster = 4096) { N = fenster; H = N / 4; M = N / 2 + 1; q = std::pow (2., st / 12); S.init (N, H); for (auto& v : rot) v.assign (M, 0); y.resize (M); A.resize (M); pr.resize (M); }
    std::vector<float> ph[2];
    void run (float l, float r, float& L, float& R)
    {
        S.run (l, r, L, R, [&] (C* a, C* d)
        {
            C* s[2] = { a, d }; for (int k = 0; k < M; ++k) A[k] = std::norm (a[k]) + std::norm (d[k]); g.clear();
            for (int k = 2; k < M - 2; ++k) if (A[k] > A[k - 1] && A[k] >= A[k + 1] && A[k] > A[k - 2] && A[k] >= A[k + 2]) g.push_back (k);
            for (int c = 0; c < 2; ++c)
            {
                std::fill (y.begin(), y.end(), C()); pr = rot[c]; if (ph[c].empty()) ph[c].assign (M, 0);
                for (size_t i = 0; i < g.size(); ++i)
                {
                    const int k = g[i], u = i ? (g[i - 1] + k + 1) / 2 : 0, o = i + 1 < g.size() ? (k + g[i + 1] + 1) / 2 : M;
                    // genaue Frequenz des Gipfels aus der Phasendifferenz
                    const float e = (float) (2 * PI * k * H / N), w = e + wrap (std::arg (s[c][k]) - ph[c][k] - e); const double ziel = w * q, df = ziel - w; const int sh = (int) std::lround (df * N / (2 * PI * H));
                    float t = wrap (pr[k] + (float) df); const C z = std::polar (1.f, t); for (int j = u; j < o; ++j) { rot[c][j] = t; if (j + sh > 0 && j + sh < M - 1) y[j + sh] += s[c][j] * z; }
                }
                for (int k = 0; k < M; ++k) ph[c][k] = std::arg (s[c][k]); std::copy (y.begin(), y.end(), s[c]);
            }
        });
    }
};
struct TonEcho
{
    Tonhoehe T; std::vector<float> d[2]; int w = 0, D = 1; float fb = .6f; Bq hp[2], lp[2];
    void init (double zeit, double st, float Fb) { fb = Fb; T.init (st, zeit >= .23 ? 8192 : 4096); D = std::max (16, (int) std::lround (zeit * SR) - T.N); for (int c = 0; c < 2; ++c) { d[c].assign (1 << 18, 0); hp[c].bw (160, true); lp[c].bw (7500, false); } }
    void run (float l, float r, float& L, float& R)
    {
        const int m = (1 << 18) - 1; const float a = d[0][(w - D) & m], b = d[1][(w - D) & m]; float x, y; T.run (a, b, x, y); L = x; R = y;
        d[0][w] = l + (float) std::tanh (lp[1].run (hp[1].run (y)) * fb); d[1][w] = r + (float) std::tanh (lp[0].run (hp[0].run (x)) * fb); w = (w + 1) & m;
    }
};

// 5) Koerner: 24 Plaetze. Pegel aus der erwarteten Ueberlappung, nicht aus der Zahl der gerade aktiven Koerner.
struct Koerner
{
    static constexpr int B = 1 << 18, G = 24; std::vector<float> b[2]; struct K { bool an = false; double p = 0, r = 1; int i = 0, n = 1; float l = 0, rr = 0; } k[G]; Zufall z; int w = 0; double naechst = 0; float dauer = .11f, dichte = 14, streu = .35f, rueck = .2f, fb = .2f, okt = 0, st = 0; Bq hp[2]; bool neon = false; float yl = 0, yr = 0; double raster = 0;
    void init() { z.s = 4711; for (auto& v : b) v.assign (B, 0); for (auto& h : hp) h.bw (150, true); }
    void run (float l, float r, float& L, float& R)
    {
        b[0][w] = (float) hp[0].run (l + std::tanh (yl * fb)); b[1][w] = (float) hp[1].run (r + std::tanh (yr * fb));
        if ((naechst -= 1) <= 0)
        {
            naechst += raster > 0 ? raster : SR / dichte * (1 + streu * .8 * z.b());
            for (int gi = 0; gi < (neon ? 8 : G); ++gi) { auto& g = k[gi]; if (g.an) continue; g.an = true; g.i = 0; g.n = (int) (dauer * SR * (neon ? 1 : 1 + .3 * z.b())); double q = std::pow (2., (st + (z.u() < okt ? 12 : 0)) / 12); const bool zurueck = z.u() < rueck;
                const double ab = 4 + std::max (0., zurueck ? 0. : (q - 1) * g.n) + z.u() * streu * .8 * SR; g.p = w - ab; g.r = zurueck ? -q : q; const float pan = (z.b() * .8f + 1) * (float) PI / 4; g.l = std::cos (pan) * 1.414f; g.rr = std::sin (pan) * 1.414f; break; }
        }
        float a = 0, c = 0; int n = 0;
        for (auto& g : k) { if (! g.an) continue; ++n; const double f = std::floor (g.p); const int i = (int) f; const float t = (float) (g.p - f), h = .5f - .5f * (float) std::cos (2 * PI * g.i / g.n); auto rd = [&] (std::vector<float>& v) { const float y0 = v[(i - 1) & (B - 1)], y1 = v[i & (B - 1)], y2 = v[(i + 1) & (B - 1)], y3 = v[(i + 2) & (B - 1)]; return y1 + .5f * t * (y2 - y0 + t * (2 * y0 - 5 * y1 + 4 * y2 - y3 + t * (3 * (y1 - y2) + y3 - y0))); }; a += rd (b[0]) * h * g.l; c += rd (b[1]) * h * g.rr; g.p += g.r; if (++g.i >= g.n) g.an = false; }
        const float ue = (float) (raster > 0 ? dauer * SR / raster : dauer * dichte), nm = neon ? 1 / std::sqrt ((float) std::max (1, n)) : 1.f / std::sqrt (std::max (.375f, ue * .375f)); L = yl = a * nm; R = yr = c * nm; w = (w + 1) & (B - 1);
    }
};
}
