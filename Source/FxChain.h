#pragma once
// The effect chain: ten places in any order plus one send way (order "Effekte", docs/Effekte-Plan.md section 2). Own code.
// - Every place belongs to the main way, to way A or to way B (order "Hybrid 3", docs/Hybrid-Plan.md 6.1). The ways get what the engine sends them, start with the same 38 samples of
//   delay (or carry the distortion themselves) and join the main way behind its last place. Echo, reverbs and the other modules with a tail give only their wet signal there.
// - Every place works on everything, on the highs or lows only (split at fx_split), or on the middle or the sides only (above fx_bass_hz). What it leaves alone goes round the module and
//   is added again. The split turns the phase of the whole way, the clean sub that joins behind the distortion makes the same turn.
// - Reported latency is always the 38 samples of the distortion's oversampler: where the distortion is not plugged in, a plain delay of 38 samples stands at the head.
// - A change of the order is a gap of about 11 ms: 5 ms down, switch in silence, 1 ms for what is still in the 38 samples, 5 ms up. The gain of the gap sits in front of every
//   module and behind the last one, so nothing that already rings (echo, reverb) sees a step, and tails of modules that stay go on ringing.
// - A whole set of effects (template, preset, undo) comes with the same gap: until it is silent the chain keeps working with the old values, then everything starts afresh
//   with the new ones. Otherwise twenty knobs would jump at once under a sounding tone.
// - Switching one module on or off, or its engine (Classic / Hall 2 ...), is a 10 ms crossfade of that module alone; the dry signal goes on.
// - What is not in use costs nothing: a new module whose amount is 0 does not run. Its lines are cleared in small pieces (FxCleaner), never at once.
#include "FxModule.h"
#include "Effects.h"
#include "Space.h"
#include "Reverb.h"
#include "Reverb2.h"
#include "Echo2.h"
#include "ModalFx.h"
#include "Dynamics.h"
#include "FxDirt.h"
#include "FxMotion.h"
#include "Spectral.h"
#include "Grains.h"
#include "RoomReverb.h"
#include "PitchEcho.h"
#include "WayFx.h"
#include "Edition.h"

namespace wts
{
// the parameters of the older effects, read by the processor once per block
struct FxClassic
{
    float drive = 0, tone = 20000, bias = 0, fb = 0, comp = 0; int driveMode = 0, aa = 0; bool dryBass = false; float xoverHz = 150;
    EchoParams echo; bool pingPong = false, echoSynced = false; float echoOffset = 0, duckDb = 0;
    int chorusMode = 0; float chorusMix = 0, disp = 0; float revMix = 0, revTime = 2, revDamp = 0.4f, revPre = 15, revLow = 200;
    const float* cleanSub = nullptr;                                     // sub oscillator that goes round the distortion, null = already in the signal
};

class FxChain
{
public:
    static constexpr int kSegment = 2048;
    // a unit = one sound engine; a module (place in the chain) uses one of them at a time. The first ones are the modules' own ones
    enum Unit { uHall2 = kNumFxModules, uEcho2, uChorus2, uPitch, kNumUnits };

    void prepare (double sampleRate, float xoverHz)
    {
        sr = sampleRate; distL.prepare (sr); distR.prepare (sr); echoL.prepare (sr); echoR.prepare (sr); space.prepare (sr); reverb.prepare (sr); hall2.prepare (sr); echo2.prepare (sr); body.prepare (sr); chord.prepare (sr); melodyCoef = fxCoef (0.006, sr, 16);
        multi.prepare (sr); crush.prepare (sr); comp.prepare (sr); press.prepare (sr); trans.prepare (sr); eq.prepare (sr);
        phaser.prepare (sr); flanger.prepare (sr); chorus2.prepare (sr); rotor.prepare (sr); shifter.prepare (sr); trem.prepare (sr); spectral.prepare (sr); grains.prepare (sr); pitched.prepare (sr); room.prepare (sr);
        filter2.prepare (sr); tool.prepare (sr); drive2.prepare (sr); eq2.prepare (sr); distL.setDrawn (drawn); distR.setDrawn (drawn);
        lat = (int) std::ceil (distL.latencySamples());
        for (auto* d : { &subDelay, &lowDelayL, &lowDelayR, &headL, &headR, &dryL, &dryR, &tapL, &tapR }) d->setDelay (lat);
        for (auto& w : ways) { w.headL.setDelay (lat); w.headR.setDelay (lat); w.l.assign ((size_t) kSegment, 0.0f); w.r.assign ((size_t) kSegment, 0.0f); }
        for (auto& y : bands) { y.split.prepare (sr); y.lateL.setDelay (lat); y.lateR.setDelay (lat); } for (auto& t : turns) { t.multi.prepare (sr); t.press.prepare (sr); t.trem.prepare (sr); }
        for (auto* b : { &partL, &partR, &restL, &restR, &roundL, &roundR, &pass, &lowBufL, &lowBufR, &duck, &gap, &share, &subTmp, &sendL, &sendR, &keepL, &keepR, &monoR, &wetL, &wetR }) b->assign ((size_t) kSegment, 0.0f);
        xoverCur = xoverHz; xoCoef = (float) (1.0 - std::exp (-16.0 / (0.005 * sr)));
        warmLen = std::max (16, (int) (0.005 * sr)) + 2 * lat + 8; fadeLen = std::max (16, (int) (0.005 * sr)); holdLen = std::max (lat + 8, (int) (0.001 * sr)); onLen = std::max (16, (int) (0.010 * sr));
        for (auto& c : cleaner) c.clearList();
        cleaner[fxEcho].add (echoL.line()); cleaner[fxEcho].add (echoR.line());
        reverb.eachLine ([this] (std::vector<float>& v) { cleaner[fxHall].add (v); });
        hall2.eachLine ([this] (std::vector<float>& v) { cleaner[uHall2].add (v); });
        echo2.eachLine ([this] (std::vector<float>& v) { cleaner[uEcho2].add (v); });
        body.eachLine ([this] (std::vector<float>& v) { cleaner[fxBody].add (v); });
        chord.eachLine ([this] (std::vector<float>& v) { cleaner[fxChord].add (v); });
        pitched.eachLine ([this] (std::vector<float>& v) { cleaner[uPitch].add (v); });
        grains.eachLine ([this] (std::vector<float>& v) { cleaner[fxGranular].add (v); });
        spectral.eachLine ([this] (std::vector<float>& v) { cleaner[fxSpectral].add (v); });
        room.eachLine ([this] (std::vector<float>& v) { cleaner[fxRoom].add (v); });
        reset();
    }
    // Memory that only some effects need, asked for when they are plugged in. Never on the audio thread and never together with prepare(); until it is there the effect is silent.
    void provide (const float* v)
    {
        auto plugged = [&] (int module) { for (int k = 0; k < kFxSlots; ++k) if ((int) v[slotAt (k)] == module) return true; return v[pSendSrc] > 0.5f && fxSendModule ((int) v[pSendSlot]) == module; };
        if (plugged (fxSpectral)) spectral.provide();      // on plugging, so a change of the kind never waits for memory
        if (plugged (fxRoom)) room.provide();
    }
    RoomExchange& roomBox() noexcept { return room.box(); }              // RoomBuilder hands the responses over here
    void setBody (const BodyTables& t) noexcept { body.put (t); }          // message thread: partials of the sounds A and B
    void reset() noexcept                                                // host reset: everything at once, nothing is playing
    {
        for (int u = 1; u < kNumUnits; ++u) { cleaner[u].begin(); cleaner[u].work (~(size_t) 0 >> 1); dirty[u] = running[u] = false; wait[u] = 0; restart (u); }
        for (auto& s : state) s = {};
        for (auto* d : { &subDelay, &headL, &headR, &dryL, &dryR, &tapL, &tapR }) d->reset();
        for (auto& w : ways) w.reset (true); for (auto& y : bands) y.reset(); clock = 0; fresh = true; phase = Phase::idle; pos = fadeLen; hold = 0; sendHpL = sendHpR = {}; sendHz.reset(); sendLvl = -1.0f; sendCount = 0;
    }
    int latencySamples() const noexcept { return lat; }
    const FxRouting& routing() const noexcept { return now; }
    bool switching() const noexcept { return phase != Phase::idle; }

