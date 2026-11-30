#include "PluginEditor.h"

using namespace od;
using namespace od::ui;

// ============================== LookAndFeel ==============================
LookAndFeel::LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Colours::bg);
    setColour (juce::Slider::textBoxTextColourId, Colours::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, Colours::dim);
    setColour (juce::TextButton::buttonColourId, Colours::panelHi);
    setColour (juce::TextButton::buttonOnColourId, Colours::accent);
    setColour (juce::TextButton::textColourOffId, Colours::text);
    setColour (juce::TextButton::textColourOnId, Colours::bg);
    setColour (juce::ComboBox::backgroundColourId, Colours::panelHi);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::textColourId, Colours::text);
    setColour (juce::ComboBox::arrowColourId, Colours::accent);
    setColour (juce::PopupMenu::backgroundColourId, Colours::panel);
    setColour (juce::PopupMenu::textColourId, Colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::accent.withAlpha (0.3f));
    setColour (juce::AlertWindow::backgroundColourId, Colours::panel);
    setColour (juce::AlertWindow::textColourId, Colours::text);
    setColour (juce::TextEditor::backgroundColourId, Colours::panelHi);
    setColour (juce::TextEditor::textColourId, Colours::text);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                    juce::Slider& s)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float lineW = juce::jmax (2.5f, radius * 0.14f);
    const float arcR = radius - lineW * 0.5f;
    const bool enabled = s.isEnabled();
    const auto col = (s.getProperties()["accent2"] ? Colours::accent2 : Colours::accent).withAlpha (enabled ? 1.0f : 0.35f);

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour (Colours::panelHi.brighter (0.15f));
    g.strokePath (track, juce::PathStrokeType (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float angle = start + pos * (end - start);
    const bool bipolar = (bool) s.getProperties()["bipolar"];
    const float from = bipolar ? (start + end) * 0.5f : start;
    juce::Path val;
    val.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
    g.setColour (col);
    g.strokePath (val, juce::PathStrokeType (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float knobR = arcR - lineW * 1.4f;
    g.setColour (Colours::panelHi);
    g.fillEllipse (centre.x - knobR, centre.y - knobR, knobR * 2.0f, knobR * 2.0f);
    juce::Path ptr;
    ptr.addRoundedRectangle (-1.5f, -knobR + 2.0f, 3.0f, knobR * 0.55f, 1.5f);
    g.setColour (enabled ? Colours::text : Colours::dim);
    g.fillPath (ptr, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
}

void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                    juce::Slider::SliderStyle, juce::Slider& s)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y + h * 0.5f - 3.0f, (float) w, 6.0f);
    g.setColour (Colours::panelHi.brighter (0.15f));
    g.fillRoundedRectangle (r, 3.0f);
    const bool bipolar = (bool) s.getProperties()["bipolar"];
    const float mid = bipolar ? r.getCentreX() : r.getX();
    g.setColour (Colours::accent);
    g.fillRoundedRectangle (juce::Rectangle<float> (juce::jmin (mid, pos), r.getY(), std::abs (pos - mid), r.getHeight()), 3.0f);
    g.setColour (Colours::text);
    g.fillEllipse (pos - 6.0f, r.getCentreY() - 6.0f, 12.0f, 12.0f);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId)
                                : b.findColour (juce::TextButton::buttonColourId);
    if (over) c = c.brighter (0.08f);
    if (down) c = c.darker (0.15f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 5.0f);
}

juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int h) { return juce::Font (juce::FontOptions (juce::jmin (14.0f, h * 0.5f)).withStyle ("Bold")); }
juce::Font LookAndFeel::getComboBoxFont (juce::ComboBox&) { return juce::Font (juce::FontOptions (13.0f)); }
juce::Font LookAndFeel::getLabelFont (juce::Label&) { return juce::Font (juce::FontOptions (12.0f).withStyle ("Bold")); }

// ============================== Controls ==============================
void LearnSlider::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showMenu(); return; }
    juce::Slider::mouseDown (e);
}

void LearnSlider::showMenu()
{
    juce::PopupMenu m;
    const int cc = proc.getMidiCCFor (paramID);
    m.addSectionHeader (cc >= 0 ? "MIDI: CC " + juce::String (cc) : "MIDI: not assigned");
    m.addItem (1, "MIDI Learn (move a controller)");
    m.addItem (2, "Clear MIDI", cc >= 0);
    m.addSeparator();
    m.addItem (3, "Reset to default");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
    {
        if (r == 1) proc.startMidiLearn (paramID);
        if (r == 2) proc.clearMidiLearn (paramID);
        if (r == 3)
            if (auto* p = proc.apvts.getParameter (paramID))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->getDefaultValue());
                p->endChangeGesture();
            }
    });
}

