cmake_minimum_required(VERSION 3.22)
project(Shatterbeat VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: use a local checkout if given (-DSHATTERBEAT_JUCE_DIR=...), otherwise fetch 8.0.15.
set(SHATTERBEAT_JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout")
if(SHATTERBEAT_JUCE_DIR)
    add_subdirectory(${SHATTERBEAT_JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# Core DSP as a plain library (also used by the headless tests/demos).
add_library(shatterbeat_core STATIC core/Shatterbeat.cpp core/Presets.cpp)
target_include_directories(shatterbeat_core PUBLIC core)

if(APPLE)
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set(SB_FORMATS AUv3 Standalone)
    else()
        set(SB_FORMATS AU VST3 Standalone)
    endif()
else()
    set(SB_FORMATS VST3 Standalone)
endif()

set(EVAN_BUILD "1" CACHE STRING "Build number (CFBundleVersion)")
set(EVAN_TEAM_ID "4YRKXPJ3P5" CACHE STRING "Apple team")

juce_add_plugin(Shatterbeat
    COMPANY_NAME "Evan"
    PRODUCT_NAME "Shatterbeat"
    BUNDLE_ID com.evanmcintosh.shatterbeat
    BUILD_VERSION "${EVAN_BUILD}"
    DEVELOPMENT_TEAM_ID "${EVAN_TEAM_ID}"
    PLUGIN_MANUFACTURER_CODE Evmc
    PLUGIN_CODE Shbt
    FORMATS ${SB_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE          # pads on MIDI notes, expression pedal on a MIDI CC
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicEffect   # lets Logic route MIDI to an audio effect
    VST3_CATEGORIES Fx
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Shatterbeat's standalone app glitches live audio from your input."
    REQUIRES_FULL_SCREEN TRUE
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/plugin/Resources/icon.png"
    IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationPortrait UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationPortrait UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Shatterbeat PRIVATE plugin/Source/PluginProcessor.cpp plugin/Source/PluginEditor.cpp)
target_compile_definitions(Shatterbeat PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(Shatterbeat PRIVATE shatterbeat_core
    juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Headless tools (render demos + click test)
add_executable(sb_render_demos tools/render_demos.cpp)
target_link_libraries(sb_render_demos PRIVATE shatterbeat_core)
add_executable(sb_click_test tools/click_test.cpp)
target_link_libraries(sb_click_test PRIVATE shatterbeat_core)
