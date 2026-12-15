#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout WTSynthProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "master", 1 }, "Master",
                NormalisableRange<float> (-48.0f, 6.0f, 0.01f, 2.5f), -6.0f,
                AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "wt_pos", 1 }, "WT Position",
                NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.667f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "filter_mode", 1 }, "Filter Mode",
                StringArray { "Lowpass", "Highpass", "Bandpass" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "cutoff", 1 }, "Cutoff",
                NormalisableRange<float> (20.0f, 20000.0f, 0.01f, 0.3f), 12000.0f,
                AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "resonance", 1 }, "Resonance",
                NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.2f));
    return layout;
}

WTSynthProcessor::WTSynthProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    pMaster = apvts.getRawParameterValue ("master");
    pWtPos  = apvts.getRawParameterValue ("wt_pos");
    pMode   = apvts.getRawParameterValue ("filter_mode");
    pCutoff = apvts.getRawParameterValue ("cutoff");
    pRes    = apvts.getRawParameterValue ("resonance");
}

bool WTSynthProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && l.getMainInputChannelSet().isDisabled();
}

void WTSynthProcessor::prepareToPlay (double sr, int)
{
    engine.prepare (sr);
    masterGain.reset (sr, 0.02);
    masterGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pMaster->load()));
}

void WTSynthProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();            // never trust samplesPerBlock
    buffer.clear();                                   // all channels, whole block
    if (n <= 0) return;

    wts::Params p;
    p.wtPos      = pWtPos->load();
    p.filterMode = (int) pMode->load();
    p.cutoffHz   = pCutoff->load();
    p.resonance  = pRes->load();
    engine.setParams (p);
    engine.render (buffer, midi, 0, n);

    masterGain.setTargetValue (juce::Decibels::decibelsToGain (pMaster->load(), -48.0f));
    masterGain.applyGain (buffer, n);
}

juce::AudioProcessorEditor* WTSynthProcessor::createEditor() { return new WTSynthEditor (*this); }

void WTSynthProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void WTSynthProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WTSynthProcessor(); }
