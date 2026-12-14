cmake_minimum_required(VERSION 3.22)
project(OvertureOrchestra VERSION 1.0.0 LANGUAGES C CXX)

# Overture Orchestra: a 16-part sampled orchestra (one instrument per MIDI channel) set up for Overture's 9 parts.
#   Mac:          AU + VST3 + Standalone app; samples live in ~/Music/Overture Orchestra/Samples (tools/build_mac.command copies them)
#   iPhone/iPad:  AUv3 inside the Standalone app; the samples are copied into the app (OO_SAMPLES_DIR)
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release [-DBUILD_TESTS=ON] [-DJUCE_DIR_LOCAL=<JUCE checkout>]

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT IOS AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

include(FetchContent)
set(JUCE_DIR_LOCAL "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(JUCE_DIR_LOCAL)
    add_subdirectory(${JUCE_DIR_LOCAL} ${CMAKE_BINARY_DIR}/juce EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

set(EVAN_TEAM_ID "" CACHE STRING "Apple Development Team ID (iOS signing)")
set(EVAN_BUILD "1" CACHE STRING "Build number (CFBundleVersion); must increase for each TestFlight upload")
set(OO_SAMPLES_DIR "$ENV{HOME}/Documents/Claude Workbench/installers/OvertureOrchestra/Samples" CACHE PATH "Prepared samples (orchestra.json + WAVs)")
option(OO_PLUGIN "Build the plug-in (off = only the headless test)" ON)

if(IOS)
    set(PLUGIN_FORMATS AUv3 Standalone)
    set(EVAN_BUNDLE_PREFIX "com.evanmcintosh")
else()
    set(PLUGIN_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND PLUGIN_FORMATS AU)
    endif()
    set(EVAN_BUNDLE_PREFIX "com.emac87")
endif()

set(OO_ENGINE Source/Library.cpp Source/Engine.cpp)

if(OO_PLUGIN)
    # Plug-in codes and bundle IDs never change once released (hosts and saved sessions use them).
    juce_add_plugin(OvertureOrchestra
        PRODUCT_NAME "Overture Orchestra"
        COMPANY_NAME "emac87"
        BUNDLE_ID "${EVAN_BUNDLE_PREFIX}.overtureorchestra"
        PLUGIN_MANUFACTURER_CODE Emac
        PLUGIN_CODE OvOr
        FORMATS ${PLUGIN_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
        BUILD_VERSION "${EVAN_BUILD}"
        DEVELOPMENT_TEAM_ID "${EVAN_TEAM_ID}"
        TARGETED_DEVICE_FAMILY "1,2"
        BACKGROUND_AUDIO_ENABLED TRUE
        REQUIRES_FULL_SCREEN FALSE
        APP_GROUPS_ENABLED FALSE
        IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight UIInterfaceOrientationPortrait
        IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationPortrait UIInterfaceOrientationPortraitUpsideDown UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
        VST3_CATEGORIES Instrument Sampler)

    target_sources(OvertureOrchestra PRIVATE ${OO_ENGINE} Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(OvertureOrchestra PRIVATE Source)
    target_compile_definitions(OvertureOrchestra PUBLIC
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0)
    target_link_libraries(OvertureOrchestra
        PRIVATE juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

    if(IOS)
        # Only the app goes into the archive (the AUv3 is inside it). The samples are copied into the app,
        # where both the app and the AUv3 find them (App.app/Samples).
        set_target_properties(OvertureOrchestra OvertureOrchestra_AUv3 PROPERTIES XCODE_ATTRIBUTE_SKIP_INSTALL YES)
        set_target_properties(OvertureOrchestra_Standalone PROPERTIES XCODE_ATTRIBUTE_SKIP_INSTALL NO XCODE_ATTRIBUTE_INSTALL_PATH "$(LOCAL_APPS_DIR)")
        add_custom_command(TARGET OvertureOrchestra_Standalone POST_BUILD
            COMMAND rsync -a --delete --exclude "_cache.json" "${OO_SAMPLES_DIR}/" "$<TARGET_BUNDLE_DIR:OvertureOrchestra_Standalone>/Samples/"
            COMMENT "Copying the Overture Orchestra samples into the app")
    endif()
endif()

# Headless test: renders the built-in demo and every instrument to WAV files and checks them.
option(BUILD_TESTS "Build the headless test program" OFF)
if(BUILD_TESTS)
    juce_add_console_app(oo_render PRODUCT_NAME "oo_render")
    target_sources(oo_render PRIVATE Tests/render_test.cpp ${OO_ENGINE})
    target_include_directories(oo_render PRIVATE Source)
    target_compile_definitions(oo_render PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    target_link_libraries(oo_render PRIVATE juce::juce_audio_formats juce::juce_dsp juce::juce_recommended_config_flags)
endif()
