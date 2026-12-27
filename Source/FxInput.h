#pragma once
// What "WT Synth FX" has to work out for itself, because there are no voices that could tell it: where a sound begins, whether something is sounding, which chord is meant.
// Everything moves per sample, so the block size changes nothing. Own code, no JUCE.
#include "FxModule.h"
#include "MelodyEcho.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace wts
{
// Beginnings of sounds in a signal, and a gate that is open while something sounds. A beginning is where the envelope rises well above the quietest moment shortly before it.
class OnsetFinder
{
public:
    void prepare (double sampleRate) noexcept
    {
        auto c = [sampleRate] (double sec) { return (float) (1.0 - std::exp (-1.0 / (sec * sampleRate))); };
        fastUp = c (0.0005); fastDown = c (0.030); slowUp = c (0.040); apart = (int) (0.070 * sampleRate); linger = (int) (0.030 * sampleRate); reset();
    }
    void reset() noexcept { fast = slow = 0.0f; since = 1 << 28; quiet = 1 << 28; armed = true; open = false; }
    bool step (float l, float r) noexcept                                // true at the sample where a sound begins
    {
        const float x = std::max (std::abs (l), std::abs (r)); fast += (x - fast) * (x > fast ? fastUp : fastDown); slow = fast < slow ? fast : slow + (fast - slow) * slowUp;
        if (since < 1 << 28) ++since;
        if (fast > kOpen) { open = true; quiet = 0; } else if (fast < kShut && open) { if (++quiet > linger) open = false; }
        if (fast < 1.0e-9f) fast = 0.0f; if (slow < 1.0e-9f) slow = 0.0f;
        if (! armed) { armed = fast < 1.3f * slow + kFloor; return false; }
        if (! (fast > 1.9f * slow + kFloor) || since < apart) return false;
        armed = false; since = 0; return true;
    }
    bool sounding() const noexcept { return open; }
private:
    static constexpr float kFloor = 0.004f, kOpen = 0.0056f, kShut = 0.0028f;      // -48, -45 and -51 dBFS
    float fast = 0, slow = 0, fastUp = 1, fastDown = 1, slowUp = 1; int apart = 0, linger = 0, since = 0, quiet = 0; bool armed = true, open = false;
};

// The notes of the chord hall: those that arrive as MIDI. As long as none has come since the start of the song, the triad of the key that is set.
class InputChord
{
public:
    void reset() noexcept { n = 0; played = false; due = true; }
    void followKey() noexcept { if (played && n == 0) { played = false; due = true; } }      // the song starts
    void setKey (int root, unsigned mask) noexcept { if (root != keyRoot || mask != keyMask) { keyRoot = root; keyMask = mask; if (! played) due = true; } }
    void on (int note) noexcept
    {
        off (note); if (n == kChordNotes) { std::copy (held + 1, held + n, held); --n; }      // too many: the oldest one goes
        held[n++] = (int8_t) note; played = due = true;
    }
    void off (int note) noexcept { for (int k = 0; k < n; ++k) if (held[k] == note) { std::copy (held + k + 1, held + n, held + k); --n; due = true; return; } }
    void allOff() noexcept { if (n > 0) due = true; n = 0; }
    bool changed() const noexcept { return due; }
    ChordEvent take (int at) noexcept
    {
        due = false; ChordEvent e; e.at = at;
        if (played) { e.n = n; std::copy (held, held + n, e.note); return e; }
        auto in = [this] (int semitones) { return (keyMask >> semitones & 1u) != 0; };
        const int low = 48 + keyRoot, third = in (3) ? 3 : in (4) ? 4 : in (2) ? 2 : 5, fifth = in (7) ? 7 : in (6) ? 6 : 8;
        for (int k : { low, low + third, low + fifth, low + 12 }) if (e.n < kChordNotes) e.note[e.n++] = (int8_t) k;
        return e;
    }
private:
    int8_t held[kChordNotes] {}; int n = 0, keyRoot = 0; unsigned keyMask = 0b010110101101; bool played = false, due = true;
};

// The untouched input, late by the latency of the chain: what is heard while the host bypasses the plug-in. The way over takes 10 ms.
class BypassLine
{
public:
    void prepare (double sampleRate, int latency) { late = latency; step = (float) (1.0 / (0.010 * sampleRate)); for (auto& c : line) c.assign (kLength, 0.0f); reset(); }
    void reset() noexcept { for (auto& c : line) std::fill (c.begin(), c.end(), 0.0f); at = 0; g = 0.0f; }
    // in front of the chain: keeps the input and fades what the chain gets; behind it: brings in what was kept. Both have to see the same samples.
    void before (float* l, float* r, int n, bool bypass) noexcept
    {
        gWas = g; for (int i = 0; i < n; ++i) { const auto k = (size_t) ((at + i) & (kLength - 1)); line[0][k] = l[i]; line[1][k] = r[i]; move (bypass); if (g > 0.0f) { const float w = 1.0f - fxSmoothstep (g); l[i] *= w; r[i] *= w; } }
    }
    void behind (float* l, float* r, int n, bool bypass) noexcept
    {
        g = gWas; for (int i = 0; i < n; ++i) { move (bypass); if (g > 0.0f) { const auto k = (size_t) ((at + i - late) & (kLength - 1)); const float w = fxSmoothstep (g); l[i] = g >= 1.0f ? line[0][k] : l[i] + w * (line[0][k] - l[i]); r[i] = g >= 1.0f ? line[1][k] : r[i] + w * (line[1][k] - r[i]); } }
        at = (at + n) & (kLength - 1);
    }
    static constexpr int kLength = 1024, kMost = kLength / 2;            // kMost: the longest piece in one go
private:
    void move (bool bypass) noexcept { g = bypass ? std::min (1.0f, g + step) : std::max (0.0f, g - step); }
    std::vector<float> line[2]; int late = 0, at = 0; float g = 0.0f, gWas = 0.0f, step = 0.002f;
};
}
