cmake_minimum_required(VERSION 3.22)
project(Omniverb VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE lives next to this file (a symlink to Claude Workbench/JUCE on the Mac),
# or pass -DJUCE_DIR=/path/to/JUCE
if(NOT DEFINED JUCE_DIR)
    set(JUCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/JUCE)
endif()
add_subdirectory(${JUCE_DIR} JUCE)

option(OMNIVERB_TESTS "Build the headless render tests" OFF)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(OV_FORMATS AUv3 Standalone)
    set(OV_MIDI_IN FALSE)          # plain audio effect so every iOS host (GarageBand, AUM, Logic) lists it
elseif(APPLE)
    set(OV_FORMATS AU VST3 Standalone)
    set(OV_MIDI_IN TRUE)           # MIDI learn in Logic etc.
else()
    set(OV_FORMATS VST3 Standalone)
    set(OV_MIDI_IN TRUE)
endif()

set(EVAN_BUILD "1" CACHE STRING "Build number (CFBundleVersion)")
set(EVAN_TEAM_ID "4YRKXPJ3P5" CACHE STRING "Apple team")

juce_add_plugin(Omniverb
    COMPANY_NAME "Evan"
    BUNDLE_ID "com.evanmcintosh.omniverb"
    BUILD_VERSION "${EVAN_BUILD}"
    DEVELOPMENT_TEAM_ID "${EVAN_TEAM_ID}"
    PLUGIN_MANUFACTURER_CODE Evmc
    PLUGIN_CODE Omvb
    PRODUCT_NAME "Omniverb"
    FORMATS ${OV_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT ${OV_MIDI_IN}
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${APPLE}
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Omniverb uses the microphone or audio input to add reverb to your sound."
    FILE_SHARING_ENABLED TRUE
    DOCUMENT_BROWSER_ENABLED TRUE
    REQUIRES_FULL_SCREEN TRUE
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    VST3_CATEGORIES Fx Reverb
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(OV_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/DSP/ReverbSlot.cpp
    Source/DSP/ReverbEngine.cpp)

target_sources(Omniverb PRIVATE ${OV_SOURCES})

set(OV_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(Omniverb PUBLIC ${OV_DEFS})

target_link_libraries(Omniverb
    PRIVATE juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(OMNIVERB_TESTS)
    juce_add_console_app(OmniverbTests PRODUCT_NAME "OmniverbTests")
    target_sources(OmniverbTests PRIVATE Tests/RenderTests.cpp ${OV_SOURCES})
    target_compile_definitions(OmniverbTests PRIVATE ${OV_DEFS} JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(OmniverbTests PRIVATE juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
