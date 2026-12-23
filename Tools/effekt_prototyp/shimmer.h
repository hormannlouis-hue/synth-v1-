#pragma once
// Sauberer Shimmer: Oktave ueber dem Hallausgang durch Phasenverdopplung (ganzzahlig, also exakt), zurueck in den Halleingang.
// Eine Frequenz kann im Kreis nur steigen (f -> 2f) und endet am Tiefpass: der Kreis kann sich nicht aufschaukeln.
#include "fx2.h"
#include <complex>
#include <vector>
namespace fx
{
struct Oktave
{
    static constexpr int N = 4096, H = 512, K = N / 2; using C = std::complex<float>;
    std::vector<float> in, win, wout, out; std::vector<C> a, tw; int w = 0, cnt = 0, rd = 0;
    void init()
    {
        in.assign (N, 0); out.assign (2 * K, 0); win.resize (N); wout.resize (K); a.resize (N); tw.resize (N / 2); w = cnt = rd = 0;
        for (int i = 0; i < N; ++i) win[i] = .5f - .5f * (float) std::cos (2 * PI * i / N);
        for (int i = 0; i < K; ++i) wout[i] = .5f - .5f * (float) std::cos (2 * PI * i / K);
        for (int i = 0; i < N / 2; ++i) tw[i] = std::polar (1.f, (float) (-2 * PI * i / N));
    }
    void fft (C* x, int n, bool inv)
    {
        for (int i = 1, j = 0; i < n; ++i) { int b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (x[i], x[j]); }
        for (int l = 2; l <= n; l <<= 1) { const int s = N / l; for (int i = 0; i < n; i += l) for (int k = 0; k < l / 2; ++k) { const C t = inv ? std::conj (tw[k * s]) : tw[k * s], u = x[i + k], v = x[i + k + l / 2]; const C p (v.real() * t.real() - v.imag() * t.imag(), v.real() * t.imag() + v.imag() * t.real()); x[i + k] = u + p; x[i + k + l / 2] = u - p; } }
    }
    float run (float x)            // ein Kanal; Verzoegerung 3072 Proben (64 ms), sie dient als Vorverzoegerung des Shimmers
    {
        in[w] = x; w = (w + 1) & (N - 1);
        if (++cnt == H)
        {
            cnt = 0; for (int i = 0; i < N; ++i) a[i] = in[(w + i) & (N - 1)] * win[i];
            fft (a.data(), N, false);
            // Bezug Fenstermitte: Faktor (-1)^k. Bins unter fs/4 werden zur halb so langen Ruecktransformation: das IST die Oktave.
            for (int k = 0; k < K; ++k) { C z (0, 0); if (k > 0 && k < N / 4) { z = (k & 1) ? -a[k] : a[k]; const float m = std::abs (z); z = m > 1e-12f ? z * z / m : C (0, 0); if (k & 1) z = -z; } a[k] = z; }
            fft (a.data(), K, true); const float g = 2.f / (float) N / 1.5f;
            for (int i = 0; i < K; ++i) out[(rd + i) & (2 * K - 1)] += a[i].real() * wout[i] * g;
        }
        const float y = out[rd]; out[rd] = 0; rd = (rd + 1) & (2 * K - 1); return y;
    }
};
struct Shimmer
{
    Hall2 hall; Oktave o[2]; Bq hp[2], lp[2]; float bl = 0, br = 0, g = 1;
    void init (double amount) { g = (float) amount; for (int q = 0; q < 2; ++q) { o[q].init(); hp[q].bw (350, true); lp[q].bw (5200, false); } }
    void run (float l, float r, float& L, float& R) { hall.run (l + g * bl, r + g * br, L, R); bl = (float) lp[0].run (hp[0].run (o[0].run (L))); br = (float) lp[1].run (hp[1].run (o[1].run (R))); }
};
}
