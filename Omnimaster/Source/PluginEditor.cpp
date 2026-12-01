#include "PluginEditor.h"

using namespace omui;

namespace
{
juce::String fmtLufs (float v) { return v <= -99.0f ? juce::String ("--") : juce::String (v, 1); }
juce::Font font (float size, bool bold = false) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); }
}

// ---------------------------------------------------------------- look
Look::Look()
{
    setColour (juce::ResizableWindow::backgroundColourId, C::bg);
    setColour (juce::Slider::textBoxTextColourId, C::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, C::dim);
    setColour (juce::TextButton::buttonColourId, C::panelHi);
    setColour (juce::TextButton::buttonOnColourId, C::accent);
    setColour (juce::TextButton::textColourOffId, C::text);
    setColour (juce::TextButton::textColourOnId, C::bg);
    setColour (juce::ComboBox::backgroundColourId, C::panelHi);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::textColourId, C::text);
    setColour (juce::ComboBox::arrowColourId, C::accent);
    setColour (juce::PopupMenu::backgroundColourId, C::panel);
    setColour (juce::PopupMenu::textColourId, C::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, C::accent.withAlpha (0.3f));
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4);
    const float rad = std::min (r.getWidth(), r.getHeight()) * 0.5f;
    const auto c = r.getCentre();
    const float ang = start + pos * (end - start);
    juce::Path bgArc, valArc;
    bgArc.addCentredArc (c.x, c.y, rad - 3, rad - 3, 0, start, end, true);
    valArc.addCentredArc (c.x, c.y, rad - 3, rad - 3, 0, start, ang, true);
    g.setColour (C::panelHi.brighter (0.15f));
    g.strokePath (bgArc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (C::accent);
    g.strokePath (valArc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (C::panelHi);
    g.fillEllipse (c.x - rad + 9, c.y - rad + 9, (rad - 9) * 2, (rad - 9) * 2);
    g.setColour (C::text);
    const juce::Point<float> tip (c.x + (rad - 12) * std::sin (ang), c.y - (rad - 12) * std::cos (ang));
    g.drawLine ({ c, tip }, 2.0f);
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1);
    auto col = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : b.findColour (juce::TextButton::buttonColourId);
    if (over) col = col.brighter (0.1f);
    if (down) col = col.darker (0.1f);
    g.setColour (col);
    g.fillRoundedRectangle (r, 6.0f);
}

// ---------------------------------------------------------------- knob
Knob::Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& title)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    slider.setColour (juce::Slider::textBoxTextColourId, C::text);
    addAndMakeVisible (slider);
    label.setText (title, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (label);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
    slider.setDoubleClickReturnValue (true, s.getParameter (id)->convertFrom0to1 (s.getParameter (id)->getDefaultValue()));
}

void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (16));
    slider.setBounds (r);
}

