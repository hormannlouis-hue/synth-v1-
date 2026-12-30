#pragma once
// The parameters of the order "Hybrid 2" (docs/Hybrid-Plan.md, section 5), appended in one go behind those of "Hybrid 1" (behind the loop over kHyParams). One table for layout, cached pointers,
// reset by the programs 0-2 and editor. NEVER reorder, rename, or change a range, a default or the length of a list: hosts store automation as a fraction of the range. Lists carry spare
// entries for that reason; a spare entry sounds like entry 0 and the editor does not offer it. Later orders need a table of their own behind this one.
#include "HybridParams.h"

namespace wts
{
enum KoP { koLevel, koMode, koSrc, koSemi, koFine, koPos, koScan, koSize, koDens, koSync, koSpray, koPtch, koOct, koRev, koWidth, koShape, koWay, koBandA, koBandB, koBandLoop, koBandXf, koSlices,
           koOwn1, koOwn2, koOwn3, kNumKoParams };
enum KornMode { kmGrains, kmTape, kmSlices, kNumKornModes };
enum KornSource { ksA, ksB, ksBoth, kNumKornSources };
enum TapeLoop { tlOff, tlForward, tlToAndFro, tlTail, kNumTapeLoops };
inline constexpr int kGrainSyncList = 16, kSliceList = 16, kOwnList = 16, kNumOwnTables = 5, kNumGrainSyncs = 7, kFirstSliceNote = 36;

namespace kon     // texts of the choices
{
inline constexpr const char* mode[] { "K\xc3\xb6rner", "Band", "Scheiben" };
inline constexpr const char* src[] { "Klang A", "Klang B", "A und B gemischt" };
inline constexpr const char* loop[] { "Aus", "Vorw\xc3\xa4rts", "Hin und her", "Schwanz" };
inline constexpr const char* slices[] { "Anschl\xc3\xa4ge", "4", "8", "16", "32" };
inline constexpr const char* own[] { "Aus", "Eigene 1", "Eigene 2", "Eigene 3", "Eigene 4", "Aus dem Preset" };
}
inline constexpr int kSlicesOf[] { 0, 4, 8, 16, 32 };      // 0: where the sound strikes
#define WTS_L(n) n, (int) std::size (n)
inline constexpr FxParamDef kKoParams[] = {
    { "korn_level", "Grain Source Level", FxKind::linear, 0, 1, 0 }, { "korn_mode", "Grain Source Mode", FxKind::choice, 0, 0, 0, WTS_L (kon::mode), kSmallList }, { "korn_src", "Grain Source Sound", FxKind::choice, 0, 0, 0, WTS_L (kon::src), kSmallList },
    { "korn_semi", "Grain Source Pitch (st)", FxKind::whole, -36, 36, 0 }, { "korn_fine", "Grain Source Fine (ct)", FxKind::linear, -100, 100, 0 },
    { "korn_pos", "Grain Source Position", FxKind::linear, 0, 1, 0.15f }, { "korn_scan", "Grain Source Scan", FxKind::linear, -2, 2, 0.1f },
    { "korn_size", "Grain Source Size (ms)", FxKind::logarithmic, 5, 500, 190 }, { "korn_dens", "Grain Source Density (Hz)", FxKind::logarithmic, 1, 200, 26 },
    { "korn_sync", "Grain Source Sync", FxKind::choice, 0, 0, 0, WTS_L (fxn::grainGrid), kGrainSyncList }, { "korn_spray", "Grain Source Spray", FxKind::linear, 0, 1, 0.22f },
    { "korn_ptch", "Grain Source Pitch Spray", FxKind::linear, 0, 1, 0.05f }, { "korn_oct", "Grain Source Octave", FxKind::linear, 0, 1, 0.2f }, { "korn_rev", "Grain Source Reverse", FxKind::linear, 0, 1, 0.25f },
    { "korn_width", "Grain Source Width", FxKind::linear, 0, 1, 0.9f }, { "korn_shape", "Grain Source Edge", FxKind::linear, 0, 1, 0 }, { "way_korn", "Grain Source Way", FxKind::choice, 0, 0, wyFilter1, WTS_L (hyn::way), kSmallList },
    { "band_a", "Tape Start", FxKind::linear, 0, 1, 0 }, { "band_b", "Tape End", FxKind::linear, 0, 1, 1 }, { "band_loop", "Tape Loop", FxKind::choice, 0, 0, 0, WTS_L (kon::loop), kSmallList },
    { "band_xf", "Tape Crossfade (ms)", FxKind::logarithmic, 1, 128, 10 }, { "sch_n", "Slices", FxKind::choice, 0, 0, 0, WTS_L (kon::slices), kSliceList },
    { "o1_own", "Osc 1 Own Table", FxKind::choice, 0, 0, 0, WTS_L (kon::own), kOwnList }, { "o2_own", "Osc 2 Own Table", FxKind::choice, 0, 0, 0, WTS_L (kon::own), kOwnList }, { "o3_own", "Osc 3 Own Table", FxKind::choice, 0, 0, 0, WTS_L (kon::own), kOwnList } };
#undef WTS_L
static_assert ((int) std::size (kKoParams) == kNumKoParams, "enum KoP and kKoParams must have the same order and length");
static_assert (std::size (kon::mode) == kNumKornModes && std::size (kon::src) == kNumKornSources && std::size (kon::loop) == kNumTapeLoops && std::size (fxn::grainGrid) == kNumGrainSyncs
               && std::size (kon::slices) == std::size (kSlicesOf) && std::size (kon::own) == kNumOwnTables + 1);

// Their targets in the matrix; 79 to 85 belong to later orders
inline constexpr int kKoModTarget[] = { 73, 74, 75, 76, 77, 78 };
inline constexpr const char* kKoModNames[] = { "Grain Level", "Grain Pitch", "Grain Position", "Grain Size", "Grain Density", "Grain Spray" };
enum KoMod { kmoLevel, kmoPitch, kmoPos, kmoSize, kmoDens, kmoSpray, kNumKoMod };
inline constexpr float kKoModScale[] = { 1.0f, 12.0f, 1.0f, 3.0f, 3.0f, 1.0f };      // full depth: whole range, an octave, whole length, three octaves, three octaves, whole range
static_assert (std::size (kKoModTarget) == kNumKoMod && std::size (kKoModNames) == kNumKoMod && std::size (kKoModScale) == kNumKoMod);

struct KoValues : std::array<float, kNumKoParams>
{
    constexpr KoValues() : std::array<float, kNumKoParams> {} { for (int k = 0; k < kNumKoParams; ++k) (*this)[(size_t) k] = kKoParams[k].def; }
    int pick (KoP p, int count) const noexcept { const int k = (int) (*this)[(size_t) p]; return k > 0 && k < count ? k : 0; }      // a spare entry is entry 0
};
}
