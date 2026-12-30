#pragma once
// What every module of the effect chain gets per call, and the small tools they share. Own code, no JUCE.
// Rules for all modules: parameters move on the 16-sample grid of the module or per sample, never per block; no allocation outside prepare(); nothing below `fx_bass_hz` gets
// wider or wet (Split); no latency in the dry way.
#include "WayParams.h"
#include "Crossover.h"
#include "MelodyEcho.h"
#include "Motion.h"
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace wts
{
struct FxBlock
{
    float *l = nullptr, *r = nullptr; int n = 0;                          // in place; r is never null for the new modules
    const float* v = nullptr;                                            // plain values: kFxParams, then kWaParams (enums FxP and WaP)
    double bpm = 120.0, ppq = 0.0; bool rolling = false;                  // rolling: the host plays, ppq = its place (in quarters) at the start of the whole block
    const float* mod[kNumFxMod] {};                                      // sum of the matrix per sample, null = target not used
    const float* gate = nullptr;                                         // per sample: 1 while a key is held, null = unknown
    const float *drive = nullptr, *echoMix = nullptr, *echoFb = nullptr, *echoTime = nullptr, *space = nullptr, *revTime = nullptr;      // matrix targets of the older effects
    bool echoModUsed = false; uint32_t modUsed = 0;                      // which of the matrix targets above are in use at all (bit = FxMod)
    const ChordEvent* chord = nullptr; int chordEvents = 0, pos = 0;      // pos: place of l[0] in the block the events count from
    const int* starts = nullptr; int startEvents = 0;                    // where in the block notes begin, played ones as well as those of the arpeggiator and the sequencer
    const int* offs = nullptr; int offEvents = 0;                        // where in the block "all notes off" / "all sound off" arrives
    double song = 0.0, bar = 4.0, barStart = 0.0; bool songOn = false;   // place in the song in quarters like ppq, but also while the melody generator runs on its own; length of a bar and the start of any bar
    bool cut = false;                                                    // the song has just stopped or jumped (true for the first sample of the block)
    const float *melodyL = nullptr, *melodyR = nullptr;                  // the extra voices of the melody echo
    const CurveShape* drawn = nullptr;                                   // curve 2 of the page "Bewegung", for the drawn curve of the distortion
    int late = 0;                                                        // samples the signal has already lost on its way here (latency of the distortion); the host makes up for them, so lines of the beat lie this much later
    bool whole = false;                                                  // the place works on one band only: the module must not split off the bass itself
    bool wetOnly = false;                                                // in the send way: the wet signal alone, mix at full
    const float *wayL[2] {}, *wayR[2] {};                                // what the engine sends to the ways A and B, null = nothing
    FxBlock at (int offset, int m) const noexcept
    {
        FxBlock b = *this; b.n = m; b.pos += offset; b.l += offset; if (b.r != nullptr) b.r += offset;
        for (auto& p : b.mod) if (p != nullptr) p += offset;
        for (auto** p : { &b.gate, &b.drive, &b.echoMix, &b.echoFb, &b.echoTime, &b.space, &b.revTime, &b.melodyL, &b.melodyR, &b.wayL[0], &b.wayL[1], &b.wayR[0], &b.wayR[1] }) if (*p != nullptr) *p += offset;
        return b;
    }
    float m (int which, int i) const noexcept { return mod[which] != nullptr ? mod[which][i] : 0.0f; }
};

// Value that glides to its target, one step per grid tick; the first step after reset() jumps
struct FxGlide
{
    float cur = 0.0f; bool fresh = true;
    void reset() noexcept { fresh = true; }
    float step (float target, float coef) noexcept { if (fresh) { cur = target; fresh = false; } else { cur += (target - cur) * coef; if (std::abs (target - cur) < 1.0e-7f) cur = target; } return cur; }
};
// Straight line from grid point to grid point: to() on the grid, next() per sample
struct FxRamp { float v = 0, d = 0; bool on = false; void to (float t) noexcept { if (! on) { v = t; d = 0; on = true; } else d = (t - v) / 16.0f; } void next() noexcept { v += d; } };
inline float fxCoef (double sec, double sr, int samples = 1) noexcept { return (float) (1.0 - std::exp (-(double) samples / (sec * sr))); }
// A knob that works on the sound directly (level, gain in dB): two glides behind each other, so the curve has no corner, and a straight line between the grid points
struct FxSlide
{
    FxGlide a, b; FxRamp r; float v = 0;
    void reset() noexcept { a.reset(); b.reset(); r.on = false; }
    void to (float t, float coef) noexcept { r.to (b.step (a.step (t, coef), coef)); v = r.v; }
    void next() noexcept { r.next(); v = r.v; }
};

// Lines of the big modules are cleared piece by piece while the module is not in use: a memset of megabytes inside one block would be heard as a dropout
struct FxCleaner
{
    std::vector<float>* line[40] {}; int count = 0, at = 0; size_t pos = 0;
    void add (std::vector<float>& v) noexcept { if (count < 40) line[count++] = &v; }
    void clearList() noexcept { count = 0; begin(); }
    void begin() noexcept { at = 0; pos = 0; }
    size_t left() const noexcept { size_t n = 0; for (int k = at; k < count; ++k) n += line[k]->size(); return n - pos; }
    bool work (size_t floats) noexcept                                   // true = all clean
    {
        while (at < count && floats > 0)
        {
            const size_t m = std::min (floats, line[at]->size() - pos); std::fill_n (line[at]->begin() + (std::ptrdiff_t) pos, m, 0.0f); pos += m; floats -= m;
            if (pos >= line[at]->size()) { ++at; pos = 0; }
        }
        return at >= count;
    }
};

// Stereo split at `fx_bass_hz`: the low part goes round the effect. lo + hi = allpass (flat). 0 Hz: no split at all, the effect gets everything (a place that works on one band only is split outside).
struct FxSplit
{
    Lr4 l, r; FxGlide hz; float set = 0.0f; double sr = 48000.0; bool whole = false;
    void prepare (double s) noexcept { sr = s; reset(); }
    void reset() noexcept { l.reset(); r.reset(); hz.reset(); set = 0.0f; whole = false; }
    void tick (float target) noexcept { whole = ! (target > 0.0f); if (whole) return; const float f = hz.step (target, fxCoef (0.02, sr, 16)); if (f != set) { set = f; l.setFreq (f, sr); r.a1 = l.a1; r.a2 = l.a2; r.a3 = l.a3; } }
    void at (float f) noexcept { if (f != set) { set = f; l.setFreq (f, sr); r.a1 = l.a1; r.a2 = l.a2; r.a3 = l.a3; } }      // here and now, for those who glide by themselves
    void process (float x, float y, float& loL, float& loR, float& hiL, float& hiR) noexcept { if (whole) { loL = loR = 0.0f; hiL = x; hiR = y; return; } l.process (x, loL, hiL); r.process (y, loR, hiR); }
};
// Lines of the beat grid, exact to the sample and the same for every block size. Without a running song it counts by itself.
// The lines are numbered from the start of the song, not from the last bar the host has named: that one moves on with every bar, and the count would start again at the same number.
struct FxGrid
{
    double len = 0, at = 0; long long k = 0, next = 0, s = 0; bool have = false, song = false;
    void reset() noexcept { have = song = false; at = 0; }
    void startNow() noexcept { at = len; }                                // the free count begins here, the next line lies one length away
    // at the start of every piece of a block (i: from this sample on): beats = distance of the lines, offset = where one of them lies.
    // slack: seconds. After a jump (also the end of a loop) or at the start of the song a line that was missed by no more than this still counts, at once
    void begin (const FxBlock& b, int i, double beats, double offset, double sr, double slack = 0.0) noexcept
    {
        const double spq = sr * 60.0 / std::max (10.0, b.bpm), l = std::max (32.0, beats * spq); song = b.songOn; due = false;
        if (! song) { have = false; len = l; return; }
        double ph = offset - beats * std::floor (offset / beats); if (ph > beats - 1.0e-6) ph -= beats;      // where in the beats the lines lie
        const double place = b.song + (b.pos + i) / spq, gone = have ? expect + (double) (s - from) / unit : place; const long long is = (long long) std::llround ((b.song - ph) * spq) + b.pos + i;
        const bool jump = ! have || std::abs (place - gone) * spq > 0.010 * sr || std::abs (ph - phase) > 1.0e-6 || beats != span;
        if (jump || l != len || std::abs (is - s) > 2) s = is;             // the host's numbers wobble by a sample from block to block: the count of samples goes on
        len = l; expect = place; from = s; unit = spq; phase = ph; span = beats;
        long long now = (long long) std::floor ((double) s / len); if (line (now + 1) <= s) ++now; else if (line (now) > s) --now;      // the same rounding as in tick()
        if (jump) { due = s - line (now) <= std::max (2LL, (long long) (slack * sr)); k = now; have = true; }      // in the middle of a step nothing starts
        else if (now > k) { due = true; k = now; }                          // a new tempo has moved the line past us
        else if (now < k - 1) k = now;                                     // (k - 1: the line has had its turn already)
        next = line (k + 1);
    }
    bool tick() noexcept                                                  // once per sample: does a line lie here?
    {
        if (! song) { const bool hit = at <= 0.0; if (hit) at += len; at -= 1.0; return hit; }
        const bool hit = due || s >= next; if (s >= next) next = line (++k + 1); due = false; ++s; return hit;
    }
private:
    long long line (long long j) const noexcept { return (long long) std::llround ((double) j * len); }
    double expect = 0, unit = 1, phase = 0, span = 0; long long from = 0; bool due = false;      // expect: the place in the song where s was `from`
};
inline float fxFlush (float x) noexcept { return std::abs (x) < 1.0e-15f ? 0.0f : x; }
inline float fxSmoothstep (float x) noexcept { x = std::min (1.0f, std::max (0.0f, x)); return x * x * (3.0f - 2.0f * x); }
}
