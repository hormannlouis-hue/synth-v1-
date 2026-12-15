#include "PluginProcessor.h"
#include "Presets.h"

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
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "flt_env_amt", 1 }, "Filter Env Amount",
                NormalisableRange<float> (-7.0f, 7.0f, 0.01f), 3.0f, AudioParameterFloatAttributes().withLabel ("oct")));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "drive", 1 }, "Drive",
                NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f));

    auto timeRange = [] { return NormalisableRange<float> (0.0005f, 10.0f, 0.0001f, 0.3f); };
    auto addEnv = [&] (const char* pre, const char* name, float a, float d, float s, float r)
    {
        const String id (pre), nm (name);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id + "_a", 1 }, nm + " Attack",  timeRange(), a, AudioParameterFloatAttributes().withLabel ("s")));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id + "_d", 1 }, nm + " Decay",   timeRange(), d, AudioParameterFloatAttributes().withLabel ("s")));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id + "_s", 1 }, nm + " Sustain", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), s));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id + "_r", 1 }, nm + " Release", timeRange(), r, AudioParameterFloatAttributes().withLabel ("s")));
    };
    addEnv ("amp", "Amp",    0.005f, 0.3f, 0.7f, 0.2f);
    addEnv ("flt", "Filter", 0.001f, 0.4f, 0.2f, 0.3f);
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
    pEnvAmt = apvts.getRawParameterValue ("flt_env_amt");
    pDrive  = apvts.getRawParameterValue ("drive");
    const char* sfx[4] = { "_a", "_d", "_s", "_r" };
    for (int i = 0; i < 4; ++i)
    {
        pAmp[i] = apvts.getRawParameterValue (juce::String ("amp") + sfx[i]);
        pFlt[i] = apvts.getRawParameterValue (juce::String ("flt") + sfx[i]);
    }
}

bool WTSynthProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && l.getMainInputChannelSet().isDisabled();
}

wts::Params WTSynthProcessor::readParams() const noexcept
{
    wts::Params p;
    p.wtPos        = pWtPos->load();
    p.filterMode   = (int) pMode->load();
    p.cutoffHz     = pCutoff->load();
    p.resonance    = pRes->load();
    p.filterEnvOct = pEnvAmt->load();
    p.drive        = pDrive->load();
    p.amp = { pAmp[0]->load(), pAmp[1]->load(), pAmp[2]->load(), pAmp[3]->load() };
    p.flt = { pFlt[0]->load(), pFlt[1]->load(), pFlt[2]->load(), pFlt[3]->load() };
    return p;
}

void WTSynthProcessor::prepareToPlay (double sr, int)
{
    engine.setParams (readParams());   // before prepare(): smoothers start at the real values, no first-note sweep
    engine.prepare (sr);
    masterGain.reset (sr, 0.02);
    masterGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pMaster->load(), -48.0f));
}

void WTSynthProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();            // never trust samplesPerBlock
    buffer.clear();                                   // all channels, whole block

    engine.setParams (readParams());
    engine.render (buffer, midi, 0, n);               // also consumes MIDI of 0-sample blocks
    if (n <= 0) return;

    masterGain.setTargetValue (juce::Decibels::decibelsToGain (pMaster->load(), -48.0f));
    masterGain.applyGain (buffer, n);
}

juce::AudioProcessorEditor* WTSynthProcessor::createEditor()
{
    // MVP: JUCE's generic editor directly (sliders/combos with proper begin/endChangeGesture).
    auto* ed = new juce::GenericAudioProcessorEditor (*this);
    ed->setResizable (true, true);
    ed->setResizeLimits (360, 240, 900, 1600);
    ed->setSize (520, juce::jmin (ed->getHeight(), 720));
    return ed;
}

double WTSynthProcessor::getTailLengthSeconds() const
{
    // -60 dB after `release`, ~1.7x of it to reach the retire threshold, plus margin for filter ring-out.
    return (double) pAmp[3]->load() * 1.7 + 0.5;
}

int WTSynthProcessor::getNumPrograms() { return wts::kNumPresets; }

const juce::String WTSynthProcessor::getProgramName (int i)
{
    return i >= 0 && i < wts::kNumPresets ? juce::String (wts::kPresets[i].name) : juce::String();
}

void WTSynthProcessor::setCurrentProgram (int i)
{
    if (i < 0 || i >= wts::kNumPresets) return;
    currentProgram = i;
    const auto& p = wts::kPresets[i];
    auto set = [this] (const char* id, float v)
    {
        if (auto* prm = apvts.getParameter (id))
        {
            prm->beginChangeGesture();                                   // host sees one clean gesture per parameter
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            prm->endChangeGesture();
        }
    };
    set ("master", p.master); set ("wt_pos", p.wtPos); set ("filter_mode", p.mode); set ("cutoff", p.cutoff);
    set ("resonance", p.res); set ("flt_env_amt", p.envAmt); set ("drive", p.drive);
    const char* sfx[4] = { "_a", "_d", "_s", "_r" };
    for (int k = 0; k < 4; ++k)
    {
        set ((juce::String ("amp") + sfx[k]).toRawUTF8(), p.amp[k]);
        set ((juce::String ("flt") + sfx[k]).toRawUTF8(), p.flt[k]);
    }
}

void WTSynthProcessor::reset()
{
    engine.reset();                                   // FL Studio "reset plugins on transport"
}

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
