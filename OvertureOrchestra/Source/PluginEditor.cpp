#include "PluginEditor.h"

using namespace oo;

const juce::Colour OrchestraLook::bg { 0xff12141b }, OrchestraLook::panel { 0xff1b1e28 },
    OrchestraLook::gold { 0xffd8b45a }, OrchestraLook::ink { 0xffeee8da }, OrchestraLook::dim { 0xff8c8a86 };

OrchestraLook::OrchestraLook()
{
    setColour (juce::ComboBox::backgroundColourId, panel.brighter (0.08f));
    setColour (juce::ComboBox::textColourId, ink);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::arrowColourId, gold);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, gold.withAlpha (0.85f));
    setColour (juce::PopupMenu::highlightedTextColourId, bg);
    setColour (juce::TextButton::textColourOffId, ink);
    setColour (juce::TextButton::textColourOnId, bg);
    setColour (juce::Label::textColourId, ink);
    setColour (juce::ScrollBar::thumbColourId, gold.withAlpha (0.4f));
}

void OrchestraLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                      juce::Slider::SliderStyle, juce::Slider& s)
{
    const float cy = (float) y + (float) h * 0.5f, th = juce::jmax (3.0f, (float) h * 0.16f);
    g.setColour (panel.brighter (0.25f));
    g.fillRoundedRectangle ((float) x, cy - th * 0.5f, (float) w, th, th * 0.5f);
    const bool centred = s.getMinimum() < 0 && s.getMaximum() > 0;
    const float from = centred ? (float) x + (float) w * 0.5f : (float) x;
    g.setColour (gold.withAlpha (s.isEnabled() ? 0.9f : 0.3f));
    g.fillRoundedRectangle (juce::jmin (from, pos), cy - th * 0.5f, std::abs (pos - from), th, th * 0.5f);
    const float r = juce::jmax (5.0f, (float) h * 0.28f);
    g.setColour (ink);
    g.fillEllipse (pos - r, cy - r, r * 2, r * 2);
}

void OrchestraLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    auto c = on ? gold : panel.brighter (0.12f);
    if (over) c = c.brighter (0.12f);
    if (down) c = c.darker (0.15f);
    g.setColour (c);
    g.fillRoundedRectangle (r, juce::jmin (6.0f, r.getHeight() * 0.3f));
    if (! on) { g.setColour (gold.withAlpha (0.35f)); g.drawRoundedRectangle (r, juce::jmin (6.0f, r.getHeight() * 0.3f), 1.0f); }
}

void OrchestraLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (gold.withAlpha (0.35f));
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    juce::Path p;
    const float ax = (float) w - (float) h * 0.55f, ay = (float) h * 0.5f, s = (float) h * 0.13f;
    p.addTriangle (ax - s, ay - s * 0.6f, ax + s, ay - s * 0.6f, ax, ay + s * 0.8f);
    g.setColour (gold);
    g.fillPath (p);
}

// ---------------------------------------------------------------- one row per MIDI channel
OrchestraEditor::Row::Row (OrchestraProcessor& p, int channel) : ch (channel)
{
    const auto& d = kDefaults[ch];
    role.setText (juce::String (d.role).isEmpty() ? juce::String ("Extra") : juce::String (d.role), juce::dontSendNotification);
    role.setColour (juce::Label::textColourId, ch < 9 ? OrchestraLook::ink : OrchestraLook::dim);
    addAndMakeVisible (role);

    inst.addItem ("Off", 1);
    juce::String fam;
    static const char* fams[] = { "Piano", "Strings", "Strings", "Strings", "Strings", "Strings", "Strings", "Strings", "Strings",
                                  "Brass", "Brass", "Brass", "Brass", "Brass", "Brass", "Woodwinds", "Woodwinds", "Woodwinds", "Woodwinds", "Woodwinds" };
    for (int i = 0; i < kMenuSize; ++i)
    {
        if (fam != fams[i]) { fam = fams[i]; inst.addSectionHeading (fam); }
        inst.addItem (kMenu[i].name, i + 2);
    }
    addAndMakeVisible (inst);
    aInst = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.params, OrchestraProcessor::pid (ch, "inst"), inst);

    for (auto* s : { &vol, &pan, &rev })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setPopupDisplayEnabled (true, true, nullptr);
        addAndMakeVisible (*s);
    }
    aVol = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.params, OrchestraProcessor::pid (ch, "vol"), vol);
    aPan = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.params, OrchestraProcessor::pid (ch, "pan"), pan);
    aRev = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.params, OrchestraProcessor::pid (ch, "rev"), rev);
    vol.setDoubleClickReturnValue (true, d.vol);
    pan.setDoubleClickReturnValue (true, d.pan);
    rev.setDoubleClickReturnValue (true, d.reverb);
    vol.setTextValueSuffix (" dB");

    for (auto* b : { &mute, &solo }) { b->setClickingTogglesState (true); addAndMakeVisible (*b); }
    aMute = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.params, OrchestraProcessor::pid (ch, "mute"), mute);
    aSolo = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.params, OrchestraProcessor::pid (ch, "solo"), solo);
    test.onClick = [&p, this] { p.engine.testPart (ch); };
    addAndMakeVisible (test);
}

