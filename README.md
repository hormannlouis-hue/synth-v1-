# WT Synth (MVP)

8-voice wavetable synth, VST3 + Standalone, JUCE 9.0.7 / CMake.

## Build (Windows, MSVC)
    cmake -S . -B build -A x64
    cmake --build build --config Release
Output: `build/WTSynth_artefacts/Release/VST3/WT Synth.vst3`

To copy straight into `C:\Program Files\Common Files\VST3` (needs an **elevated** shell):

    cmake -S . -B build -DWTSYNTH_COPY_AFTER_BUILD=ON
    cmake --build build --config Release

Or copy the `.vst3` folder there by hand. Then rescan plugins in FL Studio
(Options > Manage plugins > Find plugins).

The sound library `Klaenge/WT-Synth-Klaenge.wtlib` belongs next to the `.vst3` folder (the build and the CI download put it there).
German guides: `docs/Anleitung-Installation.md`, `docs/Anleitung-Aufnahme-laden.md`.

## Tests
`ctest --test-dir build -C Release` runs offline DSP tests; `pluginval --strictness-level 10` validates the plugin.
