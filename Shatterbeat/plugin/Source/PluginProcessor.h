#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Shatterbeat.h"
#include <atomic>

class ShatterbeatProcessor : public juce::AudioProcessor {
public:
    ShatterbeatProcessor();
    ~ShatterbeatProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Shatterbeat"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // ---- UI -> audio (lock-free)
    void uiPad(int pad, bool down);
    void uiBank(int bank) { pendingBank_.store(bank); }
    void armPedalLearn() { learnPedal_.store(true); }
    bool isLearningPedal() const { return learnPedal_.load(); }

    // ---- audio -> UI
    bool padActive(int pad) const { return (activeMask_.load() >> pad) & 1u; }
    int  bank() const { return bankShown_.load(); }
    float pedalValue() const { return pedalShown_.load(); }
    int  pedalCC() const { return (int)*pedalCcParam_; }

    sb::Engine& engine() { return engine_; }   // preset editing from the UI (v1: plain fields only)
    juce::AudioProcessorValueTreeState params;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();

    sb::Engine engine_;
    juce::AbstractFifo fifo_ { 256 };
    std::array<std::pair<int, bool>, 256> fifoData_ {};
    std::atomic<int>  pendingBank_ { -1 };
    std::atomic<bool> learnPedal_ { false };
    std::atomic<uint32_t> activeMask_ { 0 };
    std::atomic<int>   bankShown_ { 0 };
    std::atomic<float> pedalShown_ { 0.f };
    double ppqFallback_ = 0.0;
    float lastPedalParam_ = -1.f;
    std::vector<float> monoScratch_;

    std::atomic<float>* mixParam_ = nullptr;
    std::atomic<float>* pedalParam_ = nullptr;
    std::atomic<float>* pedalCcParam_ = nullptr;
    std::atomic<float>* noteBaseParam_ = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShatterbeatProcessor)
};
