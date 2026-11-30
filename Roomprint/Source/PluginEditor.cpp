#include "PluginEditor.h"

#if JucePlugin_Build_Standalone
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

using namespace juce;

RoomprintEditor::RoomprintEditor (RoomprintProcessor& p)
    : AudioProcessorEditor (p), proc (p), reverb (p), capture (p)
{
    setLookAndFeel (&lnf);

    for (auto* t : { &reverbTab, &captureTab, &guideTab })
    {
        t->setClickingTogglesState (false);
        addAndMakeVisible (t);
    }
    reverbTab.onClick  = [this] { showPage (reverbPage); };
    captureTab.onClick = [this] { showPage (capturePage); };
    guideTab.onClick   = [this] { showPage (guidePage); };

    statusLabel.setFont (rpui::font (13.0f));
    statusLabel.setColour (Label::textColourId, rpui::Colours::dim);
    statusLabel.setJustificationType (Justification::centredLeft);
    addAndMakeVisible (statusLabel);
    addAndMakeVisible (outMeter);

    reverb.onCaptureRequested = [this] { showPage (capturePage); };
    reverb.onStatus  = [this] (const String& s) { setStatus (s); };
    capture.onStatus = [this] (const String& s) { setStatus (s); };
    capture.onUseAsReverb = [this] { showPage (reverbPage); };
    capture.onArmChanged  = [this] (bool armed) { setStandaloneMicLive (armed); };

    addChildComponent (reverb);
    addChildComponent (capture);
    addChildComponent (guide);

    setResizable (true, true);
    setResizeLimits (340, 520, 1800, 1300);
   #if JUCE_IOS
    if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay())
        setSize (d->userArea.getWidth(), d->userArea.getHeight());
    else
        setSize (390, 760);
   #else
    setSize (940, 620);
   #endif

    showPage (reverbPage);
    setStatus (proc.wrapperType == AudioProcessor::wrapperType_Standalone
                 ? "Standalone: set your audio input/output in Options. Capture a room or pick a starter room."
                 : "Pick a starter room, load an IR, or capture your own room.");
    startTimerHz (30);
}

RoomprintEditor::~RoomprintEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void RoomprintEditor::showPage (Page p)
{
    current = p;
    reverb.setVisible (p == reverbPage);
    capture.setVisible (p == capturePage);
    guide.setVisible (p == guidePage);
    reverbTab.setToggleState (p == reverbPage, dontSendNotification);
    captureTab.setToggleState (p == capturePage, dontSendNotification);
    guideTab.setToggleState (p == guidePage, dontSendNotification);
}

void RoomprintEditor::setStatus (const String& s)
{
    statusLabel.setText (s, dontSendNotification);
    statusAge = 0;
}

// The JUCE standalone app mutes the mic by default to stop speaker feedback.
// While capturing, Roomprint's output is silent, so it's safe to open the mic;
// we put the mute back afterwards.
void RoomprintEditor::setStandaloneMicLive (bool live)
{
   #if JucePlugin_Build_Standalone
    if (proc.wrapperType != AudioProcessor::wrapperType_Standalone) return;
    if (auto* holder = StandalonePluginHolder::getInstance())
    {
        auto& mute = holder->getMuteInputValue();
        if (live)
        {
            restoreMuteOnDisarm = (bool) mute.getValue();
            mute.setValue (false);
        }
        else if (restoreMuteOnDisarm)
        {
            mute.setValue (true);
            restoreMuteOnDisarm = false;
        }
    }
   #else
    ignoreUnused (live);
   #endif
}

void RoomprintEditor::timerCallback()
{
    outMeter.pushPeak (proc.getAndResetOutputPeak());
    if (++statusAge == 30 * 12) statusLabel.setText ({}, dontSendNotification);
}

void RoomprintEditor::paint (Graphics& g)
{
    g.fillAll (rpui::Colours::bg);
    auto header = getLocalBounds().removeFromTop (getWidth() < 600 ? 92 : 56);
    g.setColour (rpui::Colours::panel);
    g.fillRect (header);
    g.setColour (rpui::Colours::line);
    g.drawHorizontalLine (header.getBottom() - 1, 0.0f, (float) getWidth());

    // Logo: a little "room" with a ripple
    auto logo = header.removeFromTop (56).reduced (14, 12).removeFromLeft (220);
    auto icon = logo.removeFromLeft (32).toFloat();
    g.setColour (rpui::Colours::accent);
    g.drawRoundedRectangle (icon.reduced (2), 6.0f, 2.0f);
    for (int i = 0; i < 3; ++i)
    {
        const float rr = 4.0f + (float) i * 4.0f;
        g.setColour (rpui::Colours::accent2.withAlpha (1.0f - (float) i * 0.28f));
        Path arc; arc.addCentredArc (icon.getX() + 9, icon.getCentreY(), rr, rr, 0, 0.6f, 2.55f, true);
        g.strokePath (arc, PathStrokeType (1.6f));
    }
    logo.removeFromLeft (10);
    g.setColour (rpui::Colours::text);
    g.setFont (rpui::font (20.0f, true));
    g.drawText ("ROOMPRINT", logo, Justification::centredLeft);
}

void RoomprintEditor::resized()
{
    auto r = getLocalBounds();
    const bool narrow = getWidth() < 600;
    auto header = r.removeFromTop (narrow ? 92 : 56);
    auto footer = r.removeFromBottom (26);

    if (narrow)
    {
        auto top = header.removeFromTop (56).reduced (14, 12);
        outMeter.setBounds (top.removeFromRight (90).withSizeKeepingCentre (90, 10));
        auto tabs = header.reduced (10, 2).withTrimmedBottom (6);
        const int w = tabs.getWidth() / 3;
        reverbTab.setBounds (tabs.removeFromLeft (w).reduced (3, 0));
        captureTab.setBounds (tabs.removeFromLeft (w).reduced (3, 0));
        guideTab.setBounds (tabs.reduced (3, 0));
    }
    else
    {
        auto h = header.reduced (14, 10);
        h.removeFromLeft (230);
        outMeter.setBounds (h.removeFromRight (120).withSizeKeepingCentre (120, 10));
        h.removeFromRight (16);
        auto tabs = h.withSizeKeepingCentre (jmin (h.getWidth(), 390), h.getHeight());
        const int w = tabs.getWidth() / 3;
        reverbTab.setBounds (tabs.removeFromLeft (w).reduced (3, 0));
        captureTab.setBounds (tabs.removeFromLeft (w).reduced (3, 0));
        guideTab.setBounds (tabs.reduced (3, 0));
    }

    statusLabel.setBounds (footer.reduced (14, 2));
    for (auto* c : std::initializer_list<Component*> { &reverb, &capture, &guide })
        c->setBounds (r);
}
