#include "Widgets.h"
#include "../DSP/IRShaper.h"

namespace rpui
{
using namespace juce;

Font font (float height, bool bold)
{
    return Font (FontOptions (height, bold ? Font::bold : Font::plain));
}

//==============================================================================
LookAndFeel::LookAndFeel()
{
    setColour (ResizableWindow::backgroundColourId, Colours::bg);
    setColour (Label::textColourId, Colours::text);
    setColour (TextButton::buttonColourId, Colours::panel2);
    setColour (TextButton::textColourOffId, Colours::text);
    setColour (TextButton::textColourOnId, Colours::bg);
    setColour (ComboBox::backgroundColourId, Colours::panel2);
    setColour (ComboBox::textColourId, Colours::text);
    setColour (ComboBox::outlineColourId, Colours::line);
    setColour (ComboBox::arrowColourId, Colours::dim);
    setColour (PopupMenu::backgroundColourId, Colours::panel);
    setColour (PopupMenu::textColourId, Colours::text);
    setColour (PopupMenu::highlightedBackgroundColourId, Colours::accent.withAlpha (0.25f));
    setColour (PopupMenu::highlightedTextColourId, Colours::text);
    setColour (TextEditor::backgroundColourId, Colours::panel2);
    setColour (TextEditor::textColourId, Colours::text);
    setColour (TextEditor::outlineColourId, Colours::line);
    setColour (TextEditor::focusedOutlineColourId, Colours::accent);
    setColour (TextEditor::highlightColourId, Colours::accent.withAlpha (0.3f));
    setColour (CaretComponent::caretColourId, Colours::accent);
    setColour (ToggleButton::textColourId, Colours::text);
    setColour (ToggleButton::tickColourId, Colours::accent);
    setColour (ScrollBar::thumbColourId, Colours::line);
    setColour (AlertWindow::backgroundColourId, Colours::panel);
    setColour (AlertWindow::textColourId, Colours::text);
    setColour (Slider::textBoxTextColourId, Colours::text);
}

void LookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s)
{
    const auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);
    const float track = jmax (3.0f, radius * 0.14f);

    g.setColour (Colours::panel2);
    g.fillEllipse (Rectangle<float> (radius * 2 - track * 2.6f, radius * 2 - track * 2.6f).withCentre (c));

    Path bgArc; bgArc.addCentredArc (c.x, c.y, radius - track / 2, radius - track / 2, 0, start, end, true);
    g.setColour (Colours::line);
    g.strokePath (bgArc, PathStrokeType (track, PathStrokeType::curved, PathStrokeType::rounded));

    Path valArc; valArc.addCentredArc (c.x, c.y, radius - track / 2, radius - track / 2, 0, start, angle, true);
    g.setColour (s.isEnabled() ? Colours::accent : Colours::dim);
    g.strokePath (valArc, PathStrokeType (track, PathStrokeType::curved, PathStrokeType::rounded));

    const float inner = radius - track * 2.4f;
    const Point<float> tip (c.x + inner * std::sin (angle), c.y - inner * std::cos (angle));
    g.setColour (Colours::text);
    g.drawLine ({ c.getPointOnCircumference (inner * 0.35f, angle), tip }, 2.2f);
}

void LookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool primary = (bool) b.getProperties()["primary"];
    const bool on = b.getToggleState();
    Colour fill = primary ? Colours::accent : on ? Colours::accent.withAlpha (0.9f) : Colours::panel2;
    if (! b.isEnabled()) fill = fill.withAlpha (0.4f);
    else if (down)       fill = fill.darker (0.2f);
    else if (over)       fill = fill.brighter (0.08f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 8.0f);
    if (! primary && ! on)
    {
        g.setColour (over ? Colours::accent.withAlpha (0.6f) : Colours::line);
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
    }
}

void LookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    const bool dark = (bool) b.getProperties()["primary"] || b.getToggleState();
    g.setColour ((dark ? Colours::bg : Colours::text).withAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (10, 4), Justification::centred, 3);
}

void LookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool)
{
    const auto r = b.getLocalBounds().toFloat();
    const float h = jmin (22.0f, r.getHeight() - 4.0f), w = h * 1.8f;
    const auto sw = Rectangle<float> (r.getX() + 2, r.getCentreY() - h / 2, w, h);
    g.setColour (b.getToggleState() ? Colours::accent : Colours::panel2);
    g.fillRoundedRectangle (sw, h / 2);
    g.setColour (over ? Colours::accent.withAlpha (0.6f) : Colours::line);
    g.drawRoundedRectangle (sw, h / 2, 1.0f);
    const float knob = h - 6;
    g.setColour (b.getToggleState() ? Colours::bg : Colours::dim);
    g.fillEllipse (b.getToggleState() ? sw.getRight() - knob - 3 : sw.getX() + 3, sw.getY() + 3, knob, knob);
    g.setColour (Colours::text);
    g.setFont (font (14.0f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft ((int) w + 10), Justification::centredLeft, 2);
}

Component* LookAndFeel::getParentComponentForMenuOptions (const PopupMenu::Options& o)
{
   #if JUCE_IOS
    if (o.getParentComponent() == nullptr)
        if (auto* t = o.getTargetComponent())
            return t->getTopLevelComponent();
   #endif
    return LookAndFeel_V4::getParentComponentForMenuOptions (o);
}

void LookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    const auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f);
    g.setColour (Colours::panel2);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (box.hasKeyboardFocus (true) ? Colours::accent : Colours::line);
    g.drawRoundedRectangle (r, 8.0f, 1.0f);
    Path arrow;
    const float ax = (float) w - 18.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 5, ay - 2, ax + 5, ay - 2, ax, ay + 4);
    g.setColour (Colours::dim);
    g.fillPath (arrow);
}

//==============================================================================
CardButton::CardButton (const String& t, const String& d, Icon i, bool h)
    : Button (t), desc (d), icon (i), highlight (h) {}

void CardButton::paintButton (Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (down ? Colours::panel2.brighter (0.05f) : over ? Colours::panel2.brighter (0.03f) : Colours::panel);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (highlight ? Colours::accent : over ? Colours::accent.withAlpha (0.6f) : Colours::line);
    g.drawRoundedRectangle (r, 12.0f, highlight ? 2.0f : 1.0f);

    const bool wide = r.getWidth() > r.getHeight() * 2.2f;   // phone layout: icon left, text right
    auto content = r.reduced (16.0f);
    auto iconArea = wide ? content.removeFromLeft (56.0f) : content.removeFromTop (jmin (64.0f, content.getHeight() * 0.4f));
    if (wide) content.removeFromLeft (12.0f); else content.removeFromTop (8.0f);
    const auto ic = iconArea.withSizeKeepingCentre (48.0f, 48.0f);
    g.setColour (highlight ? Colours::accent : Colours::accent2);
    if (icon == Icon::clap)
    {
        // two hands meeting + burst lines
        g.fillRoundedRectangle (ic.getX() + 8, ic.getY() + 14, 13, 28, 6);
        g.fillRoundedRectangle (ic.getX() + 25, ic.getY() + 14, 13, 28, 6);
        for (int k = 0; k < 3; ++k)
        {
            const float a = -0.9f + 0.9f * (float) k;
            const Point<float> c (ic.getCentreX() - 1, ic.getY() + 10);
            g.drawLine ({ c.getPointOnCircumference (4, a), c.getPointOnCircumference (11, a) }, 2.0f);
        }
    }
    else if (icon == Icon::sweep)
    {
        Path p;
        for (int i = 0; i <= 60; ++i)
        {
            const float t = (float) i / 60.0f;
            const float x = ic.getX() + t * ic.getWidth();
            const float y = ic.getCentreY() - std::sin (std::pow (t, 2.2f) * 40.0f) * 14.0f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.strokePath (p, PathStrokeType (2.2f));
    }
    else
    {
        Path p;
        p.addRoundedRectangle (ic.getX() + 9, ic.getY() + 4, 30, 40, 4);
        g.strokePath (p, PathStrokeType (2.0f));
        for (int k = 0; k < 3; ++k) g.fillRect (ic.getX() + 15, ic.getY() + 16 + k * 8.0f, 18.0f, 2.0f);
    }

    g.setColour (Colours::text);
    g.setFont (font (17.0f, true));
    auto titleArea = content.removeFromTop (24.0f);
    g.drawText (getButtonText(), titleArea, wide ? Justification::centredLeft : Justification::centred);
    g.setColour (Colours::dim);
    g.setFont (font (14.0f));
    g.drawFittedText (desc, content.toNearestInt(), wide ? Justification::topLeft : Justification::centredTop, 4, 1.0f);
}

//==============================================================================
Knob::Knob (AudioProcessorValueTreeState& state, const String& paramID, const String& label)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    addAndMakeVisible (slider);

    name.setText (label, dontSendNotification);
    name.setJustificationType (Justification::centred);
    name.setFont (font (12.5f, true));
    name.setColour (Label::textColourId, Colours::dim);
    addAndMakeVisible (name);

    value.setJustificationType (Justification::centred);
    value.setFont (font (13.0f));
    addAndMakeVisible (value);

    attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (state, paramID, slider);
    if (auto* p = state.getParameter (paramID))
    {
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        auto update = [this, p] { value.setText (p->getCurrentValueAsText(), dontSendNotification); };
        slider.onValueChange = update;
        update();
    }
}

