#include "MobileEditor.h"

#if JUCE_IOS && JucePlugin_Build_Standalone
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace
{
    using namespace MurmurColours;

    juce::Font fontOf (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }

    juce::String utf8 (const char* s)   { return juce::String (juce::CharPointer_UTF8 (s)); }

    constexpr float kLevelMinDb = -80.0f;
    constexpr float kLevelMaxDb = 0.0f;

    juce::String noteName (int n)
    {
        static const char* const names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        if (n < 0)
            return utf8 ("\xe2\x80\x94");
        return juce::String (names[n % 12]) + juce::String (n / 12 - 1);
    }
}

//==============================================================================
// MobileLook
//==============================================================================
juce::Font MobileLook::getTextButtonFont (juce::TextButton& b, int)
{
    const float s = getScale();
    if (b.getProperties().contains ("step"))  return fontOf (26.0f * s, true);
    if (b.getProperties().contains ("tab"))   return fontOf (14.0f * s, true);
    return fontOf (15.0f * s, true);
}

juce::Font MobileLook::getLabelFont (juce::Label& l)
{
    const float s = getScale();
    const auto& p = l.getProperties();
    if (p.contains ("caption")) return fontOf (12.0f * s, true);
    if (p.contains ("value"))   return fontOf (18.0f * s, true);
    if (p.contains ("hint"))    return fontOf (13.5f * s);
    return fontOf (15.0f * s);
}

int MobileLook::getSliderThumbRadius (juce::Slider&)   { return juce::roundToInt (13.0f * getScale()); }

void MobileLook::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                   float sliderPos, float, float, juce::Slider::SliderStyle, juce::Slider& slider)
{
    const float s = getScale();
    const bool enabled = slider.isEnabled();
    const float cy = (float) y + (float) height * 0.5f;
    const float trackH = 7.0f * s;
    const juce::Rectangle<float> track ((float) x, cy - trackH * 0.5f, (float) width, trackH);

    g.setColour (juce::Colour (0xff0b0d10));
    g.fillRoundedRectangle (track, trackH * 0.5f);
    g.setColour (border);
    g.drawRoundedRectangle (track, trackH * 0.5f, 1.0f);

    // filled part: from the left, or from zero for settings that go both ways (transpose)
    float from = (float) x;
    if (slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0)
        from = (float) x + (float) slider.valueToProportionOfLength (0.0) * (float) width;
    const float a = juce::jmin (from, sliderPos), b = juce::jmax (from, sliderPos);
    g.setColour (enabled ? teal : labelDim.withAlpha (0.4f));
    if (b - a > 0.5f)
        g.fillRoundedRectangle (a, track.getY(), b - a, trackH, trackH * 0.5f);

    const float r = 12.0f * s;
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (sliderPos - r, cy - r + 1.5f * s, r * 2.0f, r * 2.0f);
    g.setColour (enabled ? label : labelDim);
    g.fillEllipse (sliderPos - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour (enabled ? tealDim : border);
    g.drawEllipse (sliderPos - r, cy - r, r * 2.0f, r * 2.0f, juce::jmax (1.0f, 1.5f * s));
}

void MobileLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c,
                                       bool highlighted, bool down)
{
    if (b.getProperties().contains ("tab"))
    {
        const auto area = b.getLocalBounds().toFloat();
        if (b.getToggleState())
        {
            g.setColour (tealFaint);
            g.fillRoundedRectangle (area.reduced (3.0f * getScale()), 8.0f * getScale());
        }
        else if (down)
        {
            g.setColour (panelHi);
            g.fillRoundedRectangle (area.reduced (3.0f * getScale()), 8.0f * getScale());
        }
        return;
    }
    MurmurLookAndFeel::drawButtonBackground (g, b, c, highlighted, down);
}

void MobileLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool highlighted, bool down)
{
    if (b.getProperties().contains ("step"))
    {
        g.setColour (b.isEnabled() ? label : labelDim.withAlpha (0.4f));
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
        return;
    }
    MurmurLookAndFeel::drawButtonText (g, b, highlighted, down);
}

void MobileLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool down)
{
    // Text on the left, an on/off switch on the right.
    const float s = getScale();
    auto area = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    const float alpha = b.isEnabled() ? 1.0f : 0.4f;

    const float sw = 54.0f * s, sh = juce::jmin (32.0f * s, area.getHeight() - 4.0f);
    auto pill = juce::Rectangle<float> (area.getRight() - sw, area.getCentreY() - sh * 0.5f, sw, sh);

    g.setColour ((on ? teal : juce::Colour (0xff2c3338)).withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (pill, sh * 0.5f);
    g.setColour ((on ? teal.brighter (0.2f) : ledOff).withMultipliedAlpha (alpha));
    g.drawRoundedRectangle (pill.reduced (0.5f), sh * 0.5f, 1.0f);

    const float kr = sh * 0.5f - 3.0f * s;
    const float kx = on ? pill.getRight() - sh * 0.5f : pill.getX() + sh * 0.5f;
    g.setColour ((on ? bgDark : label).withMultipliedAlpha (alpha));
    g.fillEllipse (kx - kr, pill.getCentreY() - kr, kr * 2.0f, kr * 2.0f);

    g.setColour ((down ? teal : label).withMultipliedAlpha (alpha));
    g.setFont (fontOf (16.0f * s, true));
    g.drawFittedText (b.getButtonText(), area.withTrimmedRight (sw + 10.0f * s).toNearestInt(),
                      juce::Justification::centredLeft, 2, 0.85f);
}

//==============================================================================
// MobileDisplay
//==============================================================================
MobileDisplay::MobileDisplay (MurmurProcessor& p) : processor (p)
{
    gateParam = processor.apvts.getRawParameterValue ("gate");
}

void MobileDisplay::tick()
{
    const float newMidi  = processor.uiMidi.load (std::memory_order_relaxed);
    const float newLevel = processor.uiLevelDb.load (std::memory_order_relaxed);
    const int   newNote  = processor.uiNote.load (std::memory_order_relaxed);
    const int   newVel   = processor.uiVelocity.load (std::memory_order_relaxed);
    const auto  counter  = processor.uiNoteCounter.load (std::memory_order_relaxed);
    const float newGate  = gateParam != nullptr ? gateParam->load (std::memory_order_relaxed) : -50.0f;

    // meter: instant attack, about 45 dB/s release
    float shown = levelShown;
    const float lv = juce::jlimit (kLevelMinDb, kLevelMaxDb, newLevel);
    shown = (lv >= shown) ? lv : juce::jmax (lv, shown - 1.5f);

    float newLed = led;
    if (firstTick)                  lastCounter = counter;
    if (counter != lastCounter)   { newLed = 1.0f; lastCounter = counter; }
    else                            newLed = juce::jmax (0.0f, newLed - 0.12f);

    const bool dirty = firstTick
                    || std::abs (shown - levelShown) > 0.05f
                    || std::abs (newLed - led) > 0.001f
                    || newNote != note || newVel != velocity
                    || ! juce::approximatelyEqual (newGate, gateDb)
                    || (newMidi < 0.0f) != (midi < 0.0f)
                    || (newMidi >= 0.0f && std::abs (newMidi - midi) > 0.004f);

    midi = newMidi; levelShown = shown; led = newLed;
    note = newNote; velocity = newVel; gateDb = newGate;
    firstTick = false;

    if (dirty)
        repaint();
}

void MobileDisplay::paint (juce::Graphics& g)
{
    const float u = unit;
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (lcdBg);
    g.fillRoundedRectangle (bounds, 12.0f * u);
    g.setColour (lcdBorder);
    g.drawRoundedRectangle (bounds, 12.0f * u, 1.0f);

    auto inner = bounds.reduced (14.0f * u, 10.0f * u);

    if (inner.getHeight() < 150.0f * u)
    {
        // very short view (small plug-in windows): note on the left, meters on the right
        auto left = inner.removeFromLeft (inner.getWidth() * 0.34f);
        inner.removeFromLeft (14.0f * u);
        g.setColour (lcdBorder);
        g.fillRect (inner.getX() - 7.0f * u, bounds.getY() + 10.0f * u, 1.0f, bounds.getHeight() - 20.0f * u);
        paintNote (g, left);
        paintTuner (g, inner.removeFromTop (inner.getHeight() * 0.55f));
        paintLevel (g, inner);
        return;
    }

    auto noteZone = inner.removeFromTop (inner.getHeight() * 0.48f);
    g.setColour (lcdBorder);
    g.fillRect (inner.getX(), inner.getY() + 3.0f * u, inner.getWidth(), 1.0f);
    inner.removeFromTop (8.0f * u);
    auto tunerZone = inner.removeFromTop (inner.getHeight() * 0.56f);
    inner.removeFromTop (4.0f * u);
    paintNote (g, noteZone);
    paintTuner (g, tunerZone);
    paintLevel (g, inner);
}

void MobileDisplay::paintNote (juce::Graphics& g, juce::Rectangle<float> r)
{
    const float u = unit;
    const bool sounding = note >= 0;

    g.setColour (tealDim.brighter (0.25f));
    g.setFont (fontOf (11.5f * u, true));
    g.drawText ("NOTE OUT", r.withHeight (16.0f * u), juce::Justification::topLeft, false);

    // note LED: flashes on every new note
    const float ledR = 6.5f * u;
    const float lcx = r.getRight() - ledR - 1.0f * u, lcy = r.getY() + ledR + 1.0f * u;
    g.setColour (amber.withAlpha (0.28f * led));
    g.fillEllipse (lcx - ledR * 2.0f, lcy - ledR * 2.0f, ledR * 4.0f, ledR * 4.0f);
    g.setColour (juce::Colour (0xff2b2214).interpolatedWith (amber, 0.18f + 0.82f * led));
    g.fillEllipse (lcx - ledR, lcy - ledR, ledR * 2.0f, ledR * 2.0f);
    g.setColour (lcdBorder);
    g.drawEllipse (lcx - ledR, lcy - ledR, ledR * 2.0f, ledR * 2.0f, 1.0f);

    // velocity, bottom right
    g.setColour (sounding ? teal : tealDim);
    g.setFont (fontOf (14.0f * u, true));
    g.drawText (sounding ? "VEL " + juce::String (velocity) : juce::String ("VEL ") + utf8 ("\xe2\x80\x94"),
                r.withTop (r.getBottom() - 18.0f * u), juce::Justification::bottomRight, false);

    const float fs = juce::jmin (r.getHeight() * 0.92f, r.getWidth() * 0.40f, 120.0f * u);
    g.setFont (fontOf (fs, true));
    g.setColour (sounding ? amber : tealDim.withAlpha (0.7f));
    g.drawText (noteName (note), r, juce::Justification::centred, false);
}

void MobileDisplay::paintTuner (juce::Graphics& g, juce::Rectangle<float> r)
{
    const float u = unit;
    const bool voiced = midi >= 0.0f;
    const int nearest = voiced ? juce::roundToInt (midi) : -1;
    const float centsRaw = voiced ? (midi - (float) nearest) * 100.0f : 0.0f;
    const float cents = juce::jlimit (-50.0f, 50.0f, centsRaw);

    auto textRow = r.removeFromTop (juce::jmin (22.0f * u, r.getHeight() * 0.42f));
    g.setColour (tealDim.brighter (0.25f));
    g.setFont (fontOf (11.5f * u, true));
    g.drawText ("HEARD", textRow.removeFromLeft (52.0f * u), juce::Justification::centredLeft, false);
    g.setColour (voiced ? teal : tealDim.withAlpha (0.7f));
    g.setFont (fontOf (juce::jmin (17.0f * u, textRow.getHeight()), true));
    g.drawText (voiced ? noteName (nearest) + "   " + (centsRaw >= 0.0f ? "+" : "") + juce::String (juce::roundToInt (centsRaw)) + " cents"
                       : utf8 ("\xe2\x80\x94"),
                textRow, juce::Justification::centredLeft, false);

    auto t = r.reduced (4.0f * u, 0.0f);
    auto labels = t.removeFromBottom (juce::jmin (12.0f * u, t.getHeight() * 0.4f));
    const float x0 = t.getX(), w = t.getWidth();
    auto xOf = [&] (float c) { return x0 + (c + 50.0f) / 100.0f * w; };
    const float baseY = t.getBottom() - 1.0f * u;

    g.setColour (tealDim);
    g.fillRect (x0, baseY, w, juce::jmax (1.0f, u));
    for (int c = -50; c <= 50; c += 10)
    {
        const float th = (c == 0) ? t.getHeight() * 0.85f : (c % 50 == 0 ? t.getHeight() * 0.6f : t.getHeight() * 0.38f);
        g.setColour (c == 0 ? teal.withAlpha (0.8f) : tealDim);
        g.fillRect (xOf ((float) c) - 0.75f * u, baseY - th, 1.5f * u, th);
    }

    g.setColour (tealDim.brighter (0.25f));
    g.setFont (fontOf (10.5f * u));
    g.drawText ("flat",    juce::Rectangle<float> (x0, labels.getY(), 60.0f * u, labels.getHeight()), juce::Justification::centredLeft, false);
    g.drawText ("in tune", juce::Rectangle<float> (xOf (0.0f) - 40.0f * u, labels.getY(), 80.0f * u, labels.getHeight()), juce::Justification::centred, false);
    g.drawText ("sharp",   juce::Rectangle<float> (x0 + w - 60.0f * u, labels.getY(), 60.0f * u, labels.getHeight()), juce::Justification::centredRight, false);

    if (voiced)
    {
        const bool inTune = std::abs (cents) <= 5.0f;
        const auto c = inTune ? juce::Colour (0xffb9ffe8) : teal;
        const float nx = xOf (cents);
        g.setColour (c.withAlpha (0.22f));
        g.fillRect (nx - 4.0f * u, t.getY(), 8.0f * u, baseY - t.getY());
        g.setColour (c);
        g.fillRect (nx - 1.5f * u, t.getY(), 3.0f * u, baseY - t.getY());
    }
}

void MobileDisplay::paintLevel (juce::Graphics& g, juce::Rectangle<float> r)
{
    const float u = unit;
    auto lr = r.reduced (4.0f * u, 0.0f);
    auto gateRow  = lr.removeFromTop (juce::jmin (15.0f * u, lr.getHeight() * 0.36f));
    auto meter    = lr.reduced (0.0f, 2.0f * u);

    auto dbToX = [&] (float db)
    {
        return meter.getX() + juce::jlimit (0.0f, 1.0f, (db - kLevelMinDb) / (kLevelMaxDb - kLevelMinDb)) * meter.getWidth();
    };

    const int segs = 40;
    const float segW = meter.getWidth() / (float) segs;
    for (int i = 0; i < segs; ++i)
    {
        const float db = kLevelMinDb + ((float) i + 0.5f) / (float) segs * (kLevelMaxDb - kLevelMinDb);
        const bool lit = db <= levelShown;
        juce::Colour c = db > -3.0f ? danger : (db > -12.0f ? amber : teal);
        if (db < gateDb) c = c.withMultipliedAlpha (0.45f);   // below the gate: ignored
        g.setColour (lit ? c : tealFaint);
        g.fillRect (meter.getX() + (float) i * segW + 0.5f, meter.getY(), juce::jmax (1.0f, segW - 1.5f), meter.getHeight());
    }

    // gate marker
    const float gx = dbToX (gateDb);
    g.setColour (label);
    g.fillRect (gx - 1.0f * u, meter.getY() - 3.0f * u, 2.0f * u, meter.getHeight() + 5.0f * u);

    g.setColour (tealDim.brighter (0.25f));
    g.setFont (fontOf (11.5f * u, true));
    g.drawText ("LEVEL", gateRow, juce::Justification::centredLeft, false);
    g.setColour (label);
    const float tw = 92.0f * u;
    g.drawText ("GATE " + juce::String (juce::roundToInt (gateDb)) + " dB",
                juce::Rectangle<float> (juce::jlimit (meter.getX() + 46.0f * u, juce::jmax (meter.getX() + 46.0f * u, meter.getRight() - tw), gx - tw * 0.5f),
                                        gateRow.getY(), tw, gateRow.getHeight()),
                juce::Justification::centred, false);
}

//==============================================================================
// SliderRow
//==============================================================================
SliderRow::SliderRow (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramID,
                      const juce::String& titleText, std::function<juce::String (double)> textFn,
                      bool withStepButtons)
    : minus (utf8 ("\xe2\x88\x92")), plus ("+"), toText (std::move (textFn)), steps (withStepButtons)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    slider.setScrollWheelEnabled (false);
    slider.setSliderSnapsToMousePosition (false);   // drag from anywhere: no jumps from a stray touch
    addAndMakeVisible (slider);

    title.setText (titleText, juce::dontSendNotification);
    title.setJustificationType (juce::Justification::centredLeft);
    title.setColour (juce::Label::textColourId, labelDim);
    title.getProperties().set ("caption", true);
    title.setInterceptsMouseClicks (false, false);
    title.setBorderSize ({});
    addAndMakeVisible (title);

    value.setJustificationType (juce::Justification::centredRight);
    value.setColour (juce::Label::textColourId, teal);
    value.getProperties().set ("value", true);
    value.setInterceptsMouseClicks (false, false);
    value.setBorderSize ({});
    addAndMakeVisible (value);

    if (steps)
        for (auto* b : { &minus, &plus })
        {
            b->getProperties().set ("step", true);
            b->setRepeatSpeed (450, 90);
            addAndMakeVisible (b);
        }
    minus.onClick = [this] { slider.setValue (slider.getValue() - juce::jmax (1.0, slider.getInterval()), juce::sendNotificationSync); };
    plus.onClick  = [this] { slider.setValue (slider.getValue() + juce::jmax (1.0, slider.getInterval()), juce::sendNotificationSync); };

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramID, slider);
    if (auto* prm = apvts.getParameter (paramID))
        slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    slider.onValueChange = [this] { refreshValue(); };
    refreshValue();
}

