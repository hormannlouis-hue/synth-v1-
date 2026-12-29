#pragma once
#include <cmath>
#include <algorithm>
#include "Simd.h"

namespace wts
{
struct EnvParams { float attack = 0.005f, decay = 0.3f, sustain = 0.7f, release = 0.2f, hold = 0.0f, relShape = 0.0f; };   // seconds, level 0..1; hold: time at the top before the decay; relShape: like decayShape, for the release

struct AdsrCoefs
{
    float attack = 0.0f, decay = 0.0f, release = 0.0f, sustain = 0.7f, susSmooth = 0.01f, attackStep = 0.0f;
    float shapeA = 0.0f, shapeR = 0.0f, shapeRF = 0.0f; double shapeAD = 0.0, shapeRD = 0.0; bool shaped = false;   // shaped decay: y += (shapeA - y) * shapeR with y = 1 .. 0 over the decay time; off = plain exponential   // attackStep: linear progress per sample of the S-curve attack

    float holdStep = 0.0f, relA = 0.0f, relR = 0.0f; double relAD = 0.0, relRD = 0.0; bool relShaped = false;      // hold: progress per sample, 0 = none; the release as a share of the level it began at, like shapeA/R
    static double curvature (float shape) noexcept { double a = 6.9078 * (1.0 - 1.6 * (double) std::min (1.0f, std::max (-1.0f, shape))); return std::abs (a) < 0.05 ? 0.05 : a; }

    // decayShape -1..1: 0 = the exponential decay as ever; +1 bends it over linear (about 0.6) to a hold that falls late, -1 falls faster at the start.
    // All shapes are down (-60 dB or less) after `decay` seconds.
    static AdsrCoefs make (const EnvParams& p, double sr, float decayShape = 0.0f) noexcept
    {
        auto tc = [sr] (double seconds, double decades60dB) {
            return (float) std::exp (-decades60dB / (std::max (seconds, 0.0005) * sr));
        };
        AdsrCoefs c;
        c.attack  = tc (p.attack, 1.466);    // analog-style curve aiming at 1.3, reaches 1.0 after `attack` s
        c.attackStep = (float) (1.0 / (std::max (p.attack, 0.0005f) * sr));
        c.decay   = tc (p.decay,  6.9078);   // -60 dB in `decay` s
        c.release = tc (p.release, 6.9078);  // -60 dB in `release` s
        c.sustain = std::min (std::max (p.sustain, 0.0f), 1.0f);
        c.susSmooth = (float) (1.0 - std::exp (-1.0 / (0.005 * sr)));   // sustain level follows automation with ~5 ms
        if (decayShape != 0.0f)
        {
            double a = 6.9078 * (1.0 - 1.6 * (double) std::min (1.0f, std::max (-1.0f, decayShape)));     // curvature: 6.9 = exponential, 0 = linear, negative = concave
            if (std::abs (a) < 0.05) a = 0.05;
            c.shaped = true;
            c.shapeA = (float) (1.0 / (1.0 - std::exp (a)));                                                // where the exponential segment is heading
            c.shapeR = (float) (1.0 - std::exp (-a / (std::max ((double) p.decay, 0.0005) * sr)));
            c.shapeRF = c.shapeR;
            c.shapeAD = 1.0 / (1.0 - std::exp (a));
            c.shapeRD = 1.0 - std::exp (-a / (std::max ((double) p.decay, 0.0005) * sr));
        }
        if (p.hold > 0.0f) c.holdStep = (float) (1.0 / (std::max ((double) p.hold, 0.0005) * sr));
        if (p.relShape != 0.0f)
        {
            const double a = curvature (p.relShape);
            c.relShaped = true;
            c.relA = (float) (1.0 / (1.0 - std::exp (a)));
            c.relR = (float) (1.0 - std::exp (-a / (std::max ((double) p.release, 0.0005) * sr)));
            c.relAD = 1.0 / (1.0 - std::exp (a));
            c.relRD = 1.0 - std::exp (-a / (std::max ((double) p.release, 0.0005) * sr));
        }
        return c;
    }
};

// Per-sample ADSR with exponential segments. Retriggering continues from the current
// level (no click). Fully deterministic: depends only on the sample count since gate events.
class Adsr
{
public:
    enum State { Idle, Attack, Decay, Sustain, Release, Hold };

