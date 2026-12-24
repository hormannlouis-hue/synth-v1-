#pragma once
// Prototyp Faltung: gleich grosse Teile (256), Laufzeit 256 Proben nur im nassen Weg. Links und rechts je eigene Impulsantwort.
#include "spektral.h"
namespace fx
{
struct Falt
{
    int P = 256; Fft F; int n = 0, f = 0, c = 0; std::vector<float> hr[2], hi[2], xr[2], xi[2], in[2], out[2]; std::vector<C> a; std::vector<float> sr, si;
    void init (const std::vector<float>& l, const std::vector<float>& r, int teil = 256) { P = teil; F.init (2 * P); a.resize (2 * P); n = (int) ((l.size() + P - 1) / P); const std::vector<float>* q[2] = { &l, &r }; for (int ch = 0; ch < 2; ++ch) { for (auto* v : { &hr[ch], &hi[ch], &xr[ch], &xi[ch] }) v->assign ((size_t) n * (P + 8), 0); in[ch].assign (2 * P, 0); out[ch].assign (P, 0); for (int p = 0; p < n; ++p) { for (int i = 0; i < 2 * P; ++i) { size_t j = (size_t) p * P + i; a[i] = i < P && j < q[ch]->size() ? (*q[ch])[j] : 0.f; } F.run (a.data(), false); for (int k = 0; k <= P; ++k) { hr[ch][(size_t) p * (P + 8) + k] = a[k].real() / (2 * P); hi[ch][(size_t) p * (P + 8) + k] = a[k].imag() / (2 * P); } } } }
    void run (float l, float r, float& L, float& R)
    {
        in[0][P + c] = l; in[1][P + c] = r; L = out[0][c]; R = out[1][c];
        if (++c == P) { c = 0; for (int ch = 0; ch < 2; ++ch) { for (int i = 0; i < 2 * P; ++i) a[i] = in[ch][i]; F.run (a.data(), false); float *X = &xr[ch][(size_t) f * (P + 8)], *Y = &xi[ch][(size_t) f * (P + 8)]; for (int k = 0; k <= P; ++k) { X[k] = a[k].real(); Y[k] = a[k].imag(); }
            sr.assign (P + 8, 0); si.assign (P + 8, 0); const int e = P + 8; float *u = sr.data(), *t = si.data(); for (int p = 0; p < n; ++p) { int j = f - p; if (j < 0) j += n; const float *A = &xr[ch][(size_t) j * (P + 8)], *B = &xi[ch][(size_t) j * (P + 8)], *Q = &hr[ch][(size_t) p * (P + 8)], *W = &hi[ch][(size_t) p * (P + 8)]; for (int k = 0; k < e; ++k) { u[k] += A[k] * Q[k] - B[k] * W[k]; t[k] += A[k] * W[k] + B[k] * Q[k]; } }
            for (int k = 0; k <= P; ++k) { a[k] = { sr[k], si[k] }; if (k > 0 && k < P) a[2 * P - k] = { sr[k], -si[k] }; } F.run (a.data(), true); for (int i = 0; i < P; ++i) { out[ch][i] = a[P + i].real(); in[ch][i] = in[ch][P + i]; } } f = (f + 1) % n; }
    }
};
// Zwei Stufen: Anfang in 256er-, Rest in 4096er-Teilen. Der Rest beginnt bei 8192: ein Block sammeln, ein Block Zeit zum Rechnen.
struct Falt2
{
    Falt a, b; bool rest = false; std::vector<float> d[2]; int w = 0;
    void init (const std::vector<float>& l, const std::vector<float>& r) { const size_t g = 8192 - 256, n = l.size(), m = std::min (n, g); a.init ({ l.begin(), l.begin() + m }, { r.begin(), r.begin() + m }); rest = n > g; if (rest) b.init ({ l.begin() + g, l.end() }, { r.begin() + g, r.end() }, 4096); for (auto& v : d) v.assign (4096, 0); }
    void run (float l, float r, float& L, float& R) { a.run (l, r, L, R); if (! rest) return; float x, y; b.run (l, r, x, y); L += d[0][w]; R += d[1][w]; d[0][w] = x; d[1][w] = y; w = (w + 1) & 4095; }
};
}
