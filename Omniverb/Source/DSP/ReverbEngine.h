#pragma once
#include "ReverbSlot.h"
#include <atomic>

namespace ov
{
struct EngineParams
{
    SlotParams slot[numSlots];
    int routing = RouteA;
    float blend = 0, mix = 0.3f, inGainDb = 0, outGainDb = 0, width = 1;
    float preLowCut = 20, preHighCut = 20000, postLowCut = 80, postHighCut = 16000, bass = 0, treble = 0;
    float duck = 0, duckRelease = 300, gate = 0, gateHold = 250, drive = 0, shimmerPitch = 12;
    bool freeze = false;
    int lfoShape[2] { 0, 1 };
    float lfoHz[2] { 0.3f, 0.1f };
    float lfoPhase[2] { -1.0f, -1.0f };   // >= 0: host-synced phase at block start
    float envAttack = 10, envRelease = 250;
    int modSrc[numModSlots] {}, modDst[numModSlots] {};
    float modAmt[numModSlots] {};
};

class ReverbEngine
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    void process (float* left, float* right, int n, const EngineParams& p);

    ReverbSlot slots[numSlots];

    // read by the UI
    float lastWetPeak = 0, lastOutPeak = 0, lastLfo[2] {}, lastEnv = 0;
    static constexpr int historySize = 240;   // ~3.6 s of wet level at 15 ms per point
    float history[historySize] {};
    std::atomic<int> historyWrite { 0 };

private:
    void processChunk (float* left, float* right, int n, const EngineParams& base);
    float modValue (int dest) const;

    static constexpr int chunk = 64;
    double sr = 48000.0;
    float wetL[chunk] {}, wetR[chunk] {}, bL[chunk] {}, bR[chunk] {}, inL[chunk] {}, inR[chunk] {};
    dsp::SVF preHpL, preHpR, preLpL, preLpR, postHpL, postHpR, postLpL, postLpR;
    dsp::Biquad bassL, bassR, trebL, trebR;
    dsp::Lfo lfo[2];
    dsp::EnvFollower modEnv, duckEnv, gateEnv;
    float lfoVal[2] {}, envVal = 0, gateGain = 1, gateHoldLeft = 0;
    float modSum[NumDests] {};
    bool bWasActive = false;
    float histAcc = 0; int histCount = 0, histLen = 720;
    float wetPeakAcc = 0, outPeakAcc = 0;
};
} // namespace ov
