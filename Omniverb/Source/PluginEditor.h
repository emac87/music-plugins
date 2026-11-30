#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace ov::ui
{
namespace Colours
{
    inline const juce::Colour bg       { 0xff10131c };
    inline const juce::Colour panel    { 0xff191d2a };
    inline const juce::Colour panelHi  { 0xff242a3b };
    inline const juce::Colour accent   { 0xff9b8cff };   // slot A / main
    inline const juce::Colour accent2  { 0xff4fd1e8 };   // slot B
    inline const juce::Colour warm     { 0xffffb86b };   // freeze
    inline const juce::Colour text     { 0xffe8eaf2 };
    inline const juce::Colour dim      { 0xff7f86a0 };
    inline juce::Colour slot (int s) { return s == 0 ? accent : accent2; }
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
    LearnSlider (OmniverbProcessor& p, juce::String id) : proc (p), paramID (std::move (id)) {}
    void mouseDown (const juce::MouseEvent& e) override;
private:
    void showMenu();
    OmniverbProcessor& proc;
    juce::String paramID;
};

class Knob : public juce::Component
{
public:
    Knob (OmniverbProcessor& p, const juce::String& paramID, const juce::String& title, bool bipolar = false);
    void resized() override;
    void setColour2 (bool b) { slider.getProperties().set ("accent2", b); }
    LearnSlider slider;
    juce::Label label;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

class Toggle : public juce::TextButton
{
public:
    Toggle (OmniverbProcessor& p, const juce::String& paramID, const juce::String& title);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
};

class Choice : public juce::ComboBox
{
public:
    Choice (OmniverbProcessor& p, const juce::String& paramID);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att;
};

// 18 algorithm buttons for the slot being edited (the other slot's pick is outlined).
class AlgoGrid : public juce::Component, private juce::Timer
{
public:
    explicit AlgoGrid (OmniverbProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int editSlot = 0;
private:
    void timerCallback() override;
    OmniverbProcessor& proc;
    int shown[2] { -1, -1 }, shownRouting = -1, shownEdit = -1;
};

// Tail shape of each active slot, a live scrolling wet level and meters.
class DecayDisplay : public juce::Component, private juce::Timer
{
public:
    explicit DecayDisplay (OmniverbProcessor& p);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    void drawShape (juce::Graphics&, juce::Rectangle<float> plot, int slot, float spanSec);
    OmniverbProcessor& proc;
};

class Panel : public juce::Component
{
public:
    explicit Panel (juce::String t) : title (std::move (t)) {}
    void paint (juce::Graphics&) override;
    juce::Rectangle<int> content() const { return getLocalBounds().reduced (8).withTrimmedTop (20); }
    juce::String title;
    juce::Colour titleColour = Colours::accent;
};

// All controls for one reverb slot.
class SlotControls : public Panel, private juce::Timer
{
public:
    SlotControls (OmniverbProcessor& p, int slot);
    void resized() override;
    void paintOverChildren (juce::Graphics&) override;
private:
    void timerCallback() override;
    OmniverbProcessor& proc;
    int slot;
    Knob pre, size, decay, damp, diff, early, modDepth, modRate, chr, level;
    Toggle preSync;
    Choice preDiv;
    juce::TextButton loadIr { "LOAD IR" }, clearIr { "BUILT-IN" };
    juce::Label irName, offHint;
    std::unique_ptr<juce::FileChooser> chooser;
    int lastAlgo = -1;
};

class Content : public juce::Component, private juce::Timer
{
public:
    explicit Content (OmniverbProcessor& p);
    ~Content() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    static constexpr int W = 1000, H = 660;

private:
    void timerCallback() override;
    void refreshPresetMenu();
    void showPage (int page);
    void showSlot (int s);
    void savePresetDialog();

    OmniverbProcessor& proc;

    juce::ComboBox presetBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, saveBtn { "Save" };
    juce::TextButton aBtn { "A" }, bBtn { "B" }, copyBtn { "A>B" };
    Toggle freezeBtn;
    juce::TextButton mainPageBtn { "MAIN" }, modPageBtn { "MOD" };
    juce::TextButton slotABtn { "SLOT A" }, slotBBtn { "SLOT B" };

    AlgoGrid algoGrid;
    DecayDisplay display;

    // MAIN page
    SlotControls slotA, slotB;
    Panel routePanel { "ROUTING & MIX" }, eqPanel { "EQ   pre  |  post" }, dynPanel { "DYNAMICS & FX" };
    Choice routing;
    Knob blend, mix, width, inGain, outGain;
    Knob preLowCut, preHighCut, postLowCut, postHighCut, bass, treble;
    Knob duck, duckRel, gate, gateHold, drive, shimmerPitch;

    // MOD page
    Panel lfo1Panel { "LFO 1" }, lfo2Panel { "LFO 2" }, envPanel { "ENVELOPE" }, matrixPanel { "MOD MATRIX    source  >  destination  >  amount" };
    Choice lfo1Shape, lfo2Shape, lfo1Div, lfo2Div;
    Toggle lfo1Sync, lfo2Sync;
    Knob lfo1Rate, lfo2Rate, envAttack, envRelease;
    std::vector<std::unique_ptr<Choice>> modSrc, modDst;
    std::vector<std::unique_ptr<Knob>> modAmt;

    int page = 0, editSlot = 0;
    std::vector<juce::Component*> mainPage, modPage;
    std::unique_ptr<juce::AlertWindow> saveWindow;
};
} // namespace ov::ui

class OmniverbEditor : public juce::AudioProcessorEditor
{
public:
    explicit OmniverbEditor (OmniverbProcessor&);
    ~OmniverbEditor() override;
    void paint (juce::Graphics& g) override { g.fillAll (ov::ui::Colours::bg); }
    void resized() override;

private:
    ov::ui::LookAndFeel lnf;
    ov::ui::Content content;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OmniverbEditor)
};
