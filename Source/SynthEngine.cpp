#include "SynthEngine.h"

namespace wts
{

void SynthEngine::prepare (double sampleRate) noexcept
{
    sr = sampleRate;
    smoothCoef = (float) (1.0 - std::exp (-(double) kControlPeriod / (0.005 * sr)));   // ~5 ms
    cutoffCoef = (float) (1.0 - std::exp (-(double) kControlPeriod / (kCutoffSmoothSec * sr)));
    dcL.prepare (sr, kDcHz); dcRr.prepare (sr, kDcHz); for (auto& w : wayDc) for (auto& d : w) d.prepare (sr, kDcHz);
    {   // half-band coefficients: h[n] = sin (pi n / 2) / (pi n) * Kaiser (n), odd n only; centre 0.5; normalised to unity DC gain
        auto i0 = [] (double x) { double sum = 1.0, term = 1.0; for (int k = 1; k < 40; ++k) { term *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += term; } return sum; };
        double h[kOsK + 1] {}, tot = 0.5;
        for (int j = 1; j <= kOsC; j += 2)
        {
            const double r = (double) j / (double) (kOsC + 1), w = i0 (kOsKaiserBeta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0 (kOsKaiserBeta);
            h[(j - 1) / 2] = ((j % 4 == 1) ? 1.0 : -1.0) / (3.14159265358979323846 * (double) j) * w; tot += 2.0 * h[(j - 1) / 2];
        }
        for (int k = 0; k < kOsK; ++k) osK[k] = (float) (h[k] / tot);
        osCentre = (float) (0.5 / tot); halfBand.centre = osCentre; for (int k = 0; k < kOsK; ++k) halfBand.side[k] = osK[k];
    }
    xoverCur = std::max (20.0f, target.sideMonoHz); sideLr.setFreq (xoverCur, sr); sideAmt = target.sideMonoHz >= 20.0f ? 1.0f : 0.0f;
    fastCoef = (float) std::exp (-6.9078 / (0.003 * sr));                                // steal fade
    accMemDecay = (float) std::exp (-(double) kControlPeriod / (0.25 * sr));
    combMask = (sr > 100000.0 ? 16384 : (sr > 50000.0 ? 8192 : 4096)) - 1; combMem.assign ((size_t) (2 * kAllVoices) * 2 * (size_t) (combMask + 1), 0.0f);      // a whole period of 12 Hz for both channels of both filters of every voice
    loopMask = 2 * combMask + 1; loopMem.assign ((size_t) kAllVoices * 2 * (size_t) (loopMask + 1), 0.0f);
    dcCoef8 = (float) (1.0 - std::exp (-6.283185307179586 * 8.0 / sr));
    velCoef = (float) (1.0 - std::exp (-1.0 / (0.0025 * sr)));                           // 2.5 ms velocity smoothing
    spcBank.prepare (sr);
    reset();
}

void SynthEngine::reset () noexcept
{
    forgetTicks(); forgetKept(); for (auto& v : voices) v = {}; for (auto& v : echoVoices) v = {}; for (auto& e : echoSlot) e = {}; echoes.clear(); echoHpL.reset(); echoHpR.reset(); echoRest = 0; echoAge = 0x40000000u; echoRng = 0x51ED270Bu; lastChord.n = -1;
    ageCounter = 0; sampleClock = clockAt = 0;
    countdown = 0;
    wtCur = wtBase = wtNext = target.wtPos;
    cutoffLog2Cur = std::log2 (std::max (target.cutoffHz, 10.0f)); cutDyn.setup (kDynBaseHz, kDynSens, sr / (double) kControlPeriod); cutDyn.setState ((double) cutoffLog2Cur);
    resCur = target.resonance;
    pitchBend = bendSm = bendCur = bendPrev = 0.0f;
    lfoPhase = 0.0; lfoSm = 0.0f; lfoAmtCut = lfoAmtPit = lfoAmtWt = 0.0f; lfoCutOct = 0.0f; lfoWtPrev = 0.0f; subLevelCur = target.subLevel; subWaveCur = (float) target.subWave;
    warpCur = target.warpAmt; pmCur = target.pmDepth; syncCur = target.syncRatio; ringCur = target.ringMix; clickCur = target.clickLevel;
    noiseCur = target.noiseLevel; noiseColCur = target.noiseColor; noiseHpCur = std::max (20.0f, target.noiseHp); preSatCur = target.preSat; resCompCur = target.svfResComp;
    o2LvlCur = o2LvlPrev = target.osc2Level; o2PosCur = o2PosPrev = target.osc2Pos; o2PwCur = o2PwPrev = target.osc2Pw; o2PitCur = o2PitPrev = target.osc2Semi + 0.01f * target.osc2Fine;
    o3LvlCur = o3LvlPrev = target.osc3Level; o3PosCur = o3PosPrev = target.osc3Pos; o3PitCur = o3PitPrev = target.osc3Semi + 0.01f * target.osc3Fine; pmAmtCur = pmAmtPrev = target.pmEnvAmt;
    o2DetCur = target.osc2Detune; o2SprCur = target.osc2Spread; o2PanCur = target.osc2Pan; widthCur = widthPrev = target.voiceWidth; o1Cur = o1Prev = target.osc1Level; for (int k = 0; k < SpectralParams::kNumValues; ++k) spcCur[k] = target.spc.v[k]; spcPrevLevel = target.spc.v[0]; kornCur = kornPrev = target.ko[koLevel]; kornAny = true; kornHeard = kornRouted = false; for (auto& k : kornVoices) k.clear(); vSprCur = vSprPrev = target.voiceSpread;
    frameSoft = target.c6[c6Smooth] > 0.5f ? 1.0f : 0.0f;
    for (int o = 0; o < 2; ++o) { blendWay[o] = blendCur[o] = blendPrev[o] = target.c6[(size_t) (o == 0 ? c6O1Blend : c6O2Blend)]; sidesFor[o] = -1; sidesOn[o] = target.c6[c6Sym] > 0.5f; placedFor[o] = 0; sidesIn[o] = {}; slides[o] = false; }
    envOctCur = target.filterEnvOct;
    driveCur = target.drive;
    nHeld = 0; lastPolyNote = -1; detuneCur = target.detuneCents; for (auto& vv : voices) vv.accMem = 0.0f;
    sustainPedal = false;
    modWheel = wheelSm = gritCur = motionCur = 0.0f; aftertouch = aftertouchSm = 0.0f; fxEchoTime = fxSpaceMix = 0.0f; for (auto& f : fixCur) f = 0.0f; for (auto& d : slotDepth) d = 0.0f; for (auto& k : slotKey) k = 0; wiringKnown = false; liveCount = fadeCount = 0; for (auto& d : fadeDepth) d = 0.0f; for (auto& k : fadeKey) k = 0; modTop = kOldModTargets; slotEnd = kOldModSlots; sourcesUsed = 0;
    for (int n = 0; n < kNewModSlots; ++n) { bendNow[n] = target.slots[kOldModSlots + n].bend; mapKind[n] = target.slots[kOldModSlots + n].map; mapW[n] = mapShared[n] = fadeMapW[n] = 0.0f; fadeMap[n] = smOff; mapFresh[n] = true; } mapsOn = 0;
    zonesOn = zonesSet(); moveSetNow = takeMoves(); kartenCur = target.pl[plKarten]; pointsRouted = false; for (float& x : pointShared) x = 0.0f;
    takePointMods(); for (float& x : pointSharedPm) x = 0.0f;
    restartMore(); moreUsed = 0; for (float& x : moreOut) x = 0.0f; for (int k = 0; k < kNumNewMacros; ++k) macroCur[k] = target.pl[(size_t) (plMacro3 + k)]; activeCur = 0.0f;
    lfo2Phase = 0.0; lfo2Out = 0.0f; lfo2Rng = 0x2545F491u; noteRng = 0x9E3779B1u; lfo2A = randBipolar (lfo2Rng); lfo2B = randBipolar (lfo2Rng);
    fxDrive = fxEchoMix = fxEchoFb = 0.0f; for (auto& x : fxMore) x = 0.0f; lfoRateMul = 1.0f; lfo1Inc = 0.0f; menvDecayCoef = 0.99f;
    resetDrift();
    beatPos = 0.0; quietBeats = 1.0e9; transportOn = false; transportClock = 0; for (int m = 0; m < kNumMovers; ++m) { moverPos[m] = 0.0; moverOut[m] = moverHeld[m] = 0.0f; } fxReverbTime = 0.0f;
    for (int k = 0; k < kNumHyParams; ++k) hyCur[k] = hyPrev[k] = target.hy[(size_t) k];
    for (auto& d : drawnCur) d.forget();
    for (int k = 0; k < 4; ++k) { warpKind[k] = target.hy.pick (kWarpSlot[k], kNumWarpKinds); warpGate[k] = warpGatePrev[k] = warpKind[k] != 0 ? 1.0f : 0.0f; }
    for (int o = 0; o < 2; ++o) { fundOn[o] = (target.hy.pick (hOFund, kNumFundOff) & (1 << o)) != 0; fundGate[o] = fundGatePrev[o] = fundOn[o] ? 1.0f : 0.0f; }
    stackFor = -1; for (auto& w : wayStates) w.reset(); stepSends (true); stepWays (true); rests = false; fmRouted = false; for (auto& f : fmVoices) f.reset(); stepFm (true); ofm_[0].routed = ofm_[1].routed = false; for (auto& f : ofmVoices) f.reset (0); for (auto& k : ofmKept) k = {}; stepOscFm (true); loopRouted = false; stepLoop (true); stepForms (true); uniLowCur = target.wa.at (wUniLow);
    dcL.reset(); dcRr.reset(); spreadCur = target.stereoSpread; sideLr.reset(); xoverCur = std::max (20.0f, target.sideMonoHz); sideAmt = target.sideMonoHz >= 20.0f ? 1.0f : 0.0f;
}

void SynthEngine::render (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, int start, int num, float* subOut, float* gateOut, FxModOut* fx) noexcept
{
    const PinTables pin (*this);
    fxOut = fx; if (fx != nullptr) { if (fx->ways != nullptr) fx->ways->used[0] = fx->ways->used[1] = false; fx->echoUsed = fx->moreUsed = false; fx->chordEvents = fx->startEvents = fx->offEvents = 0; }
    if (num <= 0 || out.getNumChannels() == 0)
    {
        // Hosts may send MIDI with numSamples == 0 (transport stop, FL "reset"): never drop it.
        for (const auto meta : midi) { handleMidi (meta.data, meta.numBytes); startWaits = startWaits || isStart (meta.data, meta.numBytes); offWaits = offWaits || isAllOff (meta.data, meta.numBytes); }
        return;
    }
    float* left = out.getWritePointer (0, start);
    juce::FloatVectorOperations::clear (left, num);
    if (subOut != nullptr) juce::FloatVectorOperations::clear (subOut, num);
    float* const subSep = (subOut != nullptr && target.subBypass) ? subOut : nullptr;
    float* right = out.getNumChannels() > 1 ? out.getWritePointer (1, start) : nullptr;
    if (right != nullptr) juce::FloatVectorOperations::clear (right, num);

    int pos = 0; reportChord (0); if (startWaits) reportStart (0); if (offWaits) reportOff (0); startWaits = offWaits = false;
    for (const auto meta : midi)
    {
        const int t = juce::jlimit (0, num, meta.samplePosition);
        if (t > pos) { renderChunk (left + pos, right != nullptr ? right + pos : nullptr, subSep != nullptr ? subSep + pos : nullptr, t - pos, pos, gateOut); pos = t; }
        handleMidi (meta.data, meta.numBytes); reportChord (std::min (pos, num - 1)); if (isStart (meta.data, meta.numBytes)) reportStart (std::min (pos, num - 1));
        if (isAllOff (meta.data, meta.numBytes)) reportOff (std::min (pos, num - 1));
    }
    if (num > pos) renderChunk (left + pos, right != nullptr ? right + pos : nullptr, subSep != nullptr ? subSep + pos : nullptr, num - pos, pos, gateOut);

    for (int i = 0; i < num; ++i) left[i] = softClip (left[i]);   // output can never exceed +-1
    if (right != nullptr) for (int i = 0; i < num; ++i) right[i] = softClip (right[i]);
    if (fx != nullptr && fx->ways != nullptr) for (int w = 0; w < 2; ++w) if (fx->ways->used[w]) for (float* x : { fx->ways->l[w], fx->ways->r[w] }) for (int i = 0; i < num; ++i) x[i] = softClip (x[i]);
    for (int ch = 2; ch < out.getNumChannels(); ++ch)
        juce::FloatVectorOperations::copy (out.getWritePointer (ch, start), left, num);
}

double SynthEngine::startPhase (const Voice& v, int u) const noexcept
{
    switch (target.phaseMode)
    {
        case 1: return (double) target.phaseAngle - std::floor ((double) target.phaseAngle);
        case 2: return (double) hashF (v.seed, (uint32_t) u, 9u);
        case 3:                                                    // where an oscillator of this voice would be if it had been running at this pitch all along
        {
            const uint32_t slot = (uint32_t) indexOf (v);
            const double p = (double) hashF (slot * 7919u + 1u, (uint32_t) u, 21u) + (double) clockAt * incrementFor (v, pitchOf (v.note), bendCur) * (1.0 + 0.0007 * (double) (hashF (slot * 7919u + 1u, (uint32_t) u, 22u) - 0.5f));
            return p - std::floor (p);
        }
        default: break;
    }
    return legacyPhase (v, u);
}

void SynthEngine::resetOscExtras (Voice& v) noexcept
{
    for (int u = 0; u < kMaxUnison; ++u) { v.sph[u] = 0.0; v.mph[u] = 0.0; v.rph[u] = 0.0; v.sdel[u] = 0.0f; }
    if (v.shUsed) { for (auto& m : v.shMem1) m = {}; for (auto& m : v.shMem2) m = {}; v.shUsed = false; } v.fundWas[0] = v.fundWas[1] = false; v.shLate1 = v.shLate2 = v.osFill = v.os2Fill = false; v.fresh = true;
    v.syncWasOn = false; v.osLive = false; v.os2Live = false; for (auto& x : v.sdel2) x = 0.0f; for (int k = 0; k < 3; ++k) v.apX[k] = v.apY[k] = 0.0; v.panSlot = freePanSlot (v);
    v.seed = (uint32_t) (ageCounter * 2246822519u + 3266489917u); if (ofmOn || loopOn) ofmVoices[(size_t) indexOf (v)].reset (v.seed); v.driftT = 0.0;
    v.varOct = target.varAmt > 0.0f ? 0.15f * target.varAmt * (2.0f * hashF (v.seed, 77u, 5u) - 1.0f) : 0.0f;
    v.clickAge = 0; v.clickRng = 0x9E3779B9u ^ (uint32_t) (ageCounter * 2654435761u + 12345u);
    v.pk0 = v.pk1 = v.pk2 = 0.0f;
    v.spcLive = v.kornLive = v.kornReady = false;
    v.rng3 = v.seed * 1664525u + 0x3C6EF372u; v.lp3 = v.lp3b = v.nz3 = 0.0f;
    v.noiseRng = v.seed ^ 0xA511E9B3u; v.noiseRng2 = v.seed * 1664525u + 0x6C8E9CF5u;
    for (auto& c : v.npk) for (auto& x : c) x = 0.0f;
    v.nhp[0] = v.nhp[1] = 0.0f;
    v.satX[0] = v.satX[1] = 0.0; v.satF[0] = v.satF[1] = Filter2::fastTanhInt (0.0);
    const float vv = std::min (1.0f, std::max (0.0f, target.voiceVar));
    auto bip = [&v, vv] (uint32_t k) { return vv * (2.0f * hashF (v.seed, k, 11u) - 1.0f); };
    v.varF2 = 0.12f * bip (1u); v.varPitch = 0.03f * bip (2u); v.varPan = 0.12f * bip (3u); v.varWt = 0.03f * bip (4u);
    v.decAmpExp = 1.0f / (1.0f + 0.08f * bip (5u)); v.decFltExp = 1.0f / (1.0f + 0.08f * bip (6u));      // decay coefficient ^ (1 / time factor)
    v.effAmp = v.decAmpExp; v.effFlt = v.decFltExp;
    if (vv > 0.0f) setVarDecay (v, AdsrCoefs::make (target.amp, sr, target.envDecayShape), AdsrCoefs::make (target.flt, sr, target.envDecayShape));
}

void SynthEngine::advanceTimbre (int from, int to) noexcept
{
    if (target.timbreRate != tdRate)                     // new corners: the state is rescaled, so the walks go on from where they are
    {
        const float old = tdNorm; setTimbreRate (target.timbreRate); const float k = old / tdNorm;
        for (int vi = 0; vi < kAllVoices; ++vi) for (int w = 0; w < kNumTimbreWalks; ++w) { tdX[vi][w] *= k; tdY[vi][w] *= k; }
    }
    for (int vi = from; vi < to; ++vi)
        for (int k = 0; k < kNumTimbreWalks; ++k)
        {
            tdX[vi][k] += tdA * (randBipolar (tdRng[vi][k]) - tdX[vi][k]); tdY[vi][k] += tdB * (tdX[vi][k] - tdY[vi][k]);
            tdPrev[vi][k] = tdW[vi][k]; tdW[vi][k] = 2.0f * std::tanh (0.6f * tdY[vi][k] * tdNorm);
        }
}

void SynthEngine::resetDrift () noexcept
{
    resetTimbre(); tdCur = tdPrevAmt = timbreStrength (target.timbreDrift);
    const double fT = sr / (double) kControlPeriod, a = 1.0 - std::exp (-6.283185307179586 * 0.15 / fT), b = 1.0 - std::exp (-6.283185307179586 * 1.5 / fT), p = 1.0 - a, q = 1.0 - b;
    const double var = (1.0 / 3.0) * a * a * b * b * (1.0 + p * q) / ((1.0 - p * p) * (1.0 - q * q) * (1.0 - p * q));   // of the second low-pass output
    driftA = (float) a; driftB = (float) b; driftNorm = (float) (1.0 / std::sqrt (var));
    for (int vi = 0; vi < kAllVoices; ++vi)
        for (int u = 0; u < kMaxUnison; ++u)
        {
            driftRng[vi][u] = 0x6D2B79F5u ^ (uint32_t) ((vi * kMaxUnison + u + 1) * 0x9E3779B1u);
            float z = 0.0f; for (int k = 0; k < 12; ++k) z += randBipolar (driftRng[vi][u]);                // about N(0, 4)
            driftX[vi][u] = driftY[vi][u] = 0.5f * z / driftNorm;                                            // start somewhere in the stationary range
            driftW[vi][u] = std::tanh (0.6776f * driftY[vi][u] * driftNorm);
        }
}

void SynthEngine::advanceMore () noexcept
{
    moveSetNow = takeMoves();
    for (int k = 0; k < kNumNewMacros; ++k) { macroCur[k] += (target.pl[(size_t) (plMacro3 + k)] - macroCur[k]) * smoothCoef; if (std::abs (target.pl[(size_t) (plMacro3 + k)] - macroCur[k]) < 1.0e-6f) macroCur[k] = target.pl[(size_t) (plMacro3 + k)]; }
    moreUsed = (unsigned) (sourcesUsed >> srcChaos1X & 127u) | (unsigned) (sourcesUsed >> srcPathX & 3u) << 7;
    for (unsigned both : { 3u, 12u, 384u }) if ((moreUsed & both) != 0) moreUsed |= both;      // X and Y are one movement: the window shows the point where it really is
    if ((sourcesUsed >> srcActive & 1u) != 0) { float all = 0.0f; for (auto& v : voices) if (v.active) all += v.ampEnv.value(); const float to = std::min (1.0f, std::max (0.0f, (all - 1.0f) / 7.0f)); activeCur += (to - activeCur) * smoothCoef; } else activeCur = 0.0f;
    if (moreUsed == 0) return; float to[kNumMore] {};
    for (int c = 0; c < kNumChaos; ++c) if ((moreUsed >> 2 * c & 3u) != 0 && ! ownMore (2 * c)) turnOrbit (orbit[c], orbitKind[c], c, 0u, to, false);
    for (int j = 0; j <= kNumNewLfos; ++j) { newPos[j] += newStep (j); if ((moreUsed >> (4 + j) & (j < kNumNewLfos ? 1u : 3u)) != 0 && ! ownMore (4 + j)) newValue (j, newShared (j), nullptr, to); }
    for (int i = 0; i < kNumMore; ++i) if ((moreUsed >> i & 1u) != 0 && ! ownMore (i)) moreOut[i] += (to[i] - moreOut[i]) * smoothCoef;
}

void SynthEngine::advanceMovers (bool rewired) noexcept
{
    beatPos = transportOn ? (transportAt + (double) (sampleClock - transportClock)) / samplesPerBeat : beatPos + (double) kControlPeriod / samplesPerBeat;
    bool held = false; for (auto& v : voices) held = held || (v.active && v.gate);
    quietBeats = held ? 0.0 : quietBeats + (double) kControlPeriod / samplesPerBeat;
    if (rewired)
    {
        uint64_t used = 0; auto mark = [&used] (int s) { if (s >= 12 && s < kNumModSources) used |= (uint64_t) 1 << s; };      // 64 bits: the sources go on behind 31
        for (int k = 0; k < slotEnd; ++k) { mark (target.slots[k].src); mark (target.slots[k].via); if (fadeDepth[k] != 0.0f) { mark (fadeKey[k] & 255); mark (fadeKey[k] >> 16); } }
        for (int k = 0; k < pointMods.n; ++k) mark (pointMods.m[k].src);
        sourcesUsed = used; moverUsed = (unsigned) ((used >> 12 & 1u) | (used >> 14 & 14u)); envUsed = (used & (3u << 13)) != 0;
    }
    for (int m = 0; m < kNumMovers; ++m)
    {
        moverPos[m] = moverPos[m] + moverStep (m);
        if ((moverUsed >> m & 1u) != 0 && target.moverClock[m].mode == 0) moverOut[m] += (moverValue (m, sharedPos (m), nullptr) - moverOut[m]) * smoothCoef;
    }
    if (envUsed) { env3Coef = AdsrCoefs::make (target.env3, sr / (double) kControlPeriod); env4Coef = AdsrCoefs::make (target.env4, sr / (double) kControlPeriod); }
    advanceMore();
}

void SynthEngine::startMoves (Voice& v, bool silent) noexcept
{
    if (isEcho (v)) {}                                           // an answer does not start the movement of the played sound anew
    else if (! transportOn && quietBeats >= 2.0)
    {
        beatPos = 0.0; for (auto& x : moverPos) x = 0.0; for (auto& x : newPos) x = 0.0;
        bool sounding = false; for (auto& o : voices) sounding = sounding || (o.active && &o != &v);
        if (! sounding && silent) for (int m = 0; m < kNumMovers; ++m) moverOut[m] = moverValue (m, 0.0, nullptr);
        if (const unsigned asked = moreUsed | moreAsked(); asked != 0 && ! sounding && silent) { float to[kNumMore] {}; for (int j = 0; j <= kNumNewLfos; ++j) newValue (j, 0.0, nullptr, to); for (int i = 4; i < kNumMore; ++i) if (! ownMore (i)) moreOut[i] = to[i]; }
    }
    if (! isEcho (v)) quietBeats = 0.0;
    for (int m = 0; m < kNumMovers; ++m) { v.mvPos[m] = 0.0; if (silent) v.mv[m] = moverValue (m, 0.0, &v); }
    if (silent) { v.env3.reset(); v.env4.reset(); v.lfo3Fade = lfoGainAt (0, 0.0f, target.lfo3FadeMs); }
    v.env3.gateOn(); v.env4.gateOn(); startMore (v, silent);
}

float SynthEngine::srcValue (int s, const Voice* v, bool withFade, int slot) const noexcept
{
    switch (s)
    {
        case 1:  return v != nullptr ? v->fltEnv.value() : 0.0f;
        case 2:  return v != nullptr ? v->menv : 0.0f;
        case 3:  return lfo1Of (v, withFade);
        case 4:  { const float x = (v != nullptr && target.lfo2Voice) ? v->lfo2Out : lfo2Out; return (v != nullptr && withFade) ? x * v->lfoFade2 : x; }
        case 5:  return v != nullptr ? v->velocity : 0.0f;
        case 6:  return v != nullptr ? v->keyVal : 0.0f;
        case 7:  return v != nullptr ? v->rnd : 0.0f;
        case 8:  return wheelSm;
        case 9:  return gritCur;
        case 10: return motionCur;
        case 12: { const float x = moverOf (0, v); return v != nullptr && withFade ? x * v->lfo3Fade : x; }
        case 13: return v != nullptr ? v->env3.value() : 0.0f;
        case 14: return v != nullptr ? v->env4.value() : 0.0f;
        case 15: case 16: case 17: return moverOf (s - 14, v);
        case 11: return v != nullptr ? std::max (aftertouchSm, v->polyAtSm) : aftertouchSm;   // channel pressure for all, poly pressure per key (the larger one counts)
        default: break;
    }
    if (s >= srcChaos1X && s <= srcLfo6) { const float x = v != nullptr ? v->more[s - srcChaos1X] : moreOut[s - srcChaos1X]; return v != nullptr && withFade && s >= srcLfo4 ? x * v->moreFade[s - srcLfo4] : x; }
    if (s >= srcMacro3 && s <= srcMacro8) return macroCur[s - srcMacro3];
    if (s == srcPathX || s == srcPathY) return v != nullptr ? v->more[7 + s - srcPathX] : moreOut[7 + s - srcPathX];
    if (s == srcActive) return activeCur;
    if (v == nullptr) return 0.0f;
    switch (s)
    {
        case srcAlternate: return (float) ((v->count - 1u) & 1u);
        case srcDice:      return diceOf (*v, slot);
        case srcVoice:     return (float) (indexOf (*v) & 7) / 7.0f;
        case srcCard:      return moves::kCards[indexOf (*v) & 7].source;
        default:           return 0.0f;
    }
}

void SynthEngine::accumulate (const Voice* v, float* acc, bool withFade) const noexcept
{
    for (int t = 0; t < kOldModTargets; ++t) acc[t] = 0.0f;      // fixed lengths: with one that varies this turns into a library call, for every voice and every tick
    if (modTop > kOldModTargets) { for (int t = kOldModTargets; t < kPlModTargets; ++t) acc[t] = 0.0f; if (modTop > kPlModTargets) for (int t = kPlModTargets; t < kAllModTargets; ++t) acc[t] = 0.0f; }
    for (int n = 0; n < liveCount; ++n)
    {
        const int k = liveSlots[n];
        const ModSlot& sl = target.slots[k];
        if (sl.src <= 0 || sl.src >= kNumModSources || sl.dst <= 0 || sl.dst >= kAllModTargets || slotDepth[k] == 0.0f) continue;
        acc[sl.dst] += slotDepth[k] * slotSource (k, sl.src, v, withFade) * viaScale (sl.via, v, withFade, k);
    }
    for (int n = 0; n < fadeCount; ++n)                  // outgoing routes of re-wired slots
    {
        const int k = fadeSlots[n];
        if (fadeDepth[k] == 0.0f) continue;
        const int fs = fadeKey[k] & 255, fd = (fadeKey[k] >> 8) & 255, fv = fadeKey[k] >> 16;
        if (fs <= 0 || fs >= kNumModSources || fd <= 0 || fd >= kAllModTargets) continue;
        acc[fd] += fadeDepth[k] * slotSource (k, fs, v, withFade, true) * viaScale (fv, v, withFade, k);
    }
}

void SynthEngine::evalVoiceMod (Voice& v) const noexcept
{
    float acc[kAllModTargets];
    accumulate (&v, acc);
    const float cutOct = acc[7] * 4.0f + fixCur[0] * v.velocity + fixCur[1] * v.keyVal + fixCur[3] * srcValue (3, &v);
    v.mod = { acc[1] * 12.0f + fixCur[2] * v.menv, acc[2] * 0.5f, acc[3], acc[4] * 50.0f, acc[5], acc[6], cutOct, acc[8], acc[9] };
    v.mod.sync = acc[13] * 3.0f; v.mod.f2cut = acc[14] * 4.0f; v.mod.f2res = acc[15]; v.mod.warpOnly = acc[16]; v.mod.pmOnly = acc[17]; v.mod.amp = acc[18]; v.mod.pan = acc[19]; v.mod.o2lvl = acc[22]; v.mod.o2pit = acc[23] * 12.0f; v.mod.o2pos = acc[24] * 0.5f; v.mod.o2pw = acc[25] * 0.45f; v.mod.width = acc[26]; v.mod.o3lvl = acc[27]; v.mod.o3pit = acc[28] * 12.0f; v.mod.o3pos = acc[29] * 0.5f; v.mod.pmAll = acc[30]; v.mod.drift = acc[31]; v.mod.o1lvl = acc[33]; for (int k = 0; k < SpectralParams::kNumValues; ++k) v.mod.spc[k] = acc[34 + k] * SpectralParams::kScale[k];   // roadmap step 1b
    if (modTop > kOldModTargets) { for (int k = 0; k < kNumHyMod; ++k) v.mod.hy[k] = acc[kHyModTarget[k]]; for (int k = 0; k < kNumKoMod; ++k) v.mod.ko[k] = acc[kKoModTarget[k]] * kKoModScale[k]; v.mod.fm = acc[kFmDepthTarget]; v.mod.fltDec = acc[ptFltDecay]; for (int k = 0; k < 4; ++k) v.mod.pt[k] = acc[ptCurve1X + k]; if (modTop > kPlModTargets) { for (int k = 0; k < kNumC5Mod; ++k) v.mod.c5[k] = acc[kC5ModTarget[k]]; for (int k = 0; k < kNumC6Mod; ++k) v.mod.c6[k] = acc[kC6ModTarget[k]]; } }
    if (pointMods.n > 0) evalPointMods (&v, v.pm, true);
    if (kartenCur > 0.0f) { const auto& c = moves::kCards[indexOf (v) & 7]; v.mod.pitch += 0.01f * c.cents * kartenCur; v.mod.wt += c.wt * kartenCur; v.mod.cut += c.cut * kartenCur; }
    v.lfo1Fix = 0.0f;
    if (lfo1Shaped())            // the LFO destination block is global (cutoff, pitch, wave): each voice adds the difference between its own shaped LFO and the global one
    {
        v.lfo1Fix = lfo1Of (&v, true) - lfoSm;
        v.mod.cut += 2.0f * v.lfo1Fix * lfoAmtCut;
        v.mod.wt  += 0.5f * v.lfo1Fix * lfoAmtWt;
    }
}

void SynthEngine::advanceVoiceMod (Voice& v) noexcept
{
    v.modPrev = v.mod;
    v.polyAtSm += (v.polyAt - v.polyAtSm) * smoothCoef;
    if (v.lfoAge < (1 << 28)) ++v.lfoAge;
    followFade (v.lfoFade1, lfoGainAt (v.lfoAge, target.lfo1DelayMs, target.lfo1FadeMs));
    followFade (v.lfoFade2, lfoGainAt (v.lfoAge, target.lfo2DelayMs, target.lfo2FadeMs));
    advanceMoves (v);
    if (target.lfo2Voice)                                                   // per-voice LFO 2 (same shapes as the global one)
    {
        v.lfo2Ph += target.lfo2Hz * (float) kControlPeriod / (float) sr;
        if (v.lfo2Ph >= 1.0f) { v.lfo2Ph -= std::floor (v.lfo2Ph); v.lfo2A = v.lfo2B; v.lfo2B = randBipolar (v.lfo2Rng); }
        if (target.lfo2Shape == 1) v.lfo2Out += (v.lfo2B - v.lfo2Out) * smoothCoef;
        else { const float sm = v.lfo2Ph * v.lfo2Ph * (3.0f - 2.0f * v.lfo2Ph); v.lfo2Out = v.lfo2A + (v.lfo2B - v.lfo2A) * sm; }
    }
    v.pmEnvPrev = v.pmEnv;
    if (! v.pmDecay) { v.pmEnv += (float) kControlPeriod / ((float) sr * std::max (0.0005f, target.pmEnvAttackMs * 0.001f)); if (v.pmEnv >= 1.0f) { v.pmEnv = 1.0f; v.pmDecay = true; } }
    else v.pmEnv *= pmDecayCoef;
    if (! v.menvDecay) { v.menv += (float) kControlPeriod / ((float) sr * std::max (0.0005f, target.menvAttackMs * 0.001f)); if (v.menv >= 1.0f) { v.menv = 1.0f; v.menvDecay = true; } }
    else v.menv *= menvDecayCoef;
    if (lfo1PerVoice())
    {
        if (target.lfo1Oneshot) { v.lfoRun = std::min (1.0, v.lfoRun + (double) lfo1Inc); float p = lfo1Start() + (float) v.lfoRun; if (p > 1.0f) p -= 1.0f; v.lfoPh = p; }   // one cycle, then it stays at the end
        else { v.lfoPh += lfo1Inc; v.lfoPh -= std::floor (v.lfoPh); }
        v.lfoSm += (lfoShapeValue (target.lfoShape, v.lfoPh) - v.lfoSm) * smoothCoef;
    }
    if (mapsOn != 0) followMaps (&v, false); evalVoiceMod (v);
}

void SynthEngine::accumulateGlobal (float* acc) const noexcept
{
    const Voice* only = nullptr; int count = 0;
    for (auto& v : voices) if (v.active) { only = &v; ++count; }
    if (count <= 1) { accumulate (only, acc, false); return; }                // one voice: exactly its own value (LFO delay/fade is per note and does not apply to global targets)
    float sum[kAllModTargets] {}, one[kAllModTargets], wSum = 0.0f;
    for (auto& v : voices)
    {
        if (! v.active) continue;
        const float velG = target.velAmp >= 1.0f ? v.velSmooth : 1.0f - target.velAmp * (1.0f - v.velSmooth);
        const float w = v.ampEnv.value() * velG + 1.0e-6f;                    // the floor gives a plain mean while all voices are still at zero
        accumulate (&v, one, false);
        for (int t = 0; t < kOldModTargets; ++t) sum[t] += w * one[t];
        if (modTop > kOldModTargets) for (int t = kFirstNewGlobal; t <= kLastNewGlobal; ++t) sum[t] += w * one[t];
        if (pointsRouted) for (int t = ptCurve1X; t < ptCurve1X + 4; ++t) sum[t] += w * one[t];
        if (modTop > kPlModTargets) for (const int t : { (int) ctShTime, (int) ctShBlur }) sum[t] += w * one[t];
        wSum += w;
    }
    for (int t = 0; t < kOldModTargets; ++t) acc[t] = sum[t] / wSum;
    if (modTop > kOldModTargets) for (int t = kFirstNewGlobal; t <= kLastNewGlobal; ++t) acc[t] = sum[t] / wSum;      // the others behind the old 64 belong to a voice
    if (modTop > kPlModTargets) for (const int t : { (int) ctShTime, (int) ctShBlur }) acc[t] = sum[t] / wSum;
    if (pointsRouted) for (int t = ptCurve1X; t < ptCurve1X + 4; ++t) acc[t] = sum[t] / wSum;      // a note that begins starts its curves from here
}

// The values of the bound points for the whole instrument (shapers and running curves): as for the global targets, averaged over the sounding voices by their level.
void SynthEngine::sharePointMods() noexcept
{
    float sum[moves::kMaxPointMods] {}, one[moves::kMaxPointMods] {}, wSum = 0.0f;
    for (auto& v : voices)
    {
        if (! v.active) continue;
        const float velG = target.velAmp >= 1.0f ? v.velSmooth : 1.0f - target.velAmp * (1.0f - v.velSmooth);
        const float w = v.ampEnv.value() * velG + 1.0e-6f; evalPointMods (&v, one, false);
        for (int k = 0; k < pointMods.n; ++k) sum[k] += w * one[k];
        wSum += w;
    }
    if (wSum > 0.0f) for (int k = 0; k < pointMods.n; ++k) pointSharedPm[k] = sum[k] / wSum; else evalPointMods (nullptr, pointSharedPm, false);
}

bool SynthEngine::stepSides (int o, int U) noexcept
{
    const bool want = target.c6[c6Sym] > 0.5f, snap = sidesOn[o] && sidesFor[o] != U; slides[o] = false; if (! want && ! sidesOn[o]) return false;
    if (sidesIn[o].changed ((float) U, (float) curveNow[o], want ? 1.0f : 0.0f, blendCur[o], o == 0 ? target.uniShape : 0.0f, o == 0 ? spreadCur : o2SprCur))
    {
        double place[kMaxUnison], weight[kMaxUnison]; float one[kMaxUnison], level[kMaxUnison]; for (int u = 0; u < U; ++u) { one[u] = o == 0 ? 1.0f + 0.6f * target.uniShape * (1.0f - std::abs ((float) uni::evenly (u, U))) : 1.0f; place[u] = curveNow[o] != ucAsBefore ? spot[o][u] : o == 0 ? std::log2 (spreadRatio (u, 50.0f)) : uni::evenly (u, U); }
        uni::blended (blendCur[o], U, one, level); for (int u = 0; u < U; ++u) weight[u] = (double) (level[u] * level[u]); uni::sidesOf (U, want, o == 0 ? spreadCur : o2SprCur, place, weight, sideTo[o]);
    }
    bool moved = snap || ! sidesOn[o], there = true; for (int u = 0; u < U; ++u)
    {
        const float to = (float) sideTo[o][u]; float& x = sideNow[o][u]; if (snap) x = to; else { if (! sidesOn[o]) x = (float) uni::evenly (u, U); if (x != to) { x += (to - x) * smoothCoef; if (std::abs (to - x) < 1.0e-4f) x = to; moved = true; } } there = there && x == to;
    }
    sidesFor[o] = U; sidesOn[o] = want || ! there; slides[o] = moved && ! snap; return moved;
}

double SynthEngine::spreadRatio (int u, float cents) const noexcept
{
    if (curveNow[0] != ucAsBefore) return std::exp2 (spot[0][u] * (double) cents / 1200.0);      // the new curves say all about the places; "Unisono-Form" goes on weighing the copies
    const float pos = uPos[u];
    if (target.uniShape > 1.0e-4f)
    {
        const float sh = target.uniShape, ap = std::abs (pos);
        const float eff = cents * (1.0f + sh * (cents / 100.0f - 1.0f));          // fine at small values, same maximum (100 ct)
        const float pp = (pos < 0.0f ? -1.0f : 1.0f) * std::pow (ap, 1.0f + sh) * (pos > 0.0f ? 1.0f + 0.25f * sh : 1.0f - 0.25f * sh);
        return (double) std::exp2 (pp * eff / 1200.0f);
    }
    return (double) std::exp2 (pos * cents / 1200.0f);
}

void SynthEngine::setFilter (Voice& v) noexcept
{
    v.envAtFilter = v.fltEnv.value();
    const double oct = (double) cutoffLog2Cur + (double) lfoCutOct + (double) (v.accentCur * target.accentAmt * 3.0f) + (double) envOctCur * (double) v.fltEnv.value() + (double) v.varOct + (double) v.mod.cut;
    const double octT = oct + timbreCutoff (v, oct);
    v.resEff = std::min (1.0f, std::max (0.0f, resCur + v.mod.res));
    const bool otherRes = v.resEff != v.dampFor; if (otherRes) { v.dampFor = v.resEff; v.damp = resonanceToDamping (v.resEff); }
    if (otherRes || octT != v.svfFor) { v.svfFor = octT; v.filter.setCoefficients (std::exp2 (octT), v.damp, sr); v.filterR.copyCoefficients (v.filter); }
    if (target.f2Type != v.f2Type) { v.f2.reset(); v.f2R.reset(); v.f2Type = target.f2Type; }
    if (v.f2Type != 0 || extSlots[1].on())
    {
        double o2 = (double) f2OctOf (std::max (target.f2Hz, 10.0f), [] (float hz) { return std::log2 (hz); }) + (double) v.mod.f2cut + (double) v.varF2 + (double) target.f2EnvOct * (double) v.fltEnv.value()
                          + (double) target.f2Key * ((double) (v.pitchGl - 48.0f) / 12.0) + (double) (v.accMem * target.f2AccMem * 3.0f);
        o2 += timbreCutoff (v, o2);
        const float f2d = std::min (1.0f, std::max (0.0f, target.f2Drive + v.mod.pre));
        const float f2r = std::min (1.0f, std::max (0.0f, target.f2Res + v.mod.f2res));
        v.f2Oct = o2; v.f2ResE = f2r; if (v.f2Type == 0) return;
        const bool otherShape = v.f2In.changed (f2r, f2d, target.f2Comp);
        if (otherShape || o2 != v.f2For) { v.f2For = o2; v.f2.setCoefficients (std::exp2 (o2), f2r, f2d, sr, target.f2Comp); v.f2R.copyCoefficients (v.f2); }
    }
}

void SynthEngine::beginNote (Voice& v, int note, float vel, bool fresh) noexcept
{
    remakeTick (v);
    v.note = note; v.velocity = vel; v.accent = vel >= kAccentVel ? 1.0f : 0.0f; v.gate = true; v.pending = false; v.active = true; v.sustained = false;
    v.age = ++ageCounter; v.count = ++playedNotes;
    if (v.accent > 0.5f) v.accMem += 0.45f * (1.0f - v.accMem);        // accent memory charges with every accented note
    v.pitchGl = pitchOf (note); v.penv = target.pitchEnvSemis; v.pitchCur = v.pitchPrev = v.pitchGl + v.penv; v.glideNote = -1;   // (+ voice variance below)
    if (fresh) { v.accentCur = v.accent; resetOscExtras (v); v.phase = startPhase (v, 0); startOsc2 (v); v.subPhase = (double) target.subPhase; for (int u = 0; u < kMaxUnison - 1; ++u) v.uphase[u] = startPhase (v, u + 1); v.filter.reset(); v.filterR.reset(); v.f2.reset(); v.f2R.reset(); wayStates[(size_t) indexOf (v)].reset(); fmVoices[(size_t) indexOf (v)].reset(); v.stereoOn = false; v.ampEnv.reset(); v.fltEnv.reset(); v.velSmooth = vel; }   // otherwise velSmooth ramps (no click on same-key retrigger)
    v.pitchCur = v.pitchPrev = v.pitchCur + v.varPitch;
    v.ampEnv.clearFast();
    v.ampEnv.gateOn (target.attackCurve == 1); v.fltEnv.gateOn (target.fltAttackCurve == 0 ? target.attackCurve == 1 : target.fltAttackCurve == 2);
    v.polyAt = 0.0f; if (fresh) v.polyAtSm = 0.0f;                                  // a new note starts without the pressure of the old one
    v.menvDecay = false; if (fresh) v.menv = 0.0f;                                   // mod envelope: attack from the current value on a same-key retrigger
    v.pmDecay = false; if (fresh) startPmEnv (v);
    else if (v.spcLive) spcVoices[(size_t) indexOf (v)].restart();      // a sounding voice: the recording starts anew, its partials glide there
    if (! fresh && v.kornLive) { kornVoices[(size_t) indexOf (v)].restart(); v.kornReady = false; }
    v.lfoAge = 0;
    if (fresh) { v.lfoFade1 = lfoGainAt (0, target.lfo1DelayMs, target.lfo1FadeMs); v.lfoFade2 = lfoGainAt (0, target.lfo2DelayMs, target.lfo2FadeMs); }
    if (lfo1PerVoice())
    {
        v.lfoRun = 0.0; v.lfoPh = lfo1Start();
        if (! lfo1Shaped()) v.lfoSm = 0.0f;
        else if (fresh) v.lfoSm = lfoShapeValue (target.lfoShape, v.lfoPh);      // a shaped LFO starts at its start value instead of gliding up from zero
    }
    if (target.lfo2Voice) { v.lfo2Ph = 0.0f; v.lfo2Rng = 0x2545F491u ^ ((uint32_t) note * 2654435761u); v.lfo2A = randBipolar (v.lfo2Rng); v.lfo2B = randBipolar (v.lfo2Rng); v.lfo2Out = v.lfo2A; }
    v.rnd = randBipolar (noteRng); v.keyVal = keyValOf (note); for (int k = 0; k < 4; ++k) v.mod.pt[k] = pointShared[k]; for (int k = 0; k < pointMods.n; ++k) v.pm[k] = pointSharedPm[k]; zonesOn = zonesSet(); stepZones (v, fresh); startMoves (v, fresh);
    if (mapsOn != 0) followMaps (&v, fresh); evalVoiceMod (v); findDecays (v, true); v.modPrev = v.mod;
    if (lfo1Shaped()) v.pitchPrev = v.pitchCur = v.pitchGl + v.penv + lfoPitchFix (v) + v.varPitch;
    setFilter (v);
}

void SynthEngine::beginPending (Voice& v) noexcept
{
    const EchoSeeds own (*this, isEcho (v)); if (isEcho (v)) echoSlot[indexOf (v) - kNumVoices].swap = true;
    resetOscExtras (v); v.phase = startPhase (v, 0); startOsc2 (v); v.subPhase = (double) target.subPhase; for (int u = 0; u < kMaxUnison - 1; ++u) v.uphase[u] = startPhase (v, u + 1);
    v.filter.reset(); v.filterR.reset(); v.f2.reset(); v.f2R.reset(); wayStates[(size_t) indexOf (v)].reset(); fmVoices[(size_t) indexOf (v)].reset(); v.stereoOn = false; v.fltEnv.reset(); v.menv = 0.0f; v.polyAtSm = 0.0f;
    beginNote (v, v.pendingNote, v.pendingVel, false); stepZones (v, true);      // silent here: the zones of the new key count at once
    if (v.pendingFrom >= 0) { glideFrom (v, pitchOf (v.pendingFrom)); v.pendingFrom = -1; }
    startPmEnv (v); startMoves (v, true); if (moverUsed != 0 || envUsed || mapsOn != 0 || moreUsed != 0 || pointMods.n > 0) { if (mapsOn != 0) followMaps (&v, true); evalVoiceMod (v); v.modPrev = v.mod; setFilter (v); }
    v.velSmooth = v.velocity;                           // voice is silent here, no ramp needed
    if (lfo1Shaped() || target.lfo2DelayMs > 0.0f || target.lfo2FadeMs > 0.0f)   // silent voice: LFO fade and start value without a ramp
    {
        v.lfoFade1 = lfoGainAt (0, target.lfo1DelayMs, target.lfo1FadeMs); v.lfoFade2 = lfoGainAt (0, target.lfo2DelayMs, target.lfo2FadeMs);
        if (lfo1PerVoice()) v.lfoSm = lfoShapeValue (target.lfoShape, v.lfoPh);
        evalVoiceMod (v); v.modPrev = v.mod; v.pitchPrev = v.pitchCur = v.pitchGl + v.penv + lfoPitchFix (v) + v.varPitch; setFilter (v);
    }
    if (v.pendingSustained) { v.sustained = true; v.pendingSustained = false; }   // key was released while pedal down
}

void SynthEngine::takeNote (Voice& v, int note, float vel, bool retrigger, bool glide) noexcept
{
    v.pending = false; v.pendingSustained = false;
    if (retrigger || ! (v.active && v.gate))
    {
        const bool wasSounding = v.active;
        const float oldPitch = v.pitchGl;
        beginNote (v, note, vel, ! wasSounding);
        if (wasSounding && glide && target.glideSec > 0.0005f) glideFrom (v, oldPitch);   // glide from where we are
    }
    else { v.note = note; v.polyAt = 0.0f; v.velocity = vel; v.accent = vel >= kAccentVel ? 1.0f : 0.0f; v.age = ++ageCounter; v.sustained = false; v.keyVal = keyValOf (note); if (! glide) v.pitchGl = pitchOf (note); if (target.pl[plFltLeg] > 0.5f) v.fltEnv.gateOn(); }        // legato: envelopes keep running
}

void SynthEngine::noteOn (int note, float vel) noexcept
{
    if (target.voiceMode != 0) { monoNoteOn (note, vel); return; }
    const int from = polyGlideSource (note); lastPolyNote = note;
    for (auto& v : voices)                                    // same key again: retrigger in place
        if (v.active && ! v.pending && v.note == note) { beginNote (v, note, vel, false); if (from >= 0) glideFrom (v, pitchOf (from)); return; }
    const int most = std::max (1, target.pl.pick (plPolyMax, kNumVoices + 1)), how = target.pl.pick (plSteal, kNumStealModes); const auto mayUse = [this, most] (const Voice& v) { return indexOf (v) < most; };
    for (auto& v : voices)                                    // free voice
        if (! v.active && mayUse (v)) { beginNote (v, note, vel, true); if (from >= 0) glideFrom (v, pitchOf (from)); return; }

    Voice* victim = nullptr;                                  // steal: quietest releasing voice,
    if (how != stAsBefore) for (auto& v : voices) if (mayUse (v) && ! v.pending && (victim == nullptr || (how == stOldest ? v.age < victim->age : how == stLowest ? v.note < victim->note : v.note > victim->note))) victim = &v;
    if (victim == nullptr) for (auto& v : voices)             // else oldest held voice
        if (mayUse (v) && ! v.pending && ! v.gate && (victim == nullptr || v.ampEnv.value() < victim->ampEnv.value()))
            victim = &v;
    if (victim == nullptr)
        for (auto& v : voices)
            if (mayUse (v) && ! v.pending && (victim == nullptr || v.age < victim->age)) victim = &v;
    if (victim == nullptr)                                    // everything already waiting: replace oldest request
        for (auto& v : voices)
            if (mayUse (v) && (victim == nullptr || v.age < victim->age)) victim = &v;

    victim->pendingNote = note; victim->pendingVel = vel; victim->pendingSustained = false; victim->pendingFrom = from;
    victim->age = ++ageCounter;                               // newest request: the next salvo note takes another slot
    if (! victim->pending)
    {
        victim->pending = true; victim->gate = false;
        victim->ampEnv.fastRelease(); victim->fltEnv.gateOff();
    }
}

void SynthEngine::noteOff (int note) noexcept
{
    // The voice mode may have changed since the key went down (another preset): in mono the other voices still have to let go of theirs, and in poly the stack must not keep a key for later
    const bool mono = target.voiceMode != 0; if (mono) monoNoteOff (note); else removeHeld (note);
    for (auto& v : voices)
    {
        if (v.pending && v.pendingNote == note)
        {
            if (sustainPedal) v.pendingSustained = true;               // pedal keeps it: sounds once the slot is free
            else v.pending = false;                                    // released before it ever sounded
        }
        if (mono && &v == &voices[0]) continue;                        // done above
        if (v.active && v.gate && ! v.sustained && v.note == note)
        {
            if (sustainPedal) v.sustained = true;                      // hold until pedal up
            else releaseVoice (v);
        }
    }
}

void SynthEngine::handleMidi (const juce::uint8* d, int n) noexcept
{
    if (n < 1) return;
    const int type = d[0] & 0xF0;
    if (echoPar.on)
    {
        if (type == 0x90 && n >= 3 && d[2] > 0) echoes.noteOn (d[1], (float) d[2] / 127.0f, (int64_t) sampleClock, 4.0 * (transportOn ? (transportAt + (double) (sampleClock - transportClock)) / samplesPerBeat : beatPos));
        else if ((type == 0x80 || type == 0x90) && n >= 2) echoes.noteOff (d[1], (int64_t) sampleClock, sustainPedal);
        else if (type == 0xB0 && n >= 3 && ((d[1] == 64 && d[2] < 64) || d[1] == 121)) echoes.pedalUp ((int64_t) sampleClock);
    }
    if (type == 0xB0 && n >= 3 && (d[1] == 120 || d[1] == 123)) clearEchoes (d[1] == 120);
    if (type == 0x90 && n >= 3 && d[2] > 0)
        noteOn (d[1], (float) d[2] / 127.0f);
    else if ((type == 0x80 || type == 0x90) && n >= 2)
        noteOff (d[1]);
    else if (type == 0xD0 && n >= 2) aftertouch = (float) d[1] / 127.0f;                // channel pressure
    else if (type == 0xA0 && n >= 3)                                                    // polyphonic pressure: only the voices of that key
    { for (auto& v : voices) if (v.active && v.gate && ! v.pending && v.note == d[1]) v.polyAt = (float) d[2] / 127.0f; }
    else if (type == 0xE0 && n >= 3)
        pitchBend = ((float) (d[1] | (d[2] << 7)) - 8192.0f) / 8192.0f;
    else if (type == 0xB0 && n >= 3)
    {
        if (d[1] == 64)  setSustainPedal (d[2] >= 64);
        else if (d[1] == 1) modWheel = (float) d[2] / 127.0f;
        else if (d[1] == 121) { pitchBend = 0.0f; modWheel = 0.0f; aftertouch = 0.0f; for (auto& v : voices) v.polyAt = 0.0f; setSustainPedal (false); }          // reset all controllers
        else if (d[1] == 120 || d[1] == 123)                                           // all sound / all notes off
        {
            nHeld = 0;
            for (auto& v : voices)
            {
                v.pending = false; v.pendingSustained = false;
                releaseVoice (v);
                if (d[1] == 120) v.ampEnv.fastRelease();
            }
        }
    }
}

void SynthEngine::tickEchoes () noexcept
{
    for (int k = 0; k < kEchoVoices; ++k)
    {
        auto& s = echoSlot[k]; auto& v = echoVoices[(size_t) k]; if (! v.active) continue;
        if (s.swap) { s.swap = false; s.n = s.next; placeEcho (s); }      // side, level and filter of a voice that was taken over change on the grid
        if (v.pending ? echoes.ended (s.next, (int64_t) sampleClock, echoPar) : false) v.pending = false;
        else if (v.gate && echoes.ended (s.n, (int64_t) sampleClock, echoPar)) releaseVoice (v);
    }
    if (echoPar.on) echoes.tick ((int64_t) sampleClock, sr, echoPar, [this] (const EchoNote& n) { startEcho (n); });
    const double hp = std::max (150.0, (double) echoPar.bassHz); echoHpL.setFreq (hp, sr); echoHpR.setFreq (hp, sr);
}

void SynthEngine::renderEchoes (float* l, float* r, int m) noexcept
{
    const bool any = echoesSound(); if (any) echoRest = (int) (0.1 * sr); else if (echoRest > 0) echoRest -= m;      // the high-pass rings out
    std::fill_n (l, m, 0.0f); std::fill_n (r, m, 0.0f); if (echoRest <= 0) { if (! any) { echoHpL.reset(); echoHpR.reset(); } return; }
    renderVoices (&echoVoices[0], kEchoVoices, m, kControlPeriod - countdown, true);
    for (int k = 0; k < kEchoVoices; ++k)
    {
        auto& v = echoVoices[(size_t) k]; if (! v.active) continue;
        float a[kControlPeriod] {}, b[kControlPeriod] {}; auto& s = echoSlot[k]; mixVoice (stretches[kNumVoices + k], a, b, nullptr, m);
        for (int i = 0; i < m; ++i) { s.lpL += s.coef * (a[i] - s.lpL); s.lpR += s.coef * (b[i] - s.lpR); l[i] += s.gl * s.lpL; r[i] += s.gr * s.lpR; }
    }
    for (int i = 0; i < m; ++i) { float lo; echoHpL.process (l[i], lo, l[i]); echoHpR.process (r[i], lo, r[i]); }
}

void SynthEngine::reportChord (int at) noexcept
{
    if (fxOut == nullptr || fxOut->chord == nullptr || fxOut->chordMax < 1) return;
    ChordEvent e; e.at = at; auto add = [&e] (int note) { for (int k = 0; k < e.n; ++k) if (e.note[k] == note) return; if (e.n < kChordNotes) e.note[e.n++] = (int8_t) note; };
    if (target.voiceMode != 0) { if (voices[0].active && voices[0].gate) add (voices[0].note); for (int k = nHeld; k-- > 0;) add (held[k].note); }
    else
    {
        unsigned below = ~0u;
        while (e.n < kChordNotes)
        {
            const Voice* best = nullptr; for (auto& v : voices) if (v.active && (v.gate || v.pending) && v.age < below && (best == nullptr || v.age > best->age)) best = &v;
            if (best == nullptr) break;
            below = best->age; add (best->pending ? best->pendingNote : best->note);
        }
    }
    for (int i = 1; i < e.n; ++i) { const int8_t v = e.note[i]; int j = i; while (j > 0 && e.note[j - 1] > v) { e.note[j] = e.note[j - 1]; --j; } e.note[j] = v; } if (e.n == lastChord.n && std::equal (e.note, e.note + e.n, lastChord.note)) return;
    lastChord = e; if (fxOut->chordEvents < fxOut->chordMax) ++fxOut->chordEvents;      // more changes than fit into one block: the last entry takes the newest state
    fxOut->chord[fxOut->chordEvents - 1] = e;
}

void SynthEngine::renderChunk (float* dst, float* dstR, float* sub, int n, int off, float* gateOut) noexcept
{
    while (n > 0)
    {
        if (countdown == 0) startTick();
        const int m = untilStart (juce::jmin (n, countdown), dstR != nullptr); if (gateOut != nullptr) fillGate (gateOut + off, m);
        if (fxOut != nullptr)
        {
            for (int i = 0; i < m; ++i) { fxOut->drive[off + i] = fxDrive; fxOut->echoMix[off + i] = fxEchoMix; fxOut->echoFb[off + i] = fxEchoFb; if (fxOut->echoTime != nullptr) fxOut->echoTime[off + i] = fxEchoTime; if (fxOut->spaceMix != nullptr) fxOut->spaceMix[off + i] = fxSpaceMix; if (fxOut->reverbTime != nullptr) fxOut->reverbTime[off + i] = fxReverbTime; }
            if (fxOut->more != nullptr)
            {
                for (int t = 0; t < kNumOldFxMod; ++t) std::fill_n (fxOut->more[t] + off, m, fxMore[t]);
                if (modTop > kOldModTargets && ! fxOut->moreUsed) { fxOut->moreUsed = true; for (int t = kNumOldFxMod; t < kNumFxMod; ++t) std::fill_n (fxOut->more[t], off, 0.0f); }
                if (fxOut->moreUsed) for (int t = kNumOldFxMod; t < kNumFxMod; ++t) std::fill_n (fxOut->more[t] + off, m, fxMore[t]);
            }
            if (fxEchoMix != 0.0f) fxOut->echoUsed = true;
        }
        renderVoices (&voices[0], kNumVoices, m, kControlPeriod - countdown, dstR != nullptr);
        for (auto& v : voices) if (v.active) mixVoice (stretches[indexOf (v)], dst, dstR, sub, m);
        if (fxOut != nullptr && fxOut->ways != nullptr) sendVoices (*fxOut->ways, m, off, kControlPeriod - countdown, dstR != nullptr, sub != nullptr);
        if (fxOut != nullptr && fxOut->melodyL != nullptr) renderEchoes (fxOut->melodyL + off, fxOut->melodyR + off, m);
        sampleClock += (uint64_t) m; clockAt = sampleClock;
        if constexpr (kDcBlock)
            for (int i = 0; i < m; ++i)
            {
                dst[i] = (float) dcL.process ((double) dst[i]);
                if (dstR != nullptr) dstR[i] = (float) dcRr.process ((double) dstR[i]);
            }
        if (driveCur > 1.0e-4f)                                   // stateless per-sample shaper, gain constant within a tick
        {
            const float g = 1.0f + 9.0f * driveCur;
            for (int i = 0; i < m; ++i) { dst[i] = std::tanh (g * dst[i]); if (dstR != nullptr) dstR[i] = std::tanh (g * dstR[i]); }
        }
        if (dstR != nullptr)                                      // mid/side: the side signal loses everything below ~150 Hz, so the bass is mono
            for (int i = 0; i < m; ++i)                           // (L == R gives side == 0 exactly: the mono path stays bit-identical)
            {
                const float mid = 0.5f * (dst[i] + dstR[i]), sd = 0.5f * (dst[i] - dstR[i]);
                float lo, y;
                sideLr.process (sd, lo, y);                       // LR4 high-pass on the side signal
                if (sideAmt < 1.0f) y = sd + (y - sd) * sideAmt;    // side_mono_hz off: blend to the unfiltered side (the filter keeps running, so switching does not click)
                dst[i] = mid + y; dstR[i] = mid - y;
            }
        dst += m; if (dstR != nullptr) dstR += m; if (sub != nullptr) sub += m; n -= m; off += m; countdown -= m;
        if (countdown == 0) endTick();
    }
}

void SynthEngine::startTick () noexcept
{
    forgetTicks();
    tickEchoes();
    xoverCur += (std::max (20.0f, target.sideMonoHz) - xoverCur) * smoothCoef; sideLr.setFreq (xoverCur, sr); sideAmt += ((target.sideMonoHz >= 20.0f ? 1.0f : 0.0f) - sideAmt) * smoothCoef;   // crossover frequency glides on the control grid
    // Paket 3: smoothed matrix inputs, LFO 2, then the global targets (from the previous tick's sources; per-note sources are level-weighted over the voices)
    {
        wheelSm += (modWheel - wheelSm) * smoothCoef; aftertouchSm += (aftertouch - aftertouchSm) * smoothCoef; gritCur += (target.macroGrit - gritCur) * smoothCoef; motionCur += (target.macroMotion - motionCur) * smoothCoef;
        const float fx[4] { target.modVelCut, target.modKeyCut, target.modEnvPitch, target.modLfo1Cut };
        for (int k = 0; k < 4; ++k) fixCur[k] += (fx[k] - fixCur[k]) * smoothCoef;
        slotEnd = kNumModSlots; while (slotEnd > kOldModSlots && target.slots[slotEnd - 1].src == 0 && target.slots[slotEnd - 1].dst == 0 && slotDepth[slotEnd - 1] == 0.0f && fadeDepth[slotEnd - 1] == 0.0f) --slotEnd;      // the new connections cost nothing while they are empty
        moveSetNow = takeMoves(); const bool rebound = ! (moveSetNow->points == pointMods); if (rebound) takePointMods();
        bool rewired = rebound || ! wiringKnown || slotEnd != wiredEnd; wiringKnown = true; wiredEnd = slotEnd;      // what follows from the connections alone is worked out again only when one of them changes, begins, ends or fades
        for (int k = 0; k < slotEnd; ++k)
        {
            const ModSlot& sl = target.slots[k];
            const int key = sl.src | (sl.dst << 8) | (sl.via << 16); const bool gave = slotDepth[k] != 0.0f; rewired = rewired || key != slotKey[k] || fadeDepth[k] != 0.0f;
            if (key != slotKey[k])                                       // re-routed slot: the new route fades in, the old one fades out (neither jumps)
            {
                if (slotDepth[k] != 0.0f) { fadeKey[k] = slotKey[k]; fadeDepth[k] = slotDepth[k]; if (k >= kOldModSlots) { fadeMap[k - kOldModSlots] = mapKind[k - kOldModSlots]; fadeMapW[k - kOldModSlots] = mapW[k - kOldModSlots]; } }
                slotKey[k] = key; slotDepth[k] = 0.0f;
            }
            slotDepth[k] += (sl.depth - slotDepth[k]) * smoothCoef; rewired = rewired || gave != (slotDepth[k] != 0.0f);
            if (fadeDepth[k] != 0.0f) { fadeDepth[k] -= fadeDepth[k] * smoothCoef; if (std::abs (fadeDepth[k]) < 1.0e-5f) fadeDepth[k] = 0.0f; }
        }
        lfo2Phase += (double) target.lfo2Hz * kControlPeriod / sr;
        if (lfo2Phase >= 1.0) { lfo2Phase -= std::floor (lfo2Phase); lfo2A = lfo2B; lfo2B = randBipolar (lfo2Rng); }
        if (target.lfo2Shape == 1) lfo2Out += (lfo2B - lfo2Out) * smoothCoef;                 // sample & hold (new value at each cycle start, 5 ms glide)
        else { const float ph = (float) lfo2Phase, sm = ph * ph * (3.0f - 2.0f * ph); lfo2Out = lfo2A + (lfo2B - lfo2A) * sm; }
        if (rewired)
        {
            liveCount = fadeCount = 0; for (int k = 0; k < slotEnd; ++k) { if (slotDepth[k] != 0.0f) liveSlots[liveCount++] = k; if (fadeDepth[k] != 0.0f) fadeSlots[fadeCount++] = k; }      // accumulate() runs for every voice and tick: over the ones that give something, in their order
            widthRouted = false; for (int k = 0; k < slotEnd; ++k) widthRouted = widthRouted || (slotDepth[k] != 0.0f && (slotKey[k] >> 8 & 255) == 26) || (fadeDepth[k] != 0.0f && (fadeKey[k] >> 8 & 255) == 26);
            spcWideRouted = kornRouted = fmRouted = pointsRouted = loopRouted = ofm_[0].routed = ofm_[1].routed = false; modTop = kOldModTargets;
            for (int k = 0; k < slotEnd; ++k) for (const int to : { slotDepth[k] != 0.0f ? slotKey[k] >> 8 & 255 : 0, fadeDepth[k] != 0.0f ? fadeKey[k] >> 8 & 255 : 0 }) { spcWideRouted = spcWideRouted || to == 42; if (to >= kOldModTargets) { modTop = std::max (modTop, to >= kPlModTargets ? (int) kAllModTargets : (int) kPlModTargets); kornRouted = kornRouted || to == kKoModTarget[kmoLevel]; fmRouted = fmRouted || to == kFmDepthTarget; pointsRouted = pointsRouted || (to >= ptCurve1X && to < ptCurve1X + 4); ofm_[0].routed = ofm_[0].routed || to == ctO1Fm; ofm_[1].routed = ofm_[1].routed || to == ctO2Fm; loopRouted = loopRouted || to == ctO1Fb; } }
        }
        kartenCur += (target.pl[plKarten] - kartenCur) * smoothCoef; if (std::abs (target.pl[plKarten] - kartenCur) < 1.0e-5f) kartenCur = target.pl[plKarten];
        advanceMovers (rewired); zonesOn = zonesSet(); stepMaps(); if (mapsOn != 0) followMaps (nullptr, false);
        float acc[kAllModTargets];
        accumulateGlobal (acc);
        for (int k = 0; k < 4; ++k) pointShared[k] = pointsRouted ? acc[ptCurve1X + k] : 0.0f;
        if (pointMods.n > 0) sharePointMods();
        fxDrive = acc[10]; fxEchoMix = acc[11]; fxEchoFb = 0.5f * acc[11];
        fxEchoTime = acc[20]; fxSpaceMix = acc[21]; fxReverbTime = acc[32]; for (int t = 0; t < kNumOldFxMod; ++t) fxMore[t] = acc[kFxModTarget[t]];
        for (int t = kNumOldFxMod; t < kNumFxMod; ++t) fxMore[t] = modTop > kFxModTarget[t] ? acc[kFxModTarget[t]] : 0.0f;
        lfoRateMul = acc[12] != 0.0f ? std::exp2 (2.0f * acc[12]) : 1.0f;
        lfo1Inc = (float) ((double) (target.lfoHz * lfoRateMul) * kControlPeriod / sr);
        auto fade = [this] (float x) { return (float) std::exp (-6.9078 * (double) kControlPeriod / ((double) std::max (0.002f, x) * sr)); };
        pmDecayCoef = pmDecOf (target.pmEnvDecayMs * 0.001f, fade);
        menvDecayCoef = menvDecOf (target.menvDecayMs * 0.001f, fade);
    }
    // LFO (global, on the control grid; each destination's amount is smoothed so switching the destination does not click)
    {
        lfoPhase += (double) (target.lfoHz * lfoRateMul) * kControlPeriod / sr; lfoPhase -= std::floor (lfoPhase);
        const float p = (float) lfoPhase;
        float L;
        switch (target.lfoShape)
        {
            case 1:  L = p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f); break;
            case 2:  L = p < 0.5f ? 1.0f : -1.0f; break;
            case 3:  L = 1.0f - 2.0f * p; break;
            default: L = std::sin (6.28318530718f * p); break;
        }
        lfoSm += (L - lfoSm) * smoothCoef;
        const float dep = std::max (0.0f, std::min (target.lfoDepth, 1.0f));
        lfoAmtCut += ((target.lfoDest == 1 ? dep : 0.0f) - lfoAmtCut) * smoothCoef;
        lfoAmtPit += ((target.lfoDest == 2 ? dep : 0.0f) - lfoAmtPit) * smoothCoef;
        lfoAmtWt  += ((target.lfoDest == 3 ? dep : 0.0f) - lfoAmtWt)  * smoothCoef;
        lfoCutOct = 2.0f * lfoSm * lfoAmtCut;
        lfoPit = lfoSm * lfoAmtPit;                    // in bend units (1.0 = 2 semitones)
        lfoWtNow = 0.5f * lfoSm * lfoAmtWt;
    }
    subLevelCur += (target.subLevel - subLevelCur) * smoothCoef;
    subWaveCur  += ((float) target.subWave - subWaveCur) * smoothCoef;
    warpCur += (target.warpAmt - warpCur) * smoothCoef; pmCur += (target.pmDepth - pmCur) * smoothCoef;
    syncCur += (target.syncRatio - syncCur) * smoothCoef; ringCur += (target.ringMix - ringCur) * smoothCoef;
    clickCur += (target.clickLevel - clickCur) * smoothCoef;      // was a hard copy (Neon review part B)
    noiseCur += (target.noiseLevel - noiseCur) * smoothCoef; noiseColCur += (target.noiseColor - noiseColCur) * smoothCoef;
    noiseHpCur += (std::max (20.0f, target.noiseHp) - noiseHpCur) * smoothCoef;
    preSatCur += (target.preSat - preSatCur) * smoothCoef;
    resCompCur += (target.svfResComp - resCompCur) * smoothCoef;
    o2LvlPrev = o2LvlCur; o2LvlCur += (target.osc2Level - o2LvlCur) * smoothCoef; if (std::abs (target.osc2Level - o2LvlCur) < 1.0e-6f) o2LvlCur = target.osc2Level;
    o2PosPrev = o2PosCur; o2PosCur += (target.osc2Pos - o2PosCur) * smoothCoef;
    o2PwPrev = o2PwCur; o2PwCur += (target.osc2Pw - o2PwCur) * smoothCoef;
    o2PitPrev = o2PitCur; o2PitCur += (target.osc2Semi + 0.01f * target.osc2Fine - o2PitCur) * smoothCoef;
    {
        auto snap = [this] (float& x, float to) { x += (to - x) * smoothCoef; if (std::abs (to - x) < 1.0e-5f) x = to; };
        o3LvlPrev = o3LvlCur; snap (o3LvlCur, target.osc3Level); o3PosPrev = o3PosCur; snap (o3PosCur, target.osc3Pos); o3PitPrev = o3PitCur; snap (o3PitCur, target.osc3Semi + 0.01f * target.osc3Fine);
        pmAmtPrev = pmAmtCur; snap (pmAmtCur, target.pmEnvAmt);
        o1Prev = o1Cur; snap (o1Cur, target.osc1Level); spcPrevLevel = spcCur[0]; for (int k = 0; k < SpectralParams::kNumValues; ++k) snap (spcCur[k], target.spc.v[k]);
        widthPrev = widthCur; snap (widthCur, target.voiceWidth); vSprPrev = vSprCur; snap (vSprCur, target.voiceSpread);
        snap (o2DetCur, target.osc2Detune); snap (o2SprCur, target.osc2Spread); snap (o2PanCur, target.osc2Pan);
        stepSends (false); if (! hybridRests()) stepHybrid();
        stepFm (false); stepOscFm (false); stepLoop (false); stepForms (false); snap (uniLowCur, target.wa.at (wUniLow));
        { const float to = target.c6[c6Smooth] > 0.5f ? 1.0f : 0.0f; if (frameSoft != to) frameSoft = to > frameSoft ? std::min (1.0f, frameSoft + 1.0f / 64.0f) : std::max (0.0f, frameSoft - 1.0f / 64.0f); }
        for (int o = 0; o < 2; ++o) { blendPrev[o] = blendCur[o]; snap (blendWay[o], target.c6[(size_t) (o == 0 ? c6O1Blend : c6O2Blend)]); snap (blendCur[o], blendWay[o]); }
        unison2Cur = std::max (1, std::min (target.osc2Unison, kMaxUnison2)); const bool places2 = stepPlaces (1, unison2Cur), sides2 = stepSides (1, unison2Cur); o2Wide = (unison2Cur > 1 && o2SprCur > 0.0f) || o2PanCur != 0.0f;
        const bool otherSpread = spread2In.changed (unison2Cur, o2SprCur, o2PanCur, o2DetCur, blendCur[1]) || sides2 || places2; if (otherSpread) side2 = 0.0f;
        float level2[kMaxUnison2], one2[kMaxUnison2]; for (auto& x : one2) x = 1.0f; if (otherSpread) uni::blended (blendCur[1], unison2Cur, one2, level2);
        if (otherSpread) for (int u = 0; u < unison2Cur; ++u)
        {
            const float pos = unison2Cur > 1 ? 2.0f * (float) u / (float) (unison2Cur - 1) - 1.0f : 0.0f, th = 0.78539816f * (1.0f + std::min (1.0f, std::max (-1.0f, (sidesOn[1] ? sideNow[1][u] : pos) * o2SprCur + o2PanCur)));
            was2[u][0] = g2L[u]; was2[u][1] = g2R[u]; g2L[u] = 1.41421356f * std::cos (th); g2R[u] = 1.41421356f * std::sin (th); side2 += level2[u] * level2[u] * 0.25f * (g2L[u] - g2R[u]) * (g2L[u] - g2R[u]) / (float) unison2Cur;
            u2Ratio[u] = unison2Cur > 1 ? (curveNow[1] == ucAsBefore ? std::exp2 ((double) (pos * o2DetCur) / 1200.0) : std::exp2 (spot[1][u] * (double) o2DetCur / 1200.0)) : 1.0;
        }
    }
    noiseHpG = noiseHpOf (noiseHpCur, [this] (float x) { const float g = std::tan (3.14159265f * std::min (x, (float) (0.45 * sr)) / (float) sr); return g / (1.0f + g); });
    wtBase = std::min (1.0f, std::max (0.0f, wtCur + lfoWtPrev));
    wtNext = wtCur + (target.wtPos - wtCur) * smoothCoef;
    wtEnd  = std::min (1.0f, std::max (0.0f, wtNext + lfoWtNow));
    wtStep = (wtEnd - wtBase) / (float) kControlPeriod;
    lfoWtPrev = lfoWtNow;
    if constexpr (kDynSmooth) cutoffLog2Cur = (float) cutDyn.next ((double) cutOctOf (std::max (target.cutoffHz, 10.0f), [] (float hz) { return std::log2 (hz); }));
    else cutoffLog2Cur += (std::log2 (std::max (target.cutoffHz, 10.0f)) - cutoffLog2Cur) * cutoffCoef;
    resCur        += (target.resonance - resCur) * smoothCoef;
    envOctCur     += (target.filterEnvOct - envOctCur) * smoothCoef;   // depth and bend glide like the other controls
    bendPrev       = bendCur;
    bendSm        += (pitchBend - bendSm) * smoothCoef;
    const int down = target.pl.pick (plBendDn, 25);           // 0 = as far as upwards, else semitones
    bendCur        = down > 0 && bendSm < 0.0f ? bendSm * 0.5f * (float) down + lfoPit : bendSm * (target.bendRange == 2 ? 6.0f : (target.bendRange == 1 ? 3.5f : 1.0f)) + lfoPit;   // increments use 2 st per unit: +-2 / +-7 / +-12 st
    driveCur      += (target.drive - driveCur) * smoothCoef;
    detuneCur     += (target.detuneCents - detuneCur) * smoothCoef;
    for (auto& vv : voices) vv.accMem *= accMemDecay;   // per voice (a chord accent no longer opens filter 2 on every other voice)
    unisonCur = std::max (1, std::min (target.unison, kMaxUnison));
    spreadCur += (target.stereoSpread - spreadCur) * smoothCoef;
    penvDecay = penvDecOf (target.pitchEnvMs * 0.001f, [this] (float x) { return (float) std::exp (-(double) kControlPeriod / ((double) std::max (0.002f, x) * sr)); });
    const bool places1 = stepPlaces (0, unisonCur), sides1 = stepSides (0, unisonCur);
    if (spreadIn.changed (spreadCur, unisonCur) || sides1) for (int u = 0; u < unisonCur; ++u)
    {
        const float pos = unisonCur > 1 ? 2.0f * (float) u / (float) (unisonCur - 1) - 1.0f : 0.0f;
        const float th = 0.78539816f * (1.0f + spreadCur * (sidesOn[0] ? sideNow[0][u] : pos));               // 0 = hard left ... pi/2 = hard right, constant power
        was1[u][0] = gL[u]; was1[u][1] = gR[u]; gL[u] = 1.41421356f * std::cos (th); gR[u] = 1.41421356f * std::sin (th);
    }
    const bool otherStack = stepStack();
    if (detuneIn.changed (detuneCur, target.uniShape, unisonCur) || otherStack || places1)
    {
        for (int u = 0; u < unisonCur; ++u)
        {
            const float pos = unisonCur > 1 ? 2.0f * (float) u / (float) (unisonCur - 1) - 1.0f : 0.0f;
            uPos[u] = pos;
            uRatio[u] = unisonRatio (u, detuneCur);
            uW[u] = target.uniShape > 1.0e-4f ? 1.0f + 0.6f * target.uniShape * (1.0f - std::abs (pos)) : 1.0f;
        }
        if (target.uniShape > 1.0e-4f && unisonCur > 1) { float s2 = 0; for (int u = 0; u < unisonCur; ++u) s2 += uW[u] * uW[u]; const float k = std::sqrt ((float) unisonCur / s2); for (int u = 0; u < unisonCur; ++u) uW[u] *= k; }
        if (unisonCur == 1) uW[0] = 1.0f;
    }
    side1 = 0.0f; if (unisonCur > 1 && spreadCur > 1.0e-4f) { float level[kMaxUnison]; uni::blended (blendCur[0], unisonCur, uW, level); for (int u = 0; u < unisonCur; ++u) side1 += 0.25f * level[u] * level[u] * (gL[u] - gR[u]) * (gL[u] - gR[u]) / (float) unisonCur; }
    if (target.driftMode == 1) { advanceDrift (0, kNumVoices); if (echoesSound()) advanceDrift (kNumVoices, kAllVoices); }
    { const float ts = timbreOf (target.timbreDrift, timbreStrength); tdPrevAmt = tdCur; tdCur += (ts - tdCur) * smoothCoef; if (std::abs (ts - tdCur) < 1.0e-6f) tdCur = ts; }
    { bool walk = tdCur > 0.0f || tdPrevAmt > 0.0f; for (auto& v : voices) walk = walk || (v.active && (v.mod.drift != 0.0f || v.modPrev.drift != 0.0f)); if (walk) advanceTimbre (0, kNumVoices);
      bool own = tdCur > 0.0f || tdPrevAmt > 0.0f; for (auto& v : echoVoices) own = own || (v.active && (v.mod.drift != 0.0f || v.modPrev.drift != 0.0f)); if (own && echoesSound()) advanceTimbre (kNumVoices, kAllVoices); }
    const float glideTick = target.glideSec > 0.0005f ? glideOf (target.glideSec, [this] (float x) { return (float) (1.0 - std::exp (-(double) kControlPeriod / ((double) x * sr))); }) : 1.0f;
    auto tickVoice = [&] (Voice& v)
    {
        v.pitchPrev = v.pitchCur; v.driftT += (double) kControlPeriod / sr;
        if ((target.voiceMode == 0 && ! target.polyGlide) || glideTick >= 1.0f || isEcho (v)) v.pitchGl = pitchOf (v.note);
        else if (target.glideMode == 0) v.pitchGl = v.pitchGl + (pitchOf (v.note) - v.pitchGl) * glideTick;
        else                                                    // constant rate / linear: fixed step per tick, clamped at the target
        {
            const float perTick = (float) ((double) kControlPeriod / ((double) target.glideSec * sr)), d = pitchOf (v.note) - v.pitchGl;
            if (v.glideNote != v.note) { v.glideNote = v.note; v.glideStep = std::abs (d) * perTick; }   // linear: the step is fixed when the target changes
            const float step = target.glideMode == 1 ? 12.0f * perTick : v.glideStep;
            v.pitchGl = std::abs (d) <= step * 1.0001f ? pitchOf (v.note) : v.pitchGl + (d > 0.0f ? step : -step);
        }
        if (v.active) { advanceVoiceMod (v); stepZones (v, false); }
        v.pitchCur = v.pitchGl + v.penv + v.mod.pitch + lfoPitchFix (v) + v.varPitch;
        if (const float td = driftNow (v); td > 0.0f) v.pitchCur += kTimbrePitch * td * tdW[indexOf (v)][twPitch];      // at most +-2 ct
        v.penv *= penvDecay;
    };
    for (auto& v : voices) tickVoice (v);
    const bool answering = echoesSound(); if (answering) for (auto& v : echoVoices) { v.accMem *= accMemDecay; if (v.active) tickVoice (v); }
    if (! kornRests()) stepKorn();
    { const Voice* last = nullptr; for (auto& v : voices) if (v.active && (last == nullptr || v.age > last->age)) last = &v; if (last != nullptr) for (int m = 0; m < kNumMovers; ++m) moverHeld[m] = last->mv[m]; if (last != nullptr && moreUsed != 0) for (int i = 0; i < kNumMore; ++i) if ((moreUsed >> i & 1u) != 0 && ownMore (i)) moreOut[i] = last->more[i]; }
    ampCoef = ampKept.at (target.amp, sr, target.envDecayShape);
    if (answering) { auto soft = target.amp; soft.attack = std::max (soft.attack, kEchoAttack); ampCoefEcho = echoKept.at (soft, sr, target.envDecayShape); }
    fltCoef = fltKept.at (target.flt, sr, target.envDecayShape);
    for (auto& v : voices) if (v.active) { findDecays (v, false); if (v.effAmp != 1.0f || v.effFlt != 1.0f) setVarDecay (v, ampCoef, fltCoef); }
    if (answering) for (auto& v : echoVoices) if (v.active) { findDecays (v, false); if (v.effAmp != 1.0f || v.effFlt != 1.0f) setVarDecay (v, ampCoefEcho, fltCoef); setFilter (v); if (waysOn) stepExt (v); if (loopOn) moveLoop (v); }
    for (auto& v : voices) if (v.active) { v.accentCur += (v.accent - v.accentCur) * smoothCoef; setFilter (v); if (waysOn) stepExt (v); if (loopOn) moveLoop (v); }
    countdown = kControlPeriod;
}

double SynthEngine::driftFactor (const Voice& v, int walk, uint32_t id) const noexcept
{
    if (target.driftCents > 1.0e-4f && target.driftMode == 1)
        return std::exp2 ((double) target.driftCents * (double) driftW[indexOf (v)][walk] / 1200.0);
    if (target.driftCents > 1.0e-4f)
    {
        const double t = v.driftT, c = target.driftCents;
        const double a = 0.6 * std::sin (6.283185307179586 * ((0.23 + 0.17 * hashF (v.seed, id, 1u)) * t + hashF (v.seed, id, 2u)));
        const double b = 0.4 * std::sin (6.283185307179586 * ((0.71 + 0.40 * hashF (v.seed, id, 3u)) * t + hashF (v.seed, id, 4u)));
        return std::exp2 (c * (a + b) / 1200.0);
    }
    return 1.0;
}

float SynthEngine::noiseSample (Voice& v, int ch) const noexcept
{
    if (ch == 0) v.noiseRng = v.noiseRng * 1664525u + 1013904223u;          // channel 0 is called first each sample
    float x = (float) (int32_t) v.noiseRng * (1.0f / 2147483648.0f);
    if (ch == 1) { v.noiseRng2 = v.noiseRng2 * 1664525u + 1013904223u; x = 0.7f * x + 0.714f * (float) (int32_t) v.noiseRng2 * (1.0f / 2147483648.0f); }
    if (noiseColCur > 1.0e-4f)
    {
        float* p = v.npk[ch];
        p[0] = 0.99765f * p[0] + x * 0.0990460f; p[1] = 0.96300f * p[1] + x * 0.2965164f; p[2] = 0.57000f * p[2] + x * 1.0526913f;
        x += std::min (1.0f, noiseColCur) * (0.3378f * (p[0] + p[1] + p[2] + x * 0.1848f) - x);   // 0.3378: same rms as the white noise
    }
    if (noiseHpCur > 20.5f) { const float d = (x - v.nhp[ch]) * noiseHpG, lp = d + v.nhp[ch]; v.nhp[ch] = lp + d; x -= lp; }
    return x;
}

void SynthEngine::setupTick (Voice& v, Tick& tick) noexcept
{
    const int U = unisonCur, U2 = unison2Cur; const WavetableSet &wavetables = *pinned1, &tables2 = *pinned2, &tables3 = *pinned3; double slope = 1.0;
    const double pmRatioV = pmRatio(); const bool spcHere = pinnedA != nullptr || pinnedB != nullptr; spec::Voice& spcV = spcVoices[(size_t) indexOf (v)];
    auto imageAt = [&] (float w, float l, float kept, float rho) noexcept      // kept: share of the side that survives the bass-mono filter, rho: correlation of the all-pass with its input behind it
    {
        Image g; w = unitOf (w); if (w <= 0.0f) return g;
        const float q = l * l, tot = 1.0f + q, sw = std::sin (w * kWidthAngle), there = (side1 + q * side2) / tot, want = std::max (0.0f, sw * sw * std::min (kWidthMake, 1.0f / kept) - there);
        const float s = std::min (0.5f, want / std::max (0.3f, 1.0f - 2.0f * there)), d2 = std::asin (std::sqrt (s)), d1 = 0.5f * std::asin (q * std::sin (2.0f * d2));   // the louder oscillator moves less: the centre stays in the centre
        g.c1 = std::cos (d1); g.s1 = std::sin (d1); g.c2 = std::cos (d2); g.s2 = std::sin (d2);
        const float got = (g.s1 * g.s1 * (1.0f - 2.0f * side1) + q * s * (1.0f - 2.0f * side2)) / tot, x = std::min (0.5f, std::max (0.0f, want - got) * tot);
        g.k = -g.s1 * rho + std::sqrt (g.s1 * g.s1 * rho * rho + x); g.n = std::sqrt (1.0f - x); return g;                      // mid and side keep the power of the oscillator
    };
    auto timbreMotion = [&] (TimbreKept& kept, const WavetableSet& set, float base0, float base1, float wp0, float wp1, float wr0, float wr1, bool rippleOnly, float& p0, float& p1, Ripple& r) noexcept
    {
        auto turn = [] (float x) { constexpr double th = 6.283185307179586 * WavetableSet::kRippleShift; return std::atan2 ((double) x * std::sin (th), 1.0 + (double) x * std::cos (th)) / 6.283185307179586; };
        auto parts = [&] (float amt, float base, float wp, float wr, float& pos, float& rip, float& g, double& ph)
        {
            if (! kept.in.changed (amt, base, wp, wr, rippleOnly ? 1.0f : 0.0f) && kept.tables == tableSerial) { pos = kept.pos; rip = kept.rip; g = kept.g; ph = kept.ph; return; }
            const auto mo = set.motionAt (base);
            const float want = kTimbreDb * amt, dp = rippleOnly ? 0.0f : std::min (kTimbrePos, 0.6f * want / std::max (mo.perPos, 1.0f)), got = std::min (0.6f * want, 0.8f * dp * mo.typical);      // 0.8: folding at the ends and partials that do not take part
            float x = base + dp * wp; if (x < 0.0f) x = -x; if (x > 1.0f) x = 2.0f - x;                              // folded back at the ends, without a jump
            pos = x - base;
            rip = std::sqrt (std::max (0.0f, want * want - got * got)) / (8.686f * std::max (0.35f, mo.ripple)) * wr;
            g = std::sqrt ((rippleOnly ? 1.0f : set.powerAt (base) / set.powerAt (x)) / std::max (0.1f, 1.0f + rip * rip + 2.0f * rip * mo.corr));      // the level the partner and the other position add is taken out again
            ph = turn (rip); kept.tables = tableSerial; kept.pos = pos; kept.rip = rip; kept.g = g; kept.ph = ph;
        };
        float r0, r1, g0, g1; double ph0, ph1; parts (tick.tdA_, base0, wp0, wr0, p0, r0, g0, ph0); parts (tick.tdB_, base1, wp1, wr1, p1, r1, g1, ph1);              // start = end of the last tick: a pure function of the tick
        constexpr float k = 1.0f / (float) kControlPeriod;
        r.g = g0; r.gs = (g1 - g0) * k; r.a = r0 * g0; r.s = (r1 * g1 - r0 * g0) * k;
        r.ph = ph0; r.phS = (ph1 - ph0) * (double) k;                                                     // the partner turns the phase of partial 1: read that much earlier, so the note does not sway in pitch
    };
    tick.wdA = unitOf (widthPrev + v.modPrev.width); tick.wdB = unitOf (widthCur + v.mod.width); tick.tdA_ = driftWas (v); tick.tdB_ = driftNow (v);
    if (tick.stereo && ! v.stereoOn) { v.filterR = v.filter; v.f2R = v.f2; if (waysOn) { auto& w = wayStates[(size_t) indexOf (v)]; w.drv[1] = w.drv[0]; if (fmOn) { auto& f = fmVoices[(size_t) indexOf (v)]; f.side[1] = f.side[0]; } } v.stereoOn = true; }
    else if (! tick.stereo) v.stereoOn = false;
    // the start of this tick is the end of the last one
    tick.incA = (double) v.hzOf (v.pitchPrev + 2.0f * bendPrev, midiToHz) / sr; tick.incB = (double) v.hzOf (v.pitchCur + 2.0f * bendCur, midiToHz) / sr;
    tick.incStep = (tick.incB - tick.incA) / (double) kControlPeriod;
    // warp / PM / sync stretch the phase: the table must be band-limited for the steepest slope (no oversampling needed this way)
    tick.warpE = std::min (1.0f, std::max (0.0f, warpCur + v.mod.warp + v.mod.warpOnly)); tick.pmE = std::min (1.0f, std::max (0.0f, pmCur + v.mod.warp + v.mod.pmOnly)); tick.pmES = 0.0f;   // Paket 3: target "warp + PM", step 1b: separate targets
    tick.syncV = std::min (4.0f, std::max (1.0f, syncCur + v.mod.sync));
    // matrix targets "amp" and "pan": linear ramp over the tick (previous -> current value), so they do not step on the 16-sample grid
    tick.ampA = ampGainOf (v.modPrev.amp); tick.ampStep = (ampGainOf (v.mod.amp) - tick.ampA) / (float) kControlPeriod;
    const float place = kPanPlaces[v.panSlot], pan0 = v.modPrev.pan + v.varPan + place * vSprPrev, pan1 = v.mod.pan + v.varPan + place * vSprCur;
    tick.panOn = v.mod.pan != 0.0f || v.modPrev.pan != 0.0f || v.varPan != 0.0f || place * vSprPrev != 0.0f || place * vSprCur != 0.0f;
    if (tick.panOn) { float l1, r1; pans[indexOf (v)].at (pan0, tick.panLA, tick.panRA); pans[indexOf (v)].at (pan1, l1, r1); tick.panLStep = (l1 - tick.panLA) / (float) kControlPeriod; tick.panRStep = (r1 - tick.panRA) / (float) kControlPeriod; }
    tick.aCoef = isEcho (v) ? ampCoefEcho : ampCoef; tick.fCoef = fltCoef;
    if (v.effAmp != 1.0f || v.effFlt != 1.0f) { tick.aCoef.decay = v.ampDec; tick.fCoef.decay = v.fltDec; tick.aCoef.shapeR = v.ampShR; tick.fCoef.shapeR = v.fltShR; }
    tick.abA = tick.abS = 0.0f; if (pinnedPair != nullptr) { auto unit = [] (float x) { return std::min (1.0f, std::max (0.0f, x)); }; tick.abA = unit (hyPrev[hO1Morph] + v.modPrev.hy[hmMorph]); tick.abS = (unit (hyCur[hO1Morph] + v.mod.hy[hmMorph]) - tick.abA) / (float) kControlPeriod; }
    { const float n0 = std::min (1.0f, std::max (0.0f, noiseCur + v.modPrev.hy[hmNoise])), n1 = std::min (1.0f, std::max (0.0f, noiseCur + v.mod.hy[hmNoise])); tick.nzL = n0; tick.nzS = (n1 - n0) / (float) kControlPeriod; tick.nzOn = std::max (n0, n1) > 1.0e-5f; }
    tick.wtMA = v.modPrev.wt + v.varWt; tick.wtMStep = (v.mod.wt - v.modPrev.wt) / (float) kControlPeriod;
    tick.ripOn = tick.tdB_ > 0.0f || tick.tdA_ > 0.0f;
    if (tick.ripOn)
    {
        // The wanted movement is kTimbreDb * strength. The morph position gives up to 0.6 of it (depth scaled by what this table does at this position, at most kTimbrePos),
        // the ripple gives the rest: a second read shifted by kRippleShift raises some partials and lowers others, without a comb that moves.
        const int vi = indexOf (v); float p0 = 0.0f, p1 = 0.0f;
        timbreMotion (timbreKept[vi][0], wavetables, unitOf (wtBase + v.varWt + v.modPrev.wt), unitOf (wtEnd + v.varWt + v.mod.wt), tdPrev[vi][twPos], tdW[vi][twPos], tdPrev[vi][twRipple], tdW[vi][twRipple], false, p0, p1, tick.rip1);
        tick.wtMA += p0; tick.wtMStep += (p1 - p0) / (float) kControlPeriod;
        tick.satBias = 0.09 * (double) tick.tdB_ * (double) tdW[vi][twBias];
    }
    else tick.satBias = 0.0;
    v.f2.biasAdd = v.f2R.biasAdd = tick.satBias;
    tick.clickV = isEcho (v) ? 0.0f : std::min (1.0f, std::max (0.0f, clickCur + v.mod.click));      // an answer starts softly, without the note-on burst
    const float subL = std::min (1.0f, std::max (0.0f, subLevelCur + v.mod.sub)) * v.zone[zsSub];
    tick.subOn = subL > 1.0e-5f; tick.subLvl = subL * kVoiceGain * 0.9f;
    if (v.resGainIn.changed (v.resEff, resCompCur)) v.resGain = (float) std::pow ((v.resEff == v.dampFor ? v.damp : resonanceToDamping (v.resEff)) / 1.41421356, 0.5 * (double) resCompCur);
    tick.resGain = (resCompCur > 0.0f && target.filterMode != 2) ? v.resGain : 1.0f;   // constant within a tick
    tick.compOn = (compGatePrev > 0.0f || compGate > 0.0f) && tick.resGain != 1.0f;
    if (tick.compOn)      // on its way between the gain of the voice and the output of filter 1, without a corner
    {
        auto part = [whole = tick.resGain] (float g) { return g <= 0.0f ? 1.0f : (g >= 1.0f ? whole : std::pow (whole, g * g * (3.0f - 2.0f * g))); }; constexpr float k = 1.0f / (float) kControlPeriod;
        tick.compV = part (1.0f - compGatePrev); tick.compVS = (part (1.0f - compGate) - tick.compV) * k; tick.compF = part (compGatePrev); tick.compFS = (part (compGate) - tick.compF) * k; tick.resGain = 1.0f;
    }
    const bool pmEnvOn = pmAmtPrev > 0.0f || pmAmtCur > 0.0f || v.mod.pmAll != 0.0f || v.modPrev.pmAll != 0.0f;
    const float pmF0 = pmEnvOn ? (1.0f - pmAmtPrev * (1.0f - v.pmEnvPrev)) * depthOf (v.modPrev.pmAll) : 1.0f, pmF1 = pmEnvOn ? (1.0f - pmAmtCur * (1.0f - v.pmEnv)) * depthOf (v.mod.pmAll) : 1.0f;      // all PM depths follow their envelope
    const float pmB0 = std::min (1.0f, tick.pmE * pmF0), pmB1 = std::min (1.0f, tick.pmE * pmF1), pmTop = pmEnvOn ? std::max (pmB0, pmB1) : tick.pmE;
    if (pmEnvOn) { tick.pmES = (pmB1 - pmB0) / (float) kControlPeriod; tick.pmE = pmB0; }
    tick.warpOn = tick.warpE > 1.0e-4f; tick.pmOn = pmTop > 1.0e-4f; tick.syncOn = tick.syncV > 1.0001f;
    if (ofmOn && ofm_[0].on && tick.syncOn != v.syncWasOn && ! v.fresh)      // with sync the slaves carry what the modulation adds, without it the phase beside the note does
    { auto& dev = ofmVoices[(size_t) indexOf (v)].osc[0].dev; for (int u = 0; u < kMaxUnison; ++u) { const double p = u == 0 ? v.phase : v.uphase[u - 1]; if (tick.syncOn) { v.sph[u] = WavetableSet::wrapped (p + dev[u]); dev[u] = 0.0; } else dev[u] = WavetableSet::wrapped (v.sph[u] - p); } }
    else if (tick.syncOn && ! v.syncWasOn) { v.sph[0] = v.phase; for (int u = 1; u < kMaxUnison; ++u) v.sph[u] = v.uphase[u - 1]; }   // sync switched on (matrix): slaves start in phase with their masters
    v.syncWasOn = tick.syncOn; tick.ringOn = ringCur > 1.0e-4f;
    {
        auto unit = [] (float x) { return std::min (1.0f, std::max (0.0f, x)); };
        float la = unit (o2LvlPrev + v.modPrev.o2lvl), lb = unit (o2LvlCur + v.mod.o2lvl), o1A = unit (o1Prev + v.modPrev.o1lvl), o1B = unit (o1Cur + v.mod.o1lvl);
        tick.zoned = v.zoned; if (v.zoned) { for (int k = 0; k < kNumZones; ++k) { tick.zA[k] = v.zoneWas[k]; tick.zB[k] = v.zone[k]; } o1A *= tick.zA[zsOsc1]; o1B *= tick.zB[zsOsc1]; if (target.osc2Route == 0 || target.osc2Route == 3) { la *= tick.zA[zsOsc2]; lb *= tick.zB[zsOsc2]; } }      // as a modulator an oscillator goes on
        tick.o1Scaled = o1A != 1.0f || o1B != 1.0f; tick.o1Off = o1A == 0.0f && o1B == 0.0f && ! fmHears (fsOsc1); tick.o1L = o1A; tick.o1LS = (o1B - o1A) / (float) kControlPeriod;
        setBlend (v, tick.w1, 0, unisonCur, uW, 2.0f); { float norm[kMaxUnison2]; for (auto& x : norm) x = tick.norm2; setBlend (v, tick.w2, 1, unison2Cur, norm, target.osc2Route == 3 ? 1.25f : 2.0f); }      // synced copies add up more, see norm2
        if (stackOn) { const float g0 = o1A * stackLevel (tick.incA * sr, stackPrev, tick.w1), g1 = o1B * stackLevel (tick.incB * sr, stackNow, tick.w1); tick.o1Scaled = true; tick.o1L = g0; tick.o1LS = (g1 - g0) / (float) kControlPeriod; }
        if (tick.widthOn)
        {
            const bool mixed = target.osc2Route == 0 || target.osc2Route == 3; constexpr float k = 1.0f / (float) kControlPeriod;
            const double corner = std::max (1.0, (double) (xoverCur * sideAmt)); double apCorner[3] {};
            // All-pass corners (times the note): partial 1 a quarter turn off the middle, the others spread, so that neither side is louder for falling, hollow and bright spectra.
            // The first corner makes up for the phase the bass-mono filter behind the voices adds near its own corner.
            auto placeAt = [&] (double inc, float pos, float w, float l)
            {
                const double x = inc * sr / corner, x4 = x * x * x * x, h2 = x4 * x4 / ((1.0 + x4) * (1.0 + x4)); double f1 = pinnedPair == nullptr ? wavetables.fundamentalAt (pos) : wavetables.fundamentalAt (pos) * (1.0f - tick.abA) + pinnedPair->b.fundamentalAt (pos) * tick.abA; if (fundOn[0]) f1 *= 1.0 - (double) fundGate[0];
                apCorner[0] = std::max (0.05, 1.72 * std::pow (std::max (0.0, 1.0 - 1.45 / x), 1.25)); apCorner[1] = 5.6; apCorner[2] = 14.5;
                const double turn = 2.0 * (std::atan (1.0 / apCorner[0]) + std::atan (1.0 / apCorner[1]) + std::atan (1.0 / apCorner[2])), kept = std::max (0.05, f1 * h2 + 1.0 - f1);
                return imageAt (w, l, (float) kept, (float) (f1 * h2 * std::cos (turn) / kept));
            };
            // with oscillator 1 turned down the louder one of the two is the reference
            auto placeRel0 = [&] (double inc, float pos, float w, float l, float o1)
            {
                if (o1 >= 1.0f || l <= o1) return placeAt (inc, pos, w, o1 >= 1.0f ? l : (o1 > 0.0f ? l / o1 : 0.0f));
                Image g = placeAt (inc, pos, w, o1 / l); std::swap (g.c1, g.c2); std::swap (g.s1, g.s2); return g;
            };
            auto& kept = imageKept[indexOf (v)];
            auto placeRel = [&] (double inc, float pos, float w, float l, float o1)
            {
                if (kept.inc == inc && kept.corner == corner && ! kept.in.changed (pos, w, l, o1, side1, side2) && kept.tables == tableSerial) { for (int j = 0; j < 3; ++j) apCorner[j] = kept.ap[j]; return kept.g; }
                kept.in.changed (pos, w, l, o1, side1, side2); kept.inc = inc; kept.corner = corner; kept.tables = tableSerial; kept.g = placeRel0 (inc, pos, w, l, o1); for (int j = 0; j < 3; ++j) kept.ap[j] = apCorner[j]; return kept.g;
            };
            tick.img = placeRel (tick.incA, wtBase, tick.wdA, mixed ? la : 0.0f, o1A); const Image e = placeRel (tick.incB, wtEnd, tick.wdB, mixed ? lb : 0.0f, o1B);
            tick.imgS = { (e.c1 - tick.img.c1) * k, (e.s1 - tick.img.s1) * k, (e.c2 - tick.img.c2) * k, (e.s2 - tick.img.s2) * k, (e.k - tick.img.k) * k, (e.n - tick.img.n) * k };
            if (mixed) { tick.wtMA += kWidthPos * tick.wdA * la; tick.wtMStep += kWidthPos * (tick.wdB * lb - tick.wdA * la) * k; }
            for (int j = 0; j < 3; ++j) tick.apA[j] = kept.allPass[j] (std::min (0.45, apCorner[j] * tick.incB), [] (double x) { const double t = std::tan (3.141592653589793 * x); return (t - 1.0) / (t + 1.0); });
        }
        tick.o2On = la > 0.0f || lb > 0.0f || fmHears (fsOsc2) || ofmHears (osOsc2);
        tick.o2Pm = tick.o2On && target.osc2Route == 1; tick.o2Ring = tick.o2On && target.osc2Route == 2; tick.o2Sync = tick.o2On && target.osc2Route == 3;
        if (tick.o2On)
        {
            constexpr float k = 1.0f / (float) kControlPeriod;
            float l0 = la, l1 = lb, p0 = unit (o2PosPrev + v.modPrev.o2pos), p1 = unit (o2PosCur + v.mod.o2pos), w0 = 0.0f, w1 = 0.0f, f0 = 0.0f, f1 = 0.0f;
            if (tick.widthOn && ! tick.o2Pm && ! tick.o2Ring) { p0 = unit (p0 - kWidthPos * tick.wdA); p1 = unit (p1 - kWidthPos * tick.wdB); if (target.osc2Pulse) { w0 = -kWidthPos * tick.wdA; w1 = -kWidthPos * tick.wdB; } }
            tick.bal1 = 1.0f; tick.bal1S = 0.0f;
            if (tick.ripOn)                                              // timbre drift of oscillator 2: walks of its own
            {
                const float* a = tdPrev[indexOf (v)]; const float* b = tdW[indexOf (v)]; float d0, d1;
                timbreMotion (timbreKept[indexOf (v)][1], tables2, p0, p1, a[twPos2], b[twPos2], a[twRipple2], b[twRipple2], target.osc2Pulse, d0, d1, tick.rip2);
                if (target.osc2Pulse) { w0 += kTimbreWidth * tick.tdA_ * a[twPos2]; w1 += kTimbreWidth * tick.tdB_ * b[twPos2]; }                      // the pulse breathes in width instead of position
                else { p0 += d0; p1 += d1; }
                const float fine = tick.o2Pm || tick.o2Ring ? 0.5f * kTimbreFine2 : kTimbreFine2; f0 = fine * tick.tdA_ * a[twDetune2]; f1 = fine * tick.tdB_ * b[twDetune2];                                         // the beating no longer swings evenly
                if (tick.o2Pm || tick.o2Ring) { l0 *= 1.0f + kTimbreDepth * tick.tdA_ * a[twBalance]; l1 *= 1.0f + kTimbreDepth * tick.tdB_ * b[twBalance]; l0 = std::min (1.0f, l0); l1 = std::min (1.0f, l1); }
                else                                                                                                                            // balance: a rotation, the power of both together stays
                {
                    auto turn = [] (float l, float x, float& g1, float& g2) { const float R = std::sqrt (1.0f + l * l), t = std::max (0.0f, std::atan (l) + x * std::min (1.0f, 4.0f * l)); g1 = R * std::cos (t); g2 = R * std::sin (t); };
                    float g0, g1; turn (la, kTimbreBalance * tick.tdA_ * a[twBalance], g0, l0); turn (lb, kTimbreBalance * tick.tdB_ * b[twBalance], g1, l1);
                    tick.bal1 = g0; tick.bal1S = (g1 - g0) * k;
                }
            }
            if (tick.o2Pm && pmEnvOn) { l0 = std::min (1.0f, l0 * pmF0); l1 = std::min (1.0f, l1 * pmF1); }
            tick.o2L = l0; tick.o2LS = (l1 - l0) * k; tick.o2P = p0; tick.o2PS = (p1 - p0) * k;
            auto width = [] (float x) { return std::min (0.95f, std::max (0.05f, x)); };
            tick.o2W = width (o2PwPrev + v.modPrev.o2pw + w0); tick.o2WS = (width (o2PwCur + v.mod.o2pw + w1) - tick.o2W) * k;
            const float st = std::min (48.0f, std::max (-48.0f, o2PitCur + v.mod.o2pit + f1)), st0 = std::min (48.0f, std::max (-48.0f, o2PitPrev + v.modPrev.o2pit + f0));
            auto octaves = [] (double x) { return std::exp2 (x); }; tick.o2R = v.o2RatioOf ((double) st0 / 12.0, octaves); const double rb = v.o2RatioOf ((double) st / 12.0, octaves); tick.o2RS = (rb - tick.o2R) * (double) k;
            tick.o2Drift = driftFactor (v, kMaxUnison - 1, 7u);          // its own slow drift, so the two oscillators never lock
            // as a modulator it is read two octaves darker: a bright phase modulator would only add aliasing
            const double narrow = narrowAt (v);
            double top = 1.0; const bool thrown = curveNow[1] == ucRandom && U2 > 1; for (int u = 0; u < U2; ++u) { tick.o2U[u] = (thrown ? std::exp2 (narrow * thrownOct (v, 1, u, (double) o2DetCur)) : narrow == 1.0 ? u2Ratio[u] : std::exp2 (narrow * std::log2 (u2Ratio[u]))) * (u > 0 ? driftFactor (v, kMaxUnison - 1 - u, 7u + (uint32_t) u) / tick.o2Drift : 1.0); top = std::max (top, tick.o2U[u]); }
            tick.mip2 = softMip (tables2, std::max (tick.incA * tick.o2R, tick.incB * rb) * tick.o2Drift * top * (tick.o2Pm ? 4.0 : 1.0));
            if (tick.o2Sync && ! v.sync2Was) for (auto& x : v.ph2) x = v.phase;
        }
        v.sync2Was = tick.o2Sync;
        {
            float l0 = unit (o3LvlPrev + v.modPrev.o3lvl), l1 = unit (o3LvlCur + v.mod.o3lvl); constexpr float k = 1.0f / (float) kControlPeriod; if (tick.zoned && target.osc3Route == 0) { l0 *= tick.zA[zsOsc3]; l1 *= tick.zB[zsOsc3]; }
            tick.o3On = l0 > 0.0f || l1 > 0.0f || fmHears (fsOsc3) || ofmHears (osOsc3); tick.o3Pm1 = tick.o3On && target.osc3Route == 1; tick.o3Pm2 = tick.o3On && target.osc3Route == 2;
            if (tick.o3On)
            {
                if ((tick.o3Pm1 || tick.o3Pm2) && pmEnvOn) { l0 = std::min (1.0f, l0 * pmF0); l1 = std::min (1.0f, l1 * pmF1); }
                const float p0 = unit (o3PosPrev + v.modPrev.o3pos), p1 = unit (o3PosCur + v.mod.o3pos);
                tick.o3L = l0; tick.o3LS = (l1 - l0) * k; tick.o3P = p0; tick.o3PS = (p1 - p0) * k;
                const double dr = driftFactor (v, 1, 12u); auto octaves = [] (double x) { return std::exp2 (x); }; tick.o3R = v.o3RatioOf ((double) std::min (60.0f, std::max (-60.0f, o3PitPrev + v.modPrev.o3pit)) / 12.0, octaves) * dr; const double rb = v.o3RatioOf ((double) std::min (60.0f, std::max (-60.0f, o3PitCur + v.mod.o3pit)) / 12.0, octaves) * dr; tick.o3RS = (rb - tick.o3R) * (double) k;
                if (target.osc3Noise)                               // white noise behind a two-pole low-pass that follows the note: one octave above it (dark) up to open; same level everywhere
                {
                    auto coef = [] (double inc3, float pos) { return (float) (1.0 - std::exp (-6.283185307179586 * std::min (4.0, inc3 * std::exp2 (1.0 + 8.0 * (double) pos)))); };
                    auto gain = [] (double a) { const double b2 = (1.0 - a) * (1.0 - a), d = 1.0 - b2; return (float) (0.8660254 * std::sqrt (d * d * d / (1.0 + b2)) / (a * a)); };      // rms 0.5 behind two equal one-pole low-passes
                    const float a0 = coef (tick.incA * tick.o3R, p0), a1 = coef (tick.incB * rb, p1), g0 = gain (a0), g1 = gain (a1);
                    tick.o3A = a0; tick.o3AS = (a1 - a0) * k; tick.o3G = g0; tick.o3GS = (g1 - g0) * k;
                }
                else tick.mip3 = softMip (tables3, std::max (tick.incA * tick.o3R, tick.incB * rb) * (tick.o3Pm1 || tick.o3Pm2 ? 4.0 : 1.0));      // as a modulator two octaves darker, like oscillator 2
            }
            if (tick.o3Pm2 && tick.o2On) tick.mip2 = softMip (tables2, std::max (tick.incA * tick.o2R, tick.incB * (tick.o2R + 16.0 * tick.o2RS)) * tick.o2Drift * (tick.o2Pm ? 4.0 : 1.0) * (1.0 + 3.14159265 * (double) std::max (tick.o3L, tick.o3L + 16.0f * tick.o3LS) * tick.o3R / std::max (0.01, tick.o2R)));
        }
    }
    tick.loopOn = loopOn;
    if (loopOn)
    {
        auto depth = [] (float x, float g) { return std::min (1.0f, std::max (-1.0f, x)) * g * g * (3.0f - 2.0f * g); }; tick.loopA = depth (loopPrev + v.modPrev.c5[cmO1Fb], loopGatePrev); tick.loopS = (depth (loopCur + v.mod.c5[cmO1Fb], loopGate) - tick.loopA) / (float) kControlPeriod;
    }
    if (ofmOn)
    {
        setupOscFm (v, tick, 1); setupOscFm (v, tick, 0);
        if (tick.fm[1].on) { double top = 1.0; for (int u = 0; u < U2; ++u) top = std::max (top, tick.o2U[u]); tick.mip2 = softMip (tables2, std::max (tick.incA * tick.o2R, tick.incB * (tick.o2R + (double) kControlPeriod * tick.o2RS)) * tick.o2Drift * top * o2Slope (tick)); }
    }
    else tick.fm[0].on = tick.fm[1].on = false;
    const double warpW = 0.5 - 0.45 * (double) tick.warpE;
    slope = (tick.warpOn ? 0.5 / warpW : 1.0) * (tick.syncOn ? (double) tick.syncV : 1.0) * (tick.pmOn ? 1.0 + 3.14159265 * (double) pmTop * pmRatioV : 1.0)
          * (1.0 + (tick.o2Pm ? 3.14159265 * (double) std::max (tick.o2L, tick.o2L + 16.0f * tick.o2LS) * tick.o2R : 0.0) + (tick.o3Pm1 ? 3.14159265 * (double) std::max (tick.o3L, tick.o3L + 16.0f * tick.o3LS) * tick.o3R : 0.0));
    if (tick.fm[0].on) slope *= tick.fm[0].top;      // the highest momentary frequency
    if (loopOn) slope *= 1.0 + 3.14159265 * (double) std::max (std::abs (tick.loopA), std::abs (tick.loopA + (float) kControlPeriod * tick.loopS));
    // the mip level is chosen exactly as without oversampling (measured: 0.5x -> brighter but 20-40 dB more residue; 1x -> same table content, aliasing of the stretched kinks gone)
    setupShapers (v, tick); const bool sh2On = tick.sh2.on || tick.fm[1].on, sh1On = tick.sh1.on || tick.fm[0].on || loopOn, sh2In1 = sh2On && (tick.o2Pm || tick.o2Ring), lateWas1 = v.shLate1, lateWas2 = v.shLate2, live1 = v.osLive, live2 = v.os2Live;
    tick.osOn = sh1On || sh2In1 || (target.oscOs && (tick.warpOn || tick.pmOn || tick.syncOn || tick.ringOn || tick.o2Pm || tick.o2Ring || tick.o3Pm1));
    tick.o2Os = (sh2On && ! sh2In1) || (target.oscOs && (tick.o2Sync || (tick.o3Pm2 && tick.o2On && ! tick.o2Pm && ! tick.o2Ring)));                                // the synced oscillator 2 alone runs at 2x: oscillator 1 has no edge of its own there
    if (tick.osOn && ! v.osLive) { for (auto& hh : v.osH) for (auto& x : hh) x = 0.0f; v.osLive = true; }
    else if (! tick.osOn) v.osLive = false;
    if (tick.o2Os && ! v.os2Live) for (auto& h : v.os2H) for (auto& x : h) x = 0.0f;
    v.os2Live = tick.o2Os;
    // A shaper brings the doubled rate and its decimator with it, which answers 7 samples late: the phases go ahead by as much and the history is filled, so that switching one on
    // or off under a sounding note is not heard. (The older effects do without, their sound stays as it was.)
    v.shLate1 = tick.osOn && (sh1On || sh2In1); v.shLate2 = tick.o2Os && sh2On;
    if (tick.osOn && ! live1 && v.shLate1 && ! v.fresh) v.osFill = true;
    if (tick.o2Os && ! live2 && v.shLate2 && ! v.fresh) v.os2Fill = true;
    const bool back1 = live1 && ! tick.osOn && lateWas1, back2 = live2 && ! tick.o2Os && lateWas2 && tick.o2On; v.fresh = false;
    if (back2) for (int u = 0; u < U2; ++u) v.ph2[u] = WavetableSet::wrapped (v.ph2[u] - (double) kOsLate * std::min (0.49, tick.incA * tick.o2R * tick.o2Drift * tick.o2U[u]));
    if (fmOn)
    {
        auto unit = [] (float x) { return (double) std::min (1.0f, std::max (0.0f, x)); }; constexpr double k = 1.0 / (double) kControlPeriod; const double d0 = unit (fmPrev + v.modPrev.fm), r0 = std::exp2 ((double) fmOctPrev) * driftFactor (v, 0, 0u), r1 = std::exp2 ((double) fmOctCur) * driftFactor (v, 0, 0u);
        tick.fmD = d0; tick.fmDS = (unit (fmCur + v.mod.fm) - d0) * k; tick.fmR = r0; tick.fmRS = (r1 - r0) * k;
    }
    const double narrow1 = U > 1 ? narrowAt (v) : 1.0;
    for (int u = 0; u < U; ++u)
    {
        const double dm = driftFactor (v, u, (uint32_t) u);
        tick.driftMul[u] = dm;
        tick.uRat[u] = U > 1 ? (v.mod.detune != 0.0f ? unisonRatio (u, std::min (100.0f, std::max (0.0f, detuneCur + v.mod.detune))) : uRatio[u]) : 1.0;
        if (curveNow[0] == ucRandom && U > 1) tick.uRat[u] = std::exp2 (narrow1 * thrownOct (v, 0, u, (double) std::min (100.0f, std::max (0.0f, detuneCur + v.mod.detune)))) * (stackOn ? stackNow[u] : 1.0);
        else if (narrow1 != 1.0) { const double cents = (double) std::min (100.0f, std::max (0.0f, detuneCur + v.mod.detune)); tick.uRat[u] = std::exp2 (narrow1 * std::log2 (spreadRatio (u, (float) cents))) * (stackOn ? stackNow[u] : 1.0); }
        tick.wtOff[u] = target.uniWtSpread > 1.0e-4f ? 0.15f * target.uniWtSpread * uPos[u] : 0.0f;
        const double ib = tick.incB * tick.uRat[u] * dm; tick.mip[u] = softMip (wavetables, ib * slope); tick.mute[u] = ib >= 0.5 || tick.o1Off;
        if (back1) { double& p = u == 0 ? v.phase : v.uphase[u - 1]; p = WavetableSet::wrapped (p - (double) kOsLate * tick.incA * tick.uRat[u] * dm); }
    }
    if (tick.sh1.on) { double steep[shaper::kMaxTracks]; shaperSlopes (tick.sh1, steep, tick.fm[0].on ? tick.fm[0].top : 1.0); for (int u = 0; u < U; ++u) for (int t = 0; t < shaper::tracksOf (tick.sh1.k); ++t) tick.shMip1[u][t] = softMip (wavetables, tick.incB * tick.uRat[u] * tick.driftMul[u] * slope * steep[t]); }
    {
        auto val = [&] (int k) { return std::min (SpectralParams::kHigh[k], std::max (SpectralParams::kLow[k], spcCur[k] + v.mod.spc[k])); };
        float l0 = std::min (1.0f, std::max (0.0f, spcPrevLevel + v.modPrev.spc[0])), l1 = val (0); if (tick.zoned) { l0 *= tick.zA[zsSpc]; l1 *= tick.zB[zsSpc]; }
        tick.spcOn = spcHere && (l0 > 0.0f || l1 > 0.0f);
        if (tick.spcOn)
        {
            if (! v.spcLive) { spcV.start (v.seed); v.spcLive = true; }
            tick.sL0 = l0 * kSpectralGain; tick.sLS = (l1 - l0) * kSpectralGain / (float) kControlPeriod;
            using S = SpectralParams;
            tick.spcRatio = v.spcRatioOf ((double) val (S::semi) / 12.0, [] (double x) { return std::exp2 (x); }) * driftFactor (v, 2, 17u) * sr;
            tick.spcSet.pos = val (S::pos); tick.spcSet.tempo = val (S::tempo); tick.spcSet.balance = val (S::tone); tick.spcSet.formant = val (S::formant); tick.spcSet.track = val (S::track); tick.spcSet.nature = val (S::nature);
            tick.spcSet.width = tick.spcWide ? val (S::width) : 0.0f; tick.spcSet.stretch = val (S::stretch); tick.spcSet.evenOdd = val (S::evenOdd); tick.spcSet.tilt = val (S::tilt); tick.spcSet.morph = val (S::morph);
            tick.spcSet.partials = target.spc.saving ? 64 : spec::kMaxPartials; tick.spcSet.mode = target.spc.mode;
        }
    }
    tick.kornOn = kornHeard;
    if (kornHeard)
    {
        if (! v.kornReady) kornTick (v, true); auto level = [] (float x) { return std::min (1.0f, std::max (0.0f, x)) * kKornGain; };
        float l0 = level (kornPrev + v.modPrev.ko[kmoLevel]), l1 = level (kornCur + v.mod.ko[kmoLevel]); if (tick.zoned) { l0 *= tick.zA[zsKorn]; l1 *= tick.zB[zsKorn]; } tick.kL0 = l0; tick.kLS = (l1 - l0) / (float) kControlPeriod;
    }
    if (waysOn && vsKind != 0) setupDrive (v, tick);
}

void SynthEngine::stepKorn () noexcept
{
    const auto& ko = target.ko; kornPrev = kornCur; kornCur += (ko[koLevel] - kornCur) * smoothCoef; if (std::abs (ko[koLevel] - kornCur) < 1.0e-5f) kornCur = ko[koLevel];
    kornAny = kornCur > 0.0f || kornPrev > 0.0f || kornRouted; auto each = [this] (auto&& f) { for (int i = 0; i < kAllVoices; ++i) { Voice& v = i < kNumVoices ? voices[i] : echoVoices[i - kNumVoices]; if (v.active && v.kornLive) f (v, kornVoices[(size_t) i]); } };
    if (! kornAny) each ([] (Voice& v, korn::Voice& k) { k.clear(); v.kornLive = v.kornReady = false; });
    for (int s = 0; s < 2; ++s)
    {
        const auto* next = rawNext[s].load(); const auto* old = rawNow[s].load(); kornNow.leaving[s] = false;
        if (next != old)
        {
            const korn::RawSound* const a = kornNow.sound[s]; bool busy = false; if (a != nullptr) each ([&] (Voice&, korn::Voice& k) { busy = busy || k.reads (s); });
            do { next = rawNext[s].load(); rawWait[s].store (next); } while (next != rawNext[s].load());      // from here on nobody gives it back
            if (busy && (next == nullptr || next->sound.get() != a)) kornNow.leaving[s] = true;
            else { rawNow[s].store (next); kornNow.sound[s] = next != nullptr ? next->sound.get() : nullptr; kornNow.cuts[s] = next != nullptr ? next->cuts.data() : nullptr; kornNow.numCuts[s] = next != nullptr ? (int) next->cuts.size() : 0; }
            rawWait[s].store (nullptr);
        }
    }
    korn::Shared& k = kornNow; k.mode = ko.pick (koMode, kNumKornModes); k.src = ko.pick (koSrc, kNumKornSources); k.loop = ko.pick (koBandLoop, kNumTapeLoops); k.slices = kSlicesOf[ko.pick (koSlices, (int) std::size (kSlicesOf))];
    k.pos = ko[koPos]; k.scan = ko[koScan]; k.sizeMs = ko[koSize]; k.dens = ko[koDens]; k.spray = ko[koSpray]; k.ptch = ko[koPtch]; k.oct = ko[koOct]; k.rev = ko[koRev]; k.width = ko[koWidth]; k.shape = ko[koShape]; k.a = ko[koBandA]; k.b = ko[koBandB]; k.xfMs = ko[koBandXf];
    k.sr = sr; kornShift = ko[koSemi] + 0.01f * ko[koFine]; kornHeard = kornAny && (k.src == ksBoth ? k.sound[0] != nullptr || k.sound[1] != nullptr : k.sound[k.src] != nullptr);
    if (kornAny && ! kornHeard) each ([this] (Voice&, korn::Voice& x) { kornHeard = kornHeard || x.grains() > 0; });      // the place is empty now: what still sounds from the other one comes to its end first
    static constexpr double beats[kNumGrainSyncs] { 0.0, 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 1.0 }; const double q = beats[ko.pick (koSync, kNumGrainSyncs)]; k.syncSec = q * samplesPerBeat / sr; k.gridAt = -1;
    if (q > 0.0) { const double line = std::floor (beatPos / q); for (int j = 0; j < 2; ++j) { const double at = std::floor (((line + j) * q - beatPos) * samplesPerBeat + 0.5); if (at >= 0.0 && at < (double) kControlPeriod) { k.gridAt = (int) at; break; } } }
    if (! kornHeard) return;
    int all = kAllVoices; each ([&] (Voice&, korn::Voice& x) { all += std::max (0, x.grains() - 1); });      // every voice keeps one place for itself; a second one may begin inside a tick
    each ([&] (Voice& v, korn::Voice& x) { const bool own = x.grains() == 0, room = all < korn::kGrainsAll - kAllVoices; if (! own && room) ++all; kornTick (v, own || room); });
}

void SynthEngine::seedFund (Voice& v, const Tick& tick, int o) noexcept
{
    if (tick.fm[o].on || (o == 0 && tick.loopOn) || (o == 0 ? tick.pmOn || tick.o2Pm || tick.o3Pm1 : tick.o3Pm2)) return;      // a moving phase has no one wave: found after the first turn
    const double inc = o == 0 ? tick.incA : tick.incA * tick.o2R * tick.o2Drift; const int M = inc < 1.0 / 128.0 ? 256 : inc < 1.0 / 64.0 ? 128 : 64; const shaper::Set& set = o == 0 ? tick.sh1 : tick.sh2; const WavetableSet& table = o == 0 ? *pinned1 : *pinned2; const bool pulse = o == 1 && target.osc2Pulse, nf = o == 0 && target.fundRemove;
    const double speed = o == 0 ? (tick.syncOn ? (double) tick.syncV : 1.0) : (tick.o2Sync ? tick.o2R * tick.o2Drift : 1.0), warpW = 0.5 - 0.45 * (double) tick.warpE;
    shaper::Run one; one.k = set.k; one.n = 1; one.drawn[0] = set.drawn[0]; one.drawn[1] = set.drawn[1]; double steep[shaper::kMaxTracks]; for (int s = 0; s < 2; ++s) { const shaper::Line& l = set.line[s]; one.c[s][0] = shaper::coefsOf (set.k.kind[s], l.a, 1.0 / (double) M, l.gain, l.mean); }
    shaperSlopes (set, steep); double top = 1.0; for (int t = 0; t < shaper::tracksOf (set.k); ++t) top = std::max (top, steep[t]); const auto mip = softMip (table, std::min (0.49, speed * top * std::max (tick.incA, 1.0 / (double) M)));
    const float pos = o == 0 ? wtBase + tick.wtMA : tick.o2P; shaper::Memory m; double c = 0.0, s = 0.0;
    for (int j = -8; j < M; ++j)
    {
        const double p = (double) ((j + M) % M) / (double) M; double q = p * speed; q -= std::floor (q); float x;
        if (o == 0 && tick.warpOn) q = q < warpW ? 0.5 * q / warpW : 0.5 + 0.5 * (q - warpW) / (1.0 - warpW);
        if (pulse) { double z = q + (double) tick.o2W; if (z >= 1.0) z -= 1.0; x = kPulseGain * (table.readMorphMip (q, pos, mip) - table.readMorphMip (z, pos, mip)); }
        else x = shaper::bendOne (one, 0, q, [&] (double z, int) noexcept { return o == 0 ? readBoth (z, pos, mip, tick.abA) : table.readMorphMip (z, pos, mip, nf); });
        x = shaper::formOne (one, 0, m, x); if (j >= 0) { c += (double) x * curve::cosTurn (p); s += (double) x * curve::sinTurn (p); }
    }
    for (int u = 0; u < (o == 0 ? kMaxUnison : kMaxUnison2); ++u) (o == 0 ? v.shMem1[u] : v.shMem2[u]).fund.seed (2.0 * c / M, 2.0 * s / M);
}

void SynthEngine::makeShapers (Voice& v, Tick& tick) noexcept
{
    v.shUsed = true;
    for (int o = 0; o < 2; ++o)
    {
        shaper::Set& set = o == 0 ? tick.sh1 : tick.sh2; const bool pulse = o == 1 && target.osc2Pulse; const WavetableSet& table = o == 0 ? *pinned1 : *pinned2;
        const double inc0 = o == 0 ? tick.incA : tick.incA * tick.o2R * tick.o2Drift, inc1 = o == 0 ? tick.incB : tick.incB * (tick.o2R + (double) kControlPeriod * tick.o2RS) * tick.o2Drift;
        const float pos0 = o == 0 ? wtBase + tick.wtMA : tick.o2P, pos1 = o == 0 ? wtEnd + tick.wtMA + (float) kControlPeriod * tick.wtMStep : tick.o2P + (float) kControlPeriod * tick.o2PS;
        for (int s = 0; s < 2; ++s)
        {
            const int at = 2 * o + s; int kind = warpKind[at]; if (kind != v.shKind[at]) { v.shKind[at] = kind; if (o == 0) for (auto& m : v.shMem1) m.u[s] = m.lp[s] = 0.0; else for (auto& m : v.shMem2) m.u[s] = m.lp[s] = 0.0; }
            if ((pulse && shaper::isPhase (kind)) || (o == 1 && ! tick.o2On)) kind = 0;
            set.k.kind[s] = kind; shaper::Line& l = set.line[s]; l = {}; if (kind == 0) continue;
            auto amount = [&] (const float* knob, const Voice::VMod& mod, const float* gate, double inc, int end) { const double got = shaper::amountWithin (kind, (double) (gate[at] * std::min (1.0f, std::max (0.0f, knob[kWarpSlot[at] + 1] + mod.hy[hmO1W1 + at]))), inc, tick.fm[o].on ? tick.fm[o].ends[end] : 1.0); const ofm::Set& f = tick.fm[o]; return f.on ? shaper::underFm (kind, got, inc, f.ends[end], f.kind == okThrough, f.d + (double) (end * kControlPeriod) * f.dS) : got; };
            const double a0 = amount (hyPrev, v.modPrev, warpGatePrev, inc0, 0), a1 = amount (hyCur, v.mod, warpGate, inc1, 1); constexpr double k = 1.0 / (double) kControlPeriod;
            l.a = a0; l.aS = (a1 - a0) * k;
            set.drawn[s] = nullptr;
            if (shaper::isLive (kind))
            {
                const bool curved = shaper::isDrawn (kind); const DrawnMove& d = drawnCur[curved ? kind - wkCurve1 : 0]; if (curved) set.drawn[s] = &d; Voice::DrawnKept& kept = v.drawnKept[at]; const float share0 = o == 0 ? tick.abA : 0.0f, share1 = o == 0 ? tick.abA + tick.abS * (float) kControlPeriod : 0.0f;
                auto trim = [&] (const DrawnCurve& one, double a, float pos, double inc, float w, float share)
                {
                    const DrawnCurve* c = curved ? &one : nullptr; const double hz = inc * sr; if (pulse) return shaper::liveTrim (kind, c, a, hz, [w] (int i) { return kPulseHeight * ((double) i < (double) shaper::kTrimPoints * (1.0 - (double) w) ? (double) w : (double) w - 1.0); });
                    auto t = shaper::liveTrim (kind, c, table, a, pos, hz); if (o == 0 && pinnedPair != nullptr) { const auto b = shaper::liveTrim (kind, c, pinnedPair->b, a, pos, hz); t.gain += (b.gain - t.gain) * share; t.mean += (b.mean - t.mean) * share; } return t;
                };
                const float w0 = tick.o2W, w1 = tick.o2W + (float) kControlPeriod * tick.o2WS; const int serial0 = ! curved ? -kind : d.moves ? d.serial - 1 : d.serial, serial1 = curved ? d.serial : -kind;      // the end of the last tick is the beginning of this one: worked out once
                const shaper::Trim t0 = kept.of (a0, inc0, pos0, w0, share0, serial0, tableSerial) ? kept.trim : trim (d.moves ? d.was : d.now, a0, pos0, inc0, w0, share0);
                if (! kept.of (a1, inc1, pos1, w1, share1, serial1, tableSerial)) kept.keep (a1, inc1, pos1, w1, share1, serial1, tableSerial, trim (d.now, a1, pos1, inc1, w1, share1)); const shaper::Trim t1 = kept.trim;
                l.gain = t0.gain; l.gainS = (t1.gain - t0.gain) * k; l.mean = t0.mean; l.meanS = (t1.mean - t0.mean) * k; continue;
            }
            if (! shaper::isMatched (kind)) continue;
            const auto t0 = pulse ? shaper::pulseTrim (kind, a0, (double) tick.o2W, kPulseHeight) : trimBetween (o, table, kind, a0, pos0, inc0 * sr, tick.abA);
            const auto t1 = pulse ? shaper::pulseTrim (kind, a1, (double) (tick.o2W + (float) kControlPeriod * tick.o2WS), kPulseHeight) : trimBetween (o, table, kind, a1, pos1, inc1 * sr, tick.abA + tick.abS * (float) kControlPeriod);
            l.gain = t0.gain; l.gainS = (t1.gain - t0.gain) * k; l.mean = t0.mean; l.meanS = (t1.mean - t0.mean) * k;
        }
        set.fund = fundOn[o] && (o == 0 || (tick.o2On && ! tick.o2Pm && ! tick.o2Ring));      // an oscillator that only shapes the other one keeps its fundamental
        set.on = set.k.any() || set.fund; set.fundG = (double) fundGatePrev[o]; set.fundGS = (double) (fundGate[o] - fundGatePrev[o]) / (double) kControlPeriod;
        if (set.fund && ! v.fundWas[o]) { for (int u = 0; u < (o == 0 ? kMaxUnison : kMaxUnison2); ++u) (o == 0 ? v.shMem1[u] : v.shMem2[u]).fund = {}; if (v.fresh) seedFund (v, tick, o); }
        v.fundWas[o] = set.fund;
    }
    if (tick.sh2.on && ! target.osc2Pulse) { double steep[shaper::kMaxTracks]; shaperSlopes (tick.sh2, steep, tick.fm[1].on ? tick.fm[1].top : 1.0); const double inc = std::max (tick.incA * tick.o2R, tick.incB * (tick.o2R + (double) kControlPeriod * tick.o2RS)) * tick.o2Drift; double top = 1.0; for (int u = 0; u < unison2Cur; ++u) top = std::max (top, tick.o2U[u]);
        for (int t = 0; t < shaper::tracksOf (tick.sh2.k); ++t) tick.shMip2[t] = softMip (*pinned2, inc * top * o2Slope (tick) * steep[t]); }
}

bool SynthEngine::stepBuses (bool now, float step) noexcept
{
    const Buses plain = busesFor (false), want = busesFor (true); const bool other = ! (want == plain) || sendOn, was = busOn, had2 = only2On;
    if (now || (! was && ! other)) { busT = 1.0f; busFrom = busTo = busPrev = busNow = now ? want : plain; busOn = other; only2On = busOn && busNow.second(); return ! (want == plain); }
    busPrev = busNow; if (busT >= 1.0f && ! (want == busTo)) { busFrom = busTo; busTo = want; busT = 0.0f; }
    else busT = std::min (1.0f, busT + step);
    busNow = Buses::between (busFrom, busTo, busT); busOn = other || busT < 1.0f || ! (busPrev == busNow); only2On = busOn && (busPrev.second() || busNow.second());
    if (only2On && ! had2) for (auto& w : wayStates) w.resetOnly2();
    if (busOn != was)      // the width of oscillator 3 splits off and comes back: the all-passes are linear, so the sum goes on without a step
    {
        auto back = [this] (Voice& v) { WayState& w = wayStates[(size_t) indexOf (v)]; for (int k = 0; k < 3; ++k) { if (! busOn) { v.apX[k] += w.apX[k]; v.apY[k] += w.apY[k]; } w.apX[k] = w.apY[k] = 0.0; } }; for (auto& v : voices) back (v); for (auto& v : echoVoices) back (v);
    }
    return ! (want == plain);
}

void SynthEngine::stepHybrid () noexcept
{
    auto snap = [this] (float& x, float to) { x += (to - x) * smoothCoef; if (std::abs (to - x) < 1.0e-5f) x = to; }; bool still = true;
    for (int k = 0; k < kNumHyParams; ++k) { hyPrev[k] = hyCur[k]; snap (hyCur[k], target.hy[(size_t) k]); still = still && hyPrev[k] == hyCur[k] && hyCur[k] == target.hy[(size_t) k]; }
    const float gateStep = (float) ((double) kControlPeriod / (0.012 * sr));
    for (int k = 0; k < 4; ++k)
    {
        const int want = target.hy.pick (kWarpSlot[k], kNumWarpKinds); if (warpGate[k] <= 0.0f && warpGatePrev[k] <= 0.0f) warpKind[k] = want;      // one tick at rest first: the doubled rate runs 7 samples late
        warpGatePrev[k] = warpGate[k]; warpGate[k] = want == warpKind[k] && want != 0 ? std::min (1.0f, warpGate[k] + gateStep) : std::max (0.0f, warpGate[k] - gateStep);
    }
    for (int c = 0; c < 2; ++c)
    {
        bool used = false; for (int k = 0; k < 4; ++k) used = used || warpKind[k] == wkCurve1 + c;
        if (! used) { drawnCur[c].forget(); continue; }
        const float dx = pointsRouted ? pointShared[2 * c] : 0.0f, dy = pointsRouted ? pointShared[2 * c + 1] : 0.0f;
        if (pointMods.n > 0 && (curveBound >> c & 1u) != 0) drawnCur[c].step (boundCurve (c, pointSharedPm, pointShared + 2 * c), (double) smoothCoef);
        else if (dx != 0.0f || dy != 0.0f) drawnCur[c].step (moves::moved (target.curve[c], target.pl.pick (c == 0 ? plPoint1 : plPoint2, kCurvePoints + 1), moves::kPointX * dx, moves::kPointY * dy), (double) smoothCoef);
        else drawnCur[c].step (target.curve[c], (double) smoothCoef);
    }
    for (int o = 0; o < 2; ++o)      // the fundamental goes and comes the same way
    {
        const bool want = (target.hy.pick (hOFund, kNumFundOff) & (1 << o)) != 0; if (fundGate[o] <= 0.0f && fundGatePrev[o] <= 0.0f) fundOn[o] = want;
        fundGatePrev[o] = fundGate[o]; fundGate[o] = want && fundOn[o] ? std::min (1.0f, fundGate[o] + gateStep) : std::max (0.0f, fundGate[o] - gateStep);
    }
    stepWays (false);
    for (int k = 0; k < 4; ++k) still = still && warpKind[k] == 0 && warpGate[k] <= 0.0f && warpGatePrev[k] <= 0.0f;
    for (int o = 0; o < 2; ++o) still = still && ! fundOn[o] && fundGate[o] <= 0.0f && fundGatePrev[o] <= 0.0f && extSlots[o].kind[extSlots[o].side] == 0 && ! extSlots[o].fading();
    rests = still && ! waysHy && vsKind == 0 && vsFill == 0 && vsGate <= 0.0f && vsGatePrev <= 0.0f && hpOct == hpTo && subSlot.kind[subSlot.side] == 0 && ! subSlot.fading()
            && target.hy.pick (hVsType, kNumVoiceDrives) == 0 && target.hy.pick (hOFund, kNumFundOff) == 0 && target.hy.pick (hF1Ext, kNumFilterKinds) == 0 && target.hy.pick (hF2Ext, kNumFilterKinds) == 0 && target.hy.pick (hSubExt, kNumSubKinds) == 0;
    for (const HyP w : kWarpSlot) rests = rests && target.hy.pick (w, kNumWarpKinds) == 0;
    restFor = target.hy; restKornWay = target.ko[koWay]; restPost = target.spc.post; restNoisePost = target.noisePost;
}

void SynthEngine::stepWays (bool now) noexcept
{
    const int kind = target.hy.pick (hVsType, kNumVoiceDrives), wanted1 = target.hy.pick (hVsPos, kNumVoiceDrivePlaces); const float step = (float) ((double) kControlPeriod / (0.012 * sr));
    const int place = wanted1 == vpBetween && target.hy.pick (hFltRoute, kNumFilterRoutes) == 1 ? (int) vpBehind : wanted1; const bool passes = stepBuses (now, step);      // side by side there is no "between"
    const bool same = kind == vsKind && (place == vsPlace || kind == 0), rest = vsGate <= 0.0f && vsGatePrev <= 0.0f;
    if (now) { vsFill = 0; vsKind = kind; vsPlace = place; vsGate = vsGatePrev = kind != 0 ? 1.0f : 0.0f; }
    else if (! same && rest) { vsKind = kind; vsPlace = place; vsFill = 1; for (auto& w : wayStates) { for (auto& d : w.drv) d.resetDrive(); for (auto& d : w.drv2) d.resetDrive(); for (auto& l : w.late) l.reset(); } }      // this tick and the next one run unheard and fill the delays
    else if (vsFill > 0) --vsFill;
    else { vsGatePrev = vsGate; vsGate = same && kind != 0 ? std::min (1.0f, vsGate + step) : std::max (0.0f, vsGate - step); }
    // The high-pass has a gate of its own, slower than its lowest corner needs to be noticed: what still swings in it when it is turned down to 20 Hz fades out
    // and the corner glides in octaves, as the cutoff does (in Hz the way up from 20 would be over in a tick).
    if (hpFor != target.hy[hVsHp]) { hpFor = target.hy[hVsHp]; hpTo = std::log2 (std::max (20.0f, hpFor)); }
    hpOct = now || std::abs (hpTo - hpOct) < 1.0e-4f ? hpTo : hpOct + (hpTo - hpOct) * cutoffCoef;
    const bool wanted = hpTo > 4.3226f, hpWas = hpSet.hpOn; hpGatePrev = now ? (wanted ? 1.0f : 0.0f) : hpGate;
    hpGate = now ? hpGatePrev : (wanted ? std::min (1.0f, hpGate + 0.3f * step) : std::max (0.0f, hpGate - 0.3f * step)); hpSet.hpOn = hpGate > 0.0f || hpGatePrev > 0.0f;
    if (hpSet.hpOn && ! hpWas) for (auto& w : wayStates) for (auto& d : w.drv) d.resetHighpass();
    if (hpSet.hpOn)
    {
        auto share = [] (float g) { return (double) (g * g * (3.0f - 2.0f * g)); }; hpSet.hp = share (hpGatePrev); hpSet.hpS = (share (hpGate) - hpSet.hp) / (double) kControlPeriod;
        const double g = std::tan (3.14159265358979323846 * std::exp2 ((double) hpOct) / sr); hpSet.k[0] = 1.84775907; hpSet.k[1] = 0.76536686; for (int q = 0; q < 2; ++q) { hpSet.c1[2 * q] = g; hpSet.c1[2 * q + 1] = 1.0 / (1.0 + g * (g + hpSet.k[q])); }
    }
    const float quick = (float) ((double) kControlPeriod / (0.005 * sr)); bool anyExt = false;
    { const int want = target.hy.pick (hSubExt, kNumSubKinds); if (now) { subSlot = {}; subSlot.kind[0] = want; } else if (! subSlot.fading() && want != subSlot.kind[subSlot.side]) { subSlot.side ^= 1; subSlot.kind[subSlot.side] = want; subSlot.fade = subSlot.fadePrev = 0.0f; } else { subSlot.fadePrev = subSlot.fade; subSlot.fade = std::min (1.0f, subSlot.fade + quick); } }
    for (int f = 0; f < 2; ++f)
    {
        ExtSlot& e = extSlots[f]; const int want = target.hy.pick (f == 0 ? hF1Ext : hF2Ext, kNumFilterKinds);
        if (now) { e = {}; e.kind[0] = want; }
        else if (! e.fading() && want != e.kind[e.side])
        {
            const int next = ext::isComb (want) && ext::isComb (e.kind[e.side]) ? kExtThru : want;      // both combs live in the same memory: the way from one to the other leads past the filter
            e.side ^= 1; e.kind[e.side] = next; e.fade = e.fadePrev = 0.0f; for (auto& w : wayStates) w.extFresh[f][e.side] = true;
            if (next == 0) { auto clear = [f] (Voice& v) { if (f == 0) { v.filter.reset(); v.filterR.reset(); } else { v.f2.reset(); v.f2R.reset(); } }; for (auto& v : voices) clear (v); for (auto& v : echoVoices) clear (v); }
        }
        else { e.fadePrev = e.fade; e.fade = std::min (1.0f, e.fade + quick); }
        anyExt = anyExt || e.on();
    }
    // The level match of the resonance (svf_res_comp) sits in the gain of the whole voice; as soon as filter 1 is another one it moves to the output of the old one
    const bool moves = extSlots[0].on() || passes; compGatePrev = now ? (moves ? 1.0f : 0.0f) : compGate; compGate = now ? compGatePrev : (moves ? std::min (1.0f, compGate + quick) : std::max (0.0f, compGate - quick));
    waysHy = vsKind != 0 || hpSet.hpOn || anyExt || busOn || compGate > 0.0f || compGatePrev > 0.0f; waysOn = waysHy || fmOn;
}

double SynthEngine::sourceRms (const Tick& tick, bool end) const noexcept
{
    auto sq = [] (float x) { return (double) x * (double) x; }; const float k = end ? (float) kControlPeriod : 0.0f;
    auto part = [this, end, &sq] (int source, bool otherwise) { if (! busOn) return otherwise ? 1.0 : 0.0; const auto& g = (end ? busNow : busPrev).g[source]; return sq (std::max (g[btFirst], g[btSecond])); };
    const auto zone = [&tick, end, &sq] (int source) { return tick.zoned ? sq (end ? tick.zB[source] : tick.zA[source]) : 1.0; };
    double e = zone (zsOsc1) * part (bsO1, true) * sq (end ? o1Cur : o1Prev) * (double) powerOf1 ((end ? wtEnd : wtBase) + tick.wtMA + tick.wtMStep * k, tick.abA + tick.abS * k);
    if (fundOn[0]) e *= 1.0 - sq (end ? fundGate[0] : fundGatePrev[0]) * (double) pinned1->fundamentalAt ((end ? wtEnd : wtBase) + tick.wtMA + tick.wtMStep * k);      // what is left without the fundamental
    const double before2 = e;
    if (tick.o2On && ! tick.o2Pm && ! tick.o2Ring) { const double w = (double) (tick.o2W + tick.o2WS * k); e += zone (zsOsc2) * part (bsO2, true) * sq (end ? o2LvlCur : o2LvlPrev) * (target.osc2Pulse ? w * (1.0 - w) : (double) pinned2->powerAt (tick.o2P + tick.o2PS * k)); if (fundOn[1]) { const double sn = std::sin (3.14159265 * w); e -= (e - before2) * sq (end ? fundGate[1] : fundGatePrev[1]) * (target.osc2Pulse ? std::min (1.0, 0.2026424 * sn * sn / std::max (1.0e-3, w * (1.0 - w))) : (double) pinned2->fundamentalAt (tick.o2P + tick.o2PS * k)); } }
    if (tick.o3On && target.osc3Route == 0) e += zone (zsOsc3) * part (bsO3, true) * sq (end ? o3LvlCur : o3LvlPrev) * (target.osc3Noise ? 0.1 : (double) pinned3->powerAt (tick.o3P + tick.o3PS * k));
    if (tick.spcOn) e += zone (zsSpc) * part (bsSpc, ! target.spc.post) * 0.1 * sq (end ? spcCur[0] : spcPrevLevel);
    if (tick.kornOn) e += part (bsKorn, true) * 0.1 * sq ((tick.kL0 + tick.kLS * k) / kKornGain);
    e += part (bsNoise, ! target.noisePost) * 0.1 * sq (tick.nzL + tick.nzS * k);
    return std::sqrt (std::max (e, 1.0e-4));
}

void SynthEngine::stepFm (bool now) noexcept
{
    const float depth = target.wa.at (wF1Fm), ratio = std::log2 (std::max (0.01f, target.wa.at (wF1FmRatio))); const int source = target.wa.pick (wF1FmSrc, kNumFmSources);
    const bool want = (depth > 0.0f || fmRouted) && target.hy.pick (hF1Ext, kNumFilterKinds) == 0;
    if (now || (! want && ! fmOn))
    {
        fmCur = fmPrev = depth; fmOctCur = fmOctPrev = ratio; for (int k = 0; k < kNumFmSources; ++k) fmShare[k] = fmSharePrev[k] = k == source ? 1.0f : 0.0f; fmFill = 0; fmOn = want; fmGate = fmGatePrev = want ? 1.0f : 0.0f; waysOn = waysHy || fmOn; return;
    }
    const float step = (float) ((double) kControlPeriod / (0.012 * sr)); auto snap = [this] (float& x, float to) { x += (to - x) * smoothCoef; if (std::abs (to - x) < 1.0e-5f) x = to; };
    fmPrev = fmCur; snap (fmCur, depth); fmOctPrev = fmOctCur; snap (fmOctCur, ratio);
    for (int k = 0; k < kNumFmSources; ++k) { fmSharePrev[k] = fmShare[k]; fmShare[k] = k == source ? std::min (1.0f, fmShare[k] + step) : std::max (0.0f, fmShare[k] - step); }
    if (! fmOn) { fmOn = true; fmFill = 1; for (auto& f : fmVoices) f.restart(); }      // this tick and the next one run unheard and fill the delays
    else if (fmFill > 0) --fmFill;
    else
    {
        if (fmGatePrev >= 1.0f && fmGate >= 1.0f && ! want) { auto clear = [] (Voice& v) { v.filter.reset(); v.filterR.reset(); }; for (auto& v : voices) clear (v); for (auto& v : echoVoices) clear (v); }      // the plain filter has not run meanwhile
        fmGatePrev = fmGate; fmGate = want ? std::min (1.0f, fmGate + step) : std::max (0.0f, fmGate - step); fmOn = want || fmGate > 0.0f || fmGatePrev > 0.0f;
    }
    waysOn = waysHy || fmOn;
}

void SynthEngine::stepOscFm (bool now) noexcept
{
    if (! now && ! ofmOn && target.c5[c5O1Kind] == 0.0f && target.c5[c5O2Kind] == 0.0f) return;
    const float step = (float) ((double) kControlPeriod / (0.012 * sr)); auto snap = [this] (float& x, float to) { x += (to - x) * smoothCoef; if (std::abs (to - x) < 1.0e-5f) x = to; };
    for (int o = 0; o < 2; ++o)
    {
        OfmState& s = ofm_[o]; const int* id = kOfmParam[o]; const int kind = target.c5.pick (id[0], kNumOscFmKinds), source = oscFmSource (o, target.c5.pick (id[2], o == 0 ? (int) kNumOscFmSources : (int) kNumOsc2FmSources));
        const float depth = target.c5[(size_t) id[1]], oct = std::log2 (std::max (0.01f, target.c5[(size_t) id[3]])); const bool want = kind != okOff && (depth > 0.0f || s.routed);
        if (now || (! want && ! s.on)) { s.kind = kind; s.source = source; s.d = s.dPrev = depth; s.oct = s.octPrev = oct; s.on = want; s.gate = s.gatePrev = want ? 1.0f : 0.0f; continue; }
        if (! s.on) { s.on = true; s.kind = kind; s.source = source; s.gate = s.gatePrev = 0.0f; s.d = s.dPrev = depth; s.oct = s.octPrev = oct; eachVoice ([this, o] (Voice& v) { ofmVoices[(size_t) indexOf (v)].osc[o].reset (v.seed, o); }); continue; }      // this tick runs at depth zero and fills what the doubled rate needs
        s.dPrev = s.d; snap (s.d, depth); s.octPrev = s.oct; snap (s.oct, oct); s.gatePrev = s.gate; s.gate = want && kind == s.kind && source == s.source ? std::min (1.0f, s.gate + step) : std::max (0.0f, s.gate - step);
        if (s.gate > 0.0f || s.gatePrev > 0.0f) continue;
        if (want) { s.kind = kind; s.source = source; eachVoice ([this, o] (Voice& v) { ofmVoices[(size_t) indexOf (v)].osc[o].forget(); }); continue; }
        // What the modulation has added stays in the phase of the note. Not while oscillator 2 hangs on that phase by sync: its clock would jump. Then it stays beside it until the notes that carry some are over
        if (o == 0 && target.osc2Route == 3) { bool carries = false; eachVoice ([&] (Voice& v) { auto& dev = ofmVoices[(size_t) indexOf (v)].osc[0].dev; for (double& d : dev) { if (! v.active) d = 0.0; carries |= std::min (d, 1.0 - d) > 1.0e-9; } }); if (carries) continue; }
        s.on = false;
        eachVoice ([this, o] (Voice& v) { auto& dev = ofmVoices[(size_t) indexOf (v)].osc[o].dev; for (int u = 0; u < (o == 0 ? kMaxUnison : kMaxUnison2); ++u) { double& p = o == 1 ? v.ph2[u] : u == 0 ? v.phase : v.uphase[u - 1]; p = WavetableSet::wrapped (p + dev[u]); dev[u] = 0.0; } });
    }
    ofmOn = ofm_[0].on || ofm_[1].on;
}

void SynthEngine::setupOscFm (Voice& v, Tick& tick, int o) noexcept
{
    const OfmState& s = ofm_[o]; ofm::Set& f = tick.fm[o]; f.on = s.on; if (! s.on || (o == 1 && ! tick.o2On)) { f.on = false; return; }
    constexpr double k = 1.0 / (double) kControlPeriod; auto smooth = [] (float g) { return (double) (g * g * (3.0f - 2.0f * g)); }; auto unit = [] (float x) { return (double) std::min (1.0f, std::max (0.0f, x)); };
    const double d0 = unit (s.dPrev + v.modPrev.c5[cmO1Fm + o]) * smooth (s.gatePrev), d1 = unit (s.d + v.mod.c5[cmO1Fm + o]) * smooth (s.gate), r0 = std::exp2 ((double) s.octPrev), r1 = std::exp2 ((double) s.oct);
    f.kind = s.kind; f.source = s.source; f.d = d0; f.dS = (d1 - d0) * k; f.ratio = r0; f.ratioS = (r1 - r0) * k; f.measured = false; f.sub = 0.0; const bool osc3 = s.source == osOsc3;
    if (s.kind == okAmp) { const double b0 = 1.0 / std::sqrt (1.0 + 0.5 * d0 * d0), b1 = 1.0 / std::sqrt (1.0 + 0.5 * d1 * d1); f.back = b0; f.backS = (b1 - b0) * k; f.top = f.ends[0] = f.ends[1] = 1.0; }
    ofm::Cycle c0, c1;
    if (s.source == osSine) { if (s.kind != okAmp) { auto cut = [&] (double r, double inc) { if (s.kind != okClamped) return 1.0; const double w = 3.141592653589793 * std::min (0.3, r * inc); return 1.0 - w * w / 12.0; }; const double own = o == 0 ? 1.0 : (double) tick.o2R, e0 = d0 * cut (r0, tick.incA * own), e1 = d1 * cut (r1, tick.incB * own);      // the clamped law runs along chords, a little flatter than the sine
        c0 = ofm::cycleOfSine (s.kind, e0); c1 = e1 == e0 ? c0 : ofm::cycleOfSine (s.kind, e1); } }
    else if (s.source == osNoise || (osc3 && target.osc3Noise)) { if (s.kind != okAmp) { c0 = ofm::cycleOfNoise (s.kind, d0); c1 = d1 == d0 ? c0 : ofm::cycleOfNoise (s.kind, d1); } }
    else if (s.source == osSub)
    {
        f.sub = (double) std::min (1.0f, std::max (0.0f, subWaveCur));
        if (s.kind != okAmp)
        {
            auto at = [&] (double d) { return f.sub <= 0.0 ? ofm::cycleOfSine (s.kind, d) : ofmCycle (v, o, { (float) d, (float) f.sub, (float) s.kind, 1 }, [&] { return ofm::cycleOfSub (s.kind, d, f.sub); }); };
            c0 = at (d0); c1 = d1 == d0 ? c0 : at (d1);
        }
    }
    else
    {
        const WavetableSet& t = osc3 ? *pinned3 : *pinned2; const bool pulse = ! osc3 && target.osc2Pulse; const double inc = osc3 ? std::max (tick.incA * tick.o3R, tick.incB * (tick.o3R + (double) kControlPeriod * tick.o3RS)) : std::max (tick.incA * tick.o2R, tick.incB * (tick.o2R + (double) kControlPeriod * tick.o2RS)) * tick.o2Drift;
        f.mip = softMip (t, std::max (inc * (osc3 || ! tick.fm[1].on ? 1.0 : tick.fm[1].top) * (pulse ? 3.0 : 1.0), ofm::kDarkest));      // a pulse has corners on both sides, bent by the law they reach far up
        const float stride = s.kind == okClamped ? (float) std::max (1.0, std::floor (0.5 * inc * 1024.0 + 0.5)) / 1024.0f : 0.0f; f.measured = ! osc3 && (tick.fm[1].on || tick.o2Sync); constexpr float n = (float) kControlPeriod;
        if (s.kind != okAmp)
        {
            auto at = [&] (double d, float pos, float w) { return ofmCycle (v, o, { (float) d, pos, w, (float) f.mip.level, f.mip.w, (float) s.kind, (osc3 ? 3.0f : 2.0f) + 0.5f * f.mip.soft, pulse ? 1.0f : 0.0f, 2.0f + stride }, [&] { return ofm::cycleOf (s.kind, d, [&] (double p) { return ofm::kPeak * (pulse ? ofmPulse (t, p, (double) w, pos, f.mip) : (double) t.readMorphMip (p, pos, f.mip)); }, (double) stride); }); };
            c0 = osc3 ? at (d0, tick.o3P, 0.0f) : at (d0, tick.o2P, pulse ? tick.o2W : 0.0f); c1 = osc3 ? at (d1, tick.o3P + n * tick.o3PS, 0.0f) : at (d1, tick.o2P + n * tick.o2PS, pulse ? tick.o2W + n * tick.o2WS : 0.0f);
        }
    }
    if (s.kind != okAmp) { const double b0 = 1.0 / c0.mean, b1 = 1.0 / c1.mean; f.back = b0; f.backS = (b1 - b0) * k; f.ends[0] = std::max (1.0, c0.top * b0); f.ends[1] = std::max (1.0, c1.top * b1); f.top = std::max (f.ends[0], f.ends[1]); }
}

void SynthEngine::hearOscFm (Voice& v, const Tick& tick, int o, const double* inc, int a, int b, int tickPos, const float (*o3s)[2], ofm::Run& run) noexcept
{
    const ofm::Set& f = tick.fm[o]; ofm::Osc& mem = ofmVoices[(size_t) indexOf (v)].osc[o]; run.set = &f; run.osc = &mem; run.n = 2 * (b - a); run.first = (double) (tickPos + a); run.own = f.source == osSine; if (run.own) return;
    const int n = b - a, m = run.n;
    if (f.source == osOsc3 && target.osc3Noise) { for (int j = 0; j < m; ++j) run.x[j] = std::min (ofm::kLoudest, std::max (-ofm::kLoudest, ofm::kPeak * (double) o3s[a + j / 2][j % 2])); return; }
    if (f.source == osNoise)      // behind two low-passes that follow the note, ratio = their corner against it
    {
        auto coef = [&] (double x) { return 1.0 - std::exp (-6.283185307179586 * std::min (4.0, 0.5 * x)); }; auto gain = [] (double c) { const double b2 = (1.0 - c) * (1.0 - c), d = 1.0 - b2; return 0.8660254 * std::sqrt (d * d * d / (1.0 + b2)) / (c * c); };
        constexpr double k = 1.0 / (double) kControlPeriod; const double c0 = coef (tick.incA * f.ratio), c1 = coef (tick.incB * (f.ratio + (double) kControlPeriod * f.ratioS)), g0 = gain (c0), g1 = gain (c1);
        for (int j = 0; j < m; ++j)
        {
            const double t = run.first + 0.5 * (double) j, c = c0 + (c1 - c0) * k * t; mem.rng = mem.rng * 1664525u + 1013904223u; mem.low[0] += c * ((double) (int32_t) mem.rng * (1.0 / 2147483648.0) - mem.low[0]); mem.low[1] += c * (mem.low[0] - mem.low[1]);
            run.x[j] = std::min (ofm::kLoudest, std::max (-ofm::kLoudest, ofm::kPeak * mem.low[1] * (g0 + (g1 - g0) * k * t)));
        }
        return;
    }
    if (f.source == osSub)
    {
        const double r = subRatioNow(); double p = ofmSub;
        for (int i = 0; i < n; ++i)
        {
            const double fullStep = tick.subOn ? inc[a + i] * r : std::min (0.45, inc[a + i] * r), h = std::min (0.225, 0.5 * fullStep);
            for (int half = 0; half < 2; ++half)
            {
                const int j = 2 * i + half; const double ph = half == 0 ? p : WavetableSet::wrapUp (p + h);
                run.x[j] = (1.0 - f.sub) * ofm::sineOf (ph);
                if (f.sub > 0.0) { const double wide = std::min (0.24, 3.0 * h); ofmSquare[j] = (double) ((ph < 0.5 ? 1.0f : -1.0f) + polyBlep (ph, wide) - polyBlep (WavetableSet::wrapUp (ph + 0.5), wide)); }
            }
            if (tick.subOn) { p += fullStep; p -= std::floor (p); } else p = WavetableSet::wrapUp (p + fullStep);
        }
        if (f.sub > 0.0) { run.square = ofmSquare; run.high = ofm::kSquare * f.sub; } return;
    }
    const bool osc3 = f.source == osOsc3, pulse = ! osc3 && target.osc2Pulse; const WavetableSet& t = osc3 ? *pinned3 : *pinned2; const double* q = ofmPhase[osc3 ? 1 : 0]; float pos[ofm::kHalf] {}, x[ofm::kHalf + 4], y[ofm::kHalf + 4]; double z[ofm::kHalf];
    for (int j = 0; j < m; ++j) { const float k = (float) (tickPos + a + j / 2); pos[j] = osc3 ? tick.o3P + tick.o3PS * k : tick.o2P + tick.o2PS * k; }
    WavetableSet::Places at; WavetableSet::Frames frames; t.framesOf (pos, m, frames); WavetableSet::placesOf (q, m, at); t.readRun (at, frames, m, f.mip, false, x);
    if (pulse) { for (int j = 0; j < m; ++j) z[j] = WavetableSet::wrapUp (q[j] + (double) (tick.o2W + tick.o2WS * (float) (tickPos + a + j / 2))); WavetableSet::placesOf (z, m, at); t.readRun (at, frames, m, f.mip, false, y); for (int j = 0; j < m; ++j) x[j] = kPulseGain * (x[j] - y[j]); }
    for (int j = 0; j < m; ++j) run.x[j] = ofm::kPeak * (double) x[j];
    if (f.measured) for (int i = 0; i < n; ++i) run.turn[2 * i] = run.turn[2 * i + 1] = 0.5 * (tick.o2Sync ? inc[a + i] * tick.uRat[0] * tick.driftMul[0] : std::min (0.49, inc[a + i] * (tick.o2R + tick.o2RS * (double) (tickPos + a + i)) * tick.o2Drift * tick.o2U[0]));
}

void SynthEngine::movedFilter (Voice* const* list, int n, int from, int to, int tickPos, Svf::Mode mode) noexcept
{
    for (int k = 0; k < n; ++k)
    {
        Voice& v = *list[k]; const int at = indexOf (v); const Tick& t = ticks[at]; ffm::Voice& f = fmVoices[(size_t) at]; double g[2 * ffm::kRun]; const double kk = std::max (v.damp, 0.03);
        f.corners (halfBand, t.fmD, t.fmDS, v.svfFor, sr, fmIn[at] + from, tickPos + from, to - from, g);
        for (int ch = 0; ch < (t.stereo ? 2 : 1); ++ch)
        {
            float* io = fmWet[at][ch] + from;
            if (mode == Svf::Highpass) f.side[ch].run<Svf::Highpass> (halfBand, g, kk, io, to - from); else if (mode == Svf::Bandpass) f.side[ch].run<Svf::Bandpass> (halfBand, g, kk, io, to - from); else f.side[ch].run<Svf::Lowpass> (halfBand, g, kk, io, to - from);
        }
    }
}

void SynthEngine::runWays (Voice* const* list, int n, int from, int to, int tickPos) noexcept
{
    const auto mode = target.filterMode == 1 ? Svf::Highpass : (target.filterMode == 2 ? Svf::Bandpass : Svf::Lowpass);
    auto drives = [&] { if (vsKind != 0) for (int k = 0; k < n; ++k) driveVoice (*list[k], from, to, tickPos); };
    auto fill = [&] (bool alone)
    {
        filterBank.clear();
        for (int k = 0; k < n; ++k) { Voice& v = *list[k]; const int at = indexOf (v), type = alone ? (int) Filter2::Off : v.f2Type; float (*io)[kControlPeriod] = stretches[at].io; filterBank.add (v.filter, v.f2, type, io[0]); if (ticks[at].stereo) filterBank.add (v.filterR, v.f2R, type, io[1]); }
    };
    if (vsPlace == vpBefore) { drives(); if (only2On && vsKind != 0) for (int k = 0; k < n; ++k) driveVoice (*list[k], from, to, tickPos, true); }
    if (busOn || fmOn || vsPlace == vpBetween || extSlots[0].on() || extSlots[1].on() || compGatePrev > 0.0f || compGate > 0.0f)
    {
        throughSlot (0, list, n, from, to, tickPos, [&]
        {
            const bool plain = ! fmOn || fmGatePrev < 1.0f || fmGate < 1.0f, moved = fmOn;
            if (moved) for (int k = 0; k < n; ++k) { const int at = indexOf (*list[k]); for (int ch = 0; ch < (ticks[at].stereo ? 2 : 1); ++ch) std::copy (stretches[at].io[ch] + from, stretches[at].io[ch] + to, fmWet[at][ch] + from); }
            if (plain) { fill (true); filterBank.process (mode, from, to); }
            if (moved)
            {
                movedFilter (list, n, from, to, tickPos, mode); const float w0 = fmGatePrev, wS = (fmGate - fmGatePrev) / (float) kControlPeriod;
                for (int k = 0; k < n; ++k) { const int at = indexOf (*list[k]); for (int ch = 0; ch < (ticks[at].stereo ? 2 : 1); ++ch) { float* io = stretches[at].io[ch]; const float* y = fmWet[at][ch]; if (! plain) std::copy (y + from, y + to, io + from); else for (int i = from; i < to; ++i) { const float w = w0 + wS * (float) (tickPos + i); io[i] = (1.0f - w) * io[i] + w * y[i]; } } }
            }
            for (int k = 0; k < n; ++k) { const int at = indexOf (*list[k]); const Tick& t = ticks[at]; if (t.compOn) for (int ch = 0; ch < (t.stereo ? 2 : 1); ++ch) for (int i = from; i < to; ++i) stretches[at].io[ch][i] *= t.compF + t.compFS * (float) (tickPos + i); }
        });
        const float s0 = busPrev.series, sS = (busNow.series - s0) / (float) kControlPeriod; const bool beside = busOn && (s0 != 1.0f || busNow.series != 1.0f);
        if (only2On && fmOn) for (int k = 0; k < n; ++k) for (int ch = 0; ch < (ticks[indexOf (*list[k])].stereo ? 2 : 1); ++ch) lateFm (*list[k], 6 + ch, stretches[indexOf (*list[k])].only2[ch], from, to, tickPos);
        if (busOn) for (int k = 0; k < n; ++k)      // in series the output of filter 1 goes on into filter 2, together with what enters there
        {
            const int at = indexOf (*list[k]); Stretch& st = stretches[at];
            for (int ch = 0; ch < (ticks[at].stereo ? 2 : 1); ++ch) for (int i = from; i < to; ++i) { const float y = st.io[ch][i]; if (beside) { extOut1[at][ch][i] = y; st.io[ch][i] = (s0 + sS * (float) (tickPos + i)) * y; } if (only2On) st.io[ch][i] += st.only2[ch][i]; }
        }
        if (vsPlace == vpBetween) drives();
        throughSlot (1, list, n, from, to, tickPos, [&] { fill (false); filterBank.processSecond (from, to); });
        if (beside) for (int k = 0; k < n; ++k)     // side by side: equal power between the two
        {
            const Voice& v = *list[k]; const int at = indexOf (v); auto angle = [] (float x) { return 1.57079633f * std::min (1.0f, std::max (0.0f, x)); }; const float b0 = angle (hyPrev[hFltBal] + v.modPrev.hy[hmBal]), b1 = angle (hyCur[hFltBal] + v.mod.hy[hmBal]), s1 = busNow.series;
            const float p0 = (1.0f - s0) * std::cos (b0), pS = ((1.0f - s1) * std::cos (b1) - p0) / (float) kControlPeriod, q0 = s0 + (1.0f - s0) * std::sin (b0), qS = (s1 + (1.0f - s1) * std::sin (b1) - q0) / (float) kControlPeriod;
            for (int ch = 0; ch < (ticks[at].stereo ? 2 : 1); ++ch) { float* io = stretches[at].io[ch]; const float* first = extOut1[at][ch]; for (int i = from; i < to; ++i) { const float x = (float) (tickPos + i); io[i] = (p0 + pS * x) * first[i] + (q0 + qS * x) * io[i]; } }
        }
    }
    else { fill (false); filterBank.process (mode, from, to); }
    if (vsPlace == vpBehind) drives();
    if (hpSet.hpOn) for (int k = 0; k < n; ++k) { const int at = indexOf (*list[k]); for (int ch = 0; ch < (ticks[at].stereo ? 2 : 1); ++ch) wayStates[(size_t) at].drv[ch].highpass (hpSet, stretches[at].io[ch] + from, tickPos + from, to - from); }
}

void SynthEngine::renderVoices (Voice* vs, int count, int m, int tickPos, bool hasRight) noexcept
{
    Voice* list[kNumVoices]; int n = 0;
    for (int k = 0; k < count; ++k)
    {
        Voice& v = vs[k]; if (! v.active) continue;
        const Tick& tick = tickOf (v, hasRight); Stretch& s = stretches[indexOf (v)]; float amp[kControlPeriod], wtM[kControlPeriod];
        s.hasNoise = s.hasSpec = s.hasClick = s.hasSub = false; if (sendOn) for (auto& w : s.toWay) for (auto& c : w) for (auto& x : c) x = 0.0f; const bool waits = waysOn && (vsKind != 0 || fmOn);
        if (waits) { s.hasNoise = s.hasSpec = s.hasClick = s.hasSub = true; for (auto& c : s.noise) for (auto& x : c) x = 0.0f; for (auto& c : s.spec) for (auto& x : c) x = 0.0f; for (auto& x : s.click) x = 0.0f; for (auto& x : s.sub) x = 0.0f; }
        const bool queued = v.pending; int i = 0; bool starts = false;
        for (; i < m && ! starts; ++i) { amp[i] = v.ampEnv.next (tick.aCoef, fastCoef); wtM[i] = tick.wtMA + tick.wtMStep * (float) (tickPos + i); starts = queued && amp[i] < 1.0e-4f; }
        if (starts) { renderSplit (v, s, amp, wtM, i - 1, m, tickPos, hasRight); continue; }
        sourceVoice (v, tick, s, amp, wtM, 0, m, tickPos);
        list[n++] = &v;
    }
    filterVoices (list, n, 0, m, 0, tickPos);
    for (int k = 0; k < n; ++k) { const int at = indexOf (*list[k]); lateAll (*list[k], 0, m, tickPos); gainVoice (ticks[at], stretches[at], 0, m, tickPos, hasRight); }
    for (int k = 0; k < count; ++k) if (vs[k].active) { vs[k].filter.sanitize(); if (vs[k].stereoOn) vs[k].filterR.sanitize(); }
}

void SynthEngine::filterVoices (Voice* const* list, int n, int from, int to, int envFrom, int tickPos) noexcept
{
    if (n == 0) return;
    const int step = target.fltEnvStep; int done = from, i = std::max (from, envFrom);
    while (i < to)
    {
        int end = to; bool onGrid = false;
        if (step < kControlPeriod) { const int e = i + step - (tickPos + i) % step; if (e <= to) { end = e; onGrid = true; } }
        bool moved = false;
        for (int k = 0; k < n; ++k)
        {
            Voice& v = *list[k]; const AdsrCoefs& c = ticks[indexOf (v)].fCoef; for (int j = i; j < end; ++j) v.fltEnv.next (c, fastCoef);
            moved = moved || v.fltEnv.value() != v.envAtFilter;
        }
        if (onGrid && moved)                                      // the last sample of this piece is the first one with the new coefficients
        {
            runFilters (list, n, done, end - 1, tickPos); done = end - 1;
            for (int k = 0; k < n; ++k) if (list[k]->fltEnv.value() != list[k]->envAtFilter) setFilter (*list[k]);      // a resting envelope costs nothing
        }
        i = end;
    }
    runFilters (list, n, done, to, tickPos);
}

void SynthEngine::runFilters (Voice* const* list, int n, int from, int to, int tickPos) noexcept
{
    if (to <= from) return;
    if (waysOn) { runWays (list, n, from, to, tickPos); return; }
    filterBank.clear();
    for (int k = 0; k < n; ++k)
    {
        Voice& v = *list[k]; const int at = indexOf (v); float (*io)[kControlPeriod] = stretches[at].io;
        filterBank.add (v.filter, v.f2, v.f2Type, io[0]); if (ticks[at].stereo) filterBank.add (v.filterR, v.f2R, v.f2Type, io[1]);
    }
    filterBank.process (target.filterMode == 1 ? Svf::Highpass : (target.filterMode == 2 ? Svf::Bandpass : Svf::Lowpass), from, to);
}

void SynthEngine::gainVoice (const Tick& tick, Stretch& s, int a, int b, int tickPos, bool hasRight) noexcept
{
    float *l = s.io[0], *r = s.io[1];
    for (int i = a; i < b; ++i) l[i] *= s.vg[i];
    if (s.hasNoise) for (int i = a; i < b; ++i) l[i] += s.noise[0][i];
    if (s.hasSpec) for (int i = a; i < b; ++i) l[i] += s.spec[0][i];
    if (! hasRight) return;
    if (! tick.stereo) for (int i = a; i < b; ++i) r[i] = l[i];
    else if (! s.hasNoise && ! s.hasSpec) for (int i = a; i < b; ++i) r[i] *= s.vg[i];
    else for (int i = a; i < b; ++i) { float add = 0.0f; if (s.hasNoise) add = s.noise[1][i]; if (s.hasSpec) add += s.spec[1][i]; r[i] = r[i] * s.vg[i] + add; }
    if (tick.panOn)                                               // matrix target "pan" (gains ramped, see setupTick)
        for (int i = a; i < b; ++i) { const float k = (float) (tickPos + i); l[i] *= tick.panLA + tick.panLStep * k; r[i] *= tick.panRA + tick.panRStep * k; if (sendOn) for (auto& w : s.toWay) { w[0][i] *= tick.panLA + tick.panLStep * k; w[1][i] *= tick.panRA + tick.panRStep * k; } }
}

void SynthEngine::stepSends (bool now) noexcept
{
    if (now) { wayHang[0] = wayHang[1] = 0; for (auto& w : wayDc) for (auto& d : w) d.reset(); }
    static_assert ((int) wSbO1 == (int) wSaO1 + kNumWaySources); float any = 0.0f; for (int k = 0; k < 2 * kNumWaySources; ++k) any = std::max (any, target.wa.at ((WaP) (wSaO1 + k)));
    if (any == 0.0f && sendsRest && ! now) return;                    // nobody uses the ways: nothing to glide
    bool on[2] { false, false }; sendOn = sumOn = false;
    for (int w = 0; w < 2; ++w)
    {
        for (int k = 0; k < kNumWaySources; ++k)
        {
            const float to = target.wa.at ((WaP) ((w == 0 ? wSaO1 : wSbO1) + k)); float& x = sendCur[w][k]; sendPrev[w][k] = now ? to : x; x = now ? to : x + (to - x) * smoothCoef; if (std::abs (to - x) < 1.0e-5f) x = to;
            if (sendPrev[w][k] != 0.0f || x != 0.0f) { on[w] = true; (k == wsSum ? sumOn : sendOn) = true; }
        }
        if (on[w]) wayHang[w] = (int) (0.5 * sr / (double) kControlPeriod);      // afterwards the DC filter swings out, unheard
        else if (wayHang[w] > 0 && --wayHang[w] == 0) for (auto& d : wayDc[w]) d.reset();
    }
    sendsRest = any == 0.0f && ! on[0] && ! on[1] && wayHang[0] == 0 && wayHang[1] == 0;
}

void SynthEngine::sendVoices (WayOut& out, int m, int off, int tickPos, bool hasRight, bool subApart) noexcept
{
    for (int w = 0; w < 2; ++w)
    {
        float *l = out.l[w] + off, *r = out.r[w] + off; if (wayHang[w] == 0 && ! out.used[w]) continue;
        if (! out.used[w]) { out.used[w] = true; std::fill (out.l[w], l, 0.0f); std::fill (out.r[w], r, 0.0f); }
        std::fill (l, l + m, 0.0f); std::fill (r, r + m, 0.0f); if (wayHang[w] == 0) continue;
        const float s0 = sendPrev[w][wsSum], sS = (sendCur[w][wsSum] - s0) / (float) kControlPeriod; const bool sum = s0 != 0.0f || sendCur[w][wsSum] != 0.0f;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const Stretch& s = stretches[indexOf (v)];
            if (sendOn) for (int i = 0; i < m; ++i) { l[i] += s.toWay[w][0][i]; r[i] += s.toWay[w][1][i]; }
            if (! sum) continue;
            for (int i = 0; i < m; ++i)
            {
                const float g = s0 + sS * (float) (tickPos + i), more = (s.hasClick ? s.click[i] : 0.0f) + (s.hasSub && ! subApart ? s.sub[i] : 0.0f);
                l[i] += g * (s.io[0][i] + more); r[i] += g * (s.io[hasRight ? 1 : 0][i] + more);
            }
        }
        if constexpr (kDcBlock) for (int i = 0; i < m; ++i) { l[i] = (float) wayDc[w][0].process ((double) l[i]); r[i] = (float) wayDc[w][1].process ((double) r[i]); }
    }
}

