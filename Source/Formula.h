#pragma once
// Formulas for own wavetables ("Tabelle", docs/Hybrid-Plan.md, section 5.3), in the notation other wavetable editors use, so that formulas can be pasted. Own small parser, pure C++.
// Wave: x (-1..1) and w (0..1) over one cycle, y (0..1) and z (-1..1) over the 64 frames. Partials: a formula with q (1..512) gives levels instead of a wave.
// Nothing here can hang: text, depth and number of steps are limited, there are no loops in the language, and every frame costs the same.
#include <cstdint>
#include <string>
#include <vector>

namespace wts::formula
{
inline constexpr int kMaxText = 1000, kMaxDepth = 48, kMaxSteps = 256, kMaxStack = 64;
struct Program
{
    struct Step { uint8_t op = 0; double value = 0.0; };
    std::vector<Step> steps; bool partials = false, reads = false;      // partials: q is in it; reads: `in` or `sel` is
    bool ok = false; std::string error; int at = 0;      // error: German, for the user; at: character it belongs to
};
Program compile (const std::string& text);
// n values at once. Wave: x[i] = 2 w - 1 with w = i / n. Partials: q = i + 1. in, sel: n values of the table as it was, at this frame and at the chosen one (nullptr = 0). Whatever is no number becomes 0; returns how many were fine.
int evaluate (const Program&, double y, int frame, int n, double* out, const double* in = nullptr, const double* sel = nullptr);

struct Example { const char* name; const char* text; };
extern const Example kExamples[]; extern const int kNumExamples;
}