    void reset() noexcept { state = Idle; value_ = 0.0f; fast = false; shapeLive_ = false; }
    // sCurve: attack follows smoothstep(x) with x rising linearly (slow-fast-slow swell for strings/pads); starts from the current level (inverse smoothstep), so a retrigger does not click
    void gateOn (bool sCurve = false) noexcept
    {
        state = Attack; sMode = sCurve; shapeLive_ = false;
        if (sCurve) { const float v = std::min (1.0f, std::max (0.0f, value_)); x_ = 0.5f - std::sin (std::asin (1.0f - 2.0f * v) / 3.0f); }
    }
    void gateOff() noexcept { if (state != Idle) { if (state != Release) { from_ = value_; shapeLive_ = false; } state = Release; } }
    // Steal: overrides release speed (~3 ms to -60 dB) so a voice can be reused without a click.
    void fastRelease() noexcept { if (state != Idle) { if (state != Release) { from_ = value_; shapeLive_ = false; } state = Release; fast = true; } }
    void clearFast() noexcept { fast = false; }

    float value() const noexcept { return value_; }
    bool  isIdle() const noexcept { return state == Idle; }
    State getState() const noexcept { return state; }

    WTS_INLINE float next (const AdsrCoefs& c, float fastCoef) noexcept
    {
        switch (state)
        {
            case Idle: break;
            case Attack:
                if (sMode) { x_ += c.attackStep; if (x_ >= 1.0f) { value_ = 1.0f; top (c); } else value_ = x_ * x_ * (3.0f - 2.0f * x_); break; }
                value_ = 1.3f + (value_ - 1.3f) * c.attack;
                if (value_ >= 1.0f) { value_ = 1.0f; top (c); }
                break;
            case Hold:
                held_ += c.holdStep; if (c.holdStep <= 0.0f || held_ >= 1.0f) state = Decay;
                break;
            case Decay:
                // Approach the (possibly moving) sustain level from either side: raising sustain during
                // the decay glides up instead of jumping.
                if (c.shaped && value_ > c.sustain)
                {
                    if (c.shapeR < 0.0f)
                    {
                        const double span = std::max (1.0 - (double) c.sustain, 0.001);
                        const double r = c.shapeR == c.shapeRF ? c.shapeRD : (double) c.shapeR;
                        if (! shapeLive_) { shapeY_ = ((double) value_ - (double) c.sustain) / span; shapeLive_ = true; }
                        shapeY_ += (c.shapeAD - shapeY_) * r;
                        if (shapeY_ <= 0.001) { value_ = (float) ((double) c.sustain + std::max (0.0, shapeY_) * span); state = Sustain; shapeLive_ = false; break; }
                        value_ = (float) ((double) c.sustain + shapeY_ * span);
                        break;
                    }
                    shapeLive_ = false;
                    const float span = std::max (1.0f - c.sustain, 0.001f); float y = (value_ - c.sustain) / span;
                    y += (c.shapeA - y) * c.shapeR;
                    if (y <= 0.001f) { value_ = c.sustain + std::max (0.0f, y) * span; state = Sustain; break; }
                    value_ = c.sustain + y * span;
                    break;
                }
                shapeLive_ = false;
                value_ = c.sustain + (value_ - c.sustain) * c.decay;
                if (std::abs (value_ - c.sustain) <= 0.001f * std::max (1.0f - c.sustain, 0.05f)) { value_ = c.sustain; state = Sustain; }   // within -60 dB of the target
                break;
            case Sustain:
                value_ += (c.sustain - value_) * c.susSmooth;     // no staircase when sustain is automated
                break;
            case Release:
                if (c.relShaped && ! fast && from_ > 1.0e-5f)
                {
                    if (c.relR < 0.0f)
                    {
                        if (! shapeLive_) { shapeY_ = (double) value_ / (double) from_; shapeLive_ = true; }
                        shapeY_ += (c.relAD - shapeY_) * c.relRD;
                        value_ = (float) (shapeY_ * (double) from_);
                        if (shapeY_ <= 0.0 || value_ < 1.0e-5f) { value_ = 0.0f; state = Idle; shapeLive_ = false; }
                        break;
                    }
                    shapeLive_ = false;
                    float y = value_ / from_; y += (c.relA - y) * c.relR; value_ = y * from_;
                    if (y <= 0.0f || value_ < 1.0e-5f) { value_ = 0.0f; state = Idle; }
                    break;
                }
                value_ *= fast ? fastCoef : c.release;
                if (value_ < 1.0e-5f) { value_ = 0.0f; state = Idle; fast = false; shapeLive_ = false; }
                break;
        }
        return value_;
    }

private:
    WTS_INLINE void top (const AdsrCoefs& c) noexcept { state = c.holdStep > 0.0f ? Hold : Decay; held_ = 0.0f; shapeLive_ = false; }
    State state = Idle;
    float value_ = 0.0f;
    bool fast = false, sMode = false, shapeLive_ = false;
    float x_ = 0.0f, held_ = 0.0f, from_ = 0.0f;
    double shapeY_ = 1.0;
};
}