    // b: whole block, in place. b.r may be null (mono output): the older effects then run on one channel as before.
    // load: number of whole sets of effects so far, times two; odd = one is being written right now
    void process (const FxBlock& block, const FxClassic& classic, int load = 0) noexcept
    {
        FxBlock b = block; FxClassic c = classic;
        if (fresh) loadSeen = load;
        bool hold2 = load != loadSeen;                                    // the old values until the gap is silent
        if (hold2) { b.v = keptV; c = keptC; c.cleanSub = classic.cleanSub; } else { std::copy_n (block.v, (int) kNumFxValues, keptV); keptC = classic; }
        FxRouting target = routingOf (b.v);
        if (fresh) { now = target; fresh = false; }
        else if (hold2) { if (phase == Phase::idle || phase == Phase::up) phase = Phase::down; else if (phase == Phase::drain) phase = Phase::down; else if (phase == Phase::still) hold = std::max (hold, 1); }
        else if (target != now && (phase == Phase::idle || phase == Phase::up)) phase = Phase::down;
        else if (target == now && phase == Phase::down) phase = Phase::up;
        for (int at = 0; at < b.n;)
        {
            // a piece ends where a crossfade or a cleaning ends, so nothing depends on the block size
            int m = std::min ({ b.n - at, (int) kSegment, onLen, warmLen }); const float* g = nullptr;
            for (auto& s : state)
            {
                if (s.pos > 0 && s.pos < onLen) m = std::min (m, s.dir > 0 ? onLen - s.pos : s.dir < 0 ? s.pos : std::min (s.pos, onLen - s.pos));
                if (s.dry > 0 && s.dry < onLen) m = std::min (m, s.dryDir > 0 ? onLen - s.dry : s.dryDir < 0 ? s.dry : std::min (s.dry, onLen - s.dry));
                if (s.warm > 0) m = std::min (m, s.warm);
            }
            for (int u = 1; u < kNumUnits; ++u) if (wait[u] > 0) m = std::min (m, wait[u]);
            if (phase != Phase::idle)
            {
                if (phase == Phase::down && pos == 0 && hold2 && (load & 1) == 0)
                {
                    hold2 = false; loadSeen = load; b = block; c = classic; std::copy_n (block.v, (int) kNumFxValues, keptV); keptC = classic;
                    target = routingOf (b.v); startOver (target, c); phase = Phase::still; m = std::min (m, hold);
                }
                else if (phase == Phase::down && pos == 0 && ! hold2) { phase = Phase::drain; hold = lat + 2; }
                else if (phase == Phase::drain && hold <= 0) { switchTo (target); phase = Phase::still; }
                else if (phase == Phase::down && pos == 0) { for (int i = 0; i < m; ++i) gap[(size_t) i] = 0.0f; segment (b.at (at, m), c, c.cleanSub != nullptr ? c.cleanSub + at : nullptr, gap.data()); at += m; continue; }      // still being written
                m = std::min (m, phase == Phase::still || phase == Phase::drain ? hold : phase == Phase::down ? pos : std::max (1, fadeLen - pos));
                for (int i = 0; i < m; ++i) { if (phase == Phase::down) --pos; else if (phase == Phase::up && pos < fadeLen) ++pos; gap[(size_t) i] = pos >= fadeLen ? 1.0f : fxSmoothstep ((float) pos / (float) fadeLen); }
                g = gap.data();
                if (phase == Phase::drain) hold -= m; else if (phase == Phase::still && (hold -= m) <= 0) phase = Phase::up;
            }
            segment (b.at (at, m), c, c.cleanSub != nullptr ? c.cleanSub + at : nullptr, g);
            if (phase == Phase::up && pos >= fadeLen) phase = Phase::idle;
            at += m;
        }
    }

    // How long echo repeats alone stay audible: time * repeats down to -60 dB. A high-pass above 300 Hz in the loop takes level off every repeat on top,
    // measured: such an echo is gone after about three quarters of the repeats.
    static double echoRing (double echoSec, float fb, float loopHp = 0.0f) noexcept
    {
        double again = fb > 0.01f ? std::log (0.001) / std::log ((double) std::min (0.95f, fb)) : 1.0;
        if (loopHp >= 300.0f) again *= 0.75;
        return std::min (120.0, echoSec * (again + 1.0));
    }

    // how long the newer modules ring on (seconds), for the plugin's tail
    static float tailSeconds (const float* v, float revMix, float revTime, double echoSec, float fb) noexcept
    {
        const int send = v[pSendSrc] > 0.5f && v[pSendLvl] > 0.0f ? fxSendModule ((int) v[pSendSlot]) : fxOff; float t = 0.0f; const FxRouting r = routingOf (v);
        auto alone = [&] (int module) { return send == module || (r.wayOf (module) > 0 && ! r.thruOf (module) && v[onAt (r.placeOf (module))] > 0.5f); };      // plays its wet signal alone, whatever its mix says
        if ((alone (fxHall) || (v[pRevEngine] > 0.5f && revMix > 0.0f))) t = std::max (t, (int) v[pRev2Char] == Reverb2::freezeChar || v[pRev2Freeze] > 0.5f ? 60.0f : revTime * (1.33f + 0.57f * v[pRev2Shim]) + 0.2f);      // the shimmer feeds the hall again, one octave up
        auto on = [&] (int module) { for (int k = 0; k < kFxSlots; ++k) if ((int) v[slotAt (k)] == module && v[onAt (k)] > 0.5f) return true; return send == module; };
        if (on (fxFilter) && v[wFfMix] > 0.0f)                              // a comb rings for 20 ms to 20 s by its resonance, the other kinds are over quickly
        {
            const int kind = (int) v[wFfKind]; const float res = std::min (1.0f, std::max (0.0f, v[wFfRes]));
            t = std::max (t, ext::isComb (kind) ? std::min (20.0f, 0.02f * std::pow (1000.0f, res)) + 0.2f : std::max (2.0f, std::min (25.0f, (res <= 0.7f ? 0.0f : kind == fkLadder ? 460.0f : 125.0f) / std::max (20.0f, v[wFfHz]))));      // near singing the time grows with the length of a cycle
        }
        if (on (fxBody) && (v[pBoMix] > 0.0f || alone (fxBody))) t = std::max (t, v[pBoDecay] * 1.3f + 0.2f);
        if (on (fxChord) && (v[pChMix] > 0.0f || alone (fxChord))) t = std::max (t, v[pChDecay] * 1.3f + 0.2f);
        if (on (fxSpectral) && (v[pSpMix] > 0.0f || alone (fxSpectral)))
        {
            const int mode = (int) v[pSpMode]; const float fb = std::max (0.01f, v[pSpFb]);
            t = std::max (t, mode == SpectralFx::echo ? std::min (60.0f, SpectralEcho::kLongest * (1.0f + std::log (0.001f) / std::log (fb))) : mode == SpectralFx::smear ? v[pSpTime] + 0.3f : v[pSpFreeze] > 0.5f && (int) v[pSpWhen] == 0 ? 60.0f : v[pSpTime] + 0.6f);
        }
        if (on (fxShifter) && (v[pShMix] > 0.0f || alone (fxShifter)) && std::abs (v[pShFb]) > 0.01f) t = std::max (t, std::min (60.0f, 1.0f + (0.001f * v[xShTime] + ShiftLoop::blurSeconds (v[xShBlur])) * (1.0f + std::log (0.001f) / std::log (std::min (0.85f, std::abs (v[pShFb]))))));
        if (on (fxGranular) && (v[pGrMix] > 0.0f || alone (fxGranular))) t = std::max (t, 1.4f * (1.0f + (v[pGrFb] > 0.01f ? std::log (0.001f) / std::log (v[pGrFb]) : 0.0f)));
        if (on (fxRoom) && (v[pCvMix] > 0.0f || alone (fxRoom))) t = std::max (t, (int) v[pCvSync] > 0 ? 6.5f : std::min (6.5f, 1.3f * v[pCvLen] + 0.001f * v[pCvPre] + 0.1f));
        if (on (fxMelody) && v[pMeMix] > 0.0f) t = std::max (t, 8.0f);
        // echoes that ring on without the echo_mix the processor knows about (send way), and the reversed one, whose piece is played only after it was recorded
        const bool sendEcho = alone (fxEcho), reverse = (int) v[pEchoEngine] == Echo2::reverse;
        if (sendEcho || reverse) t = std::max (t, (float) (echoRing (echoSec, fb) + (reverse ? echoSec : 0.0)));
        return t;
    }

private:
    enum class Phase { idle, down, drain, still, up };                  // drain: silent already, but the last of the fade is still in the 38 samples and has to reach the modules before anything moves
    struct State { int pos = -1, unit = 0, warm = 0, dry = -1; int8_t dir = 0, dryDir = 0; };                  // pos: position in the on/off crossfade, -1 = not started yet; warm: samples it still runs unheard; dry: on a way, how far a module that gives its wet signal alone lets the untouched one pass (up while it is switched off), -1 = not started yet
    static constexpr int kCleanRate = 256;                                // floats per sample
    static void times (float* x, const float* g, int n) noexcept { if (x != nullptr) for (int i = 0; i < n; ++i) x[i] *= g[i]; }
    static void add (float* x, const float* y, int n) noexcept { if (x != nullptr) for (int i = 0; i < n; ++i) x[i] += y[i]; }

