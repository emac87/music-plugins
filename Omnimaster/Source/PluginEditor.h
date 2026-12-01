#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace omui
{
namespace C
{
    inline const juce::Colour bg      { 0xff111318 };
    inline const juce::Colour panel   { 0xff1a1d24 };
    inline const juce::Colour panelHi { 0xff252a35 };
    inline const juce::Colour accent  { 0xff7c9cff };
    inline const juce::Colour accent2 { 0xffffb347 };
    inline const juce::Colour good    { 0xff3ee6a0 };
    inline const juce::Colour rec     { 0xffff4d5e };
    inline const juce::Colour text    { 0xffe6e8ee };
    inline const juce::Colour dim     { 0xff7d8494 };
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::Font (juce::FontOptions (13.0f, juce::Font::bold)); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (13.0f)); }
    juce::Font getLabelFont (juce::Label&) override { return juce::Font (juce::FontOptions (12.0f)); }
};

class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& title);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// EQ curve: the measured balance, the target, and the correction being applied.
class EqView : public juce::Component
{
public:
    explicit EqView (OmnimasterProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    OmnimasterProcessor& proc;
};

class LoudnessView : public juce::Component
{
public:
    explicit LoudnessView (OmnimasterProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    float shownShort = -100;
private:
    OmnimasterProcessor& proc;
};
}

class OmnimasterEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit OmnimasterEditor (OmnimasterProcessor&);
    ~OmnimasterEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    OmnimasterProcessor& proc;
    omui::Look look;
    juce::ComboBox character, stopAfter;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> characterAtt;
    omui::Knob eqAmount, tilt, glue, width, target, ceiling;
    juce::TextButton monoBass { "Mono Bass" }, autoLoud { "Hold Loudness" }, bypass { "Bypass" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> monoAtt, autoAtt, bypassAtt;
    juce::TextButton listen { "Re-analyze" }, recordBtn { "Record" }, showFile { "Show File" };
    juce::Label status, recInfo;
    omui::EqView eqView;
    omui::LoudnessView loudView;
};