SliderRow::~SliderRow()   { attachment.reset(); }

void SliderRow::refreshValue()
{
    value.setText (toText ? toText (slider.getValue()) : juce::String (slider.getValue()), juce::dontSendNotification);
}

void SliderRow::enablementChanged()
{
    const bool on = isEnabled();
    slider.setEnabled (on);
    value.setAlpha (on ? 1.0f : 0.35f);
    title.setAlpha (on ? 1.0f : 0.45f);
    repaint();
}

void SliderRow::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (juce::roundToInt ((float) r.getHeight() * 0.36f));
    value.setBounds (top.removeFromRight (top.getWidth() / 2));
    title.setBounds (top);

    if (steps)
    {
        const int bw = juce::jmin (juce::roundToInt (50.0f * unit), r.getWidth() / 5);
        minus.setBounds (r.removeFromLeft (bw).reduced (0, 1));
        plus.setBounds (r.removeFromRight (bw).reduced (0, 1));
        r = r.reduced (juce::roundToInt (8.0f * unit), 0);
    }
    slider.setBounds (r);
}

//==============================================================================
// MurmurMobileEditor
//==============================================================================
MurmurMobileEditor::MurmurMobileEditor (MurmurProcessor& p)
    : juce::AudioProcessorEditor (p),
      processor (p),
      display (p),
      modeSelector (p.apvts, "mode", { "Voice", "Guitar", "Bass" }),
      gateRow (p.apvts, "gate", "NOISE GATE",
               [] (double v) { return juce::String (juce::roundToInt (v)) + " dB"; }, false),
      responseSelector (p.apvts, "response", { "Fast", "Balanced", "Stable" }),
      transposeRow (p.apvts, "transpose", "TRANSPOSE",
                    [] (double v) { const int i = juce::roundToInt (v);
                                    return i == 0 ? juce::String ("0") : (i > 0 ? "+" : "") + juce::String (i) + " semitones"; }, true),
      channelRow (p.apvts, "channel", "MIDI CHANNEL",
                  [] (double v) { return juce::String (juce::roundToInt (v)); }, true),
      velModeSelector (p.apvts, "velMode", { "Follows how hard I play", "Always the same" }),
      fixedVelRow (p.apvts, "fixedVel", "FIXED VELOCITY",
                   [] (double v) { return juce::String (juce::roundToInt (v)); }, true),
      bendRangeRow (p.apvts, "bendRange", "BEND RANGE",
                    [] (double v) { return utf8 ("\xc2\xb1") + juce::String (juce::roundToInt (v)) + " semitones"; }, true)
{
    setLookAndFeel (&lnf);
    virtualPortParam = processor.apvts.getRawParameterValue ("virtualPort");
    bendParam        = processor.apvts.getRawParameterValue ("bend");

    addAndMakeVisible (display);
    addAndMakeVisible (modeSelector);

    static const char* const tabNames[] = { "Play", "Notes", "Feel", "Setup" };
    for (int i = 0; i < 4; ++i)
    {
        addChildComponent (pages[i]);
        tabs[i].setButtonText (tabNames[i]);
        tabs[i].getProperties().set ("tab", true);
        tabs[i].setClickingTogglesState (true);
        tabs[i].setRadioGroupId (77);
        tabs[i].onClick = [this, i] { if (tabs[i].getToggleState()) showPage (i); };
        addAndMakeVisible (tabs[i]);
    }

    // ---- Play
    pagePlay.addAndMakeVisible (gateRow);
    setupCaption (responseCaption, "RESPONSE");
    pagePlay.addAndMakeVisible (responseCaption);
    pagePlay.addAndMakeVisible (responseSelector);
    setupHint (modeHint, {});
    pagePlay.addAndMakeVisible (modeHint);
    panicButton.getProperties().set ("danger", true);
    panicButton.onClick = [this] { processor.panic(); };
    pagePlay.addAndMakeVisible (panicButton);

    // ---- Notes
    pageNotes.addAndMakeVisible (transposeRow);
    pageNotes.addAndMakeVisible (channelRow);
    setupHint (notesHint, "Transpose moves every note up or down. The channel is the MIDI channel the notes are sent on.");
    pageNotes.addAndMakeVisible (notesHint);

    // ---- Feel
    setupCaption (velCaption, "HOW LOUD EACH NOTE IS (VELOCITY)");
    pageFeel.addAndMakeVisible (velCaption);
    pageFeel.addAndMakeVisible (velModeSelector);
    pageFeel.addAndMakeVisible (fixedVelRow);
    bendToggle.setButtonText ("Pitch bend (slides and vibrato)");
    pageFeel.addAndMakeVisible (bendToggle);
    bendAttachment = std::make_unique<ButtonAttachment> (processor.apvts, "bend", bendToggle);
    pageFeel.addAndMakeVisible (bendRangeRow);

    // ---- Setup
    portToggle.setButtonText ("Send notes to other apps");
    pageSetup.addAndMakeVisible (portToggle);
    portAttachment = std::make_unique<ButtonAttachment> (processor.apvts, "virtualPort", portToggle);
    setupHint (portStatus, {});
    pageSetup.addAndMakeVisible (portStatus);
    thruToggle.setButtonText ("Hear my input");
    pageSetup.addAndMakeVisible (thruToggle);
    thruAttachment = std::make_unique<ButtonAttachment> (processor.apvts, "thru", thruToggle);
    setupHint (thruHint, "Plays your mic or instrument through the output. Use headphones, or it will feed back.");
    pageSetup.addAndMakeVisible (thruHint);
    const bool standalone = processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone;
    setupHint (howTo, standalone
        ? "To play a synth: leave Murmur open, switch to your synth app and choose \"Murmur Out\" as its MIDI input."
        : "In a host app, send this plug-in's MIDI output to an instrument track.");
    pageSetup.addAndMakeVisible (howTo);

    modeSelector.onChange    = [this] (int) { updateHint(); };
    velModeSelector.onChange = [this] (int) { updateEnablement(); };
    updateHint();
    updateEnablement();
    updatePortStatus();

    tabs[0].setToggleState (true, juce::dontSendNotification);
    showPage (0);

    setResizable (true, false);
    setResizeLimits (240, 160, 4000, 4000);   // the layout fits itself to whatever the screen or host gives us
    setSize (390, 760);

    startTimerHz (30);
}