    static int unitOf (int module, const float* v, bool send) noexcept
    {
        switch (module)
        {
            case fxEcho: return (int) v[pEchoEngine] == Echo2::numKinds ? (int) uPitch : v[pEchoEngine] > 0.5f && v[pEchoEngine] < (float) Echo2::numKinds - 0.5f ? (int) uEcho2 : (int) fxEcho;      // the reserved entries mean Classic
            case fxHall: return send || v[pRevEngine] > 0.5f ? (int) uHall2 : (int) fxHall;
            case fxSpace: return v[pChorusExt] > 0.5f && v[pChorusExt] < 2.5f ? (int) uChorus2 : (int) fxSpace;
            default: return module;
        }
    }
    // does the module have anything to do? The older ones always run (their own code decides, bit-identical to before)
    static bool wanted (int unit, const FxBlock& b, const FxClassic& c) noexcept
    {
        switch (unit)
        {
            case fxDrive: return ! kFxEdition || c.drive > 0.0f;      // the synth keeps it running (old sounds stay as they are); an effect on a track has to pass the input untouched
            case uHall2: return c.revMix > 0.0f;
            case uEcho2: case uPitch: return c.echo.mix > 0.0f || b.echoModUsed;
            case fxBody: return b.v[pBoMix] > 0.0f;
            case fxChord: return b.v[pChMix] > 0.0f || (b.modUsed & (1u << fmChord)) != 0;
            case fxMelody: return b.v[pMeMix] > 0.0f && b.melodyL != nullptr;
            case fxMultiDrive: return b.v[pMbdOn] > 0.5f && b.v[pMbdMix] > 0.0f;
            case fxCrush: return b.v[pCrushMix] > 0.0f;
            case fxComp: return b.v[pCoMix] > 0.0f;
            case fxPress: return b.v[pPrDepth] > 0.0f;
            case fxTransient: return b.v[pTsOn] > 0.5f;
            case fxEq: return b.v[pEqOn] > 0.5f;
            case fxPhaser: return b.v[pPhMix] > 0.0f;
            case fxFlanger: return b.v[pFlMix] > 0.0f;
            case uChorus2: return c.chorusMix > 0.0f || c.disp > 1.0e-3f || b.space != nullptr;
            case fxRotor: return b.v[pRotMix] > 0.0f;
            case fxShifter: return b.v[pShMix] > 0.0f;
            case fxSpectral: return b.v[pSpMix] > 0.0f || (b.modUsed & (1u << fmSpectral)) != 0;
            case fxGranular: return b.v[pGrMix] > 0.0f;
            case fxRoom: return b.v[pCvMix] > 0.0f || (b.modUsed & (1u << fmRoom)) != 0;
            case fxTremolo: return b.v[pTrDepth] > 0.0f || (b.modUsed & (1u << fmTrem)) != 0;
            case fxFilter: return b.v[wFfMix] > 0.0f;
            case fxTool: return ! toolParams (b).neutral();
            case fxDrive2: return Drive2::sounds ((int) b.v[wZrType]) && b.v[wZrMix] > 0.0f;
            case fxEq2: return b.v[wEqOn] > 0.5f;
            default: return unit <= fxHall;
        }
    }

    void switchTo (const FxRouting& t) noexcept
    {
        hold = holdLen;
        for (int m = 1; m < kNumFxModules; ++m)
        {
            const bool moved = t.uses (m) != now.uses (m) || (t.send == m) != (now.send == m) || t.wayOf (m) != now.wayOf (m) || t.bandOf (m) != now.bandOf (m) || t.thruOf (m) != now.thruOf (m); if (! moved) continue;
            if (running[state[m].unit]) retire (state[m].unit);
            state[m] = {};                                                // a module whose lines are still being cleared joins a little later, with its own crossfade
        }
        if (t.placeOf (fxDrive) != now.placeOf (fxDrive) || t.wayOf (fxDrive) != now.wayOf (fxDrive)) { restart (fxDrive); for (auto* d : { &subDelay, &headL, &headR, &dryL, &dryR }) d->reset(); for (auto& w : ways) w.reset (false); }
        for (int k = 0; k < kFxSlots; ++k) if (t.slot[k] != now.slot[k] || t.way[k] != now.way[k] || t.band[k] != now.band[k] || t.thru[k] != now.thru[k]) bands[k].reset();
        tapL.reset(); tapR.reset(); if (t.send != now.send) sendLvl = 0.0f;
        now = t;
    }
    void startOver (const FxRouting& t, const FxClassic& c) noexcept      // in silence: every unit begins afresh, nothing of the old set rings on
    {
        hold = holdLen; xoverCur = c.xoverHz;
        for (int u = 1; u < kNumUnits; ++u) if (running[u]) retire (u);
        for (auto& x : state) x = {};
        restart (fxDrive); for (auto* d : { &subDelay, &headL, &headR, &dryL, &dryR, &tapL, &tapR }) d->reset(); for (auto& w : ways) w.reset (true); for (auto& y : bands) y.reset();
        sendLvl = -1.0f; sendHz.reset(); now = t;
    }
    // A unit has fallen silent: its lines are cleared bit by bit, until then it cannot start again (at most a few dozen milliseconds)
    void retire (int u) noexcept
    {
        running[u] = false; cleaner[u].begin(); const size_t left = cleaner[u].left();
        dirty[u] = left > 0; wait[u] = left > 0 ? (int) (left / (size_t) kCleanRate) + 1 : 0;
    }
    // back to the fresh state except for the long lines, which are clean already
    void restart (int u) noexcept
    {
        switch (u)
        {
            case fxDrive: distL.reset(); distR.reset(); drawnIn = false; xoL.reset(); xoR.reset(); xoL.setFreq (xoverCur, sr); xoR.setFreq (xoverCur, sr); lowDelayL.reset(); lowDelayR.reset(); xoCount = 0; xoWasOn = false; break;
            case fxEcho:  echoL.restart(); echoR.restart(); duckCur = 1.0f; break;
            case fxSpace: space.reset(); break;
            case fxHall:  reverb.restart(); break;
            case uHall2:  hall2.restart(); break;
            case uEcho2:  echo2.restart(); duckCur = 1.0f; break;
            case uPitch:  pitched.restart(); duckCur = 1.0f; break;
            case fxBody:  body.restart(); break;
            case fxChord: chord.restart(); break;
            case fxMelody: melodyMix.reset(); melodyCount = 0; break;
            case fxMultiDrive: multi.reset(); for (auto& t : turns) t.multi.reset(); break;
            case fxCrush: crush.reset(); break;
            case fxComp:  comp.reset(); break;
            case fxPress: press.reset(); for (auto& t : turns) t.press.reset(); break;
            case fxTransient: trans.reset(); break;
            case fxEq:    eq.reset(); break;
            case fxPhaser: phaser.reset(); break;
            case fxFlanger: flanger.reset(); break;
            case uChorus2: chorus2.reset(); space.reset(); break;
            case fxRotor: rotor.reset(); break;
            case fxShifter: shifter.reset(); break;
            case fxTremolo: trem.reset(); for (auto& t : turns) t.trem.reset(); break;
            case fxSpectral: spectral.restart(); break;
            case fxGranular: grains.restart(); break;
            case fxRoom: room.restart(); break;
            case fxFilter: filter2.reset(); break;
            case fxTool: tool.reset(); break;
            case fxDrive2: drive2.reset(); break;
            case fxEq2: eq2.reset(); break;
            default: break;
        }
    }