Knob::Knob (OmnidelayProcessor& p, const juce::String& paramID, const juce::String& title, bool bipolar)
    : slider (p, paramID)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 16);
    slider.getProperties().set ("bipolar", bipolar);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, paramID, slider);
    if (auto* prm = p.apvts.getParameter (paramID))
    {
        slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    }
    label.setText (title, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (slider);
    addAndMakeVisible (label);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (15));
    slider.setBounds (r);
}

Toggle::Toggle (OmnidelayProcessor& p, const juce::String& paramID, const juce::String& title)
    : juce::TextButton (title)
{
    setClickingTogglesState (true);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, paramID, *this);
}

Choice::Choice (OmnidelayProcessor& p, const juce::String& paramID)
{
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (paramID)))
        addItemList (c->choices, 1);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, paramID, *this);
}

// ============================== Mode strip ==============================
ModeStrip::ModeStrip (OmnidelayProcessor& p) : proc (p) { startTimerHz (15); }

void ModeStrip::timerCallback()
{
    const int m = (int) proc.apvts.getRawParameterValue (ID::mode)->load();
    if (m != shown) { shown = m; repaint(); }
}

void ModeStrip::paint (juce::Graphics& g)
{
    const auto& names = modeNames();
    const float cw = (float) getWidth() / (float) names.size();
    for (int i = 0; i < names.size(); ++i)
    {
        auto r = juce::Rectangle<float> (i * cw, 0.0f, cw, (float) getHeight()).reduced (2.0f);
        const bool on = i == shown;
        g.setColour (on ? Colours::accent : Colours::panelHi);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (on ? Colours::bg : Colours::text);
        g.setFont (juce::Font (juce::FontOptions (12.5f).withStyle ("Bold")));
        g.drawFittedText (names[i], r.toNearestInt(), juce::Justification::centred, 1);
    }
}

void ModeStrip::mouseDown (const juce::MouseEvent& e)
{
    const int count = modeNames().size();
    const int i = juce::jlimit (0, count - 1, (int) (e.position.x / ((float) getWidth() / (float) count)));
    if (auto* p = proc.apvts.getParameter (ID::mode))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) i));
        p->endChangeGesture();
    }
}

// ============================== Echo display ==============================
EchoDisplay::EchoDisplay (OmnidelayProcessor& p) : proc (p) { startTimerHz (30); }

