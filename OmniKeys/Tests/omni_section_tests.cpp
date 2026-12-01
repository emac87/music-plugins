// Omni Pads and Omni Keys: Omnisampler built with one section (OMNI_SECTION = 1 or 2).
// The same file is built twice, once against each plug-in.
#include "TestCommon.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace omni;

static juce::File tone (const juce::File& f, double freq)
{
    juce::AudioBuffer<float> b (1, 44100);
    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.5f * (float) std::sin (2 * juce::MathConstants<double>::pi * freq * i / 44100.0));
    writeWav (f, b, 44100);
    return f;
}

static double playRms (OmniProcessor& p, int ch, int note)
{
    juce::AudioBuffer<float> buf (2, 4096);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (ch, note, (juce::uint8) 110), 0);
    p.processBlock (buf, midi);
    juce::MidiBuffer off; off.addEvent (juce::MidiMessage::allNotesOff (ch), 0);
    juce::AudioBuffer<float> tail (2, 44100); p.processBlock (tail, off);
    return rms (buf, 0, 512, 3000);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::File out (argc > 1 ? argv[1] : "/tmp/test-output"); out.createDirectory();
    const bool pads = kHasPads;
    const juce::String tag = pads ? "pads" : "keys";
    std::printf ("%s\n", productName (false));
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("omni-section-test-" + tag);
    dir.deleteRecursively(); dir.createDirectory();

    CHECK (kSingleSection && kHasPads != kHasKeys, "this build has exactly one section");
    OmniProcessor p;
    CHECK (p.getName() == (pads ? "Omni Pads" : "Omni Keys"), "the plug-in has its own name");
    OmniProcessor fx (true);
    CHECK (fx.getName() == (pads ? "Omni Pads FX" : "Omni Keys FX"), "the FX version has its own name");
    CHECK (p.padsChannel() == 0 && p.keysChannel() == 0, "the section answers any MIDI channel by default");
    p.prepareToPlay (44100, 4096);

    // Load both sections (as a kit from Omnisampler could); only this build's section may sound.
    const auto a = tone (dir.getChildFile ("A3.wav"), 220.0);
    p.loadFilesToPad (0, { a }, DropMode::VelocityLayers);   // pad 1 = note 36
    p.loadFilesToKeys ({ a }, true);                          // the keys cover the whole keyboard
    const int padNote = p.getInstrument()->pads[0].note;
    const double onPadNote1 = playRms (p, 1, padNote), onPadNote10 = playRms (p, 10, padNote), onKey = playRms (p, 1, 69);
    if (pads)
    {
        CHECK (onPadNote1 > 0.01 && onPadNote10 > 0.01, "a pad plays from channel 1 and channel 10");
        CHECK (onKey < 1e-6, "keys zones (from a full Omnisampler kit) stay silent");
    }
    else
    {
        CHECK (onKey > 0.01 && playRms (p, 10, 69) > 0.01, "the keys play from channel 1 and channel 10");
        // Note 36 is on the keys too: it must sound once, from the keys only (the pad would double it).
        OmniProcessor onlyKeys; onlyKeys.prepareToPlay (44100, 4096);
        onlyKeys.loadFilesToKeys ({ a }, true);
        CHECK (std::abs (onPadNote1 - playRms (onlyKeys, 1, padNote)) < 1e-4, "pads (from a full Omnisampler kit) stay silent");
    }

    // Saved state and kits come back in the same build.
    juce::MemoryBlock state; p.getStateInformation (state);
    OmniProcessor q; q.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (! q.getInstrument()->pads[0].isEmpty() && ! q.getInstrument()->keys.zones.empty(), "the session state reloads");

    snapshot (p, out.getChildFile ("omni-" + tag + ".png"));
    snapshot (p, out.getChildFile ("omni-" + tag + "-phone.png"), [] (juce::Component& c) { c.setSize (740, 340); });
    snapshot (p, out.getChildFile ("omni-" + tag + "-sample.png"), [] (juce::Component& c)
    {
        for (auto* ch : c.getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (ch)) if (b->getButtonText() == "Sample" && b->onClick) b->onClick();
    });
    snapshot (fx, out.getChildFile ("omni-" + tag + "-fx.png"));

    std::printf (failures == 0 ? "all passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