    void fullMix (int u) noexcept { if (u == fxEcho) { echoL.startAtFullMix(); echoR.startAtFullMix(); } else if (u == fxSpace) space.startAtFullMix(); }

    void segment (const FxBlock& b, const FxClassic& c, const float* sub, const float* g) noexcept
    {
        const int n = b.n; const bool send = now.sendSrc > 0, haveSub = sub != nullptr;
        if (haveSub) std::copy_n (sub, n, subTmp.begin());
        if (g != nullptr) { times (b.l, g, n); times (b.r, g, n); if (haveSub) times (subTmp.data(), g, n); }
        const int drivePlace = now.wayOf (fxDrive) == 0 ? now.placeOf (fxDrive) : -1; FxBlock e = b; e.late = drivePlace < 0 ? lat : 0;
        if (send && now.sendSrc == 1) tap (b, true);
        if (drivePlace < 0) { headL.process (b.l, n); if (b.r != nullptr) headR.process (b.r, n); if (haveSub) addSub (b); }
        for (int k = 0; k < kFxSlots; ++k)
        {
            const int id = now.slot[k];
            if (id != fxOff && now.way[k] == 0)
            {
                if (g != nullptr && k > 0) { times (b.l, g, n); times (b.r, g, n); }
                placeBand (k, e, c, haveSub, haveSub && drivePlace >= k); if (id == fxDrive) e.late = lat;
            }
            if (k == 2 && send && now.sendSrc == 2) tap (b, drivePlace > 2);
        }
        for (int w = 0; w < 2; ++w) runWay (w, b, c, g);
        if (send) runSend (b, c, g);
        clock += (uint32_t) n;
        if (! running[fxChord]) for (int k = 0; k < b.chordEvents; ++k) if (b.chord[k].at >= b.pos && b.chord[k].at < b.pos + n) chord.keys (b.chord[k]);      // it knows the keys from the first moment on
        if (g != nullptr) { times (b.l, g, n); times (b.r, g, n); }
        for (int u = 1; u < kNumUnits; ++u)
            if (wait[u] > 0) { cleaner[u].work ((size_t) n * (size_t) kCleanRate); if ((wait[u] -= n) <= 0) { wait[u] = 0; dirty[u] = false; } }
    }

    // Moves the crossfade of module m on by n samples. Returns the unit that has to run now (0 = none) and its share per sample (null = 1). A unit that starts while music
    // plays runs unheard for a moment first and gets its input faded in (into l and r): an echo would otherwise repeat the hard beginning, the oversampler would jump.
    int advance (int m, bool on, int unit, const FxBlock& b, const FxClassic& c, float* l, float* r, const float*& w) noexcept
    {
        State& s = state[m]; const int n = b.n; w = nullptr;
        on = on && (b.wetOnly || wanted (unit, b, c));
        if (s.pos < 0) { s = {}; s.unit = unit; s.pos = on && ! dirty[unit] ? onLen : 0; if (s.pos > 0) { restart (unit); if (phase != Phase::idle) fullMix (unit); running[unit] = true; } }
        const bool up = on && s.unit == unit;
        if (s.pos == 0 && s.warm > 0 && up)
        {
            const int done = warmLen - s.warm;
            for (int i = 0; i < n; ++i) { const float g = done + i >= fadeLen ? 1.0f : fxSmoothstep ((float) (done + i) / (float) fadeLen); l[i] *= g; if (r != nullptr) r[i] *= g; share[(size_t) i] = 0.0f; }
            if ((s.warm -= n) <= 0) { s.warm = 0; s.pos = 1; s.dir = 1; }
            w = share.data(); return s.unit;
        }
        if (s.pos == 0)
        {
            s.warm = 0; s.dir = 0; if (running[s.unit]) retire (s.unit);
            if (! on || dirty[unit]) return 0;                           // off, or its lines are still being cleared
            s.unit = unit; restart (unit); fullMix (unit); running[unit] = true; s.warm = warmLen; return advance (m, on, unit, b, c, l, r, w);
        }
        if (up && s.pos >= onLen) { s.dir = 0; return s.unit; }
        s.dir = up ? 1 : -1;
        for (int i = 0; i < n; ++i) { if (up) { if (s.pos < onLen) ++s.pos; } else if (s.pos > 0) --s.pos; share[(size_t) i] = s.pos >= onLen ? 1.0f : fxSmoothstep ((float) s.pos / (float) onLen); }
        if (s.pos == 0 || s.pos >= onLen) s.dir = 0;
        w = share.data(); return s.unit;
    }

    void place (int id, const FxBlock& b, const FxClassic& c, bool on, bool haveSub) noexcept
    {
        const int n = b.n; State& s = state[id]; const int unit = unitOf (id, b.v, b.wetOnly);
        const bool steady = s.pos >= onLen && s.unit == unit && on && ! b.wetOnly && wanted (unit, b, c), keep = id == fxDrive || ! steady;
        if (keep) { std::copy_n (b.l, n, keepL.begin()); if (b.r != nullptr) std::copy_n (b.r, n, keepR.begin()); }
        if (id == fxDrive) { dryL.process (keepL.data(), n); dryR.process (keepR.data(), n); }       // the untouched signal, as late as the distorted one
        const float* w = nullptr; const int u = advance (id, on, unit, b, c, b.l, b.r, w); ran = u; ranShare = w;
        if (u != 0) run (u, b, c);
        if (b.wetOnly)                                                    // its wet signal alone: what goes round it is heard only while the place is switched off, and not while its lines are still being cleared
        {
            if (s.dry < 0) s.dry = on ? 0 : onLen;
            s.dryDir = on ? -1 : 1;
            for (int i = 0; i < n; ++i)
            {
                if (on) { if (s.dry > 0) --s.dry; } else if (s.dry < onLen) ++s.dry;
                const float d = s.dry <= 0 ? 0.0f : s.dry >= onLen ? 1.0f : fxSmoothstep ((float) s.dry / (float) onLen), x = u == 0 ? 0.0f : w != nullptr ? w[i] : 1.0f;
                pass[(size_t) i] = d; b.l[i] = d * keepL[(size_t) i] + x * b.l[i]; if (b.r != nullptr) b.r[i] = d * keepR[(size_t) i] + x * b.r[i];
            }
            if (s.dry == 0 || s.dry >= onLen) s.dryDir = 0;
            return;
        }
        if (u == 0) { if (id == fxDrive) { std::copy_n (keepL.begin(), n, b.l); if (b.r != nullptr) std::copy_n (keepR.begin(), n, b.r); } }
        else if (w != nullptr)
            for (int i = 0; i < n; ++i)
            {
                b.l[i] = keepL[(size_t) i] + w[i] * (b.l[i] - keepL[(size_t) i]);
                if (b.r != nullptr) b.r[i] = keepR[(size_t) i] + w[i] * (b.r[i] - keepR[(size_t) i]);
            }
        if (id == fxDrive && haveSub) addSub (b);
    }

