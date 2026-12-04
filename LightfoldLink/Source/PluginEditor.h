#pragma once
#include "PluginProcessor.h"

/** A small status window: what the plug-in does and whether Lightfold is reading it. */
class LinkEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LinkEditor (LinkProcessor&);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override { repaint(); }
    LinkProcessor& link;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LinkEditor)
};