void Knob::resized()
{
    auto r = getLocalBounds();
    name.setBounds (r.removeFromTop (18));
    value.setBounds (r.removeFromBottom (18));
    slider.setBounds (r);
}

//==============================================================================
void IRView::setIR (const AudioBuffer<float>& ir, double sr, float rt, const String& cap)
{
    caption = cap; rt60 = rt;
    const int n = ir.getNumSamples();
    lengthSeconds = sr > 0 ? n / sr : 0;
    constexpr int bins = 600;
    envDb.assign (bins, -72.0f);
    if (n > 0)
    {
        float mx = ir.getMagnitude (0, n);
        if (mx <= 0) mx = 1;
        for (int b = 0; b < bins; ++b)
        {
            const int a = (int) ((int64) n * b / bins), e = jmax (a + 1, (int) ((int64) n * (b + 1) / bins));
            float pk = 0;
            for (int c = 0; c < ir.getNumChannels(); ++c)
                pk = jmax (pk, ir.getMagnitude (c, a, jmin (e, n) - a));
            envDb[(size_t) b] = jlimit (-72.0f, 0.0f, Decibels::gainToDecibels (pk / mx, -72.0f));
        }
    }
    repaint();
}

void IRView::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (r, 10.0f);
    auto plot = r.reduced (14.0f, 10.0f).withTrimmedTop (22.0f).withTrimmedBottom (16.0f);

    // dB grid
    g.setFont (font (11.0f));
    for (int db = 0; db >= -72; db -= 24)
    {
        const float y = plot.getY() + plot.getHeight() * (float) -db / 72.0f;
        g.setColour (Colours::line.withAlpha (0.6f));
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        g.setColour (Colours::dim.withAlpha (0.7f));
        if (db < 0) g.drawText (String (db) + " dB", (int) plot.getRight() - 50, (int) y + 2, 50, 12, Justification::right);
    }
    // time grid
    if (lengthSeconds > 0)
    {
        const double step = lengthSeconds > 4 ? 1.0 : lengthSeconds > 1.5 ? 0.5 : lengthSeconds > 0.6 ? 0.2 : 0.1;
        for (double t = step; t < lengthSeconds; t += step)
        {
            const float x = plot.getX() + plot.getWidth() * (float) (t / lengthSeconds);
            g.setColour (Colours::line.withAlpha (0.5f));
            g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
            g.setColour (Colours::dim);
            g.drawText (String (t, step < 0.5 ? 1 : 1) + "s", (int) x - 20, (int) plot.getBottom() + 2, 40, 13, Justification::centred);
        }
    }

    if (! envDb.empty())
    {
        Path p;
        p.startNewSubPath (plot.getX(), plot.getBottom());
        for (size_t i = 0; i < envDb.size(); ++i)
        {
            const float x = plot.getX() + plot.getWidth() * (float) i / (float) (envDb.size() - 1);
            const float y = plot.getY() + plot.getHeight() * (-envDb[i] / 72.0f);
            p.lineTo (x, y);
        }
        p.lineTo (plot.getRight(), plot.getBottom());
        p.closeSubPath();
        g.setGradientFill (ColourGradient (Colours::accent.withAlpha (0.85f), plot.getX(), plot.getY(),
                                           Colours::accent2.withAlpha (0.35f), plot.getRight(), plot.getBottom(), false));
        g.fillPath (p);
    }

    g.setColour (Colours::text);
    g.setFont (font (14.0f, true));
    g.drawText (caption, r.reduced (14, 8).removeFromTop (18), Justification::left, true);
    String stats;
    if (lengthSeconds > 0) stats << "Length " << String (lengthSeconds, 2) << " s";
    if (rt60 > 0)          stats << "   RT60 " << String (rt60, 2) << " s";
    g.setColour (Colours::accent2);
    g.setFont (font (13.0f));
    g.drawText (stats, r.reduced (14, 8).removeFromTop (18), Justification::right, true);
}