// ---------------------------------------------------------------- EQ view
void EqView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (C::panel);
    g.fillRoundedRectangle (r, 10.0f);
    auto plot = r.reduced (14, 12).withTrimmedTop (16).withTrimmedBottom (14);

    g.setColour (C::dim);
    g.setFont (font (12.0f, true));
    g.drawText ("SPECTRAL BALANCE", r.reduced (14, 8).removeFromTop (14), juce::Justification::left);

    const float fLo = 30.0f, fHi = 18000.0f, dbR = 8.0f;
    auto xOf = [&] (float f) { return plot.getX() + plot.getWidth() * std::log (f / fLo) / std::log (fHi / fLo); };
    auto yOf = [&] (float db) { return plot.getCentreY() - plot.getHeight() * 0.5f * std::clamp (db, -dbR, dbR) / dbR; };

    g.setFont (font (10.0f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        g.setColour (C::panelHi);
        g.drawVerticalLine ((int) xOf (f), plot.getY(), plot.getBottom());
        g.setColour (C::dim);
        g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) xOf (f) - 15, (int) plot.getBottom() + 1, 30, 12,
                    juce::Justification::centred);
    }
    for (float d : { -6.0f, -3.0f, 3.0f, 6.0f })
    {
        g.setColour (C::panelHi.withAlpha (0.6f));
        g.drawHorizontalLine ((int) yOf (d), plot.getX(), plot.getRight());
    }
    g.setColour (C::panelHi.brighter (0.2f));
    g.drawHorizontalLine ((int) yOf (0), plot.getX(), plot.getRight());

    const bool analyzed = proc.analyzed.load();
    const int character = (int) proc.apvts.getRawParameterValue ("character")->load();

    if (analyzed)
    {
        // target and measured balance (both normalised to their mean)
        float tMean = 0; for (int b = 0; b < om::kBands; ++b) tMean += om::targetCurve (character, b);
        tMean /= om::kBands;
        juce::Path tgt;
        for (int b = 0; b < om::kBands; ++b)
        {
            const float x = xOf (om::kBandHz[b]), y = yOf (om::targetCurve (character, b) - tMean);
            if (b == 0) tgt.startNewSubPath (x, y); else tgt.lineTo (x, y);
        }
        juce::Path dashed;
        const float dashes[] = { 5.0f, 4.0f };
        juce::PathStrokeType (1.5f).createDashedStroke (dashed, tgt, dashes, 2);
        g.setColour (C::accent2.withAlpha (0.8f));
        g.fillPath (dashed);

        for (int b = 0; b < om::kBands; ++b)
        {
            const float x = xOf (om::kBandHz[b]), y = yOf (proc.bandMeasured[(size_t) b].load());
            g.setColour (C::text.withAlpha (0.85f));
            g.fillEllipse (x - 4, y - 4, 8, 8);
        }
    }

    // applied correction curve
    juce::Path curve, fill;
    const double fs = 48000.0;
    om::Coefs cs[om::kBands];
    for (int b = 0; b < om::kBands; ++b) cs[b] = om::bandCoefs (fs, b, proc.bandApplied[(size_t) b].load());
    for (int i = 0; i <= 160; ++i)
    {
        const float f = fLo * std::pow (fHi / fLo, (float) i / 160.0f);
        double db = 0;
        for (auto& c : cs) db += om::magnitudeDb (c, fs, f);
        const float x = xOf (f), y = yOf ((float) db);
        if (i == 0) { curve.startNewSubPath (x, y); fill.startNewSubPath (x, yOf (0)); }
        else curve.lineTo (x, y);
        fill.lineTo (x, y);
    }
    fill.lineTo (xOf (fHi), yOf (0)); fill.closeSubPath();
    g.setColour (C::accent.withAlpha (0.18f));
    g.fillPath (fill);
    g.setColour (C::accent);
    g.strokePath (curve, juce::PathStrokeType (2.5f));

    // legend
    auto leg = r.reduced (14, 8).removeFromTop (14);
    g.setFont (font (11.0f));
    g.setColour (C::accent);    g.drawText ("Correction", leg.removeFromRight (80), juce::Justification::right);
    g.setColour (C::accent2);   g.drawText ("Target", leg.removeFromRight (60), juce::Justification::right);
    g.setColour (C::text);      g.drawText ("Your mix", leg.removeFromRight (70), juce::Justification::right);
}