void SynthEngine::mixVoice (const Stretch& s, float* dst, float* dstR, float* sub, int m) noexcept
{
    const float *l = s.io[0], *r = s.io[1];
    if (s.hasClick) for (int i = 0; i < m; ++i) { dst[i] += s.click[i]; if (dstR != nullptr) dstR[i] += s.click[i]; }
    for (int i = 0; i < m; ++i) dst[i] += l[i];
    if (dstR != nullptr) for (int i = 0; i < m; ++i) dstR[i] += r[i];
    if (s.hasSub)
    {
        if (sub != nullptr) for (int i = 0; i < m; ++i) sub[i] += s.sub[i];
        else { for (int i = 0; i < m; ++i) dst[i] += s.sub[i]; if (dstR != nullptr) for (int i = 0; i < m; ++i) dstR[i] += s.sub[i]; }
    }
}

void SynthEngine::fillHistories (Voice& v, const Tick& now, float wtMod, unsigned osW0) noexcept
{
    constexpr int n = 15; Tick t = now; for (auto* set : { &t.sh1, &t.sh2 }) { set->fund = false; for (auto& l : set->line) l = {}; } t.fm[0].on = t.fm[1].on = t.loopOn = false;      // every kind starts at amount 0
    double inc[n]; float wtM[n], dummyL[n], dummyR[n]; Pairs none[n] {}; float zero[n] {}; for (int i = 0; i < n; ++i) { inc[i] = now.incA; wtM[i] = wtMod; }
    const unsigned w = osW0 - 2u * (unsigned) n; constexpr double ago = (double) (n - kOsLate);
    if (v.osFill && ! (t.syncOn || t.o2Pm || t.o2Ring || t.o3Pm1))
    {
        for (int u = 0; u < unisonCur; ++u)
        {
            const double d = ago * now.incA * t.uRat[u] * t.driftMul[u]; double& p = u == 0 ? v.phase : v.uphase[u - 1]; p = WavetableSet::wrapped (p - d);
            v.mph[u] = WavetableSet::wrapped (v.mph[u] - d * pmRatio()); v.rph[u] = WavetableSet::wrapped (v.rph[u] - d * kRingRatios[std::min (3, std::max (0, target.ringRatio))]);
        }
        runExtras (v, t, inc, wtM, 0, n, 0, w, 0.0, none, zero, none, zero, dummyL, dummyR, 1.0f);
    }
    if (v.os2Fill && ! (t.o2Sync || t.o3Pm2))
    {
        for (int u = 0; u < unison2Cur; ++u) v.ph2[u] = WavetableSet::wrapped (v.ph2[u] - ago * std::min (0.49, now.incA * t.o2R * t.o2Drift * t.o2U[u]));
        Pairs mid[n]; float level[n], side[2][kControlPeriod][2]; runOscillator2 (v, t, inc, 0, n, 0, 0.0, none, zero, mid, level, side);
        for (int i = 0; i < n; ++i) for (int j = 0; j < 2; ++j) { const unsigned at = (w + 2u * (unsigned) i + (unsigned) j) & (unsigned) (kOsHist - 1); v.os2H[0][at] = t.o2Stereo ? side[0][i][j] : mid[i][j]; v.os2H[1][at] = side[1][i][j]; }
    }
    v.osFill = v.os2Fill = false;
}

