#include "Widgets.h"
using namespace od;

namespace ui
{
juce::Colour col::band (int i)
{
    static const juce::uint32 k[] = { 0xffff5d5d, 0xffffa13d, 0xffe8d44a, 0xff5fd88a, 0xff4fb8ff, 0xffb48cff };
    return juce::Colour (k[(i % 6 + 6) % 6]);
}
juce::Colour col::source (int s)
{
    if (s >= msLfo1 && s <= msLfo4) { static const juce::uint32 k[] = { 0xff55e0d0, 0xff7fb5ff, 0xffd58cff, 0xffff8cc6 }; return juce::Colour (k[s - msLfo1]); }
    if (s == msFol1 || s == msFol2) return juce::Colour (s == msFol1 ? 0xffb8e24a : 0xff86c440);
    if (s == msEnv1 || s == msEnv2) return juce::Colour (s == msEnv1 ? 0xffffc14d : 0xffe39a2b);
    if (s == msXyX || s == msXyY) return juce::Colour (0xffff9d86);
    if (s >= msMacro1 && s <= msMacro4) return juce::Colour (0xffffffff);
    return juce::Colour (0xffb7b0c4);
}
juce::Font font (float size, bool bold) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); }

void refreshAll (juce::Component& c)
{
    for (auto* k : c.getChildren())
    {
        if (! k->isVisible()) continue;
        if (auto* l = dynamic_cast<Live*> (k)) l->refresh();
        refreshAll (*k);
    }
}

// =========================================================================== look
Look::Look()
{
    setColour (juce::PopupMenu::backgroundColourId, col::raised); setColour (juce::PopupMenu::textColourId, col::text); setColour (juce::PopupMenu::headerTextColourId, col::dim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::hot.withAlpha (0.35f)); setColour (juce::PopupMenu::highlightedTextColourId, col::text);
    setColour (juce::AlertWindow::backgroundColourId, col::raised); setColour (juce::AlertWindow::textColourId, col::text); setColour (juce::AlertWindow::outlineColourId, col::line);
    setColour (juce::TextEditor::backgroundColourId, col::bg); setColour (juce::TextEditor::textColourId, col::text); setColour (juce::TextEditor::outlineColourId, col::line);
    setColour (juce::TextButton::buttonColourId, col::line); setColour (juce::TextButton::textColourOffId, col::text);
    setColour (juce::ResizableWindow::backgroundColourId, col::bg); setColour (juce::ScrollBar::thumbColourId, col::line.brighter (0.3f));
}
void Look::drawPopupMenuBackground (juce::Graphics& g, int, int) { g.fillAll (col::raised); }
void Look::getIdealPopupMenuItemSize (const juce::String& t, bool sep, int, int& w, int& h)
{
    h = sep ? 9 : touch ? 42 : 25;
    w = sep ? 50 : juce::roundToInt (juce::GlyphArrangement::getStringWidth (getPopupMenuFont(), t)) + h * 2;
}
void Look::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vert, int pos, int size, bool, bool)
{
    g.setColour (col::line.brighter (0.2f));
    auto r = vert ? juce::Rectangle<int> (x + w / 2 - 2, pos, 4, size) : juce::Rectangle<int> (pos, y + h / 2 - 2, size, 4);
    g.fillRoundedRectangle (r.toFloat(), 2);
}
void Look::drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h)
{
    g.fillAll (col::raised); g.setColour (col::text); g.setFont (font (13)); g.drawFittedText (t, 6, 2, w - 12, h - 4, juce::Justification::centredLeft, 3);
}

// =========================================================================== knob
Knob::Knob (Shared& s, int p, juce::String l, bool b) : c (s), idx (p), label (l), big (b) {}
void Knob::set (int p, juce::String l) { if (p == idx && l == label) return; idx = p; label = l; shown = -1; repaint(); }

juce::Array<int> Knob::slots() const { juce::Array<int> a; for (int i = 0; i < numModSlots; ++i) if (c.p.modDest (i) == idx && c.p.modSource (i) > 0) a.add (i); return a; }