    // A place that works on one band only: split, the module gets its part as if there were nothing else, the rest goes round it and is added again. The split goes on while the place is switched
    // off, so switching never changes the phase. turnSub: the clean sub has not joined yet and makes the same turn of phase.
    struct Band { FxSplit split; FxGlide oct[2]; Lr4 sub; SampleDelay lateL, lateR; bool fresh = true; void reset() noexcept { split.reset(); oct[0].reset(); oct[1].reset(); sub.reset(); lateL.reset(); lateR.reset(); fresh = true; } };
    // Three modules have bands of their own and turn the phase of everything that passes. The rest and the clean sub go through a second copy that does nothing but this turn: [0] rest, [1] sub.
    struct Turn { MultiDrive multi; Press press; Tremolo trem; };
    void turnLike (int unit, Turn& t, float* l, float* r, const FxBlock& b, const FxClassic& c, const float* w) noexcept
    {
        const int n = b.n; float *x = roundL.data(), *y = roundR.data(); std::copy_n (l, n, x); std::copy_n (r != nullptr ? r : l, n, y);
        if (unit == fxMultiDrive) { MultiDriveParams p; p.lo = p.mid = p.hi = p.mix = 0.0f; p.f1 = c.xoverHz; p.f2 = b.v[pMbdF2]; t.multi.process (x, y, n, p); }
        else if (unit == fxPress) t.press.process (x, y, n, PressParams {});
        else { FxBlock s = b; s.l = x; s.r = y; TremoloParams p; p.bassHz = 0.0f; t.trem.process (s, p); }
        for (int i = 0; i < n; ++i) { const float g = w != nullptr ? w[i] : 1.0f; l[i] += g * (x[i] - l[i]); if (r != nullptr) r[i] += g * (y[i] - r[i]); }
    }
    void placeBand (int k, const FxBlock& b, const FxClassic& c, bool haveSub, bool turnSub) noexcept
    {
        const int id = now.slot[k], band = now.band[k], n = b.n; const bool on = b.v[onAt (k)] > 0.5f;
        if (band == bandAll) { place (id, b, c, on, haveSub); return; }
        Band& y = bands[k]; const bool wide = b.r != nullptr;
        for (int i = 0; i < n; ++i)
        {
            if (((clock + (uint32_t) i) & 15u) == 0 || y.fresh)
            {
                y.fresh = false; const float k16 = fxCoef (0.012, sr, 16), to = band >= bandMid ? std::log2 (b.v[pBassHz]) : std::min (12.5507468f, std::max (5.9068906f, std::log2 (b.v[wSplit]) + 4.0f * b.m (fmSplit, i)));      // 60 to 6000 Hz, matrix: +-1 = four octaves
                y.split.at (std::exp2 (y.oct[1].step (y.oct[0].step (to, k16), k16)));      // in octaves: in Hz a low split would shoot upwards, and with it the phase of the whole way
                y.sub.a1 = y.split.l.a1; y.sub.a2 = y.split.l.a2; y.sub.a3 = y.split.l.a3;
            }
            float loL, loR, hiL, hiR; const size_t j = (size_t) i; y.split.process (b.l[i], wide ? b.r[i] : b.l[i], loL, loR, hiL, hiR);
            if (turnSub) { float lo, hi; y.sub.process (subTmp[j], lo, hi); subTmp[j] = lo + hi; }
            const float mid = 0.5f * (hiL + hiR), side = 0.5f * (hiL - hiR);
            switch (band)
            {
                case bandHigh: partL[j] = hiL; partR[j] = hiR; restL[j] = loL; restR[j] = loR; break;
                case bandLow:  partL[j] = loL; partR[j] = loR; restL[j] = hiL; restR[j] = hiR; break;
                case bandMid:  partL[j] = partR[j] = mid; restL[j] = loL + side; restR[j] = loR - side; break;
                default:       partL[j] = partR[j] = side; restL[j] = loL + mid; restR[j] = loR + mid; break;
            }
        }
        FxBlock s = b; s.whole = true; s.l = partL.data(); s.r = wide ? partR.data() : nullptr; place (id, s, c, on, false);
        float *rl = restL.data(), *rr = restR.data();
        if (id == fxDrive) { y.lateL.process (rl, n); y.lateR.process (rr, n); }
        if (b.wetOnly) { times (rl, pass.data(), n); times (rr, pass.data(), n); }      // on a way such a module gives its effect alone: the rest passes only while the place is switched off
        else if (ran == fxMultiDrive || ran == fxPress || ran == fxTremolo) { const int unit = ran; const float* w = ranShare; turnLike (unit, turns[0], rl, wide ? rr : nullptr, b, c, w); if (turnSub) turnLike (unit, turns[1], subTmp.data(), nullptr, b, c, w); }
        const float flip = band == bandSide ? -1.0f : 1.0f; const float* pr = band == bandSide ? partL.data() : partR.data();      // the sides stay sides: whatever the effect makes of them is gone in mono
        for (int i = 0; i < n; ++i) { b.l[i] = rl[i] + partL[(size_t) i]; if (wide) b.r[i] = rr[i] + flip * pr[i]; }
        if (id == fxDrive && haveSub) addSub (b);
    }