void SynthEngine::sourceVoice (Voice& v, const Tick& tick, Stretch& s, const float* amp, const float* wtM, int a, int b, int tickPos) noexcept
{
    if (b <= a) return;
    constexpr int N = kControlPeriod; constexpr double kTurn = 6.283185307179586;
    const int U = unisonCur, U2 = unison2Cur; const bool stereo = tick.stereo, osOn = tick.osOn, o2Os = tick.o2Os;
    const WavetableSet &tables2 = *pinned2; float *oscL = s.io[0], *oscR = s.io[1];
    double inc[N]; for (int i = a; i < b; ++i) inc[i] = tick.incA + tick.incStep * (double) (tickPos + i);
    const unsigned osW0 = v.osW;                                  // write index of the oversampling histories at sample a, two steps per sample

    if (v.osFill || v.os2Fill) fillHistories (v, tick, wtM[a], osW0);

    // oscillator 3 first: it may modulate either of the others
    const bool fm1 = tick.fm[0].on, fm2 = tick.fm[1].on, ofmHere = fm1 || fm2; const double ph3At = v.ph3; ofm::Run run1, run2;
    float o3s[N][2], o3Lv[N]; const double o3To1 = tick.o3Pm1 ? 0.7 : 0.0, o3To2 = tick.o3Pm1 ? 0.0 : (tick.o3Pm2 ? 0.7 : 0.0);      // the same scale as oscillator 2: about +-0.5 cycles at level 1 with a sine
    if (tick.o3On && ! target.osc3Noise) runOscillator3 (v, tick, inc, a, b, tickPos, o3s, o3Lv);
    else if (tick.o3On)
        for (int i = a; i < b; ++i)
        {
            const float k = (float) (tickPos + i); o3Lv[i] = tick.o3L + tick.o3LS * k;
            v.rng3 = v.rng3 * 1664525u + 1013904223u; const float c = tick.o3A + tick.o3AS * k; v.lp3 += c * ((float) (int32_t) v.rng3 * (1.0f / 2147483648.0f) - v.lp3); v.lp3b += c * (v.lp3 - v.lp3b);
            const float x = v.lp3b * (tick.o3G + tick.o3GS * k); o3s[i][0] = osOn || o2Os ? 0.5f * (v.nz3 + x) : x; o3s[i][1] = v.nz3 = x;
            v.ph3 += std::min (0.49, inc[i] * (tick.o3R + tick.o3RS * (double) k)); v.ph3 -= std::floor (v.ph3);
        }

    if (ofmHere)
    {
        if (ofmHears (osOsc3) && ! target.osc3Noise) { double p = ph3At; for (int i = a; i < b; ++i) { const double d = std::min (0.49, inc[i] * (tick.o3R + tick.o3RS * (double) (tickPos + i))); ofmPhase[1][2 * (i - a)] = p; ofmPhase[1][2 * (i - a) + 1] = WavetableSet::wrapUp (p + 0.5 * d); p = WavetableSet::wrapUp (p + d); } }
        ofmSub = v.subPhase; if (fm2) hearOscFm (v, tick, 1, inc, a, b, tickPos, o3s, run2);
    }

    // oscillator 2: value(s) of each sample (two half-steps when the 2x path runs), so oscillator 1 can use them as modulator
    float o2s[N][2], o2Lv[N], o2side[2][N][2];
    if (tick.o2On && ! tick.o2Sync) runOscillator2 (v, tick, inc, a, b, tickPos, tick.o3Pm2 ? o3To2 : 0.0, o3s, o3Lv, o2s, o2Lv, o2side, fm2 ? &run2 : nullptr);
    else if (tick.o2On)
    {
        double to2[kMaxUnison2][2 * N]; if (fm2) for (int u = 0; u < U2; ++u) { double turn[2 * N]; for (int j = 0; j < 2 * (b - a); ++j) { const int i = a + j / 2; turn[j] = 0.5 * std::min (0.49, inc[i] * (tick.o2R + tick.o2RS * (double) (tickPos + i)) * tick.o2Drift * tick.o2U[u]); } const double* to = run2.of (u, turn); std::copy (to, to + 2 * (b - a), to2[u]); }
        const bool gain2 = run2.gain();
        shaper::Run bend; if (tick.sh2.on) { double inc2[N]; for (int i = a; i < b; ++i) inc2[i - a] = inc[i] * (tick.o2R + tick.o2RS * (double) (tickPos + i)) * tick.o2Drift; bend.prepare (tick.sh2, inc2, tickPos + a, b - a); }
        double master = v.phase;                                  // the master of the sync is the first oscillator 1: its phase, one step ahead of its own turn below
        for (int i = a; i < b; ++i)
        {
            const float k = (float) (tickPos + i);
            o2Lv[i] = tick.o2L + tick.o2LS * k; const float ps = tick.o2P + tick.o2PS * k; const double w = (double) (tick.o2W + tick.o2WS * k);
            float sum[2] { 0.0f, 0.0f }, sumL[2] { 0.0f, 0.0f }, sumR[2] { 0.0f, 0.0f };
            auto plain = [&] (double q) noexcept
            {
                q -= std::floor (q);
                const float x = tables2.readMorphMip (q, ps, tick.mip2);
                if (! target.osc2Pulse) return x;
                q += w; if (q >= 1.0) q -= 1.0;
                return kPulseGain * (x - tables2.readMorphMip (q, ps, tick.mip2));
            };
            const float r2 = tick.rip2.a + tick.rip2.s * k, r2g = tick.rip2.g + tick.rip2.gs * k; const double r2p = tick.rip2.ph + tick.rip2.phS * (double) k;
            double shift = 0.0; int at2 = 0;
            auto shape = [&] (double q) noexcept
            {
                q += shift;
                if (tick.sh2.on && ! target.osc2Pulse)
                    return shaper::bendOne (bend, at2, q - std::floor (q), [&] (double z, int track) noexcept
                    {
                        if (! tick.ripOn) return tables2.readMorphMip (z, ps, tick.shMip2[track]);
                        z -= r2p; z -= std::floor (z); double y = z + WavetableSet::kRippleShift; if (y >= 1.0) y -= 1.0; return r2g * tables2.readMorphMip (z, ps, tick.shMip2[track]) + r2 * tables2.readMorphMip (y, ps, tick.shMip2[track]);
                    });
                if (! tick.ripOn) return plain (q); q -= r2p; return r2g * plain (q) + r2 * plain (q + WavetableSet::kRippleShift); };
            const int steps = o2Os || (osOn && (tick.o2Pm || tick.o2Ring)) ? 2 : 1;
            for (int u2 = 0; u2 < U2; ++u2)
            {
                const double d2 = std::min (0.49, inc[i] * (tick.o2R + tick.o2RS * (double) k) * tick.o2Drift * tick.o2U[u2]), h = d2 / steps; double& p2 = v.ph2[u2]; float& step2 = v.sdel2[u2];
                double pm = master; const double hm = inc[i] * tick.uRat[0] * tick.driftMul[0] / steps;
                for (int s2 = 0; s2 < steps; ++s2)
                {
                    shift = tick.o3Pm2 ? o3To2 * (double) o3Lv[i] * (double) o3s[i][s2] : 0.0; at2 = 2 * (i - a) + s2;
                    const double h2 = fm2 && ! gain2 ? h * (1.0 + to2[u2][at2]) : h; if (ofmOn && u2 == 0) { ofmPhase[0][at2] = p2; if (steps == 1) ofmPhase[0][at2 + 1] = WavetableSet::wrapUp (p2 + 0.5 * h); }
                    float o = shape (p2);
                    bool wrap = false; double after = 0.0; const double note = pm;      // the phase of the note
                    if (tick.o2Sync)
                    {
                        const double left = 1.0 - pm;                                             // master phase until its wrap
                        if (left <= hm)                                                           // wraps within this step: step = value at the reset - value without it, both at the wrap
                        {
                            const double f = left / hm;
                            step2 = shape (0.0) - shape (p2 + f * h2); o += 0.5f * step2 * polyBlep (pm, hm);
                            wrap = true; after = (1.0 - f) * h2; after -= std::floor (after);
                        }
                        else if (pm < hm) o += 0.5f * step2 * polyBlep (pm, hm);
                        pm += hm; pm -= std::floor (pm);
                    }
                    if (tick.sh2.on) o = shaper::formOne (bend, at2, v.shMem2[u2], o);
                    if (tick.sh2.fund) fundRun (tick.sh2, v.shMem2[u2].fund, &note, &hm, 1, tickPos + i, 2, &o);
                    if (gain2) o *= (float) to2[u2][at2];
                    const float w2 = tick.w2.at (u2, tickPos + i); if (U2 == 1) sum[s2] = o; else sum[s2] += w2 * o;
                    if (tick.o2Stereo) { sumL[s2] += w2 * o * left2Of (u2, tickPos + i); sumR[s2] += w2 * o * right2Of (u2, tickPos + i); }
                    if (wrap) p2 = after; else { p2 += h2; p2 -= std::floor (p2); }
                }
            }
            if (steps == 1) sum[1] = sum[0];
            for (int j = 0; j < 2; ++j) { o2s[i][j] = sum[j]; o2side[0][i][j] = sumL[j]; o2side[1][i][j] = sumR[j]; }
            if (tick.o2Sync) stepMaster (master, inc[i] * tick.uRat[0] * tick.driftMul[0], osOn);
        }
    }

    if (fm1) hearOscFm (v, tick, 0, inc, a, b, tickPos, o3s, run1);
    if (ofmHere && ! tick.subOn && ofmHears (osSub)) { const double r = subRatioNow(); for (int i = a; i < b; ++i) v.subPhase = WavetableSet::wrapUp (v.subPhase + std::min (0.45, inc[i] * r)); }      // a sub that is not heard goes on for those who hear it here

    // oscillator 1 with its unison
    const bool extras = fm1 || tick.loopOn || tick.sh1.on || tick.warpOn || tick.pmOn || tick.syncOn || tick.ringOn || tick.o2Pm || tick.o2Ring || tick.o3Pm1;   // osOn (2x oversampling) is only ever true while extras is
    const float uniGain = U > 1 ? 1.0f / std::sqrt ((float) U) : 1.0f;                                    // equal-power sum of N oscillators
    if (! extras) runOscillators (v, tick, inc + a, wtM + a, oscL + a, oscR + a, b - a, tickPos + a, uniGain);
    else if (! tick.syncOn && ! tick.loopOn) runExtras (v, tick, inc, wtM, a, b, tickPos, osW0, o3To1, o2s, o2Lv, o3s, o3Lv, oscL, oscR, uniGain, fm1 ? &run1 : nullptr);
    else
    {
        double to1[kMaxUnison][2 * N]; const bool gain1 = run1.gain(), turn1 = fm1 && ! gain1; if (fm1) for (int u = 0; u < U; ++u) { double turn[2 * N]; for (int j = 0; j < 2 * (b - a); ++j) turn[j] = 0.5 * inc[a + j / 2] * tick.uRat[u] * tick.driftMul[u]; const double* to = run1.of (u, turn); std::copy (to, to + 2 * (b - a), to1[u]); }
        const bool beside = fm1 && ! tick.syncOn && ! gain1; double *dev = ofmVoices[(size_t) indexOf (v)].osc[0].dev, *fmWas = ofmVoices[(size_t) indexOf (v)].osc[0].was; double back = 0.0;      // back: what comes from filter 1, in cycles
        const double pmRatioV = pmRatio(), ringRatioV = kRingRatios[std::min (3, std::max (0, target.ringRatio))];
        const double warpW = 0.5 - 0.45 * (double) tick.warpE; shaper::Run bend; int step = 0; if (tick.sh1.on) bend.prepare (tick.sh1, inc + a, tickPos + a, b - a, fm1 ? tick.fm[0].top : 1.0);
        for (int i = a; i < b; ++i)
        {
            const float wt = wtBase + wtStep * (float) (tickPos + i), share = morphAt (tick, tickPos + i);   // chunk-independent
            const float rip = tick.rip1.a + tick.rip1.s * (float) (tickPos + i), ripG = tick.rip1.g + tick.rip1.gs * (float) (tickPos + i);
            const double ripPh = tick.rip1.ph + tick.rip1.phS * (double) (tickPos + i), o2Phi = tick.o2Pm ? 0.7 * (double) o2Lv[i] : 0.0;      // phase modulation: about +-0.5 cycles at level 1 with a sine
            auto tone = [&] (double q, int u) noexcept
            {
                if (tick.sh1.on)
                    return shaper::bendOne (bend, step, q, [&] (double z, int track) noexcept
                    {
                        const float ps = wt + tick.wtOff[u] + wtM[i]; const auto mip = tick.shMip1[u][track]; if (! tick.ripOn) return readBoth (z, ps, mip, share);
                        z -= ripPh; z -= std::floor (z); double y = z + WavetableSet::kRippleShift; if (y >= 1.0) y -= 1.0; return ripG * readBoth (z, ps, mip, share) + rip * readBoth (y, ps, mip, share);
                    });
                if (tick.ripOn) { q -= ripPh; q -= std::floor (q); }
                const float ps = wt + tick.wtOff[u] + wtM[i], x = readBoth (q, ps, tick.mip[u], share); if (! tick.ripOn) return x;
                q += WavetableSet::kRippleShift; if (q >= 1.0) q -= 1.0;
                return ripG * x + rip * readBoth (q, ps, tick.mip[u], share);
            };
            // one oscillator with the Paket 2 extras: p = master phase (advanced by the caller), dI = its increment
            auto readExtras = [&] (int u, double p, double dI, int half) noexcept
            {
                const double sp = tick.syncOn ? v.sph[u] - std::floor (v.sph[u]) : p, sync = turn1 ? (double) tick.syncV * (1.0 + to1[u][2 * (i - a) + half]) : (double) tick.syncV;
                double rp = sp; step = 2 * (i - a) + half; if (beside) rp = WavetableSet::wrapped (rp + dev[u]); if (tick.loopOn) rp = WavetableSet::wrapped (rp + back);
                if (tick.warpOn) rp = rp < warpW ? 0.5 * rp / warpW : 0.5 + 0.5 * (rp - warpW) / (1.0 - warpW);
                if (tick.pmOn)   { rp += 0.5 * (double) (tick.pmE + tick.pmES * (float) (tickPos + i)) * std::sin (kTurn * v.mph[u]); rp -= std::floor (rp); }
                if (tick.o2Pm)   { rp += o2Phi * (double) o2s[i][half]; rp -= std::floor (rp); }
                if (tick.o3Pm1)  { rp += o3To1 * (double) o3Lv[i] * (double) o3s[i][half]; rp -= std::floor (rp); }
                float val = tone (rp, u);
                auto edge = [&]() noexcept                                // sync: the step at the wrap of the master, band-limited
                {
                    if (! tick.syncOn) return;
                    if (p + dI >= 1.0)                                    // wrap ahead: slave restarts; step = (value after) - (value without reset)
                    {
                        auto at = [&] (double q) { q += back; q -= std::floor (q); if (tick.warpOn) q = q < warpW ? 0.5 * q / warpW : 0.5 + 0.5 * (q - warpW) / (1.0 - warpW); return tone (q, u); };
                        v.sdel[u] = at (0.0) - at (v.sph[u] + (turn1 ? (double) tick.syncV * ofm::beforeWrap (1.0 + to1[u][2 * (i - a) + half], 1.0 + fmWas[u], 1.0 - p, dI) : (1.0 - p) * sync));   // limit values AT the reset instant (slave phase 0 vs. the unreset slave at wrap), not mid-flank at the end of the sample (Neon review 1.A.4)
                        val += 0.5f * v.sdel[u] * polyBlep (p, dI);
                    }
                    else if (p < dI) val += 0.5f * v.sdel[u] * polyBlep (p, dI);
                };
                if (tick.sh1.on) { edge(); val = shaper::formOne (bend, step, v.shMem1[u], val); if (tick.sh1.fund) fundRun (tick.sh1, v.shMem1[u].fund, &p, &dI, 1, tickPos + i, 2, &val); }      // the shapers take the wave with its edges, ring comes behind them
                if (tick.ringOn) { const float rm = (float) std::sin (kTurn * v.rph[u]); val = val * (1.0f - ringCur) + ringCur * 1.4142f * val * rm; }
                if (tick.o2Ring) val = val * (1.0f - o2Lv[i]) + o2Lv[i] * 2.0f * val * o2s[i][half];   // both at rms 0.5: the product is made up to the same level
                if (! tick.sh1.on) edge();
                if (gain1) val *= (float) to1[u][2 * (i - a) + half];
                return val;
            };
            auto advance = [&] (int u, double& ph, double d, int half) noexcept      // all phases of one oscillator by one step
            {
                const double pOld = ph; ph += d; ph -= std::floor (ph);    // stays in [0,1) even for inc >= 1
                if (! extras) return;
                if (beside) dev[u] = ofm::moved (dev[u], d * to1[u][2 * (i - a) + half]);
                if (tick.syncOn) { const double sync = turn1 ? (double) tick.syncV * (1.0 + to1[u][2 * (i - a) + half]) : (double) tick.syncV; if (ph < pOld) v.sph[u] = turn1 ? (double) tick.syncV * ofm::behindWrap (1.0 + to1[u][2 * (i - a) + half], 1.0 + fmWas[u], 1.0 - pOld, d) : ph * sync; else v.sph[u] += d * sync; v.sph[u] -= std::floor (v.sph[u]); if (turn1) fmWas[u] = to1[u][2 * (i - a) + half]; }
                if (tick.pmOn) { v.mph[u] += d * pmRatioV; v.mph[u] -= std::floor (v.mph[u]); }
                if (tick.ringOn) { v.rph[u] += d * ringRatioV; v.rph[u] -= std::floor (v.rph[u]); }
            };
            float sumL = 0.0f, sumR = 0.0f;
            if (tick.loopOn)      // all copies one half sample, then the filter, then the next half
            {
                ofm::Loop& loop = ofmVoices[(size_t) indexOf (v)].loop; if (loop.fresh) { loop.reset(); loop.fresh = false; loop.state.reset (v.seed); loopCorner (v, loop.now); loop.was = loop.now; }
                const float k = (float) (tickPos + i), level = tick.o1Scaled ? tick.o1L + tick.o1LS * k : 1.0f; const bool with2 = tick.o2On && ! tick.o2Pm && ! tick.o2Ring, with3 = tick.o3On && target.osc3Route == 0; float x[kMaxUnison][2];
                auto bus1 = [&] (int src) noexcept { const float a0 = busPrev.g[src][btFirst], b0 = busNow.g[src][btFirst]; return a0 + (b0 - a0) * (k * (1.0f / (float) kControlPeriod)); };
                const float w1 = busOn ? bus1 (bsO1) : 1.0f, w2 = busOn ? bus1 (bsO2) : 1.0f, w3 = busOn ? bus1 (bsO3) : 1.0f;
                for (int half = 0; half < 2; ++half)
                {
                    back = 0.5 * (double) (tick.loopA + tick.loopS * k) * loop.back ((double) k + 0.5 * half); float sum = 0.0f;
                    for (int u = 0; u < U; ++u) { double& ph = u == 0 ? v.phase : v.uphase[u - 1]; const double h = 0.5 * inc[i] * tick.uRat[u] * tick.driftMul[u]; x[u][half] = tick.mute[u] ? 0.0f : readExtras (u, ph, h, half); advance (u, ph, h, half); sum += x[u][half] * tick.w1.at (u, tickPos + i); }
                    const float in1 = sum * uniGain * level, in2 = with2 ? o2s[i][half] * o2Lv[i] : 0.0f, in3 = with3 ? o3s[i][half] * o3Lv[i] : 0.0f;
                    loop.hear (loopKind, loopMode, loopComb (indexOf (v)), loopMask, 2.0 * sr, (double) (busOn ? w1 * in1 + w2 * in2 + w3 * in3 : in1 + in2 + in3), (double) k + 0.5 * half);
                }
                for (int u = 0; u < U; ++u) { if (tick.mute[u]) continue; const float o = decimate (v.osH[u], osW0 + 2u * (unsigned) (i - a), x[u][0], x[u][1]) * tick.w1.at (u, tickPos + i); if (stereo) { sumL += o * leftOf (u, tickPos + i); sumR += o * rightOf (u, tickPos + i); } else sumL += o; }
            }
            else for (int u = 0; u < U; ++u)
            {
                double& ph = u == 0 ? v.phase : v.uphase[u - 1]; const double d = inc[i] * tick.uRat[u] * tick.driftMul[u]; const bool read = ! tick.mute[u]; float o = 0.0f;
                if (osOn)                                         // 2x oversampled: two sub-samples at half the increment (all extras phases advance with it), then the half-band decimator
                {
                    const double h = 0.5 * d; float x[2] { 0.0f, 0.0f };
                    for (int half = 0; half < 2; ++half) { if (read) x[half] = readExtras (u, ph, h, half); advance (u, ph, h, half); }
                    if (read) o = decimate (v.osH[u], osW0 + 2u * (unsigned) (i - a), x[0], x[1]);
                }
                else { if (read) o = extras ? readExtras (u, ph, d, 0) : tone (ph, u); advance (u, ph, d, 0); }
                if (! read) continue;
                o *= tick.w1.at (u, tickPos + i);
                if (stereo) { sumL += o * leftOf (u, tickPos + i); sumR += o * rightOf (u, tickPos + i); } else sumL += o;
            }
            if (U > 1) { sumL *= uniGain; sumR *= uniGain; }
            oscL[i] = sumL; oscR[i] = sumR;
        }
    }

    if (fmOn)
    {
        const int at = indexOf (v); std::fill (fmIn[at] + a, fmIn[at] + b, 0.0f); double& p = fmVoices[(size_t) at].phase;
        if (fmHears (fsSine)) hearFm (v, fsSine, a, b, tickPos, [&] (int i) { const float x = (float) std::sin (kTurn * p); p += std::min (0.49, inc[i] * (tick.fmR + tick.fmRS * (double) (tickPos + i))); p -= std::floor (p); return x; });
        if (fmHears (fsOsc1)) hearFm (v, fsOsc1, a, b, tickPos, [&] (int i) { return kFmPeak * (stereo ? 0.5f * (oscL[i] + oscR[i]) : oscL[i]); });
        if (fmHears (fsOsc2)) hearFm (v, fsOsc2, a, b, tickPos, [&] (int i) { return 0.5f * kFmPeak * (o2s[i][0] + o2s[i][1]); });
        if (fmHears (fsOsc3)) hearFm (v, fsOsc3, a, b, tickPos, [&] (int i) { return kFmPeak * o3s[i][0]; });
    }
    if (tick.o1Scaled) for (int i = a; i < b; ++i) { const float g = tick.o1L + tick.o1LS * (float) (tickPos + i); oscL[i] *= g; oscR[i] *= g; }
    float own2[2][N], own3[2][N]; const bool mix3 = tick.o3On && target.osc3Route == 0;      // ways: oscillators 2 and 3 on their own
    if (busOn) for (int i = a; i < b; ++i) { own2[0][i] = own2[1][i] = 0.0f; own3[0][i] = own3[1][i] = mix3 ? o3s[i][0] * o3Lv[i] : 0.0f; }
    else if (mix3) for (int i = a; i < b; ++i) { oscL[i] += o3s[i][0] * o3Lv[i]; if (stereo) oscR[i] += o3s[i][0] * o3Lv[i]; }      // in front of the width stage, so it takes part in the image of oscillator 1
    if (tick.widthOn)                                             // side = all-pass of the middle (the mono sum keeps its spectrum), then oscillator 1 turns to one side
        for (int i = a; i < b; ++i)
        {
            const Image &img = tick.img, &imgS = tick.imgS; const float tk = (float) (tickPos + i);
            double x = 0.5 * ((double) oscL[i] + (double) oscR[i]);
            for (int j = 0; j < 3; ++j) { const double y = tick.apA[j] * (x - v.apY[j]) + v.apX[j]; v.apX[j] = x; v.apY[j] = y; x = y; }
            const float sd = (float) x * (img.k + imgS.k * tk), n = img.n + imgS.n * tk, l = oscL[i] * n + sd, r = oscR[i] * n - sd, c = img.c1 + imgS.c1 * tk, s1 = img.s1 + imgS.s1 * tk;
            oscL[i] = c * l + s1 * r; oscR[i] = c * r - s1 * l;
        }
    if (tick.widthOn && busOn)                                    // the same for oscillator 3, which has a way of its own
    {
        WayState& w = wayStates[(size_t) indexOf (v)];
        for (int i = a; i < b; ++i)
        {
            const Image &img = tick.img, &imgS = tick.imgS; const float tk = (float) (tickPos + i); double x = (double) own3[0][i];
            for (int j = 0; j < 3; ++j) { const double y = tick.apA[j] * (x - w.apY[j]) + w.apX[j]; w.apX[j] = x; w.apY[j] = y; x = y; }
            const float sd = (float) x * (img.k + imgS.k * tk), n = img.n + imgS.n * tk, l = own3[0][i] * n + sd, r = own3[1][i] * n - sd, c = img.c1 + imgS.c1 * tk, s1 = img.s1 + imgS.s1 * tk;
            own3[0][i] = c * l + s1 * r; own3[1][i] = c * r - s1 * l;
        }
    }
    auto mix2 = [&] (auto apart)                                  // mix (with or without sync): after the unison sum of oscillator 1, its level does not depend on the number of oscillators. apart: the sources stay on their own
    {
        for (int i = a; i < b; ++i)
        {
            const float tk = (float) (tickPos + i); const unsigned w = osW0 + 2u * (unsigned) (i - a);
            auto half = [&] (int ch, const float* in) noexcept { return o2Os ? decimate (v.os2H[ch], w, in[0], in[1]) : in[0]; };
            float oL = half (0, tick.o2Stereo ? o2side[0][i] : o2s[i]), oR = tick.o2Stereo ? half (1, o2side[1][i]) : oL;
            if (tick.widthOn) { const float c = tick.img.c2 + tick.imgS.c2 * tk, s2 = tick.img.s2 + tick.imgS.s2 * tk, l = c * oL - s2 * oR; oR = c * oR + s2 * oL; oL = l; }
            if (tick.ripOn) { const float g = tick.bal1 + tick.bal1S * tk; oscL[i] *= g; oscR[i] *= g; if constexpr (decltype (apart)::value) { own3[0][i] *= g; own3[1][i] *= g; } }
            if constexpr (decltype (apart)::value) { own2[0][i] = oL * o2Lv[i]; own2[1][i] = oR * o2Lv[i]; }
            else { oscL[i] += oL * o2Lv[i]; if (stereo) oscR[i] += oR * o2Lv[i]; }
        }
    };
    if (tick.o2On && ! tick.o2Pm && ! tick.o2Ring) { if (busOn) mix2 (std::true_type()); else mix2 (std::false_type()); }
    if (osOn || o2Os) v.osW = osW0 + 2u * (unsigned) (b - a);

    float velS[N], velG[N], gain[N]; const float velAmp = target.velAmp;
    for (int i = a; i < b; ++i)
    {
        v.velSmooth += (v.velocity - v.velSmooth) * velCoef; velS[i] = v.velSmooth;
        velG[i] = velAmp >= 1.0f ? v.velSmooth : 1.0f - velAmp * (1.0f - v.velSmooth);
        gain[i] = tick.ampA + tick.ampStep * (float) (tickPos + i); s.vg[i] = amp[i] * velG[i] * kVoiceGain * tick.resGain * gain[i];
    }
    if (tick.compOn) for (int i = a; i < b; ++i) s.vg[i] *= tick.compV + tick.compVS * (float) (tickPos + i);

    if (busOn) { sendSources (v, tick, s, amp, velS, velG, gain, inc, own2, own3, a, b, tickPos); if (subSlot.on()) subVoice<true> (v, tick, s, amp, velG, inc, a, b, tickPos); else subVoice<false> (v, tick, s, amp, velG, inc, a, b, tickPos); return; }

    if (tick.spcOn)                                               // second engine: beside oscillator 1, or behind the filters
    {
        const bool post = target.spc.post; spec::Voice& player = spcVoices[(size_t) indexOf (v)]; spec::Settings set = tick.spcSet;
        if (post && ! s.hasSpec) { s.hasSpec = true; for (auto& c : s.spec) for (auto& x : c) x = 0.0f; }
        for (int i = a; i < b; ++i)
        {
            float spL = 0.0f, spR = 0.0f;
            set.hz = (float) (inc[i] * tick.spcRatio);            // read when the player starts its next stretch of 64 samples
            player.next (pinnedA, pinnedB, set, spcBank, sr, spL, spR);
            const float g = tick.sL0 + tick.sLS * (float) (tickPos + i); spL *= g; spR *= g;
            if (! stereo) spL = 0.5f * (spL + spR);
            if (! post) { oscL[i] += spL; oscR[i] += spR; }
            else { const float h = amp[i] * velG[i] * kVoiceGain * gain[i]; s.spec[0][i] = spL * h; s.spec[1][i] = spR * h; }
        }
    }
    if (tick.kornOn) { float kl[N], kr[N]; kornVoice (v, tick, kl, kr, a, b, tickPos); for (int i = a; i < b; ++i) { oscL[i] += kl[i]; oscR[i] += kr[i]; } }

    const float satAmt = std::min (1.0f, std::max (0.0f, preSatCur));
    if (satAmt > 1.0e-5f)                                         // saturation of the oscillator sum, before noise and click
    {
        const double satG = 1.0 + 3.0 * (double) satAmt, satNorm = 1.0 / std::sqrt (satG), satDc = tick.satBias != 0.0 ? Filter2::fastTanh (tick.satBias) : 0.0; const float satMix = std::min (1.0f, satAmt * 10.0f);
        for (int ch = 0; ch < (stereo ? 2 : 1); ++ch)
            for (int i = a; i < b; ++i)
            {
                const float x = s.io[ch][i]; const double u = satG * (double) x + tick.satBias, F = Filter2::fastTanhInt (u), du = u - v.satX[ch];
                const double y = (target.preSatAdaa && std::abs (du) > 1.0e-5) ? (F - v.satF[ch]) / du : Filter2::fastTanh (target.preSatAdaa ? 0.5 * (u + v.satX[ch]) : u);
                v.satX[ch] = u; v.satF[ch] = F;
                s.io[ch][i] = x + satMix * ((float) ((y - satDc) * satNorm) - x);
            }
    }
    auto noiseLvl = [&tick, tickPos] (int i) { return tick.nzL + tick.nzS * (float) (tickPos + i); };      // knob and matrix target; without a route nothing is added
    if (tick.nzOn)
    {
        if (! target.noisePost)                                   // continuous noise, mixed in before the filters
            for (int i = a; i < b; ++i) { oscL[i] += noiseSample (v, 0) * noiseLvl (i); if (stereo) oscR[i] += noiseSample (v, 1) * noiseLvl (i); }
        else                                                      // behind the filters, level and amp envelope through the same voice gain
        {
            s.hasNoise = true;
            for (int i = a; i < b; ++i) { s.noise[0][i] = noiseSample (v, 0) * noiseLvl (i) * s.vg[i]; s.noise[1][i] = stereo ? noiseSample (v, 1) * noiseLvl (i) * s.vg[i] : 0.0f; }
        }
    }
    const int clickSamples = std::max (1, (int) (0.001 * (double) std::max (5.0f, std::min (25.0f, target.clickMs)) * sr));   // burst length = clickMs; it decays by 60 dB over that time
    if (tick.clickV > 1.0e-4f && v.clickAge < clickSamples)
    {
        const bool pre = target.clickPre;                         // in front of the filters level and amp envelope come with the voice gain; behind them it is shaped by the velocity only
        if (! pre && ! s.hasClick) { s.hasClick = true; for (auto& x : s.click) x = 0.0f; }
        for (int i = a; i < b && v.clickAge < clickSamples; ++i, ++v.clickAge)
        {
            const float nz = clickNoise (v), fade = std::exp (-6.9078f * (float) v.clickAge / (float) clickSamples);
            if (pre) { const float cx = nz * tick.clickV * fade; oscL[i] += cx; if (stereo) oscR[i] += cx; }
            else s.click[i] = nz * tick.clickV * kVoiceGain * velS[i] * fade;
        }
    }
    if (subSlot.on()) subVoice<true> (v, tick, s, amp, velG, inc, a, b, tickPos); else subVoice<false> (v, tick, s, amp, velG, inc, a, b, tickPos);
}

