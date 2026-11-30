#pragma once
#include "Blocks.h"
#include "../Params.h"
#include <array>

namespace od
{
// Plain values handed from the processor to the engine once per block.
struct EngineParams
{
    int   mode = Digital;
    float timeLms = 375, timeRms = 375;
    int   timeMode = 0;
    float feedback = 0.4f, crossfeed = 0, mix = 0.35f, inGainDb = 0, outGainDb = 0, width = 1;
    float lowCut = 60, highCut = 14000;
    int   filterType = FOff;
    float filterFreq = 1200, filterRes = 0.3f, tilt = 0, drive = 0;
    float wow = 0.25f, flutter = 0.2f, age = 0.25f;
    int   taps = 4;
    float tapSpread = 0, tapDecay = 0.4f, tapPan = 0.8f;
    float pitch = 12, shimmer = 0.5f, grainSize = 90, grainDensity = 0.5f, grainSpray = 0.3f;
    float diffusion = 0, bits = 8, downsample = 4;
    float duck = 0, duckRelease = 250;
    bool  freeze = false, limiter = true;
    int   lfoShape[2] { 0, 1 };
    float lfoHz[2] { 0.5f, 0.2f };
    float lfoPhase[2] { -1.0f, -1.0f };   // >= 0 forces the phase (host sync)
    float envAttack = 10, envRelease = 200;
    int   modSrc[numModSlots] {};
    int   modDst[numModSlots] {};
    float modAmt[numModSlots] {};
};

class DelayEngine
{
public:
    static constexpr float maxDelayMs = 6000.0f;

    void prepare (double sampleRate, int maxBlock);
    void reset();
    void process (float* left, float* right, int numSamples, const EngineParams& p);

    // For the UI
    float lastTimeMs[2] { 375, 375 };
    float lastWetPeak = 0, lastOutPeak = 0;
    float lastLfo[2] {}, lastEnv = 0;

private:
    struct BlockVals
    {
        int mode, filterType;
        float dTarget[2], fb, cross, wetG, dryG, outG, inG, width, drive, tiltLo, tiltHi;
        float ratio, shimmer, grainLen, overlaps, spray, diffusion, duck, crushLevels;
        int crushHold, taps;
        float tapPos[8], tapG[8], tapPL[8], tapPR[8], tapPan;
        float wowDepth, flutterDepth;
    };

    float processLoop (int c, float x, const BlockVals& b);
    float readStandard (int c, float target, float modOffset, int timeMode);

    float sr = 44100.0f;
    dsp::DelayLine line[2];
    dsp::SVF lowCutF[2], highCutF[2], loopF[2], bbdLP[2], lofiHP[2], lofiLP[2];
    dsp::OnePole tiltLP[2], tapeLP[2];
    dsp::Diffuser diff[2];
    dsp::PitchShifter shifter[2];
    dsp::ReverseReader rev[2];
    dsp::GrainCloud grains[2] { dsp::GrainCloud (101u), dsp::GrainCloud (202u) };
    dsp::Lfo lfo[2], wowLfo, flutterLfo;
    dsp::EnvFollower modEnv, duckEnv;
    dsp::Rng noise { 0xC0FFEEu };

    float dSmooth[2] { 1000, 1000 };
    float xfCur[2] { 1000, 1000 }, xfNext[2] { 1000, 1000 }, xfPos[2] { 0, 0 };
    float holdVal[2] {}; int holdCount[2] {};
    float wetGs = 0, dryGs = 1, fbS = 0, outGs = 1, inGs = 1;
    float limEnv = 0, limRel = 0.999f;
    bool  first = true;
};
} // namespace od