MurmurMobileEditor::~MurmurMobileEditor()
{
    stopTimer();
    bendAttachment.reset(); portAttachment.reset(); thruAttachment.reset();
    setLookAndFeel (nullptr);
}

void MurmurMobileEditor::setupCaption (juce::Label& l, const juce::String& text)
{
    l.setText (text, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::bottomLeft);
    l.setColour (juce::Label::textColourId, labelDim);
    l.getProperties().set ("caption", true);
    l.setBorderSize ({});
    l.setInterceptsMouseClicks (false, false);
}

void MurmurMobileEditor::setupHint (juce::Label& l, const juce::String& text)
{
    l.setText (text, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::topLeft);
    l.setColour (juce::Label::textColourId, labelDim);
    l.getProperties().set ("hint", true);
    l.setBorderSize ({});
    l.setMinimumHorizontalScale (0.8f);
    l.setInterceptsMouseClicks (false, false);
}

void MurmurMobileEditor::showPage (int index)
{
    currentPage = juce::jlimit (0, 3, index);
    for (int i = 0; i < 4; ++i)
    {
        pages[i]->setVisible (i == currentPage);
        tabs[i].setToggleState (i == currentPage, juce::dontSendNotification);
    }
}

void MurmurMobileEditor::updateHint()
{
    static const char* const hints[] = { "Sing or hum one note at a time.",
                                         "Play single notes and mute the strings you aren't playing.",
                                         "Pluck clearly, one string at a time." };
    modeHint.setText (juce::String (hints[juce::jlimit (0, 2, modeSelector.getSelectedIndex())])
                        + " If stray notes appear, raise the noise gate.", juce::dontSendNotification);
}