float SynthEngine::subShape (int kind, double ph, double dt) noexcept
{
    auto turned = [ph] (double by) { const double x = ph + by; return x - std::floor (x); };
    switch (kind)
    {
        case skTriangle: { const double x = turned (0.25); double y = 1.0 - 4.0 * std::abs (x - 0.5);      // corners at a quarter and three quarters, rounded by the integral of the step
                           auto corner = [dt] (double t) { if (t < dt) { const double z = 1.0 - t / dt; return z * z * z / 6.0; } if (t > 1.0 - dt) { const double z = 1.0 - (1.0 - t) / dt; return z * z * z / 6.0; } return 0.0; };
                           y += 8.0 * dt * (corner (x) - corner (x < 0.5 ? x + 0.5 : x - 0.5)); return (float) (1.2247449 * y); }
        case skSoftSquare: return 0.83160f * std::tanh (2.5f * (float) std::sin (6.283185307179586 * ph));
        case skSaw: return 1.2247449f * ((float) (1.0 - 2.0 * ph) + smoothEdge (ph, dt));
        default: { const double x = turned (-0.125); return 0.8164966f * ((x < 0.25 ? 1.5f : -0.5f) + smoothEdge (x, dt) - smoothEdge (turned (-0.375), dt)); }      // a quarter wide, without its offset
    }
}

