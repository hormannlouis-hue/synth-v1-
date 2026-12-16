#include "PluginProcessor.h"
#include "Presets.h"
#include "PluginEditor.h"
#include "Effects.h"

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

    // Melody generator (off by default: without it the plugin behaves exactly as before)
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "gen_on", 1 }, "Melody On", false));
    {
        StringArray names; for (int i = 0; i < wts::numProfiles(); ++i) names.add (String::fromUTF8 (wts::profileName (i)));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "gen_profile", 1 }, "Melody Profile", names, 0));
    }
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "gen_build", 1 }, "Buildup", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.6f));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "gen_rs", 1 }, "Melody Seed A", 0, 99999, 1));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "gen_ts", 1 }, "Melody Seed B", 0, 99999, 1));

    // Effects (stage 2): distortion mode (amount is the `drive` parameter) and echo
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "drive_mode", 1 }, "Distortion Mode", StringArray { "Soft", "Hard", "Fold" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "echo_mix", 1 }, "Echo Mix", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "echo_sync", 1 }, "Echo Sync",
                StringArray { "Free", "1/16", "1/8", "3/16", "1/4", "3/8", "1/2", "3/4" }, 3));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "echo_time", 1 }, "Echo Time",
                NormalisableRange<float> (10.0f, 1500.0f, 0.1f, 0.5f), 300.0f, AudioParameterFloatAttributes().withLabel ("ms")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "echo_fb", 1 }, "Echo Feedback", NormalisableRange<float> (0.0f, 0.95f, 0.0001f), 0.35f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "echo_lp", 1 }, "Echo Low-pass",
                NormalisableRange<float> (500.0f, 16000.0f, 1.0f, 0.4f), 5000.0f, AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "echo_hp", 1 }, "Echo High-pass",
                NormalisableRange<float> (20.0f, 2000.0f, 1.0f, 0.4f), 100.0f, AudioParameterFloatAttributes().withLabel ("Hz")));

    // Voices (stage 1c)
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "voice_mode", 1 }, "Voice Mode", StringArray { "Poly", "Mono", "Legato" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "glide", 1 }, "Glide",
                NormalisableRange<float> (0.0f, 2.0f, 0.001f, 0.4f), 0.0f, AudioParameterFloatAttributes().withLabel ("s")));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "unison", 1 }, "Unison", StringArray { "1", "2", "3", "4", "5", "6", "7" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "detune", 1 }, "Unison Detune",
                NormalisableRange<float> (0.0f, 100.0f, 0.01f), 12.0f, AudioParameterFloatAttributes().withLabel ("ct")));

    // Sub oscillator and LFO (stage 1+: sub first, then LFO)
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "sub_level", 1 }, "Sub Level", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "sub_wave", 1 }, "Sub Wave", StringArray { "Sinus", "Rechteck" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "sub_oct", 1 }, "Sub Octave", StringArray { "-1", "-2", "0" }, 0));   // "0" appended later: sub at the played pitch (808)
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "sub_bypass", 1 }, "Sub Distortion Routing", StringArray { "Verzerrt", "Sauber" }, 0));   // Sauber = sub bypasses the distortion
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lfo_dest", 1 }, "LFO Destination", StringArray { "Aus", "Cutoff", "Pitch", "Welle" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lfo_shape", 1 }, "LFO Shape", StringArray { "Sinus", "Dreieck", "Rechteck", String::fromUTF8 ("S\xc3\xa4ge") }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "lfo_rate", 1 }, "LFO Rate",
                NormalisableRange<float> (0.05f, 20.0f, 0.001f, 0.4f), 2.0f, AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lfo_sync", 1 }, "LFO Sync",
                StringArray { "Frei", "1/16", "1/8", "3/16", "1/4", "3/8", "1/2", "1 Takt", "2 Takte" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "lfo_depth", 1 }, "LFO Depth", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f));

    // Added later (only appended): stereo unison width, pitch envelope (808 drop), tone low-pass in front of the distortion
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "spread", 1 }, "Unison Stereo Spread", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "pitch_env_amt", 1 }, "Pitch Envelope Amount",
                NormalisableRange<float> (0.0f, 36.0f, 0.01f), 0.0f, AudioParameterFloatAttributes().withLabel ("st")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "pitch_env_ms", 1 }, "Pitch Envelope Time",
                NormalisableRange<float> (5.0f, 500.0f, 0.1f, 0.4f), 60.0f, AudioParameterFloatAttributes().withLabel ("ms")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "tone", 1 }, "Tone (before distortion)",
                NormalisableRange<float> (200.0f, 20000.0f, 1.0f, 0.3f), 20000.0f, AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "accent", 1 }, "Accent Filter", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f));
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
    // Melody generator, round 2 (appended): key, scale, note length, number source, reading, start digit, automatic build-up
    {
        StringArray roots { "Auto", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "H" };
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "gen_root", 1 }, "Melody Key", roots, 0));
        StringArray sc { "Auto" }; for (int i = 0; i < wts::numScales(); ++i) sc.add (String::fromUTF8 (wts::scaleName (i)));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "gen_scale", 1 }, "Melody Scale", sc, 0));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "gen_len", 1 }, "Melody Note Length", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));   // 0 = profile default
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "gen_source", 1 }, "Melody Source",
                    StringArray { "Formel", String::fromUTF8 ("\xcf\x80"), "e", String::fromUTF8 ("\xe2\x88\x9a" "2"), "Fibonacci", "Primzahlen" }, 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "gen_reading", 1 }, "Melody Reading", StringArray { "Ton", "Schritte" }, 0));
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { "gen_offset", 1 }, "Melody Start Digit", 0, 9999, 0));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "gen_auto", 1 }, "Buildup Automatic", false));
    }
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
    pVoiceMode = apvts.getRawParameterValue ("voice_mode"); pGlide = apvts.getRawParameterValue ("glide");
    pUnison = apvts.getRawParameterValue ("unison"); pDetune = apvts.getRawParameterValue ("detune");
    pSpread = apvts.getRawParameterValue ("spread"); pPitchAmt = apvts.getRawParameterValue ("pitch_env_amt");
    pPitchMs = apvts.getRawParameterValue ("pitch_env_ms"); pTone = apvts.getRawParameterValue ("tone");
    pDriveMode = apvts.getRawParameterValue ("drive_mode"); pEchoMix = apvts.getRawParameterValue ("echo_mix");
    pEchoSync = apvts.getRawParameterValue ("echo_sync"); pEchoTime = apvts.getRawParameterValue ("echo_time");
    pEchoFb = apvts.getRawParameterValue ("echo_fb"); pEchoLp = apvts.getRawParameterValue ("echo_lp"); pEchoHp = apvts.getRawParameterValue ("echo_hp");
    pSubLevel = apvts.getRawParameterValue ("sub_level"); pSubWave = apvts.getRawParameterValue ("sub_wave");
    pSubOct = apvts.getRawParameterValue ("sub_oct"); pSubBypass = apvts.getRawParameterValue ("sub_bypass");
    pLfoDest = apvts.getRawParameterValue ("lfo_dest"); pLfoShape = apvts.getRawParameterValue ("lfo_shape"); pLfoRate = apvts.getRawParameterValue ("lfo_rate");
    pLfoSync = apvts.getRawParameterValue ("lfo_sync"); pLfoDepth = apvts.getRawParameterValue ("lfo_depth");
    pAccent = apvts.getRawParameterValue ("accent");
    pGenOn = apvts.getRawParameterValue ("gen_on"); pGenProf = apvts.getRawParameterValue ("gen_profile");
    pGenRoot = apvts.getRawParameterValue ("gen_root"); pGenScale = apvts.getRawParameterValue ("gen_scale"); pGenLen = apvts.getRawParameterValue ("gen_len");
    pGenSource = apvts.getRawParameterValue ("gen_source"); pGenReading = apvts.getRawParameterValue ("gen_reading"); pGenOffset = apvts.getRawParameterValue ("gen_offset");
    pGenAuto = apvts.getRawParameterValue ("gen_auto");
    pGenBuild = apvts.getRawParameterValue ("gen_build"); pGenRs = apvts.getRawParameterValue ("gen_rs"); pGenTs = apvts.getRawParameterValue ("gen_ts");
    regenerateIfNeeded();
    startTimerHz (10);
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
    p.drive        = 0.0f;                         // the distortion lives behind the engine now (oversampled, see Effects.h)
    p.voiceMode    = (int) pVoiceMode->load(); p.glideSec = pGlide->load();
    p.unison       = 1 + (int) pUnison->load(); p.detuneCents = pDetune->load();
    p.subLevel = pSubLevel->load(); p.subWave = (int) pSubWave->load(); p.subOctDown = (int) pSubOct->load() < 2 ? 1 + (int) pSubOct->load() : 0; p.subBypass = pSubBypass->load() > 0.5f;
    p.stereoSpread = pSpread->load(); p.pitchEnvSemis = pPitchAmt->load(); p.pitchEnvMs = pPitchMs->load();
    p.lfoDest = (int) pLfoDest->load(); p.lfoShape = (int) pLfoShape->load(); p.lfoDepth = pLfoDepth->load();
    p.accentAmt = pAccent->load();
    p.lfoHz = wts::lfoHzFor ((int) pLfoSync->load(), pLfoRate->load(), hostBpm);
    p.amp = { pAmp[0]->load(), pAmp[1]->load(), pAmp[2]->load(), pAmp[3]->load() };
    p.flt = { pFlt[0]->load(), pFlt[1]->load(), pFlt[2]->load(), pFlt[3]->load() };
    return p;
}

