// Shatterbeat — factory presets (8 banks x 16 pads; banks 0-2 filled, rest Init).
#include "Shatterbeat.h"
#include <cmath>

namespace sb {
namespace {

Preset stutter(const char* name, double div, TriggerMode tm = TriggerMode::Momentary) {
    Preset p; p.name = name; p.trigger = tm; p.time = TimeMode::Stutter;
    p.stutter.division = div; p.quantize = div >= 0.25 ? grid::n16 : grid::n32;
    return p;
}

// Time envelope from a speed curve: delay(t) = t - integral(speed).
Preset speedEnv(const char* name, double beats, double (*speed)(double), bool loop, bool muteAfter) {
    Preset p; p.name = name; p.time = TimeMode::TimeEnvelope; p.quantize = grid::n16;
    p.timeEnv.lengthBeats = beats; p.timeEnv.loop = loop; p.timeEnv.muteAfter = muteAfter;
    p.timeEnv.points.clear();
    const int N = 64; double pos = 0, dt = beats / N;
    for (int i = 0; i <= N; ++i) {
        double t = i * dt;
        p.timeEnv.points.push_back({ (float)i / N, (float)std::max(0.0, t - pos) });
        pos += speed(t / beats) * dt;
    }
    return p;
}

Preset gate(const char* name, const char* pattern16, double beats = 1.0) {
    Preset p; p.name = name; p.time = TimeMode::None; p.trigger = TriggerMode::Toggle; p.quantize = grid::beat;
    p.gate.enabled = true; p.gate.lengthBeats = beats; p.gate.points.clear();
    const int n = 16;
    for (int i = 0; i < n; ++i) {
        float v = pattern16[i] == 'x' ? 1.f : (pattern16[i] == '-' ? 0.35f : 0.f);
        float t0 = (float)i / n, t1 = (float)(i + 1) / n;
        p.gate.points.push_back({ t0, v });
        p.gate.points.push_back({ t1 - 0.0001f, v });
    }
    return p;
}

Preset slices(const char* name, std::initializer_list<int> order, int n = 8) {
    Preset p; p.name = name; p.time = TimeMode::SliceShuffle; p.trigger = TriggerMode::Latch; p.quantize = grid::bar;
    p.slice.slices = n; p.slice.lengthBeats = 4.0;
    for (int s : order) {
        SliceStep st { (int8_t)std::abs(s) , false, false };
        if (s < 0) st.reverse = true;              // negative index = reversed
        if (s == 99) { st.source = 0; st.mute = true; }
        p.slice.pattern.push_back(st);
    }
    return p;
}

Preset riser(const char* name, MacroSource src) {
    Preset p; p.name = name; p.time = TimeMode::Riser; p.macro = src;
    p.trigger = src == MacroSource::Pedal ? TriggerMode::Momentary : TriggerMode::Momentary;
    p.quantize = grid::n32;
    return p;
}

} // namespace

std::vector<std::string> factoryPresetNames() {
    Engine e; loadFactoryPresets(e);
    std::vector<std::string> names;
    for (int b = 0; b < Engine::kBanks; ++b)
        for (int i = 0; i < Engine::kPads; ++i) names.push_back(e.preset(b, i).name);
    return names;
}

void loadFactoryPresets(Engine& e) {
    // ---------------- Bank 1: Performance
    auto& b0 = e;
    int k = 0;
    auto put = [&](int bank, Preset p) { b0.preset(bank, k++) = std::move(p); };

    put(0, stutter("Repeat 1/4", 1.0));
    put(0, stutter("Repeat 1/8", 0.5));
    put(0, stutter("Repeat 1/16", 0.25));
    put(0, stutter("Roll 1/32", 0.125));
    { auto p = stutter("Triplet 1/8T", 1.0 / 3.0); put(0, p); }
    { auto p = stutter("Pitch Climb", 0.25); p.stutter.pitchStep = 1.f; p.stutter.repeatDecay = 0.97f; put(0, p); }
    { auto p = stutter("Stutter + Speed Up", 0.25); p.stutter.rateStart = 1.f; p.stutter.rateEnd = 2.f;
      p.stutter.rampBeats = 2.0; p.stutter.rampCurve = 1.5f; put(0, p); }
    { auto p = stutter("Reverse Flip 1/8", 0.5); p.stutter.reverseAlternate = true; put(0, p); }
    put(0, speedEnv("Tape Stop", 1.0, [](double u) { return 1.0 - u; }, false, true));
    put(0, speedEnv("Half Speed", 2.0, [](double) { return 0.5; }, true, false));
    put(0, speedEnv("Reverse Beat", 1.0, [](double) { return -1.0; }, true, false));
    put(0, slices("Beat Breaker", { 0, 1, 0, 3, 4, 4, 6, 2 }));
    { auto p = slices("Random Breaks", {}, 16); p.slice.randomise = true; p.slice.seed = 7; put(0, p); }
    put(0, gate("Trance Gate", "x-x-xx-xx-x-xxx-"));
    { Preset p; p.name = "Lo-Fi Crush"; p.time = TimeMode::None; p.trigger = TriggerMode::Toggle; p.quantize = 0;
      p.colour.bits = 6; p.colour.downsample = 4; p.colour.filter = FilterType::LowPass; p.colour.cutoffHz = 5000;
      put(0, p); }
    { auto p = riser("Pedal Riser", MacroSource::Pedal); put(0, p); }      // pad 16 = expression pedal
    e.setPedalPad(0, 15);

    // ---------------- Bank 2: Build-ups & combos
    k = 0;
    { auto p = riser("Build-Up 1 Bar", MacroSource::AutoRamp); p.riser.autoRampBeats = 4; put(1, p); }
    { auto p = riser("Build-Up 2 Bars", MacroSource::AutoRamp); p.riser.autoRampBeats = 8; p.riser.rateEnd = 4.f; put(1, p); }
    { auto p = riser("Riser + HP Sweep", MacroSource::AutoRamp); p.riser.autoRampBeats = 4;
      p.riser.filter = FilterType::HighPass; p.riser.cutoffStartHz = 40; p.riser.cutoffEndHz = 3000; put(1, p); }
    { auto p = riser("Smooth Riser", MacroSource::AutoRamp); p.riser.autoRampBeats = 4; p.riser.stepped = false;
      p.riser.divisionEnd = 1.0 / 64; put(1, p); }
    { auto p = riser("Pedal Riser LP", MacroSource::Pedal); p.riser.filter = FilterType::LowPass;
      p.riser.cutoffStartHz = 18000; p.riser.cutoffEndHz = 1500; p.riser.rateEnd = 2.f; put(1, p); }
    { auto p = riser("Pedal Riser Wild", MacroSource::Pedal); p.riser.divisionEnd = 1.0 / 64; p.riser.rateEnd = 5.f; put(1, p); }
    { auto p = stutter("Fading Echo 1/8", 0.5); p.stutter.repeatDecay = 0.75f; put(1, p); }
    { auto p = stutter("Choppy 1/16", 0.25); p.stutter.gate = 0.5f; put(1, p); }
    { auto p = stutter("Filter Fall", 0.25); p.stutter.filterStepOct = -0.5f; put(1, p); }
    { auto p = stutter("Pitch Dive", 0.125); p.stutter.pitchStep = -0.5f; put(1, p); }
    put(1, speedEnv("Tape Start", 1.0, [](double u) { return u; }, false, false));
    put(1, speedEnv("Slow Down Bar", 4.0, [](double u) { return 1.0 - 0.5 * u; }, false, false));
    put(1, speedEnv("Scratch", 1.0, [](double u) { return std::cos(u * 6.2831853 * 2.0) * 1.6; }, true, false));
    put(1, speedEnv("Dotted Half Speed", 1.5, [](double) { return 0.5; }, true, false));
    put(1, slices("Reverse Tail", { 0, 1, 2, 3, 4, 5, -6, -7 }));
    put(1, slices("Skip Glitch", { 0, 99, 2, 99, 4, 5, 99, 7 }));

    // ---------------- Bank 3: Gates & colour
    k = 0;
    put(2, gate("Gate 1/8", "xx--xx--xx--xx--"));
    put(2, gate("Gate 1/16", "x.x.x.x.x.x.x.x."));
    put(2, gate("Gate Offbeat", "..xx..xx..xx..xx"));
    put(2, gate("Gate Syncopate", "x..x..x...x..x.."));
    put(2, gate("Gate Stairs", "xxxxxxxx-x-x....", 2.0));
    { auto p = gate("Sidechain Pump", "....xxxxxxxxxxxx"); p.gate.depth = 0.8f; put(2, p); }
    { Preset p; p.name = "8-Bit"; p.time = TimeMode::None; p.trigger = TriggerMode::Toggle; p.quantize = 0;
      p.colour.bits = 4; p.colour.downsample = 6; put(2, p); }
    { Preset p; p.name = "Telephone"; p.time = TimeMode::None; p.trigger = TriggerMode::Toggle; p.quantize = 0;
      p.colour.filter = FilterType::BandPass; p.colour.cutoffHz = 1500; p.colour.resonance = 0.5f; p.outGain = 2.f; put(2, p); }
    { Preset p; p.name = "Ring Mod"; p.time = TimeMode::None; p.trigger = TriggerMode::Toggle; p.quantize = 0;
      p.colour.ringHz = 220; p.colour.ringMix = 0.8f; put(2, p); }
    { auto p = stutter("Crushed Roll", 0.125); p.colour.bits = 5; p.colour.downsample = 3; put(2, p); }
    for (; k < Engine::kPads;) { Preset p; p.name = "Init"; p.time = TimeMode::None; put(2, p); }

    // ---------------- Banks 4-8: empty user banks
    for (int b = 3; b < Engine::kBanks; ++b)
        for (int i = 0; i < Engine::kPads; ++i) { Preset p; p.name = "Init"; p.time = TimeMode::None; e.preset(b, i) = p; }
}

} // namespace sb
