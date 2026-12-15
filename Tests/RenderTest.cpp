#include "SynthEngine.h"
#include <cstdio>
int main()
{
    wts::SynthEngine e; e.prepare (44100.0);
    juce::AudioBuffer<float> b (2, 64); juce::MidiBuffer m;
    e.render (b, m, 0, 64);
    std::puts ("step1 stub ok");
    return 0;
}
