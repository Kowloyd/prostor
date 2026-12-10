cmake_minimum_required(VERSION 3.22)

project(PROSTOR VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
# Windows: static MSVC runtime -> no Visual C++ Redistributable needed
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# ------------------------------------------------------------------------------
# JUCE: use a local checkout if given (-DPROSTOR_JUCE_PATH=/path/to/JUCE),
# otherwise download JUCE 8 automatically.
# ------------------------------------------------------------------------------
set(PROSTOR_JUCE_PATH "" CACHE PATH "Path to a local JUCE checkout (optional)")

if(PROSTOR_JUCE_PATH)
    add_subdirectory(${PROSTOR_JUCE_PATH} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ------------------------------------------------------------------------------
if(APPLE)
    set(PROSTOR_DEFAULT_FORMATS VST3 AU Standalone)
else()
    set(PROSTOR_DEFAULT_FORMATS VST3 Standalone)
endif()
set(PROSTOR_FORMATS "${PROSTOR_DEFAULT_FORMATS}" CACHE STRING "Plugin formats to build")

juce_add_plugin(Prostor
    PRODUCT_NAME              "PROSTOR"          # file name (no "?" - not allowed on Windows)
    PLUGIN_NAME               "PROSTOR?"         # name shown in the DAW
    COMPANY_NAME              "Prostor Audio"
    BUNDLE_ID                 "com.prostoraudio.prostor"
    PLUGIN_MANUFACTURER_CODE  Prsa
    PLUGIN_CODE               Prst
    FORMATS                   ${PROSTOR_FORMATS}
    IS_SYNTH                  FALSE
    NEEDS_MIDI_INPUT          TRUE
    NEEDS_MIDI_OUTPUT         FALSE
    IS_MIDI_EFFECT            FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD   FALSE
    VST3_CATEGORIES           Fx Reverb Delay
    AU_MAIN_TYPE              kAudioUnitType_MusicEffect)

target_sources(Prostor PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(Prostor PRIVATE Source)

# Embedded resources: logo + optional custom font
#   Resources/logo.png
#   Resources/font.ttf  (or .otf)       - regular text
#   Resources/font_bold.ttf (or .otf)   - bold text (titles, labels)
set(PROSTOR_RESOURCES "")
set(PROSTOR_RESOURCE_DEFS "")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Resources/logo.png")
    list(APPEND PROSTOR_RESOURCES Resources/logo.png)
    list(APPEND PROSTOR_RESOURCE_DEFS PROSTOR_HAS_LOGO=1)
endif()
foreach(_f font font_bold)
    foreach(_ext ttf otf)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Resources/${_f}.${_ext}")
            list(APPEND PROSTOR_RESOURCES Resources/${_f}.${_ext})
            string(TOUPPER "${_f}_${_ext}" _up)
            list(APPEND PROSTOR_RESOURCE_DEFS PROSTOR_HAS_${_up}=1)
        endif()
    endforeach()
endforeach()
if(PROSTOR_RESOURCES)
    juce_add_binary_data(ProstorData SOURCES ${PROSTOR_RESOURCES})
    target_link_libraries(Prostor PRIVATE ProstorData)
    target_compile_definitions(Prostor PRIVATE ${PROSTOR_RESOURCE_DEFS})
endif()

target_compile_definitions(Prostor PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

# Build machines without the full X11 dev set (CI / headless tests only)
option(PROSTOR_MINIMAL_LINUX "Disable optional X11 extensions (headless builds)" OFF)
if(PROSTOR_MINIMAL_LINUX)
    target_compile_definitions(Prostor PUBLIC
        JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XSHM=0 JUCE_USE_XRENDER=0
        JUCE_ALSA=0 JUCE_JACK=0)
endif()

target_link_libraries(Prostor
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ------------------------------------------------------------------------------
# Optional headless test (state, MIDI learn, GUI snapshot)
option(PROSTOR_BUILD_TESTS "Build headless plugin test" OFF)
if(PROSTOR_BUILD_TESTS)
    juce_add_console_app(ProstorHostTest PRODUCT_NAME "ProstorHostTest")
    target_sources(ProstorHostTest PRIVATE tests/host_test.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(ProstorHostTest PRIVATE Source)
    get_target_property(_defs Prostor COMPILE_DEFINITIONS)
    target_compile_definitions(ProstorHostTest PRIVATE ${_defs} JUCE_STANDALONE_APPLICATION=0)
    target_link_libraries(ProstorHostTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
    if(TARGET ProstorData)
        target_link_libraries(ProstorHostTest PRIVATE ProstorData)
    endif()
endif()
