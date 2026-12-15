# WT Synth (MVP)

8-voice wavetable synth, VST3 + Standalone, JUCE 9.0.7 / CMake.

## Build (Windows, MSVC)
    cmake -S . -B build -G "Visual Studio 17 2022" -A x64
    cmake --build build --config Release
Output: `build/WTSynth_artefacts/Release/VST3/WT Synth.vst3`

To copy straight into `C:\Program Files\Common Files\VST3` (needs an **elevated** shell):

    cmake -S . -B build -DWTSYNTH_COPY_AFTER_BUILD=ON
    cmake --build build --config Release

Or copy the `.vst3` folder there by hand. Then rescan plugins in FL Studio
(Options > Manage plugins > Find plugins).

## Tests
`ctest --test-dir build -C Release` runs offline DSP tests; `pluginval --strictness-level 10` validates the plugin.
