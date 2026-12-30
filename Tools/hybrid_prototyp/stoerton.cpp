#define main hidden_main
#include "hybrid.cpp"
#undef main
// finite slopes and the mip level of the steepest place
static double bendE (double p, double k) { return std::abs (k) < 1e-3 ? p : (std::exp (k * p) - 1) / (std::exp (k) - 1); }
int main() { const auto& T = classic(); const int N = 65536;
  auto run = [&] (double inc, auto&& w, double slope, int os, int kind) { std::vector<double> y ((size_t) N); Half hb; double p = 0; Adaa q; q.type = sSine; for (int i = -4096; i < N; ++i) { double z[2]; for (int k = 0; k < os; ++k) { double x = rdT (T, w (p), .667, inc / os * slope); if (kind == 1) x = q.run (5 * x); if (kind == 2) x = std::sin (5 * x); z[k] = x; p += inc / os; p -= std::floor (p); } const double v = os == 1 ? z[0] : hb.run (z[0], z[1]); if (i >= 0) y[(size_t) i] = v; } return alias (y, inc); };
  for (double note : { 48., 72., 96. }) { const int b = (int) std::lround (hz (note) / SR * N) | 1; const double inc = (double) b / N; std::printf ("Note %.0f\n", note);
    for (double k : { 2., 4. }) { auto f = [k] (double p) { return p < .5 ? .5 * bendE (2 * p, k) : 1 - .5 * bendE (2 - 2 * p, k); }; auto g = [k] (double p) { return p < .5 ? .5 * bendE (2 * p, -k) : 1 - .5 * bendE (2 - 2 * p, -k); }; const double s = k / (1 - std::exp (-k)); std::printf ("  Biegen+ exp %.0f: mip 1 %.1f/%.1f, mip steil %.1f/%.1f | Biegen- : %.1f/%.1f, steil %.1f/%.1f\n", k, run (inc, f, 1, 1, 0), run (inc, f, 1, 2, 0), run (inc, f, s, 1, 0), run (inc, f, s, 2, 0), run (inc, g, 1, 1, 0), run (inc, g, 1, 2, 0), run (inc, g, s, 1, 0), run (inc, g, s, 2, 0)); }
    { const double m = .1; auto f = [m] (double p) { return p < m ? .5 * p / m : .5 + .5 * (p - m) / (1 - m); }; std::printf ("  Asym .8: mip 1 %.1f/%.1f, steil %.1f/%.1f\n", run (inc, f, 1, 1, 0), run (inc, f, 1, 2, 0), run (inc, f, .5 / m, 1, 0), run (inc, f, .5 / m, 2, 0)); }
    auto id = [] (double p) { return p; }; std::printf ("  Saege in Sinusfalter x5: roh %.1f/%.1f, ADAA %.1f/%.1f, 2x+ADAA+eine Oktave dunklere Tabelle %.1f\n", run (inc, id, 1, 1, 2), run (inc, id, 1, 2, 2), run (inc, id, 1, 1, 1), run (inc, id, 1, 2, 1), run (inc, id, 4, 2, 1)); } }
