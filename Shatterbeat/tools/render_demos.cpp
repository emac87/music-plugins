// Renders Shatterbeat demo clips from a synthesized drum + bass loop, and runs sanity checks.
// Usage: render_demos <outdir>
#include "../core/Shatterbeat.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
#include <string>
#include <vector>

using namespace sb;
static const double SR = 48000.0, BPM = 120.0;
static const double SPB = SR * 60.0 / BPM;   // samples per beat

// ---------------------------------------------------------------- source loop
static std::vector<float> makeLoop(int bars, std::vector<float>& right) {
    const int n = (int)(bars * 4 * SPB);
    std::vector<float> L((size_t)n, 0.f); right.assign((size_t)n, 0.f);
    std::mt19937 rng(3); std::uniform_real_distribution<float> uni(-1.f, 1.f);
    auto addKick = [&](int at) {
        double ph = 0;
        for (int i = 0; i < (int)(0.35 * SR) && at + i < n; ++i) {
            double t = i / SR, f = 45 + 110 * std::exp(-t * 28);
            ph += 2 * M_PI * f / SR;
            float v = (float)(std::sin(ph) * std::exp(-t * 7) * 0.9);
            L[(size_t)(at + i)] += v; right[(size_t)(at + i)] += v;
        }
    };
    auto addSnare = [&](int at) {
        float lp = 0;
        for (int i = 0; i < (int)(0.25 * SR) && at + i < n; ++i) {
            double t = i / SR;
            float nz = uni(rng); lp += (nz - lp) * 0.5f;
            float v = (float)((nz - lp) * std::exp(-t * 16) * 0.45 + std::sin(2 * M_PI * 185 * t) * std::exp(-t * 25) * 0.35);
            L[(size_t)(at + i)] += v * 0.95f; right[(size_t)(at + i)] += v;
        }
    };
    auto addHat = [&](int at, float amp, double dec) {
        float prev = 0;
        for (int i = 0; i < (int)(0.08 * SR) && at + i < n; ++i) {
            float nz = uni(rng); float hp = nz - prev; prev = nz;
            float v = hp * (float)std::exp(-(i / SR) * dec) * amp;
            L[(size_t)(at + i)] += v * 0.8f; right[(size_t)(at + i)] += v;
        }
    };
    // bass: 8th notes, A minor riff
    const int notes[8] = { 45, 45, 57, 45, 48, 45, 55, 43 };
    float lpL = 0;
    for (int bar = 0; bar < bars; ++bar) {
        int b0 = (int)(bar * 4 * SPB);
        for (int s = 0; s < 16; ++s) {
            int at = b0 + (int)(s * SPB / 4);
            if (s % 4 == 0 || s == 10) addKick(at);
            if (s == 4 || s == 12) addSnare(at);
            addHat(at, s % 2 ? 0.12f : 0.2f, s == 14 ? 18 : 60);
        }
        for (int e = 0; e < 8; ++e) {
            int at = b0 + (int)(e * SPB / 2);
            double f = 440.0 * std::pow(2.0, (notes[e] - 69) / 12.0);
            double ph = 0;
            for (int i = 0; i < (int)(SPB / 2 * 0.9) && at + i < n; ++i) {
                ph += f / SR; ph -= std::floor(ph);
                float saw = (float)(2 * ph - 1);
                lpL += (saw - lpL) * 0.08f;
                float env = (float)std::exp(-(i / SR) * 5);
                float v = lpL * env * 0.35f;
                L[(size_t)(at + i)] += v; right[(size_t)(at + i)] += v;
            }
        }
    }
    return L;
}

// ---------------------------------------------------------------- scenario
struct Event { double beat; std::function<void(Engine&)> fn; };

struct Stats { float peak = 0; bool nan = false; float maxJumpWet = 0, maxJumpDry = 0; };

static Stats render(const char* path, int bars, std::vector<Event> events,
                    std::function<float(double)> pedalCurve = nullptr) {
    std::vector<float> R;
    std::vector<float> L = makeLoop(bars, R);
    std::vector<float> dL = L;
    Engine eng; loadFactoryPresets(eng); eng.prepare(SR, 256);
    Transport tr; tr.bpm = BPM; tr.hostProvidesPpq = false;
    const int n = (int)L.size(), block = 256;
    size_t ev = 0;
    for (int pos = 0; pos < n; pos += block) {
        int m = std::min(block, n - pos);
        double beat = pos / SPB;
        while (ev < events.size() && events[ev].beat <= beat + 1e-9) { events[ev].fn(eng); ++ev; }
        if (pedalCurve) eng.setPedal(pedalCurve(beat));
        eng.process(L.data() + pos, R.data() + pos, m, tr);
    }
    Stats s;
    for (int i = 1; i < n; ++i) {
        float a = L[(size_t)i], b = R[(size_t)i];
        if (!std::isfinite(a) || !std::isfinite(b)) s.nan = true;
        s.peak = std::max(s.peak, std::max(std::fabs(a), std::fabs(b)));
        s.maxJumpWet = std::max(s.maxJumpWet, std::fabs(a - L[(size_t)i - 1]));
        s.maxJumpDry = std::max(s.maxJumpDry, std::fabs(dL[(size_t)i] - dL[(size_t)i - 1]));
    }
    // normalise to -1 dBFS peak and write 24-bit WAV
    float g = s.peak > 0 ? 0.89f / s.peak : 1.f;
    FILE* f = std::fopen(path, "wb");
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    uint32_t dataBytes = (uint32_t)n * 2 * 3;
    std::fwrite("RIFF", 1, 4, f); w32(36 + dataBytes); std::fwrite("WAVEfmt ", 1, 8, f);
    w32(16); w16(1); w16(2); w32((uint32_t)SR); w32((uint32_t)SR * 6); w16(6); w16(24);
    std::fwrite("data", 1, 4, f); w32(dataBytes);
    for (int i = 0; i < n; ++i) for (float x : { L[(size_t)i], R[(size_t)i] }) {
        int v = (int)std::lround(std::max(-1.f, std::min(1.f, x * g)) * 8388607.0);
        unsigned char b[3] = { (unsigned char)(v & 255), (unsigned char)((v >> 8) & 255), (unsigned char)((v >> 16) & 255) };
        std::fwrite(b, 1, 3, f);
    }
    std::fclose(f);
    std::printf("%-32s peak %.2f  nan %d  maxJump wet %.3f / dry %.3f\n", path, s.peak, s.nan, s.maxJumpWet, s.maxJumpDry);
    return s;
}

