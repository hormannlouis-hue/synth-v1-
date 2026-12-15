#pragma once
#include "PluginProcessor.h"

class WTSynthEditor final : public juce::AudioProcessorEditor
{
public:
    explicit WTSynthEditor (WTSynthProcessor&);
    void resized() override;
private:
    juce::GenericAudioProcessorEditor generic;
};
