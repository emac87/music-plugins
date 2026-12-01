cmake_minimum_required(VERSION 3.22)
project(Omnimaster VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is a symlink next to this file (~/Documents/Claude Workbench/JUCE), or pass -DJUCE_DIR=/path/to/JUCE
if(NOT DEFINED JUCE_DIR)
    set(JUCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/JUCE)
endif()
add_subdirectory(${JUCE_DIR} JUCE)

option(OMNIMASTER_TESTS "Build the offline render test" OFF)

if(APPLE)
    set(OM_FORMATS AU VST3)
else()
    set(OM_FORMATS VST3)
endif()

juce_add_plugin(Omnimaster
    COMPANY_NAME "Evan"
    BUNDLE_ID "com.evanmcintosh.omnimaster"
    PLUGIN_MANUFACTURER_CODE Evmc
    PLUGIN_CODE Omms
    PRODUCT_NAME "Omnimaster"
    FORMATS ${OM_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${APPLE}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Mastering Dynamics)

set(OM_SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_sources(Omnimaster PRIVATE ${OM_SOURCES})

set(OM_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_compile_definitions(Omnimaster PUBLIC ${OM_DEFS})
target_link_libraries(Omnimaster
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(OMNIMASTER_TESTS)
    juce_add_console_app(OmnimasterRender PRODUCT_NAME "OmnimasterRender")
    target_sources(OmnimasterRender PRIVATE Tests/Render.cpp ${OM_SOURCES})
    target_compile_definitions(OmnimasterRender PRIVATE ${OM_DEFS} JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(OmnimasterRender PRIVATE juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags)
endif()