void Knob::refresh()
{
    const float v = c.p.param (idx)->getValue(), l = c.p.engine.live[idx].load();
    float ms = 0; for (int s : slots()) ms += std::abs (c.p.value (modBase + s)) + (float) s;
    const int ver = c.p.stateVersion.load();
    if (std::abs (v - shown) > 1.0e-5f || std::abs (l - liveShown) > 0.002f || ver != version || std::abs (ms - modSum) > 1.0e-4f || c.p.learningMidi() == idx) { shown = v; liveShown = l; version = ver; modSum = ms; repaint(); }
}

juce::Rectangle<float> Knob::dial() const
{
    auto r = getLocalBounds().toFloat();
    r.removeFromTop (big ? 16.0f : 14.0f); r.removeFromBottom (big ? 18.0f : 15.0f);
    const float d = juce::jmin (r.getWidth(), r.getHeight());
    return juce::Rectangle<float> (d, d).withCentre (r.getCentre());
}
juce::Rectangle<float> Knob::dot (int n) const
{
    const auto d = dial(); const float s = c.touch ? 14.0f : 10.0f;
    return juce::Rectangle<float> (s, s).withCentre ({ juce::jmin ((float) getWidth() - s * 0.5f, d.getRight() + 1.0f), d.getY() + s * 0.5f + (float) n * (s + 2.0f) });
}

void Knob::paint (juce::Graphics& g)
{
    const auto& def = paramDefs()[(size_t) idx];
    const auto r = dial(); const float d = r.getWidth(), alpha = faded ? 0.38f : 1.0f;
    const auto mid = r.getCentre();
    const float a0 = -2.4f, a1 = 2.4f, v = c.p.param (idx)->getValue(), th = juce::jmax (2.5f, d * 0.075f), R = d * 0.5f - th * 0.5f;
    auto arc = [&] (float from, float to, float rad, float thick, juce::Colour k)
    {
        juce::Path p; p.addCentredArc (mid.x, mid.y, rad, rad, 0, a0 + (a1 - a0) * juce::jmin (from, to), a0 + (a1 - a0) * juce::jmax (from, to), true);
        g.setColour (k); g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    const float origin = def.lo < 0 && def.def == 0 ? def.to01 (0) : def.id.endsWith ("width") ? 0.5f : 0.0f;
    arc (0, 1, R, th, col::line.withMultipliedAlpha (alpha));
    if (std::abs (v - origin) > 0.004f) arc (origin, v, R, th, accent.withMultipliedAlpha (alpha));
    const auto mods = slots();
    const float live = c.p.engine.live[idx].load();
    if (! mods.isEmpty() && live >= 0)
    {
        const auto mc = col::source (c.p.modSource (mods[0]));
        if (std::abs (live - v) > 0.003f) arc (v, live, R - th * 1.15f, th * 0.65f, mc);
    }
    const float kr = R - th * 1.75f;
    g.setGradientFill (juce::ColourGradient (col::raised.brighter (0.22f).withMultipliedAlpha (alpha), mid.x, mid.y - kr, col::raised.darker (0.25f).withMultipliedAlpha (alpha), mid.x, mid.y + kr, false));
    g.fillEllipse (mid.x - kr, mid.y - kr, kr * 2, kr * 2);
    const float ang = a0 + (a1 - a0) * v;
    g.setColour (col::text.withMultipliedAlpha (alpha));
    g.drawLine ({ mid.getPointOnCircumference (kr * 0.35f, ang), mid.getPointOnCircumference (kr * 0.88f, ang) }, juce::jmax (1.6f, d * 0.035f));
    if (over) { g.setColour (col::text); g.drawEllipse (r.expanded (1), 2); }

    g.setColour (col::dim.withMultipliedAlpha (alpha)); g.setFont (font (big ? 13.0f : 11.5f));
    g.drawFittedText (label, getLocalBounds().removeFromTop (big ? 16 : 14), juce::Justification::centred, 1, 0.75f);
    const bool learning = c.p.learningMidi() == idx;
    g.setColour ((learning ? col::hot : col::text).withMultipliedAlpha (alpha)); g.setFont (font (big ? 14.0f : 11.5f, big));
    g.drawFittedText (learning ? "Move a control" : def.text (c.p.value (idx)), getLocalBounds().removeFromBottom (big ? 18 : 15), juce::Justification::centred, 1, 0.7f);
    for (int i = 0; i < juce::jmin (3, mods.size()); ++i)
    {
        const auto b = dot (i); const auto k = col::source (c.p.modSource (mods[i])); const float am = c.p.value (modBase + mods[i]);
        g.setColour (col::bg); g.fillEllipse (b); g.setColour (k); g.drawEllipse (b.reduced (1), 1.4f);
        juce::Path pie; pie.addPieSegment (b.reduced (2.5f), 0, am * juce::MathConstants<float>::twoPi, 0); g.fillPath (pie);
    }
}

void Knob::change (float norm)
{
    norm = juce::jlimit (0.0f, 1.0f, norm);
    c.p.param (idx)->setValueNotifyingHost (norm);
    if (! linkStart.empty())
        for (int b = 0; b < (int) linkStart.size(); ++b)
        {
            const int other = idx + (b - c.band) * bandSize;
            if (b != c.band) c.p.param (other)->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, linkStart[(size_t) b] + norm - start));
        }
    refresh();
}

