#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Dsp.h"

// Omnimaster: an automatic mastering assistant.
// It listens to the mix, sets a corrective EQ, glue compression and loudness, then holds the output
// at the target LUFS under a true-peak ceiling. It can also record its own output to a WAV file.
class OmnimasterProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    OmnimasterProcessor();
    ~OmnimasterProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Omnimaster"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---- assistant
    void startListening();                       // (re)analyze the mix
    static constexpr float kListenSeconds = 12.0f;

    // ---- recorder
    void startRecording();
    void stopRecording();
    bool isRecording() const { return recording.load(); }
    double recordedSeconds() const { return recSamples.load() / std::max (1.0, sr); }
    juce::File lastRecording() const { const juce::SpinLock::ScopedLockType l (fileLock); return lastFile; }
    static juce::File recordingsFolder();
    std::atomic<int> recStopAfterSeconds { 0 };   // 0 = manual stop

    // ---- read by the editor (written by the audio thread)
    std::atomic<bool>  analyzed { false };
    std::atomic<float> listenProgress { 0 };      // 0..1
    std::atomic<float> inShort { -100 }, outMomentary { -100 }, outShort { -100 }, outIntegrated { -100 };
    std::atomic<float> outTruePeak { -100 }, limiterGr { 0 }, compGr { 0 }, loudGainDb { 0 };
    std::array<std::atomic<float>, om::kBands> bandMeasured {}, bandCorrection {}, bandApplied {};
    void resetMeters() { meterResetRequest = true; }
    float debugTrim() const { return trimDb; } float debugLoss() const { return lossDb; } float debugWindow() const { return gatedWindowLufs(); }

private:
    void timerCallback() override;
    void finishAnalysis();
    void updateEq (int numSamples);

    double sr = 44100;
    om::Biquad eq[om::kBands][2];
    float eqSmoothed[om::kBands] {};
    om::Biquad analysisBand[om::kBands];
    double bandEnergy[om::kBands] {};
    double listenInEnergy = 0; long listenBlocks = 0;
    long listenSamples = 0;
    bool listening = true;

    om::GlueCompressor glue;
    om::TruePeakLimiter limiter;
    om::LoudnessMeter inMeter, preMeter, outMeter;
    double ePre = 0, ePreGained = 0, eOut = 0; float lossDb = 0, trimDb = 0; bool rideInit = false;
    std::array<double, 100> outWin {}; int outWinPos = 0, outWinFilled = 0;   // last 10 s of 400 ms energies
    float gatedWindowLufs() const;
    om::TruePeakMeter tpMeter;
    om::Biquad sideHp, dcL, dcR;

    float compRefDb = -20.0f;     // mix loudness measured while listening
    float gainDb = 0, gainDbSmoothed = 0, matchDb = 0;
    std::atomic<bool> meterResetRequest { false };
    juce::AudioBuffer<float> dry;

    // recorder
    juce::TimeSliceThread writerThread { "Omnimaster recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threadedWriter;
    juce::AudioFormatWriter::ThreadedWriter* activeWriter = nullptr;   // guarded by writerLock
    juce::CriticalSection writerLock;
    std::atomic<bool> recording { false }, autoStopRequested { false };
    std::atomic<long long> recSamples { 0 };
    juce::File lastFile;
    juce::SpinLock fileLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OmnimasterProcessor)
};
