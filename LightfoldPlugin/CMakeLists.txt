cmake_minimum_required(VERSION 3.22)
project(LightfoldPlugin VERSION 0.1.0 LANGUAGES C CXX)

# Lightfold as a plug-in: the whole projection mapping app (web/ = a copy of Lightfold's web core) shown in a
# web view inside the host, driven by the track's sound, MIDI and the host's tempo, with its own output window
# for the projector. Its own project, like every folder here.
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release [-DJUCE_DIR_LOCAL=<JUCE checkout>]
# Windows needs the WebView2 NuGet package to build (see .github/workflows/lightfoldplugin.yml).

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
    set(LF_FORMATS AU VST3 Standalone)
else()
    set(LF_FORMATS VST3 Standalone)
endif()

juce_add_plugin(LightfoldPlugin
    COMPANY_NAME "Evan McIntosh"
    BUNDLE_ID "com.evanmcintosh.lightfoldplugin"
    PLUGIN_MANUFACTURER_CODE Evmc
    PLUGIN_CODE Lfld
    PRODUCT_NAME "Lightfold"
    FORMATS ${LF_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    NEEDS_WEB_BROWSER TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Lightfold listens to sound so the visuals can move with it."
    NEEDS_WEBVIEW2 TRUE
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    VST3_CATEGORIES Fx Analyzer)

juce_add_binary_data(LightfoldWeb SOURCES
    web/index.html web/style.css web/icon.png
    web/js/app.js web/js/gl.js web/js/io.js web/js/presets.js web/js/visuals.js web/js/models.js)
set_target_properties(LightfoldWeb PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

target_sources(LightfoldPlugin PRIVATE Source/Plugin.cpp)
target_compile_definitions(LightfoldPlugin PUBLIC
    JUCE_WEB_BROWSER=1 JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
    JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(LightfoldPlugin
    PRIVATE LightfoldWeb juce::juce_audio_utils juce::juce_gui_extra
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
