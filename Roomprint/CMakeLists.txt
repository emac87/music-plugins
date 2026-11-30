cmake_minimum_required(VERSION 3.22)

project(Roomprint VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS")

# ---- JUCE -------------------------------------------------------------------
# Uses ../JUCE or ~/Documents/Claude Workbench/JUCE if present, else downloads it.
set(ROOMPRINT_JUCE_DIR "" CACHE PATH "Path to a JUCE checkout (optional)")
if(NOT ROOMPRINT_JUCE_DIR)
    foreach(candidate "${CMAKE_CURRENT_SOURCE_DIR}/../JUCE" "$ENV{HOME}/Documents/Claude Workbench/JUCE")
        if(EXISTS "${candidate}/CMakeLists.txt")
            set(ROOMPRINT_JUCE_DIR "${candidate}")
            break()
        endif()
    endforeach()
endif()

if(ROOMPRINT_JUCE_DIR)
    message(STATUS "Using JUCE at ${ROOMPRINT_JUCE_DIR}")
    add_subdirectory("${ROOMPRINT_JUCE_DIR}" JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---- Formats per platform ----------------------------------------------------
if(IOS)
    set(ROOMPRINT_FORMATS AUv3 Standalone)
elseif(APPLE)
    set(ROOMPRINT_FORMATS AU AUv3 VST3 Standalone)
else()
    set(ROOMPRINT_FORMATS VST3 Standalone)   # Linux/Windows: handy for development
endif()

set(ROOMPRINT_TEAM_ID "" CACHE STRING "Apple Development Team ID (needed for iOS/AUv3 signing)")
set(ROOMPRINT_BUILD "1" CACHE STRING "Build number (CFBundleVersion); must increase for each TestFlight upload")

juce_add_plugin(Roomprint
    COMPANY_NAME "Evan McIntosh"
    COMPANY_WEBSITE ""
    BUNDLE_ID "com.evanmcintosh.roomprint"
    PLUGIN_MANUFACTURER_CODE Evmc
    PLUGIN_CODE Rmpt
    PRODUCT_NAME "Roomprint"
    BUILD_VERSION "${ROOMPRINT_BUILD}"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    DESCRIPTION "Capture any room with a clap and use it as a reverb"
    FORMATS ${ROOMPRINT_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Reverb
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Roomprint listens to your claps to capture the sound of a room."
    FILE_SHARING_ENABLED TRUE
    DOCUMENT_BROWSER_ENABLED TRUE
    BACKGROUND_AUDIO_ENABLED TRUE
    REQUIRES_FULL_SCREEN FALSE
    IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationPortrait UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationPortrait UIInterfaceOrientationPortraitUpsideDown UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    TARGETED_DEVICE_FAMILY "1,2"
    DEVELOPMENT_TEAM_ID "${ROOMPRINT_TEAM_ID}"
    APP_GROUPS_ENABLED FALSE
    # macOS: AUv3 extensions must be sandboxed; these let it use the mic and Save/Open dialogs
    APP_SANDBOX_ENABLED TRUE
    APP_SANDBOX_OPTIONS com.apple.security.device.audio-input com.apple.security.files.user-selected.read-write
    AU_SANDBOX_SAFE TRUE)

target_sources(Roomprint PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/UI/Widgets.cpp
    Source/UI/ReverbPage.cpp
    Source/UI/CaptureWizard.cpp
    Source/UI/GuidePage.cpp
    Source/DSP/IRCapture.cpp
    Source/DSP/IRShaper.cpp)

target_compile_definitions(Roomprint PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Roomprint
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# ---- Tests (desktop only) ----------------------------------------------------
option(ROOMPRINT_BUILD_TESTS "Build the IR maths test" OFF)
if(ROOMPRINT_BUILD_TESTS AND NOT IOS)
    juce_add_console_app(RoomprintTests PRODUCT_NAME "RoomprintTests")
    target_sources(RoomprintTests PRIVATE tests/ir_test.cpp Source/DSP/IRCapture.cpp Source/DSP/IRShaper.cpp)
    target_compile_definitions(RoomprintTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(RoomprintTests PRIVATE juce::juce_audio_formats juce::juce_recommended_config_flags)

    juce_add_console_app(RoomprintPluginTests PRODUCT_NAME "RoomprintPluginTests")
    target_sources(RoomprintPluginTests PRIVATE tests/plugin_test.cpp
        Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/UI/Widgets.cpp Source/UI/ReverbPage.cpp
        Source/UI/CaptureWizard.cpp Source/UI/GuidePage.cpp Source/DSP/IRCapture.cpp Source/DSP/IRShaper.cpp)
    target_compile_definitions(RoomprintPluginTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Build_Standalone=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(RoomprintPluginTests PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()

# ---- iOS archive settings (TestFlight) ---------------------------------------
# Only the Standalone app goes into the archive; the shared-code library and the
# AUv3 extension (embedded in the app) are skipped so Xcode makes an iOS App archive.
if(IOS)
    set_target_properties(Roomprint Roomprint_AUv3 PROPERTIES XCODE_ATTRIBUTE_SKIP_INSTALL YES)
    set_target_properties(Roomprint_Standalone PROPERTIES
        XCODE_ATTRIBUTE_SKIP_INSTALL NO
        XCODE_ATTRIBUTE_INSTALL_PATH "$(LOCAL_APPS_DIR)")
endif()
