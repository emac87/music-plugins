#pragma once
#include "../Params.h"
#include "Stage.h"

namespace od
{
// Everything that happens inside one frequency band.
class Band
{
public:
    void prepare (int delaySamples)
    {
        for (auto& s : stages) s.prepare (delaySamples);
        int size = 1; while (size < delaySamples) size <<= 1;
        fbMask = size - 1;
        for (auto& f : fb) f.assign ((size_t) size, 0.0f);
    }
    void setRate (float f) { fs = f; for (auto& s : stages) s.setRate (f); reset(); }
    void reset()
    {
        for (auto& s : stages) s.reset();
        for (auto& f : fb) std::fill (f.begin(), f.end(), 0.0f);
        for (auto& a : filt) for (auto& b : a) b.reset();
        for (auto& a : eq) for (auto& b : a) b.reset();
        fbW = 0; env = 0; fbDc[0] = fbDc[1] = fbLp[0] = fbLp[1] = 0; first = true;
        for (float& c : cache) c = -999.0f;
    }

    // dry[ch] is this band's clean signal; wet and dry are added to the outputs.
    void process (float* const dry[2], float* outL, float* outR, float* dryL, float* dryR, int n,
                  const float* v, bool audible, bool midSide, bool autoGain, bool freeFb);
    float inPeak = 0, outPeak = 0, dynGainDb = 0;

private:
    void runStages (float* w[2], int n, int routing);
    void runFilter (float* w[2], int n, int type);
    void updateFilters (const float* v);

    static constexpr int maxN = 256;
    float fs = 48000;
    Stage stages[numStages];
    std::vector<float> fb[2]; int fbMask = 0, fbW = 0; float fbDc[2] {}, fbLp[2] {};
    Svf filt[3][2], eq[4][2];
    SvfCoef fc[3], ec[4];
    float cache[8] {};
    float env = 0; bool first = true;
    Ramp dyn, wet, dryG, lev[2], width, fbG, fbD;
    float buf[2][maxN], a[2][maxN], b2[2][maxN];
};
}
