#include "PluginEditor.h"

using namespace ov;
using namespace ov::ui;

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
    const auto col = (s.getProperties()["accent2"] ? Colours::accent2 : Colours::accent).withAlpha (enabled ? 1.0f : 0.3f);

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
    if (! b.isEnabled()) c = c.withAlpha (0.4f);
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

Knob::Knob (OmniverbProcessor& p, const juce::String& paramID, const juce::String& title, bool bipolar)
    : slider (p, paramID)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 16);
    slider.getProperties().set ("bipolar", bipolar);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, paramID, slider);
    if (auto* prm = p.apvts.getParameter (paramID))
        slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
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

Toggle::Toggle (OmniverbProcessor& p, const juce::String& paramID, const juce::String& title)
    : juce::TextButton (title)
{
    setClickingTogglesState (true);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, paramID, *this);
}

Choice::Choice (OmniverbProcessor& p, const juce::String& paramID)
{
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (paramID)))
        addItemList (c->choices, 1);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, paramID, *this);
}

static float rawValue (OmniverbProcessor& p, const juce::String& id) { return p.apvts.getRawParameterValue (id)->load(); }

static void setParam (OmniverbProcessor& p, const juce::String& id, float v)
{
    if (auto* prm = p.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (v));
        prm->endChangeGesture();
    }
}

// ============================== Algorithm grid ==============================
AlgoGrid::AlgoGrid (OmniverbProcessor& p) : proc (p) { startTimerHz (15); }

void AlgoGrid::timerCallback()
{
    const int a = (int) rawValue (proc, ID::slot (0, ID::algo));
    const int b = (int) rawValue (proc, ID::slot (1, ID::algo));
    const int r = (int) rawValue (proc, ID::routing);
    if (a != shown[0] || b != shown[1] || r != shownRouting || editSlot != shownEdit)
    {
        shown[0] = a; shown[1] = b; shownRouting = r; shownEdit = editSlot;
        repaint();
    }
}

void AlgoGrid::paint (juce::Graphics& g)
{
    const auto& names = algoShortNames();
    const int cols = 9, rows = 2;
    const float cw = (float) getWidth() / (float) cols, ch = (float) getHeight() / (float) rows;
    const int other = 1 - editSlot;
    const bool otherActive = shownRouting != RouteA;
    for (int i = 0; i < names.size(); ++i)
    {
        auto r = juce::Rectangle<float> ((float) (i % cols) * cw, (float) (i / cols) * ch, cw, ch).reduced (2.0f);
        const bool on = i == shown[editSlot];
        g.setColour (on ? Colours::slot (editSlot) : Colours::panelHi);
        g.fillRoundedRectangle (r, 5.0f);
        if (otherActive && i == shown[other])
        {
            g.setColour (Colours::slot (other));
            g.drawRoundedRectangle (r.reduced (1.0f), 5.0f, 2.0f);
        }
        g.setColour (on ? Colours::bg : Colours::text);
        g.setFont (juce::Font (juce::FontOptions (12.0f).withStyle ("Bold")));
        g.drawFittedText (names[i], r.toNearestInt().reduced (2, 0), juce::Justification::centred, 1, 0.8f);
    }
}

void AlgoGrid::mouseDown (const juce::MouseEvent& e)
{
    const int cols = 9;
    const int c = juce::jlimit (0, cols - 1, (int) (e.position.x / ((float) getWidth() / (float) cols)));
    const int r = juce::jlimit (0, 1, (int) (e.position.y / ((float) getHeight() / 2.0f)));
    const int i = r * cols + c;
    if (i < NumAlgos) setParam (proc, ID::slot (editSlot, ID::algo), (float) i);
}

// ============================== Decay display ==============================
DecayDisplay::DecayDisplay (OmniverbProcessor& p) : proc (p) { startTimerHz (30); }