    void run (int unit, const FxBlock& in, const FxClassic& c) noexcept
    {
        FxBlock b = in;
        if (b.r == nullptr && unit > fxHall) { std::copy_n (b.l, b.n, monoR.begin()); b.r = monoR.data(); }
        switch (unit)
        {
            case fxDrive: runDrive (b, c); break;
            case fxEcho:  runEcho (b, c); break;
            case fxSpace: space.process (b.l, b.r, b.n, c.chorusMode, c.chorusMix, c.disp, b.whole ? 0.0f : c.xoverHz, b.space); break;
            case fxHall:  reverb.process (b.l, b.r, b.n, c.revMix, c.revTime, c.revDamp, c.revPre, c.revLow, nullptr, b.revTime); break;
            case uHall2:  hall2.process (b.l, b.r, b.n, hall2Params (b, c)); break;
            case uEcho2:  echo2.process (b.l, b.r, b.n, echo2Params (b, c)); break;
            case uPitch:  pitched.process (b.l, b.r, b.n, pitchParams (b, c)); break;
            case fxBody:  body.process (b.l, b.r, b.n, bodyParams (b)); break;
            case fxChord: chord.process (b.l, b.r, b.n, chordParams (b)); break;
            case fxMelody: runMelody (b); break;
            case fxMultiDrive: { const float* v = b.v; MultiDriveParams p; p.lo = v[pMbdLo]; p.mid = v[pMbdMid]; p.hi = v[pMbdHi]; p.f1 = c.xoverHz; p.f2 = v[pMbdF2]; p.mix = v[pMbdMix]; multi.process (b.l, b.r, b.n, p); break; }
            case fxCrush: { const float* v = b.v; CrusherParams p; p.mix = v[pCrushMix]; p.bits = v[pCrushBits]; p.rate = v[pCrushRate]; p.dither = v[pCrushDither]; p.cleanBass = v[pCrushClean] > 0.5f; p.bassHz = bassOf (b); p.rateMod = b.mod[fmCrushRate]; p.bitsMod = b.mod[fmCrushBits]; crush.process (b.l, b.r, b.n, p); break; }
            case fxComp:  { const float* v = b.v; CompParams p; p.mix = v[pCoMix]; p.thresh = v[pCoThresh]; p.ratio = v[pCoRatio]; p.att = v[pCoAtt]; p.rel = v[pCoRel]; p.scHp = v[pCoHp]; p.makeup = v[pCoMakeup]; comp.process (b.l, b.r, b.n, p); break; }
            case fxPress: { const float* v = b.v; PressParams p; p.depth = v[pPrDepth]; p.time = v[pPrTime]; p.up = v[pPrUp]; p.dn = v[pPrDn]; p.gain[0] = v[pPrLo]; p.gain[1] = v[pPrMid]; p.gain[2] = v[pPrHi]; press.process (b.l, b.r, b.n, p); break; }
            case fxTransient: { const float* v = b.v; trans.process (b.l, b.r, b.n, { v[pTsAtt], v[pTsSus], v[pTsSpeed] }); break; }
            case fxEq:    { const float* v = b.v; EqParams p; p.hz[0] = v[pEq1Hz]; p.db[0] = v[pEq1Db]; p.hz[1] = v[pEq2Hz]; p.db[1] = v[pEq2Db]; p.q[1] = v[pEq2Q]; p.hz[2] = v[pEq3Hz]; p.db[2] = v[pEq3Db]; p.q[2] = v[pEq3Q]; p.hz[3] = v[pEq4Hz]; p.db[3] = v[pEq4Db]; eq.process (b.l, b.r, b.n, p); break; }
            case fxPhaser: { const float* v = b.v; PhaserParams p; p.mix = v[pPhMix]; p.rate = v[pPhRate]; p.depth = v[pPhDepth]; p.fb = v[pPhFb]; p.hz = v[pPhFreq]; p.twelve = v[pPhStages] > 0.5f; p.sync = (int) v[pPhSync]; p.bassHz = bassOf (b); p.hzMod = b.mod[fmPhaserFreq]; phaser.process (b, p); break; }
            case fxFlanger: { const float* v = b.v; FlangerParams p; p.mix = v[pFlMix]; p.rate = v[pFlRate]; p.depth = v[pFlDepth]; p.fb = v[pFlFb]; p.zero = v[pFlTzf] > 0.5f; p.ms = v[pFlManual]; p.bassHz = bassOf (b); p.depthMod = b.mod[fmFlangDepth]; flanger.process (b, p); break; }
            case uChorus2:                                                // the disperser of the older stage stays in front of it
            {
                space.process (b.l, b.r, b.n, 0, 0.0f, c.disp, b.whole ? 0.0f : c.xoverHz, nullptr);
                const float* v = b.v; Chorus2Params p; p.kind = (int) v[pChorusExt]; p.mix = c.chorusMix; p.rate = v[pCh2Rate]; p.depth = v[pCh2Depth]; p.tone = v[pCh2Tone]; p.bassHz = bassOf (b); p.mixMod = b.space; chorus2.process (b, p); break;
            }
            case fxRotor: { const float* v = b.v; RotorParams p; p.mix = v[pRotMix]; p.speed = (int) v[pRotSpeed]; p.drive = v[pRotDrive]; p.bal = v[pRotBal]; p.spread = v[pRotSpread]; p.bassHz = bassOf (b); p.speedMod = b.mod[fmRotor]; rotor.process (b, p); break; }
            case fxShifter: { const float* v = b.v; ShifterParams p; p.mix = v[pShMix]; p.hz = v[pShHz]; p.fine = v[pShFine]; p.fb = v[pShFb]; p.stereo = v[pShStereo] > 0.5f; p.bassHz = bassOf (b); p.mod = b.mod[fmShift]; p.time = v[xShTime]; p.blur = v[xShBlur]; p.timeMod = b.mod[fmShTime]; p.blurMod = b.mod[fmShBlur]; shifter.process (b, p); break; }
            case fxTremolo: { const float* v = b.v; TremoloParams p; p.depth = v[pTrDepth]; p.rate = v[pTrRate]; p.sync = (int) v[pTrSync]; p.mode = (int) v[pTrMode]; p.shape = v[pTrShape]; p.bassHz = bassOf (b); p.depthMod = b.mod[fmTrem]; trem.process (b, p); break; }
            case fxSpectral: spectral.process (b, spectralParams (b)); break;
            case fxGranular: grains.process (b, grainParams (b)); break;
            case fxRoom: { const float* v = b.v; RoomParams p; p.mix = v[pCvMix]; p.pre = 0.001f * v[pCvPre]; p.bassHz = bassOf (b); p.wetOnly = b.wetOnly; p.mixMod = b.mod[fmRoom]; room.process (b.l, b.r, b.n, p); break; }
            case fxFilter: { const float* v = b.v; FilterFxParams p; p.kind = (int) v[wFfKind]; p.hz = v[wFfHz]; p.res = v[wFfRes]; p.var = v[wFfVar]; p.drive = v[wFfDrive]; p.mix = v[wFfMix]; p.hzMod = b.mod[fmFilterHz]; p.varMod = b.mod[fmFilterVar]; filter2.process (b.l, b.r, b.n, p); break; }
            case fxTool: tool.process (b.l, b.r, b.n, toolParams (b)); break;
            case fxDrive2: { const float* v = b.v; Drive2Params p; p.kind = (int) v[wZrType]; p.amt = v[wZrAmt]; p.bias = v[wZrBias]; p.mix = v[wZrMix]; p.hp = v[wZrHp]; p.gain = v[wZrGain]; p.amtMod = b.mod[fmDrive2]; drive2.process (b.l, b.r, b.n, p); break; }
            case fxEq2:   { const float* v = b.v; EqParams p; p.hz[0] = v[wEq1Hz]; p.db[0] = v[wEq1Db]; p.hz[1] = v[wEq2Hz]; p.db[1] = v[wEq2Db]; p.q[1] = v[wEq2Q]; p.hz[2] = v[wEq3Hz]; p.db[2] = v[wEq3Db]; p.q[2] = v[wEq3Q]; p.hz[3] = v[wEq4Hz]; p.db[3] = v[wEq4Db]; eq2.process (b.l, b.r, b.n, p); break; }
            default: break;
        }
    }

    static ToolParams toolParams (const FxBlock& b) noexcept { const float* v = b.v; ToolParams p; p.hp = v[wUtHp]; p.lp = v[wUtLp]; p.mono = v[wUtMono]; p.width = v[wUtWidth]; p.pan = v[wUtPan]; p.flipL = v[wUtFlipL] > 0.5f; p.flipR = v[wUtFlipR] > 0.5f; p.gain = v[wUtGain]; return p; }
    static Reverb2Params hall2Params (const FxBlock& b, const FxClassic& c) noexcept
    {
        Reverb2Params p; const float* v = b.v; p.mix = c.revMix; p.time = c.revTime; p.damp = c.revDamp; p.preMs = c.revPre; p.lowHz = c.revLow; p.bassHz = bassOf (b);
        p.character = (int) v[pRev2Char]; p.size = v[pRev2Size]; p.er = v[pRev2Er]; p.mod = v[pRev2Mod]; p.lo = v[pRev2Lo]; p.hiHz = v[pRev2Hi]; p.shim = v[pRev2Shim]; p.freeze = v[pRev2Freeze] > 0.5f;
        p.wetOnly = b.wetOnly; p.timeMod = b.revTime; p.sizeMod = b.mod[fmSize]; p.shimMod = b.mod[fmShim]; return p;
    }

    static SpectralFxParams spectralParams (const FxBlock& b) noexcept
    {
        SpectralFxParams p; const float* v = b.v; p.mode = (int) v[pSpMode]; p.when = (int) v[pSpWhen]; p.sync = (int) v[pSpSync]; p.steps = (int) (v[pSpSteps] + 0.5f); p.pattern = (int) v[pSpPattern]; p.mix = v[pSpMix]; p.life = v[pSpAmt];
        p.tilt = v[pSpTilt]; p.fb = v[pSpFb]; p.time = v[pSpTime]; p.freeze = v[pSpFreeze] > 0.5f; p.bassHz = bassOf (b); p.wetOnly = b.wetOnly; p.mixMod = b.mod[fmSpectral]; return p;
    }
    static GrainParams grainParams (const FxBlock& b) noexcept
    {
        GrainParams p; const float* v = b.v; p.mix = v[pGrMix]; p.size = 0.001f * v[pGrSize]; p.dens = v[pGrDens]; p.pitch = v[pGrPitch]; p.spray = v[pGrSpray]; p.rev = v[pGrRev]; p.fb = v[pGrFb]; p.oct = v[pGrOct]; p.sync = (int) v[pGrSync];
        p.bassHz = bassOf (b); p.wetOnly = b.wetOnly; p.sizeMod = b.mod[fmGrainSize]; p.densMod = b.mod[fmGrainDens]; return p;
    }
    static BodyParams bodyParams (const FxBlock& b) noexcept
    {
        BodyParams p; const float* v = b.v; p.mix = v[pBoMix]; p.decay = v[pBoDecay]; p.morph = v[pBoMorph]; p.drift = v[pBoAuto]; p.tune = v[pBoTune]; p.diffuse = v[pBoDiff]; p.bassHz = bassOf (b);
        p.wetOnly = b.wetOnly; p.morphMod = b.mod[fmBodyMorph]; return p;
    }
    static ChordParams chordParams (const FxBlock& b) noexcept
    {
        ChordParams p; const float* v = b.v; p.mix = v[pChMix]; p.decay = v[pChDecay]; p.strings = v[pChSymp]; p.stiff = v[pChStiff]; p.hold = v[pChHold] > 0.5f; p.bassHz = bassOf (b);
        p.wetOnly = b.wetOnly; p.mixMod = b.mod[fmChord]; p.e = b.chord; p.events = b.chordEvents; p.pos = b.pos; return p;
    }
    // The echo notes are played by the engine; here they join the signal, so the effects behind this place work on them and those in front do not
    void runMelody (const FxBlock& b) noexcept
    {
        if (b.melodyL == nullptr) return;
        for (int i = 0; i < b.n; ++i)
        {
            if (melodyCount == 0) melodyMix.to (b.v[pMeMix], melodyCoef);
            melodyCount = (melodyCount + 1) & 15; b.l[i] += melodyMix.v * b.melodyL[i]; if (b.r != nullptr) b.r[i] += melodyMix.v * b.melodyR[i]; melodyMix.next();
        }
    }