void Knob::mouseDown (const juce::MouseEvent& e)
{
    dotSlot = -1; dragging = false;
    if (e.mods.isPopupMenu()) { menu(); return; }
    const auto m = slots();
    for (int i = 0; i < juce::jmin (3, m.size()); ++i) if (dot (i).expanded (c.touch ? 9.0f : 3.0f).contains (e.position)) dotSlot = m[i];
    startY = e.position.y; startX = e.position.x;
    c.p.newUndoStep();
    if (dotSlot >= 0) { start = c.p.param (modBase + dotSlot)->getValue(); c.p.param (modBase + dotSlot)->beginChangeGesture(); }
    else
    {
        start = c.p.param (idx)->getValue(); c.p.param (idx)->beginChangeGesture();
        linkStart.clear();
        if (c.linkBands && idx >= bandBase && idx < lfoBase) for (int b = 0; b < (int) c.p.value (gBands); ++b) linkStart.push_back (c.p.param (idx + (b - c.band) * bandSize)->getValue());
    }
    if (e.source.isTouch() || c.touch) startTimer (550);
    if (c.touch) if (auto* v = findParentComponentOfClass<juce::Viewport>()) v->setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::never);
}
void Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const float dist = (startY - e.position.y) + (e.position.x - startX) * 0.6f;
    if (! dragging && std::abs (dist) < (c.touch ? 6.0f : 1.5f)) return;
    dragging = true; stopTimer();
    const float sens = e.mods.isShiftDown() ? 1600.0f : c.touch ? 260.0f : 210.0f;
    if (dotSlot >= 0) { c.p.param (modBase + dotSlot)->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, start + dist / sens)); repaint(); }
    else change (start + dist / sens);
}
void Knob::mouseUp (const juce::MouseEvent& e)
{
    stopTimer();
    if (c.touch) if (auto* v = findParentComponentOfClass<juce::Viewport>()) v->setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::nonHover);
    if (e.mods.isPopupMenu()) return;
    if (start >= 0) c.p.param (dotSlot >= 0 ? modBase + dotSlot : idx)->endChangeGesture();
    start = -1; linkStart.clear();
}
void Knob::timerCallback() { stopTimer(); if (! dragging && isMouseButtonDown()) menu(); }
void Knob::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isAltDown()) c.typeValue (idx); else reset();
}
void Knob::reset()
{
    float d = paramDefs()[(size_t) idx].def;
    if (idx >= bandBase && idx < lfoBase)
    {
        const int q = (idx - bandBase) % bandSize - bCount;                    // Character goes back to the type's own default
        if (q >= 0 && q % sCount == sChar) d = typeInfo ((int) c.p.value (idx - sChar + sType)).characterDefault;
    }
    c.p.newUndoStep(); c.p.setValue (idx, d); refresh();
}
void Knob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (c.touch) { Component::mouseWheelMove (e, w); return; }
    auto* p = c.p.param (idx); p->beginChangeGesture(); p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p->getValue() + (w.isReversed ? -w.deltaY : w.deltaY) * (e.mods.isShiftDown() ? 0.04f : 0.25f))); p->endChangeGesture(); refresh();
}
void Knob::itemDropped (const SourceDetails& d)
{
    over = false; c.p.newUndoStep();
    const int s = d.description.toString().fromFirstOccurrenceOf (":", false, false).getIntValue();
    c.p.addMod (s, idx, 0.25f); repaint();
    showSource (s);
}
// Later, because the panel this knob sits in may be rebuilt
void Knob::showSource (int s)
{
    juce::Component::SafePointer<Knob> me (this);
    juce::MessageManager::callAsync ([me, s] { if (me != nullptr) { auto& shared = me->c; shared.source = s; shared.rebuild(); } });
}
void Knob::menu()
{
    juce::PopupMenu m, add, off; const auto& names = modSourceNames();
    for (int s = 1; s < numModSources; ++s) add.addItem (100 + s, s >= msMacro1 && s <= msMacro4 ? c.p.macroName (s - msMacro1) : names[s]);
    const auto sl = slots(); for (int s : sl) off.addItem (200 + s, names[c.p.modSource (s)] + "  " + paramDefs()[(size_t) (modBase + s)].text (c.p.value (modBase + s)));
    m.addSectionHeader (paramDefs()[(size_t) idx].name);
    m.addSubMenu ("Move it with", add); if (! sl.isEmpty()) m.addSubMenu ("Stop moving it with", off);
    m.addSeparator(); m.addItem (1, "Type a value..."); m.addItem (2, "Back to default");
    const bool bandParam = idx >= bandBase && idx < lfoBase; if (bandParam && c.p.value (gBands) > 1) m.addItem (3, "Use this value in every band");
    if (c.p.acceptsMidi()) { m.addSeparator(); const int cc = c.p.ccFor (idx); m.addItem (4, "Learn a MIDI control"); if (cc >= 0) m.addItem (5, "Forget MIDI control " + juce::String (cc)); }
    juce::Component::SafePointer<Knob> me (this);
    m.showMenuAsync (menuAt (*this), [me] (int r)
    {
        if (me == nullptr || r == 0) return;
        auto& k = *me; auto& p = k.c.p; p.newUndoStep();
        if (r == 1) k.c.typeValue (k.idx);
        else if (r == 2) k.reset();
        else if (r == 3) for (int b = 0; b < numBands; ++b) p.setValue (k.idx + (b - k.c.band) * bandSize, p.value (k.idx));
        else if (r == 4) p.learnMidi (k.idx);
        else if (r == 5) p.forgetMidi (k.idx);
        else if (r >= 200) p.removeMod (r - 200);
        else if (r > 100) { p.addMod (r - 100, k.idx, 0.25f); k.showSource (r - 100); }
        k.repaint();
    });
}