wts::GenSettings WTSynthProcessor::currentGenSettings() const
{
    wts::GenSettings g;
    g.profile = (int) pGenProf->load(); g.rs = (int) pGenRs->load(); g.ts = (int) pGenTs->load();
    g.root = (int) pGenRoot->load() - 1; g.scale = (int) pGenScale->load() - 1;
    g.hold = pGenLen->load(); g.source = (int) pGenSource->load(); g.reading = (int) pGenReading->load(); g.offset = (int) pGenOffset->load();
    return g;
}

void WTSynthProcessor::regenerateIfNeeded()
{
    const auto gs = currentGenSettings();
    if (genValid && gs == genSettings) return;
    genSettings = gs; genValid = true;
    displayPattern = wts::makePattern (gs);                           // allocates: message thread only
    patternExchange.writeSlot() = displayPattern;
    patternExchange.publish();
}

void WTSynthProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    subBuf.assign ((size_t) std::max (samplesPerBlock, 16384), 0.0f);
    seqMidi.ensureSize (8192);          // no allocation in processBlock
    distortion.prepare (sr); echo.prepare (sr); distortionR.prepare (sr); echoR.prepare (sr);
    setLatencySamples ((int) std::ceil (distortion.latencySamples()));   // the oversampling filter delays the signal
    subDelay.setDelay ((int) std::ceil (distortion.latencySamples()));
    sequencer.reset();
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

    bool playing = false, havePpq = false; double ppq = 0.0, bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying(); bpm = pos->getBpm().orFallback (120.0);
            if (auto q = pos->getPpqPosition()) { havePpq = true; ppq = *q; }
        }
    hostBpm = bpm > 1.0 ? bpm : 120.0;
    engine.setParams (readParams());
    if (playing && ! wasPlaying) engine.lfoRestart();            // LFO starts its cycle with the transport
    wasPlaying = playing;
    const bool genOn = pGenOn->load() > 0.5f;
    bool seqPlaying = playing && havePpq; double seqPpq = ppq;
    const double dPpq = (double) n * bpm / (60.0 * getSampleRate());
    if (seqPlaying) ownPpq = ppq + dPpq;                                  // the own clock follows the host while it plays ...
    else if (genOn) { seqPlaying = true; seqPpq = ownPpq; ownPpq += dPpq; }   // ... and keeps running at the host tempo when it stops
    else ownPpq = 0.0;
    uiRunning.store (genOn && seqPlaying); uiPpq.store (seqPpq + dPpq);
    const bool autoB = pGenAuto->load() > 0.5f;
    uiBuild.store (autoB ? wts::Sequencer::autoBuildAt (seqPpq + dPpq, sequencer.currentLen()) : pGenBuild->load());
    if (genOn || sequencerActive)
    {
        // host transport -> sequencer events -> merged into the MIDI stream (scratch buffer, preallocated)
        wts::SeqEvent ev[128];
        const int ne = sequencer.process (patternExchange, genOn, seqPlaying, true, seqPpq, bpm, getSampleRate(), n,
                                          pGenBuild->load(), ev, 128, autoB);
        sequencerActive = genOn || ne > 0;
        if (ne > 0)
        {
            seqMidi.clear(); seqMidi.addEvents (midi, 0, -1, 0);
            for (int i = 0; i < ne; ++i)
                seqMidi.addEvent (juce::MidiMessage (ev[i].data[0], ev[i].data[1], ev[i].data[2]), ev[i].sample);
            midi.swapWith (seqMidi);
        }
    }
    const bool haveSub = n <= (int) subBuf.size();      // (hosts with blocks > 16384: the sub is mixed into the main path instead)
    engine.render (buffer, midi, 0, n, haveSub ? subBuf.data() : nullptr);   // also consumes MIDI of 0-sample blocks
    if (n <= 0) return;
    {   // effects on the (mono) engine signal, then copied to the other channels
        float* ch0 = buffer.getWritePointer (0);
        float* ch1 = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
        const float drv = pDrive->load(); const int dm = (int) pDriveMode->load(); const float toneHz = pTone->load();
        distortion.setTone (toneHz); distortion.process (ch0, n, drv, dm);
        if (ch1 != nullptr) { distortionR.setTone (toneHz); distortionR.process (ch1, n, drv, dm); }
        if (haveSub && pSubBypass->load() > 0.5f)       // sub past the distortion, delayed by the same latency so it stays in phase
        {
            subDelay.process (subBuf.data(), n);
            for (int i = 0; i < n; ++i) ch0[i] += subBuf[(size_t) i];
            if (ch1 != nullptr) for (int i = 0; i < n; ++i) ch1[i] += subBuf[(size_t) i];
        }
        wts::EchoParams ep;
        ep.mix = pEchoMix->load(); ep.feedback = pEchoFb->load(); ep.lpHz = pEchoLp->load(); ep.hpHz = pEchoHp->load();
        ep.timeSec = echoTimeSeconds();
        echo.setParams (ep);
        echo.process (ch0, n);
        for (int i = 0; i < n; ++i) ch0[i] = wts::SynthEngine::softClip (ch0[i]);
        if (ch1 != nullptr)
        {
            echoR.setParams (ep); echoR.process (ch1, n);
            for (int i = 0; i < n; ++i) ch1[i] = wts::SynthEngine::softClip (ch1[i]);
            for (int ch = 2; ch < buffer.getNumChannels(); ++ch) juce::FloatVectorOperations::copy (buffer.getWritePointer (ch), ch0, n);
        }
    }

    masterGain.setTargetValue (juce::Decibels::decibelsToGain (pMaster->load(), -48.0f));
    masterGain.applyGain (buffer, n);
}

