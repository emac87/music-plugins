#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace od::ui
{
namespace Colours
{
    inline const juce::Colour bg       { 0xff121419 };
    inline const juce::Colour panel    { 0xff1b1e25 };
    inline const juce::Colour panelHi  { 0xff242833 };
    inline const juce::Colour accent   { 0xff3ee6c1 };
    inline const juce::Colour accent2  { 0xffffb347 };
    inline const juce::Colour text     { 0xffe6e8ee };
    inline const juce::Colour dim      { 0xff7d8494 };
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getLabelFont (juce::Label&) override;
};

// Slider with a right-click / long-press menu for MIDI learn and reset.
class LearnSlider : public juce::Slider
{
public:
    LearnSlider (OmnidelayProcessor& p, juce::String id) : proc (p), paramID (std::move (id)) {}
    void mouseDown (const juce::MouseEvent& e) override;
private:
    void showMenu();
    OmnidelayProcessor& proc;
    juce::String paramID;
};

class Knob : public juce::Component
{
public:
    Knob (OmnidelayProcessor& p, const juce::String& paramID, const juce::String& title, bool bipolar = false);
    void resized() override;
    LearnSlider slider;
    juce::Label label;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

class Toggle : public juce::TextButton
{
public:
    Toggle (OmnidelayProcessor& p, const juce::String& paramID, const juce::String& title);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
};

class Choice : public juce::ComboBox
{
public:
    Choice (OmnidelayProcessor& p, const juce::String& paramID);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att;
};

class ModeStrip : public juce::Component, private juce::Timer
{
public:
    explicit ModeStrip (OmnidelayProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    void timerCallback() override;
    OmnidelayProcessor& proc;
    int shown = -1;
};

class EchoDisplay : public juce::Component, private juce::Timer
{
public:
    explicit EchoDisplay (OmnidelayProcessor& p);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    OmnidelayProcessor& proc;
};

// A titled box that lays its children out on a grid of cells.
class Panel : public juce::Component
{
public:
    explicit Panel (juce::String t) : title (std::move (t)) {}
    void paint (juce::Graphics&) override;
    juce::Rectangle<int> content() const { return getLocalBounds().reduced (8).withTrimmedTop (20); }
    juce::String title;
};

class Content : public juce::Component, private juce::Timer
{
public:
    explicit Content (OmnidelayProcessor& p);
    ~Content() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    static constexpr int W = 960, H = 620;

private:
    void timerCallback() override;
    void refreshPresetMenu();
    void layoutCharacter();
    void showPage (int page);
    void savePresetDialog();

    OmnidelayProcessor& proc;

    // top bar
    juce::ComboBox presetBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, saveBtn { "Save" };
    juce::TextButton aBtn { "A" }, bBtn { "B" }, copyBtn { "A>B" };
    juce::TextButton tapBtn { "TAP" };
    Toggle freezeBtn;
    juce::TextButton mainPageBtn { "MAIN" }, modPageBtn { "MOD" };

    ModeStrip modeStrip;
    EchoDisplay display;

    // MAIN page
    Panel timePanel { "TIME" }, fbPanel { "FEEDBACK & MIX" }, filterPanel { "FILTER & TONE" }, charPanel { "CHARACTER" };
    Toggle syncBtn, linkBtn;
    Knob timeL, timeR, bpm;
    Choice divL, divR, timeMode;
    Knob feedback, crossfeed, mix, width, inGain, outGain, duck, duckRel;
    Toggle limiterBtn;
    Knob lowCut, highCut, tilt, filterFreq, filterRes, drive, diffusion;
    Choice filterType;
    Knob wow, flutter, age, taps, tapSpread, tapDecay, tapPan, pitch, shimmer, grainSize, grainDensity, grainSpray, bits, downsample;
    juce::Label charHint;

    // MOD page
    Panel lfo1Panel { "LFO 1" }, lfo2Panel { "LFO 2" }, envPanel { "ENVELOPE" }, matrixPanel { "MOD MATRIX    source  >  destination  >  amount" };
    Choice lfo1Shape, lfo2Shape, lfo1Div, lfo2Div;
    Toggle lfo1Sync, lfo2Sync;
    Knob lfo1Rate, lfo2Rate, envAttack, envRelease;
    std::vector<std::unique_ptr<Choice>> modSrc, modDst;
    std::vector<std::unique_ptr<Knob>> modAmt;

    int page = 0, lastMode = -1;
    std::vector<juce::Component*> mainPage, modPage;
    std::unique_ptr<juce::AlertWindow> saveWindow;
};
} // namespace od::ui

class OmnidelayEditor : public juce::AudioProcessorEditor
{
public:
    explicit OmnidelayEditor (OmnidelayProcessor&);
    ~OmnidelayEditor() override;
    void paint (juce::Graphics& g) override { g.fillAll (od::ui::Colours::bg); }
    void resized() override;

private:
    od::ui::LookAndFeel lnf;
    od::ui::Content content;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OmnidelayEditor)
};
