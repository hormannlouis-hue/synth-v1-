#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SynthEngine.h"

class WTSynthProcessor final : public juce::AudioProcessor
{
public:
    WTSynthProcessor();
    ~WTSynthProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;
    void reset() override;

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    wts::Params readParams() const noexcept;

    wts::SynthEngine engine;
    juce::SmoothedValue<float> masterGain;
    std::atomic<float>* pMaster = nullptr;
    std::atomic<float>* pWtPos  = nullptr;
    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pCutoff = nullptr;
    std::atomic<float>* pRes = nullptr;
    std::atomic<float>* pEnvAmt = nullptr;
    std::atomic<float>* pDrive = nullptr;
    int currentProgram = 0;
    std::atomic<float>* pAmp[4] {};
    std::atomic<float>* pFlt[4] {};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WTSynthProcessor)
};
