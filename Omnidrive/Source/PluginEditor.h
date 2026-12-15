#pragma once
#include "Panels.h"

class OmnidriveEditor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, private juce::Timer
{
public:
    explicit OmnidriveEditor (OmnidriveProcessor&);
    ~OmnidriveEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void showTab (int t) { tab = t; resized(); }
    void openTypes() { shared.chooseType (shared.band, shared.stage); }
    void openPresets() { shared.choosePreset(); }
    void tick() { timerCallback(); }
    void setTouch (bool t) { shared.touch = t; look.touch = t; bindAll(); resized(); }
    ui::Shared shared;
private:
    void timerCallback() override;
    void bindAll();
    void showBrowser (juce::String title, std::vector<ui::Browser::Item>);
    void typeValue (int param);
    void presetMenu();
    void demoMenu();
    juce::BorderSize<int> safeArea() const;
    bool stacked() const { return getWidth() >= 740 && getHeight() >= 960 && getWidth() < getHeight(); } // an iPad held upright
    bool compact() const { return ! stacked() && (getWidth() < 1000 || getHeight() < 680); }

    OmnidriveProcessor& proc;
    ui::Look look; juce::TooltipWindow tips { this, 700 };
    ui::Push prev, preset, next, save, dice, undo, redo, ab, copy, demo;
    ui::Choice quality, phase;
    ui::Spectrum spectrum; ui::StagesPanel stages; ui::BandPanel band; ui::MotionPanel motion; ui::PlayPanel play; ui::OutputPanel output;
    juce::OwnedArray<ui::Push> tabs; juce::Viewport scroll; juce::Component scrolled;
    std::unique_ptr<ui::Browser> browser;
    juce::Rectangle<int> logo, hint; juce::BorderSize<int> lastSafe;
    int tab = 0, lastBands = -1, lastVersion = -1; bool ready = false; juce::String lastPreset;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OmnidriveEditor)
};
