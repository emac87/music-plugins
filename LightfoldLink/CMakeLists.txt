cmake_minimum_required(VERSION 3.22)
project(LightfoldLink VERSION 0.1.0 LANGUAGES C CXX)

# Lightfold Link: a pass-through effect that reports a track's sound, MIDI and the host's tempo to
# Lightfold (Evan's projection mapping app) on the same computer. Its own project, like every folder here.
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release [-DJUCE_DIR_LOCAL=<JUCE checkout>]

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

include(FetchContent)
set(JUCE_DIR_LOCAL "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(JUCE_DIR_LOCAL)
    add_subdirectory(${JUCE_DIR_LOCAL} ${CMAKE_BINARY_DIR}/juce EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                              GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

if(APPLE)
    set(LINK_FORMATS AU VST3)
else()
    set(LINK_FORMATS VST3)
endif()

juce_add_plugin(LightfoldLink
    COMPANY_NAME "Evan McIntosh"
    BUNDLE_ID "com.evanmcintosh.lightfoldlink"
    PLUGIN_MANUFACTURER_CODE Evmc
    PLUGIN_CODE LfLk
    PRODUCT_NAME "Lightfold Link"
    FORMATS ${LINK_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    VST3_CATEGORIES Fx Analyzer)

target_sources(LightfoldLink PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(LightfoldLink PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(LightfoldLink
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