void SynthEngine::sendSources (Voice& v, const Tick& tick, Stretch& s, const float* amp, const float* velS, const float* velG, const float* gain, const double* inc, const float (*own2)[kControlPeriod], const float (*own3)[kControlPeriod], int a, int b, int tickPos) noexcept
{
    const int channels = tick.stereo ? 2 : 1; WayState& w = wayStates[(size_t) indexOf (v)]; float past[2][kControlPeriod], own[kControlPeriod]; for (int i = a; i < b; ++i) own[i] = amp[i] * velG[i] * kVoiceGain * gain[i];      // the level of the voice without what belongs to its filters
    auto part = [this, tickPos] (int source, int to, int i) { return across (busPrev, busNow, source, to, tickPos + i); };
    for (int ch = 0; ch < channels; ++ch)
        for (int i = a; i < b; ++i)
        {
            const float x1 = s.io[ch][i], x2 = own2[ch][i], x3 = own3[ch][i];
            if (sendOn) for (int w2 = 0; w2 < 2; ++w2) s.toWay[w2][ch][i] = own[i] * (x1 * sent (w2, wsO1, tickPos + i) + x2 * sent (w2, wsO2, tickPos + i) + x3 * sent (w2, wsO3, tickPos + i));
            s.io[ch][i] = x1 * part (bsO1, btFirst, i) + x2 * part (bsO2, btFirst, i) + x3 * part (bsO3, btFirst, i);
            s.only2[ch][i] = only2On ? x1 * part (bsO1, btSecond, i) + x2 * part (bsO2, btSecond, i) + x3 * part (bsO3, btSecond, i) : 0.0f;
            past[ch][i] = x1 * part (bsO1, btPast, i) + x2 * part (bsO2, btPast, i) + x3 * part (bsO3, btPast, i);
        }
    if (tick.spcOn)
    {
        spec::Voice& player = spcVoices[(size_t) indexOf (v)]; spec::Settings set = tick.spcSet; if (! s.hasSpec) { s.hasSpec = true; for (auto& c : s.spec) for (auto& x : c) x = 0.0f; }
        for (int i = a; i < b; ++i)
        {
            float x[2] { 0.0f, 0.0f }; set.hz = (float) (inc[i] * tick.spcRatio); player.next (pinnedA, pinnedB, set, spcBank, sr, x[0], x[1]);
            const float g = tick.sL0 + tick.sLS * (float) (tickPos + i), h = amp[i] * velG[i] * kVoiceGain * gain[i]; x[0] *= g; x[1] *= g; if (! tick.stereo) x[0] = 0.5f * (x[0] + x[1]);
            if (sendOn) for (int w2 = 0; w2 < 2; ++w2) for (int ch = 0; ch < channels; ++ch) s.toWay[w2][ch][i] += h * x[ch] * sent (w2, wsSpc, tickPos + i);
            for (int ch = 0; ch < channels; ++ch) { s.io[ch][i] += x[ch] * part (bsSpc, btFirst, i); if (only2On) s.only2[ch][i] += x[ch] * part (bsSpc, btSecond, i); }
            s.spec[0][i] = x[0] * h * part (bsSpc, btPast, i); s.spec[1][i] = x[1] * h * part (bsSpc, btPast, i);
        }
    }
    if (tick.kornOn)      // past the filters it goes the way of the samples
    {
        float x[2][kControlPeriod]; kornVoice (v, tick, x[0], x[1], a, b, tickPos); if (! s.hasSpec) { s.hasSpec = true; for (auto& c : s.spec) for (auto& y : c) y = 0.0f; }
        for (int i = a; i < b; ++i)
        {
            const float h = amp[i] * velG[i] * kVoiceGain * gain[i]; for (int ch = 0; ch < channels; ++ch) { if (sendOn) for (int w2 = 0; w2 < 2; ++w2) s.toWay[w2][ch][i] += h * x[ch][i] * sent (w2, wsKorn, tickPos + i); s.io[ch][i] += x[ch][i] * part (bsKorn, btFirst, i); if (only2On) s.only2[ch][i] += x[ch][i] * part (bsKorn, btSecond, i); }
            s.spec[0][i] += x[0][i] * h * part (bsKorn, btPast, i); s.spec[1][i] += x[1][i] * h * part (bsKorn, btPast, i);
        }
    }
    const float satAmt = std::min (1.0f, std::max (0.0f, preSatCur));
    if (satAmt > 1.0e-5f)
        for (int ch = 0; ch < channels; ++ch) { saturate (tick, satAmt, s.io[ch], v.satX[ch], v.satF[ch], a, b); if (only2On) saturate (tick, satAmt, s.only2[ch], w.satX[ch], w.satF[ch], a, b); }
    auto noiseLvl = [&tick, tickPos] (int i) { return tick.nzL + tick.nzS * (float) (tickPos + i); };      // knob and matrix target; without a route nothing is added
    if (tick.nzOn)
        for (int i = a; i < b; ++i)                               // both sides draw from one generator: sample by sample
            for (int ch = 0; ch < channels; ++ch) { const float x = noiseSample (v, ch) * noiseLvl (i); if (sendOn) for (int w2 = 0; w2 < 2; ++w2) s.toWay[w2][ch][i] += own[i] * x * sent (w2, wsNoise, tickPos + i); s.io[ch][i] += x * part (bsNoise, btFirst, i); if (only2On) s.only2[ch][i] += x * part (bsNoise, btSecond, i); past[ch][i] += x * part (bsNoise, btPast, i); }
    const int clickSamples = std::max (1, (int) (0.001 * (double) std::max (5.0f, std::min (25.0f, target.clickMs)) * sr));
    if (tick.clickV > 1.0e-4f && v.clickAge < clickSamples)       // as before: in front of whatever filters the way "both" meets, or behind them
    {
        if (! target.clickPre && ! s.hasClick) { s.hasClick = true; for (auto& x : s.click) x = 0.0f; }
        for (int i = a; i < b && v.clickAge < clickSamples; ++i, ++v.clickAge)
        {
            const float x = clickNoise (v) * tick.clickV * std::exp (-6.9078f * (float) v.clickAge / (float) clickSamples);
            if (target.clickPre) for (int ch = 0; ch < channels; ++ch) { s.io[ch][i] += x * part (bsClick, btFirst, i); if (only2On) s.only2[ch][i] += x * part (bsClick, btSecond, i); }
            else s.click[i] = x * kVoiceGain * velS[i];
        }
    }
    if (sendOn && ! tick.stereo) for (auto& w2 : s.toWay) std::copy (w2[0] + a, w2[0] + b, w2[1] + a);
    s.hasNoise = true; for (int i = a; i < b; ++i) { s.noise[0][i] = past[0][i] * s.vg[i]; s.noise[1][i] = tick.stereo ? past[1][i] * s.vg[i] : 0.0f; }
}

