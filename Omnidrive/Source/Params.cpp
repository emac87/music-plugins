#include "Params.h"
#include <unordered_map>

namespace od
{
static const juce::StringArray syncNames { "Free", "16 bars", "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/2 T", "1/4 D", "1/4", "1/4 T", "1/8 D", "1/8", "1/8 T", "1/16 D", "1/16", "1/16 T", "1/32", "1/64" };
double syncBeats (int c)
{
    static const double b[] = { 0, 64, 32, 16, 8, 4, 2, 4.0 / 3, 1.5, 1, 2.0 / 3, 0.75, 0.5, 1.0 / 3, 0.375, 0.25, 1.0 / 6, 0.125, 0.0625 };
    return b[juce::jlimit (0, (int) std::size (b) - 1, c)];
}

const juce::StringArray& modSourceNames()
{
    static const juce::StringArray n { "None", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "Follower 1", "Follower 2", "Envelope 1", "Envelope 2", "XY across", "XY up",
                                       "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Velocity", "MIDI note", "Mod wheel", "Pitch bend", "Pressure" };
    return n;
}

static std::vector<ParamDef> build()
{
    std::vector<ParamDef> d;
    auto lin = [&] (juce::String id, juce::String n, float lo, float hi, float def, juce::String u = {}) { d.push_back ({ id, n, Kind::linear, lo, hi, def, u, {} }); };
    auto log = [&] (juce::String id, juce::String n, float lo, float hi, float def, juce::String u) { d.push_back ({ id, n, Kind::log, lo, hi, def, u, {} }); };
    auto pct = [&] (juce::String id, juce::String n, float lo, float def) { lin (id, n, lo, 1, def, "%"); };
    auto cho = [&] (juce::String id, juce::String n, juce::StringArray c, int def) { d.push_back ({ id, n, Kind::choice, 0, (float) (c.size() - 1), (float) def, {}, c }); };
    auto tog = [&] (juce::String id, juce::String n, bool def) { d.push_back ({ id, n, Kind::toggle, 0, 1, def ? 1.0f : 0.0f, {}, {} }); };

    lin ("input", "Input", -24, 24, 0, "dB"); lin ("output", "Output", -24, 24, 0, "dB"); pct ("mix", "Mix", 0, 1);
    d.push_back ({ "bands", "Bands", Kind::integer, 1, (float) numBands, 1, {}, {} });
    const float xs[] = { 120, 500, 2000, 5000, 10000 };
    for (int i = 0; i < 5; ++i) log ("x" + juce::String (i + 1), "Crossover " + juce::String (i + 1), 30, 18000, xs[i], "Hz");
    for (int i = 0; i < 5; ++i) cho ("slope" + juce::String (i + 1), "Slope " + juce::String (i + 1), { "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 1);
    cho ("channel", "Channel Mode", { "Left/Right", "Mid/Side" }, 0);
    cho ("quality", "Quality", { "Off", "2x", "4x", "8x", "16x" }, 2);
    cho ("phase", "Phase Mode", { "Low latency", "Linear phase" }, 0);
    tog ("autogain", "Auto Gain", true);
    cho ("safety", "Output Safety", { "No safety", "Soft clip", "Limiter" }, 1);
    tog ("delta", "Listen to Difference", false);
    tog ("freefb", "Unrestricted Feedback", false);
    tog ("bypass", "Bypass", false);

    juce::StringArray types;
    for (int i = 0; i < numTypes; ++i) types.add (typeInfo (i).name);
    for (int b = 0; b < numBands; ++b)
    {
        const juce::String p = "b" + juce::String (b + 1) + "_", n = "B" + juce::String (b + 1) + " ";
        tog (p + "on", n + "On", true); tog (p + "mute", n + "Mute", false); tog (p + "solo", n + "Solo", false);
        cho (p + "routing", n + "Routing", { "Series", "Parallel", "Pairs", "Mid/Side" }, 0);
        lin (p + "dyn", n + "Dynamics", -1, 1, 0, "%");
        pct (p + "fb", n + "Feedback", 0, 0); log (p + "fbfreq", n + "Feedback Freq", 20, 8000, 220, "Hz");
        cho (p + "ftype", n + "Filter", { "Off", "Low pass 12", "Low pass 24", "High pass 12", "High pass 24", "Band pass", "Notch", "Peak", "Vowel" }, 0);
        log (p + "ffreq", n + "Filter Freq", 20, 20000, 1000, "Hz"); pct (p + "fres", n + "Filter Reso", 0, 0.2f);
        cho (p + "fpost", n + "Filter Place", { "Before", "After" }, 1);
        lin (p + "bass", n + "Bass", -12, 12, 0, "dB"); lin (p + "mid", n + "Mid", -12, 12, 0, "dB");
        lin (p + "treble", n + "Treble", -12, 12, 0, "dB"); lin (p + "pres", n + "Presence", -12, 12, 0, "dB");
        lin (p + "dpan", n + "Drive Pan", -1, 1, 0, "pan"); lin (p + "level", n + "Level", -48, 24, 0, "dB"); lin (p + "pan", n + "Level Pan", -1, 1, 0, "pan");
        lin (p + "width", n + "Width", 0, 2, 1, "%"); pct (p + "mix", n + "Mix", 0, 1);
        for (int s = 0; s < numStages; ++s)
        {
            const juce::String q = p + "s" + juce::String (s + 1) + "_", m = n + "S" + juce::String (s + 1) + " ";
            tog (q + "on", m + "On", s == 0);
            cho (q + "type", m + "Type", types, s == 0 ? WarmTube : s == 1 ? WarmTape : s == 2 ? SoftClip : BitCrush);
            lin (q + "drive", m + "Drive", 0, kMaxDrive(), s == 0 ? 6.0f : 12.0f, "dB");
            pct (q + "char", m + "Character", 0, typeInfo (s == 0 ? WarmTube : s == 1 ? WarmTape : s == 2 ? SoftClip : BitCrush).characterDefault);
            lin (q + "bias", m + "Bias", -1, 1, 0, "%"); lin (q + "tone", m + "Tone", -1, 1, 0, "%");
            pct (q + "mix", m + "Mix", 0, 1); lin (q + "level", m + "Level", -24, 24, 0, "dB");
        }
    }
    for (int i = 0; i < numLfos; ++i)
    {
        const juce::String p = "lfo" + juce::String (i + 1) + "_", n = "LFO " + juce::String (i + 1) + " ";
        log (p + "rate", n + "Rate", 0.01f, 200, 1, "Hz"); cho (p + "sync", n + "Sync", syncNames, 9);
        cho (p + "shape", n + "Shape", { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random", "Smooth random", "Drift", "Steps" }, 0);
        d.push_back ({ p + "steps", n + "Steps", Kind::integer, 2, (float) numSteps, 8, {}, {} });
        lin (p + "glide", n + "Glide", -1, 1, 0, "%"); lin (p + "balance", n + "Balance", 0.05f, 0.95f, 0.5f, "%"); pct (p + "phase", n + "Phase", 0, 0);
        cho (p + "trig", n + "Restart", { "Never", "With the song", "On each hit", "On MIDI notes" }, 1);
        tog (p + "oneshot", n + "One Shot", false); tog (p + "uni", n + "Upwards Only", false);
    }
    const juce::StringArray src { "Input", "Side-chain", "Band 1", "Band 2", "Band 3", "Band 4", "Band 5", "Band 6" };
    for (int i = 0; i < numFollowers; ++i)
    {
        const juce::String p = "ef" + juce::String (i + 1) + "_", n = "Follower " + juce::String (i + 1) + " ";
        log (p + "attack", n + "Attack", 0.1f, 500, 5, "ms"); log (p + "release", n + "Release", 5, 5000, 150, "ms");
        cho (p + "source", n + "Source", src, 0); cho (p + "mode", n + "Follows", { "Loudness", "Hits" }, 0); lin (p + "gain", n + "Gain", -12, 36, 9, "dB");
    }
    for (int i = 0; i < numEnvs; ++i)
    {
        const juce::String p = "eg" + juce::String (i + 1) + "_", n = "Envelope " + juce::String (i + 1) + " ";
        log (p + "attack", n + "Attack", 0.5f, 5000, 5, "ms"); log (p + "decay", n + "Decay", 1, 5000, 200, "ms"); pct (p + "sustain", n + "Sustain", 0, 0);
        log (p + "release", n + "Release", 1, 5000, 200, "ms"); lin (p + "thresh", n + "Threshold", -60, 0, -24, "dB");
        cho (p + "source", n + "Trigger", { "Input", "Side-chain", "MIDI notes" }, 0);
    }
    pct ("xy_x", "XY Across", 0, 0); pct ("xy_y", "XY Up", 0, 0);
    for (int i = 0; i < numMacros; ++i) pct ("macro" + juce::String (i + 1), "Macro " + juce::String (i + 1), 0, 0);
    for (int i = 0; i < numModSlots; ++i) lin ("mod" + juce::String (i + 1), "Mod Amount " + juce::String (i + 1), -1, 1, 0, "%");
    jassert ((int) d.size() == numParams);
    return d;
}

const std::vector<ParamDef>& paramDefs() { static const std::vector<ParamDef> d = build(); return d; }

int paramIndex (const juce::String& id)
{
    static const auto map = [] { std::unordered_map<std::string, int> m; int i = 0; for (auto& d : paramDefs()) m[d.id.toStdString()] = i++; return m; }();
    const auto it = map.find (id.toStdString());
    return it == map.end() ? -1 : it->second;
}

juce::String ParamDef::text (float v) const
{
    if (kind == Kind::choice) return choices[juce::roundToInt (v)];
    if (kind == Kind::toggle) return v > 0.5f ? "On" : "Off";
    if (kind == Kind::integer) return juce::String (juce::roundToInt (v));
    if (unit == "%") return juce::String (juce::roundToInt (v * 100.0f)) + "%";
    if (unit == "pan") { const int p = juce::roundToInt (std::abs (v) * 100.0f); return p == 0 ? "Centre" : juce::String (p) + (v < 0 ? " L" : " R"); }
    if (unit == "Hz") return v >= 1000 ? juce::String (v / 1000.0f, v >= 10000 ? 1 : 2) + " kHz" : juce::String (v, v < 1 ? 2 : v < 100 ? 1 : 0) + " Hz";
    if (unit == "ms") return v >= 1000 ? juce::String (v / 1000.0f, 2) + " s" : juce::String (v, v < 10 ? 1 : 0) + " ms";
    if (unit == "dB") return (hi == 24 && lo == -48 && v <= -47.9f) ? "-inf" : (v > 0.04f && lo < 0 ? "+" : "") + juce::String (v, 1) + " dB";
    return juce::String (v, 2);
}
}
