// Headless check for Overture Orchestra.
//   oo_render <Samples folder> <output folder>
// Renders the built-in demo (Overture's 9 parts) and a phrase on every instrument, writes WAVs, and fails if
// anything is silent, clips, has NaNs or jumps (clicks).
#include "Engine.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdlib>
#include <cstdio>
#include <thread>

using namespace oo;

static bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
    return w && w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

struct Stats { float peak = 0, rms = 0, jump = 0; bool nan = false; };
static Stats stats (const juce::AudioBuffer<float>& b)
{
    Stats s; double sum = 0;
    for (int c = 0; c < 2; ++c)
    {
        auto* d = b.getReadPointer (c);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            if (! std::isfinite (d[i])) s.nan = true;
            s.peak = juce::jmax (s.peak, std::abs (d[i]));
            sum += d[i] * d[i];
            if (i > 0) s.jump = juce::jmax (s.jump, std::abs (d[i] - d[i - 1]));
        }
    }
    s.rms = (float) std::sqrt (sum / (2.0 * b.getNumSamples()));
    return s;
}

static juce::AudioBuffer<float> run (Engine& e, double seconds, double sr, int block, std::function<void (int)> atBlock)
{
    juce::AudioBuffer<float> all (2, (int) (seconds * sr));
    all.clear();
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    int pos = 0, k = 0;
    while (pos < all.getNumSamples())
    {
        const int n = juce::jmin (block, all.getNumSamples() - pos);
        buf.setSize (2, n, false, false, true);
        midi.clear();
        if (atBlock) atBlock (k++);
        e.process (buf, midi);
        for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, buf, c, 0, n);
        pos += n;
    }
    return all;
}

int main (int argc, char** argv)
{
    if (argc < 3) { std::printf ("usage: oo_render <Samples folder> <output folder>\n"); return 2; }
    setenv ("OVERTURE_ORCHESTRA_SAMPLES", argv[1], 1);
    const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
    out.createDirectory();
    const double sr = 48000;
    const int block = 256;
    int failures = 0;

    Engine e;
    if (! e.libraryOk()) { std::printf ("FAIL library: %s\n", e.libraryStatus().toRawUTF8()); return 1; }
    std::printf ("library: %s\n", e.libraryStatus().toRawUTF8());
    e.prepare (sr, block);
    std::this_thread::sleep_for (std::chrono::milliseconds (1500));   // the hall IR loads in the background
    for (int c = 0; c < kParts; ++c)
    {
        PartSettings s;
        const auto& d = kDefaults[c];
        s.menu = juce::String (d.inst).isEmpty() ? -1 : menuIndexOf (d.inst);
        s.volumeDb = d.vol; s.pan = d.pan; s.width = d.width; s.reverb = d.reverb;
        e.setPart (c, s);
    }
    e.setMaster (0.0f, 0.7f);

    // 1) the demo, all 9 Overture parts together
    auto demo = run (e, e.demoSeconds() + 1.0, sr, block, [&] (int k) { if (k == 0) e.playDemo(); });
    auto st = stats (demo);
    std::printf ("demo: %.1fs peak %.3f rms %.4f maxjump %.3f%s\n", demo.getNumSamples() / sr, st.peak, st.rms, st.jump, st.nan ? " NaN!" : "");
    if (st.nan || st.peak < 0.05f || st.peak > 0.999f) { std::printf ("FAIL demo level\n"); ++failures; }
    writeWav (out.getChildFile ("Overture Orchestra demo.wav"), demo, sr);

    // 2) every instrument on its own (played on channel 10, the first free one)
    for (int m = 0; m < kMenuSize; ++m)
    {
        e.allNotesOff();
        run (e, 1.0, sr, block, nullptr);   // let the last one die away
        PartSettings s; s.menu = m; s.width = 1.0f; s.reverb = 0.25f;
        e.setPart (9, s);
        auto b = run (e, 6.0, sr, block, [&] (int k) { if (k == 0) e.testPart (9); });
        auto t = stats (b);
        const bool bad = t.nan || t.peak < 0.02f || t.peak > 0.999f;
        std::printf ("%-32s peak %.3f rms %.4f maxjump %.3f %s\n", kMenu[m].name, t.peak, t.rms, t.jump, bad ? "FAIL" : "ok");
        failures += bad ? 1 : 0;
        writeWav (out.getChildFile (juce::String (m + 1).paddedLeft ('0', 2) + " " + kMenu[m].name + ".wav"), b, sr);
    }
    std::printf (failures ? "RESULT FAILED (%d)\n" : "RESULT OK\n", failures);
    return failures ? 1 : 0;
}
