cmake_minimum_required(VERSION 3.22)
project(Omnisampler VERSION 0.1.0 LANGUAGES C CXX)

# Omnisampler is its own project: its own build, look (Source/PluginLook.h), icon, tests and GitHub build
# (.github/workflows/omnisampler.yml). Nothing in this folder is shared with the other plug-ins in the repo.
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release [-DBUILD_TESTS=ON] [-DJUCE_DIR_LOCAL=<JUCE checkout>]

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

# Universal binaries on macOS unless the caller picked architectures.
if(APPLE AND NOT IOS AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

# JUCE 8: a local checkout (the scripts in tools/ pass the one in Claude Workbench) or downloaded.
include(FetchContent)
set(JUCE_DIR_LOCAL "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(JUCE_DIR_LOCAL)
    add_subdirectory(${JUCE_DIR_LOCAL} ${CMAKE_BINARY_DIR}/juce EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                              GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

# iPhone/iPad signing and build number (tools/ship_ios.sh sets these).
set(EVAN_TEAM_ID "" CACHE STRING "Apple Development Team ID (iOS signing)")
set(EVAN_BUILD "1" CACHE STRING "Build number (CFBundleVersion); must increase for each TestFlight upload")

if(IOS)
    set(PLUGIN_FORMATS AUv3 Standalone)
    set(EVAN_BUNDLE_PREFIX "com.evanmcintosh")   # App Store bundle IDs (team 4YRKXPJ3P5)
else()
    set(PLUGIN_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND PLUGIN_FORMATS AU)
    endif()
    set(EVAN_BUNDLE_PREFIX "com.emac87")
endif()

# iOS app options (ignored on desktop).
set(EVAN_COMMON_OPTIONS
    BUILD_VERSION "${EVAN_BUILD}"
    DEVELOPMENT_TEAM_ID "${EVAN_TEAM_ID}"
    TARGETED_DEVICE_FAMILY "1,2"
    BACKGROUND_AUDIO_ENABLED TRUE
    FILE_SHARING_ENABLED TRUE
    DOCUMENT_BROWSER_ENABLED TRUE
    REQUIRES_FULL_SCREEN FALSE
    APP_GROUPS_ENABLED FALSE
    IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationPortrait UIInterfaceOrientationPortraitUpsideDown UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight)

# On iOS only the Standalone app goes into the archive (the AUv3 extension is embedded in it).
function(evan_ios_archive name)
    if(IOS)
        set_target_properties(${name} ${name}_AUv3 PROPERTIES XCODE_ATTRIBUTE_SKIP_INSTALL YES)
        set_target_properties(${name}_Standalone PROPERTIES XCODE_ATTRIBUTE_SKIP_INSTALL NO XCODE_ATTRIBUTE_INSTALL_PATH "$(LOCAL_APPS_DIR)")
    endif()
endfunction()

function(evan_plugin_defaults target)
    target_compile_definitions(${target} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0)
    target_link_libraries(${target}
        PRIVATE juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags
               juce::juce_recommended_warning_flags)
endfunction()

# Omnisampler: an instrument (AU, VST3, Standalone, AUv3 on iOS), and on Mac/Windows also Omnisampler FX,
# the same sampler built as an effect that samples from its audio input.
# OMNI_SECTION says which sections this build has: 0 = Pads and Keys, 1 = Pads only, 2 = Keys only. Here: 0.
set(OMNI_SOURCES
    Source/Formats.cpp
    Source/Engine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Streamer.cpp
    Source/DrumSynth.cpp
    Source/Sf2.cpp
    Source/Exs.cpp
    Source/Ableton.cpp
    Source/Kontakt.cpp
    Source/DsExport.cpp
    Source/Capture.cpp
    Source/Sampling.cpp
    Source/SamplingPanel.cpp)

# The standalone app samples from the audio input, so macOS asks for microphone access.
set(OMNI_DESKTOP_OPTIONS "")
if(NOT IOS)
    set(OMNI_DESKTOP_OPTIONS
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "Omnisampler records from the audio input when you sample a sound.")
endif()

function(omni_target_setup target)
    target_sources(${target} PRIVATE ${OMNI_SOURCES})
    target_compile_definitions(${target} PUBLIC JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 OMNI_SECTION=0)
    if(NOT IOS)
        # The Auto Sampler can load another instrument plug-in and sample it.
        target_compile_definitions(${target} PUBLIC JUCE_PLUGINHOST_VST3=1)
        if(APPLE)
            target_compile_definitions(${target} PUBLIC JUCE_PLUGINHOST_AU=1)
        endif()
    endif()
    evan_plugin_defaults(${target})
endfunction()

# Plug-in codes and bundle IDs never change once released (hosts and saved sessions use them).
juce_add_plugin(Omnisampler
    PRODUCT_NAME "Omnisampler"
    COMPANY_NAME "emac87"
    BUNDLE_ID "${EVAN_BUNDLE_PREFIX}.omnisampler"
    PLUGIN_MANUFACTURER_CODE Emac
    PLUGIN_CODE Omns
    FORMATS ${PLUGIN_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/omnisampler.png"
    ${EVAN_COMMON_OPTIONS}
    ${OMNI_DESKTOP_OPTIONS}
    VST3_CATEGORIES Instrument Sampler)
omni_target_setup(Omnisampler)

if(IOS)
    # iPhone/iPad: the system file picker, with picked files copied into the app's own storage.
    target_sources(Omnisampler PRIVATE Source/IOSFiles.mm)
    target_link_libraries(Omnisampler PUBLIC "-framework UniformTypeIdentifiers")
endif()
evan_ios_archive(Omnisampler)

if(NOT IOS)
    # The FX version goes in an effects slot (after an instrument, or on an audio track) and samples
    # what comes in. It sends the Auto Sampler's notes out as MIDI where the host can route them.
    set(fx_formats VST3)
    if(APPLE)
        list(APPEND fx_formats AU)
    endif()
    juce_add_plugin(OmnisamplerFX
        PRODUCT_NAME "Omnisampler FX"
        COMPANY_NAME "emac87"
        BUNDLE_ID "${EVAN_BUNDLE_PREFIX}.omnisamplerfx"
        PLUGIN_MANUFACTURER_CODE Emac
        PLUGIN_CODE OmFx
        FORMATS ${fx_formats}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        AU_MAIN_TYPE kAudioUnitType_Effect
        VST3_CATEGORIES Fx Tools)
    omni_target_setup(OmnisamplerFX)
    target_compile_definitions(OmnisamplerFX PUBLIC OMNI_FX=1)
endif()

# Headless tests (-DBUILD_TESTS=ON, then: ctest --test-dir build).
option(BUILD_TESTS "Build the headless test program" OFF)
if(BUILD_TESTS)
    enable_testing()
    add_executable(omni_tests Tests/omni_tests.cpp)
    target_include_directories(omni_tests PRIVATE
        $<TARGET_PROPERTY:Omnisampler,INCLUDE_DIRECTORIES> ${CMAKE_CURRENT_SOURCE_DIR}/Source)
    target_compile_definitions(omni_tests PRIVATE $<TARGET_PROPERTY:Omnisampler,COMPILE_DEFINITIONS>)
    target_link_libraries(omni_tests PRIVATE Omnisampler)
    add_test(NAME omni_tests COMMAND omni_tests ${CMAKE_BINARY_DIR}/test-output)
endif()