void SynthEngine::runOscillator3 (Voice& v, const Tick& tick, const double* inc, int a, int b, int tickPos, Pairs* o3s, float* o3Lv) noexcept
{
    constexpr int N = WavetableSet::kRun; const int n = b - a; const bool both = tick.o3Pm1 || tick.o3Pm2; double q0[N], q1[N], ph = v.ph3; float ps[N] {}, x0[N], x1[N];
    for (int i = 0; i < n; ++i)
    {
        const float k = (float) (tickPos + a + i); o3Lv[a + i] = tick.o3L + tick.o3LS * k; ps[i] = tick.o3P + tick.o3PS * k;
        const double d = std::min (0.49, inc[a + i] * (tick.o3R + tick.o3RS * (double) k)); q0[i] = ph; q1[i] = WavetableSet::wrapUp (ph + 0.5 * d); ph = WavetableSet::wrapUp (ph + d);
    }
    v.ph3 = ph; WavetableSet::Places at; WavetableSet::Frames frames; pinned3->framesOf (ps, n, frames);
    WavetableSet::placesOf (q0, n, at); pinned3->readRun (at, frames, n, tick.mip3, false, x0);
    if (both) { WavetableSet::placesOf (q1, n, at); pinned3->readRun (at, frames, n, tick.mip3, false, x1); }
    for (int i = 0; i < n; ++i) { o3s[a + i][0] = x0[i]; o3s[a + i][1] = both ? x1[i] : x0[i]; }
}