static float slotTailSeconds (OmniverbProcessor& p, int s, bool freeze)
{
    auto get = [&] (const char* n) { return rawValue (p, ID::slot (s, n)); };
    const int a = (int) get (ID::algo);
    const float decay = get (ID::decay), size = get (ID::size), chr = get (ID::chr);
    if (freeze && algoSupportsFreeze (a)) return 6.0f;
    switch (a)
    {
        case Nonlinear: case Reverse: return juce::jlimit (0.05f, 1.2f, decay) * (0.5f + size);
        case EarlyRef:  return 0.12f * (0.5f + size);
        case Gated:     return 0.03f + 0.7f * chr + 0.15f;
        case Infinite:  return 15.0f + 45.0f * chr;
        case Ambience:  return juce::jmin (decay, 2.0f);
        default:        return decay;
    }
}

void DecayDisplay::drawShape (juce::Graphics& g, juce::Rectangle<float> plot, int s, float span)
{
    auto get = [&] (const char* n) { return rawValue (proc, ID::slot (s, n)); };
    const int a = (int) get (ID::algo);
    const float pre = proc.uiPreMs[s] * 0.001f;
    const float decay = get (ID::decay), size = get (ID::size), chr = get (ID::chr), early = get (ID::early);
    const bool freeze = rawValue (proc, ID::freeze) > 0.5f && algoSupportsFreeze (a);
    const float tail = slotTailSeconds (proc, s, rawValue (proc, ID::freeze) > 0.5f);
    const auto col = Colours::slot (s);

    auto X = [&] (float t) { return plot.getX() + plot.getWidth() * juce::jlimit (0.0f, 1.0f, t / span); };
    auto Y = [&] (float db) { return plot.getY() + plot.getHeight() * juce::jlimit (0.0f, 1.0f, -db / 60.0f); };

    // envelope in dB at time t after the pre-delay
    auto env = [&] (float t) -> float
    {
        switch (a)
        {
            case Nonlinear:
            {
                if (t > tail) return -60.0f;
                const float x = t / tail;
                const float dec = std::pow (1.0f - x, 2.0f), flat = x < 0.85f ? 1.0f : (1.0f - x) / 0.15f, rise = std::pow (x, 1.5f);
                const float e = chr < 0.5f ? dec + (flat - dec) * chr * 2.0f : flat + (rise - flat) * (chr - 0.5f) * 2.0f;
                return juce::Decibels::gainToDecibels (juce::jmax (0.001f, e), -60.0f);
            }
            case Reverse:
                if (t > tail) return -60.0f;
                return juce::Decibels::gainToDecibels (juce::jmax (0.001f, std::pow (t / tail, 0.4f + 3.0f * chr)), -60.0f);
            case EarlyRef: return -60.0f;
            case Gated:    return t < tail - 0.12f ? -60.0f * t / juce::jmax (0.1f, decay) : -60.0f;
            case Bloom:
            {
                const float att = 0.15f + 0.45f * chr;
                const float late = freeze ? 0.0f : -60.0f * t / juce::jmax (0.1f, decay);
                return juce::jmin (late, t < att ? -30.0f * (1.0f - t / att) : 0.0f);
            }
            default:
                return freeze ? 0.0f : -60.0f * t / juce::jmax (0.05f, tail);
        }
    };

    // pre-delay marker
    g.setColour (col.withAlpha (0.5f));
    const float px = X (pre);
    for (float yy = plot.getY(); yy < plot.getBottom(); yy += 6.0f) g.drawVerticalLine ((int) px, yy, yy + 3.0f);

    juce::Path path;
    const float lateScale = algoUsesEarly (a) ? 1.0f - 0.55f * early : 1.0f;
    const float lateDb = juce::Decibels::gainToDecibels (juce::jmax (0.01f, lateScale), -60.0f);
    path.startNewSubPath (px, plot.getBottom());
    const int steps = 160;
    for (int i = 0; i <= steps; ++i)
    {
        const float t = (span - pre) * (float) i / (float) steps;
        path.lineTo (X (pre + t), Y (env (t) + lateDb));
    }
    path.lineTo (plot.getRight(), plot.getBottom());
    path.closeSubPath();
    g.setColour (col.withAlpha (0.16f));
    g.fillPath (path);
    g.setColour (col);
    g.strokePath (path, juce::PathStrokeType (1.6f));

    // early reflection spikes
    if (algoShape (a).usesEarly && (early > 0.02f || a == EarlyRef))
    {
        const float erScale = algoShape (a).erScale * (0.5f + size);
        const int n = a == EarlyRef ? 4 + (int) (chr * 20.0f) : 16;
        const float gain = a == EarlyRef ? 1.0f : early * 1.6f;
        for (int k = 0; k < n; ++k)
        {
            const float x = ((float) k + 0.5f) / 24.0f;
            const float t = (3.0f + 92.0f * x * x * (0.8f + 0.2f * x)) * 0.001f * erScale;
            const float db = juce::Decibels::gainToDecibels (gain * std::pow (1.0f - 0.85f * x, 1.5f), -60.0f);
            g.setColour (col.withAlpha (0.9f));
            g.drawLine (X (pre + t), plot.getBottom(), X (pre + t), Y (db), 1.6f);
        }
    }
}