// =========================================================================== small controls
void Choice::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::raised); g.fillRoundedRectangle (r, 6);
    auto t = getLocalBounds().reduced (9, 0);
    juce::Path tri; const float x = (float) t.getRight() - 4, y = (float) getHeight() * 0.5f; tri.addTriangle (x - 4, y - 2, x + 4, y - 2, x, y + 3); g.setColour (col::dim); g.fillPath (tri); t.removeFromRight (14);
    if (label.isNotEmpty()) { g.setFont (font (12)); g.setColour (col::dim); const int w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (font (12), label)) + 7; g.drawText (label, t.removeFromLeft (w), juce::Justification::centredLeft); }
    g.setColour (col::text); g.setFont (font (13)); g.drawFittedText (paramDefs()[(size_t) idx].text (c.p.value (idx)), t, juce::Justification::centredLeft, 1, 0.75f);
}
void Choice::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition())) return;
    juce::PopupMenu m; const auto& d = paramDefs()[(size_t) idx]; const int now = juce::roundToInt (c.p.value (idx));
    for (int i = (int) d.lo; i <= (int) d.hi; ++i) m.addItem (i + 1, d.text ((float) i), true, i == now);
    juce::Component::SafePointer<Choice> me (this);
    m.showMenuAsync (menuAt (*this), [me] (int r) { if (me != nullptr && r > 0) { me->c.p.newUndoStep(); me->c.p.setValue (me->idx, (float) (r - 1)); me->refresh(); } });
}
void Toggle::paint (juce::Graphics& g)
{
    const bool on = c.p.value (idx) > 0.5f; auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (on ? onCol : col::raised); g.fillRoundedRectangle (r, 6);
    g.setColour (on ? col::bg : col::dim); g.setFont (font (juce::jmin (13.0f, (float) getHeight() * 0.6f), on)); g.drawFittedText (text, getLocalBounds().reduced (3, 0), juce::Justification::centred, 1, 0.75f);
}
void Push::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (lit ? litCol : isMouseOver() && live ? col::line : col::raised); g.fillRoundedRectangle (r, 6);
    g.setColour (lit ? col::bg : live ? col::text : col::dim.withAlpha (0.4f)); g.setFont (font (juce::jmin (13.5f, (float) getHeight() * 0.6f), lit)); g.drawFittedText (text, getLocalBounds().reduced (4, 0), juce::Justification::centred, 1, 0.75f);
}