// ---------------------------------------------------------------- loudness view
void LoudnessView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (C::panel);
    g.fillRoundedRectangle (r, 10.0f);
    auto in = r.reduced (14, 10);
    g.setColour (C::dim);
    g.setFont (font (12.0f, true));
    g.drawText ("LOUDNESS", in.removeFromTop (16), juce::Justification::left);

    const float target = proc.apvts.getRawParameterValue ("target")->load();
    const float st = proc.outShort.load();
    shownShort = st;

    // bar
    auto bar = in.removeFromLeft (26).withTrimmedTop (6).withTrimmedBottom (4);
    const float lo = -36.0f, hi = -4.0f;
    auto yOf = [&] (float v) { return bar.getBottom() - bar.getHeight() * (std::clamp (v, lo, hi) - lo) / (hi - lo); };
    g.setColour (C::panelHi);
    g.fillRoundedRectangle (bar, 4.0f);
    g.setColour (C::good.withAlpha (0.25f));
    g.fillRect (bar.getX(), yOf (target + 1.0f), bar.getWidth(), yOf (target - 1.0f) - yOf (target + 1.0f));
    if (st > lo)
    {
        const bool onTarget = std::abs (st - target) <= 1.0f;
        g.setColour (onTarget ? C::good : C::accent);
        g.fillRoundedRectangle (bar.withTop (yOf (st)), 4.0f);
    }
    g.setColour (C::text);
    g.drawHorizontalLine ((int) yOf (target), bar.getX() - 3, bar.getRight() + 3);

    in.removeFromLeft (14);
    auto row = [&] (const juce::String& name, const juce::String& value, juce::Colour col, float big)
    {
        auto line = in.removeFromTop (big > 20 ? 44.0f : 22.0f);
        g.setColour (C::dim); g.setFont (font (11.0f));
        g.drawText (name, line.removeFromTop (13), juce::Justification::left);
        g.setColour (col); g.setFont (font (big, true));
        g.drawText (value, line, juce::Justification::left);
    };
    const bool onTarget = st > -99 && std::abs (st - target) <= 1.0f;
    row ("SHORT-TERM", fmtLufs (st) + " LUFS", onTarget ? C::good : C::text, 26.0f);
    in.removeFromTop (6);
    row ("INTEGRATED", fmtLufs (proc.outIntegrated.load()) + " LUFS", C::text, 15.0f);
    in.removeFromTop (4);
    row ("MOMENTARY", fmtLufs (proc.outMomentary.load()) + " LUFS", C::text, 15.0f);
    in.removeFromTop (4);
    const float tp = proc.outTruePeak.load();
    row ("TRUE PEAK (MAX)", (tp <= -99 ? juce::String ("--") : juce::String (tp, 1)) + " dBTP", C::text, 15.0f);
    in.removeFromTop (4);
    row ("LOUDNESS GAIN", (proc.loudGainDb.load() >= 0 ? "+" : "") + juce::String (proc.loudGainDb.load(), 1) + " dB", C::text, 15.0f);

    // gain reduction
    in.removeFromTop (6);
    auto grRow = [&] (const juce::String& name, float gr)
    {
        auto line = in.removeFromTop (16);
        g.setColour (C::dim); g.setFont (font (11.0f));
        g.drawText (name, line.removeFromLeft (52), juce::Justification::left);
        auto b = line.reduced (0, 4);
        g.setColour (C::panelHi); g.fillRoundedRectangle (b, 3.0f);
        g.setColour (C::accent2);
        g.fillRoundedRectangle (b.withWidth (b.getWidth() * std::clamp (-gr / 8.0f, 0.0f, 1.0f)), 3.0f);
    };
    grRow ("Glue", proc.compGr.load());
    grRow ("Limiter", proc.limiterGr.load());
}

// ---------------------------------------------------------------- editor
OmnimasterEditor::OmnimasterEditor (OmnimasterProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      eqAmount (p.apvts, "eqAmount", "Auto EQ"), tilt (p.apvts, "tilt", "Tone"), glue (p.apvts, "glue", "Glue"),
      width (p.apvts, "width", "Width"), target (p.apvts, "target", "Target LUFS"), ceiling (p.apvts, "ceiling", "Ceiling"),
      eqView (p), loudView (p)
{
    setLookAndFeel (&look);

    character.addItemList ({ "Clean", "Valve", "Punch", "Transparent" }, 1);
    characterAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "character", character);
    addAndMakeVisible (character);

    for (auto* k : { &eqAmount, &tilt, &glue, &width, &target, &ceiling }) addAndMakeVisible (*k);

    for (auto* b : { &monoBass, &autoLoud, &bypass }) { b->setClickingTogglesState (true); addAndMakeVisible (*b); }
    bypass.setColour (juce::TextButton::buttonOnColourId, C::accent2);
    monoAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "monoBass", monoBass);
    autoAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "autoLoud", autoLoud);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "bypass", bypass);
    bypass.setTooltip ("Hear the unmastered mix at the same loudness");

    listen.onClick = [this] { proc.startListening(); };
    addAndMakeVisible (listen);

    recordBtn.setColour (juce::TextButton::buttonOnColourId, C::rec);
    recordBtn.setColour (juce::TextButton::textColourOnId, C::text);
    recordBtn.onClick = [this] { if (proc.isRecording()) proc.stopRecording(); else proc.startRecording(); };
    addAndMakeVisible (recordBtn);

    stopAfter.addItemList ({ "Stop manually", "Stop after 30 s", "Stop after 45 s", "Stop after 60 s", "Stop after 90 s", "Stop after 2 min" }, 1);
    {
        const int secs[] = { 0, 30, 45, 60, 90, 120 };
        int idx = 0; for (int i = 0; i < 6; ++i) if (secs[i] == proc.recStopAfterSeconds.load()) idx = i;
        stopAfter.setSelectedItemIndex (idx, juce::dontSendNotification);
        stopAfter.onChange = [this] { const int s[] = { 0, 30, 45, 60, 90, 120 }; proc.recStopAfterSeconds = s[std::max (0, stopAfter.getSelectedItemIndex())]; };
    }
    addAndMakeVisible (stopAfter);

    showFile.onClick = [this]
    {
        auto f = proc.lastRecording();
        if (f.existsAsFile()) f.revealToUser();
        else { OmnimasterProcessor::recordingsFolder().createDirectory(); OmnimasterProcessor::recordingsFolder().revealToUser(); }
    };
    addAndMakeVisible (showFile);

    status.setFont (font (13.0f));
    status.setColour (juce::Label::textColourId, C::text);
    addAndMakeVisible (status);
    recInfo.setFont (font (12.0f));
    addAndMakeVisible (recInfo);

    addAndMakeVisible (eqView);
    addAndMakeVisible (loudView);

    setSize (800, 520);
    startTimerHz (20);
    timerCallback();
}