void DecayDisplay::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (r, 8.0f);

    auto meters = r.removeFromRight (130.0f).reduced (10.0f, 12.0f);
    auto live = r.removeFromRight (230.0f).reduced (8.0f, 12.0f);
    auto plot = r.reduced (14.0f, 12.0f);
    auto header = plot.removeFromTop (18.0f);
    plot.removeFromTop (4.0f);
    plot.removeFromBottom (12.0f);

    const int routing = (int) rawValue (proc, ID::routing);
    const bool freeze = rawValue (proc, ID::freeze) > 0.5f;
    const int active = routing == RouteA ? 1 : 2;

    // header
    juce::String info;
    for (int s = 0; s < active; ++s)
    {
        const int a = (int) rawValue (proc, ID::slot (s, ID::algo));
        const float d = slotTailSeconds (proc, s, freeze);
        info << (s == 0 ? "A " : "    B ") << algoNames()[a].toUpperCase() << "  "
             << (d >= 59.5f ? juce::String ("inf") : juce::String (d, d < 10 ? 2 : 1) + " s");
    }
    g.setFont (juce::Font (juce::FontOptions (14.0f).withStyle ("Bold")));
    g.setColour (Colours::text);
    g.drawText (info, header, juce::Justification::centredLeft);
    if (freeze)
    {
        g.setColour (Colours::warm);
        g.drawText ("FROZEN", header, juce::Justification::centredRight);
    }

    // span
    float span = 0.25f;
    for (int s = 0; s < active; ++s)
        span = juce::jmax (span, proc.uiPreMs[s] * 0.001f + juce::jmin (12.0f, slotTailSeconds (proc, s, freeze)) * 1.08f);
    span = juce::jmin (span, 12.0f);

    // grid
    g.setFont (juce::Font (juce::FontOptions (10.0f)));
    for (int db = -12; db >= -48; db -= 12)
    {
        const float y = plot.getY() + plot.getHeight() * (float) -db / 60.0f;
        g.setColour (Colours::panelHi);
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
    }
    const float step = span > 8 ? 2.0f : span > 3 ? 1.0f : span > 1.2f ? 0.5f : span > 0.5f ? 0.1f : 0.05f;
    for (float t = step; t < span; t += step)
    {
        const float x = plot.getX() + plot.getWidth() * t / span;
        g.setColour (Colours::panelHi);
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (Colours::dim);
        g.drawText (t >= 1.0f ? juce::String (t, 1) + "s" : juce::String ((int) std::round (t * 1000)) + "ms",
                    (int) x + 2, (int) plot.getBottom(), 44, 12, juce::Justification::left);
    }
    for (int s = active - 1; s >= 0; --s) drawShape (g, plot, s, span);

    // live wet level
    g.setColour (Colours::bg.withAlpha (0.5f));
    g.fillRoundedRectangle (live, 6.0f);
    g.setColour (Colours::dim);
    g.drawText ("LIVE", live.reduced (6.0f, 3.0f), juce::Justification::topLeft);
    auto lp = live.reduced (6.0f, 6.0f).withTrimmedTop (12.0f);
    const int count = OmniverbProcessor::historySize;
    juce::Path lv;
    lv.startNewSubPath (lp.getRight(), lp.getBottom());
    for (int i = 0; i < count; ++i)
    {
        const float db = juce::Decibels::gainToDecibels (proc.getHistory (i), -60.0f);
        const float x = lp.getRight() - lp.getWidth() * (float) i / (float) (count - 1);
        lv.lineTo (x, lp.getY() + lp.getHeight() * juce::jlimit (0.0f, 1.0f, -db / 60.0f));
    }
    lv.lineTo (lp.getX(), lp.getBottom());
    lv.closeSubPath();
    g.setColour ((freeze ? Colours::warm : Colours::accent).withAlpha (0.35f));
    g.fillPath (lv);
    g.setColour (freeze ? Colours::warm : Colours::accent);
    g.strokePath (lv, juce::PathStrokeType (1.2f));

    // meters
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
    g.setColour (titleColour.withAlpha (0.9f));
    g.setFont (juce::Font (juce::FontOptions (12.0f).withStyle ("Bold")));
    g.drawText (title, getLocalBounds().reduced (10, 6).removeFromTop (14), juce::Justification::left);
}

