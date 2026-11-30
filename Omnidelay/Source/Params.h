#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// All parameter IDs, choice lists and the parameter layout for Omnidelay.
namespace od
{
namespace ID
{
    inline constexpr const char* mode        = "mode";
    inline constexpr const char* sync        = "sync";
    inline constexpr const char* timeL       = "timeL";
    inline constexpr const char* timeR       = "timeR";
    inline constexpr const char* link        = "link";
    inline constexpr const char* divL        = "divL";
    inline constexpr const char* divR        = "divR";
    inline constexpr const char* bpm         = "bpm";
    inline constexpr const char* timeMode    = "timeMode";
    inline constexpr const char* feedback    = "feedback";
    inline constexpr const char* crossfeed   = "crossfeed";
    inline constexpr const char* mix         = "mix";
    inline constexpr const char* inputGain   = "inputGain";
    inline constexpr const char* outputGain  = "outputGain";
    inline constexpr const char* width       = "width";
    inline constexpr const char* lowCut      = "lowCut";
    inline constexpr const char* highCut     = "highCut";
    inline constexpr const char* filterType  = "filterType";
    inline constexpr const char* filterFreq  = "filterFreq";
    inline constexpr const char* filterRes   = "filterRes";
    inline constexpr const char* tilt        = "tilt";
    inline constexpr const char* drive       = "drive";
    inline constexpr const char* wow         = "wow";
    inline constexpr const char* flutter     = "flutter";
    inline constexpr const char* age         = "age";
    inline constexpr const char* taps        = "taps";
    inline constexpr const char* tapSpread   = "tapSpread";
    inline constexpr const char* tapDecay    = "tapDecay";
    inline constexpr const char* tapPan      = "tapPan";
    inline constexpr const char* pitch       = "pitch";
    inline constexpr const char* shimmer     = "shimmer";
    inline constexpr const char* grainSize   = "grainSize";
    inline constexpr const char* grainDensity= "grainDensity";
    inline constexpr const char* grainSpray  = "grainSpray";
    inline constexpr const char* diffusion   = "diffusion";
    inline constexpr const char* bits        = "bits";
    inline constexpr const char* downsample  = "downsample";
    inline constexpr const char* duck        = "duck";
    inline constexpr const char* duckRelease = "duckRelease";
    inline constexpr const char* freeze      = "freeze";
    inline constexpr const char* limiter     = "limiter";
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

inline constexpr int numModSlots = 6;

enum Mode { Digital, Tape, Analog, PingPong, Dual, MultiTap, Reverse, Pitch, Granular,
            Diffused, LoFi, FilterDelay, Slapback, NumModes };

inline const juce::StringArray& modeNames()
{
    static const juce::StringArray s { "Digital", "Tape", "Analog", "Ping-Pong", "Dual", "Multi-Tap",
                                       "Reverse", "Pitch", "Granular", "Diffused", "Lo-Fi", "Filter", "Slapback" };
    return s;
}

enum FilterKind { FOff, FLowPass, FHighPass, FBandPass, FNotch };
inline const juce::StringArray& filterNames()
{
    static const juce::StringArray s { "Off", "Low-pass", "High-pass", "Band-pass", "Notch" };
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

enum ModDest { DNone, DTime, DTimeL, DTimeR, DFeedback, DMix, DLowCut, DHighCut, DFilterFreq, DFilterRes,
               DPitch, DGrainSize, DDiffusion, DWidth, DDrive, DTilt, NumDests };
inline const juce::StringArray& modDestNames()
{
    static const juce::StringArray s { "None", "Time", "Time L", "Time R", "Feedback", "Mix", "Low Cut", "High Cut",
                                       "Filter Freq", "Filter Res", "Pitch", "Grain Size", "Diffusion", "Width",
                                       "Drive", "Tilt" };
    return s;
}

inline const juce::StringArray& timeModeNames()
{
    static const juce::StringArray s { "Glide (tape)", "Crossfade" };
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

// Length of a division in quarter-note beats.
inline double divisionBeats (int index)
{
    static const double base[] = { 1.0 / 16, 1.0 / 8, 1.0 / 4, 1.0 / 2, 1.0, 2.0, 4.0, 8.0, 16.0 };
    const int b = juce::jlimit (0, 8, index / 3);
    const int v = index % 3;
    const double mult = v == 0 ? 2.0 / 3.0 : (v == 1 ? 1.0 : 1.5);
    return base[b] * mult;
}
inline int divisionIndex (int baseIndex, int variant) { return baseIndex * 3 + variant; }
inline constexpr int div8th = 3 * 3 + 1;     // "1/8"
inline constexpr int div4th = 4 * 3 + 1;     // "1/4"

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
            if (label == "dB")  return (v > 0.05f ? "+" : "") + String (v, 1) + " dB";
            if (label == "st")  return (v > 0.5f ? "+" : "") + String (roundToInt (v)) + " st";
            if (label == "bpm") return String (v, 1) + " bpm";
            if (label == "x")   return String (v, 1) + "x";
            if (label == "%+")  return (v > 0.0005f ? "+" : "") + String (roundToInt (v * 100.0f)) + "%";
            return String (v, 2);
        };
        auto parse = [label] (const String& t) -> float
        {
            const float v = t.retainCharacters ("0123456789.-").getFloatValue();
            if (label == "Hz" && t.containsIgnoreCase ("k")) return v * 1000.0f;
            if (label == "ms" && t.trim().endsWithIgnoreCase (" s")) return v * 1000.0f;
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

    addC (ID::mode, "Mode", modeNames(), Digital);
    addB (ID::sync, "Sync", true);
    addF (ID::timeL, "Time L", range (1.0f, 4000.0f, 400.0f), 375.0f, "ms");
    addF (ID::timeR, "Time R", range (1.0f, 4000.0f, 400.0f), 375.0f, "ms");
    addB (ID::link, "Link L/R", true);
    addC (ID::divL, "Division L", divisionNames(), div8th);
    addC (ID::divR, "Division R", divisionNames(), div8th);
    addF (ID::bpm, "Tempo (no host)", NormalisableRange<float> (40.0f, 240.0f, 0.01f), 120.0f, "bpm");
    addC (ID::timeMode, "Time Change", timeModeNames(), 0);

    addPct (ID::feedback, "Feedback", 0.4f, 1.2f);
    addPct (ID::crossfeed, "Cross Feed", 0.0f);
    addPct (ID::mix, "Mix", 0.35f);
    addF (ID::inputGain, "Input", NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, "dB");
    addF (ID::outputGain, "Output", NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, "dB");
    addPct (ID::width, "Width", 1.0f, 2.0f);

    addF (ID::lowCut, "Low Cut", range (20.0f, 2000.0f, 200.0f), 60.0f, "Hz");
    addF (ID::highCut, "High Cut", range (500.0f, 20000.0f, 4000.0f), 14000.0f, "Hz");
    addC (ID::filterType, "Filter Type", filterNames(), FOff);
    addF (ID::filterFreq, "Filter Freq", range (20.0f, 20000.0f, 1000.0f), 1200.0f, "Hz");
    addPct (ID::filterRes, "Resonance", 0.3f);
    addF (ID::tilt, "Tilt", NormalisableRange<float> (-1.0f, 1.0f), 0.0f, "%+");
    addPct (ID::drive, "Drive", 0.0f);

    addPct (ID::wow, "Wow", 0.25f);
    addPct (ID::flutter, "Flutter", 0.2f);
    addPct (ID::age, "Age", 0.25f);

    l.add (std::make_unique<AudioParameterInt> (pid (ID::taps), "Taps", 1, 8, 4));
    addPct (ID::tapSpread, "Swing", 0.0f);
    addPct (ID::tapDecay, "Tap Decay", 0.4f);
    addPct (ID::tapPan, "Tap Pan", 0.8f);

    addF (ID::pitch, "Pitch", NormalisableRange<float> (-24.0f, 24.0f, 1.0f), 12.0f, "st");
    addPct (ID::shimmer, "Shimmer", 0.5f);
    addF (ID::grainSize, "Grain Size", range (10.0f, 500.0f, 90.0f), 90.0f, "ms");
    addPct (ID::grainDensity, "Density", 0.5f);
    addPct (ID::grainSpray, "Spray", 0.3f);
    addPct (ID::diffusion, "Diffusion", 0.0f);
    addF (ID::bits, "Bits", NormalisableRange<float> (2.0f, 16.0f, 0.1f), 8.0f);
    addF (ID::downsample, "Rate Divide", range (1.0f, 32.0f, 6.0f), 4.0f, "x");

    addPct (ID::duck, "Ducking", 0.0f);
    addF (ID::duckRelease, "Duck Release", range (20.0f, 2000.0f, 300.0f), 250.0f, "ms");
    addB (ID::freeze, "Freeze", false);
    addB (ID::limiter, "Limiter", true);

    addC (ID::lfo1Shape, "LFO 1 Shape", lfoShapeNames(), Sine);
    addF (ID::lfo1Rate, "LFO 1 Rate", range (0.01f, 20.0f, 1.0f), 0.5f, "Hz");
    addB (ID::lfo1Sync, "LFO 1 Sync", false);
    addC (ID::lfo1Div, "LFO 1 Division", divisionNames(), divisionIndex (6, 1));
    addC (ID::lfo2Shape, "LFO 2 Shape", lfoShapeNames(), Triangle);
    addF (ID::lfo2Rate, "LFO 2 Rate", range (0.01f, 20.0f, 1.0f), 0.2f, "Hz");
    addB (ID::lfo2Sync, "LFO 2 Sync", false);
    addC (ID::lfo2Div, "LFO 2 Division", divisionNames(), divisionIndex (7, 1));
    addF (ID::envAttack, "Env Attack", range (1.0f, 200.0f, 20.0f), 10.0f, "ms");
    addF (ID::envRelease, "Env Release", range (10.0f, 2000.0f, 300.0f), 200.0f, "ms");

    for (int i = 0; i < numModSlots; ++i)
    {
        addC (ID::modSrc (i), "Mod " + String (i + 1) + " Source", modSourceNames(), SrcNone);
        addC (ID::modDst (i), "Mod " + String (i + 1) + " Dest", modDestNames(), DNone);
        addF (ID::modAmt (i), "Mod " + String (i + 1) + " Amount", NormalisableRange<float> (-1.0f, 1.0f), 0.0f, "%+");
    }
    return l;
}
} // namespace od