    Echo2Params echo2Params (const FxBlock& b, const FxClassic& c) noexcept
    {
        Echo2Params p; const float* v = b.v; p.kind = (int) v[pEchoEngine]; p.time = c.echo.timeSec; p.fb = c.echo.feedback; p.lp = c.echo.lpHz; p.hp = c.echo.hpHz; p.mix = c.echo.mix;
        p.offset = c.echoOffset; p.pingPong = c.pingPong; p.bassHz = bassOf (b); p.wetOnly = b.wetOnly; p.age = v[pEcho2Age]; p.diff = v[pEcho2Diff]; p.sat = v[pEcho2Sat]; p.heads = (int) v[pEcho2Heads];
        p.duck = ducking (b, c); p.mixMod = b.echoMix; p.fbMod = b.echoFb; p.timeMod = b.echoTime; p.ageMod = b.mod[fmAge]; return p;
    }

    PitchEchoParams pitchParams (const FxBlock& b, const FxClassic& c) noexcept
    {
        PitchEchoParams p; const float* v = b.v; p.time = c.echo.timeSec; p.fb = c.echo.feedback; p.lp = c.echo.lpHz; p.hp = c.echo.hpHz; p.mix = c.echo.mix; p.offset = c.echoOffset; p.pingPong = c.pingPong; p.synced = c.echoSynced; p.bassHz = bassOf (b);
        p.pitch = v[pEcho2Pitch]; p.wetOnly = b.wetOnly; p.duck = ducking (b, c); p.mixMod = b.echoMix; p.fbMod = b.echoFb; p.timeMod = b.echoTime; p.pitchMod = b.mod[fmEchoPitch]; return p;
    }

    void addSub (const FxBlock& b) noexcept       // clean sub: past the distortion, delayed by the same latency so it stays in phase
    {
        subDelay.process (subTmp.data(), b.n); add (b.l, subTmp.data(), b.n); add (b.r, subTmp.data(), b.n);
    }

    // The drawn curve may change while it sounds: the new one is made in the place that is not in use and faded in like another kind. A change during such a fade waits for its end, to the sample.
    void runDrive (const FxBlock& b, const FxClassic& c) noexcept
    {
        if ((int) b.v[pDriveExt] != 7) { driveFor (b, c, 0); return; }
        for (int at = 0; at < b.n;)
        {
            const CurveShape& to = b.drawn != nullptr ? *b.drawn : CurveShape {}; int m = b.n - at; const bool other = ! drawnIn || ! sameCurve (to, drawnOf);
            if (other && (! drawnIn || distL.fading() == 0)) { drawnAt ^= 1; drawnOf = to; drawnIn = true; drawn[drawnAt].make ([&to] (float p) { return to.at (p); }); }
            else if (other) m = std::min (m, distL.fading());
            driveFor (b.at (at, m), c, 9 + drawnAt); at += m;
        }
    }
    void driveFor (const FxBlock& b, const FxClassic& c, int own) noexcept
    {
        float *ch0 = b.l, *ch1 = b.r; const int n = b.n;
        const int ext = (int) b.v[pDriveExt], mode = own > 0 ? own : ext >= 1 && ext <= 6 ? 2 + ext : c.driveMode;       // the reserved entries mean Classic
        distL.setTone (c.tone); distL.setCharacter (c.aa, c.bias, c.fb, c.comp); distR.setTone (c.tone); distR.setCharacter (c.aa, c.bias, c.fb, c.comp);
        // LR4 split: the band below the crossover bypasses the distortion (dry, mono by construction) and is added back delayed by the oversampler latency
        const bool dry = c.dryBass && ! b.whole;
        if (dry && ! xoWasOn) { xoL.reset(); xoR.reset(); lowDelayL.reset(); lowDelayR.reset(); }
        xoWasOn = dry;
        if (dry)
            for (int i = 0; i < n; ++i)
            {
                if (xoCount == 0) { xoverCur += (c.xoverHz - xoverCur) * xoCoef; xoL.setFreq (xoverCur, sr); xoR.setFreq (xoverCur, sr); }
                xoCount = (xoCount + 1) & 15;
                float lo, hi;
                xoL.process (ch0[i], lo, hi); ch0[i] = hi; lowBufL[(size_t) i] = lo;
                if (ch1 != nullptr) { xoR.process (ch1[i], lo, hi); ch1[i] = hi; lowBufR[(size_t) i] = lo; }
            }
        distL.process (ch0, n, c.drive, mode, 0, b.drive);
        if (ch1 != nullptr) distR.process (ch1, n, c.drive, mode, 0, b.drive);
        if (dry)
        {
            lowDelayL.process (lowBufL.data(), n); add (ch0, lowBufL.data(), n);
            if (ch1 != nullptr) { lowDelayR.process (lowBufR.data(), n); add (ch1, lowBufR.data(), n); }
        }
    }

    // wet ducking while a key is held (per sample, from the engine's gate flag); null = none
    const float* ducking (const FxBlock& b, const FxClassic& c) noexcept
    {
        const bool off = c.duckDb <= 0.05f;
        if (b.gate == nullptr || (off && duckCur > 0.99999f) || ! (b.wetOnly || c.echo.mix > 0.0f || b.echoModUsed)) { duckCur = 1.0f; return nullptr; }      // turned off while a key is held: back to full level at the usual speed, not in one step
        const float lin = off ? 1.0f : std::pow (10.0f, -c.duckDb * 0.05f), ca = (float) (1.0 - std::exp (-1.0 / (0.008 * sr))), cr = (float) (1.0 - std::exp (-1.0 / (0.25 * sr)));
        for (int i = 0; i < b.n; ++i) { const float t = b.gate[i] > 0.5f ? lin : 1.0f; duckCur += (t - duckCur) * (t < duckCur ? ca : cr); duck[(size_t) i] = duckCur; }
        return duck.data();
    }
    void runEcho (const FxBlock& b, const FxClassic& c) noexcept
    {
        EchoParams ep = c.echo; if (b.wetOnly) ep.mix = 1.0f;
        echoL.setParams (ep); const float* duckP = ducking (b, c); const int n = b.n;
        if (b.wetOnly) { std::copy_n (b.l, n, wetL.begin()); if (b.r != nullptr) std::copy_n (b.r, n, wetR.begin()); }
        if (b.r != nullptr && c.pingPong) { echoR.setParams (ep); Echo::processPingPong (echoL, echoR, b.l, b.r, n, duckP, b.echoMix, b.echoFb, b.echoTime); }
        else
        {
            echoL.process (b.l, n, duckP, b.echoMix, b.echoFb, b.echoTime);
            if (b.r != nullptr) { auto er = ep; er.timeScale = 1.0f + c.echoOffset; echoR.setParams (er); echoR.process (b.r, n, duckP, b.echoMix, b.echoFb, b.echoTime); }
        }
        if (b.wetOnly) for (int i = 0; i < n; ++i) { b.l[i] -= wetL[(size_t) i]; if (b.r != nullptr) b.r[i] -= wetR[(size_t) i]; }
    }

