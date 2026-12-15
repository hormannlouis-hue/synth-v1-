#pragma once
#include <cmath>
#include <algorithm>

namespace wts
{
struct EnvParams { float attack = 0.005f, decay = 0.3f, sustain = 0.7f, release = 0.2f; };   // seconds, level 0..1

struct AdsrCoefs
{
    float attack = 0.0f, decay = 0.0f, release = 0.0f, sustain = 0.7f;

    static AdsrCoefs make (const EnvParams& p, double sr) noexcept
    {
        auto tc = [sr] (double seconds, double decades60dB) {
            return (float) std::exp (-decades60dB / (std::max (seconds, 0.0005) * sr));
        };
        AdsrCoefs c;
        c.attack  = tc (p.attack, 1.466);    // analog-style curve aiming at 1.3, reaches 1.0 after `attack` s
        c.decay   = tc (p.decay,  6.9078);   // -60 dB in `decay` s
        c.release = tc (p.release, 6.9078);  // -60 dB in `release` s
        c.sustain = std::min (std::max (p.sustain, 0.0f), 1.0f);
        return c;
    }
};

// Per-sample ADSR with exponential segments. Retriggering continues from the current
// level (no click). Fully deterministic: depends only on the sample count since gate events.
class Adsr
{
public:
    enum State { Idle, Attack, Decay, Sustain, Release };

    void reset() noexcept { state = Idle; value_ = 0.0f; }
    void gateOn() noexcept  { state = Attack; }
    void gateOff() noexcept { if (state != Idle) state = Release; }
    // Steal: overrides release speed (~3 ms to -60 dB) so a voice can be reused without a click.
    void fastRelease() noexcept { if (state != Idle) { state = Release; fast = true; } }
    void clearFast() noexcept { fast = false; }

    float value() const noexcept { return value_; }
    bool  isIdle() const noexcept { return state == Idle; }
    State getState() const noexcept { return state; }

    inline float next (const AdsrCoefs& c, float fastCoef) noexcept
    {
        switch (state)
        {
            case Idle: break;
            case Attack:
                value_ = 1.3f + (value_ - 1.3f) * c.attack;
                if (value_ >= 1.0f) { value_ = 1.0f; state = Decay; }
                break;
            case Decay:
                value_ = c.sustain + (value_ - c.sustain) * c.decay;
                if (value_ - c.sustain <= 0.001f * (1.0f - c.sustain) + 1.0e-6f) { value_ = c.sustain; state = Sustain; }   // within -60 dB of the target
                break;
            case Sustain:
                value_ = c.sustain;
                break;
            case Release:
                value_ *= fast ? fastCoef : c.release;
                if (value_ < 1.0e-5f) { value_ = 0.0f; state = Idle; fast = false; }
                break;
        }
        return value_;
    }

private:
    State state = Idle;
    float value_ = 0.0f;
    bool fast = false;
};
}
