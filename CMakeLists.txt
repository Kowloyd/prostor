cmake_minimum_required(VERSION 3.22)

# macOS: universal binary (Apple Silicon M1–M5 + Intel). These must be set
# BEFORE project(), otherwise CMake ignores them. (No effect on Windows/Linux.)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
# Windows: static MSVC runtime -> no Visual C++ Redistributable needed
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(PROSTOR VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ------------------------------------------------------------------------------
# JUCE: use a local checkout if JUCE_DIR is given, otherwise download it.
#   cmake -B build -DJUCE_DIR=/path/to/JUCE
# ------------------------------------------------------------------------------
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# ------------------------------------------------------------------------------
set(PROSTOR_DEFAULT_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PROSTOR_DEFAULT_FORMATS AU)
endif()
set(PROSTOR_FORMATS "${PROSTOR_DEFAULT_FORMATS}" CACHE STRING "Plugin formats to build")

juce_add_binary_data(ProstorData SOURCES
    Resources/Inter-Medium.otf
    Resources/Inter-SemiBold.otf
    Resources/Montserrat-Regular.ttf
    Resources/Montserrat-SemiBold.ttf
    Resources/Montserrat-ExtraBold.ttf
    Resources/logo.png)

# Headless build machines without the full X11/ALSA dev set (local CI only)
option(PROSTOR_MINIMAL_LINUX "Disable optional X11 extensions and ALSA/JACK" OFF)

# Shared settings for every PROSTOR? plugin target
function(prostor_setup target)
    target_sources(${target} PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/ProstorLookAndFeel.cpp
        Source/Presets.cpp)
    target_include_directories(${target} PRIVATE Source)
    target_compile_definitions(${target} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)
    if(PROSTOR_MINIMAL_LINUX)
        target_compile_definitions(${target} PUBLIC
            JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XSHM=0 JUCE_USE_XRENDER=0
            JUCE_ALSA=0 JUCE_JACK=0)
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8)
    endif()
    target_link_libraries(${target}
        PRIVATE
            ProstorData
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endfunction()

# ------------------------------------------------------------------------------
# Main plugin: VST3 / AU (Audio FX) / Standalone.
# PRODUCT_NAME is the file name ("?" is not allowed in Windows file names);
# PLUGIN_NAME is what the DAW shows.
juce_add_plugin(Prostor
    COMPANY_NAME                "Prostor Audio"
    PLUGIN_NAME                 "PROSTOR?"
    PRODUCT_NAME                "PROSTOR"
    BUNDLE_ID                   "com.prostoraudio.prostor"
    PLUGIN_MANUFACTURER_CODE    Prsa
    PLUGIN_CODE                 Prst
    DESCRIPTION                 "Reverb + Delay"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            TRUE      # VST3: MIDI in/out on the effect (MIDI learn, Program Change)
    NEEDS_MIDI_OUTPUT           TRUE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Reverb Delay
    AU_MAIN_TYPE                kAudioUnitType_Effect        # Logic: insert in any Audio FX slot
    FORMATS                     ${PROSTOR_FORMATS})
prostor_setup(Prostor)

# ------------------------------------------------------------------------------
# macOS only: "PROSTOR? MIDI", the same plugin as an AU MIDI-controlled effect.
# Logic only sends MIDI to Audio Units of this type: load it on a software
# instrument track (AU MIDI-controlled Effects) and pick the guitar track in its
# Side Chain menu. Then the built-in MIDI LEARN, Program Change and MIDI OUT work.
if(APPLE)
    juce_add_plugin(ProstorMidi
        COMPANY_NAME                "Prostor Audio"
        PLUGIN_NAME                 "PROSTOR? MIDI"
        PRODUCT_NAME                "PROSTOR MIDI"
        BUNDLE_ID                   "com.prostoraudio.prostor.midi"
        PLUGIN_MANUFACTURER_CODE    Prsa
        PLUGIN_CODE                 Prs2
        DESCRIPTION                 "Reverb + Delay (MIDI-controlled)"
        IS_SYNTH                    FALSE
        NEEDS_MIDI_INPUT            TRUE
        NEEDS_MIDI_OUTPUT           TRUE
        IS_MIDI_EFFECT              FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD     FALSE
        AU_MAIN_TYPE                kAudioUnitType_MusicEffect
        FORMATS                     AU)
    prostor_setup(ProstorMidi)
    target_compile_definitions(ProstorMidi PUBLIC PROSTOR_SIDECHAIN_INPUT=1)
endif()

# ------------------------------------------------------------------------------
# DSP unit test (no JUCE):  ctest --test-dir build
# ------------------------------------------------------------------------------
enable_testing()
add_executable(ProstorEngineTest tests/engine_test.cpp)
target_include_directories(ProstorEngineTest PRIVATE Source)
add_test(NAME engine COMMAND ProstorEngineTest)

# Plugin-level tests and the GUI snapshot tool (development / CI):
#   cmake -B build -DPROSTOR_PLUGIN_TESTS=ON
option(PROSTOR_PLUGIN_TESTS "Build plugin-level tests" OFF)
if(PROSTOR_PLUGIN_TESTS)
    foreach(t ProstorPluginTest ProstorSnapshot)
        add_executable(${t})
        set_target_properties(${t} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${t}_artefacts/$<CONFIG>")
        # compile against the plugin's own JUCE configuration and link its shared code
        target_include_directories(${t} PRIVATE $<TARGET_PROPERTY:Prostor,INCLUDE_DIRECTORIES>)
        target_compile_definitions(${t} PRIVATE $<TARGET_PROPERTY:Prostor,COMPILE_DEFINITIONS>)
        target_link_libraries(${t} PRIVATE Prostor)
        if(MSVC)
            target_compile_options(${t} PRIVATE /utf-8)
        endif()
    endforeach()
    target_sources(ProstorPluginTest PRIVATE tests/plugin_test.cpp)
    target_sources(ProstorSnapshot PRIVATE tests/snapshot.cpp)
endif()
