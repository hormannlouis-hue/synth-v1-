// WT Synth FX (docs/Hybrid-Plan.md 6.3): the sound comes from the track instead of from voices. Everything else of the processor is the same code as in the synth.
#include "PluginProcessor.h"

#if WTSYNTH_FX
juce::AudioProcessor::BusesProperties WTSynthProcessor::buses()
{
    return BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true);
}

void WTSynthProcessor::prepareInput (double sr)
{
    onsets.prepare (sr); inputChord.reset(); bypassLine.prepare (sr, fx.latencySamples()); mirror.assign ((size_t) wts::BypassLine::kMost, 0.0f); gateBuf.assign (mirror.size(), 0.0f);
    for (auto& w : wayBuf) for (auto& c : w) c.assign (mirror.size(), 0.0f);
    for (int w = 0; w < 2; ++w) { wayGain[w] = pFx[wts::wSaSum + w * wts::kNumWaySources]->load(); }
    waySlide = (float) (1.0 / (0.020 * sr)); nextPpq = -1.0e9;
}
void WTSynthProcessor::resetInput() noexcept { onsets.reset(); inputChord.reset(); bypassLine.reset(); }

void WTSynthProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) { runInput (buffer, midi, false); }
void WTSynthProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) { runInput (buffer, midi, true); }