juce::AudioProcessorEditor* WTSynthProcessor::createEditor()
{
    return new WTSynthEditor (*this);
}

float WTSynthProcessor::echoTimeSeconds() const noexcept
{
    const int sync = (int) pEchoSync->load();
    const float beats = (sync > 0 && sync < wts::kNumEchoSyncs) ? wts::kEchoBeats[sync] : 0.0f;
    const float s = beats > 0.0f ? beats * 60.0f / (float) hostBpm : pEchoTime->load() * 0.001f;
    return std::min (s, (float) (wts::Echo::kMaxSeconds - 0.1));
}

double WTSynthProcessor::getTailLengthSeconds() const
{
    // -60 dB after `release`, ~1.7x of it to reach the retire threshold, plus margin for filter ring-out.
    double tail = (double) pAmp[3]->load() * 1.7 + 0.5;
    const float mix = pEchoMix->load(), fb = std::min (pEchoFb->load(), 0.95f);
    if (mix > 0.001f)    // echo repeats until they fall below -60 dB: time * ln(0.001)/ln(fb), capped at 12 s
    {
        const double repeats = fb > 0.01f ? std::min (30.0, std::log (0.001) / std::log ((double) fb)) : 1.0;
        tail += std::min (12.0, (double) echoTimeSeconds() * (repeats + 1.0));
    }
    return tail;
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
    set ("lfo_dest", 0.0f);                                                          // presets start without LFO
    set ("voice_mode", (float) p.voiceMode); set ("glide", p.glide);
    set ("sub_level", p.subLevel); set ("sub_wave", (float) p.subWave); set ("sub_oct", (float) p.subOct); set ("sub_bypass", (float) p.subBypass);
    set ("spread", p.spread); set ("pitch_env_amt", p.pitchAmt); set ("pitch_env_ms", p.pitchMs); set ("tone", p.tone);
    set ("drive_mode", (float) p.distMode); set ("unison", (float) p.unison); set ("detune", p.detune);
    set ("echo_mix", p.echoMix); set ("echo_sync", (float) p.echoSync); set ("echo_fb", p.echoFb); set ("echo_lp", p.echoLp); set ("echo_hp", p.echoHp);
    const char* sfx[4] = { "_a", "_d", "_s", "_r" };
    for (int k = 0; k < 4; ++k)
    {
        set ((juce::String ("amp") + sfx[k]).toRawUTF8(), p.amp[k]);
        set ((juce::String ("flt") + sfx[k]).toRawUTF8(), p.flt[k]);
    }
}

