#pragma once
// The parameters of the order "Hybrid 3" (docs/Hybrid-Plan.md, section 6), appended in one go behind those of "Hybrid 2" (behind the loop over kKoParams). One table for layout, cached pointers,
// reset by the programs 0-2, Smart Dice, effect templates and editor. NEVER reorder, rename, or change a range, a default or the length of a list: hosts store automation as a fraction of the
// range. Lists carry spare entries for that reason; a spare entry sounds like entry 0 and the editor does not offer it. Later orders need a table of their own behind this one.
// The effect chain reads one array of values: kFxParams first, this table behind it, then the first ten of kPlParams ("Original mitgeben", Hybrid 4) and the last three of kC6Params (Hybrid 5b). The enum counts on from there, so v[wSplit]
// stands beside v[pBassHz].
#include "CoreParams3.h"

namespace wts
{
enum WaP { wSlot6 = kNumFxParams, wSlot7, wSlot8, wSlot9, wOn6, wOn7, wOn8, wOn9, wWay0, wWay1, wWay2, wWay3, wWay4, wWay5, wWay6, wWay7, wWay8, wWay9,
           wBand0, wBand1, wBand2, wBand3, wBand4, wBand5, wBand6, wBand7, wBand8, wBand9, wSplit, wWayA, wWayB, wWayAHp, wWayBHp,
           wSaO1, wSaO2, wSaO3, wSaSpc, wSaKorn, wSaNoise, wSaSum, wSbO1, wSbO2, wSbO3, wSbSpc, wSbKorn, wSbNoise, wSbSum,
           wFfKind, wFfHz, wFfRes, wFfVar, wFfDrive, wFfMix, wUtHp, wUtLp, wUtMono, wUtWidth, wUtPan, wUtFlipL, wUtFlipR, wUtGain,
           wZrType, wZrAmt, wZrBias, wZrMix, wZrHp, wZrGain, wEqOn, wEq1Hz, wEq1Db, wEq2Hz, wEq2Db, wEq2Q, wEq3Hz, wEq3Db, wEq3Q, wEq4Hz, wEq4Db,
           wF1Fm, wF1FmSrc, wF1FmRatio, wUniLow, kEndWa };                                          // the last four belong to the voice: effect templates leave them alone
enum FxC6 { xShTime = (int) kEndWa + kFxSlots, xShBlur, xFront, kNumFxValues };
static_assert ((int) kNumFxValues - (int) xShTime == kNumFxC6);
inline constexpr int kNumWaParams = (int) kEndWa - (int) kNumFxParams, kFirstVoiceWa = wF1Fm, kNumWaySources = 7;

enum FxWay { wayMain, wayA, wayB, kNumFxWays };
enum FxBand { bandAll, bandHigh, bandLow, bandMid, bandSide, kNumFxBands };
enum FmSource { fsSine, fsOsc1, fsOsc2, fsOsc3, kNumFmSources };

namespace wan     // texts of the choices
{
inline constexpr const char* way[] { "Haupt", "Weg A", "Weg B" };
inline constexpr const char* band[] { "Alles", "Nur H\xc3\xb6hen", "Nur Tiefen", "Nur Mitte", "Nur Seiten" };
inline constexpr const char* fm[] { "Eigener Sinus", "Oszillator 1", "Oszillator 2", "Oszillator 3" };
// the kinds of the voice filters (enum FilterKind); where those say "Aus", the module is a plain low-pass
inline constexpr const char* filter[] { "Tiefpass 12", "Kerbe", "Glocke", "Tiefpass 24", "Hochpass 24", "Bandpass 24", "Wandler", "Kamm hell", "Kamm hohl", "Diffusor", "Vokal", "Diode", "Phaser-Kette", "Abtaster", "Ring", "Leiter genau", "Leiter sauber", "Formwandler", "Farbe", "Inverter", "Doppelkamm" };
// the kinds of the drive per note that need no note
inline constexpr const char* drive[] { "Aus", "R\xc3\xb6hre", "Band", "Diode", "Hart" };
}
#define WTS_L(n) wan::n, (int) std::size (wan::n)
#define WTS_SLOT(id, name) { id, name, FxKind::choice, 0, 0, fxOff, kFxModuleNames, kNumFxModules, kFxSlotList }
#define WTS_WAY(id, name) { id, name, FxKind::choice, 0, 0, wayMain, WTS_L (way), kSmallList }
#define WTS_BAND(id, name) { id, name, FxKind::choice, 0, 0, bandAll, WTS_L (band), kSmallList }
inline constexpr FxParamDef kWaParams[] = {
    WTS_SLOT ("fx_slot6", "FX Slot 7"), WTS_SLOT ("fx_slot7", "FX Slot 8"), WTS_SLOT ("fx_slot8", "FX Slot 9"), WTS_SLOT ("fx_slot9", "FX Slot 10"),
    { "fx_on6", "FX Slot 7 On", FxKind::toggle, 0, 1, 1 }, { "fx_on7", "FX Slot 8 On", FxKind::toggle, 0, 1, 1 }, { "fx_on8", "FX Slot 9 On", FxKind::toggle, 0, 1, 1 }, { "fx_on9", "FX Slot 10 On", FxKind::toggle, 0, 1, 1 },
    WTS_WAY ("fx_way0", "FX Slot 1 Way"), WTS_WAY ("fx_way1", "FX Slot 2 Way"), WTS_WAY ("fx_way2", "FX Slot 3 Way"), WTS_WAY ("fx_way3", "FX Slot 4 Way"), WTS_WAY ("fx_way4", "FX Slot 5 Way"),
    WTS_WAY ("fx_way5", "FX Slot 6 Way"), WTS_WAY ("fx_way6", "FX Slot 7 Way"), WTS_WAY ("fx_way7", "FX Slot 8 Way"), WTS_WAY ("fx_way8", "FX Slot 9 Way"), WTS_WAY ("fx_way9", "FX Slot 10 Way"),
    WTS_BAND ("fx_band0", "FX Slot 1 Band"), WTS_BAND ("fx_band1", "FX Slot 2 Band"), WTS_BAND ("fx_band2", "FX Slot 3 Band"), WTS_BAND ("fx_band3", "FX Slot 4 Band"), WTS_BAND ("fx_band4", "FX Slot 5 Band"),
    WTS_BAND ("fx_band5", "FX Slot 6 Band"), WTS_BAND ("fx_band6", "FX Slot 7 Band"), WTS_BAND ("fx_band7", "FX Slot 8 Band"), WTS_BAND ("fx_band8", "FX Slot 9 Band"), WTS_BAND ("fx_band9", "FX Slot 10 Band"),
    { "fx_split", "FX Band Split (Hz)", FxKind::logarithmic, 60, 6000, 200 },
    { "way_a", "Way A Level", FxKind::linear, 0, 1, 1 }, { "way_b", "Way B Level", FxKind::linear, 0, 1, 1 }, { "way_a_hp", "Way A Highpass (Hz)", FxKind::logarithmic, 20, 1000, 150 }, { "way_b_hp", "Way B Highpass (Hz)", FxKind::logarithmic, 20, 1000, 150 },
    { "sa_o1", "Way A From Osc 1", FxKind::linear, 0, 1, 0 }, { "sa_o2", "Way A From Osc 2", FxKind::linear, 0, 1, 0 }, { "sa_o3", "Way A From Osc 3", FxKind::linear, 0, 1, 0 }, { "sa_spc", "Way A From Sample", FxKind::linear, 0, 1, 0 },
    { "sa_korn", "Way A From Grains", FxKind::linear, 0, 1, 0 }, { "sa_noise", "Way A From Noise", FxKind::linear, 0, 1, 0 }, { "sa_sum", "Way A From Voice", FxKind::linear, 0, 1, 0 },
    { "sb_o1", "Way B From Osc 1", FxKind::linear, 0, 1, 0 }, { "sb_o2", "Way B From Osc 2", FxKind::linear, 0, 1, 0 }, { "sb_o3", "Way B From Osc 3", FxKind::linear, 0, 1, 0 }, { "sb_spc", "Way B From Sample", FxKind::linear, 0, 1, 0 },
    { "sb_korn", "Way B From Grains", FxKind::linear, 0, 1, 0 }, { "sb_noise", "Way B From Noise", FxKind::linear, 0, 1, 0 }, { "sb_sum", "Way B From Voice", FxKind::linear, 0, 1, 0 },
    // module 22: filter
    { "ffx_kind", "FX Filter Kind", FxKind::choice, 0, 0, 0, WTS_L (filter), kFilterList }, { "ffx_hz", "FX Filter Cutoff (Hz)", FxKind::logarithmic, 20, 20000, 1000 }, { "ffx_res", "FX Filter Resonance", FxKind::linear, 0, 1, 0.3f },
    { "ffx_var", "FX Filter Var", FxKind::linear, 0, 1, 0.5f }, { "ffx_drv", "FX Filter Drive", FxKind::linear, 0, 1, 0 }, { "ffx_mix", "FX Filter Mix", FxKind::linear, 0, 1, 0 },
    // module 23: tool. 20 Hz and 20 kHz switch the two filters off
    { "util_hp", "Tool Highpass (Hz)", FxKind::logarithmic, 20, 1000, 20 }, { "util_lp", "Tool Lowpass (Hz)", FxKind::logarithmic, 200, 20000, 20000 }, { "util_mono", "Tool Mono Below (Hz)", FxKind::linear, 0, 400, 0 },
    { "util_width", "Tool Width (%)", FxKind::linear, 0, 200, 100 }, { "util_pan", "Tool Pan", FxKind::linear, -1, 1, 0 }, { "util_flipl", "Tool Flip Left", FxKind::toggle, 0, 1, 0 }, { "util_flipr", "Tool Flip Right", FxKind::toggle, 0, 1, 0 },
    { "util_gain", "Tool Gain (dB)", FxKind::linear, -24, 24, 0 },
    // module 24: second drive
    { "zr2_type", "Drive 2 Type", FxKind::choice, 0, 0, 0, WTS_L (drive), kDriveList }, { "zr2_amt", "Drive 2 Amount", FxKind::linear, 0, 1, 0.4f }, { "zr2_bias", "Drive 2 Bias", FxKind::linear, 0, 1, 0 },
    { "zr2_mix", "Drive 2 Mix", FxKind::linear, 0, 1, 1 }, { "zr2_hp", "Drive 2 Highpass (Hz)", FxKind::logarithmic, 20, 1000, 150 }, { "zr2_gain", "Drive 2 Gain (dB)", FxKind::linear, -24, 24, 0 },
    // module 25: second EQ, the ranges of the first
    { "eqb_on", "EQ 2 On", FxKind::toggle, 0, 1, 0 }, { "eqb_b1_hz", "EQ 2 Low Freq (Hz)", FxKind::logarithmic, 30, 400, 100 }, { "eqb_b1_db", "EQ 2 Low Gain (dB)", FxKind::linear, -15, 15, 0 },
    { "eqb_b2_hz", "EQ 2 Mid 1 Freq (Hz)", FxKind::logarithmic, 150, 2000, 500 }, { "eqb_b2_db", "EQ 2 Mid 1 Gain (dB)", FxKind::linear, -15, 15, 0 }, { "eqb_b2_q", "EQ 2 Mid 1 Q", FxKind::logarithmic, 0.4f, 8, 1 },
    { "eqb_b3_hz", "EQ 2 Mid 2 Freq (Hz)", FxKind::logarithmic, 800, 8000, 2500 }, { "eqb_b3_db", "EQ 2 Mid 2 Gain (dB)", FxKind::linear, -15, 15, 0 }, { "eqb_b3_q", "EQ 2 Mid 2 Q", FxKind::logarithmic, 0.4f, 8, 1 },
    { "eqb_b4_hz", "EQ 2 High Freq (Hz)", FxKind::logarithmic, 2000, 16000, 8000 }, { "eqb_b4_db", "EQ 2 High Gain (dB)", FxKind::linear, -15, 15, 0 },
    // the voice: an oscillator moves filter 1, detune follows the pitch
    { "f1_fm", "Filter 1 FM", FxKind::linear, 0, 1, 0 }, { "f1_fm_src", "Filter 1 FM Source", FxKind::choice, 0, 0, 0, WTS_L (fm), kSmallList }, { "f1_fm_ratio", "Filter 1 FM Ratio", FxKind::ratio, 0.25f, 8, 1 },
    { "uni_low", "Unison Narrower Below", FxKind::linear, 0, 1, 0 } };
#undef WTS_BAND
#undef WTS_WAY
#undef WTS_SLOT
#undef WTS_L
static_assert ((int) std::size (kWaParams) == kNumWaParams, "enum WaP and kWaParams must have the same order and length");
static_assert (std::size (wan::way) == kNumFxWays && std::size (wan::band) == kNumFxBands && std::size (wan::fm) == kNumFmSources && std::size (wan::filter) == fkPz);      // the module has no corners of its own: "Pol/Nullstelle" is a kind of the voice filters only
static_assert (wWay9 - wWay0 == kFxSlots - 1 && wBand9 - wBand0 == kFxSlots - 1 && wSlot9 - wSlot6 == kFxSlots - kFxOldSlots - 1 && wSbO1 - wSaO1 == kNumWaySources && wSaSum - wSaO1 == kNumWaySources - 1);

// Its target in the voice; those of the effects stand in kFxModTarget. 85 belongs to a later order
inline constexpr int kFmDepthTarget = 87;
inline constexpr const char* kFmDepthName = "Filter 1 FM";

// One value of the effect section: its definition, and where the places keep theirs (places 1 to 6 are older than 7 to 10)
constexpr const FxParamDef& fxDef (int k) noexcept { return k < kNumFxParams ? kFxParams[k] : k < kEndWa ? kWaParams[k - kNumFxParams] : k < xShTime ? kPlParams[plThru0 + k - kEndWa] : kC6Params[kFirstFxC6 + k - xShTime]; }
constexpr int slotAt (int place) noexcept { return place < kFxOldSlots ? pSlot0 + place : wSlot6 + place - kFxOldSlots; }
constexpr int onAt (int place) noexcept { return place < kFxOldSlots ? pOn0 + place : wOn6 + place - kFxOldSlots; }
constexpr int wayAt (int place) noexcept { return wWay0 + place; }
constexpr int bandAt (int place) noexcept { return wBand0 + place; }
constexpr bool fxOfChain (int k) noexcept { return k < kFirstVoiceWa || k >= kEndWa; }      // which of them belong to the effect section, not to the voice
constexpr int thruAt (int place) noexcept { return (int) kEndWa + place; }

struct WaValues : std::array<float, kNumWaParams>
{
    constexpr WaValues() : std::array<float, kNumWaParams> {} { for (int k = 0; k < kNumWaParams; ++k) (*this)[(size_t) k] = kWaParams[k].def; }
    float at (WaP p) const noexcept { return (*this)[(size_t) ((int) p - (int) kNumFxParams)]; }
    int pick (WaP p, int count) const noexcept { const int k = (int) at (p); return k > 0 && k < count ? k : 0; }      // a spare entry is entry 0
};

// The routing that a set of values asks for
inline FxRouting routingOf (const float* v) noexcept
{
    int slot[kFxSlots], way[kFxSlots], band[kFxSlots]; bool thru[kFxSlots]; for (int k = 0; k < kFxSlots; ++k) { slot[k] = (int) v[slotAt (k)]; way[k] = (int) v[wayAt (k)]; band[k] = (int) v[bandAt (k)]; thru[k] = v[thruAt (k)] > 0.5f; }
    return FxRouting::from (slot, (int) v[pSendSrc], (int) v[pSendSlot], way, band, thru);
}
}
