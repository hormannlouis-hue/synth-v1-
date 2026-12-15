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

if(WIN32)
    set(WTSYNTH_VST3_DIR "C:/Program Files/Common Files/VST3")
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
    COPY_PLUGIN_AFTER_BUILD ${WTSYNTH_COPY_AFTER_BUILD})

if(WIN32 AND WTSYNTH_COPY_AFTER_BUILD)
    set_target_properties(WTSynth_VST3 PROPERTIES JUCE_VST3_COPY_DIR "${WTSYNTH_VST3_DIR}")
endif()

# DSP is a plain static library so tests can link it without any plugin glue.
add_library(WTSynthDSP STATIC)
target_sources(WTSynthDSP PRIVATE
    Source/Wavetable.cpp
    Source/SynthEngine.cpp)
target_include_directories(WTSynthDSP PUBLIC Source)
target_compile_definitions(WTSynthDSP PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(WTSynthDSP PUBLIC
    juce::juce_audio_basics
    juce::juce_core
    juce::juce_dsp
    PRIVATE juce::juce_recommended_config_flags)

target_sources(WTSynth PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(WTSynth PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(WTSynth
    PRIVATE
        WTSynthDSP
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(WTSYNTH_BUILD_TESTS)
    add_executable(WTSynthTests Tests/RenderTest.cpp)
    target_link_libraries(WTSynthTests PRIVATE WTSynthDSP juce::juce_recommended_warning_flags)
    enable_testing()
    add_test(NAME offline_render COMMAND WTSynthTests)
endif()