static Event down(double beat, int bank, int pad) { return { beat, [=](Engine& e) { e.setBank(bank); e.padDown(pad); } }; }
static Event up(double beat, int pad) { return { beat, [=](Engine& e) { e.padUp(pad); } }; }
static Event tap(double beat, int bank, int pad) { return down(beat, bank, pad); }  // latch/toggle press

int main(int argc, char** argv) {
    std::string out = argc > 1 ? argv[1] : ".";
    auto P = [&](const char* nm) { static std::string s; s = out + "/" + nm; return s.c_str(); };
    bool bad = false;
    auto chk = [&](Stats s) { if (s.nan || s.peak > 4.f) bad = true; };

    // 1. Expression pedal riser: heel for 2 bars, push to toe over 2 bars, hold, release.
    chk(render(P("01_pedal_riser.wav"), 6, {}, [](double b) {
        if (b < 8) return 0.f;
        if (b < 16) return (float)((b - 8) / 8.0);
        if (b < 18) return 1.f;
        return 0.f; }));

    // 2. Stutter pads (momentary, held like finger drumming).
    chk(render(P("02_stutter_pads.wav"), 6, {
        down(4, 0, 1), up(6, 1),            // Repeat 1/8
        down(6, 0, 3), up(7, 3),            // Roll 1/32
        down(8, 0, 5), up(10, 5),           // Pitch Climb
        down(10, 0, 6), up(12, 6),          // Stutter + Speed Up
        down(12, 0, 4), up(14, 4),          // Triplets
        down(14, 0, 7), up(16, 7),          // Reverse flip
        down(18, 1, 7), up(20, 7),          // Choppy 1/16
        down(20, 1, 8), up(22, 8),          // Filter Fall
    }));

    // 3. Tape / speed.
    chk(render(P("03_tape_speed.wav"), 6, {
        down(6, 0, 8), up(8, 8),            // Tape Stop on beat 3 of bar 2
        down(8, 0, 9), up(12, 9),           // Half Speed for a bar
        down(12, 0, 10), up(14, 10),        // Reverse Beat
        down(14, 1, 12), up(16, 12),        // Scratch
        down(16, 1, 10), up(17, 10),        // Tape Start
    }));

    // 4. Beat Breaker slice shuffle (latch).
    chk(render(P("04_beat_breaker.wav"), 7, {
        tap(4, 0, 11),                      // Beat Breaker, bars 2-3
        tap(12, 0, 12),                     // Random Breaks replaces it (latch group), bars 4-5
        tap(20, 0, 12),                     // off
        tap(24, 1, 15),                     // Skip Glitch bar 7
    }));

    // 5. Gates and colour stacking (toggle pads stack).
    chk(render(P("05_gates_colour.wav"), 6, {
        tap(4, 0, 13),                      // Trance Gate on
        tap(8, 0, 14),                      // + Lo-Fi Crush on top
        tap(12, 0, 13), tap(12, 0, 14),     // both off
        tap(12, 2, 5), tap(20, 2, 5),       // Sidechain Pump
    }));

    // 6. Auto build-up pad into the drop.
    chk(render(P("06_buildup.wav"), 6, {
        down(4, 1, 2), up(12, 2),           // Riser + HP Sweep, 2 bars hold
        down(16, 1, 1), up(23.5, 1),        // Build-Up 2 Bars
    }));

    // 7. Combo: Trance Gate latched while the pedal riser plays on top.
    chk(render(P("07_combo_gate_plus_pedal.wav"), 6, {
        tap(2, 2, 1),                       // Gate 1/16 (toggle)
    }, [](double b) {
        if (b < 8) return 0.f;
        if (b < 12) return (float)((b - 8) / 4.0 * 0.5);
        if (b < 16) return (float)(0.5 + (b - 12) / 4.0 * 0.5);
        return 0.f; }));

    std::printf(bad ? "CHECK FAILED\n" : "ALL CHECKS OK\n");
    return bad ? 1 : 0;
}
