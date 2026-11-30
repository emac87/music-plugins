cmake_minimum_required(VERSION 3.22)
project(Chimera VERSION 1.0.0 LANGUAGES C CXX)

# Chimera: Evan's multi-engine synth (analog, wavetable, DX7-style FM, sampler, pluck).
# Mac: AU + VST3 + Standalone. Windows: VST3 + Standalone. iPhone/iPad (-G Xcode -DCMAKE_SYSTEM_NAME=iOS):
# AUv3 inside a Standalone app (tools/ship_chimera_ios.sh). Web: web/build.sh (Emscripten).
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT IOS AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

option(CHIMERA_BUILD_TESTS "Build the DSP unit tests" ON)
option(CHIMERA_BUILD_PLUGIN "Build the plug-in (needs JUCE)" ON)
set(CHIMERA_TEAM_ID "" CACHE STRING "Apple Development Team ID (iOS signing)")
set(CHIMERA_BUILD "1" CACHE STRING "Build number (CFBundleVersion); must increase for each TestFlight upload")
if(IOS)
    set(CHIMERA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
endif()

# DSP: pure C++17, no JUCE (also used by the web build).
file(GLOB CHIMERA_DSP_SOURCES CONFIGURE_DEPENDS Source/Synth/dsp/*.cpp)
add_library(chimera_dsp STATIC ${CHIMERA_DSP_SOURCES})
set_target_properties(chimera_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(chimera_dsp PUBLIC Source)
if(NOT MSVC)
    target_compile_options(chimera_dsp PRIVATE -Wall -Wextra)
endif()

if(CHIMERA_BUILD_TESTS)
    enable_testing()
    file(GLOB CHIMERA_TEST_SOURCES CONFIGURE_DEPENDS Tests/Synth*Tests.cpp)
    add_executable(chimera_tests Tests/TestMain.cpp ${CHIMERA_TEST_SOURCES})
    target_link_libraries(chimera_tests PRIVATE chimera_dsp)
    add_test(NAME synth COMMAND chimera_tests)
endif()

if(NOT CHIMERA_BUILD_PLUGIN)
    return()
endif()

# JUCE 8: a local checkout (the launchers pass ~/Documents/Claude Workbench/JUCE) or downloaded.
include(FetchContent)
set(CHIMERA_JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(CHIMERA_JUCE_DIR)
    add_subdirectory(${CHIMERA_JUCE_DIR} ${CMAKE_BINARY_DIR}/juce EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                              GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

# ---------------------------------------------------------------------------
# Chimera on its own: AU (macOS), VST3 and a Standalone app, from the same processor and editor
# (it started inside ELooper; same IDs so old projects and presets still load).
# ---------------------------------------------------------------------------
if(CHIMERA_BUILD_PLUGIN)
    set(CHIMERA_EXTRA "")
    if(IOS)
        set(CHIMERA_FORMATS AUv3 Standalone)
        set(CHIMERA_BUNDLE "com.evanmcintosh.chimera")   # App Store bundle ID (team 4YRKXPJ3P5)
        set(CHIMERA_EXTRA
            BUILD_VERSION "${CHIMERA_BUILD}"
            DEVELOPMENT_TEAM_ID "${CHIMERA_TEAM_ID}"
            ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/ChimeraIcon.png"
            TARGETED_DEVICE_FAMILY "1,2"
            BACKGROUND_AUDIO_ENABLED TRUE
            FILE_SHARING_ENABLED TRUE
            DOCUMENT_BROWSER_ENABLED TRUE
            REQUIRES_FULL_SCREEN TRUE    # landscape-only on iPad needs this (App Store rule)
            IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
            IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight)
    else()
        set(CHIMERA_FORMATS VST3 Standalone)
        if(APPLE)
            list(APPEND CHIMERA_FORMATS AU)
        endif()
        set(CHIMERA_BUNDLE "com.elooper.chimera")
    endif()
    juce_add_plugin(Chimera
        PRODUCT_NAME "Chimera"
        COMPANY_NAME "ELooper"
        BUNDLE_ID "${CHIMERA_BUNDLE}"
        ${CHIMERA_EXTRA}
        PLUGIN_MANUFACTURER_CODE Elpr
        PLUGIN_CODE Chmr
        FORMATS ${CHIMERA_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        VST3_CATEGORIES Instrument Synth
        DESCRIPTION "Multi-engine synth: analog, wavetable, DX7-style FM, sampler, pluck")
    file(GLOB CHIMERA_PLUGIN_SOURCES CONFIGURE_DEPENDS Source/Synth/plugin/*.cpp Source/Synth/ui/*.cpp)
    target_sources(Chimera PRIVATE ${CHIMERA_PLUGIN_SOURCES}
        Source/Synth/plugin/standalone/ChimeraPluginEntry.cpp
        Source/UI/ValueBar.cpp Source/UI/LookAndFeel.cpp)
    target_include_directories(Chimera PRIVATE Source)
    target_compile_definitions(Chimera PUBLIC
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1)
    target_link_libraries(Chimera PRIVATE
        chimera_dsp
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_gui_extra
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
    if(IOS)   # only the Standalone app goes into the archive (the AUv3 extension is embedded in it)
        set_target_properties(Chimera Chimera_AUv3 PROPERTIES XCODE_ATTRIBUTE_SKIP_INSTALL YES)
        set_target_properties(Chimera_Standalone PROPERTIES XCODE_ATTRIBUTE_SKIP_INSTALL NO
                              XCODE_ATTRIBUTE_INSTALL_PATH "$(LOCAL_APPS_DIR)")
    endif()
endif()
