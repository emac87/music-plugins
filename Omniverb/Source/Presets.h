#pragma once
#include "Params.h"
#include <vector>
#include <utility>

namespace ov
{
struct FactoryPreset
{
    const char* name;
    std::vector<std::pair<juce::String, float>> values;   // real-world values; anything not listed = default
};

inline const std::vector<FactoryPreset>& factoryPresets()
{
    using namespace ID;
    auto A = [] (const char* n) { return ID::slot (0, n); };
    auto B = [] (const char* n) { return ID::slot (1, n); };
    static const std::vector<FactoryPreset> p {
        { "Init (Hall)", {} },
        // ---- spaces ----
        { "Small Room",        { { A (algo), Room }, { A (size), 0.4f }, { A (decay), 0.6f }, { A (early), 0.5f }, { A (pre), 5 } } },
        { "Drum Room",         { { A (algo), Room }, { A (size), 0.6f }, { A (decay), 0.9f }, { A (chr), 0.8f }, { A (early), 0.6f }, { postLowCut, 120 }, { mix, 0.25f } } },
        { "Vocal Chamber",     { { A (algo), Chamber }, { A (size), 0.5f }, { A (decay), 1.6f }, { A (pre), 25 }, { postLowCut, 150 } } },
        { "Big Hall",          { { A (algo), Hall }, { A (size), 0.7f }, { A (decay), 3.2f }, { A (pre), 30 }, { mix, 0.3f } } },
        { "Concert Hall",      { { A (algo), Hall }, { A (size), 0.85f }, { A (decay), 2.4f }, { A (chr), 0.85f }, { A (damp), 6000 } } },
        { "Cathedral",         { { A (algo), Cathedral }, { A (size), 0.8f }, { A (decay), 7.0f }, { A (pre), 40 }, { A (damp), 5000 }, { mix, 0.35f } } },
        { "Ambience Glue",     { { A (algo), Ambience }, { A (size), 0.5f }, { A (decay), 0.5f }, { A (early), 0.6f }, { mix, 0.2f } } },
        { "Early Reflections", { { A (algo), EarlyRef }, { A (size), 0.4f }, { A (chr), 0.5f }, { A (damp), 9000 }, { mix, 0.3f } } },
        // ---- hardware styles ----
        { "Bright Plate",      { { A (algo), Plate }, { A (size), 0.5f }, { A (decay), 2.0f }, { A (damp), 12000 }, { A (pre), 15 } } },
        { "Dark Plate",        { { A (algo), Plate }, { A (size), 0.7f }, { A (decay), 3.0f }, { A (damp), 3000 }, { A (chr), 0.3f } } },
        { "Vocal Plate",       { { A (algo), Plate }, { A (size), 0.45f }, { A (decay), 1.6f }, { A (pre), 40 }, { postLowCut, 200 } } },
        { "Surf Spring",       { { A (algo), Spring }, { A (size), 0.5f }, { A (decay), 2.2f }, { A (chr), 0.9f }, { mix, 0.4f } } },
        { "Amp Spring",        { { A (algo), Spring }, { A (size), 0.3f }, { A (decay), 1.2f }, { A (chr), 0.5f }, { mix, 0.3f } } },
        { "80s Digital",       { { A (algo), Vintage }, { A (size), 0.6f }, { A (decay), 2.5f }, { A (chr), 0.5f } } },
        { "Grainy 12-bit",     { { A (algo), Vintage }, { A (size), 0.7f }, { A (decay), 3.5f }, { A (chr), 0.95f } } },
        { "Nonlinear Snare",   { { A (algo), Nonlinear }, { A (decay), 0.35f }, { A (size), 0.4f }, { A (chr), 0.5f }, { mix, 0.4f } } },
        { "Rising Nonlinear",  { { A (algo), Nonlinear }, { A (decay), 0.5f }, { A (size), 0.5f }, { A (chr), 1.0f }, { mix, 0.4f } } },
        // ---- effects ----
        { "Gated Drums",       { { A (algo), Gated }, { A (size), 0.6f }, { A (decay), 3.0f }, { A (chr), 0.3f }, { mix, 0.4f } } },
        { "Reverse Swell",     { { A (algo), Reverse }, { A (decay), 0.8f }, { A (size), 0.6f }, { A (chr), 0.3f }, { mix, 0.45f } } },
        { "Shimmer Heaven",    { { A (algo), Shimmer }, { A (size), 0.8f }, { A (decay), 6.0f }, { A (chr), 0.6f }, { shimmerPitch, 12 }, { mix, 0.4f } } },
        { "Fifth Shimmer",     { { A (algo), Shimmer }, { A (size), 0.7f }, { A (decay), 5.0f }, { A (chr), 0.5f }, { shimmerPitch, 7 }, { mix, 0.4f } } },
        { "Sub Shimmer",       { { A (algo), Shimmer }, { A (size), 0.7f }, { A (decay), 4.0f }, { A (chr), 0.5f }, { shimmerPitch, -12 }, { mix, 0.35f } } },
        { "Bloom Pad",         { { A (algo), Bloom }, { A (size), 0.8f }, { A (decay), 5.0f }, { A (chr), 0.7f }, { mix, 0.45f } } },
        { "Grain Cloud",       { { A (algo), Cloud }, { A (size), 0.7f }, { A (decay), 4.0f }, { A (chr), 0.6f }, { mix, 0.45f } } },
        { "Infinite Drone",    { { A (algo), Infinite }, { A (chr), 0.8f }, { A (damp), 5000 }, { mix, 0.5f } } },
        { "Lo-Fi Tape Verb",   { { A (algo), LoFi }, { A (size), 0.6f }, { A (decay), 2.0f }, { A (chr), 0.6f } } },
        { "IR Convolution",    { { A (algo), Convolution }, { A (size), 0.5f }, { A (decay), 2.5f } } },
        // ---- dual slot / dynamics / modulation ----
        { "Plate > Shimmer",   { { A (algo), Plate }, { A (decay), 2.0f }, { B (algo), Shimmer }, { B (decay), 5.0f }, { B (chr), 0.5f }, { routing, RouteSerial }, { blend, 0.3f }, { mix, 0.4f } } },
        { "Room + Hall",       { { A (algo), Room }, { A (size), 0.4f }, { A (decay), 0.7f }, { B (algo), Hall }, { B (decay), 2.8f }, { B (pre), 40 }, { routing, RouteParallel } } },
        { "Spring into Hall",  { { A (algo), Spring }, { A (decay), 1.5f }, { A (chr), 0.8f }, { B (algo), Hall }, { B (decay), 2.5f }, { routing, RouteSerial }, { blend, 0.0f } } },
        { "Ducked Vocal Hall", { { A (algo), Hall }, { A (decay), 2.8f }, { A (pre), 40 }, { duck, 0.7f }, { duckRelease, 400 }, { mix, 0.35f } } },
        { "Breathing Hall",    { { A (algo), Hall }, { A (decay), 3.0f }, { mod1Src, SrcLfo1 }, { mod1Dst, DASize }, { mod1Amt, 0.15f },
                                 { mod2Src, SrcLfo2 }, { mod2Dst, DADamp }, { mod2Amt, 0.3f }, { lfo1Rate, 0.08f }, { lfo2Rate, 0.13f } } },
        { "Gated Hall (global)", { { A (algo), Hall }, { A (decay), 4.0f }, { gate, 0.55f }, { gateHold, 300 }, { mix, 0.4f } } },
    };
    return p;
}
} // namespace ov
