#pragma once
// Patterns of the arpeggiator (order "Hybrid 4", docs/Hybrid-Plan.md, section 7.3): up to 32 steps, each with a chord tone, an octave, a velocity, a length up to a tie, a roll, a chance and, instead
// of the single tone, the whole chord struck upwards or downwards. A step is one 64 bit word: the audio thread reads the patterns of the user while they are drawn, one step is always whole.
#include "Motion.h"
#include "PlayParams.h"
#include <array>
#include <atomic>
#include <cstdint>

namespace wts
{
struct ArpStep
{
    static constexpr int kTie = 21;      // lengths 1 to 20 are twentieths of the step; 21: into the next one that sounds
    bool on = false; int tone = 0, oct = 0, vel = 100, len = 12, roll = 1, prob = 100, chord = 0, strum = 0;      // tone 0 = the lowest key; chord 0 single, 1 upwards, 2 downwards; strum in ms over the whole chord
    constexpr uint64_t packed() const noexcept
    {
        return (uint64_t) (on ? 1 : 0) | (uint64_t) tone << 1 | (uint64_t) (oct + 2) << 4 | (uint64_t) vel << 7 | (uint64_t) len << 14 | (uint64_t) (roll - 1) << 19 | (uint64_t) prob << 21 | (uint64_t) chord << 28 | (uint64_t) strum << 30;
    }
    static constexpr ArpStep from (uint64_t w) noexcept      // whatever a project holds becomes a step that can be played
    {
        auto part = [w] (int at, int bits) { return (int) (w >> at & ((1u << bits) - 1u)); }; auto in = [] (int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }; ArpStep s;
        s.on = part (0, 1) != 0; s.tone = part (1, 3); s.oct = in (part (4, 3) - 2, -2, 2); s.vel = in (part (7, 7), 1, 127); s.len = in (part (14, 5), 1, kTie); s.roll = 1 + part (19, 2); s.prob = in (part (21, 7), 0, 100); s.chord = in (part (28, 2), 0, 2); s.strum = in (part (30, 6), 0, 60); return s;
    }
    static constexpr uint64_t kEmpty = (uint64_t) 2 << 4 | (uint64_t) 100 << 7 | (uint64_t) 12 << 14 | (uint64_t) 100 << 21;
};
struct ArpPattern
{
    static constexpr int kMost = 32; int n = 16; std::array<uint64_t, kMost> s; constexpr ArpPattern() : s {} { for (auto& w : s) w = ArpStep::kEmpty; }
    bool operator== (const ArpPattern&) const = default;
    bool sounds (int len) const noexcept { for (int k = 0; k < len; ++k) if ((s[(size_t) k] & 1u) != 0) return true; return false; }
};
struct SharedArpPattern      // one of the user's: written by the window, read by the audio thread step by step
{
    std::atomic<int> n { 16 }; std::array<std::atomic<uint64_t>, ArpPattern::kMost> s; SharedArpPattern() { set ({}); }
    void set (const ArpPattern& p) noexcept { n.store (std::min (ArpPattern::kMost, std::max (1, p.n))); for (size_t k = 0; k < s.size(); ++k) s[k].store (ArpStep::from (p.s[k]).packed()); }
    ArpPattern get() const noexcept { ArpPattern p; p.n = n.load (std::memory_order_relaxed); for (size_t k = 0; k < s.size(); ++k) p.s[k] = s[k].load (std::memory_order_relaxed); return p; }
};

// The 24 patterns of the house, in the order of pln::pattern. Number one is the one Louis has heard (Tools/hybrid_prototyp/notes.py, "P"); all others are not heard by anybody yet.
inline std::array<ArpPattern, kNumArpWorks> makeArpWorks()
{
    std::array<ArpPattern, kNumArpWorks> all; int w = 0, at = 0; auto begin = [&] (int n) { all[(size_t) w].n = n; at = 0; }; auto end = [&] { ++w; };
    auto hit = [&] (int tone, int vel, int len = 12, int oct = 0, int roll = 1, int prob = 100, int chord = 0, int strum = 0) { all[(size_t) w].s[(size_t) at++] = ArpStep { true, tone, oct, vel, len, roll, prob, chord, strum }.packed(); }; auto rest = [&] (int n = 1) { at += n; };
    auto rhythm = [&] (const char* mask, const int* tones, int numTones) { int k = 0; for (const char* c = mask; *c != 0; ++c) if (*c == '.') rest(); else { const int t = tones[k++ % numTones]; hit (t & 7, *c == 'X' ? 118 : *c == 'x' ? 92 : 66, *c == 'X' ? 16 : 11, t >> 3); } };      // tone + 8 per octave
    auto euclid = [&] (int hits, int n, const int* tones, int numTones, int turn) { int k = 0; for (int i = 0; i < n; ++i) if (((i + turn) * hits) % n < hits) { const int t = tones[k % numTones]; hit (t & 7, k % 4 == 0 ? 116 : k % 2 == 0 ? 92 : 74, k % 4 == 0 ? 16 : 11, t >> 3); ++k; } else rest(); };
    begin (14); hit (0, 122, 18); hit (2, 64); rest(); hit (1, 96, 12, 1); hit (3, 80); rest(); hit (0, 118, 10, 1, 2); hit (2, 60); hit (1, 88, 18); rest(); hit (3, 110, 12, 1); hit (2, 70, 12, 1); hit (0, 100, 10, 0, 3); hit (3, 76); end();      // Vierzehn
    { const int t[] { 0, 1, 2, 0, 3, 1 }; begin (16); rhythm ("X..x..x.X..x..x.", t, 6); end(); }                       // Tresillo
    { const int t[] { 0, 2, 1, 3, 2 }; begin (16); rhythm ("X.xo.xo.X.xo.xx.", t, 5); end(); }                          // Cinquillo
    { const int t[] { 0, 1, 2, 3, 4 }; begin (8); euclid (5, 8, t, 5, 0); end(); }                                      // Fuenf in Acht
    { const int t[] { 0, 2, 1, 3, 2, 4, 1 }; begin (16); euclid (7, 16, t, 7, 0); end(); }                              // Sieben in Sechzehn
    { const int t[] { 0, 1, 2, 1, 3, 2, 4, 2, 1 }; begin (16); euclid (9, 16, t, 9, 0); end(); }                        // Neun in Sechzehn
    { const int t[] { 0, 1, 2, 3, 1, 2, 3, 4, 2, 3, 5 }; begin (16); euclid (11, 16, t, 11, 0); end(); }                // Elf in Sechzehn
    { const int t[] { 0, 2, 1, 2 }; begin (16); rhythm ("..Xo..xo..Xo..xx", t, 4); end(); }                             // Offbeat
    { const int t[] { 0, 1, 2 }; begin (16); rhythm ("X.ooX.oox.ooX.ox", t, 3); end(); }                                // Galopp
    { const int t[] { 0, 1, 2, 1, 2, 3, 2, 3, 4, 3, 4, 5, 4, 5, 6, 7 }; begin (16); rhythm ("XooxooxooxooXoox", t, 16); end(); }      // Treppe
    { const int t[] { 0, 2, 0, 3, 0, 4, 0, 5, 0, 5, 0, 4, 0, 3, 0, 2 }; begin (16); rhythm ("XoxoxoxoXoxoxoxo", t, 16); end(); }      // Pendel
    begin (16); { int a = 1, b = 1; for (int k = 0; k < 16; ++k) { const bool strong = k == 0 || k == 1 || k == 2 || k == 4 || k == 7 || k == 12; hit (a % 5, strong ? 116 : 68, strong ? 16 : 9); const int c = (a + b) % 1000; a = b; b = c; } } end();      // Fibonacci: the tones a_k mod 5, the accents on its first numbers
    begin (16); { int a = 7; for (int k = 0; k < 16; ++k) { hit (a % 5, a % 2 != 0 ? 112 : 74, a % 2 != 0 ? 16 : 9, a > 30 ? 1 : 0); a = a % 2 != 0 ? 3 * a + 1 : a / 2; } } end();                              // Collatz from 7
    begin (16); for (int d : { 3, 1, 4, 1, 5, 9, 2, 6, 5, 3, 5, 8, 9, 7, 9, 3 }) hit (d % 6, 60 + 6 * d, 6 + d, d >= 6 ? 1 : 0); end();                                                            // Pi
    { const int t[] { 0, 2, 1, 3, 0, 2, 4, 1 }; begin (13); rhythm ("X.xoX.xo.xoxo", t, 8); end(); }                    // Dreizehn
    { const int t[] { 0, 1, 2, 3, 2, 1, 4 }; begin (10); rhythm ("X.xo.Xox.x", t, 7); end(); }                          // Zehn gegen vier
    { const int t[] { 0, 1, 2, 0, 2, 3, 0, 3, 4, 3, 2, 1 }; begin (12); rhythm ("XooxooXooxoo", t, 12); end(); }        // Zwoelf Triolen (Tempo 1/16T or 1/8T)
    { const int t[] { 0, 8, 1, 9, 0, 8, 2, 10 }; begin (16); rhythm ("XoxoXoxoXoxoXoxx", t, 8); end(); }                // Oktavsprung
    begin (16); hit (0, 118, 16); rest(); hit (1, 84, 12, 0, 2); rest(); hit (2, 96); rest(); hit (0, 88, 12, 0, 3); hit (1, 70); hit (0, 116, 16); rest(); hit (2, 84, 12, 0, 2); rest(); hit (3, 92); hit (1, 66); hit (2, 104, 16, 0, 4); rest(); end();      // Wirbel
    begin (16); hit (0, 116, ArpStep::kTie); rest(); hit (2, 90, ArpStep::kTie); hit (1, 78, 14); rest(); hit (3, 100, ArpStep::kTie); hit (3, 84, ArpStep::kTie); hit (1, 78, 12); hit (0, 112, ArpStep::kTie); hit (0, 96, ArpStep::kTie); hit (2, 92, 14); rest(); hit (4, 104, ArpStep::kTie); rest(); hit (2, 82, ArpStep::kTie); hit (1, 74, 14); end();      // Bindungen
    begin (16); hit (0, 116, 14, 0, 1, 100, 1, 0); rest (2); hit (0, 92, 9, 0, 1, 100, 1, 0); rest (2); hit (0, 106, 14, 0, 1, 100, 1, 8); rest (3); hit (0, 100, 10, 0, 1, 100, 1, 0); rest(); hit (0, 84, 9, 0, 1, 100, 2, 0); rest(); hit (0, 110, 16, 1, 1, 100, 1, 12); rest(); end();      // Akkordschlag
    begin (16); hit (0, 108, ArpStep::kTie, 0, 1, 100, 1, 60); rest (3); hit (3, 70); hit (4, 74); hit (5, 80); rest(); hit (0, 96, ArpStep::kTie, 1, 1, 100, 2, 60); rest (3); hit (5, 74); hit (4, 68); hit (2, 66); rest(); end();                                      // Harfe
    begin (16); hit (0, 114, 14); hit (1, 78); hit (2, 88); rest(); hit (1, 96, 16); rest (3); hit (2, 108, 14, 1); hit (1, 76, 12, 1); hit (0, 86, 12, 1); rest(); hit (3, 96, 18); rest (3); end();                                                                          // Frage und Antwort
    begin (16); for (int k = 0; k < 16; ++k) { static constexpr int t[16] { 4, 2, 5, 1, 3, 6, 0, 4, 2, 7, 3, 1, 5, 2, 6, 3 }; hit (t[k], 56 + (k * 29) % 44, 7, 1, k == 9 ? 2 : 1, k % 4 == 0 ? 85 : 30 + (k * 17) % 40); } end();                                      // Regen
    return all;
}
inline const std::array<ArpPattern, kNumArpWorks> kArpWorks = makeArpWorks();      // made while the program is loaded, never by the audio thread

// the constant is chosen so that already the first bars keep close to the chance that is asked for
inline uint32_t arpDraw (long long k) noexcept { uint32_t x = (uint32_t) k * 0x9E3779B1u ^ 0x00E6A305u; x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; return x ^ (x >> 16); }
inline bool arpPlays (long long k, float chance) noexcept { return chance >= 1.0f || (float) (arpDraw (k) >> 8) * (1.0f / 16777216.0f) < chance; }      // the same place in the song, the same decision

// Suggestion for an own pattern: the number sequences of the step modulator as heights, the strongest values as accents, the lowest as rests
inline ArpPattern suggestArp (int sequence, int variant, int n) noexcept
{
    float v[kMaxSteps] {}; ArpPattern p; p.n = std::min (ArpPattern::kMost, std::max (2, n)); suggestSteps (sequence, variant, p.n, v); float lo = 1.0f, hi = -1.0f; for (int k = 0; k < p.n; ++k) { lo = std::min (lo, v[k]); hi = std::max (hi, v[k]); }
    for (int k = 0; k < p.n; ++k)
    {
        const float x = hi - lo > 1.0e-6f ? (v[k] - lo) / (hi - lo) : 1.0f; ArpStep s; s.on = sequence == sqEuclid ? x > 0.5f : x > 0.12f || k == 0; s.tone = sequence == sqEuclid ? (int) (arpDraw (k + 64LL * variant) % 5u) : std::min (7, (int) (x * 5.99f)); s.vel = k % 4 == 0 ? 114 : 70 + (int) (30.0f * x); s.len = k % 4 == 0 ? 16 : 10; p.s[(size_t) k] = s.packed();
    }
    return p;
}
}