//==============================================================================
void LevelMeter::pushPeak (float peak)
{
    const float db = Decibels::gainToDecibels (peak, -80.0f);
    levelDb = jmax (db, levelDb - 1.5f);
    if (db >= heldDb) { heldDb = db; holdFrames = 45; }
    else if (--holdFrames <= 0) heldDb = jmax (-80.0f, heldDb - 1.0f);
    repaint();
}

void LevelMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::panel2);
    g.fillRoundedRectangle (r, 5.0f);
    auto toX = [&] (float db) { return r.getX() + r.getWidth() * jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    const float x = toX (levelDb);
    const Colour c = levelDb > -1.0f ? Colours::bad : levelDb > -12.0f ? Colours::warn : Colours::good;
    g.setColour (c);
    g.fillRoundedRectangle (r.withRight (x), 5.0f);
    g.setColour (Colours::text);
    g.fillRect (toX (heldDb) - 1.0f, r.getY(), 2.0f, r.getHeight());
    g.setColour (Colours::bg.withAlpha (0.6f));
    for (float db : { -48.0f, -36.0f, -24.0f, -12.0f, -6.0f })
        g.fillRect (toX (db), r.getY(), 1.0f, r.getHeight());
}

//==============================================================================
void LiveWave::setData (const std::vector<float>& e, float total, double rate, const std::vector<int>& m)
{
    env = e; totalSeconds = total; envRate = rate; markers = m;
    repaint();
}

void LiveWave::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (r, 10.0f);
    auto plot = r.reduced (10.0f);
    const float mid = plot.getCentreY();
    g.setColour (Colours::line);
    g.drawHorizontalLine ((int) mid, plot.getX(), plot.getRight());
    if (env.empty())
    {
        g.setColour (Colours::dim);
        g.setFont (font (14.0f));
        g.drawText ("Waiting for audio...", plot, Justification::centred);
        return;
    }
    const float pxPerEnv = plot.getWidth() / (float) (totalSeconds * envRate);
    g.setColour (Colours::accent2);
    for (size_t i = 0; i < env.size(); ++i)
    {
        // log-ish scale so quiet tails are visible
        const float db = Decibels::gainToDecibels (env[i], -60.0f);
        const float hgt = plot.getHeight() * 0.5f * jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        const float x = plot.getX() + (float) i * pxPerEnv;
        if (x > plot.getRight()) break;
        g.fillRect (x, mid - hgt, jmax (1.0f, pxPerEnv), hgt * 2.0f);
    }
    g.setColour (Colours::accent);
    for (int m : markers)
    {
        const float x = plot.getX() + (float) m * pxPerEnv;
        g.fillRect (x - 1.0f, plot.getY(), 2.0f, plot.getHeight());
    }
}

