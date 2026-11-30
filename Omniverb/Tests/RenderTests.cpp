// Headless checks for Omniverb: every algorithm's impulse response (finite, bounded, decay time),
// every factory preset, freeze, routing, state, and demo WAVs + a UI snapshot.
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

using namespace ov;

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "  FAIL: " << msg << "\n"; } } while (0)

static void setParam (OmniverbProcessor& p, const juce::String& id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    jassert (prm != nullptr);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

static juce::AudioBuffer<float> makePlucks (double sr, double seconds)
{
    juce::AudioBuffer<float> b (2, (int) (sr * seconds));
    b.clear();
    juce::Random rng (42);
    const double notes[] = { 196.0, 246.9, 293.7, 392.0 };
    for (int n = 0; n < 4; ++n)
    {
        const int start = (int) (sr * 0.45 * n);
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
    // a snare-ish hit at the end
    const int hit = (int) (sr * 2.0);
    for (int i = 0; i < (int) (sr * 0.12) && hit + i < b.getNumSamples(); ++i)
    {
        const float env = std::exp (-(float) i / (float) (sr * 0.03));
        const float v = 0.6f * env * (rng.nextFloat() * 2.0f - 1.0f);
        b.addSample (0, hit + i, v);
        b.addSample (1, hit + i, v);
    }
    return b;
}

static float render (OmniverbProcessor& p, juce::AudioBuffer<float>& buf, int block = 512)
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

// Energy-decay estimate of RT60 from an impulse response (fits -5 dB .. -25 dB of the Schroeder curve).
static float estimateRT60 (const juce::AudioBuffer<float>& b, double sr)
{
    const int n = b.getNumSamples();
    std::vector<double> e ((size_t) n + 1, 0.0);
    for (int i = n - 1; i >= 0; --i)
    {
        const double v = 0.5 * ((double) b.getSample (0, i) * b.getSample (0, i) + (double) b.getSample (1, i) * b.getSample (1, i));
        e[(size_t) i] = e[(size_t) i + 1] + v;
    }
    if (e[0] <= 0) return 0.0f;
    int t5 = -1, t25 = -1;
    for (int i = 0; i < n; ++i)
    {
        const double db = 10.0 * std::log10 (e[(size_t) i] / e[0] + 1e-30);
        if (t5 < 0 && db <= -5.0) t5 = i;
        if (t25 < 0 && db <= -25.0) { t25 = i; break; }
    }
    if (t5 < 0 || t25 < 0) return 99.0f;
    return (float) ((t25 - t5) / sr * 3.0);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000.0;
    const auto outDir = juce::File (argc > 1 ? argv[1] : "demo_out");
    outDir.createDirectory();

    // 1) Every algorithm: impulse response
    std::cout << "Impulse responses (mix 100%, decay 2.0 s, size 50%):\n";
    for (int a = 0; a < NumAlgos; ++a)
    {
        OmniverbProcessor p;
        p.prepareToPlay (sr, 512);
        setParam (p, ID::slot (0, ID::algo), (float) a);
        setParam (p, ID::slot (0, ID::decay), 2.0f);
        setParam (p, ID::slot (0, ID::pre), 0.0f);
        setParam (p, ID::mix, 1.0f);
        setParam (p, ID::postLowCut, 20.0f);
        setParam (p, ID::postHighCut, 20000.0f);
        juce::AudioBuffer<float> warm (2, 512); warm.clear(); render (p, warm);  // apply algo switch
        if (a == Convolution)
        {
            p.updateImpulses (true);
            for (int k = 0; k < 40; ++k) { juce::Thread::sleep (25); juce::AudioBuffer<float> s (2, 512); s.clear(); render (p, s); }
        }
        juce::AudioBuffer<float> b (2, (int) (sr * (a == Infinite ? 6.0 : 8.0)));
        b.clear();
        for (int i = 0; i < 48; ++i) { const float v = (i < 24 ? 0.8f : -0.8f); b.setSample (0, i, v); b.setSample (1, i, v); }
        const float peak = render (p, b);
        double tail = 0;
        for (int i = (int) (sr * 0.5); i < (int) (sr * 0.7); ++i) tail += std::abs (b.getSample (0, i));
        const float rt = estimateRT60 (b, sr);
        double energy = 0, late = 0;
        for (int i = 0; i < (int) sr; ++i) energy += b.getSample (0, i) * b.getSample (0, i);
        for (int i = (int) (sr * 3.0); i < (int) (sr * 4.0); ++i) late += b.getSample (0, i) * b.getSample (0, i);
        std::cout << "  " << juce::String (algoNames()[a]).paddedRight (' ', 16) << " peak " << juce::String (peak, 3)
                  << "  RT60 ~" << juce::String (rt, 2) << " s   energy " << juce::String (10.0 * std::log10 (energy + 1e-20), 1)
                  << " dB  3-4s " << juce::String (10.0 * std::log10 (late + 1e-20), 1) << " dB\n";
        if (a != Infinite) CHECK (late < energy * 0.01, algoNames()[a] << " tail is not decaying");
        CHECK (peak >= 0.0f, algoNames()[a] << " produced NaN/Inf");
        CHECK (peak < 4.0f, algoNames()[a] << " too loud: " << peak);
        CHECK (peak > 0.005f, algoNames()[a] << " silent");
        if (a == Room || a == Chamber || a == Hall || a == Cathedral || a == Plate || a == Shimmer || a == Bloom
            || a == Vintage || a == LoFi || a == Cloud)
            CHECK (rt > 0.8f && rt < 4.5f, algoNames()[a] << " RT60 off target (2.0 s): " << rt);
        if (a == Nonlinear || a == Reverse || a == EarlyRef || a == Gated)
            CHECK (rt < 2.0f, algoNames()[a] << " should be short: " << rt);
        b.applyGain (0.5f / juce::jmax (0.01f, peak));
        writeWav (outDir.getChildFile ("ir_" + juce::String (a).paddedLeft ('0', 2) + "_" + juce::File::createLegalFileName (algoNames()[a]) + ".wav"), b, sr);
    }

    // 2) Decay knob tracks: hall at 1 s vs 5 s
    {
        float rts[2];
        const float decays[2] = { 1.0f, 5.0f };
        for (int k = 0; k < 2; ++k)
        {
            OmniverbProcessor p;
            p.prepareToPlay (sr, 512);
            setParam (p, ID::slot (0, ID::decay), decays[k]);
            setParam (p, ID::mix, 1.0f);
            setParam (p, ID::postLowCut, 20.0f);
            juce::AudioBuffer<float> b (2, (int) (sr * 12.0)); b.clear();
            b.setSample (0, 0, 1.0f); b.setSample (1, 0, 1.0f);
            render (p, b);
            rts[k] = estimateRT60 (b, sr);
        }
        std::cout << "Hall RT60 at decay 1 s: " << rts[0] << "  at 5 s: " << rts[1] << "\n";
        CHECK (rts[1] > rts[0] * 2.5f, "decay knob doesn't scale the tail");
    }

    // 3) Freeze sustains
    {
        OmniverbProcessor p;
        p.prepareToPlay (sr, 512);
        setParam (p, ID::mix, 1.0f);
        auto b = makePlucks (sr, 1.0);
        render (p, b);
        setParam (p, ID::freeze, 1.0f);
        juce::AudioBuffer<float> hold (2, (int) (sr * 4.0)); hold.clear();
        render (p, hold);
        double early = 0, late = 0;
        for (int i = 0; i < (int) sr / 2; ++i) early += std::abs (hold.getSample (0, i));
        for (int i = (int) (sr * 3.5); i < (int) (sr * 4.0); ++i) late += std::abs (hold.getSample (0, i));
        std::cout << "Freeze: level after 3.5 s = " << juce::String (late / juce::jmax (1e-9, early) * 100.0, 1) << "% of start\n";
        CHECK (late > early * 0.5, "freeze does not sustain");
    }

    // 4) Routing modes and every factory preset (plucks + hit)
    std::cout << "Presets:\n";
    for (int i = 0; i < (int) factoryPresets().size(); ++i)
    {
        OmniverbProcessor p;
        p.prepareToPlay (sr, 256);
        p.loadFactoryPreset (i);
        p.updateImpulses (true);
        juce::Thread::sleep (100);
        auto b = makePlucks (sr, 6.0);
        const float peak = render (p, b, 256);
        std::cout << "  " << juce::String (factoryPresets()[(size_t) i].name).paddedRight (' ', 22) << " peak " << juce::String (peak, 3) << "\n";
        CHECK (peak > 0.05f && peak < 3.0f, "preset " << factoryPresets()[(size_t) i].name << " peak " << peak);
        if (i % 1 == 0)
        {
            b.applyGain (0.8f / juce::jmax (0.8f, peak));
            writeWav (outDir.getChildFile ("preset_" + juce::String (i).paddedLeft ('0', 2) + "_" + juce::File::createLegalFileName (factoryPresets()[(size_t) i].name) + ".wav"), b, sr);
        }
    }

    // 5) Fast algorithm switching while playing never blows up
    {
        OmniverbProcessor p;
        p.prepareToPlay (sr, 128);
        setParam (p, ID::routing, (float) RouteParallel);
        auto b = makePlucks (sr, 6.0);
        juce::MidiBuffer midi;
        float worst = 0;
        for (int pos = 0, k = 0; pos < b.getNumSamples(); pos += 128, ++k)
        {
            if (k % 40 == 0)
            {
                setParam (p, ID::slot (0, ID::algo), (float) ((k / 40) % NumAlgos));
                setParam (p, ID::slot (1, ID::algo), (float) ((k / 40 + 7) % NumAlgos));
                setParam (p, ID::slot (0, ID::size), (float) ((k / 40) % 5) / 4.0f);
            }
            juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, juce::jmin (128, b.getNumSamples() - pos));
            p.processBlock (view, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < view.getNumSamples(); ++i)
                    worst = std::isfinite (view.getSample (c, i)) ? juce::jmax (worst, std::abs (view.getSample (c, i))) : 99.0f;
        }
        std::cout << "Algorithm switching while playing: peak " << worst << "\n";
        CHECK (worst < 3.0f, "switching blew up");
    }

    // 6) Modulation of everything at once stays stable
    {
        OmniverbProcessor p;
        p.prepareToPlay (sr, 512);
        setParam (p, ID::routing, (float) RouteSerial);
        const int dests[] = { DASize, DADecay, DADamp, DBSize, DMix, DPostHighCut };
        for (int m = 0; m < numModSlots; ++m)
        {
            setParam (p, ID::modSrc (m), (float) (m % 2 ? SrcLfo2 : SrcLfo1));
            setParam (p, ID::modDst (m), (float) dests[m]);
            setParam (p, ID::modAmt (m), 1.0f);
        }
        setParam (p, ID::lfo1Rate, 8.0f);
        setParam (p, ID::lfo2Rate, 3.0f);
        auto b = makePlucks (sr, 5.0);
        const float peak = render (p, b);
        std::cout << "Full modulation: peak " << peak << "\n";
        CHECK (peak > 0.0f && peak < 3.0f, "full modulation unstable");
    }

    // 7) State round-trip
    {
        OmniverbProcessor a, b;
        a.loadFactoryPreset (5);
        setParam (a, ID::slot (1, ID::decay), 7.5f);
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        const float va = a.apvts.getRawParameterValue (ID::slot (1, ID::decay))->load();
        const float vb = b.apvts.getRawParameterValue (ID::slot (1, ID::decay))->load();
        CHECK (std::abs (va - vb) < 0.01f, "state round-trip failed");
        CHECK (b.currentPresetName == a.currentPresetName, "preset name not restored");
    }

    // 8) UI snapshot
    {
        OmniverbProcessor p;
        p.prepareToPlay (sr, 512);
        p.loadFactoryPreset (29);   // Plate > Shimmer
        auto b = makePlucks (sr, 2.0);
        render (p, b);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        ed->setSize (ui::Content::W, ui::Content::H);
        for (int k = 0; k < 3; ++k) juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f);
        juce::PNGImageFormat png;
        auto f = outDir.getChildFile ("ui.png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        png.writeImageToStream (img, os);
    }

    std::cout << (failures == 0 ? "ALL TESTS PASSED\n" : "SOME TESTS FAILED\n");
    return failures == 0 ? 0 : 1;
}
