#pragma once
#include "Params.h"
#include <vector>
#include <utility>

namespace od
{
struct FactoryPreset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;   // real-world values; anything not listed = default
};

inline const std::vector<FactoryPreset>& factoryPresets()
{
    using namespace ID;
    static const std::vector<FactoryPreset> p {
        { "Init", {} },
        { "Clean Eighths",      { { mode, Digital }, { divL, div8th }, { feedback, 0.35f }, { mix, 0.3f } } },
        { "Dotted U2",          { { mode, Digital }, { divL, div8th + 1 }, { feedback, 0.45f }, { mix, 0.35f }, { highCut, 7000 } } },
        { "Warm Tape Echo",     { { mode, Tape }, { divL, div4th }, { feedback, 0.5f }, { wow, 0.35f }, { flutter, 0.25f }, { age, 0.4f }, { drive, 0.3f }, { highCut, 6000 } } },
        { "Worn Cassette",      { { mode, Tape }, { divL, div8th + 1 }, { feedback, 0.45f }, { wow, 0.8f }, { flutter, 0.6f }, { age, 0.85f }, { drive, 0.5f }, { highCut, 3500 }, { lowCut, 150 } } },
        { "Analog BBD",         { { mode, Analog }, { divL, div8th }, { feedback, 0.55f }, { wow, 0.4f }, { age, 0.3f }, { drive, 0.2f } } },
        { "Self-Osc Space",     { { mode, Analog }, { sync, 0 }, { timeL, 320 }, { feedback, 1.05f }, { mix, 0.4f }, { mod1Src, SrcLfo1 }, { mod1Dst, DTime }, { mod1Amt, 0.04f }, { lfo1Rate, 0.15f } } },
        { "Wide Ping-Pong",     { { mode, PingPong }, { divL, div8th }, { feedback, 0.5f }, { mix, 0.35f }, { width, 1.4f } } },
        { "Dual Rhythm",        { { mode, Dual }, { link, 0 }, { divL, div8th + 1 }, { divR, div4th }, { feedback, 0.4f }, { crossfeed, 0.3f } } },
        { "Tap Cascade",        { { mode, MultiTap }, { divL, divisionIndex (6, 1) }, { taps, 8 }, { tapDecay, 0.25f }, { feedback, 0.25f }, { tapPan, 1.0f } } },
        { "Swung Taps",         { { mode, MultiTap }, { divL, div4th }, { taps, 4 }, { tapSpread, 0.6f }, { tapDecay, 0.4f }, { feedback, 0.3f } } },
        { "Backwards Dream",    { { mode, Reverse }, { divL, div4th }, { feedback, 0.4f }, { mix, 0.45f }, { diffusion, 0.3f } } },
        { "Shimmer Octave",     { { mode, Pitch }, { pitch, 12 }, { shimmer, 0.6f }, { feedback, 0.65f }, { mix, 0.4f }, { diffusion, 0.6f }, { divL, div4th } } },
        { "Fifth Climber",      { { mode, Pitch }, { pitch, 7 }, { shimmer, 0.8f }, { feedback, 0.6f }, { divL, div8th + 1 } } },
        { "Down Spiral",        { { mode, Pitch }, { pitch, -12 }, { shimmer, 0.7f }, { feedback, 0.55f }, { highCut, 5000 } } },
        { "Grain Cloud",        { { mode, Granular }, { divL, div4th }, { grainSize, 120 }, { grainDensity, 0.7f }, { grainSpray, 0.6f }, { shimmer, 0.2f }, { feedback, 0.5f }, { mix, 0.45f } } },
        { "Glitch Stutter",     { { mode, Granular }, { divL, divisionIndex (2, 1) }, { grainSize, 30 }, { grainDensity, 0.2f }, { grainSpray, 0.9f }, { shimmer, 0.0f }, { feedback, 0.45f } } },
        { "Ambient Wash",       { { mode, Diffused }, { divL, div4th + 1 }, { feedback, 0.75f }, { diffusion, 0.9f }, { mix, 0.5f }, { highCut, 6000 }, { mod1Src, SrcLfo1 }, { mod1Dst, DTime }, { mod1Amt, 0.01f } } },
        { "Bitcrushed",         { { mode, LoFi }, { divL, div8th }, { bits, 6 }, { downsample, 6 }, { feedback, 0.5f } } },
        { "Telephone Echo",     { { mode, LoFi }, { divL, div4th }, { bits, 10 }, { downsample, 2 }, { lowCut, 600 }, { highCut, 2800 }, { feedback, 0.45f } } },
        { "Wah Delay",          { { mode, FilterDelay }, { filterType, FBandPass }, { filterRes, 0.7f }, { divL, div8th }, { feedback, 0.6f },
                                  { mod1Src, SrcLfo1 }, { mod1Dst, DFilterFreq }, { mod1Amt, 0.5f }, { lfo1Sync, 1 }, { lfo1Div, divisionIndex (6, 1) } } },
        { "Envelope Filter Echo", { { mode, FilterDelay }, { filterType, FLowPass }, { filterRes, 0.6f }, { filterFreq, 400 }, { feedback, 0.5f },
                                  { mod1Src, SrcEnv }, { mod1Dst, DFilterFreq }, { mod1Amt, 0.7f } } },
        { "Rockabilly Slap",    { { mode, Slapback }, { sync, 0 }, { timeL, 110 }, { feedback, 0.15f }, { mix, 0.35f }, { width, 0.3f }, { highCut, 5000 } } },
        { "Haas Widener",       { { mode, Slapback }, { sync, 0 }, { timeL, 12 }, { feedback, 0.0f }, { mix, 0.5f }, { width, 1.5f } } },
        { "Vocal Ducker",       { { mode, Digital }, { divL, div4th }, { feedback, 0.45f }, { mix, 0.4f }, { duck, 0.8f }, { duckRelease, 400 } } },
        { "Chorus Echo",        { { mode, Digital }, { sync, 0 }, { timeL, 280 }, { timeR, 300 }, { link, 0 }, { feedback, 0.35f },
                                  { mod1Src, SrcLfo1 }, { mod1Dst, DTimeL }, { mod1Amt, 0.02f }, { mod2Src, SrcLfo2 }, { mod2Dst, DTimeR }, { mod2Amt, 0.02f }, { lfo1Rate, 0.8f }, { lfo2Rate, 0.6f } } },
        { "Infinite Freeze",    { { mode, Diffused }, { divL, divisionIndex (6, 1) }, { feedback, 0.8f }, { diffusion, 0.7f }, { mix, 0.5f } } },
    };
    return p;
}
} // namespace od
