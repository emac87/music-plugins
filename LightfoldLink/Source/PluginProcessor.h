#pragma once
#include "LinkHub.h"

/** Passes the sound through unchanged. Along the way it measures the track and hands the readings,
    the incoming MIDI and the host's tempo to the shared LinkHub, which Lightfold reads. */
class LinkProcessor : public juce::AudioProcessor
{
public:
    LinkProcessor();
    ~LinkProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                      { return true; }

    const juce::String getName() const override          { return "Lightfold Link"; }
    bool acceptsMidi() const override                    { return true; }
    bool producesMidi() const override                   { return false; }
    bool isMidiEffect() const override                   { return false; }
    double getTailLengthSeconds() const override         { return 0.0; }

    int getNumPrograms() override                        { return 1; }
    int getCurrentProgram() override                     { return 0; }
    void setCurrentProgram (int) override                {}
    const juce::String getProgramName (int) override     { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    LinkHub& getHub()                                    { return *hub; }
    float currentLevel() const                           { return source.level.load(); }

private:
    juce::SharedResourcePointer<LinkHub> hub;   // declared first so it outlives `source`
    LinkSource source;
    float a1 = 0.02f, a2 = 0.25f, lp1 = 0, lp2 = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LinkProcessor)
};
