#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Algos.h"
#include "../Params.h"

namespace ov
{
struct SlotParams
{
    int algo = Hall;
    float preMs = 20, size = 0.5f, decay = 2.5f, damp = 7000, diff = 0.75f, early = 0.35f;
    float modDepth = 0.3f, modRate = 0.6f, chr = 0.5f, level = 1.0f;
    float shimmerSemis = 12.0f;
    bool freeze = false;
};

// Size range (FDN / plate scale) each algorithm maps the 0..1 SIZE knob onto.
struct AlgoShape { float scaleLo, scaleHi, erScale; bool usesEarly; };
inline AlgoShape algoShape (int algo)
{
    switch (algo)
    {
        case Room:      return { 0.18f, 0.60f, 0.45f, true };
        case Chamber:   return { 0.40f, 0.95f, 0.70f, true };
        case Hall:      return { 0.80f, 1.80f, 1.10f, true };
        case Cathedral: return { 1.60f, 3.10f, 1.90f, true };
        case Ambience:  return { 0.06f, 0.30f, 0.25f, true };
        case EarlyRef:  return { 0.20f, 1.80f, 1.00f, true };
        case Plate:     return { 0.45f, 1.60f, 0.00f, false };
        case Vintage:   return { 0.50f, 1.60f, 0.90f, true };
        case Gated:     return { 0.40f, 1.10f, 0.60f, true };
        case Shimmer:   return { 0.90f, 2.20f, 1.00f, true };
        case Bloom:     return { 0.90f, 2.40f, 1.00f, true };
        case Cloud:     return { 0.80f, 2.00f, 1.00f, true };
        case Infinite:  return { 1.00f, 2.60f, 1.00f, true };
        case LoFi:      return { 0.40f, 1.40f, 0.70f, true };
        default:        return { 0.50f, 1.50f, 0.00f, false };
    }
}
inline bool algoUsesEarly (int algo) { return algoShape (algo).usesEarly && algo != EarlyRef; }
inline bool algoSupportsFreeze (int algo)
{
    return ! (algo == EarlyRef || algo == Nonlinear || algo == Reverse || algo == Convolution);
}

// One reverb slot: pre-delay, then the selected algorithm. Outputs wet signal only.
class ReverbSlot
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    // in/out may alias. n <= maxBlock.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const SlotParams& p);

    // Thread-safe: may be called from the message thread while audio runs.
    void loadImpulse (juce::AudioBuffer<float>&& ir, double irSampleRate);
    bool hasImpulse() const { return impulseLoaded.load(); }

    int currentAlgo() const { return activeAlgo; }
    float lastPeak = 0.0f;

private:
    void configure (const SlotParams& p);
    void runAlgo (float inL, float inR, float& outL, float& outR, const SlotParams& p);

    float sr = 48000.0f;
    int maxBlock = 512;
    int activeAlgo = -1, pendingAlgo = -1;
    float switchGain = 1.0f;
    int switchStage = 0;   // 0 = steady, 1 = fading out, 2 = fading in

    dsp::DelayLine preL, preR;
    dsp::Smooth preSmp;
    dsp::FDN8 fdn;
    dsp::EarlyReflections er;
    dsp::Plate plate;
    dsp::Spring spring;
    dsp::TapCloud taps;
    dsp::BloomChain bloom;
    dsp::PitchShifter shiftL, shiftR;
    dsp::GrainCloud grainsL { 101u }, grainsR { 202u };
    dsp::DelayLine cloudL, cloudR, wowL, wowR;
    dsp::EnvFollower gateEnv, lofiEnv;
    dsp::OnePole lofiToneL, lofiToneR, vintAAL, vintAAR;
    dsp::Rng noise { 0x51EDu };
    float fbL = 0, fbR = 0;          // shimmer / cloud loop feedback
    float gateGain = 0, gateHoldLeft = 0;
    float wowPhase = 0, flutPhase = 0;
    float holdL = 0, holdR = 0; int holdCount = 0;
    float erGain = 0, lateGain = 1;
public:
    float shimmerK = 2.0f, cloudK = 0.7f;   // feedback scaling (tuned by the tests)
private:

    // convolution
    juce::dsp::Convolution conv;
    juce::AudioBuffer<float> convBuf;
    std::atomic<bool> impulseLoaded { false };
};
} // namespace ov
