#pragma once
#include "Params.h"

namespace od
{
struct Preset
{
    juce::String name, group, about;
    std::vector<std::pair<juce::String, float>> values;                 // anything not listed goes to its default
    struct Mod { int src; juce::String dst; float amount; };
    std::vector<Mod> mods;
    struct Steps { int lfo; std::vector<float> values; float glide; };
    std::vector<Steps> steps;
    juce::String macroNames[numMacros];
};
const std::vector<Preset>& factoryPresets();
}