void EchoDisplay::paint (juce::Graphics& g)
{
    auto& s = proc.apvts;
    auto get = [&] (const char* id) { return s.getRawParameterValue (id)->load(); };

    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (r, 8.0f);

    auto meters = r.removeFromRight (150.0f).reduced (10.0f, 12.0f);
    auto plot = r.reduced (14.0f, 12.0f);
    auto header = plot.removeFromTop (18.0f);
    plot.removeFromTop (4.0f);

    const int mode = (int) get (ID::mode);
    const float fb = juce::jmin (get (ID::feedback), 0.995f);
    const bool freeze = get (ID::freeze) > 0.5f;
    const float tL = proc.uiTimeMs[0].load(), tR = proc.uiTimeMs[1].load();

    // Header text
    juce::String info = juce::String (tL, 0) + " ms";
    if (std::abs (tL - tR) > 0.5f) info << "  |  R " << juce::String (tR, 0) << " ms";
    if (get (ID::sync) > 0.5f)
    {
        const float host = proc.uiHostBpm.load();
        info << "   " << divisionNames()[(int) get (ID::divL)] << " @ "
             << juce::String (host > 0 ? host : get (ID::bpm), 1) << " bpm";
    }
    g.setFont (juce::Font (juce::FontOptions (14.0f).withStyle ("Bold")));
    g.setColour (Colours::text);
    g.drawText (info, header, juce::Justification::centredLeft);
    g.setColour (freeze ? Colours::accent2 : Colours::accent);
    g.drawText (freeze ? "FROZEN  " + modeNames()[mode].toUpperCase() : modeNames()[mode].toUpperCase(), header,
                juce::Justification::centredRight);

    // Build echo list (time, amplitude, channel: 0 = both, 1 = L, 2 = R)
    struct Echo { float t, a; int ch; };
    std::vector<Echo> echoes;
    const float minA = 0.03f;
    auto addSeries = [&] (float T, int ch, float startA, bool alternate)
    {
        float a = startA;
        for (int n = 1; n <= 40 && a > minA; ++n)
        {
            echoes.push_back ({ T * (float) n, a, alternate ? (n % 2 ? 1 : 2) : ch });
            a *= freeze ? 1.0f : fb;
            if (freeze && n >= 12) break;
        }
    };

    if (mode == MultiTap)
    {
        const int taps = (int) get (ID::taps);
        const float decay = get (ID::tapDecay), spread = get (ID::tapSpread);
        float rep = 1.0f;
        for (int r2 = 0; r2 < 12 && rep > minA; ++r2)
        {
            for (int k = 0; k < taps; ++k)
            {
                float pos = (float) (k + 1) / (float) taps;
                if ((k & 1) == 0 && k < taps - 1) pos += spread * 0.5f / (float) taps;
                const float a = rep * std::pow (1.0f - 0.85f * decay, (float) k);
                if (a > minA) echoes.push_back ({ tL * ((float) r2 + pos), a, taps > 1 ? (k % 2 ? 2 : 1) : 0 });
            }
            rep *= freeze ? 1.0f : fb;
        }
    }
    else if (mode == PingPong) addSeries (tL, 0, 1.0f, true);
    else if (std::abs (tL - tR) > 0.5f) { addSeries (tL, 1, 1.0f, false); addSeries (tR, 2, 1.0f, false); }
    else addSeries (tL, 0, 1.0f, false);

    float span = 0.0f;
    for (auto& e : echoes) span = juce::jmax (span, e.t);
    span = juce::jmax (span * 1.08f, 250.0f);

    // Grid
    g.setColour (Colours::panelHi);
    const float step = span > 8000 ? 2000.0f : span > 3000 ? 1000.0f : span > 1200 ? 500.0f : span > 500 ? 100.0f : 50.0f;
    g.setFont (juce::Font (juce::FontOptions (10.0f)));
    for (float t = step; t < span; t += step)
    {
        const float x = plot.getX() + plot.getWidth() * t / span;
        g.setColour (Colours::panelHi);
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (Colours::dim);
        g.drawText (t >= 1000 ? juce::String (t / 1000.0f, 1) + "s" : juce::String ((int) t), (int) x + 2,
                    (int) plot.getBottom() - 12, 40, 12, juce::Justification::left);
    }
    const float baseY = plot.getBottom() - 14.0f;
    const float maxH = baseY - plot.getY();

    // Dry hit
    g.setColour (Colours::text);
    g.fillRoundedRectangle (plot.getX(), baseY - maxH, 3.0f, maxH, 1.5f);

    const bool smear = mode == Granular || mode == Diffused || get (ID::diffusion) > 0.3f;
    for (auto& e : echoes)
    {
        const float x = plot.getX() + plot.getWidth() * e.t / span;
        const float h = maxH * e.a * 0.92f;
        const auto col = e.ch == 2 ? Colours::accent2 : Colours::accent;
        g.setColour (col.withAlpha (0.35f + 0.65f * e.a));
        if (mode == Reverse)
        {
            juce::Path p;   // backwards swell
            const float w = juce::jmax (6.0f, plot.getWidth() * (tL / span) * 0.8f);
            p.startNewSubPath (x - w, baseY);
            p.lineTo (x, baseY - h);
            p.lineTo (x, baseY);
            p.closeSubPath();
            g.fillPath (p);
        }
        else if (smear)
        {
            g.fillRoundedRectangle (x - 5.0f, baseY - h, 10.0f, h, 4.0f);
            g.setColour (col.withAlpha (0.12f));
            g.fillRoundedRectangle (x - 14.0f, baseY - h * 0.7f, 28.0f, h * 0.7f, 8.0f);
        }
        else
        {
            const float bw = e.ch == 0 ? 4.0f : 3.0f;
            const float off = e.ch == 1 ? -2.0f : e.ch == 2 ? 2.0f : 0.0f;
            g.fillRoundedRectangle (x - bw * 0.5f + off, baseY - h, bw, h, 1.5f);
        }
    }

    // Meters: wet, out, LFO1, LFO2, env
    struct M { const char* name; float v; bool bip; };
    const M ms[] = { { "WET", proc.uiWetPeak.load(), false }, { "OUT", proc.uiOutPeak.load(), false },
                     { "L1", proc.uiLfo1.load(), true }, { "L2", proc.uiLfo2.load(), true }, { "ENV", proc.uiEnv.load(), false } };
    const float mw = meters.getWidth() / 5.0f;
    for (int i = 0; i < 5; ++i)
    {
        auto col = meters.withX (meters.getX() + i * mw).withWidth (mw).reduced (2.0f, 0.0f);
        auto lab = col.removeFromBottom (12.0f);
        g.setColour (Colours::dim);
        g.setFont (juce::Font (juce::FontOptions (9.0f)));
        g.drawFittedText (ms[i].name, lab.toNearestInt().expanded (3, 0), juce::Justification::centred, 1, 0.7f);
        g.setColour (Colours::panelHi);
        g.fillRoundedRectangle (col, 2.0f);
        const float v = ms[i].bip ? 0.5f + 0.5f * ms[i].v : juce::jlimit (0.0f, 1.0f, ms[i].v);
        g.setColour (i < 2 && ms[i].v > 0.98f ? juce::Colours::red : (i >= 2 ? Colours::accent2 : Colours::accent));
        g.fillRoundedRectangle (col.withTop (col.getBottom() - col.getHeight() * v), 2.0f);
    }
}