OmnimasterEditor::~OmnimasterEditor() { setLookAndFeel (nullptr); }

void OmnimasterEditor::paint (juce::Graphics& g)
{
    g.fillAll (C::bg);
    g.setColour (C::text);
    g.setFont (font (24.0f, true));
    g.drawText ("OMNIMASTER", 18, 12, 220, 30, juce::Justification::left);
    g.setColour (C::dim);
    g.setFont (font (13.0f));
    g.drawText ("Mastering Assistant", 196, 18, 200, 22, juce::Justification::left);

    g.setColour (C::dim);
    g.setFont (font (11.0f));
    g.drawText ("Character", 18, 364, 120, 14, juce::Justification::left);
}

void OmnimasterEditor::resized()
{
    listen.setBounds (getWidth() - 236, 14, 120, 28);
    bypass.setBounds (getWidth() - 108, 14, 90, 28);
    status.setBounds (16, 46, getWidth() - 32, 22);

    eqView.setBounds (16, 74, 520, 280);
    loudView.setBounds (548, 74, getWidth() - 564, 280);

    character.setBounds (18, 382, 130, 28);
    monoBass.setBounds (18, 418, 130, 26);
    autoLoud.setBounds (18, 450, 130, 26);
    int x = 164;
    for (auto* k : { &eqAmount, &tilt, &glue, &width, &target, &ceiling }) { k->setBounds (x, 364, 100, 110); x += 104; }

    recordBtn.setBounds (18, getHeight() - 36, 130, 28);
    stopAfter.setBounds (156, getHeight() - 36, 150, 28);
    showFile.setBounds (314, getHeight() - 36, 100, 28);
    recInfo.setBounds (424, getHeight() - 36, getWidth() - 440, 28);
}

void OmnimasterEditor::timerCallback()
{
    if (! proc.analyzed.load() || proc.listenProgress.load() < 1.0f)
    {
        const float pr = proc.listenProgress.load();
        status.setText (pr <= 0.0f ? "Waiting for audio... press play and Omnimaster will listen to your mix."
                                   : "Listening to your mix... " + juce::String ((int) std::round (pr * OmnimasterProcessor::kListenSeconds))
                                         + " / " + juce::String ((int) OmnimasterProcessor::kListenSeconds) + " s",
                        juce::dontSendNotification);
        status.setColour (juce::Label::textColourId, C::accent2);
    }
    else
    {
        const float st = proc.outShort.load(), tg = proc.apvts.getRawParameterValue ("target")->load();
        const bool ok = st > -99 && std::abs (st - tg) <= 1.0f;
        status.setText (ok ? "Mastered. EQ, glue and loudness are set and holding on target."
                           : "Mastered. Settling loudness onto the target...", juce::dontSendNotification);
        status.setColour (juce::Label::textColourId, ok ? C::good : C::text);
    }

    const bool rec = proc.isRecording();
    recordBtn.setToggleState (rec, juce::dontSendNotification);
    const int secs = (int) proc.recordedSeconds();
    recordBtn.setButtonText (rec ? juce::String ("Stop  ") + juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2)
                                 : juce::String ("Record"));
    auto f = proc.lastRecording();
    recInfo.setText (f == juce::File() ? juce::String ("Records Omnimaster's output to Music > Omnimaster Recordings")
                                       : (rec ? "Recording to " : "Saved: ") + f.getFileName(), juce::dontSendNotification);

    eqView.repaint();
    loudView.repaint();
}
