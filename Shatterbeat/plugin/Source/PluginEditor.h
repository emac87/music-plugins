#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class PadButton : public juce::Component {
public:
    std::function<void(bool)> onPress;
    juce::String name, modeTag;
    bool active = false, selected = false, held = false;
    juce::Colour colour { 0xff00e5ff };
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override { held = true; if (onPress) onPress(true); repaint(); }
    void mouseUp(const juce::MouseEvent&) override { held = false; if (onPress) onPress(false); repaint(); }
};

class PedalMeter : public juce::Component {
public:
    float value = 0.f;
    void paint(juce::Graphics&) override;
};

class ShatterbeatEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit ShatterbeatEditor(ShatterbeatProcessor&);
    ~ShatterbeatEditor() override = default;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshPads();
    void selectPad(int pad);
    void loadEditorFromPreset();
    void rebuildModeControls();

    ShatterbeatProcessor& proc;
    std::array<PadButton, 16> pads;
    std::array<juce::TextButton, 8> bankButtons;
    int selectedPad = 0, shownBank = -1;

    PedalMeter pedalMeter;
    juce::TextButton learnButton { "Learn pedal" };
    juce::Label pedalLabel;
    juce::Slider pedalSlider, mixSlider;
    juce::Label mixLabel { {}, "Mix" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pedalAttach, mixAttach;

    // selected-pad editor
    juce::Label editTitle;
    juce::ComboBox triggerBox, quantizeBox, modeBox, macroBox;
    struct Knob { juce::Slider s; juce::Label l; };
    std::array<Knob, 6> knobs;
    bool loading = false;
};
