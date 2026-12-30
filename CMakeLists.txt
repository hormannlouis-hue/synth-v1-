cmake_minimum_required(VERSION 3.22)
project(WTSynth VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# Static MSVC runtime: no vcruntime DLL dependency on the user's machine.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Copying into C:\Program Files\Common Files\VST3 needs an elevated shell,
# so it is opt-in:  cmake -B build -DWTSYNTH_COPY_AFTER_BUILD=ON
option(WTSYNTH_COPY_AFTER_BUILD "Copy VST3 to the system VST3 folder after build" OFF)
option(WTSYNTH_BUILD_TESTS "Build offline DSP tests" ON)

# JUCE is pinned to 9.0.7. Use a local checkout in external/JUCE if present (offline builds),
# otherwise fetch exactly that tag.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/JUCE/CMakeLists.txt")
    add_subdirectory(external/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# No fused multiply-add: the engine computes some things four at a time and some one by one, and both have to give the same bits. A compiler that
# targets a newer processor by default (Ubuntu's amd64v3 images, as on the CI runner) would otherwise fuse them in different places.
if(NOT MSVC)
    add_compile_options(-ffp-contract=off)
    add_link_options(-ffp-contract=off)
endif()

# GCC: JUCE links with plain -flto, which compiles the pieces of the program one after the other. "auto" does the same work on all cores.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_link_options(-flto=auto)
endif()

set(WTSYNTH_VST3_COPY_ARGS "")
if(WIN32)
    set(WTSYNTH_VST3_COPY_ARGS VST3_COPY_DIR "C:/Program Files/Common Files/VST3")
endif()

juce_add_plugin(WTSynth
    COMPANY_NAME "WTSynthDev"
    PLUGIN_MANUFACTURER_CODE WtSd
    PLUGIN_CODE Wts1
    PRODUCT_NAME "WT Synth"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    FORMATS VST3 Standalone
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD ${WTSYNTH_COPY_AFTER_BUILD}
    ${WTSYNTH_VST3_COPY_ARGS})

# "WT Synth FX": the effect page alone, for the sound of a mixer track (docs/Hybrid-Plan.md 6.3). The same sources, built with WTSYNTH_FX=1. Its code must never change either.
juce_add_plugin(WTSynthFX
    COMPANY_NAME "WTSynthDev"
    PLUGIN_MANUFACTURER_CODE WtSd
    PLUGIN_CODE Wts2
    PRODUCT_NAME "WT Synth FX"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    FORMATS VST3
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD ${WTSYNTH_COPY_AFTER_BUILD}
    ${WTSYNTH_VST3_COPY_ARGS})

# Embedded UI assets: @2x images from docs/ui-assets and the handwriting font (OFL, see Assets/fonts/OFL.txt).
juce_add_binary_data(WTSynthAssets SOURCES
    docs/ui-assets/bg@2x.jpg docs/ui-assets/grain@2x.png docs/ui-assets/knob@2x.png docs/ui-assets/pebble@2x.png
    docs/ui-assets/track_l@2x.png docs/ui-assets/track_s@2x.png docs/ui-assets/bud@2x.png docs/ui-assets/flower@2x.png
    docs/melody-generator/ui-reference/art/bird0.png docs/melody-generator/ui-reference/art/bird1.png docs/melody-generator/ui-reference/art/bird2.png
    docs/melody-generator/ui-reference/art/play.png docs/melody-generator/ui-reference/art/stop.png
    Assets/fonts/PatrickHand-Regular.ttf)

set(WTSYNTH_DSP_SOURCES Source/WtGen.cpp Source/Wavetable.cpp Source/MelodyCore.cpp Source/MelodyData.cpp Source/Motion.cpp Source/Sequencer.cpp Source/FactoryPresets.cpp Source/SpectralModel.cpp Source/RoomResponse.cpp Source/RawSound.cpp Source/Formula.cpp Source/OwnTable.cpp Source/TableFile.cpp Source/TableImport.cpp)
# JUCE_ASIO=0: no ASIO in the standalone (the ASIO SDK is GPLv3/proprietary and is not used); the VST3 plugin does not use audio devices at all.
set(WTSYNTH_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_ASIO=0)

foreach(plugin WTSynth WTSynthFX)
target_sources(${plugin} PRIVATE
    Source/PluginProcessor.cpp
    Source/ProcessorHistory.cpp Source/ProcessorTables.cpp Source/ProcessorPlay.cpp Source/ProcessorInput.cpp
    Source/PluginEditor.cpp
    Source/HostFocus.cpp
    Source/SoundStore.cpp
    Source/MediaRead_win.cpp
    ${WTSYNTH_DSP_SOURCES})
target_include_directories(${plugin} PRIVATE Source)
target_compile_definitions(${plugin} PUBLIC ${WTSYNTH_DEFS})

target_link_libraries(${plugin}
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_dsp
        WTSynthAssets
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
endforeach()
target_sources(WTSynth PRIVATE Source/SynthEngine.cpp)
target_compile_definitions(WTSynthFX PUBLIC WTSYNTH_FX=1)

if(WTSYNTH_BUILD_TESTS)
    juce_add_console_app(WTSynthTests PRODUCT_NAME "WTSynthTests")
    target_sources(WTSynthTests PRIVATE Tests/RenderTest.cpp Source/SynthEngine.cpp ${WTSYNTH_DSP_SOURCES})
    target_include_directories(WTSynthTests PRIVATE Source)
    target_compile_definitions(WTSynthTests PRIVATE ${WTSYNTH_DEFS})
    target_link_libraries(WTSynthTests PRIVATE
        juce::juce_audio_basics juce::juce_core juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(MSVC)   # SynthEngine grew by the 2x-oversampling history (~29 KB per engine); main() holds many engines in one frame, MSVC does not overlap them
        target_link_options(WTSynthTests PRIVATE /STACK:33554432)
    endif()
    # Core rebuild: engine-level tests of the new filter types, second oscillator, Core tables, attack and timbre drift, plus their measurement tables.
    juce_add_console_app(WTSynthCoreTests PRODUCT_NAME "WTSynthCoreTests")
    target_sources(WTSynthCoreTests PRIVATE Tests/CoreTest.cpp Source/SynthEngine.cpp ${WTSYNTH_DSP_SOURCES})
    target_include_directories(WTSynthCoreTests PRIVATE Source)
    target_compile_definitions(WTSynthCoreTests PRIVATE ${WTSYNTH_DEFS})
    target_link_libraries(WTSynthCoreTests PRIVATE
        juce::juce_audio_basics juce::juce_core juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(MSVC)
        target_link_options(WTSynthCoreTests PRIVATE /STACK:33554432)
    endif()
    # Drives the real processor class the way a host does (reset, 0-sample blocks, tail, editor).
    add_executable(WTSynthHostTests Tests/HostContractTest.cpp Tests/FxTest.cpp Tests/FxModuleTest.cpp Tests/MelodyEchoTest.cpp Tests/Fx2Test.cpp Tests/FixTest.cpp Tests/HybridTest.cpp Tests/KornTest.cpp Tests/TableTest.cpp Tests/WayTest.cpp Tests/PlayTest.cpp Tests/Core2Test.cpp Tests/Core3Test.cpp)
    target_include_directories(WTSynthHostTests PRIVATE Source)
    target_compile_definitions(WTSynthHostTests PRIVATE WTSYNTH_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Tests")
    target_link_libraries(WTSynthHostTests PRIVATE WTSynth juce::juce_audio_utils juce::juce_audio_formats juce::juce_audio_processors juce::juce_gui_basics juce::juce_recommended_config_flags)
    if(MSVC)   # main() keeps ~40 WTSynthProcessor objects (34 KB each) in its frame; MSVC does not overlap them, the default 1 MB stack overflowed
        target_link_options(WTSynthHostTests PRIVATE /STACK:33554432)
    endif()
    # The same for the second plug-in, "WT Synth FX": built with WTSYNTH_FX=1, hence a program of its own.
    add_executable(WTSynthFxTests Tests/InputTest.cpp)
    target_include_directories(WTSynthFxTests PRIVATE Source)
    target_compile_definitions(WTSynthFxTests PRIVATE WTSYNTH_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Tests")
    target_link_libraries(WTSynthFxTests PRIVATE WTSynthFX juce::juce_audio_utils juce::juce_audio_formats juce::juce_audio_processors juce::juce_gui_basics juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(WTSynthFxTests PRIVATE /STACK:33554432)
    endif()
    # Messbank (Sound-Plan Paket 0): offline render + metrics, a tool (no pass/fail), not part of ctest.
    add_executable(WTSynthMeasure Tests/MeasureBench.cpp)
    target_include_directories(WTSynthMeasure PRIVATE Source)
    target_link_libraries(WTSynthMeasure PRIVATE WTSynth juce::juce_audio_utils juce::juce_audio_formats juce::juce_audio_processors juce::juce_dsp juce::juce_recommended_config_flags)
    # Wavetable generator command line (writes the 30 tables as WAV for inspection; plain C++, no JUCE).
    add_executable(WTSynthWtGen Tools/WtGenCli.cpp Source/WtGen.cpp)
    target_include_directories(WTSynthWtGen PRIVATE Source)
    # Factory sounds: recordings -> library file (Tools/werkklaenge/bauen.py calls it).
    add_executable(WTSynthKlangbau Tools/werkklaenge/klangbau.cpp)
    target_include_directories(WTSynthKlangbau PRIVATE Source)
    target_link_libraries(WTSynthKlangbau PRIVATE WTSynth juce::juce_audio_utils juce::juce_audio_formats juce::juce_audio_processors juce::juce_recommended_config_flags)
    # Melody generator port: C++ core against golden vectors from docs/melody-generator (+ extra vectors from core.js).
    juce_add_console_app(WTSynthMelodyTests PRODUCT_NAME "WTSynthMelodyTests")
    target_sources(WTSynthMelodyTests PRIVATE Tests/MelodyTest.cpp Source/MelodyCore.cpp Source/MelodyData.cpp Source/Sequencer.cpp Source/FactoryPresets.cpp)
    target_include_directories(WTSynthMelodyTests PRIVATE Source)
    target_compile_definitions(WTSynthMelodyTests PRIVATE
        WTSYNTH_DOCS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/docs/melody-generator" WTSYNTH_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Tests"
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(WTSynthMelodyTests PRIVATE juce::juce_core juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    # Sequencer: events in host tempo, identical for every block size (fake playhead), notes always released.
    add_executable(WTSynthSeqTests Tests/SequencerTest.cpp Source/Sequencer.cpp Source/MelodyCore.cpp Source/MelodyData.cpp)
    target_include_directories(WTSynthSeqTests PRIVATE Source)
    # Second engine (spectral model of a recording): analysis and playback on artificial signals, plain C++.
    add_executable(WTSynthSpectralTests Tests/SpectralTest.cpp Source/SpectralModel.cpp)
    target_include_directories(WTSynthSpectralTests PRIVATE Source)
    if(MSVC)
        target_link_options(WTSynthSpectralTests PRIVATE /STACK:33554432)
    endif()
    enable_testing()
    # ctest --parallel <cores> runs these side by side, so every test gets a folder of its own for temporary files. The two big programs run in pieces.
    # New tests need no entry here: host_rest runs every block from WTSYNTH_HOST_BLOCKS on, core_rest every part that is not in WTSYNTH_CORE_PARTS.
    # Entering them only makes the run shorter. A number or name that does not exist (any more) fails.
    function(wtsynth_test name seconds)      # seconds: rough duration, the long ones start first (cost); it does not limit anything
        add_test(NAME ${name} COMMAND ${ARGN})
        set(dir "${CMAKE_BINARY_DIR}/test-temp/${name}")
        file(MAKE_DIRECTORY "${dir}")
        set_tests_properties(${name} PROPERTIES COST ${seconds} ENVIRONMENT "TMPDIR=${dir};TMP=${dir};TEMP=${dir}")
    endfunction()
    wtsynth_test(sequencer 1 WTSynthSeqTests)
    wtsynth_test(melody_golden 1 WTSynthMelodyTests)
    wtsynth_test(offline_render 90 WTSynthTests)
    wtsynth_test(spectral_core 10 WTSynthSpectralTests)

    set(WTSYNTH_CORE_PARTS filter osc2 tables attack drift image osc3 motion spectral bits tempo)
    foreach(part IN LISTS WTSYNTH_CORE_PARTS)
        wtsynth_test(core_${part} 20 WTSynthCoreTests part ${part})
    endforeach()
    list(JOIN WTSYNTH_CORE_PARTS "," parts)
    wtsynth_test(core_rest 1 WTSynthCoreTests except ${parts})

    foreach(part identity through silence blocks chords beginnings bypass projects templates window)      # all parts of Tests/InputTest.cpp
        wtsynth_test(input_${part} 30 WTSynthFxTests ${part})
    endforeach()

    set(WTSYNTH_HOST_BLOCKS 520)
    math(EXPR last "${WTSYNTH_HOST_BLOCKS} - 1")
    foreach(n RANGE ${last})
        if(n EQUAL 38)      # all presets: by far the longest block, in five sections
            wtsynth_test(host_38_0 270 WTSynthHostTests shared 38 0 5)
            foreach(k RANGE 1 4)
                wtsynth_test(host_38_${k} 100 WTSynthHostTests shared 38 ${k} 5)
            endforeach()
        elseif(n MATCHES "^(14|15|16|19|20|27|44|52|54|56|57)$")
            wtsynth_test(host_${n} 60 WTSynthHostTests shared ${n})
        else()
            wtsynth_test(host_${n} 10 WTSynthHostTests shared ${n})
        endif()
    endforeach()
    wtsynth_test(host_rest 50 WTSynthHostTests shared ${WTSYNTH_HOST_BLOCKS}+)
    # The blocks that hold a limit against the clock (marked in the code) must not share the machine, nor may
    # the spectral test, which measures itself against real time.
    wtsynth_test(host_clock 70 WTSynthHostTests clock)
    set_tests_properties(host_clock spectral_core PROPERTIES RUN_SERIAL ON)
endif()

# The library of factory sounds is a file of its own and belongs next to the .vst3 bundle (the plugin looks there first, then in Documents/WT Synth).
set(WTSYNTH_LIB "${CMAKE_CURRENT_SOURCE_DIR}/Klaenge/WT-Synth-Klaenge.wtlib")
if(EXISTS "${WTSYNTH_LIB}")
    set(WTSYNTH_LIB_TO "${CMAKE_BINARY_DIR}/WTSynth_artefacts/$<CONFIG>/VST3/" "${CMAKE_BINARY_DIR}/WTSynth_artefacts/$<CONFIG>/Standalone/")
    if(TARGET WTSynthHostTests)
        list(APPEND WTSYNTH_LIB_TO "$<TARGET_FILE_DIR:WTSynthHostTests>/")
    endif()
    if(WTSYNTH_COPY_AFTER_BUILD AND WIN32)
        list(APPEND WTSYNTH_LIB_TO "$ENV{CommonProgramFiles}/VST3/")
    endif()
    set(WTSYNTH_LIB_COPY "")
    foreach(to IN LISTS WTSYNTH_LIB_TO)
        list(APPEND WTSYNTH_LIB_COPY COMMAND ${CMAKE_COMMAND} -E make_directory "${to}" COMMAND ${CMAKE_COMMAND} -E copy_if_different "${WTSYNTH_LIB}" "${to}")
    endforeach()
    add_custom_target(WTSynthLibrary ALL ${WTSYNTH_LIB_COPY} VERBATIM)
    add_dependencies(WTSynthLibrary WTSynth_VST3 WTSynth_Standalone)
endif()

# Both plug-ins in one folder: this is what the CI hands out, and the one library next to them serves both.
add_custom_target(WTSynthFXBeside ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_BINARY_DIR}/WTSynthFX_artefacts/$<CONFIG>/VST3/WT Synth FX.vst3" "${CMAKE_BINARY_DIR}/WTSynth_artefacts/$<CONFIG>/VST3/WT Synth FX.vst3" VERBATIM)
add_dependencies(WTSynthFXBeside WTSynthFX_VST3 WTSynth_VST3)
