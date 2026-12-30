#include "Motion.h"
#include "MelodyCore.h"
#include <numeric>

namespace wts
{
int suggestSteps (int sequence, int variant, int n, float* out) noexcept
{
    n = std::max (1, std::min (n, kMaxSteps)); variant = std::abs (variant);
    auto spread = [&] (const int* a, int lo, int hi) { for (int i = 0; i < n; ++i) out[i] = hi > lo ? 2.0f * (float) (a[i] - lo) / (float) (hi - lo) - 1.0f : 0.0f; };
    int a[kMaxSteps] {}, used = 0;
    switch (sequence)
    {
        case sqEuclid:                                                  // pulses spread as evenly as possible; a pulse is loudest where the gap before it was long
        {
            const int most = std::max (1, n - 1), least = std::min (most, std::max (2, n / 5));
            const int k = least + variant % std::max (1, most - least + 1), turn = (variant / 7) % n; used = k;
            for (int i = 0; i < n; ++i) out[i] = ((i + turn) * k) % n < k ? 1.0f : -1.0f;
            return used;
        }
        case sqFibonacci:
        {
            static constexpr int mods[] = { 5, 7, 8, 9, 11, 13, 12, 10 }; const int m = mods[variant % 8]; used = m;
            int x = 0, y = 1; for (int i = 0; i < n; ++i) { a[i] = x; const int z = (x + y) % m; x = y; y = z; }
            spread (a, 0, m - 1); return used;
        }
        case sqCollatz:                                                 // 3n+1: the height of the number (in octaves); a new start number once it has arrived at 1
        {
            static constexpr int starts[] = { 27, 7, 9, 11, 15, 25, 31, 19, 33, 41 }; long long x = used = starts[variant % 10]; int next = used + 2;
            float lo = 1.0e9f, hi = -1.0e9f;
            for (int i = 0; i < n; ++i)
            {
                out[i] = (float) std::log2 ((double) x); lo = std::min (lo, out[i]); hi = std::max (hi, out[i]);
                if (x <= 1) { x = next; next += 2; } else x = (x & 1) != 0 ? 3 * x + 1 : x / 2;
            }
            for (int i = 0; i < n; ++i) out[i] = hi > lo ? 2.0f * (out[i] - lo) / (hi - lo) - 1.0f : 0.0f;
            return used;
        }
        default:
        {
            const char* pi = mel::constDigitString (0); used = variant % 500;
            for (int i = 0; i < n; ++i) { const char c = pi[used + i]; a[i] = c >= '0' && c <= '9' ? c - '0' : 0; }
            spread (a, 0, 9); return used;
        }
    }
}

int offsetLength (int steps, int melodyLength) noexcept
{
    steps = std::max (3, std::min (steps, kMaxSteps)); melodyLength = std::max (1, melodyLength);
    if (std::gcd (steps, melodyLength) != steps) return steps;           // runs against the melody already
    for (int k = steps >= 8 ? steps - 3 : std::max (3, steps - 1); k >= 3; --k) if (melodyLength % k != 0) return k;
    return steps < kMaxSteps ? steps + 1 : steps - 1;
}
}
