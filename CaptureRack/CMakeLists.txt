cmake_minimum_required(VERSION 3.22)
project(CaptureRack VERSION 0.1.0 LANGUAGES C CXX)

# Capture Rack is its own project: its own build, look (Source/PluginLook.h), icon, tests and GitHub build
# (.github/workflows/capturerack.yml). Nothing in this folder is shared with the other plug-ins in the repo.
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

# NeuralAmpModelerCore and Eigen. Point the *_DIR_LOCAL variables at local checkouts to skip downloading.
set(NAM_DIR_LOCAL   "" CACHE PATH "Path to a local NeuralAmpModelerCore checkout (optional)")
set(EIGEN_DIR_LOCAL "" CACHE PATH "Path to a local Eigen include dir (optional)")
if(NAM_DIR_LOCAL)
    set(NAM_SOURCE_DIR ${NAM_DIR_LOCAL})
else()
    # Newest NAM core (supports A1 and A2 models). Pinned so builds are repeatable.
    FetchContent_Declare(namcore GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git
                                 GIT_TAG d3189ed482ded880c128bf312941266c4fa5ceec
                                 SOURCE_SUBDIR _none_)
    FetchContent_MakeAvailable(namcore)
    set(NAM_SOURCE_DIR ${namcore_SOURCE_DIR})
endif()
if(EIGEN_DIR_LOCAL)
    set(EIGEN_INCLUDE_DIR ${EIGEN_DIR_LOCAL})
else()
    FetchContent_Declare(eigen GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
                               GIT_TAG 3.4.0 GIT_SHALLOW TRUE
                               SOURCE_SUBDIR _none_)
    FetchContent_MakeAvailable(eigen)
    set(EIGEN_INCLUDE_DIR ${eigen_SOURCE_DIR})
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

juce_add_plugin(CaptureRack
    PRODUCT_NAME "Capture Rack"
    COMPANY_NAME "emac87"
    BUNDLE_ID "${EVAN_BUNDLE_PREFIX}.capturerack"
    PLUGIN_MANUFACTURER_CODE Emac
    PLUGIN_CODE Crak
    FORMATS ${PLUGIN_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    NEEDS_CURL TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/capturerack.png"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Capture Rack plays your guitar through the amp captures."
    ${EVAN_COMMON_OPTIONS}
    VST3_CATEGORIES Fx Distortion)

# NeuralAmpModelerCore (MIT). Built as an OBJECT library and linked straight into each
# plug-in binary: NAM registers its model types with static initialisers, which a linker
# would drop if the objects only lived inside a static library.
file(GLOB NAM_SOURCES CONFIGURE_DEPENDS ${NAM_SOURCE_DIR}/NAM/*.cpp ${NAM_SOURCE_DIR}/NAM/*/*.cpp)
add_library(nam_core OBJECT ${NAM_SOURCES})
set_target_properties(nam_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(nam_core PUBLIC ${NAM_SOURCE_DIR} ${NAM_SOURCE_DIR}/Dependencies/nlohmann ${EIGEN_INCLUDE_DIR})
target_compile_definitions(nam_core PUBLIC NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST)
if(MSVC)
    target_compile_options(nam_core PRIVATE /w /bigobj)
    target_compile_definitions(nam_core PUBLIC NOMINMAX)
else()
    target_compile_options(nam_core PRIVATE -w)
endif()

target_sources(CaptureRack PRIVATE
    Source/NamSlot.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)
foreach(fmt VST3 Standalone AU AUv3)
    if(TARGET CaptureRack_${fmt})
        target_link_libraries(CaptureRack_${fmt} PRIVATE nam_core)
    endif()
endforeach()

target_include_directories(CaptureRack PRIVATE
    ${NAM_SOURCE_DIR}
    ${NAM_SOURCE_DIR}/Dependencies/nlohmann
    ${EIGEN_INCLUDE_DIR})

target_compile_definitions(CaptureRack PRIVATE NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST)
target_compile_definitions(CaptureRack PUBLIC JUCE_USE_CURL=1 JUCE_LOAD_CURL_SYMBOLS_LAZILY=1)
if(MSVC)
    target_compile_options(CaptureRack PRIVATE /bigobj)
endif()
evan_plugin_defaults(CaptureRack)
evan_ios_archive(CaptureRack)

# Headless tests (-DBUILD_TESTS=ON, then: ctest --test-dir build).
option(BUILD_TESTS "Build the headless test program" OFF)
if(BUILD_TESTS)
    enable_testing()
    add_executable(rack_tests Tests/rack_tests.cpp)
    target_include_directories(rack_tests PRIVATE
        $<TARGET_PROPERTY:CaptureRack,INCLUDE_DIRECTORIES> ${CMAKE_CURRENT_SOURCE_DIR}/Source)
    target_compile_definitions(rack_tests PRIVATE $<TARGET_PROPERTY:CaptureRack,COMPILE_DEFINITIONS>)
    target_link_libraries(rack_tests PRIVATE CaptureRack nam_core)
    add_test(NAME rack_tests COMMAND rack_tests ${CMAKE_BINARY_DIR}/test-output)
endif()
