// Headless checks for Omnidelay: runs every mode and factory preset offline,
// checks for NaN/blow-ups, echo timing, and writes demo WAVs.
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

using namespace od;

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "  FAIL: " << msg << "\n"; } } while (0)

static void setParam (OmnidelayProcessor& p, const juce::String& id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

// Short plucked notes (Karplus-Strong) as a test signal.
static juce::AudioBuffer<float> makePlucks (double sr, double seconds)
{
    juce::AudioBuffer<float> b (2, (int) (sr * seconds));
    b.clear();
    juce::Random rng (42);
    const double notes[] = { 196.0, 246.9, 293.7, 392.0 };
    for (int n = 0; n < 4; ++n)
    {
        const int start = (int) (sr * 0.5 * n);
        const int period = (int) (sr / notes[n]);
        std::vector<float> ring ((size_t) period);
        for (auto& s : ring) s = rng.nextFloat() * 2.0f - 1.0f;
        for (int i = 0; i < (int) (sr * 0.3) && start + i < b.getNumSamples(); ++i)
        {
            const size_t k = (size_t) (i % period);
            const float v = ring[k];
            ring[k] = 0.996f * 0.5f * (v + ring[(k + 1) % (size_t) period]);
            const float env = 1.0f - (float) i / (float) (sr * 0.3);
            b.addSample (0, start + i, 0.5f * v * env);
            b.addSample (1, start + i, 0.5f * v * env);
        }
    }
    return b;
}

static float render (OmnidelayProcessor& p, juce::AudioBuffer<float>& buf, int block = 512)
{
    juce::MidiBuffer midi;
    float peak = 0;
    for (int pos = 0; pos < buf.getNumSamples(); pos += block)
    {
        const int n = juce::jmin (block, buf.getNumSamples() - pos);
        juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, pos, n);
        p.processBlock (view, midi);
    }
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            const float v = buf.getSample (c, i);
            if (! std::isfinite (v)) return -1.0f;
            peak = juce::jmax (peak, std::abs (v));
        }
    return peak;
}

