#pragma once
// Recording to wavetable in the time domain (UI/UX order, stage 4B): the period is measured with YIN, the cycles are cut at rising zero crossings and brought to 2048 values with a windowed sinc.
// What comes out is an ordinary own table with the phases of every frame (OwnTable::wave). Pure C++; everything here allocates: never the audio thread.
#include "OwnTable.h"

namespace wts::own
{
inline constexpr int kImportMostSeconds = 30;
struct ImportClip { std::vector<float> x; double rate = 48000.0; };                 // mono, at the rate of the file
enum ImportMode { imAutoPitch, imFixedPitch, imSpectral };
enum ImportPhase { ipAuto, ipZero, ipOriginal };
struct ImportSettings
{
    int mode = imAutoPitch, phase = ipAuto, frames = kFrames;                       // frames: how many cycles are taken, fewer than 64 are mixed in between
    bool perFrame = true;                                                           // every frame equally loud, else as they were against each other
    double period = 0.0;                                                            // samples of the clip per cycle; 0 = measured
    double start = -1.0, end = -1.0;                                                // samples of the clip; < 0 = the beginning and end of what is not silent
    double seam = 0.025, snap = 0.25;                                               // share of a cycle that is faded into what came before it; how far a zero crossing may lie, in cycles
    bool operator== (const ImportSettings&) const = default;
};
struct ImportCut { double from = 0.0, length = 0.0; };
struct Imported
{
    OwnTablePtr table;                                                              // nullptr: see error
    std::string error;
    double period = 0.0, sure = 0.0, start = 0.0, end = 0.0;                        // what was used
    std::vector<ImportCut> cuts;                                                    // one per cycle taken, empty for imSpectral
};

// Period in samples around `at`, between `shortest` and `longest`; 0 = none found. sure: 0..1
double yinPeriod (const std::vector<float>&, double at, double shortest, double longest, double& sure);
// 2048 values of the stretch [from, from + length), read with a 16 point Kaiser windowed sinc (beta 7) that cuts off where the shorter side ends
std::vector<float> cycleOf (const std::vector<float>&, double from, double length);
// The first rising zero crossing next to `at`, at most `reach` away; `at` itself when there is none
double risingZero (const std::vector<float>&, double at, double reach);
void silenceTrim (const std::vector<float>&, double& start, double& end);
Imported importTable (const ImportClip&, const ImportSettings&);
}
