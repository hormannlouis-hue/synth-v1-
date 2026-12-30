#pragma once
// The parameters of the order "Hybrid 4" (docs/Hybrid-Plan.md, section 7), appended in one go behind those of "Hybrid 3" (behind the loop over kWaParams). One table for layout, cached pointers,
// reset by the programs 0-2 and editor. NEVER reorder, rename, or change a range, a default or the length of a list: hosts store automation as a fraction of the range. Lists carry spare
// entries for that reason; a spare entry sounds like entry 0 and the editor does not offer it. Later orders need a table of their own behind this one.
// The first ten belong to the effect chain, which finds them behind the values of Hybrid 3 (fxDef in WayParams.h).
#include "KornParams.h"

namespace wts
{
inline constexpr int kOldModSlots = 16, kNumModSlots = 24, kNewModSlots = kNumModSlots - kOldModSlots, kPathPoints = 16, kNumChaos = 2, kNumNewLfos = 3, kNumNewMacros = 6, kNumZones = 6, kNumArpWorks = 24, kNumArpOwn = 4, kNumMelodyPlaces = 8;
enum PlSlot { slSrc, slDst, slAmt, slVia, slCrv, slMap, kSlotFields };
enum PlP { plThru0, plSlots = plThru0 + kFxSlots, plSlotsEnd = plSlots + kNewModSlots * kSlotFields - 1,
           plCha1Type, plCha1Rate, plCha1Voice, plCha2Type, plCha2Rate, plCha2Voice,
           plLfo4, plLfo5 = plLfo4 + 6, plLfo6 = plLfo5 + 6, plLfoEnd = plLfo6 + 5,      // shape, rate, sync, mode, phase, fade
           plPathForm, plPathRate, plPathSync, plPathMode, plPathN, plPathClosed, plPathX, plPathY = plPathX + kPathPoints, plPathB = plPathY + kPathPoints, plPathEnd = plPathB + kPathPoints - 1,
           plMacro3, plMacroEnd = plMacro3 + kNumNewMacros - 1,
           plKarten, plEnvRate, plEnvTempo, plAmpHold, plFltHold, plFltLeg, plAmpRel, plFltRel, plPoint1, plPoint2,
           plArpPat, plArpLen, plArpProb, plArpPmode, plArpShift, plGenMem,
           plZone, plZoneEnd = plZone + 4 * kNumZones - 1,                                // per source: lowest key, highest key, softest, hardest stroke
           plTuning, plTuningRoot, plPlayScale, plBendDn, plPolyMax, plSteal, kNumPlParams };

enum ChaosKind { ckLorenz, ckRoessler, kNumChaosKinds };
enum NewLfoShape { nlOwn1 = 7, kNumLfoTables = 5, kNumNewLfoShapes = nlOwn1 + kNumLfoTables };                           // the first seven as in LFO 3 (lfoValue)
enum PathForm { pfCircle, pfEight, pfTriangle, pfStar, pfSpiral, pfZigzag, pfOwn, kNumPathForms };
enum SlotMap { smOff, smCurve1, smCurve2, smSteps3, smSteps4, smSteps8, smGate, smReverse, kNumSlotMaps };
enum ArpProbMode { apSilent, apWait, kNumArpProbModes };
enum Tuning { tnEqual, tnMajor, tnMinor, tnPythagoras, tnMeantone, tnOwn, kNumTunings };
enum StealMode { stAsBefore, stOldest, stLowest, stHighest, kNumStealModes };
enum ZoneSource { zsOsc1, zsOsc2, zsOsc3, zsSpc, zsKorn, zsSub };

// Sources of the matrix from 18 on; only the connections 17 to 24 can name them
enum NewSource { srcChaos1X = 18, srcChaos1Y, srcChaos2X, srcChaos2Y, srcLfo4, srcLfo5, srcLfo6, srcMacro3, srcMacro8 = srcMacro3 + kNumNewMacros - 1, srcAlternate, srcDice, srcVoice, srcActive, srcCard, srcPathX, srcPathY, kNumModSources };
inline constexpr int kOldModSources = 18, kNewSourceList = 64;
// Which sources swing round zero (-1..1). As "via" such a source works as 0..1. LFO 1 does so only while it is not switched to 0..1.
inline constexpr bool kBipolar[kNumModSources] { false, false, false, true, true, false, true, true, false, false, false, false, true, false, false, true, true, true,
                                                 true, true, true, true, true, true, true, false, false, false, false, false, false, false, true, false, false, true, true, true };
static_assert (srcMacro8 == 30 && kNumModSources == 38);

namespace pln     // texts of the choices
{
inline constexpr const char* source[] { "Off", "Filter Env", "Mod Env", "LFO 1", "LFO 2", "Velocity", "Key", "Random", "Mod Wheel", "Grit", "Motion", "Aftertouch", "LFO 3", "Env 3", "Env 4", "Curve 1", "Curve 2", "Steps",
    "Chaos 1 X", "Chaos 1 Y", "Chaos 2 X", "Chaos 2 Y", "LFO 4", "LFO 5", "LFO 6", "Makro 3", "Makro 4", "Makro 5", "Makro 6", "Makro 7", "Makro 8", "Wechsel", "W\xc3\xbcrfel", "Stimme Nr.", "Aktive Stimmen", "Klangkarte", "Weg X", "Weg Y" };
inline constexpr const char* map[] { "Aus", "Kurve 1", "Kurve 2", "Treppe 3", "Treppe 4", "Treppe 8", "Schwelle", "Umgekehrt" };
inline constexpr const char* chaos[] { "Lorenz", "R\xc3\xb6ssler" };
inline constexpr const char* shared[] { "Gemeinsam", "Je Note" };
inline constexpr const char* shape[] { "Sinus", "Dreieck", "Rechteck", "S\xc3\xa4ge ab", "S\xc3\xa4ge auf", "Zufall weich", "Zufall Stufen", "Eigene 1", "Eigene 2", "Eigene 3", "Eigene 4", "Aus dem Preset" };
inline constexpr const char* mode[] { "L\xc3\xa4uft durch", "Je Note", "Je Note einmal" };
inline constexpr const char* form[] { "Kreis", "Acht", "Dreieck", "Stern", "Spirale", "Zickzack", "Eigene Linie" };
inline constexpr const char* pattern[] { "Aus", "Vierzehn", "Tresillo", "Cinquillo", "F\xc3\xbcnf in Acht", "Sieben in Sechzehn", "Neun in Sechzehn", "Elf in Sechzehn", "Offbeat", "Galopp", "Treppe", "Pendel", "Fibonacci", "Collatz", "Pi",
    "Dreizehn", "Zehn gegen vier", "Zw\xc3\xb6lf Triolen", "Oktavsprung", "Wirbel", "Bindungen", "Akkordschlag", "Harfe", "Frage und Antwort", "Regen", "Eigene 1", "Eigene 2", "Eigene 3", "Eigene 4" };
inline constexpr const char* skip[] { "Schritt wird still", "Muster wartet" };
inline constexpr const char* memory[] { "Aus", "Platz 1", "Platz 2", "Platz 3", "Platz 4", "Platz 5", "Platz 6", "Platz 7", "Platz 8" };
inline constexpr const char* tuning[] { "Gleichstufig", "Rein Dur", "Rein Moll", "Pythagoreisch", "Mittelt\xc3\xb6nig", "Eigene" };
inline constexpr const char* key[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "H" };
inline constexpr const char* down[] { "Wie hoch", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20", "21", "22", "23", "24" };
inline constexpr const char* steal[] { "Wie bisher", "\xc3\x84lteste", "Tiefste", "H\xc3\xb6" "chste" };
}
#define WTS_L(n) pln::n, (int) std::size (pln::n)
#define WTS_THRU(n, place) { "fx_thru" #n, "FX Slot " #place " Own Mix", FxKind::toggle, 0, 1, 0 }
// the names of the target list are filled in by the layout
#define WTS_MOD(n) { "m" #n "_src", "Mod " #n " Source", FxKind::choice, 0, 0, 0, WTS_L (source), kNewSourceList }, { "m" #n "_dst", "Mod " #n " Target", FxKind::choice, 0, 0, 0, nullptr, 0, kModTargetList }, { "m" #n "_amt", "Mod " #n " Amount", FxKind::linear, -1, 1, 0 }, \
    { "m" #n "_via", "Mod " #n " Via", FxKind::choice, 0, 0, 0, WTS_L (source), kNewSourceList }, { "m" #n "_crv", "Mod " #n " Bend", FxKind::linear, -1, 1, 0 }, { "m" #n "_map", "Mod " #n " Map", FxKind::choice, 0, 0, 0, WTS_L (map), 16 }
#define WTS_CHAOS(n) { "cha" #n "_type", "Chaos " #n " Kind", FxKind::choice, 0, 0, 0, WTS_L (chaos), 8 }, { "cha" #n "_rate", "Chaos " #n " Rate (Hz)", FxKind::logarithmic, 0.02f, 20, 0.7f }, { "cha" #n "_voice", "Chaos " #n " Per Note", FxKind::choice, 0, 0, 0, WTS_L (shared), 4 }
#define WTS_LFO(n) { "lfo" #n "_shape", "LFO " #n " Shape", FxKind::choice, 0, 0, 0, WTS_L (shape), 32 }, { "lfo" #n "_rate", "LFO " #n " Rate (Hz)", FxKind::logarithmic, 0.01f, 20, 1 }, { "lfo" #n "_sync", "LFO " #n " Sync", FxKind::choice, 0, 0, 0, fxn::lfoSync, (int) std::size (fxn::lfoSync), 16 }, \
    { "lfo" #n "_mode", "LFO " #n " Mode", FxKind::choice, 0, 0, 0, WTS_L (mode), 8 }, { "lfo" #n "_phase", "LFO " #n " Phase", FxKind::linear, 0, 1, 0 }, { "lfo" #n "_fade", "LFO " #n " Fade-in (ms)", FxKind::quadratic, 0, 4000, 0 }
#define WTS_XY(c, name, n, def) { "path_" c #n, "Path Point " #n " " name, FxKind::linear, -1, 1, def }
#define WTS_XY16(c, name, a, b, d, e) WTS_XY (c, name, 1, a), WTS_XY (c, name, 2, b), WTS_XY (c, name, 3, d), WTS_XY (c, name, 4, e), WTS_XY (c, name, 5, 0), WTS_XY (c, name, 6, 0), WTS_XY (c, name, 7, 0), WTS_XY (c, name, 8, 0), \
    WTS_XY (c, name, 9, 0), WTS_XY (c, name, 10, 0), WTS_XY (c, name, 11, 0), WTS_XY (c, name, 12, 0), WTS_XY (c, name, 13, 0), WTS_XY (c, name, 14, 0), WTS_XY (c, name, 15, 0), WTS_XY (c, name, 16, 0)
#define WTS_MACRO(n) { "macro" #n, "Macro " #n, FxKind::linear, 0, 1, 0 }
#define WTS_ZONE(id, name) { "z_" id "_kl", name " Lowest Key", FxKind::whole, 0, 127, 0 }, { "z_" id "_kh", name " Highest Key", FxKind::whole, 0, 127, 127 }, { "z_" id "_vl", name " Softest Stroke", FxKind::whole, 0, 127, 0 }, { "z_" id "_vh", name " Hardest Stroke", FxKind::whole, 0, 127, 127 }
inline constexpr FxParamDef kPlParams[] = {
    // "Original mitgeben": on a way such a module uses its own mix instead of giving its wet signal alone
    WTS_THRU (0, 1), WTS_THRU (1, 2), WTS_THRU (2, 3), WTS_THRU (3, 4), WTS_THRU (4, 5), WTS_THRU (5, 6), WTS_THRU (6, 7), WTS_THRU (7, 8), WTS_THRU (8, 9), WTS_THRU (9, 10),
    WTS_MOD (17), WTS_MOD (18), WTS_MOD (19), WTS_MOD (20), WTS_MOD (21), WTS_MOD (22), WTS_MOD (23), WTS_MOD (24),
    WTS_CHAOS (1), WTS_CHAOS (2), WTS_LFO (4), WTS_LFO (5), WTS_LFO (6),
    { "path_form", "Path Form", FxKind::choice, 0, 0, 0, WTS_L (form), 32 }, { "path_rate", "Path Rate (Hz)", FxKind::logarithmic, 0.01f, 20, 0.25f }, { "path_sync", "Path Sync", FxKind::choice, 0, 0, 0, fxn::lfoSync, (int) std::size (fxn::lfoSync), 16 }, { "path_mode", "Path Mode", FxKind::choice, 0, 0, 0, WTS_L (mode), 8 },
    { "path_n", "Path Points", FxKind::whole, 2, kPathPoints, 4 }, { "path_closed", "Path Closed", FxKind::toggle, 0, 1, 1 }, WTS_XY16 ("x", "X", 0, 1, 0, -1), WTS_XY16 ("y", "Y", 1, 0, -1, 0), WTS_XY16 ("b", "Bend", 0, 0, 0, 0),
    WTS_MACRO (3), WTS_MACRO (4), WTS_MACRO (5), WTS_MACRO (6), WTS_MACRO (7), WTS_MACRO (8),
    { "karten", "Sound Cards", FxKind::linear, 0, 1, 0 }, { "env_rate", "Envelope Speed", FxKind::logarithmic, 0.25f, 4, 1 }, { "env_tempo", "Envelopes Follow Tempo", FxKind::toggle, 0, 1, 0 }, { "amp_hold", "Amp Hold (s)", FxKind::quadratic, 0, 2, 0 }, { "flt_hold", "Filter Hold (s)", FxKind::quadratic, 0, 2, 0 },
    { "flt_leg", "Filter Env Legato Restart", FxKind::toggle, 0, 1, 0 }, { "amp_rel_crv", "Amp Release Curve", FxKind::linear, -1, 1, 0 }, { "flt_rel_crv", "Filter Release Curve", FxKind::linear, -1, 1, 0 },
    { "curve1_pt", "Curve 1 Moving Point", FxKind::whole, 1, 16, 2 }, { "curve2_pt", "Curve 2 Moving Point", FxKind::whole, 1, 16, 2 },
    { "arp_pat", "Arp Pattern", FxKind::choice, 0, 0, 0, WTS_L (pattern), 64 }, { "arp_plen", "Arp Pattern Length", FxKind::whole, 0, 32, 0 }, { "arp_prob", "Arp Probability", FxKind::linear, 0, 1, 1 }, { "arp_pmode", "Arp Skipped Step", FxKind::choice, 0, 0, 0, WTS_L (skip), 4 }, { "arp_shift", "Arp Pass Interval (st)", FxKind::whole, 1, 24, 12 },
    { "gen_mem", "Melody Place", FxKind::choice, 0, 0, 0, WTS_L (memory), 16 },
    WTS_ZONE ("o1", "Osc 1"), WTS_ZONE ("o2", "Osc 2"), WTS_ZONE ("o3", "Osc 3"), WTS_ZONE ("spc", "Sample"), WTS_ZONE ("korn", "Grains"), WTS_ZONE ("sub", "Sub"),
    { "tuning", "Tuning", FxKind::choice, 0, 0, 0, WTS_L (tuning), 32 }, { "tuning_root", "Tuning Root", FxKind::choice, 0, 0, 0, WTS_L (key), 12 }, { "play_scale", "Play In Scale", FxKind::toggle, 0, 1, 0 }, { "bend_dn", "Bend Down (st)", FxKind::choice, 0, 0, 0, WTS_L (down), 32 },
    { "poly_max", "Most Voices", FxKind::whole, 1, 16, 16 }, { "steal", "Voice Stealing", FxKind::choice, 0, 0, 0, WTS_L (steal), 8 } };
#undef WTS_ZONE
#undef WTS_MACRO
#undef WTS_XY16
#undef WTS_XY
#undef WTS_LFO
#undef WTS_CHAOS
#undef WTS_MOD
#undef WTS_THRU
#undef WTS_L
static_assert ((int) std::size (kPlParams) == kNumPlParams, "enum PlP and kPlParams must have the same order and length");
static_assert (std::size (pln::source) == kNumModSources && std::size (pln::map) == kNumSlotMaps && std::size (pln::chaos) == kNumChaosKinds && std::size (pln::shape) == kNumNewLfoShapes && std::size (pln::form) == kNumPathForms
               && std::size (pln::pattern) == 1 + kNumArpWorks + kNumArpOwn && std::size (pln::memory) == 1 + kNumMelodyPlaces && std::size (pln::tuning) == kNumTunings && std::size (pln::steal) == kNumStealModes && std::size (pln::skip) == kNumArpProbModes);
constexpr PlP plSlot (int slot, int field) noexcept { return (PlP) (plSlots + (slot - kOldModSlots) * kSlotFields + field); }      // slot counts from 0 over all connections
constexpr bool plDrawn (int k) noexcept { return k >= plPathN && k <= plPathEnd; }                                               // the drawing itself is not offered for automation

// Their targets in the matrix: decay of the filter envelope (+-2 octaves), then the moving point of the two curves
enum PlTarget { ptFltDecay = 85, ptCurve1X = 88, ptCurve1Y, ptCurve2X, ptCurve2Y };
inline constexpr int kPlModTarget[] = { ptFltDecay, ptCurve1X, ptCurve1Y, ptCurve2X, ptCurve2Y };
inline constexpr const char* kPlModNames[] = { "Filter Env Decay", "Curve 1 Point X", "Curve 1 Point Y", "Curve 2 Point X", "Curve 2 Point Y" };

struct PlValues : std::array<float, kNumPlParams>
{
    constexpr PlValues() : std::array<float, kNumPlParams> {} { for (int k = 0; k < kNumPlParams; ++k) (*this)[(size_t) k] = kPlParams[k].def; }
    int pick (int p, int count) const noexcept { const int k = (int) (*this)[(size_t) p]; return k > 0 && k < count ? k : 0; }      // a spare entry is entry 0
};
}
