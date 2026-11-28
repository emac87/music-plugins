# Omnisampler, Omni Pads and Omni Keys: instruments (AU, VST3, Standalone, AUv3 on iOS), and on Mac/Windows
# also an FX version of each, the same sampler built as an effect that samples from its audio input.
set(OMNI_SOURCES
    Source/Formats.cpp
    Source/Engine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Streamer.cpp
    Source/DrumSynth.cpp
    Source/Sf2.cpp
    Source/Exs.cpp
    Source/Ableton.cpp
    Source/Kontakt.cpp
    Source/DsExport.cpp
    Source/Capture.cpp
    Source/Sampling.cpp
    Source/SamplingPanel.cpp)

# The standalone app samples from the audio input, so macOS asks for microphone access.
set(OMNI_DESKTOP_OPTIONS "")
if(NOT IOS)
    set(OMNI_DESKTOP_OPTIONS
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "Omnisampler records from the audio input when you sample a sound.")
endif()

function(omni_target_setup target)
    target_sources(${target} PRIVATE ${OMNI_SOURCES})
    target_compile_definitions(${target} PUBLIC JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1)
    if(NOT IOS)
        # The Auto Sampler can load another instrument plug-in and sample it.
        target_compile_definitions(${target} PUBLIC JUCE_PLUGINHOST_VST3=1)
        if(APPLE)
            target_compile_definitions(${target} PUBLIC JUCE_PLUGINHOST_AU=1)
        endif()
    endif()
    evan_plugin_defaults(${target})
endfunction()

# Three instruments from the same code (OMNI_SECTION picks which sections a build has):
#   Omnisampler  (Pads + Keys)   Omni Pads (drum pads only)   Omni Keys (keyboard instruments only)
# Each has an FX version on Mac/Windows that goes in an effects slot and samples what comes in.
function(omni_add_variant target name bundle code fx_target fx_code section icon)
    juce_add_plugin(${target}
        PRODUCT_NAME "${name}"
        COMPANY_NAME "emac87"
        BUNDLE_ID "${EVAN_BUNDLE_PREFIX}.${bundle}"
        PLUGIN_MANUFACTURER_CODE Emac
        PLUGIN_CODE ${code}
        FORMATS ${PLUGIN_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        ICON_BIG "${CMAKE_SOURCE_DIR}/Shared/icons/${icon}"
        ${EVAN_COMMON_OPTIONS}
        ${OMNI_DESKTOP_OPTIONS}
        VST3_CATEGORIES Instrument Sampler)
    omni_target_setup(${target})
    target_compile_definitions(${target} PUBLIC OMNI_SECTION=${section})

    if(IOS)
        # iPhone/iPad: the system file picker, with picked files copied into the app's own storage.
        target_sources(${target} PRIVATE Source/IOSFiles.mm)
        target_link_libraries(${target} PUBLIC "-framework UniformTypeIdentifiers")
    endif()
    evan_ios_archive(${target})

    if(NOT IOS)
        # The FX version goes in an effects slot (after an instrument, or on an audio track) and samples
        # what comes in. It sends the Auto Sampler's notes out as MIDI where the host can route them.
        set(fx_formats VST3)
        if(APPLE)
            list(APPEND fx_formats AU)
        endif()
        juce_add_plugin(${fx_target}
            PRODUCT_NAME "${name} FX"
            COMPANY_NAME "emac87"
            BUNDLE_ID "${EVAN_BUNDLE_PREFIX}.${bundle}fx"
            PLUGIN_MANUFACTURER_CODE Emac
            PLUGIN_CODE ${fx_code}
            FORMATS ${fx_formats}
            IS_SYNTH FALSE
            NEEDS_MIDI_INPUT TRUE
            NEEDS_MIDI_OUTPUT TRUE
            IS_MIDI_EFFECT FALSE
            EDITOR_WANTS_KEYBOARD_FOCUS FALSE
            COPY_PLUGIN_AFTER_BUILD FALSE
            AU_MAIN_TYPE kAudioUnitType_Effect
            VST3_CATEGORIES Fx Tools)
        omni_target_setup(${fx_target})
        target_compile_definitions(${fx_target} PUBLIC OMNI_FX=1 OMNI_SECTION=${section})
    endif()
endfunction()

# Plug-in codes and bundle IDs never change once released (hosts and saved sessions use them).
option(BUILD_OMNI_PADS_KEYS "Also build Omni Pads and Omni Keys" ON)
omni_add_variant(Omnisampler "Omnisampler" omnisampler Omns OmnisamplerFX OmFx 0 omnisampler.png)
if(BUILD_OMNI_PADS_KEYS)
    omni_add_variant(OmniPads "Omni Pads" omnipads OmPd OmniPadsFX OPFx 1 omnipads.png)
    omni_add_variant(OmniKeys "Omni Keys" omnikeys OmKy OmniKeysFX OKFx 2 omnikeys.png)
endif()