void Panel::paint (juce::Graphics& g)
{
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    g.setColour (Colours::accent.withAlpha (0.85f));
    g.setFont (juce::Font (juce::FontOptions (12.0f).withStyle ("Bold")));
    g.drawText (title, getLocalBounds().reduced (10, 6).removeFromTop (14), juce::Justification::left);
}

// ============================== Content ==============================
Content::Content (OmnidelayProcessor& p)
    : proc (p),
      freezeBtn (p, ID::freeze, "FREEZE"),
      modeStrip (p), display (p),
      syncBtn (p, ID::sync, "SYNC"), linkBtn (p, ID::link, "LINK L/R"),
      timeL (p, ID::timeL, "TIME L"), timeR (p, ID::timeR, "TIME R"), bpm (p, ID::bpm, "TEMPO"),
      divL (p, ID::divL), divR (p, ID::divR), timeMode (p, ID::timeMode),
      feedback (p, ID::feedback, "FEEDBACK"), crossfeed (p, ID::crossfeed, "CROSS"), mix (p, ID::mix, "MIX"),
      width (p, ID::width, "WIDTH"), inGain (p, ID::inputGain, "INPUT", true), outGain (p, ID::outputGain, "OUTPUT", true),
      duck (p, ID::duck, "DUCK"), duckRel (p, ID::duckRelease, "DUCK REL"),
      limiterBtn (p, ID::limiter, "LIMITER"),
      lowCut (p, ID::lowCut, "LOW CUT"), highCut (p, ID::highCut, "HIGH CUT"), tilt (p, ID::tilt, "TILT", true),
      filterFreq (p, ID::filterFreq, "FREQ"), filterRes (p, ID::filterRes, "RES"), drive (p, ID::drive, "DRIVE"),
      diffusion (p, ID::diffusion, "DIFFUSE"), filterType (p, ID::filterType),
      wow (p, ID::wow, "WOW"), flutter (p, ID::flutter, "FLUTTER"), age (p, ID::age, "AGE"),
      taps (p, ID::taps, "TAPS"), tapSpread (p, ID::tapSpread, "SWING"), tapDecay (p, ID::tapDecay, "DECAY"),
      tapPan (p, ID::tapPan, "PAN"), pitch (p, ID::pitch, "PITCH", true), shimmer (p, ID::shimmer, "SHIMMER"),
      grainSize (p, ID::grainSize, "SIZE"), grainDensity (p, ID::grainDensity, "DENSITY"), grainSpray (p, ID::grainSpray, "SPRAY"),
      bits (p, ID::bits, "BITS"), downsample (p, ID::downsample, "RATE DIV"),
      lfo1Shape (p, ID::lfo1Shape), lfo2Shape (p, ID::lfo2Shape), lfo1Div (p, ID::lfo1Div), lfo2Div (p, ID::lfo2Div),
      lfo1Sync (p, ID::lfo1Sync, "SYNC"), lfo2Sync (p, ID::lfo2Sync, "SYNC"),
      lfo1Rate (p, ID::lfo1Rate, "RATE"), lfo2Rate (p, ID::lfo2Rate, "RATE"),
      envAttack (p, ID::envAttack, "ATTACK"), envRelease (p, ID::envRelease, "RELEASE")
{
    for (auto* k : { &wow, &flutter, &age, &taps, &tapSpread, &tapDecay, &tapPan, &pitch, &shimmer,
                     &grainSize, &grainDensity, &grainSpray, &bits, &downsample })
        k->slider.getProperties().set ("accent2", true);

    // Top bar
    for (auto* c : std::initializer_list<juce::Component*> { &presetBox, &prevBtn, &nextBtn, &saveBtn, &aBtn, &bBtn,
                                                             &copyBtn, &tapBtn, &freezeBtn, &mainPageBtn, &modPageBtn,
                                                             &modeStrip, &display })
        addAndMakeVisible (c);

    freezeBtn.setColour (juce::TextButton::buttonOnColourId, Colours::accent2);
    presetBox.setTextWhenNothingSelected ("Init");
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id >= 1 && id < 1000) proc.loadFactoryPreset (id - 1);
        else if (id >= 1000)
        {
            const auto files = proc.getUserPresets();
            if (juce::isPositiveAndBelow (id - 1000, files.size())) proc.loadUserPreset (files[id - 1000]);
        }
    };
    auto step = [this] (int d)
    {
        const int n = (int) factoryPresets().size();
        proc.loadFactoryPreset ((proc.currentPreset + d + n) % n);
        presetBox.setSelectedId (proc.currentPreset + 1, juce::dontSendNotification);
    };
    prevBtn.onClick = [step] { step (-1); };
    nextBtn.onClick = [step] { step (1); };
    saveBtn.onClick = [this] { savePresetDialog(); };

    aBtn.setRadioGroupId (11); bBtn.setRadioGroupId (11);
    aBtn.setClickingTogglesState (true); bBtn.setClickingTogglesState (true);
    aBtn.setToggleState (proc.currentAB == 0, juce::dontSendNotification);
    bBtn.setToggleState (proc.currentAB == 1, juce::dontSendNotification);
    aBtn.onClick = [this] { if (aBtn.getToggleState()) proc.switchAB (0); };
    bBtn.onClick = [this] { if (bBtn.getToggleState()) proc.switchAB (1); };
    copyBtn.setTooltip ("Copy this setting to the other slot");
    copyBtn.onClick = [this] { proc.copyCurrentToOther(); };
    tapBtn.onClick = [this] { proc.tap(); };

    mainPageBtn.setRadioGroupId (12); modPageBtn.setRadioGroupId (12);
    mainPageBtn.setClickingTogglesState (true); modPageBtn.setClickingTogglesState (true);
    mainPageBtn.onClick = [this] { showPage (0); };
    modPageBtn.onClick = [this] { showPage (1); };

    // MAIN page
    mainPage = { &timePanel, &fbPanel, &filterPanel, &charPanel };
    for (auto* c : mainPage) addChildComponent (c);
    for (auto* c : std::initializer_list<juce::Component*> { &syncBtn, &linkBtn, &timeL, &timeR, &divL, &divR, &bpm, &timeMode })
        timePanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &feedback, &crossfeed, &mix, &width, &inGain, &outGain, &duck, &duckRel, &limiterBtn })
        fbPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &lowCut, &highCut, &tilt, &filterType, &filterFreq, &filterRes, &drive, &diffusion })
        filterPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &wow, &flutter, &age, &taps, &tapSpread, &tapDecay, &tapPan, &pitch,
                                                             &shimmer, &grainSize, &grainDensity, &grainSpray, &bits, &downsample, &charHint })
        charPanel.addChildComponent (c);
    charHint.setJustificationType (juce::Justification::centred);
    charHint.setColour (juce::Label::textColourId, Colours::dim);
    charHint.setFont (juce::Font (juce::FontOptions (13.0f)));

    // MOD page
    modPage = { &lfo1Panel, &lfo2Panel, &envPanel, &matrixPanel };
    for (auto* c : modPage) addChildComponent (c);
    for (auto* c : std::initializer_list<juce::Component*> { &lfo1Shape, &lfo1Sync, &lfo1Rate, &lfo1Div }) lfo1Panel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &lfo2Shape, &lfo2Sync, &lfo2Rate, &lfo2Div }) lfo2Panel.addAndMakeVisible (c);
    envPanel.addAndMakeVisible (envAttack);
    envPanel.addAndMakeVisible (envRelease);
    for (int i = 0; i < numModSlots; ++i)
    {
        modSrc.push_back (std::make_unique<Choice> (p, ID::modSrc (i)));
        modDst.push_back (std::make_unique<Choice> (p, ID::modDst (i)));
        auto k = std::make_unique<Knob> (p, ID::modAmt (i), "", true);
        k->slider.setSliderStyle (juce::Slider::LinearHorizontal);
        k->slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 18);
        matrixPanel.addAndMakeVisible (*modSrc.back());
        matrixPanel.addAndMakeVisible (*modDst.back());
        matrixPanel.addAndMakeVisible (*k);
        modAmt.push_back (std::move (k));
    }

    refreshPresetMenu();
    mainPageBtn.setToggleState (true, juce::dontSendNotification);
    showPage (0);
    setSize (W, H);
    startTimerHz (10);
}

