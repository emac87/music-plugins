#pragma once
#include "Widgets.h"
#include "../PluginProcessor.h"

class ReverbPage : public juce::Component, private juce::ChangeListener
{
public:
    explicit ReverbPage (RoomprintProcessor&);
    ~ReverbPage() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onCaptureRequested;
    std::function<void (const juce::String&)> onStatus;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refresh();
    void showExportMenu();

    RoomprintProcessor& proc;
    rpui::IRView irView;
    juce::ComboBox presetBox;
    juce::TextButton loadButton { "Load IR..." }, captureButton { "Capture a room" }, exportButton { "Export IR..." };
    juce::ToggleButton reverseButton { "Reverse" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> reverseAttachment;
    juce::OwnedArray<rpui::Knob> knobs;
    juce::Label shapeHint;
    std::unique_ptr<juce::FileChooser> chooser;
};