void MurmurMobileEditor::updateEnablement()
{
    fixedVelRow.setEnabled (velModeSelector.getSelectedIndex() == 1);
    bendRangeRow.setEnabled (bendParam != nullptr && bendParam->load() > 0.5f);
}

void MurmurMobileEditor::updatePortStatus()
{
    const bool wanted = virtualPortParam != nullptr && virtualPortParam->load() > 0.5f;
    const bool open = wanted && processor.isVirtualPortOpen();
    const auto text = open   ? juce::String ("On. Other apps see a MIDI input called \"Murmur Out\".")
                    : wanted ? juce::String ("Not available here. Use the host app's MIDI routing instead.")
                             : juce::String ("Off. Notes only go to the host app.");
    if (text != portStatus.getText() || open != portOpen)
    {
        portOpen = open;
        portStatus.setText (text, juce::dontSendNotification);
        portStatus.setColour (juce::Label::textColourId, open ? teal : labelDim);
        repaint (headerRect);
    }
}

void MurmurMobileEditor::openMicIfStandalone()
{
   #if JUCE_IOS && JucePlugin_Build_Standalone
    // The JUCE standalone app starts with the mic muted (to stop speaker feedback).
    // Murmur has to hear the mic, and "Hear my input" is off by default on iOS, so open it.
    if (micHandled || processor.wrapperType != juce::AudioProcessor::wrapperType_Standalone)
        return;
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
    {
        holder->getMuteInputValue().setValue (false);
        micHandled = true;
    }
   #else
    micHandled = true;
   #endif
}