Content::~Content() { stopTimer(); }

void Content::refreshPresetMenu()
{
    presetBox.clear (juce::dontSendNotification);
    presetBox.addSectionHeading ("Factory");
    const auto& fp = factoryPresets();
    for (int i = 0; i < (int) fp.size(); ++i) presetBox.addItem (fp[(size_t) i].name, i + 1);
    const auto user = proc.getUserPresets();
    if (! user.isEmpty())
    {
        presetBox.addSectionHeading ("Yours");
        for (int i = 0; i < user.size(); ++i) presetBox.addItem (user[i].getFileNameWithoutExtension(), 1000 + i);
    }
    presetBox.setText (proc.currentPresetName, juce::dontSendNotification);
}

void Content::savePresetDialog()
{
    saveWindow = std::make_unique<juce::AlertWindow> ("Save preset", "Name your preset:", juce::MessageBoxIconType::NoIcon);
    saveWindow->addTextEditor ("name", proc.currentPresetName);
    saveWindow->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    saveWindow->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int r)
    {
        if (r == 1 && saveWindow != nullptr)
        {
            const auto name = saveWindow->getTextEditorContents ("name").trim();
            if (name.isNotEmpty() && proc.saveUserPreset (name)) refreshPresetMenu();
        }
        saveWindow.reset();
    }), false);
}