void OrchestraEditor::Row::layout (float s)
{
    scale = s;
    auto X = [s] (float v) { return juce::roundToInt (v * s); };
    const int h = X (36), bh = X (26), by = (h - bh) / 2;
    role.setFont (juce::Font (juce::FontOptions (13.5f * s, ch < 9 ? juce::Font::bold : juce::Font::plain)));
    role.setBounds (X (52), 0, X (136), h);
    inst.setBounds (X (190), by, X (236), bh);
    vol.setBounds (X (440), by, X (160), bh);
    pan.setBounds (X (612), by, X (80), bh);
    rev.setBounds (X (704), by, X (86), bh);
    mute.setBounds (X (800), by, X (28), bh);
    solo.setBounds (X (832), by, X (28), bh);
    test.setBounds (X (866), by, X (58), bh);
}

void OrchestraEditor::Row::paint (juce::Graphics& g)
{
    const float s = scale;
    if (ch % 2 == 0) { g.setColour (juce::Colours::white.withAlpha (0.025f)); g.fillRect (getLocalBounds()); }
    const float cy = (float) getHeight() * 0.5f, r = 5.0f * s;
    g.setColour (OrchestraLook::panel.brighter (0.3f));
    g.fillEllipse (14 * s - r, cy - r, r * 2, r * 2);
    if (led > 0.01f) { g.setColour (OrchestraLook::gold.withAlpha (juce::jlimit (0.0f, 1.0f, led))); g.fillEllipse (14 * s - r, cy - r, r * 2, r * 2); }
    g.setColour (ch < 9 ? OrchestraLook::gold : OrchestraLook::dim);
    g.setFont (juce::Font (juce::FontOptions (14.0f * s, juce::Font::bold)));
    g.drawText (juce::String (ch + 1), juce::Rectangle<float> (24 * s, 0, 26 * s, (float) getHeight()), juce::Justification::centred);
}

// ---------------------------------------------------------------- editor
OrchestraEditor::OrchestraEditor (OrchestraProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look);
    for (int c = 0; c < kParts; ++c) content.addAndMakeVisible (rows.add (new Row (proc, c)));
    demo.onClick = [this] { if (proc.engine.demoPlaying()) proc.engine.stopDemo(); else proc.engine.playDemo(); };
    defaults.onClick = [this] { proc.resetToOvertureDefaults(); };
    content.addAndMakeVisible (demo);
    content.addAndMakeVisible (defaults);
    for (auto* s : { &hall, &master })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setPopupDisplayEnabled (true, true, nullptr);
        content.addAndMakeVisible (*s);
    }
    aHall = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, "hall", hall);
    aMaster = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, "master", master);
    hall.setDoubleClickReturnValue (true, 0.7);
    master.setDoubleClickReturnValue (true, 0.0);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
    setResizable (true, true);
    setResizeLimits (360, 260, 2200, 1600);
    setSize (designW, headerH + kParts * rowH + footerH);
    startTimerHz (30);
}

OrchestraEditor::~OrchestraEditor() { setLookAndFeel (nullptr); }

void OrchestraEditor::paint (juce::Graphics& g) { g.fillAll (OrchestraLook::bg); }

void OrchestraEditor::resized()
{
    viewport.setBounds (getLocalBounds());
    scale = juce::jlimit (0.5f, 2.0f, (float) getWidth() / (float) designW);
    const float s = scale;
    auto X = [s] (float v) { return juce::roundToInt (v * s); };
    look.fontSize = 13.0f * s;
    const int total = headerH + kParts * rowH + footerH;
    content.setSize (juce::jmax (getWidth() - (X (total) > getHeight() ? viewport.getScrollBarThickness() : 0), X (designW)), X (total));
    demo.setBounds (X (716), X (16), X (208), X (34));
    defaults.setBounds (X (716), X (56), X (208), X (24));
    hall.setBounds (X (470), X (22), X (210), X (22));
    master.setBounds (X (470), X (56), X (210), X (22));
    for (int i = 0; i < rows.size(); ++i)
    {
        rows[i]->setBounds (0, X ((float) (headerH + i * rowH)), content.getWidth(), X (rowH));
        rows[i]->layout (s);
    }
}