// =========================================================================== pictures of what a type does
std::vector<float> waveOf (int type, float drive, float chr, float bias, int points)
{
    static Stage st; static bool ready = false; if (! ready) { st.prepare (8192); ready = true; }
    const int period = 440, total = period * 8; std::vector<float> x ((size_t) total);
    for (int i = 0; i < total; ++i) x[(size_t) i] = 0.4f * std::sin (2.0f * kPi * (float) i / (float) period);
    StageSettings s; s.type = type; s.on = true; s.drive = drive; s.chr = chr; s.bias = bias * 0.8f; s.autoGain = false;
    st.reset(); st.begin (s, total); st.setRate (48000); st.process (x.data(), 0, total); st.end();
    std::vector<float> y; float pk = 0.02f; const int from = total - period * 2;
    for (int i = 0; i < points; ++i) { const float v = x[(size_t) (from + i * (period * 2 - 1) / (points - 1))]; y.push_back (v); pk = juce::jmax (pk, std::abs (v)); }
    for (auto& v : y) v /= pk;
    return y;
}
void drawWave (juce::Graphics& g, juce::Rectangle<float> r, const std::vector<float>& w, juce::Colour k, bool withInput)
{
    if (w.size() < 2) return;
    const float h = r.getHeight() * 0.44f, dx = r.getWidth() / (float) (w.size() - 1);
    if (withInput)
    {
        juce::Path in; for (size_t i = 0; i < w.size(); ++i) { const float y = r.getCentreY() - h * std::sin (4.0f * kPi * (float) i / (float) (w.size() - 1)); if (i == 0) in.startNewSubPath (r.getX(), y); else in.lineTo (r.getX() + dx * (float) i, y); }
        g.setColour (col::line.brighter (0.15f)); g.strokePath (in, juce::PathStrokeType (1.2f));
    }
    juce::Path p; for (size_t i = 0; i < w.size(); ++i) { const float y = r.getCentreY() - h * w[i]; if (i == 0) p.startNewSubPath (r.getX(), y); else p.lineTo (r.getX() + dx * (float) i, y); }
    g.setColour (k); g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
}

