#pragma once
// Roomprint — IR capture maths.
// Turns a recording of claps (or a balloon pop / starter pistol / sine sweep)
// into an impulse response. Pure C++ + juce_audio_basics, no GUI, so it can be
// unit-tested on any platform.

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

namespace rp
{
    enum class Correction
    {
        none,       // use the clap exactly as recorded
        generic,    // gentle EQ that compensates for a typical hand clap's thin low end
        reference   // deconvolve with a close-mic "reference clap" (most accurate)
    };

    struct ClapSettings
    {
        Correction correction = Correction::generic;
        bool  averageClaps   = false;  // average all good claps (less noise, can soften highs)
        float maxLengthSec   = 8.0f;
    };

    struct CaptureResult
    {
        bool ok = false;
        juce::String error;

        juce::AudioBuffer<float> ir;   // mono, peak-normalised to 0.9
        double sampleRate = 48000.0;

        int   impulsesFound = 0;
        int   impulsesUsed  = 0;
        float rt60Seconds   = -1.0f;   // -1 = could not measure
        float snrDb         = 0.0f;    // peak vs. noise floor
        bool  clipped       = false;
        juce::StringArray warnings;

        juce::String qualityLabel() const;   // "Excellent" / "Good" / "Fair" / "Poor"
    };

    // ---- Main entry points ---------------------------------------------------

    // A recording that contains one or more impulsive sounds (claps, a balloon
    // pop, a starter pistol, a snapped wooden board...).
    CaptureResult processImpulseRecording (const float* data, int numSamples, double sampleRate,
                                           const ClapSettings& settings,
                                           const float* referenceClap = nullptr, int referenceLength = 0);

    // A recording made while playing the exponential sweep from makeExpSweep().
    CaptureResult processSweepRecording (const float* recording, int numSamples,
                                         const std::vector<float>& sweep, double sampleRate,
                                         float f1, float f2, float maxLengthSec = 8.0f);

    // ---- Building blocks (exposed for tests / UI) ----------------------------

    std::vector<float> makeExpSweep (double sampleRate, float seconds, float f1, float f2, float amplitude = 0.5f);

    // Positions (sample index of the peak) of distinct impulses in a recording.
    std::vector<int> findImpulses (const float* data, int numSamples, double sampleRate, float* noiseFloorOut = nullptr);

    // Reverb time from Schroeder backward integration (T20 or T10 extrapolated).
    float estimateRT60 (const float* ir, int numSamples, double sampleRate);

    // Linear convolution via FFT (double precision internally).
    std::vector<float> fftConvolve (const float* a, int na, const float* b, int nb);

    // Spectral division y / x, with the inverse of x limited to maxBoostDb
    // above its strongest band (so weak bands get lifted, never blown up).
    std::vector<float> deconvolve (const float* y, int ny, const float* x, int nx, double maxBoostDb = 24.0);
}
