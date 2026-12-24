#include "faltung.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <fstream>
using namespace fx;
int main (int c, char** v)
{
    std::ifstream f (v[1], std::ios::binary); f.seekg (0, std::ios::end); const size_t n = (size_t) f.tellg() / 8; f.seekg (0); std::vector<float> x (2 * n), o (2 * n); f.read ((char*) x.data(), n * 8);
    const std::string m = v[3]; auto P = [&] (int i, double d) { return i < c ? std::atof (v[i]) : d; };
    if (m == "bild") { Standbild s; s.init ((float) P (5, .3), (float) P (6, 3)); std::vector<double> t; std::ifstream q (v[4]); double a; while (q >> a) t.push_back (a * SR); size_t j = 0; for (size_t i = 0; i < n; ++i) { while (j < t.size() && std::abs (t[j]) <= i) { if (t[j] < 0) for (auto& x : s.b) x.ziel = 0; else s.ausloesen(); ++j; } s.run (x[2 * i], x[2 * i + 1], o[2 * i], o[2 * i + 1]); } }
    else if (m == "wisch") { Verwischen s; s.init ((float) P (4, 3), (float) P (5, 0), (float) P (6, .15)); for (size_t i = 0; i < n; ++i) s.run (x[2 * i], x[2 * i + 1], o[2 * i], o[2 * i + 1]); }
    else if (m == "techo") { TeiltonEcho s; s.init (P (4, 6000), (int) P (5, 8), (int) P (6, 0), (float) P (7, .5)); for (size_t i = 0; i < n; ++i) s.run (x[2 * i], x[2 * i + 1], o[2 * i], o[2 * i + 1]); }
    else if (m == "ton") { Tonhoehe s; s.init (P (4, 12), (int) P (5, 8192)); for (size_t i = 0; i < n; ++i) s.run (x[2 * i], x[2 * i + 1], o[2 * i], o[2 * i + 1]); }
    else if (m == "tonecho") { static TonEcho s; s.init (P (4, .375), P (5, 12), (float) P (6, .6)); for (size_t i = 0; i < n; ++i) s.run (x[2 * i], x[2 * i + 1], o[2 * i], o[2 * i + 1]); }
    else if (m == "korn") { static Koerner s; s.init(); s.dauer = (float) P (4, .11); s.dichte = (float) P (5, 14); s.st = (float) P (6, 0); s.streu = (float) P (7, .35); s.rueck = (float) P (8, .2); s.fb = (float) P (9, .2); s.okt = (float) P (10, 0); s.neon = P (11, 0) > 0; s.raster = P (12, 0); for (size_t i = 0; i < n; ++i) s.run (x[2 * i], x[2 * i + 1], o[2 * i], o[2 * i + 1]); }
    else if (m == "falt") { std::ifstream q (v[4], std::ios::binary); q.seekg (0, std::ios::end); size_t k = (size_t) q.tellg() / 8; q.seekg (0); std::vector<float> h (2 * k), a (k), b (k); q.read ((char*) h.data(), k * 8); for (size_t i = 0; i < k; ++i) { a[i] = h[2 * i]; b[i] = h[2 * i + 1]; } Falt2 s; s.init (a, b); for (size_t i = 0; i < n; ++i) s.run (x[2 * i], x[2 * i + 1], o[2 * i], o[2 * i + 1]); }
    else return 5;
    std::ofstream (v[2], std::ios::binary).write ((char*) o.data(), n * 8); return 0;
}