// ============================== Slot controls ==============================
SlotControls::SlotControls (OmniverbProcessor& p, int s)
    : Panel (s == 0 ? "SLOT A" : "SLOT B"), proc (p), slot (s),
      pre (p, ID::slot (s, ID::pre), "PRE-DELAY"), size (p, ID::slot (s, ID::size), "SIZE"),
      decay (p, ID::slot (s, ID::decay), "DECAY"), damp (p, ID::slot (s, ID::damp), "DAMPING"),
      diff (p, ID::slot (s, ID::diff), "DIFFUSION"), early (p, ID::slot (s, ID::early), "EARLY/LATE"),
      modDepth (p, ID::slot (s, ID::modDepth), "MOD DEPTH"), modRate (p, ID::slot (s, ID::modRate), "MOD RATE"),
      chr (p, ID::slot (s, ID::chr), "CHARACTER"), level (p, ID::slot (s, ID::level), "LEVEL"),
      preSync (p, ID::slot (s, ID::preSync), "SYNC PRE"), preDiv (p, ID::slot (s, ID::preDiv))
{
    titleColour = Colours::slot (s);
    for (auto* k : { &pre, &size, &decay, &damp, &diff, &early, &modDepth, &modRate, &chr, &level })
    {
        k->setColour2 (s == 1);
        addAndMakeVisible (k);
    }
    chr.label.setColour (juce::Label::textColourId, Colours::slot (s));
    preSync.setColour (juce::TextButton::buttonOnColourId, Colours::slot (s));
    for (auto* c : std::initializer_list<juce::Component*> { &preSync, &preDiv, &loadIr, &clearIr, &irName })
        addAndMakeVisible (c);
    irName.setColour (juce::Label::textColourId, Colours::text);
    irName.setFont (juce::Font (juce::FontOptions (12.0f)));
    offHint.setText ("Slot B is off.\nPick  A > B  or  A + B  in ROUTING to use it.", juce::dontSendNotification);
    offHint.setJustificationType (juce::Justification::centred);
    offHint.setColour (juce::Label::textColourId, Colours::text);
    offHint.setColour (juce::Label::backgroundColourId, Colours::panel.withAlpha (0.85f));
    offHint.setFont (juce::Font (juce::FontOptions (15.0f).withStyle ("Bold")));
    offHint.setInterceptsMouseClicks (false, false);
    addChildComponent (offHint);

    loadIr.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load an impulse response", proc.getImpulseFolder(), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            auto url = fc.getURLResult();
            if (url.isEmpty()) return;
            juce::File file = url.isLocalFile() ? url.getLocalFile() : juce::File();
           #if JUCE_IOS
            // Copy into the app's own Impulses folder so it is still there next time.
            if (auto in = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)))
            {
                auto dest = proc.getImpulseFolder().getChildFile (url.getFileName());
                dest.deleteFile();
                juce::FileOutputStream out (dest);
                if (out.openedOk()) { out.writeFromInputStream (*in, -1); out.flush(); file = dest; }
            }
           #endif
            if (file.existsAsFile()) proc.loadImpulseFile (slot, file);
        });
    };
    clearIr.onClick = [this] { proc.clearImpulseFile (slot); };
    startTimerHz (10);
}

