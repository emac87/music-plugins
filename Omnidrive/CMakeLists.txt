cmake_minimum_required(VERSION 3.22)
project(Omnidrive VERSION 1.0.0)

# Omnidrive: multiband saturation and distortion with stacked stages and modulation.
#   Mac:          AU + VST3 + Standalone app     (tools/build_mac.command)
#   iPhone/iPad:  AUv3 inside the Standalone app (tools/ship_ios.sh)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    enable_language(OBJCXX)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is a symlink next to this file (~/Documents/Claude Workbench/JUCE), or pass -DJUCE_DIR=/path/to/JUCE
if(NOT DEFINED JUCE_DIR)
    set(JUCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/JUCE)
endif()
add_subdirectory(${JUCE_DIR} JUCE EXCLUDE_FROM_ALL)

option(OMNIDRIVE_TESTS "Build the headless sound tests and the screenshot tool" OFF)
set(EVAN_BUILD "1" CACHE STRING "Build number (CFBundleVersion)")
set(EVAN_TEAM_ID "4YRKXPJ3P5" CACHE STRING "Apple team")

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(OD_FORMATS AUv3 Standalone)
    set(OD_MIDI_IN FALSE)          # plain audio effect so every iOS host lists it
elseif(APPLE)
    set(OD_FORMATS AU VST3 Standalone)
    set(OD_MIDI_IN TRUE)
else()
    set(OD_FORMATS VST3 Standalone)
    set(OD_MIDI_IN TRUE)
endif()

# Codes and bundle ID never change once released (hosts and saved sessions use them).
juce_add_plugin(Omnidrive
    COMPANY_NAME "Evan"
    BUNDLE_ID "com.evanmcintosh.omnidrive"
    BUILD_VERSION "${EVAN_BUILD}"
    DEVELOPMENT_TEAM_ID "${EVAN_TEAM_ID}"
    PLUGIN_MANUFACTURER_CODE Evmc
    PLUGIN_CODE Omdr
    PRODUCT_NAME "Omnidrive"
    FORMATS ${OD_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT ${OD_MIDI_IN}
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Omnidrive uses the microphone or audio input so you can distort your own sound."
    BACKGROUND_AUDIO_ENABLED TRUE
    TARGETED_DEVICE_FAMILY "1,2"
    FILE_SHARING_ENABLED TRUE
    DOCUMENT_BROWSER_ENABLED TRUE
    REQUIRES_FULL_SCREEN FALSE
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationPortrait UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationPortrait UIInterfaceOrientationPortraitUpsideDown UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    VST3_CATEGORIES Fx Distortion
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(OD_CORE Source/Params.cpp Source/Presets.cpp Source/Engine.cpp Source/Dsp/Types.cpp Source/Dsp/Stage.cpp Source/Dsp/Band.cpp Source/PluginProcessor.cpp)
set(OD_UI Source/PluginEditor.cpp Source/Widgets.cpp Source/Panels.cpp)
set(OD_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0)

target_sources(Omnidrive PRIVATE ${OD_CORE} ${OD_UI})
target_compile_definitions(Omnidrive PUBLIC ${OD_DEFS})
target_link_libraries(Omnidrive
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # Only the app goes into the archive (the AUv3 is inside it)
    set_target_properties(Omnidrive Omnidrive_AUv3 PROPERTIES XCODE_ATTRIBUTE_SKIP_INSTALL YES)
    set_target_properties(Omnidrive_Standalone PROPERTIES XCODE_ATTRIBUTE_SKIP_INSTALL NO XCODE_ATTRIBUTE_INSTALL_PATH "$(LOCAL_APPS_DIR)")
endif()

if(OMNIDRIVE_TESTS)
    set(OD_PLUG JucePlugin_Name="Omnidrive" JucePlugin_WantsMidiInput=1 JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    juce_add_console_app(OmnidriveTests PRODUCT_NAME "OmnidriveTests")
    target_sources(OmnidriveTests PRIVATE Tests/SoundTests.cpp ${OD_CORE})
    target_compile_definitions(OmnidriveTests PRIVATE ${OD_DEFS} ${OD_PLUG} OMNIDRIVE_HEADLESS=1)
    target_link_libraries(OmnidriveTests PRIVATE juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/Tests/Screens.cpp)
        juce_add_console_app(OmnidriveScreens PRODUCT_NAME "OmnidriveScreens")
        target_sources(OmnidriveScreens PRIVATE Tests/Screens.cpp ${OD_CORE} ${OD_UI})
        target_compile_definitions(OmnidriveScreens PRIVATE ${OD_DEFS} ${OD_PLUG})
        target_link_libraries(OmnidriveScreens PRIVATE juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
    endif()
endif()
