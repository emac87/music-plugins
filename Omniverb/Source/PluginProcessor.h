#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Params.h"
#include "Presets.h"
#include "DSP/ReverbEngine.h"

class OmniverbProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    OmniverbProcessor();
    ~OmniverbProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Omniverb"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 30.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---- presets ----
    void loadFactoryPreset (int index);
    juce::File getUserPresetFolder() const;
    juce::Array<juce::File> getUserPresets() const;
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File& file);
    juce::String currentPresetName { "Init (Hall)" };
    int currentPreset = 0;

    // ---- A/B ----
    void switchAB (int slot);
    void copyCurrentToOther();
    int currentAB = 0;

    // ---- impulse responses (Convolution) ----
    bool loadImpulseFile (int slot, const juce::File& file);
    void clearImpulseFile (int slot);
    juce::String getImpulseName (int slot) const;
    juce::File getImpulseFolder() const;

    // ---- MIDI learn ----
    void startMidiLearn (const juce::String& paramID);
    void clearMidiLearn (const juce::String& paramID);
    int getMidiCCFor (const juce::String& paramID) const;
    std::atomic<int> learnIndex { -1 };

    // ---- read by the UI ----
    std::atomic<float> uiWetPeak { 0 }, uiOutPeak { 0 }, uiLfo1 { 0 }, uiLfo2 { 0 }, uiEnv { 0 };
    std::atomic<float> uiHostBpm { 0 };
    float getHistory (int index) const;   // 0 = newest
    static constexpr int historySize = ov::ReverbEngine::historySize;
    float uiPreMs[ov::numSlots] { 20.0f, 20.0f };

    // Rebuilds convolution IRs whose settings changed. Called from the timer; public for tests.
    void updateImpulses (bool force = false);

private:
    void timerCallback() override;
    void fillEngineParams (ov::EngineParams& ep, double bpm, double ppq, bool playing);
    float getRaw (const juce::String& id) const;
    void setParamValue (const juce::String& id, float realValue);
    juce::ValueTree createStateTree();
    void restoreStateTree (const juce::ValueTree& tree);
    juce::AudioBuffer<float> buildImpulse (int slot, double& irRate);

    ov::ReverbEngine engine;
    ov::EngineParams ep;
    std::vector<float> monoScratch;
    juce::HashMap<juce::String, std::atomic<float>*> raw;
    double currentSampleRate = 48000.0;

    juce::ValueTree abSlots[2];

    // IR state (message thread)
    juce::AudioFormatManager formats;
    juce::String irPath[ov::numSlots];
    juce::AudioBuffer<float> irFile[ov::numSlots];
    double irFileRate[ov::numSlots] { 48000.0, 48000.0 };
    juce::String irKey[ov::numSlots];
    double lastIrBuild[ov::numSlots] {};

    // MIDI learn: CC number -> parameter index, plus a FIFO from the audio thread
    std::array<std::atomic<int>, 128> ccMap;
    juce::AbstractFifo ccFifo { 256 };
    std::array<std::pair<int, float>, 256> ccQueue;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OmniverbProcessor)
};
