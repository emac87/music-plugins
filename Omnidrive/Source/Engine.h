#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Dsp/Band.h"
#include "Dsp/Splitter.h"

namespace od
{
struct Transport { double bpm = 120, ppq = 0; bool playing = false; };

// State that isn't a host parameter: where the modulation goes and what the step LFOs play.
struct ModState
{
    std::atomic<int> src[numModSlots], dst[numModSlots];
    std::atomic<float> step[numLfos][numSteps], stepGlide[numLfos][numSteps];
    ModState() { for (auto& s : src) s = 0; for (auto& d : dst) d = -1; for (auto& a : step) for (auto& b : a) b = 0; for (auto& a : stepGlide) for (auto& b : a) b = 0; }
};

class Engine
{
public:
    static constexpr int block = 16;                 // modulation updates every 16 samples

    explicit Engine (ModState& m);
    void prepare (double sampleRate, int maxBlock);
    void process (float* l, float* r, const float* scL, const float* scR, int n, const std::atomic<float>* const* raw,
                  const Transport& t, const juce::MidiBuffer* midi);
    int latencyFor (int quality, int phase) const;
    int latency() const { return latencyNow; }

    // For the screen
    std::atomic<float> sourceValue[numModSources], live[numParams], lfoPhase[numLfos];
    std::atomic<float> bandIn[numBands], bandOut[numBands], bandDyn[numBands], peakIn[2], peakOut[2], limiterDb { 0 };
    static constexpr int scopeSize = 16384;
    std::vector<float> scopeIn, scopeOut;
    std::atomic<int> scopePos { 0 };

private:
    struct Lfo { double ph = 0; int cycle = -1; float cur = 0, next = 0, drift = 0; bool done = false; Rng rng; float last = 0; };
    struct Fol { float env = 0, slow = 0; };
    struct Env { int stage = 0; float v = 0; };

    void applyStructure (const float* v);
    void updateSources (const float* l, const float* r, const float* scL, const float* scR, int n, const Transport& t, double ppq);
    void handleMidi (const juce::MidiMessage& m);
    float lfoValue (int i, float phase, int shape);
    int osFor (int quality) const;

    ModState& ms;
    double sr = 48000;
    int maxBlock = 512, osLog2 = 0, curQuality = -1, curPhase = -1, curBands = 0, latencyNow = 0;
    std::unique_ptr<juce::dsp::Oversampling<float>> os[2][5];
    Splitter split;
    Band bands[numBands];
    std::vector<float> smooth, v, target;
    juce::AudioBuffer<float> work, osOut, osDry;
    float bandBuf[numBands][2][256];
    float* bandPtr[numBands][2];
    bool primed = false;
    Ramp fade, inG, outG, mixG;
    float smoothK = 0.1f;

    Lfo lfo[numLfos]; Fol fol[numFollowers]; Env env[numEnvs];
    float src[numModSources] {};
    float hitFast = 0, hitSlow = 0; int hitWait = 0; bool hit = false;
    int notesHeld = 0; bool noteOn = false; float midiVal[5] {};
    float bandPk[numBands] {};
    float lim = 1;
    std::vector<float> bypassDelay[2]; int bypassPos = 0; float bypassMix = 0;
};
}