void SlotControls::resized()
{
    auto a = content();
    auto bottom = a.removeFromBottom (34);
    const int cw = a.getWidth() / 5, rh = a.getHeight() / 2;
    Knob* ks[] = { &pre, &size, &decay, &damp, &diff, &early, &modDepth, &modRate, &chr, &level };
    for (int i = 0; i < 10; ++i)
        ks[i]->setBounds (juce::Rectangle<int> (a.getX() + (i % 5) * cw, a.getY() + (i / 5) * rh, cw, rh).reduced (3));
    preDiv.setBounds (pre.getBounds().withSizeKeepingCentre (cw - 8, 28));

    preSync.setBounds (bottom.removeFromLeft (92).reduced (2));
    bottom.removeFromLeft (8);
    loadIr.setBounds (bottom.removeFromLeft (84).reduced (2));
    clearIr.setBounds (bottom.removeFromLeft (84).reduced (2));
    irName.setBounds (bottom.reduced (6, 2));
    offHint.setBounds (getLocalBounds());
}

void SlotControls::paintOverChildren (juce::Graphics&) {}

void SlotControls::timerCallback()
{
    const int a = (int) rawValue (proc, ID::slot (slot, ID::algo));
    const bool sync = rawValue (proc, ID::slot (slot, ID::preSync)) > 0.5f;
    pre.setVisible (! sync);
    preDiv.setVisible (sync);

    if (a != lastAlgo)
    {
        lastAlgo = a;
        title = juce::String (slot == 0 ? "SLOT A" : "SLOT B") + "  -  " + algoNames()[a].toUpperCase();
        chr.label.setText (characterName (a), juce::dontSendNotification);
        const bool conv = a == Convolution;
        const bool taps = a == Nonlinear || a == Reverse;
        early.setEnabled (algoUsesEarly (a));
        diff.setEnabled (! (a == Spring || conv || a == EarlyRef));
        damp.setEnabled (! taps);
        modDepth.setEnabled (! (taps || conv || a == Spring || a == EarlyRef));
        modRate.setEnabled (modDepth.isEnabled());
        decay.setEnabled (a != EarlyRef && a != Infinite);
        decay.label.setText (taps ? "LENGTH" : "DECAY", juce::dontSendNotification);
        size.label.setText (conv ? "STRETCH" : "SIZE", juce::dontSendNotification);
        loadIr.setVisible (conv);
        clearIr.setVisible (conv);
        irName.setVisible (conv);
        repaint();
    }
    if (a == Convolution) irName.setText (proc.getImpulseName (slot), juce::dontSendNotification);
    offHint.setVisible (slot == 1 && (int) rawValue (proc, ID::routing) == RouteA);
}