void MurmurMobileEditor::refreshNow()
{
    display.tick();
    updatePortStatus();
    updateEnablement();
}

void MurmurMobileEditor::timerCallback()
{
    display.tick();

    if (slowTick++ % 10 == 0)
    {
        updatePortStatus();
        updateEnablement();
        if (! micHandled && isShowing())
            openMicIfStandalone();

       #if JUCE_IOS
        // re-fit when the device rotates or the view first appears (the safe area changes)
        const auto now = usableArea();
        if (now != lastSafeCheck) { lastSafeCheck = now; resized(); repaint(); }
       #endif
    }
}

juce::Rectangle<int> MurmurMobileEditor::usableArea() const
{
    auto area = getLocalBounds();
   #if JUCE_IOS
    // stay clear of the notch / Dynamic Island / home bar
    if (isShowing())
        if (auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()))
        {
            const auto safe = d->safeAreaInsets.subtractedFrom (d->totalArea);
            const auto local = getLocalArea (nullptr, safe).getIntersection (getLocalBounds());
            if (local.getWidth() > 100 && local.getHeight() > 100)
                area = local;
        }
   #endif
    return area;
}

void MurmurMobileEditor::stack (juce::Rectangle<int> area, std::initializer_list<Item> items, float gap)
{
    float total = 0.0f;
    for (auto& it : items) total += it.h * unit;
    total += gap * unit * (float) (items.size() - 1);
    const float f = juce::jmin (1.0f, (float) area.getHeight() / juce::jmax (1.0f, total));

    float y = (float) area.getY();
    for (auto& it : items)
    {
        const float h = it.h * unit * f;
        it.c->setBounds (area.getX(), juce::roundToInt (y), area.getWidth(), juce::roundToInt (h));
        y += h + gap * unit * f;
    }
}