void WTSynthProcessor::reset()
{
    sequencer.reset(); ownPpq = 0.0;
    engine.reset(); distortion.reset(); echo.reset(); distortionR.reset(); echoR.reset(); subDelay.reset(); wasPlaying = false;                                   // FL Studio "reset plugins on transport"
}

// State format. Version 1: APVTS parameters only. Version 2: plus the "wtsVersion" property and a reserved child tree "Extra"
// (generator state etc. can go there later without breaking old sessions). Missing parameters in older states simply keep their
// defaults; unknown future versions are loaded as far as their parameters match.
static constexpr int kStateVersion = 2;

void WTSynthProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("wtsVersion", kStateVersion, nullptr);
    {   // reserved Extra tree: view state of the generator page (the generator parameters themselves are APVTS parameters)
        auto extra = state.getOrCreateChildWithName ("Extra", nullptr);
        auto gen = extra.getOrCreateChildWithName ("Generator", nullptr);
        gen.setProperty ("v", 1, nullptr); gen.setProperty ("page", uiPage.load(), nullptr); gen.setProperty ("view", uiView.load(), nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void WTSynthProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.isValid()) return;
    const int version = (int) tree.getProperty ("wtsVersion", 1);        // no property = written before versioning (v1)
    // v1 -> v2: nothing to convert, new parameters take their defaults. Future migrations go here, keyed on `version`.
    (void) version;
    apvts.replaceState (tree);
    const auto gen = tree.getChildWithName ("Extra").getChildWithName ("Generator");
    if (gen.isValid()) { uiPage.store ((int) gen.getProperty ("page", 0) != 0 ? 1 : 0); uiView.store ((int) gen.getProperty ("view", 0) != 0 ? 1 : 0); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WTSynthProcessor(); }