void OrchestraEditor::paintContent (juce::Graphics& g)
{
    const float s = scale;
    g.fillAll (OrchestraLook::bg);
    g.setColour (OrchestraLook::gold);
    g.setFont (juce::Font (juce::FontOptions ("Georgia", 28.0f * s, juce::Font::plain)));
    g.drawText ("Overture Orchestra", juce::Rectangle<float> (22 * s, 10 * s, 420 * s, 36 * s), juce::Justification::left);
    g.setColour (OrchestraLook::dim);
    g.setFont (juce::Font (juce::FontOptions (12.5f * s)));
    g.drawText ("Ready for Overture: its 9 parts play on MIDI channels 1-9.", juce::Rectangle<float> (24 * s, 46 * s, 430 * s, 16 * s), juce::Justification::left);
    g.drawText (status, juce::Rectangle<float> (24 * s, 64 * s, 430 * s, 16 * s), juce::Justification::left);
    g.setColour (OrchestraLook::ink);
    g.setFont (juce::Font (juce::FontOptions (12.0f * s, juce::Font::bold)));
    g.drawText ("Concert hall", juce::Rectangle<float> (470 * s, 6 * s, 200 * s, 16 * s), juce::Justification::left);
    g.drawText ("Master", juce::Rectangle<float> (470 * s, 42 * s, 200 * s, 14 * s), juce::Justification::left);

    g.setColour (OrchestraLook::dim);
    g.setFont (juce::Font (juce::FontOptions (11.0f * s, juce::Font::bold)));
    const float hy = 90 * s, hh = 18 * s;
    auto head = [&] (const char* t, float x, float w, juce::Justification j = juce::Justification::left)
    { g.drawText (t, juce::Rectangle<float> (x * s, hy, w * s, hh), j); };
    head ("CH", 22, 30, juce::Justification::centred);
    head ("OVERTURE PART", 52, 136);
    head ("INSTRUMENT", 190, 236);
    head ("VOLUME", 440, 160);
    head ("PAN", 612, 80);
    head ("HALL", 704, 86);
    head ("MUTE / SOLO", 798, 66);
    head ("HEAR IT", 866, 58);
    g.setColour (OrchestraLook::gold.withAlpha (0.25f));
    g.fillRect (18 * s, (headerH - 3) * s, (designW - 36) * s, 1.0f);
    g.fillRect (18 * s, (headerH + 9 * rowH) * s, (designW - 36) * s, 1.0f);

    const float fy = (float) (headerH + kParts * rowH + 6) * s;
    g.setColour (OrchestraLook::dim);
    g.setFont (juce::Font (juce::FontOptions (10.5f * s)));
    g.drawFittedText (proc.engine.credits() + "  In Logic: this as the instrument, Overture in the MIDI FX slot.",
                      juce::Rectangle<int> (juce::roundToInt (22 * s), juce::roundToInt (fy), juce::roundToInt ((designW - 44) * s), juce::roundToInt (34 * s)),
                      juce::Justification::topLeft, 2);
}

void OrchestraEditor::timerCallback()
{
    for (auto* r : rows)
    {
        const auto n = proc.noteCount[(size_t) r->ch].load();
        float target = juce::jmin (1.0f, proc.engine.meter (r->ch) * 4.0f);
        if (n != r->seen) { r->seen = n; target = 1.0f; }
        const float before = r->led;
        r->led = juce::jmax (target, r->led * 0.85f);
        if (std::abs (before - r->led) > 0.01f) r->repaint (0, 0, juce::roundToInt (24 * scale), r->getHeight());
    }
    const auto st = (proc.engine.libraryOk() ? proc.engine.libraryStatus() : "Not ready: " + proc.engine.libraryStatus())
                    + "  -  " + juce::String (proc.engine.voiceCount()) + " notes sounding";
    if (st != status) { status = st; content.repaint (0, 0, juce::roundToInt (460 * scale), juce::roundToInt (84 * scale)); }
    const auto label = proc.engine.demoPlaying() ? "Stop demo" : "Play demo";
    if (demo.getButtonText() != label) demo.setButtonText (label);
}