void SynthEngine::runOscillator2 (Voice& v, const Tick& tick, const double* inc, int a, int b, int tickPos, double o3To2, const Pairs* o3s, const float* o3Lv, Pairs* o2s, float* o2Lv, float (*o2side)[kControlPeriod][2], ofm::Run* fm) noexcept
{
    constexpr int N = WavetableSet::kRun; using W = WavetableSet; const W& set = *pinned2; const bool shaped = tick.sh2.on; const int n = b - a, U2 = unison2Cur, steps = tick.o2Os || (tick.osOn && (tick.o2Pm || tick.o2Ring)) ? 2 : 1, m = n * steps;
    const bool pulse = target.osc2Pulse; double base[kControlPeriod], w[N], back[N], shift[N], q[N], x[N], own[N], turn[N]; float ps[N] {}, r2[N], r2g[N], x1[N], x2[N], o[N], sum[N] {}, sumL[N] {}, sumR[N] {};
    for (int j = 0; j < m; ++j)
    {
        const int i = a + j / steps; const float k = (float) (tickPos + i); ps[j] = tick.o2P + tick.o2PS * k; w[j] = (double) (tick.o2W + tick.o2WS * k);
        if (tick.ripOn) { r2[j] = tick.rip2.a + tick.rip2.s * k; r2g[j] = tick.rip2.g + tick.rip2.gs * k; back[j] = tick.rip2.ph + tick.rip2.phS * (double) k; }
        if (tick.o3Pm2) shift[j] = o3To2 * (double) o3Lv[i] * (double) o3s[i][j % steps];
    }
    for (int i = 0; i < n; ++i) { const float k = (float) (tickPos + a + i); o2Lv[a + i] = tick.o2L + tick.o2LS * k; base[i] = inc[a + i] * (tick.o2R + tick.o2RS * (double) k) * tick.o2Drift; }
    W::Places at; W::Frames frames; set.framesOf (ps, m, frames);
    shaper::Run bend; if (shaped) bend.prepare (tick.sh2, base, tickPos + a, n);
    auto plain = [&] (double* y, float* out) noexcept      // y: phases, used up
    {
        for (int j = 0; j < m; ++j) y[j] = W::wrapped (y[j]);
        W::placesOf (y, m, at); set.readRun (at, frames, m, tick.mip2, false, out); if (! pulse) return;
        for (int j = 0; j < m; ++j) { const double z = y[j] + w[j]; y[j] = z >= 1.0 ? z - 1.0 : z; }
        alignas (16) float other[N]; W::placesOf (y, m, at); set.readRun (at, frames, m, tick.mip2, false, other); for (int j = 0; j < m; ++j) out[j] = kPulseGain * (out[j] - other[j]);
    };
    for (int u = 0; u < U2; ++u)
    {
        double p = v.ph2[u]; const double ratio = tick.o2U[u];
        if (steps == 1) for (int i = 0; i < n; ++i) { q[i] = p; p = W::wrapUp (p + std::min (0.49, base[i] * ratio)); }
        else for (int i = 0; i < n; ++i) { const double h = std::min (0.49, base[i] * ratio) * 0.5; q[2 * i] = p; p = W::wrapUp (p + h); q[2 * i + 1] = p; p = W::wrapUp (p + h); }
        v.ph2[u] = p;
        if (tick.sh2.fund) for (int j = 0; j < m; ++j) { own[j] = q[j]; turn[j] = std::min (0.49, base[j / steps] * ratio) / (double) steps; }
        const double* gain = nullptr; if (fm != nullptr)
        {
            double by[N]; for (int j = 0; j < m; ++j) by[j] = 0.5 * std::min (0.49, base[j / 2] * ratio); const double* to = fm->of (u, by); if (fm->gain()) gain = to;
            double dev = fm->osc->dev[u]; for (int j = 0; j < m; ++j) { q[j] = W::wrapped (q[j] + dev); if (gain == nullptr) dev = ofm::moved (dev, by[j] * to[j]); } fm->osc->dev[u] = dev;
        }
        if (ofmOn && u == 0) for (int i = 0; i < n; ++i) { ofmPhase[0][2 * i] = q[i * steps]; ofmPhase[0][2 * i + 1] = steps == 2 ? q[2 * i + 1] : W::wrapUp (q[i] + 0.5 * std::min (0.49, base[i] * ratio)); }
        if (tick.o3Pm2) for (int j = 0; j < m; ++j) q[j] += shift[j];
        if (shaped && ! pulse)
        {
            double qs[shaper::kMaxTracks][N], gs[shaper::kMaxTracks][N]; for (int j = 0; j < m; ++j) qs[0][j] = W::wrapped (q[j]);
            const int tracks = shaper::bendRun (bend, qs, gs); for (int j = 0; j < m; ++j) o[j] = 0.0f;
            for (int t = 0; t < tracks; ++t)
            {
                if (tick.ripOn) for (int j = 0; j < m; ++j) qs[t][j] = W::wrapped (qs[t][j] - back[j]);
                W::placesOf (qs[t], m, at); set.readRun (at, frames, m, tick.shMip2[t], false, x1);
                if (tick.ripOn) { for (int j = 0; j < m; ++j) qs[t][j] = W::wrapUp (qs[t][j] + W::kRippleShift); W::placesOf (qs[t], m, at); set.readRun (at, frames, m, tick.shMip2[t], false, x2); for (int j = 0; j < m; ++j) x1[j] = r2g[j] * x1[j] + r2[j] * x2[j]; }
                for (int j = 0; j < m; ++j) o[j] += (float) gs[t][j] * x1[j];
            }
        }
        else if (! tick.ripOn) plain (q, o);
        else
        {
            for (int j = 0; j < m; ++j) { q[j] -= back[j]; x[j] = q[j] + W::kRippleShift; }
            plain (q, x1); plain (x, x2); for (int j = 0; j < m; ++j) o[j] = r2g[j] * x1[j] + r2[j] * x2[j];
        }
        if (shaped) shaper::formRun (bend, v.shMem2[u], o);
        if (tick.sh2.fund) fundRun (tick.sh2, v.shMem2[u].fund, own, turn, m, tickPos + a, steps, o);
        if (gain != nullptr) for (int j = 0; j < m; ++j) o[j] *= (float) gain[j];
        if (tick.w2.moves) for (int j = 0; j < m; ++j) o[j] *= tick.w2.at (u, tickPos + a + j / steps);
        const float norm = tick.w2.moves ? 1.0f : tick.w2.a[u], gl = g2L[u], gr = g2R[u];
        if (U2 == 1) for (int j = 0; j < m; ++j) sum[j] = o[j]; else for (int j = 0; j < m; ++j) sum[j] += norm * o[j];
        if (tick.o2Stereo && slides[1]) for (int j = 0; j < m; ++j) { const float y = norm * o[j]; const int k = tickPos + a + j / steps; sumL[j] += y * left2Of (u, k); sumR[j] += y * right2Of (u, k); }
        else if (tick.o2Stereo) for (int j = 0; j < m; ++j) { const float y = norm * o[j]; sumL[j] += y * gl; sumR[j] += y * gr; }
    }
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < 2; ++j) { const int at2 = i * steps + (steps == 2 ? j : 0); o2s[a + i][j] = sum[at2]; o2side[0][a + i][j] = sumL[at2]; o2side[1][a + i][j] = sumR[at2]; }
}

