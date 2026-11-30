cmake_minimum_required(VERSION 3.22)
project(Omnidelay VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE lives next to this file (git clone https://github.com/juce-framework/JUCE.git JUCE),
# or pass -DJUCE_DIR=/path/to/JUCE
if(NOT DEFINED JUCE_DIR)
    set(JUCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/JUCE)
endif()
add_subdirectory(${JUCE_DIR} JUCE)

option(OMNIDELAY_TESTS "Build the headless render tests" OFF)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(OD_FORMATS AUv3 Standalone)
    set(OD_MIDI_IN FALSE)          # plain audio effect so every iOS host (GarageBand, AUM, Logic) lists it
elseif(APPLE)
    set(OD_FORMATS AU VST3 Standalone)
    set(OD_MIDI_IN TRUE)           # MIDI learn in Logic etc.
else()
    set(OD_FORMATS VST3 Standalone)
    set(OD_MIDI_IN TRUE)
endif()

set(EVAN_BUILD "1" CACHE STRING "Build number (CFBundleVersion)")
set(EVAN_TEAM_ID "4YRKXPJ3P5" CACHE STRING "Apple team")

juce_add_plugin(Omnidelay
    COMPANY_NAME "Evan"
    BUNDLE_ID "com.evanmcintosh.omnidelay"
    BUILD_VERSION "${EVAN_BUILD}"
    DEVELOPMENT_TEAM_ID "${EVAN_TEAM_ID}"
    PLUGIN_MANUFACTURER_CODE Evmc
    PLUGIN_CODE Omdl
    PRODUCT_NAME "Omnidelay"
    FORMATS ${OD_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT ${OD_MIDI_IN}
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${APPLE}
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Omnidelay uses the microphone or audio input to add delay to your sound."
    REQUIRES_FULL_SCREEN TRUE
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    VST3_CATEGORIES Fx Delay)

set(OD_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/DSP/DelayEngine.cpp)

target_sources(Omnidelay PRIVATE ${OD_SOURCES})

set(OD_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(Omnidelay PUBLIC ${OD_DEFS})

target_link_libraries(Omnidelay
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(OMNIDELAY_TESTS)
    juce_add_console_app(OmnidelayTests PRODUCT_NAME "OmnidelayTests")
    target_sources(OmnidelayTests PRIVATE Tests/RenderTests.cpp ${OD_SOURCES})
    target_compile_definitions(OmnidelayTests PRIVATE ${OD_DEFS} JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(OmnidelayTests PRIVATE juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
