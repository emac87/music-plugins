// Click test: every factory preset on a 220 Hz sine; reports the largest sample-to-sample jump.
// A clean sine at 220 Hz has max jump ~0.029; crossfaded edits should stay well under 0.2.
#include "../core/Shatterbeat.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
using namespace sb;
int main() {
    const double SR = 48000, SPB = SR * 0.5;
    int fails = 0;
    for (int b = 0; b < 3; ++b) for (int pad = 0; pad < 16; ++pad) {
        Engine e; loadFactoryPresets(e); e.prepare(SR, 256);
        const Preset& p = e.preset(b, pad);
        if (p.name == "Init") continue;
        bool crush = p.colour.bits > 0 || p.colour.downsample > 1 || p.colour.ringMix > 0;
        e.setPedalPad(-1, -1);
        Transport tr; tr.bpm = 120;
        const int n = (int)(SPB * 20);
        float prev = 0, maxJ = 0; double ph = 0;
        float L[256], R[256];
        for (int pos = 0; pos < n; pos += 256) {
            double beat = pos / SPB;
            if (pos == (int)(SPB * 4)) { e.setBank(b); e.padDown(pad); }
            if (pos == (int)(SPB * 16)) { e.setBank(b); if (p.trigger == TriggerMode::Momentary) e.padUp(pad); else e.padDown(pad); }
            if (p.macro == MacroSource::Pedal) e.setPedal(beat < 4 ? 0.f : (float)std::min(1.0, (beat - 4) / 8.0));
            for (int i = 0; i < 256; ++i) { L[i] = R[i] = (float)(0.5 * std::sin(ph)); ph += 2 * M_PI * 220 / SR; }
            e.process(L, R, 256, tr);
            for (int i = 0; i < 256; ++i) { float j = std::fabs(L[i] - prev); if (pos + i > 0 && j > maxJ) { maxJ = j; if (getenv("WHERE") && j > 0.2f) std::printf("   jump %.3f at beat %.4f\n", j, (pos + i) / SPB); } prev = L[i]; }
        }
        bool fail = !crush && maxJ > 0.2f;
        fails += fail;
        std::printf("%s b%d p%02d %-20s max jump %.3f%s\n", fail ? "FAIL" : "ok  ", b + 1, pad + 1, p.name.c_str(), maxJ, crush ? " (crusher, steps expected)" : "");
    }
    std::printf(fails ? "%d CLICKY PRESETS\n" : "NO CLICKS\n", fails);
    return fails ? 1 : 0;
}
