#pragma once
// One source, two plug-ins (docs/Hybrid-Plan.md 6.3): "WT Synth" and "WT Synth FX", the effect page alone for the sound of a mixer track. The build of the second one sets WTSYNTH_FX=1.
#ifndef WTSYNTH_FX
 #define WTSYNTH_FX 0
#endif
namespace wts { inline constexpr bool kFxEdition = WTSYNTH_FX != 0; }