void Content::showPage (int newPage)
{
    page = newPage;
    for (auto* c : mainPage) c->setVisible (page == 0);
    for (auto* c : modPage) c->setVisible (page == 1);
}

void Content::paint (juce::Graphics& g)
{
    g.fillAll (Colours::bg);
    g.setColour (Colours::accent);
    g.setFont (juce::Font (juce::FontOptions (22.0f).withStyle ("Bold")));
    g.drawText ("OMNI", 16, 12, 70, 26, juce::Justification::left);
    g.setColour (Colours::text);
    g.drawText ("DELAY", 72, 12, 90, 26, juce::Justification::left);
}

void Content::resized()
{
    // Top bar
    int x = 170;
    prevBtn.setBounds (x, 12, 28, 28);   x += 30;
    presetBox.setBounds (x, 12, 220, 28); x += 222;
    nextBtn.setBounds (x, 12, 28, 28);   x += 32;
    saveBtn.setBounds (x, 12, 54, 28);   x += 66;
    aBtn.setBounds (x, 12, 32, 28);      x += 34;
    bBtn.setBounds (x, 12, 32, 28);      x += 34;
    copyBtn.setBounds (x, 12, 46, 28);   x += 58;
    tapBtn.setBounds (x, 12, 56, 28);    x += 60;
    freezeBtn.setBounds (x, 12, 72, 28);
    modPageBtn.setBounds (W - 12 - 60, 12, 60, 28);
    mainPageBtn.setBounds (W - 12 - 124, 12, 62, 28);

    modeStrip.setBounds (10, 50, W - 20, 36);
    display.setBounds (12, 92, W - 24, 126);

    const int top = 226, h = H - top - 10;
    auto grid = [] (juce::Rectangle<int> area, int cols, int rows, int col, int row, int spanC = 1, int spanR = 1)
    {
        const int cw = area.getWidth() / cols, rh = area.getHeight() / rows;
        return juce::Rectangle<int> (area.getX() + col * cw, area.getY() + row * rh, cw * spanC, rh * spanR).reduced (3);
    };

    // MAIN page panels
    timePanel.setBounds (12, top, 214, h);
    fbPanel.setBounds (232, top, 300, h);
    filterPanel.setBounds (538, top, 228, h);
    charPanel.setBounds (772, top, W - 784, h);

    {
        auto a = timePanel.content();
        auto row = a.removeFromTop (30);
        syncBtn.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2));
        linkBtn.setBounds (row.reduced (2));
        a.removeFromTop (6);
        auto r2 = a.removeFromTop (a.getHeight() / 2);
        timeL.setBounds (grid (r2, 2, 1, 0, 0));
        timeR.setBounds (grid (r2, 2, 1, 1, 0));
        divL.setBounds (grid (r2, 2, 1, 0, 0).withSizeKeepingCentre (96, 28));
        divR.setBounds (grid (r2, 2, 1, 1, 0).withSizeKeepingCentre (96, 28));
        bpm.setBounds (grid (a, 2, 1, 0, 0));
        timeMode.setBounds (grid (a, 2, 1, 1, 0).withSizeKeepingCentre (96, 28));
    }
    {
        auto a = fbPanel.content();
        auto bottom = a.removeFromBottom (30);
        Knob* ks[] = { &feedback, &crossfeed, &mix, &width, &inGain, &outGain, &duck, &duckRel };
        for (int i = 0; i < 8; ++i) ks[i]->setBounds (grid (a, 4, 2, i % 4, i / 4));
        limiterBtn.setBounds (bottom.withSizeKeepingCentre (110, 26));
    }
    {
        auto a = filterPanel.content();
        lowCut.setBounds (grid (a, 3, 3, 0, 0));
        highCut.setBounds (grid (a, 3, 3, 1, 0));
        tilt.setBounds (grid (a, 3, 3, 2, 0));
        filterType.setBounds (grid (a, 3, 3, 0, 1).withSizeKeepingCentre (66, 26));
        filterFreq.setBounds (grid (a, 3, 3, 1, 1));
        filterRes.setBounds (grid (a, 3, 3, 2, 1));
        drive.setBounds (grid (a, 3, 3, 0, 2));
        diffusion.setBounds (grid (a, 3, 3, 1, 2));
    }
    layoutCharacter();

    // MOD page
    lfo1Panel.setBounds (12, top, 190, h);
    lfo2Panel.setBounds (208, top, 190, h);
    envPanel.setBounds (404, top, 130, h);
    matrixPanel.setBounds (540, top, W - 552, h);
    for (auto* pp : { &lfo1Panel, &lfo2Panel })
    {
        auto a = pp->content();
        const bool one = pp == &lfo1Panel;
        auto& shape = one ? lfo1Shape : lfo2Shape;
        auto& sync = one ? lfo1Sync : lfo2Sync;
        auto& rate = one ? lfo1Rate : lfo2Rate;
        auto& div = one ? lfo1Div : lfo2Div;
        shape.setBounds (a.removeFromTop (30).reduced (2));
        a.removeFromTop (6);
        sync.setBounds (a.removeFromTop (30).reduced (2));
        a.removeFromTop (10);
        auto knobArea = a.removeFromTop (130);
        rate.setBounds (knobArea.withSizeKeepingCentre (110, 120));
        div.setBounds (knobArea.withSizeKeepingCentre (130, 28));
    }
    {
        auto a = envPanel.content();
        envAttack.setBounds (a.removeFromTop (a.getHeight() / 2).reduced (6));
        envRelease.setBounds (a.reduced (6));
    }
    {
        auto a = matrixPanel.content();
        a.removeFromTop (18);
        const int rh = a.getHeight() / numModSlots;
        for (int i = 0; i < numModSlots; ++i)
        {
            auto row = a.removeFromTop (rh).reduced (2, 6);
            modSrc[(size_t) i]->setBounds (row.removeFromLeft (100));
            row.removeFromLeft (6);
            modDst[(size_t) i]->setBounds (row.removeFromLeft (120));
            row.removeFromLeft (6);
            modAmt[(size_t) i]->setBounds (row.withTrimmedTop (-12));
        }
    }
}