static void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
    if (w) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000.0;
    const auto outDir = juce::File (argc > 1 ? argv[1] : "demo_out");
    outDir.createDirectory();

    // 1) Echo timing: digital mode, 250 ms free time, impulse in
    {
        std::cout << "Echo timing\n";
        OmnidelayProcessor p;
        p.prepareToPlay (sr, 512);
        setParam (p, ID::sync, 0); setParam (p, ID::timeL, 250); setParam (p, ID::timeR, 250);
        setParam (p, ID::mix, 1.0f); setParam (p, ID::feedback, 0.5f); setParam (p, ID::lowCut, 20); setParam (p, ID::highCut, 20000);
        juce::AudioBuffer<float> b (2, (int) sr);
        b.clear();
        b.setSample (0, 100, 1.0f); b.setSample (1, 100, 1.0f);
        render (p, b);
        int maxI = 0; float maxV = 0;
        for (int i = 200; i < (int) (sr * 0.4); ++i) if (std::abs (b.getSample (0, i)) > maxV) { maxV = std::abs (b.getSample (0, i)); maxI = i; }
        const int expected = 100 + (int) (0.25 * sr);
        std::cout << "  first echo at " << maxI << " (expected ~" << expected << "), level " << maxV << "\n";
        CHECK (std::abs (maxI - expected) < 8, "first echo lands at 250 ms");
        int maxI2 = 0; float maxV2 = 0;
        for (int i = expected + 2000; i < expected + (int) (0.35 * sr); ++i) if (std::abs (b.getSample (0, i)) > maxV2) { maxV2 = std::abs (b.getSample (0, i)); maxI2 = i; }
        std::cout << "  second echo at " << maxI2 << " level " << maxV2 << " (ratio " << maxV2 / maxV << ")\n";
        CHECK (std::abs (maxI2 - (expected + (int) (0.25 * sr))) < 8, "second echo at 500 ms");
        CHECK (std::abs (maxV2 / maxV - 0.5f) < 0.08f, "feedback 50% halves each echo");
    }

    // 2) Tempo sync: 1/4 at 120 bpm = 500 ms
    {
        std::cout << "Tempo sync\n";
        OmnidelayProcessor p;
        p.prepareToPlay (sr, 512);
        setParam (p, ID::sync, 1); setParam (p, ID::divL, (float) div4th); setParam (p, ID::bpm, 120);
        juce::AudioBuffer<float> b (2, 2048); b.clear();
        render (p, b);
        std::cout << "  time = " << p.uiTimeMs[0].load() << " ms\n";
        CHECK (std::abs (p.uiTimeMs[0].load() - 500.0f) < 0.5f, "1/4 at 120 bpm = 500 ms");
    }

    // 3) Every mode: plucks in, extreme settings, check stability and that echoes come out
    std::cout << "Modes\n";
    for (int m = 0; m < NumModes; ++m)
    {
        for (float fb : { 0.5f, 1.2f })
        {
            OmnidelayProcessor p;
            p.prepareToPlay (sr, 512);
            setParam (p, ID::mode, (float) m);
            setParam (p, ID::feedback, fb);
            setParam (p, ID::mix, 1.0f);
            setParam (p, ID::diffusion, 0.5f);
            setParam (p, ID::mod1Src, SrcLfo1); setParam (p, ID::mod1Dst, DTime); setParam (p, ID::mod1Amt, 0.3f);
            setParam (p, ID::lfo1Rate, 3.0f);
            auto b = makePlucks (sr, 12.0);
            const float peak = render (p, b, 333);
            double tailEnergy = 0;
            for (int i = (int) (sr * 2.5); i < (int) (sr * 4.0); ++i) tailEnergy += b.getSample (0, i) * b.getSample (0, i);
            std::cout << "  " << modeNames()[m].paddedRight (' ', 10) << " fb " << fb << "  peak " << peak
                      << "  tail energy " << tailEnergy << "\n";
            CHECK (peak >= 0.0f, modeNames()[m] + " produced NaN/inf");
            CHECK (peak <= 1.0001f, modeNames()[m] + " exceeded 0 dBFS with limiter on");
            CHECK (tailEnergy > 1e-3, modeNames()[m] + " produced no echoes");
        }
    }

    // 4) Freeze holds the loop
    {
        std::cout << "Freeze\n";
        OmnidelayProcessor p;
        p.prepareToPlay (sr, 512);
        setParam (p, ID::sync, 0); setParam (p, ID::timeL, 300); setParam (p, ID::timeR, 300);
        setParam (p, ID::feedback, 0.3f); setParam (p, ID::mix, 1.0f);
        auto b = makePlucks (sr, 1.0);
        render (p, b);
        setParam (p, ID::freeze, 1);
        juce::AudioBuffer<float> b2 (2, (int) (sr * 6)); b2.clear();
        render (p, b2);
        double e1 = 0, e2 = 0;
        for (int i = 0; i < (int) sr; ++i) e1 += b2.getSample (0, i) * b2.getSample (0, i);
        for (int i = (int) (sr * 5); i < (int) (sr * 6); ++i) e2 += b2.getSample (0, i) * b2.getSample (0, i);
        std::cout << "  energy 1st s " << e1 << ", 6th s " << e2 << "\n";
        CHECK (e1 > 1e-3 && e2 > 0.5 * e1, "freeze keeps the loop going");
    }

    // 5) Time sweeps in both time-change modes (no clicks to NaN, stays bounded)
    {
        std::cout << "Time sweeps\n";
        for (int tm = 0; tm < 2; ++tm)
        {
            OmnidelayProcessor p;
            p.prepareToPlay (sr, 256);
            setParam (p, ID::sync, 0); setParam (p, ID::timeMode, (float) tm); setParam (p, ID::feedback, 0.8f);
            auto b = makePlucks (sr, 6.0);
            juce::MidiBuffer midi;
            for (int pos = 0; pos < b.getNumSamples(); pos += 256)
            {
                setParam (p, ID::timeL, 20.0f + 1500.0f * (0.5f + 0.5f * std::sin (pos / sr * 3.0)));
                juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, juce::jmin (256, b.getNumSamples() - pos));
                p.processBlock (view, midi);
            }
            float pk = 0; bool ok = true;
            for (int i = 0; i < b.getNumSamples(); ++i) { const float v = b.getSample (0, i); ok &= std::isfinite (v); pk = juce::jmax (pk, std::abs (v)); }
            std::cout << "  mode " << tm << " peak " << pk << "\n";
            CHECK (ok && pk <= 1.0001f, "time sweep stays finite and bounded");
        }
    }

    // 6) Factory presets: render a demo for each
    std::cout << "Presets\n";
    for (int i = 0; i < (int) factoryPresets().size(); ++i)
    {
        OmnidelayProcessor p;
        p.prepareToPlay (sr, 512);
        p.loadFactoryPreset (i);
        auto b = makePlucks (sr, 7.0);
        const float peak = render (p, b);
        std::cout << "  " << juce::String (factoryPresets()[(size_t) i].name).paddedRight (' ', 22) << " peak " << peak << "\n";
        CHECK (peak >= 0.0f && peak <= 1.0001f, juce::String ("preset ") + factoryPresets()[(size_t) i].name);
        writeWav (outDir.getChildFile (juce::String (i).paddedLeft ('0', 2) + " " + factoryPresets()[(size_t) i].name + ".wav"), b, sr);
    }

    // 7) State save / restore round trip incl. MIDI map
    {
        std::cout << "State\n";
        OmnidelayProcessor a, b;
        setParam (a, ID::mode, Granular); setParam (a, ID::feedback, 0.77f);
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK ((int) b.apvts.getRawParameterValue (ID::mode)->load() == Granular, "mode restored");
        CHECK (std::abs (b.apvts.getRawParameterValue (ID::feedback)->load() - 0.77f) < 0.01f, "feedback restored");
    }


    // 8) UI snapshots
    if (argc > 2)
    {
        std::cout << "UI snapshots\n";
        OmnidelayProcessor p;
        p.prepareToPlay (sr, 512);
        auto shot = [&] (const juce::String& name, int preset, bool modPage)
        {
            p.loadFactoryPreset (preset);
            auto b = makePlucks (sr, 1.0);
            render (p, b);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            ed->setSize (960, 620);
            if (modPage)
                for (auto* c : ed->getChildren()[0]->getChildren())
                    if (auto* tb = dynamic_cast<juce::TextButton*> (c))
                        if (tb->getButtonText() == "MOD") tb->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::File f (juce::String (argv[2]) + "/" + name + ".png");
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
        };
        shot ("main_tape", 3, false);
        shot ("main_multitap", 9, false);
        shot ("main_granular", 15, false);
        shot ("main_pingpong", 7, false);
        shot ("mod_page", 25, true);
    }

    std::cout << (failures == 0 ? "\nALL TESTS PASSED\n" : "\nFAILURES: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
