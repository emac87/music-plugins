#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <array>
#include <atomic>
#include <optional>

class OutputWindow;

/** Lightfold as a plug-in. The sound passes through unchanged. The plug-in measures the track,
    collects its MIDI and the host's tempo, and feeds them to Lightfold's web core, which runs in
    two web views: the editor (the plug-in window) and the output (a window on the projector).
    The editor is in charge; the output follows the project the editor sends it. The project is
    saved with the host's session. */
class LightfoldProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    LightfoldProcessor();
    ~LightfoldProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                      { return true; }
    const juce::String getName() const override          { return "Lightfold"; }
    bool acceptsMidi() const override                    { return true; }
    bool producesMidi() const override                   { return false; }
    bool isMidiEffect() const override                   { return false; }
    double getTailLengthSeconds() const override         { return 0.0; }
    int getNumPrograms() override                        { return 1; }
    int getCurrentProgram() override                     { return 0; }
    void setCurrentProgram (int) override                {}
    const juce::String getProgramName (int) override     { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // the web views
    static juce::WebBrowserComponent::Options browserOptions (LightfoldProcessor&);
    static std::optional<juce::WebBrowserComponent::Resource> resource (const juce::String& url);
    void setEditorBrowser (juce::WebBrowserComponent*);
    void requestCloseOutput()                            { wantClose = true; }

private:
    void timerCallback() override;
    void pageReady (const juce::var&);
    void editorState (const juce::var&);
    void outputSize (const juce::var&);
    void toggleOutput();
    void closeOutput();
    juce::String projectOrNull();
    juce::String reading();
    void toEditor (const juce::String& js);
    void toOutput (const juce::String& js);

    // measured on the audio thread
    std::atomic<float> bass { 0 }, mid { 0 }, treb { 0 }, level { 0 };
    std::atomic<double> bpm { 0 }, pos { -1 };
    std::atomic<int> playing { 0 };
    juce::AbstractFifo fifo { 512 };
    std::array<juce::uint32, 512> midiRing {};
    float a1 = 0.02f, a2 = 0.25f, lp1 = 0, lp2 = 0;

    // message thread
    juce::CriticalSection projectLock;
    juce::String project;                       // the Lightfold project as JSON, saved with the session
    std::atomic<bool> pendingLoad { false }, wantClose { false };
    juce::Component::SafePointer<juce::WebBrowserComponent> editorBrowser;
    std::unique_ptr<OutputWindow> output;
    bool editorReady = false, outputReady = false;
    int outW = 0, outH = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LightfoldProcessor)
};