void WTSynthProcessor::runInput (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, bool bypassed)
{
    juce::ScopedNoDenormals noDenormals;
    const int all = buffer.getNumSamples(), channels = buffer.getNumChannels(); const double sr = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    bool playing = false, havePpq = false; double ppq = 0.0, bpm = 120.0, barLen = 4.0, barStart = 0.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying(); bpm = pos->getBpm().orFallback (120.0);
            if (auto q = pos->getPpqPosition()) { havePpq = true; ppq = *q; }
            if (auto t = pos->getTimeSignature()) if (t->numerator > 0 && t->denominator > 0) barLen = 4.0 * t->numerator / t->denominator;
            if (auto q = pos->getPpqPositionOfLastBarStart()) barStart = *q;
        }
    if (! (bpm > 1.0)) bpm = 120.0;
    hostBpm = bpm; hostBar.store (barLen, std::memory_order_relaxed); const double perSample = bpm / (60.0 * sr);
    if (playing && ! wasPlaying) inputChord.followKey();
    const bool jump = playing && havePpq && jumped (ppq, bpm, all); bool cut = (wasPlaying && ! playing) || (wasPlaying && jump) || cutKept;
    nextPpq = havePpq && playing ? ppq + (double) all * perSample : -1.0e9; wasPlaying = playing;
    { const int scale = (int) pGenScale->load(); inputChord.setKey ((int) pGenRoot->load(), wts::scaleMask (juce::jlimit (0, wts::numScales() - 1, scale))); }

    auto message = [this] (const juce::uint8* d, int bytes)              // true: everything off
    {
        if (bytes < 3) return false; const int st = d[0] & 0xF0;
        if (st == 0x90 && d[2] > 0) inputChord.on (d[1]); else if (st == 0x80 || st == 0x90) inputChord.off (d[1]);
        else if (st == 0xB0 && (d[1] == 120 || d[1] == 123)) { inputChord.allOff(); return true; }
        return false;
    };
    auto next = midi.cbegin(); const auto last = midi.cend();
    if (all <= 0) { for (; next != last; ++next) { const auto e = *next; cut |= message (e.data, e.numBytes); } cutKept = cut; return; }      // the effects hear of it with the next block
    cutKept = false; if (channels < 1) return;

    const int loads = fxLoads.load();
    float v[wts::kNumFxValues]; for (int k = 0; k < wts::kNumFxValues; ++k) v[k] = pFx[k]->load (std::memory_order_relaxed);
    wts::FxClassic c; readClassic (c); c.dryBass = pXoverDry->load() > 0.5f;
    std::atomic_thread_fence (std::memory_order_acquire); const int set = fxLoads.load() == loads ? loads : loads | 1;      // changed while reading: not all values belong together

    for (int at = 0; at < all;)
    {
        const int n = std::min (all - at, wts::BypassLine::kMost); float* l = buffer.getWritePointer (0) + at; float* r = channels > 1 ? buffer.getWritePointer (1) + at : mirror.data();
        if (channels < 2 || getTotalNumInputChannels() < 2) std::copy_n (l, n, r);
        for (float* x : { l, r }) for (int i = 0; i < n; ++i) if (! std::isfinite (x[i])) x[i] = 0.0f;      // the memory of an echo would keep it for good
        bypassLine.before (l, r, n, bypassed);

        int chords = 0, starts = 0, offs = 0;
        auto chord = [&] (int place) { if (! inputChord.changed()) return; if (chords < (int) std::size (chordEvents)) ++chords; chordEvents[chords - 1] = inputChord.take (place); };
        chord (0);
        for (; next != last; ++next)
        {
            const auto e = *next; const int place = juce::jlimit (0, all - 1, e.samplePosition); if (place >= at + n) break;
            const int off = std::max (0, place - at);
            if (message (e.data, e.numBytes) && offs < (int) std::size (noteOffs)) noteOffs[offs++] = off;
            const auto after = std::next (next); if (after == last || (*after).samplePosition != e.samplePosition) chord (off);      // the notes of one moment are one chord
        }
        for (int i = 0; i < n; ++i) { if (onsets.step (l[i], r[i]) && starts < (int) std::size (noteStarts)) noteStarts[starts++] = i; gateBuf[(size_t) i] = onsets.sounding() ? 1.0f : 0.0f; }

        wts::FxBlock b; b.l = l; b.r = r; b.n = n; b.v = v; b.bpm = bpm; b.ppq = ppq + at * perSample; b.rolling = b.songOn = playing && havePpq; b.song = b.ppq; b.bar = barLen; b.barStart = b.rolling ? barStart : 0.0;
        b.cut = cut; cut = false; b.starts = noteStarts; b.startEvents = starts; b.offs = noteOffs; b.offEvents = offs; b.gate = gateBuf.data(); b.chord = chordEvents; b.chordEvents = chords;
        for (int w = 0; w < 2; ++w)
        {
            const float want = v[wts::wSaSum + w * wts::kNumWaySources]; float g = wayGain[w]; if (want == 0.0f && g == 0.0f) continue;
            float *wl = wayBuf[w][0].data(), *wr = wayBuf[w][1].data();
            for (int i = 0; i < n; ++i) { g = want > g ? std::min (want, g + waySlide) : std::max (want, g - waySlide); wl[i] = g * l[i]; wr[i] = g * r[i]; }
            wayGain[w] = g; b.wayL[w] = wl; b.wayR[w] = wr;
        }
        fx.process (b, c, set);
        bypassLine.behind (l, r, n, bypassed);
        for (float* x : { l, r }) for (int i = 0; i < n; ++i) if (! std::isfinite (x[i])) x[i] = 0.0f;
        if (channels < 2) for (int i = 0; i < n; ++i) l[i] = 0.5f * (l[i] + r[i]);
        at += n;
    }
    for (int ch = 2; ch < channels; ++ch) buffer.clear (ch, 0, all);
    if (channels > 1 && ! bypassed) mono.process (buffer.getWritePointer (0), buffer.getWritePointer (1), all, isNonRealtime());
    if (channels > 0) uiSpectrum.push (buffer.getReadPointer (0), buffer.getReadPointer (channels > 1 ? 1 : 0), all);
    float pkL = 0.0f, pkR = 0.0f;
    if (channels > 0 && all > 0)
    {
        const float* l = buffer.getReadPointer (0);
        for (int i = 0; i < all; ++i) { const float a = std::abs (l[i]); if (a > pkL) pkL = a; }
        if (channels > 1)
        {
            const float* r = buffer.getReadPointer (1);
            for (int i = 0; i < all; ++i) { const float a = std::abs (r[i]); if (a > pkR) pkR = a; }
        }
        else pkR = pkL;
    }
    pushAtomicMax (uiPeakL, pkL);
    pushAtomicMax (uiPeakR, pkR);
}
#endif
