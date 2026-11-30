#pragma once
#include "Widgets.h"
#include "../PluginProcessor.h"

// Step-by-step guide that captures a room (claps, sine sweep, or an imported
// recording of a balloon pop / starter pistol) and turns it into an IR.
class CaptureWizard : public juce::Component, private juce::Timer
{
public:
    explicit CaptureWizard (RoomprintProcessor&);
    ~CaptureWizard() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    std::function<void()> onUseAsReverb;
    std::function<void (bool armed)> onArmChanged;   // lets the standalone app un-mute the mic
    std::function<void (const juce::String&)> onStatus;

private:
    enum class Method { clap, sweep, import };
    enum class Step { choose, setup, reference, record, sweepSetup, sweepRun, result };

    void goTo (Step);
    void updateArming();
    void timerCallback() override;
    void layoutStep();
    void showOnly (std::initializer_list<juce::Component*>);
    void setBody (const juce::String&);

    void startReference();
    void startRecording();
    void stopRecording();
    void startSweep();
    void importRecording();
    void runProcessing();
    void showResult();
    void exportResult();
    void useResult();

    RoomprintProcessor& proc;
    Step step = Step::choose;
    Method method = Method::clap;
    bool armed = false;

    // header
    juce::Label title, stepLabel;
    juce::TextEditor body;

    // choose
    rpui::CardButton clapCard   { "Clap", "Easiest. Just your hands and a mic (your iPhone works).", rpui::CardButton::Icon::clap, true };
    rpui::CardButton sweepCard  { "Sine sweep", "Most accurate. Plays a tone through a speaker.", rpui::CardButton::Icon::sweep, false };
    rpui::CardButton importCard { "Import a recording", "A balloon pop, starter pistol or claps you already recorded.", rpui::CardButton::Icon::file, false };

    juce::Label chooseHint;

    // setup / reference / record / sweep
    rpui::LevelMeter meter;
    juce::Label levelStatus;
    juce::TextButton refButton { "Record reference clap" };
    juce::Label refStatus;
    rpui::LiveWave live;
    juce::Label recInfo;
    juce::TextButton recordButton { "Record" };
    juce::TextButton sweepButton { "Play sweep & record" };

    // result
    rpui::IRView resultView;
    juce::Label stats;
    juce::TextEditor warningsBox;
    juce::Label correctionLabel { {}, "Clap tone correction" };
    juce::ComboBox correctionBox;
    juce::ToggleButton averageToggle { "Average all good claps" };
    juce::Label nameLabel { {}, "Name" };
    juce::TextEditor nameEditor;

    // navigation
    juce::TextButton backButton { "Back" }, nextButton { "Next" }, skipButton { "Skip" };
    juce::TextButton useButton { "Use as reverb" }, exportButton { "Export WAV..." }, retakeButton { "Retake" }, startOverButton { "Start over" };

    std::vector<juce::Component*> managed;

    // capture data
    enum class Pending { none, reference, claps, sweep };
    Pending pending = Pending::none;
    std::vector<float> recording, refClap, sweepUsed;
    double recordingRate = 48000.0;
    float sweepF2 = 20000.0f;
    rp::CaptureResult result;
    juce::String importedName;
    float recentPeakDb = -80.0f; int recentPeakAge = 0;
    std::unique_ptr<juce::FileChooser> chooser;

    static constexpr float maxClapSeconds = 40.0f;
};