void Content::layoutCharacter()
{
    const int mode = (int) proc.apvts.getRawParameterValue (ID::mode)->load();
    std::vector<Knob*> show;
    juce::String hint;
    switch (mode)
    {
        case Tape:      show = { &wow, &flutter, &age }; break;
        case Analog:    show = { &wow, &age }; break;
        case MultiTap:  show = { &taps, &tapSpread, &tapDecay, &tapPan }; break;
        case Pitch:     show = { &pitch, &shimmer }; break;
        case Granular:  show = { &grainSize, &grainDensity, &grainSpray, &pitch, &shimmer }; break;
        case LoFi:      show = { &bits, &downsample }; break;
        case Digital:   hint = "Clean, transparent repeats."; break;
        case PingPong:  hint = "Echoes bounce left and right.\nCross keeps some input on the right."; break;
        case Dual:      hint = "Turn off LINK L/R to set\nseparate left and right times.\nCross blends the two loops."; break;
        case Reverse:   hint = "Each repeat plays backwards.\nLonger times = longer swells."; break;
        case Diffused:  hint = "Echoes smear into a wash.\nDIFFUSE adds even more."; break;
        case FilterDelay: hint = "A resonant filter in the loop.\nPick a type, sweep FREQ,\nDRIVE pushes it.\nTry LFO 1 > Filter Freq."; break;
        case Slapback:  hint = "Short slap (max 400 ms).\nWIDTH sets the Haas offset\non the right (0-24 ms)."; break;
        default: break;
    }
    for (auto* k : { &wow, &flutter, &age, &taps, &tapSpread, &tapDecay, &tapPan, &pitch, &shimmer,
                     &grainSize, &grainDensity, &grainSpray, &bits, &downsample })
        k->setVisible (false);
    shimmer.label.setText (mode == Granular ? "PITCHED" : "SHIMMER", juce::dontSendNotification);
    wow.label.setText (mode == Analog ? "MOD" : "WOW", juce::dontSendNotification);

    auto a = charPanel.content();
    for (size_t i = 0; i < show.size(); ++i)
    {
        const int col = (int) (i % 2), row = (int) (i / 2);
        const int cw = a.getWidth() / 2, rh = a.getHeight() / 3;
        show[i]->setBounds (juce::Rectangle<int> (a.getX() + col * cw, a.getY() + row * rh, cw, rh).reduced (3));
        show[i]->setVisible (true);
    }
    charHint.setText (hint, juce::dontSendNotification);
    charHint.setBounds (a);
    charHint.setVisible (show.empty());
}

