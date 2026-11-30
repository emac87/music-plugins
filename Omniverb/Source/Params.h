#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// All parameter IDs, choice lists and the parameter layout for Omniverb.
// Two reverb slots (A and B) share one set of per-slot parameters, prefixed "a" / "b".
namespace ov
{
inline constexpr int numSlots = 2;
inline constexpr int numModSlots = 6;

enum Algo { Room, Chamber, Hall, Cathedral, Ambience, EarlyRef,
            Plate, Spring, Vintage, Nonlinear,
            Gated, Reverse, Shimmer, Bloom, Cloud, Infinite, LoFi,
            Convolution, NumAlgos };

inline const juce::StringArray& algoNames()
{
    static const juce::StringArray s { "Room", "Chamber", "Hall", "Cathedral", "Ambience", "Early Ref",
                                       "Plate", "Spring", "Vintage 12-bit", "Nonlinear 80s",
                                       "Gated", "Reverse", "Shimmer", "Bloom", "Cloud", "Infinite", "Lo-Fi Tape",
                                       "Convolution" };
    return s;
}

// Short names for the algorithm buttons.
inline const juce::StringArray& algoShortNames()
{
    static const juce::StringArray s { "ROOM", "CHAMBER", "HALL", "CATHEDRAL", "AMBIENCE", "EARLY REF",
                                       "PLATE", "SPRING", "VINTAGE", "NONLINEAR",
                                       "GATED", "REVERSE", "SHIMMER", "BLOOM", "CLOUD", "INFINITE", "LO-FI",
                                       "IR CONV" };
    return s;
}

// What the CHARACTER knob does in each algorithm.
inline juce::String characterName (int algo)
{
    static const char* n[] = { "WALLS", "DENSITY", "SPREAD", "STONE", "AIR", "PATTERN",
                               "METAL", "DRIP", "GRIT", "SHAPE",
                               "HOLD", "CURVE", "SHIMMER", "SWELL", "GRAINS", "SUSTAIN", "WEAR",
                               "REVERSE IR" };
    return juce::isPositiveAndBelow (algo, (int) NumAlgos) ? n[algo] : "CHARACTER";
}

enum Routing { RouteA, RouteSerial, RouteParallel };
inline const juce::StringArray& routingNames()
{
    static const juce::StringArray s { "A only", "A > B (series)", "A + B (parallel)" };
    return s;
}

enum LfoShape { Sine, Triangle, SawUp, SawDown, Square, SampleHold, Drift };
inline const juce::StringArray& lfoShapeNames()
{
    static const juce::StringArray s { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H", "Drift" };
    return s;
}

enum ModSource { SrcNone, SrcLfo1, SrcLfo2, SrcEnv, NumSources };
inline const juce::StringArray& modSourceNames()
{
    static const juce::StringArray s { "None", "LFO 1", "LFO 2", "Envelope" };
    return s;
}

enum ModDest { DNone, DASize, DADecay, DADamp, DAMod, DAChar, DAPre, DBSize, DBDecay, DBDamp, DBChar,
               DMix, DBlend, DWidth, DPostLowCut, DPostHighCut, DDrive, DShimmerPitch, NumDests };
inline const juce::StringArray& modDestNames()
{
    static const juce::StringArray s { "None", "A Size", "A Decay", "A Damping", "A Mod Depth", "A Character",
                                       "A Pre-delay", "B Size", "B Decay", "B Damping", "B Character",
                                       "Mix", "A/B Blend", "Width", "Low Cut (post)", "High Cut (post)",
                                       "Drive", "Shimmer Pitch" };
    return s;
}

// Note divisions: 9 base values x (triplet, straight, dotted)
inline const juce::StringArray& divisionNames()
{
    static const juce::StringArray s = []
    {
        juce::StringArray a;
        const char* base[] = { "1/64", "1/32", "1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars" };
        for (auto* b : base)
        {
            a.add (juce::String (b) + " T");
            a.add (juce::String (b));
            a.add (juce::String (b) + " D");
        }
        return a;
    }();
    return s;
}

inline double divisionBeats (int index)
{
    static const double base[] = { 1.0 / 16, 1.0 / 8, 1.0 / 4, 1.0 / 2, 1.0, 2.0, 4.0, 8.0, 16.0 };
    const int b = juce::jlimit (0, 8, index / 3);
    const int v = index % 3;
    const double mult = v == 0 ? 2.0 / 3.0 : (v == 1 ? 1.0 : 1.5);
    return base[b] * mult;
}
inline int divisionIndex (int baseIndex, int variant) { return baseIndex * 3 + variant; }
inline constexpr int div16th = 2 * 3 + 1;
inline constexpr int div8th  = 3 * 3 + 1;

namespace ID
{
    // per-slot (use slot() to build "aSize", "bSize", ...)
    inline constexpr const char* algo     = "Algo";
    inline constexpr const char* pre      = "Pre";
    inline constexpr const char* preSync  = "PreSync";
    inline constexpr const char* preDiv   = "PreDiv";
    inline constexpr const char* size     = "Size";
    inline constexpr const char* decay    = "Decay";
    inline constexpr const char* damp     = "Damp";
    inline constexpr const char* diff     = "Diff";
    inline constexpr const char* early    = "Early";
    inline constexpr const char* modDepth = "ModDepth";
    inline constexpr const char* modRate  = "ModRate";
    inline constexpr const char* chr      = "Char";
    inline constexpr const char* level    = "Level";
    inline juce::String slot (int s, const char* name) { return juce::String (s == 0 ? "a" : "b") + name; }

    // global
    inline constexpr const char* routing     = "routing";
    inline constexpr const char* blend       = "blend";
    inline constexpr const char* mix         = "mix";
    inline constexpr const char* inputGain   = "inputGain";
    inline constexpr const char* outputGain  = "outputGain";
    inline constexpr const char* width       = "width";
    inline constexpr const char* preLowCut   = "preLowCut";
    inline constexpr const char* preHighCut  = "preHighCut";
    inline constexpr const char* postLowCut  = "postLowCut";
    inline constexpr const char* postHighCut = "postHighCut";
    inline constexpr const char* bass        = "bass";
    inline constexpr const char* treble      = "treble";
    inline constexpr const char* duck        = "duck";
    inline constexpr const char* duckRelease = "duckRelease";
    inline constexpr const char* gate        = "gate";
    inline constexpr const char* gateHold    = "gateHold";
    inline constexpr const char* drive       = "drive";
    inline constexpr const char* shimmerPitch= "shimmerPitch";
    inline constexpr const char* freeze      = "freeze";
    inline constexpr const char* bpm         = "bpm";
    inline constexpr const char* lfo1Shape   = "lfo1Shape";
    inline constexpr const char* lfo1Rate    = "lfo1Rate";
    inline constexpr const char* lfo1Sync    = "lfo1Sync";
    inline constexpr const char* lfo1Div     = "lfo1Div";
    inline constexpr const char* lfo2Shape   = "lfo2Shape";
    inline constexpr const char* lfo2Rate    = "lfo2Rate";
    inline constexpr const char* lfo2Sync    = "lfo2Sync";
    inline constexpr const char* lfo2Div     = "lfo2Div";
    inline constexpr const char* envAttack   = "envAttack";
    inline constexpr const char* envRelease  = "envRelease";

    inline constexpr const char* mod1Src = "mod1Src";
    inline constexpr const char* mod1Dst = "mod1Dst";
    inline constexpr const char* mod1Amt = "mod1Amt";
    inline constexpr const char* mod2Src = "mod2Src";
    inline constexpr const char* mod2Dst = "mod2Dst";
    inline constexpr const char* mod2Amt = "mod2Amt";

    inline juce::String modSrc (int i) { return "mod" + juce::String (i + 1) + "Src"; }
    inline juce::String modDst (int i) { return "mod" + juce::String (i + 1) + "Dst"; }
    inline juce::String modAmt (int i) { return "mod" + juce::String (i + 1) + "Amt"; }
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pid = [] (const juce::String& s) { return ParameterID { s, 1 }; };

    auto range = [] (float lo, float hi, float centre)
    {
        NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return r;
    };

    auto addF = [&] (const juce::String& id, const juce::String& name, NormalisableRange<float> r, float def,
                     const juce::String& label = {})
    {
        auto fmt = [label] (float v, int) -> String
        {
            if (label == "Hz")  return v >= 1000.0f ? String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz"
                                                    : String (v, v < 10.0f ? 2 : (v < 100.0f ? 1 : 0)) + " Hz";
            if (label == "ms")  return v >= 1000.0f ? String (v / 1000.0f, 2) + " s" : String (v, v < 10.0f ? 1 : 0) + " ms";
            if (label == "s")   return v >= 59.5f ? String ("Infinite") : String (v, v < 10.0f ? 2 : 1) + " s";
            if (label == "dB")  return (v > 0.05f ? "+" : "") + String (v, 1) + " dB";
            if (label == "st")  return (v > 0.5f ? "+" : "") + String (roundToInt (v)) + " st";
            if (label == "bpm") return String (v, 1) + " bpm";
            if (label == "%+")  return (v > 0.0005f ? "+" : "") + String (roundToInt (v * 100.0f)) + "%";
            return String (v, 2);
        };
        auto parse = [label] (const String& t) -> float
        {
            const float v = t.retainCharacters ("0123456789.-").getFloatValue();
            if (label == "Hz" && t.containsIgnoreCase ("k")) return v * 1000.0f;
            if (label == "ms" && t.trim().endsWithIgnoreCase (" s")) return v * 1000.0f;
            if (label == "s" && t.containsIgnoreCase ("inf")) return 60.0f;
            if (label == "%+") return v / 100.0f;
            return v;
        };
        l.add (std::make_unique<AudioParameterFloat> (pid (id), name, r, def,
            AudioParameterFloatAttributes().withStringFromValueFunction (fmt).withValueFromStringFunction (parse)));
    };
    auto addPct = [&] (const juce::String& id, const juce::String& name, float def, float hi = 1.0f)
    {
        l.add (std::make_unique<AudioParameterFloat> (pid (id), name, NormalisableRange<float> (0.0f, hi), def,
            AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; })
                .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue() / 100.0f; })));
    };
    auto addC = [&] (const juce::String& id, const juce::String& name, const StringArray& items, int def)
    {
        l.add (std::make_unique<AudioParameterChoice> (pid (id), name, items, def));
    };
    auto addB = [&] (const juce::String& id, const juce::String& name, bool def)
    {
        l.add (std::make_unique<AudioParameterBool> (pid (id), name, def));
    };

    for (int s = 0; s < numSlots; ++s)
    {
        const String P = s == 0 ? "A " : "B ";
        auto S = [s] (const char* n) { return ID::slot (s, n); };
        addC (S (ID::algo), P + "Algorithm", algoNames(), s == 0 ? Hall : Plate);
        addF (S (ID::pre), P + "Pre-delay", range (0.0f, 500.0f, 60.0f), 20.0f, "ms");
        addB (S (ID::preSync), P + "Pre-delay Sync", false);
        addC (S (ID::preDiv), P + "Pre-delay Division", divisionNames(), div16th);
        addPct (S (ID::size), P + "Size", 0.5f);
        addF (S (ID::decay), P + "Decay", range (0.1f, 60.0f, 3.0f), s == 0 ? 2.5f : 1.8f, "s");
        addF (S (ID::damp), P + "Damping", range (500.0f, 20000.0f, 5000.0f), 7000.0f, "Hz");
        addPct (S (ID::diff), P + "Diffusion", 0.75f);
        addPct (S (ID::early), P + "Early/Late", 0.35f);
        addPct (S (ID::modDepth), P + "Mod Depth", 0.3f);
        addF (S (ID::modRate), P + "Mod Rate", range (0.05f, 8.0f, 0.8f), 0.6f, "Hz");
        addPct (S (ID::chr), P + "Character", 0.5f);
        addPct (S (ID::level), P + "Level", 1.0f, 1.5f);
    }

    addC (ID::routing, "Routing", routingNames(), RouteA);
    addF (ID::blend, "A/B Blend", NormalisableRange<float> (-1.0f, 1.0f), 0.0f, "%+");
    addPct (ID::mix, "Mix", 0.3f);
    addF (ID::inputGain, "Input", NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, "dB");
    addF (ID::outputGain, "Output", NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, "dB");
    addPct (ID::width, "Width", 1.0f, 2.0f);

    addF (ID::preLowCut, "Low Cut (pre)", range (20.0f, 2000.0f, 200.0f), 20.0f, "Hz");
    addF (ID::preHighCut, "High Cut (pre)", range (500.0f, 20000.0f, 5000.0f), 20000.0f, "Hz");
    addF (ID::postLowCut, "Low Cut (post)", range (20.0f, 2000.0f, 200.0f), 80.0f, "Hz");
    addF (ID::postHighCut, "High Cut (post)", range (500.0f, 20000.0f, 5000.0f), 16000.0f, "Hz");
    addF (ID::bass, "Bass", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, "dB");
    addF (ID::treble, "Treble", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, "dB");

    addPct (ID::duck, "Ducking", 0.0f);
    addF (ID::duckRelease, "Duck Release", range (20.0f, 2000.0f, 300.0f), 300.0f, "ms");
    addPct (ID::gate, "Gate", 0.0f);
    addF (ID::gateHold, "Gate Hold", range (10.0f, 1500.0f, 200.0f), 250.0f, "ms");
    addPct (ID::drive, "Saturation", 0.0f);
    addF (ID::shimmerPitch, "Shimmer Pitch", NormalisableRange<float> (-24.0f, 24.0f, 1.0f), 12.0f, "st");
    addB (ID::freeze, "Freeze", false);
    addF (ID::bpm, "Tempo (no host)", NormalisableRange<float> (40.0f, 240.0f, 0.01f), 120.0f, "bpm");

    addC (ID::lfo1Shape, "LFO 1 Shape", lfoShapeNames(), Sine);
    addF (ID::lfo1Rate, "LFO 1 Rate", range (0.01f, 20.0f, 1.0f), 0.3f, "Hz");
    addB (ID::lfo1Sync, "LFO 1 Sync", false);
    addC (ID::lfo1Div, "LFO 1 Division", divisionNames(), divisionIndex (6, 1));
    addC (ID::lfo2Shape, "LFO 2 Shape", lfoShapeNames(), Triangle);
    addF (ID::lfo2Rate, "LFO 2 Rate", range (0.01f, 20.0f, 1.0f), 0.1f, "Hz");
    addB (ID::lfo2Sync, "LFO 2 Sync", false);
    addC (ID::lfo2Div, "LFO 2 Division", divisionNames(), divisionIndex (7, 1));
    addF (ID::envAttack, "Env Attack", range (1.0f, 200.0f, 20.0f), 10.0f, "ms");
    addF (ID::envRelease, "Env Release", range (10.0f, 2000.0f, 300.0f), 250.0f, "ms");

    for (int i = 0; i < numModSlots; ++i)
    {
        addC (ID::modSrc (i), "Mod " + String (i + 1) + " Source", modSourceNames(), SrcNone);
        addC (ID::modDst (i), "Mod " + String (i + 1) + " Dest", modDestNames(), DNone);
        addF (ID::modAmt (i), "Mod " + String (i + 1) + " Amount", NormalisableRange<float> (-1.0f, 1.0f), 0.0f, "%+");
    }
    return l;
}
} // namespace ov
