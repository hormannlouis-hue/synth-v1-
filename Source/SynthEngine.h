#pragma once
#include <juce_audio_basics/juce_audio_basics.h>

namespace wts
{
// Step 1 stub: renders silence. Real-time safe by construction (no allocation).
class SynthEngine
{
public:
    void prepare (double sampleRate) noexcept { sr = sampleRate; }
    void render (juce::AudioBuffer<float>& out, const juce::MidiBuffer&, int start, int num) noexcept
    {
        out.clear (start, num);
    }
private:
    double sr = 44100.0;
};
}
