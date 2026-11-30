#pragma once

#include "PluginProcessor.h"
#include "UI/Widgets.h"
#include "UI/ReverbPage.h"
#include "UI/CaptureWizard.h"
#include "UI/GuidePage.h"

class RoomprintEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit RoomprintEditor (RoomprintProcessor&);
    ~RoomprintEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    enum Page { reverbPage, capturePage, guidePage };
    void showPage (Page);
    void setStatus (const juce::String&);
    void setStandaloneMicLive (bool live);
    void timerCallback() override;

    RoomprintProcessor& proc;
    rpui::LookAndFeel lnf;

    juce::TextButton reverbTab { "REVERB" }, captureTab { "CAPTURE" }, guideTab { "GUIDE" };
    juce::Label statusLabel;
    rpui::LevelMeter outMeter;

    ReverbPage reverb;
    CaptureWizard capture;
    GuidePage guide;

    Page current = reverbPage;
    bool restoreMuteOnDisarm = false;
    int statusAge = 0;
};