void Content::timerCallback()
{
    auto get = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    const bool sync = get (ID::sync) > 0.5f;
    const bool link = get (ID::link) > 0.5f;
    timeL.setVisible (! sync); timeR.setVisible (! sync);
    divL.setVisible (sync);    divR.setVisible (sync);
    timeR.setEnabled (! link); divR.setEnabled (! link);
    bpm.setEnabled (sync && proc.uiHostBpm.load() <= 0.0f);

    lfo1Rate.setVisible (get (ID::lfo1Sync) < 0.5f); lfo1Div.setVisible (get (ID::lfo1Sync) > 0.5f);
    lfo2Rate.setVisible (get (ID::lfo2Sync) < 0.5f); lfo2Div.setVisible (get (ID::lfo2Sync) > 0.5f);

    const int mode = (int) get (ID::mode);
    if (mode != lastMode) { lastMode = mode; layoutCharacter(); }

    const bool learning = proc.learnIndex.load() >= 0;
    saveBtn.setButtonText (learning ? "MIDI.." : "Save");

    if (presetBox.getText() != proc.currentPresetName && ! presetBox.isPopupActive())
        presetBox.setText (proc.currentPresetName, juce::dontSendNotification);
}

// ============================== Editor ==============================
OmnidelayEditor::OmnidelayEditor (OmnidelayProcessor& p)
    : AudioProcessorEditor (p), content (p)
{
    setLookAndFeel (&lnf);
    content.setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (Content::W / 2, Content::H / 2, Content::W * 2, Content::H * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) Content::W / Content::H);
    setSize (Content::W, Content::H);
}

OmnidelayEditor::~OmnidelayEditor()
{
    content.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void OmnidelayEditor::resized()
{
    const float scale = juce::jmin ((float) getWidth() / Content::W, (float) getHeight() / Content::H);
    content.setBounds (0, 0, Content::W, Content::H);
    const float ox = ((float) getWidth() - Content::W * scale) * 0.5f;
    const float oy = ((float) getHeight() - Content::H * scale) * 0.5f;
    content.setTransform (juce::AffineTransform::scale (scale).translated (ox, oy));
}