//==============================================================================
String sanitiseFileName (const String& s)
{
    auto t = File::createLegalFileName (s.trim());
    return t.isEmpty() ? String ("Roomprint IR") : t;
}

// The editor on iPhone/iPad, nothing on the desktop (normal windows there).
static Component* iosParent (Component* owner)
{
   #if JUCE_IOS
    return owner != nullptr ? owner->getTopLevelComponent() : nullptr;
   #else
    ignoreUnused (owner);
    return nullptr;
   #endif
}

PopupMenu::Options menuFor (Component* target)
{
    return PopupMenu::Options().withTargetComponent (target).withParentComponent (iosParent (target));
}

void showMessage (Component* owner, const String& title, const String& text)
{
   #if JUCE_IOS
    if (auto* top = iosParent (owner))
    {
        auto* w = new AlertWindow (title, text, MessageBoxIconType::WarningIcon, owner);
        w->addButton ("OK", 0, KeyPress (KeyPress::returnKey));
        w->removeFromDesktop();
        top->addAndMakeVisible (w);
        w->setCentrePosition (top->getLocalBounds().getCentre());
        w->enterModalState (true, nullptr, true);
        return;
    }
   #endif
    AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, title, text, "OK", owner);
}

void chooseAudioFile (Component* owner, std::unique_ptr<FileChooser>& holder, const String& title,
                      std::function<void (std::unique_ptr<InputStream>, String)> onChosen)
{
    holder = std::make_unique<FileChooser> (title, File(), "*.wav;*.aif;*.aiff;*.flac;*.caf;*.mp3;*.m4a", true, false, iosParent (owner));
    holder->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                         [onChosen] (const FileChooser& fc)
    {
        const auto url = fc.getURLResult();
        if (url.isEmpty()) return;
        std::unique_ptr<InputStream> stream;
        if (url.isLocalFile()) stream = url.getLocalFile().createInputStream();
        if (stream == nullptr)  stream = url.createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress));
        const String name = url.isLocalFile() ? url.getLocalFile().getFileNameWithoutExtension()
                                              : File::createFileWithoutCheckingPath (URL::removeEscapeChars (url.getFileName())).getFileNameWithoutExtension();
        onChosen (std::move (stream), name);
    });
}

void exportWav (Component* owner, std::unique_ptr<FileChooser>& holder, const AudioBuffer<float>& ir, double sr,
                const String& suggestedName, std::function<void (bool, String)> onDone)
{
    // Write to a temp file first: iOS's document picker needs an existing file
    // to export, and on the desktop we simply copy it to the chosen location.
    const auto name = sanitiseFileName (suggestedName) + ".wav";
    const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("Roomprint");
    dir.createDirectory();
    const auto temp = dir.getChildFile (name);
    if (! rp::writeWav (temp, ir, sr, 24)) { onDone (false, "Couldn't write the WAV file."); return; }

   #if JUCE_IOS
    holder = std::make_unique<FileChooser> ("Export IR", temp, "*.wav", true, false, iosParent (owner));
   #else
    ignoreUnused (owner);
    holder = std::make_unique<FileChooser> ("Export IR", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (name), "*.wav");
   #endif
    holder->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                         [temp, onDone] (const FileChooser& fc)
    {
        const auto url = fc.getURLResult();
        if (url.isEmpty()) return;
       #if JUCE_IOS
        onDone (true, "IR exported.");
       #else
        auto dest = url.getLocalFile();
        if (dest.getFileExtension().isEmpty()) dest = dest.withFileExtension ("wav");
        const bool ok = temp.copyFileTo (dest);
        onDone (ok, ok ? "Saved " + dest.getFileName() : String ("Couldn't save to that location."));
       #endif
    });
}
}
