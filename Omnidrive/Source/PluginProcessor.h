#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
#include "Presets.h"

class OmnidriveProcessor : public juce::AudioProcessor, private juce::Timer, private juce::ValueTree::Listener
{
public:
    OmnidriveProcessor();
    ~OmnidriveProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return JucePlugin_WantsMidiInput; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return params[od::gBypass]; }
    int getNumPrograms() override { return (int) od::factoryPresets().size(); }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram (int i) override { if (i != program && juce::isPositiveAndBelow (i, getNumPrograms())) loadFactory (i); }
    const juce::String getProgramName (int i) override { return juce::isPositiveAndBelow (i, getNumPrograms()) ? od::factoryPresets()[(size_t) i].name : juce::String(); }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- used by the screen
    juce::RangedAudioParameter* param (int i) const { return params[(size_t) i]; }
    float value (int i) const { return raw[(size_t) i]->load(); }
    void setValue (int i, float realValue);          // with a gesture, so hosts record it
    void newUndoStep() { undo.beginNewTransaction(); }

    int modSource (int slot) const { return mods.src[slot].load(); }
    int modDest (int slot) const { return mods.dst[slot].load(); }
    int addMod (int source, int destParam, float amount);     // slot number, or -1 when full
    void setModSource (int slot, int source);
    void removeMod (int slot);
    float step (int lfo, int s) const { return mods.step[lfo][s].load(); }
    float stepGlide (int lfo, int s) const { return mods.stepGlide[lfo][s].load(); }
    void setStep (int lfo, int s, float v);
    void setStepGlide (int lfo, int s, float v);
    juce::String macroName (int i) const;
    void setMacroName (int i, const juce::String&);

    int splitBandAt (float freq);                    // index of the new band, or -1
    void removeBand (int band);
    void copyBand (int from, int to);
    juce::ValueTree bandClipboard, stageClipboard;
    void copyToClipboard (int firstParam, int count, juce::ValueTree& clip);
    void pasteFromClipboard (int firstParam, const juce::ValueTree& clip);
    void swapStages (int band, int a, int b);
    void randomise();

    void loadFactory (int index);
    juce::File userPresetFolder() const;
    juce::Array<juce::File> userPresets() const;
    bool saveUserPreset (const juce::String& name);
    void loadUserPreset (const juce::File&);
    juce::String presetName() const;
    juce::String presetAbout() const;
    void stepPreset (int direction);

    void switchAB();
    void copyAB() { other = fullState(); }
    bool isB = false;

    // Sounds to try presets with, in the app only: 0 off, 1 beat, 2 bass, 3 keys, 4 guitar
    std::atomic<int> demo { 0 };
    static juce::StringArray demoNames() { return { "No sound", "Drums", "Bass", "Keys", "Guitar", "Live input" }; }
    bool isApp() const { return wrapperType == wrapperType_Standalone; }

    void learnMidi (int paramIdx) { learn = paramIdx; }
    int learningMidi() const { return learn.load(); }
    int ccFor (int paramIdx) const;
    void forgetMidi (int paramIdx);

    juce::UndoManager undo { 30000, 60 };
    juce::AudioProcessorValueTreeState apvts;
    od::ModState mods;
    od::Engine engine { mods };
    juce::Point<int> editorSize;
    std::atomic<int> stateVersion { 0 };             // goes up when steps, routing or names change

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    juce::ValueTree extra();
    void syncExtra();
    void applyPreset (const od::Preset&);
    void timerCallback() override;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override { syncExtra(); }
    juce::ValueTree fullState();
    void restore (const juce::ValueTree&, bool keepSession);
    void setPresetName (const juce::String& name, const juce::String& about);
    void remapBands (std::function<int (int)> newIndex);

    std::vector<juce::RangedAudioParameter*> params;
    std::vector<std::atomic<float>*> raw;
    juce::AudioBuffer<float> scratch;
    juce::ValueTree other;
    int program = 0;
    void makeDemos (double sampleRate);
    juce::AudioBuffer<float> demos[4]; int demoPos = 0;
    std::atomic<int> learn { -1 }, ccMap[128];
    std::atomic<float> ccValue[128];
    std::atomic<int> lastMidiCc { -1 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OmnidriveProcessor)
};
