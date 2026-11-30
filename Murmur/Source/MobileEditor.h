#pragma once

// Phone / tablet editor (iPhone, iPad, AUv3 hosts). Same parameters as the desktop
// rack editor, laid out for touch: a big note display that is always visible, the
// Voice / Guitar / Bass switch, and the rest of the controls split into four pages.

#include <functional>
#include <memory>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginEditor.h"

//==============================================================================
class MobileLook : public MurmurLookAndFeel
{
public:
    MobileLook() = default;

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getLabelFont (juce::Label&) override;
    int getSliderThumbRadius (juce::Slider&) override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

//==============================================================================
/** Note, tuner and level meter, stacked so every number is large enough to read on a phone. */
class MobileDisplay : public juce::Component
{
public:
    explicit MobileDisplay (MurmurProcessor&);

    void setUnit (float newUnit) noexcept   { unit = newUnit; }
    void tick();
    void paint (juce::Graphics&) override;

private:
    void paintNote  (juce::Graphics&, juce::Rectangle<float>);
    void paintTuner (juce::Graphics&, juce::Rectangle<float>);
    void paintLevel (juce::Graphics&, juce::Rectangle<float>);

    MurmurProcessor& processor;
    std::atomic<float>* gateParam = nullptr;

    float unit = 1.0f;
    float midi = -1.0f, levelShown = -100.0f, gateDb = -50.0f, led = 0.0f;
    int note = -1, velocity = 0;
    uint32_t lastCounter = 0;
    bool firstTick = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MobileDisplay)
};

//==============================================================================
/** One setting: name on the left, value on the right, a wide slider underneath,
    and optional - / + buttons for exact steps. */
class SliderRow : public juce::Component
{
public:
    SliderRow (juce::AudioProcessorValueTreeState&, const juce::String& paramID,
               const juce::String& titleText, std::function<juce::String (double)> textFn,
               bool withStepButtons);
    ~SliderRow() override;

    void setUnit (float newUnit) noexcept   { unit = newUnit; }
    void resized() override;
    void enablementChanged() override;

    static constexpr float nominalHeight = 70.0f;

private:
    void refreshValue();

    juce::Slider slider;
    juce::Label title, value;
    juce::TextButton minus, plus;
    std::function<juce::String (double)> toText;
    bool steps = false;
    float unit = 1.0f;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;   // last: destroyed first

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SliderRow)
};

//==============================================================================
class MurmurMobileEditor : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit MurmurMobileEditor (MurmurProcessor&);
    ~MurmurMobileEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void showPage (int index);     // 0 Play, 1 Notes, 2 Feel, 3 Setup
    void refreshNow();             // one display + status update (also used by the timer)

private:
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct Item { juce::Component* c; float h; };

    void timerCallback() override;
    juce::Rectangle<int> usableArea() const;
    void stack (juce::Rectangle<int> area, std::initializer_list<Item> items, float gap);
    void layoutPages (juce::Rectangle<int> area);
    void setupCaption (juce::Label&, const juce::String& text);
    void setupHint (juce::Label&, const juce::String& text);
    void updateEnablement();
    void updateHint();
    void updatePortStatus();
    void openMicIfStandalone();

    MurmurProcessor& processor;
    MobileLook lnf;                // declared before every component that uses it

    MobileDisplay display;
    SegmentedChoice modeSelector;

    juce::Component pagePlay, pageNotes, pageFeel, pageSetup;
    juce::Component* pages[4] { &pagePlay, &pageNotes, &pageFeel, &pageSetup };
    juce::TextButton tabs[4];
    int currentPage = 0;

    // Play
    SliderRow gateRow;
    juce::Label responseCaption, modeHint;
    SegmentedChoice responseSelector;
    juce::TextButton panicButton { "STOP ALL NOTES" };

    // Notes
    SliderRow transposeRow, channelRow;
    juce::Label notesHint;

    // Feel
    juce::Label velCaption;
    SegmentedChoice velModeSelector;
    SliderRow fixedVelRow;
    juce::ToggleButton bendToggle;
    SliderRow bendRangeRow;

    // Setup
    juce::ToggleButton portToggle, thruToggle;
    juce::Label portStatus, thruHint, howTo;

    std::unique_ptr<ButtonAttachment> bendAttachment, portAttachment, thruAttachment;

    juce::Rectangle<int> headerRect, pageRect, lastSafeCheck;
    float unit = 1.0f;
    bool wide = false, portOpen = false, micHandled = false;
    int slowTick = 0;
    std::atomic<float>* virtualPortParam = nullptr;
    std::atomic<float>* bendParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MurmurMobileEditor)
};
