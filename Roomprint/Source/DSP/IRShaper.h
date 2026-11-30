#pragma once
// Roomprint — reshapes an IR (size, decay, length, reverse, mono→stereo) and
// builds the synthetic starter presets.

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

namespace rp
{
    struct ShapeParams
    {
        float size    = 1.0f;   // 0.5 … 2.0  (time-stretch: bigger/smaller room)
        float decay   = 1.0f;   // 0.25 … 2.0 (multiplies the measured RT60)
        float length  = 1.0f;   // 0.05 … 1.0 (fraction of the IR kept)
        bool  reverse = false;
    };

    // Always returns a stereo buffer at the source sample rate.
    juce::AudioBuffer<float> shapeIR (const juce::AudioBuffer<float>& source, double sampleRate,
                                      float sourceRT60, const ShapeParams& params);

    // Makes a mono IR into a convincing stereo one: shared direct sound and early
    // reflections, decorrelated (all-pass) late tail in each ear.
    juce::AudioBuffer<float> monoToStereo (const juce::AudioBuffer<float>& mono, double sampleRate);

    struct SyntheticPreset { const char* name; float rt60; float brightness; float earlyMs; };
    const std::vector<SyntheticPreset>& getSyntheticPresets();
    juce::AudioBuffer<float> makeSyntheticIR (const SyntheticPreset& preset, double sampleRate);

    bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& ir, double sampleRate, int bitDepth = 24);
}