// ============================== Content ==============================
Content::Content (OmniverbProcessor& p)
    : proc (p),
      freezeBtn (p, ID::freeze, "FREEZE"),
      algoGrid (p), display (p),
      slotA (p, 0), slotB (p, 1),
      routing (p, ID::routing),
      blend (p, ID::blend, "A/B BLEND", true), mix (p, ID::mix, "MIX"), width (p, ID::width, "WIDTH"),
      inGain (p, ID::inputGain, "INPUT", true), outGain (p, ID::outputGain, "OUTPUT", true),
      preLowCut (p, ID::preLowCut, "LOW CUT"), preHighCut (p, ID::preHighCut, "HIGH CUT"),
      postLowCut (p, ID::postLowCut, "LOW CUT"), postHighCut (p, ID::postHighCut, "HIGH CUT"),
      bass (p, ID::bass, "BASS", true), treble (p, ID::treble, "TREBLE", true),
      duck (p, ID::duck, "DUCK"), duckRel (p, ID::duckRelease, "DUCK REL"), gate (p, ID::gate, "GATE"),
      gateHold (p, ID::gateHold, "GATE HOLD"), drive (p, ID::drive, "SATURATE"), shimmerPitch (p, ID::shimmerPitch, "SHIMMER", true),
      lfo1Shape (p, ID::lfo1Shape), lfo2Shape (p, ID::lfo2Shape), lfo1Div (p, ID::lfo1Div), lfo2Div (p, ID::lfo2Div),
      lfo1Sync (p, ID::lfo1Sync, "SYNC"), lfo2Sync (p, ID::lfo2Sync, "SYNC"),
      lfo1Rate (p, ID::lfo1Rate, "RATE"), lfo2Rate (p, ID::lfo2Rate, "RATE"),
      envAttack (p, ID::envAttack, "ATTACK"), envRelease (p, ID::envRelease, "RELEASE")
{
    for (auto* c : std::initializer_list<juce::Component*> { &presetBox, &prevBtn, &nextBtn, &saveBtn, &aBtn, &bBtn,
                                                             &copyBtn, &freezeBtn, &mainPageBtn, &modPageBtn,
                                                             &slotABtn, &slotBBtn, &algoGrid, &display })
        addAndMakeVisible (c);

    freezeBtn.setColour (juce::TextButton::buttonOnColourId, Colours::warm);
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
    copyBtn.setTooltip ("Copy this setting to the other A/B memory");
    copyBtn.onClick = [this] { proc.copyCurrentToOther(); };

    mainPageBtn.setRadioGroupId (12); modPageBtn.setRadioGroupId (12);
    mainPageBtn.setClickingTogglesState (true); modPageBtn.setClickingTogglesState (true);
    mainPageBtn.onClick = [this] { showPage (0); };
    modPageBtn.onClick = [this] { showPage (1); };

    slotABtn.setRadioGroupId (13); slotBBtn.setRadioGroupId (13);
    slotABtn.setClickingTogglesState (true); slotBBtn.setClickingTogglesState (true);
    slotABtn.setColour (juce::TextButton::buttonOnColourId, Colours::accent);
    slotBBtn.setColour (juce::TextButton::buttonOnColourId, Colours::accent2);
    slotABtn.onClick = [this] { showSlot (0); };
    slotBBtn.onClick = [this] { showSlot (1); };

    // MAIN page
    mainPage = { &slotA, &slotB, &routePanel, &eqPanel, &dynPanel };
    for (auto* c : mainPage) addChildComponent (c);
    for (auto* c : std::initializer_list<juce::Component*> { &routing, &blend, &mix, &width, &inGain, &outGain })
        routePanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &preLowCut, &postLowCut, &preHighCut, &postHighCut, &bass, &treble })
        eqPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &duck, &duckRel, &gate, &gateHold, &drive, &shimmerPitch })
        dynPanel.addAndMakeVisible (c);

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
    slotABtn.setToggleState (true, juce::dontSendNotification);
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

void Content::showSlot (int s)
{
    editSlot = s;
    algoGrid.editSlot = s;
    showPage (page);
}

void Content::showPage (int newPage)
{
    page = newPage;
    for (auto* c : mainPage) c->setVisible (page == 0);
    for (auto* c : modPage) c->setVisible (page == 1);
    slotA.setVisible (page == 0 && editSlot == 0);
    slotB.setVisible (page == 0 && editSlot == 1);
}

void Content::paint (juce::Graphics& g)
{
    g.fillAll (Colours::bg);
    g.setColour (Colours::accent);
    g.setFont (juce::Font (juce::FontOptions (22.0f).withStyle ("Bold")));
    g.drawText ("OMNI", 16, 12, 70, 26, juce::Justification::left);
    g.setColour (Colours::text);
    g.drawText ("VERB", 72, 12, 90, 26, juce::Justification::left);
}

