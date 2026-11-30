#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"
#include "Presets.h"
#include "DSP/DelayEngine.h"

class OmnidelayProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    OmnidelayProcessor();
    ~OmnidelayProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Omnidelay"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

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
    juce::String currentPresetName { "Init" };
    int currentPreset = 0;

    // ---- A/B ----
    void switchAB (int slot);
    void copyCurrentToOther();
    int currentAB = 0;

    // ---- tap tempo ----
    void tap();

    // ---- MIDI learn ----
    void startMidiLearn (const juce::String& paramID);
    void clearMidiLearn (const juce::String& paramID);
    int getMidiCCFor (const juce::String& paramID) const;
    std::atomic<int> learnIndex { -1 };

    // ---- read by the UI ----
    std::atomic<float> uiTimeMs[2] { { 375.0f }, { 375.0f } };
    std::atomic<float> uiWetPeak { 0 }, uiOutPeak { 0 }, uiLfo1 { 0 }, uiLfo2 { 0 }, uiEnv { 0 };
    std::atomic<float> uiHostBpm { 0 };

private:
    void timerCallback() override;
    void fillEngineParams (od::EngineParams& ep, double bpm, double ppq, bool playing);
    float getRaw (const char* id) const;
    void setParamValue (const juce::String& id, float realValue);
    juce::ValueTree createStateTree();
    void restoreStateTree (const juce::ValueTree& tree);

    od::DelayEngine engine;
    od::EngineParams ep;
    std::vector<float> monoScratch;
    juce::HashMap<juce::String, std::atomic<float>*> raw;

    juce::ValueTree abSlots[2];
    juce::Array<double> tapTimes;

    // MIDI learn: CC number -> parameter index, plus a FIFO from the audio thread
    std::array<std::atomic<int>, 128> ccMap;
    juce::AbstractFifo ccFifo { 256 };
    std::array<std::pair<int, float>, 256> ccQueue;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OmnidelayProcessor)
};