    static float bassOf (const FxBlock& b) noexcept { return b.whole ? 0.0f : b.v[pBassHz]; }
    // --- ways A and B: what the engine sends, high-pass (20 Hz = none), 38 samples of delay unless the distortion stands here, the places of the way, level back
    struct Way
    {
        std::vector<float> l, r; SampleDelay headL, headR; Tpt2 hpL, hpR; FxGlide hz; double a1 = 1, a2 = 0, a3 = 0; float hp = -1.0f, level = -1.0f; bool live = false, fresh = true;
        void reset (bool all) noexcept { headL.reset(); headR.reset(); hpL = hpR = {}; if (all) { hz.reset(); hp = level = -1.0f; live = false; fresh = true; } }
    };
    void runWay (int which, const FxBlock& b, const FxClassic& c, const float* g) noexcept
    {
        Way& y = ways[which]; const int n = b.n; int last = -1, drive = -1; for (int k = 0; k < kFxSlots; ++k) if (now.slot[k] != fxOff && now.way[k] == which + 1) { last = k; if (now.slot[k] == fxDrive) drive = k; }
        // fed means: something other than zeros. A buffer of zeros (the end of a fade that shares the block) must not wake the way, or it would depend on the block size
        bool fed = y.live || last >= 0; if (! fed && b.wayL[which] != nullptr) for (int i = 0; i < n && ! fed; ++i) fed = b.wayL[which][i] != 0.0f || b.wayR[which][i] != 0.0f;
        if (fed) y.live = true;          // once in use it goes on until the next set of effects: silence in, silence out
        if (! y.live) return;
        if (b.wayL[which] != nullptr) { std::copy_n (b.wayL[which], n, y.l.begin()); std::copy_n (b.wayR[which], n, y.r.begin()); } else { std::fill_n (y.l.begin(), n, 0.0f); std::fill_n (y.r.begin(), n, 0.0f); }
        const float hzTo = b.v[wWayAHp + which], hpTo = hzTo > 20.01f ? 1.0f : 0.0f, co = fxCoef (0.01, sr); if (y.hp < 0.0f) y.hp = hpTo;
        for (int i = 0; i < n; ++i)
        {
            if (((clock + (uint32_t) i) & 15u) == 0 || y.fresh) { y.fresh = false; const double w = std::tan (3.14159265358979 * (double) y.hz.step (hzTo, fxCoef (0.02, sr, 16)) / sr); y.a1 = 1.0 / (1.0 + w * (w + 1.41421356237)); y.a2 = w * y.a1; y.a3 = w * y.a2; }
            y.hp += (hpTo - y.hp) * co; if (std::abs (hpTo - y.hp) < 1.0e-5f) y.hp = hpTo;
            double lp, hp; float& l = y.l[(size_t) i]; float& r = y.r[(size_t) i]; const float q = g != nullptr ? g[i] : 1.0f;
            y.hpL.process ((double) l, y.a1, y.a2, y.a3, lp, hp); l = q * (y.hp >= 1.0f ? (float) hp : l + y.hp * ((float) hp - l));
            y.hpR.process ((double) r, y.a1, y.a2, y.a3, lp, hp); r = q * (y.hp >= 1.0f ? (float) hp : r + y.hp * ((float) hp - r));
        }
        FxBlock s = b; s.l = y.l.data(); s.r = b.r != nullptr ? y.r.data() : nullptr; s.late = drive < 0 ? lat : 0;
        if (drive < 0) { y.headL.process (y.l.data(), n); y.headR.process (y.r.data(), n); }
        bool first = true;
        for (int k = 0; k <= last; ++k)
        {
            const int id = now.slot[k]; if (id == fxOff || now.way[k] != which + 1) continue;
            if (g != nullptr && ! first) { times (s.l, g, n); times (s.r, g, n); }
            first = false; s.wetOnly = fxWetAlone (id) && ! now.thru[k]; placeBand (k, s, c, false, false); s.wetOnly = false; if (id == fxDrive) s.late = lat;
        }
        const float base = b.v[wWayA + which]; if (y.level < 0.0f) y.level = std::min (1.0f, std::max (0.0f, base + b.m (fmWayA + which, 0)));
        for (int i = 0; i < n; ++i)
        {
            const float to = std::min (1.0f, std::max (0.0f, base + b.m (fmWayA + which, i))); y.level += (to - y.level) * co; if (std::abs (to - y.level) < 1.0e-6f) y.level = to;
            b.l[i] += y.level * y.l[(size_t) i]; if (b.r != nullptr) b.r[i] += y.level * y.r[(size_t) i];
        }
    }

    // --- send way: tap, high-pass, level, one module that gives its wet signal alone, added behind the last place
    void tap (const FxBlock& b, bool late) noexcept                      // late: the distortion comes behind the tap, so the send has to wait for its latency
    {
        std::copy_n (b.l, b.n, sendL.begin()); std::copy_n (b.r != nullptr ? b.r : b.l, b.n, sendR.begin());
        if (late) { tapL.process (sendL.data(), b.n); tapR.process (sendR.data(), b.n); }
    }
    void runSend (const FxBlock& b, const FxClassic& c, const float* g) noexcept
    {
        const int n = b.n; const float to = b.v[pSendLvl], co = fxCoef (0.01, sr);
        if (sendLvl < 0.0f) sendLvl = to;
        for (int i = 0; i < n; ++i)
        {
            if (sendCount == 0) { const double w = std::tan (3.14159265358979 * (double) sendHz.step (b.v[pSendHp], fxCoef (0.02, sr, 16)) / sr); sa1 = 1.0 / (1.0 + w * (w + 1.41421356237)); sa2 = w * sa1; sa3 = w * sa2; }
            sendCount = (sendCount + 1) & 15; sendLvl += (to - sendLvl) * co; double lp, hp; const float q = sendLvl * (g != nullptr ? g[i] : 1.0f);
            sendHpL.process ((double) sendL[(size_t) i], sa1, sa2, sa3, lp, hp); sendL[(size_t) i] = q * (float) hp;
            sendHpR.process ((double) sendR[(size_t) i], sa1, sa2, sa3, lp, hp); sendR[(size_t) i] = q * (float) hp;
        }
        FxBlock s = b; s.l = sendL.data(); s.r = sendR.data(); s.wetOnly = true; s.late = lat;
        const float* w = nullptr; const int u = advance (now.send, true, unitOf (now.send, b.v, true), s, c, s.l, s.r, w);
        if (u == 0) return;
        run (u, s, c);
        if (w != nullptr) { times (s.l, w, n); times (s.r, w, n); }
        add (b.l, s.l, n); add (b.r, s.r, n);
    }

    float keptV[kNumFxValues] {}; FxClassic keptC; int loadSeen = 0;      // the values of the last block, for the moment before a new set starts
    double sr = 48000.0; int lat = 38, fadeLen = 240, warmLen = 324, holdLen = 48, onLen = 480;
    FxRouting now; bool fresh = true; Phase phase = Phase::idle; int pos = 240, hold = 0;
    State state[kNumFxModules]; FxCleaner cleaner[kNumUnits]; bool dirty[kNumUnits] {}, running[kNumUnits] {};      // dirty: lines not clean yet, wait: samples until they are
    int wait[kNumUnits] {};
    std::vector<float> lowBufL, lowBufR, duck, gap, share, subTmp, sendL, sendR, keepL, keepR, monoR, wetL, wetR, partL, partR, restL, restR, roundL, roundR, pass;
    Distortion distL, distR; Echo echoL, echoR; Space space; Reverb reverb; Reverb2 hall2; Echo2 echo2; MultiDrive multi; Crusher crush; Compressor comp; Press press; Transients trans; Eq4 eq; Phaser phaser; Flanger flanger; Chorus2 chorus2; Rotor rotor; Shifter shifter; Tremolo trem; SpectralFx spectral; Grains grains; PitchEcho pitched; RoomReverb room; BodyReverb body; ChordReverb chord; FxSlide melodyMix; float melodyCoef = 0.05f; int melodyCount = 0;                    // L and R run the same chain (identical for mono signals)
    SampleDelay subDelay, lowDelayL, lowDelayR, headL, headR, dryL, dryR, tapL, tapR;
    Lr4 xoL, xoR; float xoverCur = 150.0f, xoCoef = 0.01f, duckCur = 1.0f; int xoCount = 0; bool xoWasOn = false;
    Band bands[kFxSlots]; Turn turns[2]; int ran = 0; const float* ranShare = nullptr;      // ran, ranShare: what the last place() ran, and its share
    Way ways[2]; uint32_t clock = 0;                                        // clock: samples since the last reset, the grid of the ways
    FilterFx filter2; Tool tool; Drive2 drive2; Eq4 eq2; DrawnCurve drawn[2]; CurveShape drawnOf; int drawnAt = 0; bool drawnIn = false;
    Tpt2 sendHpL, sendHpR; FxGlide sendHz; float sendLvl = -1.0f; int sendCount = 0; double sa1 = 1, sa2 = 0, sa3 = 0;
};
}