// =========================================================================== browser
Browser::Browser (Shared& s, juce::String t, std::vector<Item> i, std::function<void()> cl) : c (s), title (t), items (std::move (i)), close (cl), shut ("Close", [this] { close(); }), grid (*this)
{
    groups.add ("All"); for (auto& it : items) groups.addIfNotAlreadyThere (it.group);
    for (int k = 0; k < groups.size(); ++k) addAndMakeVisible (tabs.add (new Push (groups[k], [this, k] { group = k; resized(); })));
    addAndMakeVisible (shut); addAndMakeVisible (view); view.setViewedComponent (&grid, false); view.setScrollBarThickness (10);
    if (c.touch) view.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::all);
}
juce::Rectangle<int> Browser::card() const { return getLocalBounds().reduced (getWidth() > 800 ? 40 : 6, getHeight() > 560 ? 30 : 4); }
void Browser::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.6f)); g.setColour (col::panel); g.fillRoundedRectangle (card().toFloat(), 12);
    g.setColour (col::text); g.setFont (font (17, true)); g.drawText (title, card().reduced (14, 8).removeFromTop (28), juce::Justification::centredLeft);
}
void Browser::resized()
{
    auto r = card().reduced (12, 8); auto top = r.removeFromTop (28); shut.setBounds (top.removeFromRight (70)); r.removeFromTop (8);
    int x = r.getX(), y = r.getY(); const int h = c.touch ? 32 : 26;
    for (int i = 0; i < tabs.size(); ++i)
    {
        const int w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (font (13.5f, true), groups[i])) + 20;
        if (x + w > r.getRight()) { x = r.getX(); y += h + 5; }
        tabs[i]->setBounds (x, y, w, h); tabs[i]->setLit (i == group); x += w + 5;
    }
    r.removeFromTop (y + h - r.getY() + 8); view.setBounds (r); layoutGrid();
}
void Browser::layoutGrid()
{
    cells.clear(); const bool waves = ! items.empty() && ! items[0].wave.empty();
    const int W = view.getWidth() - 12, cols = juce::jmax (1, W / (waves ? 210 : 270)), gap = 6, cw = (W - gap * (cols - 1)) / cols, ch = 54; int y = 0, n = 0; juce::String last; int currentY = -1;
    for (int i = 0; i < (int) items.size(); ++i)
    {
        if (group > 0 && items[(size_t) i].group != groups[group]) continue;
        if (items[(size_t) i].group != last) { if (n % cols) y += ch + gap; n = 0; last = items[(size_t) i].group; cells.push_back ({ -1 - i, { 0, y, W, 22 } }); y += 24; }
        cells.push_back ({ i, { (n % cols) * (cw + gap), y, cw, ch } }); if (items[(size_t) i].current) currentY = y;
        if (++n % cols == 0) y += ch + gap;
    }
    if (n % cols) y += ch + gap;
    grid.setSize (W, y); view.setViewPosition (0, juce::jmax (0, currentY - view.getHeight() / 2)); grid.repaint();
}
int Browser::Grid::at (juce::Point<int> p) const { for (auto& k : b.cells) if (k.first >= 0 && k.second.contains (p)) return k.first; return -1; }
void Browser::Grid::mouseMove (const juce::MouseEvent& e) { const int h = at (e.getPosition()); if (h != hover) { hover = h; repaint(); } }
void Browser::Grid::mouseUp (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() > 8) return;
    const int i = at (e.getPosition()); if (i < 0) return;
    auto f = b.items[(size_t) i].pick; auto done = b.close; if (f) f(); done();
}
void Browser::Grid::paint (juce::Graphics& g)
{
    for (auto& k : b.cells)
    {
        if (! g.getClipBounds().intersects (k.second)) continue;
        if (k.first < 0) { g.setColour (col::dim); g.setFont (font (12.5f, true)); g.drawText (b.items[(size_t) (-1 - k.first)].group, k.second, juce::Justification::centredLeft); continue; }
        auto& it = b.items[(size_t) k.first]; auto r = k.second;
        g.setColour (it.current ? col::hot.withAlpha (0.28f) : k.first == hover ? col::line : col::raised); g.fillRoundedRectangle (r.toFloat(), 7);
        r = r.reduced (9, 5);
        if (! it.wave.empty()) { drawWave (g, r.removeFromRight (46).toFloat().reduced (0, 5), it.wave, col::hot, false); r.removeFromRight (6); }
        g.setColour (col::text); g.setFont (font (14, true)); g.drawFittedText (it.name, r.removeFromTop (17), juce::Justification::centredLeft, 1, 0.8f);
        g.setColour (col::dim); g.setFont (font (11.5f)); g.drawFittedText (it.about, r, juce::Justification::topLeft, 2, 0.85f);
    }
}
}
