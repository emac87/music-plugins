#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include "DSP/IRCapture.h"
#include "DSP/IRShaper.h"

class RoomprintProcessor : public juce::AudioProcessor,
                           public juce::ChangeBroadcaster,
                           private juce::Timer,
                           private juce::AudioProcessorValueTreeState::Listener
{
public:
    RoomprintProcessor();
    ~RoomprintProcessor() override;

    //== AudioProcessor ============================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Roomprint"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    //== Impulse response (message thread) =========================================
    void setSourceIR (juce::AudioBuffer<float> ir, double sampleRate, const juce::String& name, bool isCaptured);
    bool loadIRFromStream (std::unique_ptr<juce::InputStream>, const juce::String& name, juce::String& error);
    void loadSyntheticPreset (int index);

    juce::AudioBuffer<float> getSourceIR() const;
    juce::AudioBuffer<float> getShapedIR() const;
    double getIRSampleRate() const;
    juce::String getIRName() const;
    float getSourceRT60() const;
    bool isIRCaptured() const;

    //== Capture (message thread starts/stops, audio thread records) ===============
    enum class CaptureMode { none, impulse, sweep };

    void setInputArmed (bool shouldBeArmed);   // silences the output so the mic can't feed back
    bool isInputArmed() const { return inputArmed.load(); }

    void startCapture (CaptureMode mode, float maxSeconds);
    void stopCapture();
    bool isCapturing() const { return capturing.load(); }
    bool isSweepFinished() const;
    std::vector<float> getCapturedAudio() const;
    int copyCaptureEnvelope (std::vector<float>& dest) const; // one peak per 256 samples
    float getCaptureSeconds() const;
    double getCurrentSampleRate() const { return currentSampleRate.load(); }

    const std::vector<float>& getSweep() const { return sweep; }
    static constexpr float sweepF1 = 20.0f, sweepSeconds = 6.0f, sweepTailSeconds = 4.0f;
    float getSweepF2() const { return sweepF2; }

    float getAndResetInputPeak() { return inputPeak.exchange (0.0f); }
    float getAndResetOutputPeak() { return outputPeak.exchange (0.0f); }

    static constexpr int envelopeBlock = 256;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String&, float) override;
    void timerCallback() override;
    void rebuildShapedIR();

    // IR
    mutable juce::CriticalSection irLock;
    juce::AudioBuffer<float> sourceIR, shapedIR;
    double irSampleRate = 48000.0;
    juce::String irName;
    float sourceRT60 = -1.0f;
    bool irCaptured = false;
    std::atomic<bool> shapeDirty { true };
    std::atomic<float> shapedLengthSeconds { 1.0f };

    // DSP
    juce::dsp::Convolution convolution { juce::dsp::Convolution::NonUniform { 512 } };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> predelay { 48000 };
    juce::dsp::StateVariableTPTFilter<float> lowCut, highCut;
    juce::AudioBuffer<float> dryBuffer, wetBuffer;
    juce::SmoothedValue<float> dryGain, wetGain, outGain, widthSm, predelaySm;

    std::atomic<float>* pMix = nullptr;      std::atomic<float>* pPredelay = nullptr;
    std::atomic<float>* pLowCut = nullptr;   std::atomic<float>* pHighCut = nullptr;
    std::atomic<float>* pWidth = nullptr;    std::atomic<float>* pOutput = nullptr;

    // Capture
    std::atomic<double> currentSampleRate { 48000.0 };
    std::vector<float> captureBuffer, captureEnvelope;
    std::atomic<int> captureWritePos { 0 }, captureLimit { 0 };
    std::atomic<bool> capturing { false }, inputArmed { false };
    std::atomic<CaptureMode> captureMode { CaptureMode::none };
    std::vector<float> sweep;
    float sweepF2 = 20000.0f;
    std::atomic<int> sweepPos { 0 };
    float envAccum = 0.0f; int envCount = 0;

    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoomprintProcessor)
};
