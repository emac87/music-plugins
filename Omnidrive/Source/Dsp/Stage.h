#pragma once
#include "Math.h"
#include "Types.h"

namespace od
{
constexpr float kMaxDriveDb = 48.0f;

struct StageSettings
{
    int type = WarmTube;
    bool on = false;
    float drive = 12, chr = 0.5f, bias = 0, tone = 0, mix = 1, levelDb = 0;
    float drivePanDb[2] = { 0, 0 };
    bool autoGain = true;
    bool measuring = false;      // used while AutoGain builds its table
};

// One distortion stage, stereo, running at the oversampled rate.
class Stage
{
public:
    void prepare (int delaySamples);              // allocates (message thread)
    void setRate (float fs);
    void reset();
    void begin (const StageSettings& s, int n);   // ramps from the last settings over the next n samples
    void process (float* x, int ch, int n);       // may be called in smaller pieces
    void end();
    bool active() const { return live; }
    float smallSignalGain() const { return ssGain; }

private:
    struct Ch
    {
        float z[12] {};
        Svf f[5];
        float dcx = 0, dcy = 0, tilt = 0;
        int w = 0, pos = 0;
        Rng rng;
    };
    template <typename F> void run (float* x, Ch& s, int ch, int n, F&& f);
    void configure();
    float readDelay (const std::vector<float>& d, int w, float delay) const;

    float fs = 48000;
    int type = WarmTube, blockLen = 1;
    bool live = false, first = true;
    float chr = 0.5f, chrTarget = 0.5f, amt[2] {}, ssGain = 1;
    Ramp gain[2], bias, mix, level, tone;
    SvfCoef c[5];
    float dcR = 0.999f, tiltK = 0.1f;
    Ch st[2];
    std::vector<float> dl[2];
    int mask = 0;
};

// Loudness compensation: how much each type has to be turned down (or up) for a given drive.
// Measured once by running a test signal through every type.
class AutoGain
{
public:
    static const AutoGain& get();
    float db (int type, float driveDb) const;
    float steepest (int type) const { return slope[type]; }
private:
    AutoGain();
    static constexpr int points = 13;
    float table[numTypes][points], slope[numTypes];
};
}