void MurmurMobileEditor::layoutPages (juce::Rectangle<int> area)
{
    for (auto* pg : pages)
        pg->setBounds (area);
    const auto r = juce::Rectangle<int> (area.getWidth(), area.getHeight());
    const float row = SliderRow::nominalHeight;

    for (auto* sr : { &gateRow, &transposeRow, &channelRow, &fixedVelRow, &bendRangeRow })
        sr->setUnit (unit);

    stack (r, { { &gateRow, row }, { &responseCaption, 18 }, { &responseSelector, 46 },
                { &modeHint, 40 }, { &panicButton, 48 } }, 9);
    stack (r, { { &transposeRow, row }, { &channelRow, row }, { &notesHint, 44 } }, 14);
    stack (r, { { &velCaption, 18 }, { &velModeSelector, 46 }, { &fixedVelRow, row },
                { &bendToggle, 44 }, { &bendRangeRow, row } }, 9);
    stack (r, { { &portToggle, 44 }, { &portStatus, 38 }, { &thruToggle, 44 },
                { &thruHint, 38 }, { &howTo, 58 } }, 9);
}

void MurmurMobileEditor::resized()
{
    auto area = usableArea();
    wide = area.getWidth() > juce::roundToInt ((float) area.getHeight() * 1.15f);
    unit = wide ? juce::jlimit (0.55f, 1.9f, juce::jmin ((float) area.getWidth() / 740.0f, (float) area.getHeight() / 350.0f))
                : juce::jlimit (0.55f, 1.7f, juce::jmin ((float) area.getWidth() / 390.0f, (float) area.getHeight() / 700.0f));
    lnf.setScale (unit);
    display.setUnit (unit);
    auto S = [this] (float v) { return juce::roundToInt (v * unit); };

    juce::Rectangle<int> tabBar, pageArea;

    if (wide)
    {
        area = area.reduced (S (10), S (6));
        auto left = area.removeFromLeft (juce::roundToInt ((float) area.getWidth() * 0.45f));
        area.removeFromLeft (S (12));
        headerRect = left.removeFromTop (S (30));
        left.removeFromTop (S (4));
        display.setBounds (left);

        modeSelector.setBounds (area.removeFromTop (S (42)));
        area.removeFromTop (S (6));
        tabBar = area.removeFromBottom (S (44));
        area.removeFromBottom (S (4));
        pageArea = area;
    }
    else
    {
        area = area.reduced (S (12), S (6));
        headerRect = area.removeFromTop (S (38));
        area.removeFromTop (S (6));
        tabBar = area.removeFromBottom (S (52));
        area.removeFromBottom (S (6));

        // the display takes whatever the tallest page doesn't need
        const int fixed = S (10) + S (46) + S (10);
        const int dispH = juce::jlimit (S (150), S (330), area.getHeight() - fixed - S (318));
        display.setBounds (area.removeFromTop (dispH));
        area.removeFromTop (S (10));
        modeSelector.setBounds (area.removeFromTop (S (46)));
        area.removeFromTop (S (10));
        pageArea = area;
    }

    pageRect = pageArea;
    layoutPages (pageArea.reduced (S (12), S (10)));

    const int n = 4;
    for (int i = 0; i < n; ++i)
    {
        const int x0 = tabBar.getX() + tabBar.getWidth() * i / n;
        const int x1 = tabBar.getX() + tabBar.getWidth() * (i + 1) / n;
        tabs[i].setBounds (x0, tabBar.getY(), x1 - x0, tabBar.getHeight());
    }
}

