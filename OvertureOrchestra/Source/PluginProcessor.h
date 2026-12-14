#pragma once
#include "Engine.h"
#include <juce_audio_processors/juce_audio_processors.h>

class OrchestraProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    OrchestraProcessor();
    ~OrchestraProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Overture Orchestra"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Overture"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    void resetToOvertureDefaults();
    static juce::String pid (int ch, const char* what) { return "c" + juce::String (ch + 1) + "_" + what; }

    juce::AudioProcessorValueTreeState params;
    oo::Engine engine;
    std::atomic<int> lastNoteChannel { -1 };   // for the UI's activity lights
    std::array<std::atomic<uint32_t>, oo::kParts> noteCount {};

private:
    struct PartParams { std::atomic<float>* inst, * vol, * pan, * width, * rev, * mute, * solo; };
    std::array<PartParams, oo::kParts> pp {};
    std::atomic<float>* master = nullptr, * hallAmt = nullptr;
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void timerCallback() override;   // standalone app: switch on every MIDI input (so Overture's port just works)
};