void SynthEngine::decimateRun (float* hb, unsigned w, const float* x, int n, float* out) const noexcept
{
    constexpr int K = kOsK, M = kControlPeriod; static_assert (kOsC == 2 * K - 1); float even[M + 2 * K], odd[M + 2 * K];      // sample w - 2K * 2 + 3 + ... : even[] holds the taps, odd[] the centres
    const unsigned first = w + 1u - (unsigned) (2 * kOsC);                                                            // the oldest tap of the first output
    for (int k = 0; k < 2 * K - 1; ++k) { even[k] = hb[(first + 2u * (unsigned) k) & (kOsHist - 1)]; odd[k] = hb[(first + 1u + 2u * (unsigned) k) & (kOsHist - 1)]; }
    for (int i = 0; i < n; ++i) { hb[(w + 2u * (unsigned) i) & (kOsHist - 1)] = x[2 * i]; hb[(w + 2u * (unsigned) i + 1u) & (kOsHist - 1)] = x[2 * i + 1]; }
    // first has the parity of w + 1: the newest tap of output i is x[2i + 1], its centre lies kOsC samples earlier
    for (int i = 0; i < n; ++i) { even[2 * K - 1 + i] = x[2 * i + 1]; odd[2 * K - 1 + i] = i + 1 < n ? x[2 * i + 2] : 0.0f; }
    odd[2 * K - 2] = x[0];
    float y[M]; for (int i = 0; i < n; ++i) y[i] = osCentre * odd[K - 1 + i];
    for (int k = 0; k < K; ++k) { const float c = osK[k]; const float *l = even + K - 1 - k, *r = even + K + k; for (int i = 0; i < n; ++i) y[i] += c * (l[i] + r[i]); }
    for (int i = 0; i < n; ++i) out[i] = y[i];
}

void SynthEngine::runExtras (Voice& v, const Tick& tick, const double* inc, const float* wtM, int a, int b, int tickPos, unsigned osW0, double o3To1, const Pairs* o2s, const float* o2Lv, const Pairs* o3s, const float* o3Lv, float* oscL, float* oscR, float uniGain, ofm::Run* fm) noexcept
{
    constexpr int N = WavetableSet::kRun, T = kControlPeriod; constexpr double kTurn = 6.283185307179586; using W = WavetableSet;
    const W& set = *pinned1; const int U = unisonCur, n = b - a, steps = tick.osOn ? 2 : 1, m = n * steps; const bool stereo = tick.stereo, nf = target.fundRemove;
    const double pmStep = pmRatio(), ringStep = kRingRatios[std::min (3, std::max (0, target.ringRatio))], warpW = 0.5 - 0.45 * (double) tick.warpE;
    double push[N], sine[N], q[N], back[N], own[N], turn[N]; float wt[N], pos[N] {}, rip[N], ripG[N], o2v[N], o2l[N], sumL[T] {}, sumR[T] {}, o[N], other[N];
    for (int j = 0; j < m; ++j)
    {
        const int i = a + j / steps, half = j % steps; const float k = (float) (tickPos + i); wt[j] = wtBase + wtStep * k;                  // chunk-independent
        if (tick.pmOn) sine[j] = 0.5 * (double) (tick.pmE + tick.pmES * k);
        if (tick.o2Pm) push[j] = 0.7 * (double) o2Lv[i] * (double) o2s[i][half];                                    // phase modulation: about +-0.5 cycles at level 1 with a sine
        if (tick.o2Ring) { o2v[j] = o2s[i][half]; o2l[j] = o2Lv[i]; }
        if (tick.ripOn) { rip[j] = tick.rip1.a + tick.rip1.s * k; ripG[j] = tick.rip1.g + tick.rip1.gs * k; back[j] = tick.rip1.ph + tick.rip1.phS * (double) k; }
    }
    double push3[N]; if (tick.o3Pm1) for (int j = 0; j < m; ++j) { const int i = a + j / steps; push3[j] = o3To1 * (double) o3Lv[i] * (double) o3s[i][j % steps]; }
    const bool two = pinnedPair != nullptr; float share[N]; if (two) for (int j = 0; j < m; ++j) share[j] = morphAt (tick, tickPos + a + j / steps);
    W::Places at; W::Frames frames; double pm[N], ring[N]; bool framed = false; float framedAt = 0.0f;
    shaper::Run bend; const bool shaped = tick.sh1.on; if (shaped) bend.prepare (tick.sh1, inc + a, tickPos + a, n);
    for (int u = 0; u < U; ++u)
    {
        double& ph = u == 0 ? v.phase : v.uphase[u - 1]; double p = ph, pmPh = v.mph[u], ringPh = v.rph[u]; const double ratio = tick.uRat[u], drift = tick.driftMul[u];
        for (int j = 0; j < m; ++j)
        {
            const double d = inc[a + j / steps] * ratio * drift, h = steps == 2 ? 0.5 * d : d; q[j] = own[j] = p; turn[j] = h; p = W::wrapUp (p + h);
            if (tick.pmOn) { pm[j] = pmPh; pmPh = W::wrapUp (pmPh + h * pmStep); }
            if (tick.ringOn) { ring[j] = ringPh; ringPh = W::wrapUp (ringPh + h * ringStep); }
        }
        ph = p; v.mph[u] = pmPh; v.rph[u] = ringPh;
        const double* gain = nullptr; if (fm != nullptr)
        {
            const double* to = fm->of (u, turn); if (fm->gain()) gain = to;
            double dev = fm->osc->dev[u]; for (int j = 0; j < m; ++j) { q[j] = W::wrapped (q[j] + dev); if (gain == nullptr) dev = ofm::moved (dev, turn[j] * to[j]); } fm->osc->dev[u] = dev;
        }
        if (tick.mute[u]) continue;
        if (tick.warpOn) for (int j = 0; j < m; ++j) q[j] = q[j] < warpW ? 0.5 * q[j] / warpW : 0.5 + 0.5 * (q[j] - warpW) / (1.0 - warpW);
        if (tick.pmOn) for (int j = 0; j < m; ++j) q[j] = W::wrapped (q[j] + sine[j] * std::sin (kTurn * pm[j]));
        if (tick.o2Pm) for (int j = 0; j < m; ++j) q[j] = W::wrapped (q[j] + push[j]);
        if (tick.o3Pm1) for (int j = 0; j < m; ++j) q[j] = W::wrapped (q[j] + push3[j]);
        if (tick.ripOn && ! shaped) for (int j = 0; j < m; ++j) q[j] = W::wrapped (q[j] - back[j]);
        if (! framed || framedAt != tick.wtOff[u]) { framed = true; framedAt = tick.wtOff[u]; for (int j = 0; j < m; ++j) pos[j] = wt[j] + framedAt + wtM[a + j / steps]; set.framesOf (pos, m, frames); }
        if (shaped)
        {
            double qs[shaper::kMaxTracks][N], gs[shaper::kMaxTracks][N]; for (int j = 0; j < m; ++j) { qs[0][j] = q[j]; o[j] = 0.0f; }
            const int tracks = shaper::bendRun (bend, qs, gs); float x1[N];
            for (int t = 0; t < tracks; ++t)
            {
                if (tick.ripOn) for (int j = 0; j < m; ++j) qs[t][j] = W::wrapped (qs[t][j] - back[j]);
                W::placesOf (qs[t], m, at); set.readRun (at, frames, m, tick.shMip1[u][t], nf, x1); if (two) readB (at, frames, m, tick.shMip1[u][t], x1, share);
                if (tick.ripOn) { for (int j = 0; j < m; ++j) qs[t][j] = W::wrapUp (qs[t][j] + W::kRippleShift); W::placesOf (qs[t], m, at); set.readRun (at, frames, m, tick.shMip1[u][t], nf, other); if (two) readB (at, frames, m, tick.shMip1[u][t], other, share); for (int j = 0; j < m; ++j) x1[j] = ripG[j] * x1[j] + rip[j] * other[j]; }
                for (int j = 0; j < m; ++j) o[j] += (float) gs[t][j] * x1[j];
            }
            shaper::formRun (bend, v.shMem1[u], o); if (tick.sh1.fund) fundRun (tick.sh1, v.shMem1[u].fund, own, turn, m, tickPos + a, steps, o);
        }
        else { W::placesOf (q, m, at); set.readRun (at, frames, m, tick.mip[u], nf, o); if (two) readB (at, frames, m, tick.mip[u], o, share); }
        if (tick.ripOn && ! shaped)
        {
            for (int j = 0; j < m; ++j) { const double z = q[j] + W::kRippleShift; q[j] = z >= 1.0 ? z - 1.0 : z; }
            W::placesOf (q, m, at); set.readRun (at, frames, m, tick.mip[u], nf, other); if (two) readB (at, frames, m, tick.mip[u], other, share); for (int j = 0; j < m; ++j) o[j] = ripG[j] * o[j] + rip[j] * other[j];
        }
        if (tick.ringOn) for (int j = 0; j < m; ++j) { const float rm = (float) std::sin (kTurn * ring[j]); o[j] = o[j] * (1.0f - ringCur) + ringCur * 1.4142f * o[j] * rm; }
        if (tick.o2Ring) for (int j = 0; j < m; ++j) o[j] = o[j] * (1.0f - o2l[j]) + o2l[j] * 2.0f * o[j] * o2v[j];      // both at rms 0.5: the product is made up to the same level
        if (gain != nullptr) for (int j = 0; j < m; ++j) o[j] *= (float) gain[j];
        if (steps == 2) decimateRun (v.osH[u], osW0, o, n, o);
        if (tick.w1.moves) for (int i = 0; i < n; ++i) o[i] *= tick.w1.at (u, tickPos + a + i);
        const float w = tick.w1.moves ? 1.0f : tick.w1.a[u], gl = gL[u], gr = gR[u];
        if (stereo && slides[0]) for (int i = 0; i < n; ++i) { const float x = o[i] * w; sumL[i] += x * leftOf (u, tickPos + a + i); sumR[i] += x * rightOf (u, tickPos + a + i); }
        else if (stereo) for (int i = 0; i < n; ++i) { const float x = o[i] * w; sumL[i] += x * gl; sumR[i] += x * gr; }
        else for (int i = 0; i < n; ++i) sumL[i] += o[i] * w;
    }
    for (int i = 0; i < n; ++i) { oscL[a + i] = U > 1 ? sumL[i] * uniGain : sumL[i]; oscR[a + i] = U > 1 ? sumR[i] * uniGain : sumR[i]; }
}

void SynthEngine::runOscillators (Voice& v, const Tick& tick, const double* inc, const float* wtM, float* l, float* r, int n, int k0, float uniGain) noexcept
{
    constexpr int N = kControlPeriod; static_assert (N <= WavetableSet::kRun);
    const int U = unisonCur; const WavetableSet& set = *pinned1; const bool nf = target.fundRemove, stereo = tick.stereo; double* ph[kMaxUnison] { &v.phase }; for (int u = 1; u < U; ++u) ph[u] = &v.uphase[u - 1];
    if (n <= 2) { if (pinnedPair == nullptr) stepOscillators<false> (v, tick, inc, wtM, l, r, n, k0, uniGain); else stepOscillators<true> (v, tick, inc, wtM, l, r, n, k0, uniGain); return; }      // block size 1, the edges of a block: a run is not worth its preparation
    WavetableSet::Places at[kMaxUnison], partner[kMaxUnison]; double back[N]; float rip[N], ripG[N];
    if (tick.ripOn) for (int i = 0; i < n; ++i) { const float k = (float) (k0 + i); rip[i] = tick.rip1.a + tick.rip1.s * k; ripG[i] = tick.rip1.g + tick.rip1.gs * k; back[i] = tick.rip1.ph + tick.rip1.phS * (double) (k0 + i); }
    WavetableSet::runPhases (ph, tick.uRat, tick.driftMul, U, inc, n, at, tick.ripOn ? back : nullptr, tick.ripOn ? partner : nullptr);
    for (int i = 0; i < n; ++i) l[i] = r[i] = 0.0f;
    if (tick.o1Off) return;
    float wt[N], pos[N] {}; for (int i = 0; i < n; ++i) wt[i] = wtBase + wtStep * (float) (k0 + i);      // chunk-independent
    WavetableSet::Frames frames; alignas (16) float o[N], o2[N]; const bool two = pinnedPair != nullptr; float share[N]; if (two) for (int i = 0; i < n; ++i) share[i] = morphAt (tick, k0 + i);
    for (int u = 0; u < U; ++u)
    {
        if (tick.mute[u]) continue;
        if (u == 0 || tick.wtOff[u] != tick.wtOff[u - 1] || tick.mute[u - 1]) { for (int i = 0; i < n; ++i) pos[i] = wt[i] + tick.wtOff[u] + wtM[i]; set.framesOf (pos, n, frames); }
        set.readRun (at[u], frames, n, tick.mip[u], nf, o); if (two) readB (at[u], frames, n, tick.mip[u], o, share);
        if (tick.ripOn) { set.readRun (partner[u], frames, n, tick.mip[u], nf, o2); if (two) readB (partner[u], frames, n, tick.mip[u], o2, share); for (int i = 0; i < n; ++i) o[i] = ripG[i] * o[i] + rip[i] * o2[i]; }
        if (tick.w1.moves) for (int i = 0; i < n; ++i) o[i] *= tick.w1.at (u, k0 + i);
        const float w = tick.w1.moves ? 1.0f : tick.w1.a[u], gl = gL[u], gr = gR[u];
        if (stereo && slides[0]) for (int i = 0; i < n; ++i) { const float x = o[i] * w; l[i] += x * leftOf (u, k0 + i); r[i] += x * rightOf (u, k0 + i); }
        else if (stereo) for (int i = 0; i < n; ++i) { const float x = o[i] * w; l[i] += x * gl; r[i] += x * gr; }
        else for (int i = 0; i < n; ++i) l[i] += o[i] * w;
    }
    if (U > 1) for (int i = 0; i < n; ++i) { l[i] *= uniGain; r[i] *= uniGain; }
}

} // namespace wts
