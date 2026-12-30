#pragma once
// The parameters of the order "Hybrid 1" (docs/Hybrid-Plan.md, sections 4.6 and 4.8), appended in one go behind the effect section (behind the loop over kFxParams). One table for layout,
// cached pointers, reset by the programs 0-2, Smart Dice and editor. NEVER reorder, rename, or change a range, a default or the length of a list: hosts store automation as a fraction
// of the range. Lists carry spare entries for that reason; a spare entry sounds like entry 0 and the editor does not offer it. Whatever comes later in kFxParams would move these:
// further effect parameters need a table of their own behind this one.
#include "FxParams.h"
#include <array>

namespace wts
{
enum HyP { hO1W1, hO1W1A, hO1W2, hO1W2A, hO2W1, hO2W1A, hO2W2, hO2W2A, hVsType, hVsAmt, hVsBias, hVsPos, hVsMix, hVsHp, hF1Ext, hF1Var, hF2Ext, hF2Var, hFltRoute, hFltBal,
           hWayO1, hWayO2, hWayO3, hWaySpc, hWayNoise, hSubExt, hUniStack, hO1TblB, hO1Morph, hOFund, kNumHyParams };

enum WarpKind { wkOff, wkBendIn, wkBendOut, wkPulse, wkSkew, wkMirror, wkFlip, wkSteps, wkSync, wkReorder, wkSineFold, wkTriFold, wkTube, wkHard, wkDark, wkBright, wkOdd, wkEven, wkLevels, wkCurve1, wkCurve2, kNumWarpKinds };
enum VoiceDriveKind { vdOff, vdTube, vdTape, vdDiode, vdHard, vdOctave, kNumVoiceDrives };
enum VoiceDrivePlace { vpBefore, vpBetween, vpBehind, kNumVoiceDrivePlaces };
enum FilterKind { fkOff, fkNotch, fkBell, fkLow24, fkHigh24, fkBand24, fkMorph, fkCombBright, fkCombHollow, fkDiffusor, fkVowel, fkDiode, fkPhaser, fkSampler, fkRing, fkLadder, fkLadderClean, fkForm, fkTint, fkInverter, fkCombDouble, fkPz, kNumFilterKinds };
enum FilterRoute { frSeries, frParallel, kNumFilterRoutes };
enum SourceWay { wyAsBefore, wyFilter1, wyFilter2, wyBoth, wyDirect, wyModOnly, kNumSourceWays };
enum SubKind { skOff, skTriangle, skSoftSquare, skSaw, skPulse, kNumSubKinds };
enum FundOff { foOff, foOsc1, foOsc2, foBoth, kNumFundOff };      // bit 0: oscillator 1, bit 1: oscillator 2
enum UniStack { usOff, usOctave, usFifthOctave, usMiddle12, usMiddle24, kNumUniStacks };
inline constexpr int kWarpList = 32, kFilterList = 32, kDriveList = 16, kDrivePlaceList = 4, kSmallList = 8;

namespace hyn     // texts of the choices
{
inline constexpr const char* warp[] { "Aus", "Biegen zur Mitte", "Biegen zum Rand", "Pulsbreite", "Schief", "Spiegel", "Umklappen", "Phasentreppe", "Sync mit Fenster", "Umordnen", "Sinusfalter", "Dreieckfalter", "R\xc3\xb6hre", "Hart", "Dunkler", "Heller", "Nur ungerade", "Nur gerade", "Pegelstufen", "Umformen Kurve 1", "Umformen Kurve 2" };
inline constexpr const char* drive[] { "Aus", "R\xc3\xb6hre", "Band", "Diode", "Hart", "Oktave" };
inline constexpr const char* place[] { "Vor Filter 1", "Zwischen den Filtern", "Hinter Filter 2" };
inline constexpr const char* filter[] { "Aus", "Kerbe", "Glocke", "Tiefpass 24", "Hochpass 24", "Bandpass 24", "Wandler", "Kamm hell", "Kamm hohl", "Diffusor", "Vokal", "Diode", "Phaser-Kette", "Abtaster", "Ring", "Leiter genau", "Leiter sauber", "Formwandler", "Farbe", "Inverter", "Doppelkamm", "Pol/Nullstelle" };
inline constexpr const char* route[] { "Reihe", "Nebeneinander" };
inline constexpr const char* way[] { "Wie bisher", "Filter 1", "Filter 2", "Beide", "Direkt", "Nur Modulator" };
inline constexpr const char* sub[] { "Aus", "Dreieck", "Weiches Rechteck", "S\xc3\xa4ge", "Puls" };
inline constexpr const char* stack[] { "Aus", "Oktave", "Quinte + Oktave", "Mitte -12", "Mitte -24" };
inline constexpr const char* fund[] { "Aus", "Oszillator 1", "Oszillator 2", "Beide" };
}
#define WTS_L(n) hyn::n, (int) std::size (hyn::n)
// o1_tbl_b: its names (Aus, then the list of wt_table) and its length are filled in by the layout
inline constexpr int kTableSpare = 32;
inline constexpr FxParamDef kHyParams[] = {
    { "o1_w1", "Osc 1 Shaper 1", FxKind::choice, 0, 0, 0, WTS_L (warp), kWarpList }, { "o1_w1a", "Osc 1 Shaper 1 Amount", FxKind::linear, 0, 1, 0 },
    { "o1_w2", "Osc 1 Shaper 2", FxKind::choice, 0, 0, 0, WTS_L (warp), kWarpList }, { "o1_w2a", "Osc 1 Shaper 2 Amount", FxKind::linear, 0, 1, 0 },
    { "o2_w1", "Osc 2 Shaper 1", FxKind::choice, 0, 0, 0, WTS_L (warp), kWarpList }, { "o2_w1a", "Osc 2 Shaper 1 Amount", FxKind::linear, 0, 1, 0 },
    { "o2_w2", "Osc 2 Shaper 2", FxKind::choice, 0, 0, 0, WTS_L (warp), kWarpList }, { "o2_w2a", "Osc 2 Shaper 2 Amount", FxKind::linear, 0, 1, 0 },
    { "vs_type", "Note Drive Type", FxKind::choice, 0, 0, 0, WTS_L (drive), kDriveList }, { "vs_amt", "Note Drive Amount", FxKind::linear, 0, 1, 0 }, { "vs_bias", "Note Drive Bias", FxKind::linear, 0, 1, 0 },
    { "vs_pos", "Note Drive Place", FxKind::choice, 0, 0, vpBetween, WTS_L (place), kDrivePlaceList }, { "vs_mix", "Note Drive Mix", FxKind::linear, 0, 1, 1 }, { "vs_hp", "Note Drive Highpass (Hz)", FxKind::logarithmic, 20, 400, 20 },
    { "f1_ext", "Filter 1 Kind", FxKind::choice, 0, 0, 0, WTS_L (filter), kFilterList }, { "f1_var", "Filter 1 Var", FxKind::linear, 0, 1, 0.5f },
    { "f2_ext", "Filter 2 Kind", FxKind::choice, 0, 0, 0, WTS_L (filter), kFilterList }, { "f2_var", "Filter 2 Var", FxKind::linear, 0, 1, 0.5f },
    { "flt_route", "Filter Routing", FxKind::choice, 0, 0, 0, WTS_L (route), kSmallList }, { "flt_bal", "Filter Balance", FxKind::linear, 0, 1, 0.5f },
    { "way_o1", "Osc 1 Way", FxKind::choice, 0, 0, 0, WTS_L (way), kSmallList }, { "way_o2", "Osc 2 Way", FxKind::choice, 0, 0, 0, WTS_L (way), kSmallList }, { "way_o3", "Osc 3 Way", FxKind::choice, 0, 0, 0, WTS_L (way), kSmallList },
    { "way_spc", "Sample Way", FxKind::choice, 0, 0, 0, WTS_L (way), kSmallList }, { "way_noise", "Noise Way", FxKind::choice, 0, 0, 0, WTS_L (way), kSmallList },
    { "sub_ext", "Sub Shape", FxKind::choice, 0, 0, 0, WTS_L (sub), kSmallList }, { "uni_stack", "Unison Stack", FxKind::choice, 0, 0, 0, WTS_L (stack), kSmallList },
    { "o1_tbl_b", "Osc 1 Table B", FxKind::choice, 0, 0, 0, nullptr, 0, 0 }, { "o1_morph", "Osc 1 Table A>B", FxKind::linear, 0, 1, 0 },
    { "o_fund", "Fundamental Off", FxKind::choice, 0, 0, 0, WTS_L (fund), kSmallList } };
#undef WTS_L
static_assert ((int) std::size (kHyParams) == kNumHyParams, "enum HyP and kHyParams must have the same order and length");
static_assert (std::size (hyn::warp) == kNumWarpKinds && std::size (hyn::drive) == kNumVoiceDrives && std::size (hyn::place) == kNumVoiceDrivePlaces && std::size (hyn::filter) == kNumFilterKinds
               && std::size (hyn::route) == kNumFilterRoutes && std::size (hyn::way) == kNumSourceWays && std::size (hyn::sub) == kNumSubKinds && std::size (hyn::stack) == kNumUniStacks && std::size (hyn::fund) == kNumFundOff);

// Their targets in the matrix (entries of the list of 128): the four shapers, drive per note, var of the filters, balance, table A>B, noise level. 73 to 85 belong to later orders.
enum HyTarget { htO1W1 = 64, htO1W2, htO2W1, htO2W2, htVsAmt, htF1Var, htF2Var, htBal, htMorph, htNoise = 86 };
inline constexpr int kHyModTarget[] = { htO1W1, htO1W2, htO2W1, htO2W2, htVsAmt, htF1Var, htF2Var, htBal, htMorph, htNoise };
inline constexpr const char* kHyModNames[] = { "Osc 1 Shaper 1", "Osc 1 Shaper 2", "Osc 2 Shaper 1", "Osc 2 Shaper 2", "Note Drive", "Filter 1 Var", "Filter 2 Var", "Filter Balance", "Osc 1 Table A>B", "Noise Level" };

enum HyMod { hmO1W1, hmO1W2, hmO2W1, hmO2W2, hmVsAmt, hmF1Var, hmF2Var, hmBal, hmMorph, hmNoise, kNumHyMod };      // the same, as places in a voice's modulation
static_assert (std::size (kHyModTarget) == kNumHyMod && std::size (kHyModNames) == kNumHyMod);

struct HyValues : std::array<float, kNumHyParams>
{
    constexpr HyValues() : std::array<float, kNumHyParams> {} { for (int k = 0; k < kNumHyParams; ++k) (*this)[(size_t) k] = kHyParams[k].def; }
    int pick (HyP p, int count) const noexcept { const int k = (int) (*this)[(size_t) p]; return k > 0 && k < count ? k : 0; }      // a spare entry is entry 0
};
}