void MurmurMobileEditor::paint (juce::Graphics& g)
{
    const float u = unit;
    g.fillAll (bgDark);

    // header: name on the left, MIDI port light on the right
    auto h = headerRect.toFloat();
    g.setColour (label);
    g.setFont (juce::Font (juce::FontOptions (21.0f * u, juce::Font::bold).withKerningFactor (0.16f)));
    g.drawText ("MURMUR", h, juce::Justification::centredLeft, false);

    const float d = 9.0f * u;
    const float cx = h.getRight() - d, cy = h.getCentreY();
    if (portOpen)
    {
        g.setColour (ledGreen.withAlpha (0.25f));
        g.fillEllipse (cx - d, cy - d, d * 2.0f, d * 2.0f);
    }
    g.setColour (portOpen ? ledGreen : ledOff);
    g.fillEllipse (cx - d * 0.5f, cy - d * 0.5f, d, d);
    g.setColour (portOpen ? teal : labelDim);
    g.setFont (fontOf (13.0f * u));
    g.drawText (portOpen ? "Murmur Out" : "MIDI port off", h.withTrimmedRight (d * 2.0f + 4.0f * u).withTrimmedLeft (120.0f * u),
                juce::Justification::centredRight, false);

    // page card
    auto pr = pageRect.toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (pr, 12.0f * u);
    g.setColour (border);
    g.drawRoundedRectangle (pr.reduced (0.5f), 12.0f * u, 1.0f);

    // tab bar
    auto tb = tabs[0].getBounds().getUnion (tabs[3].getBounds()).toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (tb, 11.0f * u);
    g.setColour (border);
    g.drawRoundedRectangle (tb.reduced (0.5f), 11.0f * u, 1.0f);
}