void Content::resized()
{
    int x = 160;
    prevBtn.setBounds (x, 12, 28, 28);   x += 30;
    presetBox.setBounds (x, 12, 230, 28); x += 232;
    nextBtn.setBounds (x, 12, 28, 28);   x += 32;
    saveBtn.setBounds (x, 12, 54, 28);   x += 66;
    aBtn.setBounds (x, 12, 32, 28);      x += 34;
    bBtn.setBounds (x, 12, 32, 28);      x += 34;
    copyBtn.setBounds (x, 12, 46, 28);   x += 58;
    freezeBtn.setBounds (x, 12, 80, 28);
    modPageBtn.setBounds (W - 12 - 60, 12, 60, 28);
    mainPageBtn.setBounds (W - 12 - 124, 12, 62, 28);

    slotABtn.setBounds (12, 50, 92, 33);
    slotBBtn.setBounds (12, 86, 92, 33);
    algoGrid.setBounds (110, 50, W - 122, 70);
    display.setBounds (12, 128, W - 24, 124);

    const int top = 260, h = H - top - 10;
    auto grid = [] (juce::Rectangle<int> area, int cols, int rows, int col, int row)
    {
        const int cw = area.getWidth() / cols, rh = area.getHeight() / rows;
        return juce::Rectangle<int> (area.getX() + col * cw, area.getY() + row * rh, cw, rh).reduced (3);
    };

    slotA.setBounds (12, top, 452, h);
    slotB.setBounds (12, top, 452, h);
    routePanel.setBounds (470, top, 170, h);
    eqPanel.setBounds (646, top, 170, h);
    dynPanel.setBounds (822, top, W - 834, h);
    {
        auto a = routePanel.content();
        routing.setBounds (a.removeFromTop (30).reduced (2));
        a.removeFromTop (4);
        Knob* ks[] = { &blend, &mix, &width, &inGain, &outGain };
        blend.setBounds (grid (a, 2, 3, 0, 0));
        mix.setBounds (grid (a, 2, 3, 1, 0));
        width.setBounds (grid (a, 2, 3, 0, 1));
        inGain.setBounds (grid (a, 2, 3, 0, 2));
        outGain.setBounds (grid (a, 2, 3, 1, 2));
        juce::ignoreUnused (ks);
    }
    {
        auto a = eqPanel.content();
        Knob* ks[] = { &preLowCut, &postLowCut, &preHighCut, &postHighCut, &bass, &treble };
        for (int i = 0; i < 6; ++i) ks[i]->setBounds (grid (a, 2, 3, i % 2, i / 2));
    }
    {
        auto a = dynPanel.content();
        Knob* ks[] = { &duck, &duckRel, &gate, &gateHold, &drive, &shimmerPitch };
        for (int i = 0; i < 6; ++i) ks[i]->setBounds (grid (a, 2, 3, i % 2, i / 2));
    }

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
            modDst[(size_t) i]->setBounds (row.removeFromLeft (140));
            row.removeFromLeft (6);
            modAmt[(size_t) i]->setBounds (row.withTrimmedTop (-12));
        }
    }
}

void Content::timerCallback()
{
    auto get = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    lfo1Rate.setVisible (get (ID::lfo1Sync) < 0.5f); lfo1Div.setVisible (get (ID::lfo1Sync) > 0.5f);
    lfo2Rate.setVisible (get (ID::lfo2Sync) < 0.5f); lfo2Div.setVisible (get (ID::lfo2Sync) > 0.5f);
    blend.setEnabled ((int) get (ID::routing) != RouteA);

    const bool learning = proc.learnIndex.load() >= 0;
    saveBtn.setButtonText (learning ? "MIDI.." : "Save");

    if (presetBox.getText() != proc.currentPresetName && ! presetBox.isPopupActive())
        presetBox.setText (proc.currentPresetName, juce::dontSendNotification);
}

// ============================== Editor ==============================
OmniverbEditor::OmniverbEditor (OmniverbProcessor& p)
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

OmniverbEditor::~OmniverbEditor()
{
    content.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void OmniverbEditor::resized()
{
    const float scale = juce::jmin ((float) getWidth() / Content::W, (float) getHeight() / Content::H);
    content.setBounds (0, 0, Content::W, Content::H);
    const float ox = ((float) getWidth() - Content::W * scale) * 0.5f;
    const float oy = ((float) getHeight() - Content::H * scale) * 0.5f;
    content.setTransform (juce::AffineTransform::scale (scale).translated (ox, oy));
}
