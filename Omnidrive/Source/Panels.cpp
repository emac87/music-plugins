#include "Panels.h"
using namespace od;

namespace ui
{
static void card (juce::Graphics& g, juce::Rectangle<int> r) { g.setColour (col::panel); g.fillRoundedRectangle (r.toFloat(), 10); }

// =========================================================================== spectrum
Spectrum::Spectrum (Shared& s) : c (s)
{
    win.resize (4096); for (int i = 0; i < 4096; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * kPi * (float) i / 4095.0f);
    buf.resize (8192); inDb.assign (256, -100); outDb.assign (256, -100);
}
void Spectrum::refresh()
{
    const int pos = c.p.engine.scopePos.load (std::memory_order_acquire);
    const bool moving = pos != lastPos; lastPos = pos;
    const float sr = (float) juce::jmax (8000.0, c.p.getSampleRate());
    auto run = [&] (const std::vector<float>& src, std::vector<float>& db)
    {
        for (int i = 0; i < 4096; ++i) buf[(size_t) i] = moving ? src[(size_t) ((pos - 4096 + i) & (Engine::scopeSize - 1))] * win[(size_t) i] : 0.0f;
        std::fill (buf.begin() + 4096, buf.end(), 0.0f); fft.performFrequencyOnlyForwardTransform (buf.data(), true);
        for (int k = 0; k < 256; ++k)
        {
            const float f0 = 20.0f * std::pow (1000.0f, ((float) k - 0.5f) / 255.0f), f1 = 20.0f * std::pow (1000.0f, ((float) k + 0.5f) / 255.0f);
            const float b0 = f0 * 4096 / sr, b1 = f1 * 4096 / sr; float m = 0;
            if (b1 - b0 < 1.5f) { const float b = juce::jlimit (0.0f, 2046.0f, (b0 + b1) * 0.5f); const int i = (int) b; m = lerp (buf[(size_t) i], buf[(size_t) i + 1], b - (float) i); }
            else for (int i = (int) b0; i <= juce::jmin (2047, (int) b1); ++i) m = juce::jmax (m, buf[(size_t) i]);
            const float d = linToDb (m / 1024.0f) + 4.5f * std::log2 (std::sqrt (f0 * f1) / 1000.0f) * 0.7f;      // tilt so music looks level
            auto& o = db[(size_t) k]; o = d > o ? lerp (o, d, 0.65f) : juce::jmax (-100.0f, juce::jmax (d, o - 1.8f));
        }
    };
    run (c.p.engine.scopeIn, inDb); run (c.p.engine.scopeOut, outDb);
    for (int b = 0; b < numBands; ++b) { const float v = c.p.engine.bandOut[b].exchange (0); bandMeter[b] = juce::jmax (v, bandMeter[b] * 0.85f); }
    repaint();
}
juce::Rectangle<float> Spectrum::bandArea (int b) const
{
    const int n = (int) c.p.value (gBands);
    auto edge = [&] (int i) { const float l = c.p.engine.live[gX1 + i].load(); return xFor (l >= 0 ? paramDefs()[(size_t) (gX1 + i)].from01 (l) : c.p.value (gX1 + i)); };
    const float x0 = b == 0 ? 0.0f : edge (b - 1), x1 = b == n - 1 ? (float) getWidth() : edge (b);
    return { x0, 0, juce::jmax (0.0f, x1 - x0), (float) getHeight() };
}
juce::Rectangle<float> Spectrum::button (int b, int w) const
{
    const auto a = bandArea (b); const float s = c.touch ? 26.0f : 20.0f, total = s * 4 + 9;
    if (a.getWidth() < total + 6) { if (b != c.band) return {}; }
    const float x = juce::jlimit (2.0f, (float) getWidth() - total - 2, a.getCentreX() - total * 0.5f);
    return { x + (float) w * (s + 3), (float) getHeight() - s - 5, s, s };
}
int Spectrum::crossAt (float x) const { const float tol = c.touch ? 16.0f : 6.0f; int best = -1; float bd = tol; for (int i = 0; i < (int) c.p.value (gBands) - 1; ++i) { const float d = std::abs (xFor (c.p.value (gX1 + i)) - x); if (d < bd) { bd = d; best = i; } } return best; }

void Spectrum::paint (juce::Graphics& g)
{
    const int n = (int) c.p.value (gBands), H = getHeight(), W = getWidth();
    juce::Path clip; clip.addRoundedRectangle (getLocalBounds().toFloat(), 10); g.reduceClipRegion (clip);
    g.fillAll (col::panel.darker (0.25f));
    g.setFont (font (10.5f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    { const float x = xFor (f); g.setColour (col::line.withAlpha (0.45f)); g.drawVerticalLine ((int) x, 0, (float) H); g.setColour (col::dim.withAlpha (0.75f)); g.drawText (f >= 1000 ? juce::String ((int) f / 1000) + "k" : juce::String ((int) f), (int) x + 3, 3, 30, 12, juce::Justification::left); }
    bool solo = false; for (int b = 0; b < n; ++b) solo |= c.p.value (bandP (b, bSolo)) > 0.5f;
    auto curve = [&] (const std::vector<float>& db, bool closed) { juce::Path p; for (int k = 0; k < 256; ++k) { const float x = (float) W * (float) k / 255.0f, y = juce::jmap (juce::jlimit (-84.0f, 0.0f, db[(size_t) k]), -84.0f, 0.0f, (float) H, 14.0f); if (k == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); } if (closed) { p.lineTo ((float) W, (float) H); p.lineTo (0, (float) H); p.closeSubPath(); } return p; };
    const auto outFill = curve (outDb, true), outLine = curve (outDb, false);
    for (int b = 0; b < n; ++b)
    {
        const auto a = bandArea (b); const auto k = col::band (b); const bool sel = b == c.band, quiet = c.p.value (bandP (b, bMute)) > 0.5f || (solo && c.p.value (bandP (b, bSolo)) < 0.5f), on = c.p.value (bandP (b, bOn)) > 0.5f;
        juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (a.getSmallestIntegerContainer());
        g.setColour (k.withAlpha (sel ? 0.13f : 0.045f)); g.fillRect (a);
        const auto lc = quiet ? col::dim.withAlpha (0.4f) : on ? k : col::text.withAlpha (0.6f);
        g.setGradientFill (juce::ColourGradient (lc.withAlpha (0.5f), 0, 20, lc.withAlpha (0.05f), 0, (float) H, false)); g.fillPath (outFill);
        g.setColour (lc); g.strokePath (outLine, juce::PathStrokeType (1.6f));
        // level line: drag up and down
        const float lv = c.p.engine.live[bandP (b, bLevel)].load(), db = lv >= 0 ? paramDefs()[(size_t) bandP (b, bLevel)].from01 (lv) : c.p.value (bandP (b, bLevel)), y = levelY (juce::jlimit (-24.0f, 24.0f, db));
        g.setColour (col::text.withAlpha (sel ? 0.95f : 0.4f)); g.fillRoundedRectangle (a.getX() + 6, y - 1, juce::jmax (0.0f, a.getWidth() - 12), 2, 1);
        if (a.getWidth() > 40) { g.fillEllipse (a.getCentreX() - 5, y - 5, 10, 10); if (sel && a.getWidth() > 70) { g.setFont (font (11.5f, true)); g.drawText (paramDefs()[(size_t) bandP (b, bLevel)].text (c.p.value (bandP (b, bLevel))), juce::Rectangle<float> (a.getCentreX() - 40, y - 22, 80, 14), juce::Justification::centred); } }
        // band meter on the left edge
        const float mh = juce::jlimit (0.0f, 1.0f, (linToDb (bandMeter[b]) + 60) / 60) * (float) (H - 34); g.setColour (lc.withAlpha (0.9f)); g.fillRect (a.getX() + 2, (float) H - mh, 3.0f, mh);
    }
    g.setColour (col::text.withAlpha (0.28f)); g.strokePath (curve (inDb, false), juce::PathStrokeType (1.0f));
    for (int b = 0; b < n; ++b)
        for (int w = 0; w < 4; ++w)
        {
            if (w == 3 && n == 1) continue;
            const auto r = button (b, w); if (r.isEmpty()) continue;
            const bool lit = w == 0 ? c.p.value (bandP (b, bOn)) > 0.5f : w == 1 ? c.p.value (bandP (b, bSolo)) > 0.5f : w == 2 ? c.p.value (bandP (b, bMute)) > 0.5f : false;
            const auto k = w == 0 ? col::band (b) : w == 1 ? juce::Colour (0xffffe066) : col::hot;
            g.setColour (lit ? k : col::raised.withAlpha (0.9f)); g.fillRoundedRectangle (r, 5); g.setColour (lit ? col::bg : col::dim); g.setFont (font (r.getHeight() * 0.58f, true));
            if (w == 3) { const auto q = r.reduced (r.getWidth() * 0.34f); g.drawLine ({ q.getTopLeft(), q.getBottomRight() }, 1.8f); g.drawLine ({ q.getTopRight(), q.getBottomLeft() }, 1.8f); }
            else g.drawText (w == 0 ? juce::String (b + 1) : w == 1 ? "S" : "M", r, juce::Justification::centred);
        }
    for (int i = 0; i < n - 1; ++i)
    {
        const float x = bandArea (i).getRight(); const bool hot = dragCross == i || (hoverX >= 0 && crossAt (hoverX) == i);
        g.setColour (col::text.withAlpha (hot ? 1.0f : 0.55f)); g.fillRect (x - (hot ? 1.5f : 0.75f), 0.0f, hot ? 3.0f : 1.5f, (float) H);
        g.fillRoundedRectangle (x - 4, (float) H * 0.3f - 11, 8, 22, 4);
        if (hot || c.touch) { auto t = juce::Rectangle<float> (64, 16).withCentre ({ juce::jlimit (34.0f, (float) W - 34, x), (float) H * 0.3f - 22 }); g.setColour (col::bg.withAlpha (0.8f)); g.fillRoundedRectangle (t, 4); g.setColour (col::text); g.setFont (font (11)); g.drawText (paramDefs()[gX1].text (c.p.value (gX1 + i)), t, juce::Justification::centred); }
    }
    if (hoverX >= 0 && crossAt (hoverX) < 0 && n < numBands && ! c.touch && dragLevel < 0) { g.setColour (col::dim); g.setFont (font (11)); g.drawText ("Double-click to split at " + paramDefs()[gX1].text (juce::jlimit (30.0f, 18000.0f, hzFor (hoverX))), getLocalBounds().reduced (8, 18).removeFromTop (14), juce::Justification::right); }
    g.setColour (col::text.withAlpha (0.35f)); g.setFont (font (11));
}
void Spectrum::mouseMove (const juce::MouseEvent& e) { hoverX = e.position.x; setMouseCursor (crossAt (hoverX) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor); }
void Spectrum::mouseDown (const juce::MouseEvent& e)
{
    dragCross = dragLevel = -1; moved = false; const int n = (int) c.p.value (gBands);
    for (int pass = 0; pass < 2; ++pass)
        for (int b = 0; b < n; ++b) if ((pass == 0) == (b == c.band)) for (int w = 0; w < (n > 1 ? 4 : 3); ++w) if (button (b, w).contains (e.position))
        {
            c.p.newUndoStep();
            if (w == 3) { c.p.removeBand (b); c.band = juce::jlimit (0, n - 2, c.band >= b && c.band > 0 ? c.band - 1 : c.band); }
            else { const int p = bandP (b, w == 0 ? bOn : w == 1 ? bSolo : bMute); c.p.setValue (p, c.p.value (p) > 0.5f ? 0.0f : 1.0f); c.band = b; }
            c.rebuild(); return;
        }
    const int x = crossAt (e.position.x);
    if (x >= 0) { if (e.mods.isPopupMenu()) { crossMenu (x); return; } dragCross = x; c.p.newUndoStep(); c.p.param (gX1 + x)->beginChangeGesture(); return; }
    for (int b = 0; b < n; ++b) if (bandArea (b).contains (e.position))
    {
        if (b != c.band) { c.band = b; c.rebuild(); }
        if (std::abs (e.position.y - levelY (juce::jlimit (-24.0f, 24.0f, c.p.value (bandP (b, bLevel))))) < (c.touch ? 22.0f : 9.0f)) { dragLevel = b; start = c.p.value (bandP (b, bLevel)); c.p.newUndoStep(); c.p.param (bandP (b, bLevel))->beginChangeGesture(); }
        break;
    }
}
void Spectrum::mouseDrag (const juce::MouseEvent& e)
{
    if (std::abs (e.getDistanceFromDragStart()) < 3 && ! moved) return;
    moved = true;
    if (dragCross >= 0)
    {
        const int n = (int) c.p.value (gBands); const float lo = dragCross == 0 ? 30.0f : c.p.value (gX1 + dragCross - 1) * 1.15f, hi = dragCross == n - 2 ? 18000.0f : c.p.value (gX1 + dragCross + 1) / 1.15f;
        auto* p = c.p.param (gX1 + dragCross); p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (lo, juce::jmax (lo, hi), hzFor (e.position.x))));
    }
    if (dragLevel >= 0) { auto* p = c.p.param (bandP (dragLevel, bLevel)); p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (-24.0f, 24.0f, start - (float) e.getDistanceFromDragStartY() / ((float) getHeight() * 0.28f) * 24.0f))); }
}
void Spectrum::mouseUp (const juce::MouseEvent&)
{
    if (dragCross >= 0) { c.p.param (gX1 + dragCross)->endChangeGesture(); if (! moved && c.touch) crossMenu (dragCross); }
    if (dragLevel >= 0) c.p.param (bandP (dragLevel, bLevel))->endChangeGesture();
    dragCross = dragLevel = -1;
}
void Spectrum::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (crossAt (e.position.x) >= 0 || e.position.y > (float) getHeight() - 34) return;
    if (dragLevel >= 0) { c.p.param (bandP (dragLevel, bLevel))->endChangeGesture(); dragLevel = -1; }
    if (std::abs (e.position.y - levelY (c.p.value (bandP (c.band, bLevel)))) < 9) { c.p.setValue (bandP (c.band, bLevel), 0); return; }
    const int b = c.p.splitBandAt (juce::jlimit (30.0f, 18000.0f, hzFor (e.position.x))); if (b >= 0) { c.band = b; c.rebuild(); }
}
void Spectrum::crossMenu (int i)
{
    juce::PopupMenu m; m.addSectionHeader ("Crossover at " + paramDefs()[gX1].text (c.p.value (gX1 + i))); const int s = (int) c.p.value (gS1 + i);
    for (int k = 0; k < 3; ++k) m.addItem (k + 1, paramDefs()[gS1].choices[k], true, k == s);
    m.addSeparator(); m.addItem (10, "Type a frequency..."); m.addItem (11, "Join these two bands");
    juce::Component::SafePointer<Spectrum> me (this);
    m.showMenuAsync (menuAt (*this).withMousePosition(), [me, i] (int r) { if (me == nullptr || r == 0) return; auto& q = *me; q.c.p.newUndoStep(); if (r < 10) q.c.p.setValue (gS1 + i, (float) (r - 1)); else if (r == 10) q.c.typeValue (gX1 + i); else { q.c.p.removeBand (i + 1); q.c.band = juce::jmin (q.c.band, (int) q.c.p.value (gBands) - 1); q.c.rebuild(); } });
}

// =========================================================================== stage card
StageCard::StageCard (Shared& s, int i) : c (s), stage (i), on (s, stageP (0, i, sOn), juce::String (i + 1)), more ("...", [this] { menu(); }), next (">", [this] { const int t = (int) c.p.value (P (sType)); c.p.newUndoStep(); c.p.setValue (P (sType), (float) ((t + 1) % numTypes)); c.p.setValue (P (sOn), 1); }),
    prev ("<", [this] { const int t = (int) c.p.value (P (sType)); c.p.newUndoStep(); c.p.setValue (P (sType), (float) ((t + numTypes - 1) % numTypes)); c.p.setValue (P (sOn), 1); }),
    drive (s, stageP (0, i, sDrive), "Drive", true), chr (s, stageP (0, i, sChar), "Character"), bias (s, stageP (0, i, sBias), "Bias"), tone (s, stageP (0, i, sTone), "Tone"), mix (s, stageP (0, i, sMix), "Mix"), level (s, stageP (0, i, sLevel), "Level")
{
    for (juce::Component* k : std::initializer_list<juce::Component*> { &on, &more, &next, &prev, &drive, &chr, &bias, &tone, &mix, &level }) addAndMakeVisible (k);
    on.setTooltip ("Turn this stage on or off"); more.setTooltip ("Copy, paste, move");
}
void StageCard::bind()
{
    const auto k = col::band (c.band);
    on.set (P (sOn)); on.setOnColour (k);
    drive.set (P (sDrive), "Drive"); bias.set (P (sBias), "Bias"); tone.set (P (sTone), "Tone"); mix.set (P (sMix), "Mix"); level.set (P (sLevel), "Level"); chr.set (P (sChar), typeInfo ((int) c.p.value (P (sType))).character);
    for (auto* q : { &drive, &chr, &bias, &tone, &mix, &level }) q->setAccent (k);
    key[0] = -1; refresh(); repaint();
}
void StageCard::refresh()
{
    auto live = [this] (int p) { const float l = c.p.engine.live[P (p)].load(); return l >= 0 ? paramDefs()[(size_t) P (p)].from01 (l) : c.p.value (P (p)); };
    const float k[4] = { c.p.value (P (sType)), std::round (live (sDrive) * 4) / 4, std::round (live (sChar) * 50) / 50, std::round (live (sBias) * 50) / 50 };
    const bool isOn = c.p.value (P (sOn)) > 0.5f; for (auto* q : { &drive, &chr, &bias, &tone, &mix, &level }) q->setFaded (! isOn);
    if (! std::equal (k, k + 4, key)) { if (k[0] != key[0]) { chr.set (P (sChar), typeInfo ((int) k[0]).character); } std::copy (k, k + 4, key); shape = waveOf ((int) k[0], k[1], k[2], k[3], 90); repaint(); }
}
void StageCard::paint (juce::Graphics& g)
{
    card (g, getLocalBounds()); const bool isOn = c.p.value (P (sOn)) > 0.5f; const auto k = col::band (c.band);
    if (over) { g.setColour (k); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1), 10, 2); }
    const auto& t = typeInfo ((int) c.p.value (P (sType)));
    g.setColour (col::raised); g.fillRoundedRectangle (name.toFloat(), 6);
    auto n = name.reduced (9, 3); g.setColour (isOn ? col::text : col::dim); g.setFont (font (14.5f, true)); g.drawFittedText (t.name, n.removeFromTop (n.getHeight() * 11 / 20), juce::Justification::centredLeft, 1, 0.75f);
    g.setColour (col::dim); g.setFont (font (11)); g.drawText (t.group, n, juce::Justification::centredLeft);
    if (! wave.isEmpty()) { g.setColour (col::bg.withAlpha (0.65f)); g.fillRoundedRectangle (wave.toFloat(), 6); drawWave (g, wave.toFloat().reduced (6, 4), shape, isOn ? k : col::dim.withAlpha (0.5f), true); }
}
void StageCard::resized()
{
    auto r = getLocalBounds().reduced (8); const bool wide = getWidth() > getHeight() * 3 / 2;
    auto top = r.removeFromTop (c.touch ? 40 : 34); on.setBounds (top.removeFromLeft (top.getHeight() - 4).reduced (0, 2)); top.removeFromLeft (5); more.setBounds (top.removeFromRight (c.touch ? 34 : 26).reduced (0, 3)); top.removeFromRight (4);
    const bool arrows = getWidth() >= (c.touch ? 250 : 195); prev.setVisible (arrows); next.setVisible (arrows);
    if (arrows) { next.setBounds (top.removeFromRight (c.touch ? 30 : 20).reduced (0, 3)); top.removeFromRight (2); prev.setBounds (top.removeFromRight (c.touch ? 30 : 20).reduced (0, 3)); top.removeFromRight (4); } name = top; r.removeFromTop (6);
    if (wide)
    {
        wave = r.removeFromLeft (juce::jmin (r.getWidth() / 5, 170)); r.removeFromLeft (6); const int w = r.getWidth() / 13; drive.setBounds (r.removeFromLeft (w * 3));
        for (auto* k : { &chr, &bias, &tone, &mix, &level }) k->setBounds (r.removeFromLeft (w * 2).reduced (1, juce::jmax (0, (r.getHeight() - 100) / 2)));
    }
    else
    {
        wave = r.removeFromTop (juce::jlimit (0, 90, r.getHeight() - 158)); if (wave.getHeight() < 22) wave = {}; else r.removeFromTop (5);
        auto a = r.removeFromTop (r.getHeight() * 11 / 20); drive.setBounds (a.removeFromLeft (a.getWidth() * 3 / 5)); chr.setBounds (a.reduced (0, a.getHeight() / 9));
        const int w = r.getWidth() / 4; for (auto* k : { &bias, &tone, &mix, &level }) k->setBounds (r.removeFromLeft (w));
    }
}
void StageCard::mouseDrag (const juce::MouseEvent& e) { if (e.getDistanceFromDragStart() > 10 && ! c.touch) if (auto* d = juce::DragAndDropContainer::findParentDragContainerFor (this)) if (! d->isDragAndDropActive()) d->startDragging ("stage:" + juce::String (stage), this, juce::ScaledImage (createComponentSnapshot (getLocalBounds().removeFromTop (44))), true); }
void StageCard::mouseUp (const juce::MouseEvent& e) { if (e.getDistanceFromDragStart() < 8 && (name.contains (e.getPosition()) || wave.contains (e.getPosition()))) { if (e.mods.isPopupMenu()) menu(); else c.chooseType (c.band, stage); } }
void StageCard::menu()
{
    juce::PopupMenu m; m.addItem (1, "Choose a distortion..."); m.addSeparator(); m.addItem (2, "Move earlier", stage > 0); m.addItem (3, "Move later", stage < numStages - 1); m.addSeparator(); m.addItem (4, "Copy stage"); m.addItem (5, "Paste stage", c.p.stageClipboard.isValid());
    juce::Component::SafePointer<StageCard> me (this);
    m.showMenuAsync (menuAt (more), [me] (int r) { if (me == nullptr) return; auto& q = *me; auto& p = q.c.p; if (r == 1) q.c.chooseType (q.c.band, q.stage); else if (r == 2 || r == 3) { const int to = q.stage + (r == 2 ? -1 : 1); p.swapStages (q.c.band, q.stage, to); q.c.stage = to; q.c.rebuild(); } else if (r == 4) p.copyToClipboard (q.P (0), sCount, p.stageClipboard); else if (r == 5) p.pasteFromClipboard (q.P (0), p.stageClipboard); });
}

// =========================================================================== stages
StagesPanel::StagesPanel (Shared& s) : c (s), routing (s, bandP (0, bRouting), "Order")
{
    for (int i = 0; i < numStages; ++i) { addAndMakeVisible (cards.add (new StageCard (s, i))); addChildComponent (tabs.add (new Push (juce::String (i + 1), [this, i] { c.stage = i; c.rebuild(); }))); }
    addAndMakeVisible (routing);
}
void StagesPanel::bind (bool one)
{
    single = one; routing.set (bandP (c.band, bRouting));
    for (int i = 0; i < numStages; ++i) { cards[i]->setVisible (! one || i == c.stage); tabs[i]->setVisible (one); cards[i]->bind(); }
    refresh(); resized(); repaint();
}
void StagesPanel::refresh()
{
    if (single) for (int i = 0; i < numStages; ++i) { const bool isOn = c.p.value (stageP (c.band, i, sOn)) > 0.5f; tabs[i]->setText (juce::String (i + 1) + (isOn ? "  " + juce::String (typeInfo ((int) c.p.value (stageP (c.band, i, sType))).name) : juce::String ("  off"))); tabs[i]->setLit (i == c.stage, col::band (c.band)); }
}
void StagesPanel::paint (juce::Graphics& g)
{
    if (single) return;
    auto r = getLocalBounds().removeFromTop (28); g.setColour (col::text); g.setFont (font (14, true)); g.drawText ("Band " + juce::String (c.band + 1) + " stack", r.withTrimmedLeft (4), juce::Justification::centredLeft);
    static const char* help[] = { "1, then 2, then 3, then 4", "all four side by side", "1 then 2, next to 3 then 4", "1 then 2 on the middle, 3 then 4 on the sides" };
    g.setColour (col::dim); g.setFont (font (12)); g.drawText (help[juce::jlimit (0, 3, (int) c.p.value (bandP (c.band, bRouting)))], r.withTrimmedLeft (110).withTrimmedRight (170), juce::Justification::centredLeft);
}
void StagesPanel::resized()
{
    auto r = getLocalBounds();
    if (single)
    {
        auto t = r.removeFromTop (34); routing.setBounds (t.removeFromRight (juce::jmin (130, t.getWidth() / 3)).reduced (0, 1)); t.removeFromRight (4); const int w = t.getWidth() / 4; for (auto* k : tabs) k->setBounds (t.removeFromLeft (w).reduced (1)); r.removeFromTop (4);
        for (auto* k : cards) k->setBounds (r.withHeight (juce::jmin (r.getHeight(), 420)));
    }
    else { routing.setBounds (r.removeFromTop (28).removeFromRight (160).reduced (0, 1)); r.removeFromTop (4); const int gap = 7, w = (r.getWidth() - gap * 3) / 4; for (auto* k : cards) { k->setBounds (r.removeFromLeft (w)); r.removeFromLeft (gap); } }
}

// =========================================================================== band
static const struct { int p; const char* name; } bandKnobs[] = { { bDyn, "Dynamics" }, { bFbAmt, "Feedback" }, { bFbFreq, "FB Freq" }, { bDrivePan, "Drive Pan" }, { bFiltFreq, "Filter" }, { bFiltRes, "Reso" }, { bWidth, "Width" }, { bLevelPan, "Pan" },
                                                                 { bBass, "Bass" }, { bMid, "Mid" }, { bTreble, "Treble" }, { bPresence, "Presence" }, { bLevel, "Level" }, { bMix, "Mix" } };
BandPanel::BandPanel (Shared& s) : c (s), filter (s, bandP (0, bFiltType), "Filter"), post (s, bandP (0, bFiltPost), "After stages"), link ("Link bands", [this] { c.linkBands = ! c.linkBands; refresh(); }), more ("...", [this]
{
    juce::PopupMenu m; m.addItem (1, "Copy band"); m.addItem (2, "Paste band", c.p.bandClipboard.isValid()); m.addItem (3, "Split this band in two", c.p.value (gBands) < numBands); m.addItem (4, "Remove band", c.p.value (gBands) > 1);
    juce::Component::SafePointer<BandPanel> me (this);
    m.showMenuAsync (menuAt (more), [me] (int r) { if (me == nullptr) return; auto& q = *me; auto& p = q.c.p; const int b = q.c.band, n = (int) p.value (gBands);
        if (r == 1) p.copyToClipboard (bandP (b, 0), bandSize, p.bandClipboard); else if (r == 2) p.pasteFromClipboard (bandP (b, 0), p.bandClipboard);
        else if (r == 3) { const float lo = b == 0 ? 20.0f : p.value (gX1 + b - 1), hi = b == n - 1 ? 20000.0f : p.value (gX1 + b); const int nb = p.splitBandAt (std::sqrt (lo * hi)); if (nb >= 0) q.c.band = nb; }
        else if (r == 4) { p.removeBand (b); q.c.band = juce::jmax (0, b - 1); } q.c.rebuild(); });
})
{
    for (auto& k : bandKnobs) addAndMakeVisible (knobs.add (new Knob (s, bandP (0, k.p), k.name)));
    addAndMakeVisible (filter); addAndMakeVisible (post); addAndMakeVisible (link); addAndMakeVisible (more); link.setTooltip ("Turning a knob moves it in every band");
}
void BandPanel::bind() { for (int i = 0; i < knobs.size(); ++i) { knobs[i]->set (P (bandKnobs[i].p), bandKnobs[i].name); knobs[i]->setAccent (col::band (c.band)); } filter.set (P (bFiltType)); post.set (P (bFiltPost)); post.setOnColour (col::band (c.band)); refresh(); repaint(); }
void BandPanel::refresh() { link.setLit (c.linkBands); const bool f = (int) c.p.value (P (bFiltType)) == 0; for (int i : { 4, 5 }) knobs[i]->setFaded (f); knobs[2]->setFaded (c.p.value (P (bFbAmt)) < 0.001f); }
void BandPanel::paint (juce::Graphics& g) { card (g, getLocalBounds()); g.setColour (col::band (c.band)); g.setFont (font (14, true)); g.drawText ("Band " + juce::String (c.band + 1), getLocalBounds().reduced (12, 8).removeFromTop (24), juce::Justification::centredLeft); }
int BandPanel::heightFor (int w) const { const int cols = w > 620 ? 7 : w > 300 ? 4 : 3; return 84 + (14 + cols - 1) / cols * 92; }
void BandPanel::resized()
{
    auto r = getLocalBounds().reduced (8); auto top = r.removeFromTop (26); top.removeFromLeft (66); more.setBounds (top.removeFromRight (30)); top.removeFromRight (4); link.setBounds (top.removeFromRight (86)); r.removeFromTop (5);
    auto f = r.removeFromTop (c.touch ? 32 : 26); post.setBounds (f.removeFromRight (94)); f.removeFromRight (5); filter.setBounds (f); r.removeFromTop (5);
    const int cols = getWidth() > 620 ? 7 : getHeight() < 330 && getWidth() > 260 ? 5 : 4, n = knobs.size(), rows = (n + cols - 1) / cols, h = juce::jmin (112, r.getHeight() / rows), w = r.getWidth() / cols;
    for (int i = 0; i < n; ++i) knobs[i]->setBounds (r.getX() + (i % cols) * w + (i / cols == rows - 1 ? (cols * rows - n) * w / 2 : 0), r.getY() + (i / cols) * h, w, h - 3);
}

// =========================================================================== modulation
void Chip::paint (juce::Graphics& g)
{
    const auto k = col::source (source); auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (sel ? k.withAlpha (0.28f) : col::raised); g.fillRoundedRectangle (r, 6); if (sel) { g.setColour (k); g.drawRoundedRectangle (r, 6, 1.2f); }
    bool used = false; for (int i = 0; i < numModSlots; ++i) used |= c.p.modSource (i) == source;
    const float d = 12; auto o = juce::Rectangle<float> (d, d).withCentre ({ r.getX() + 13, r.getCentreY() }); g.setColour (k.withAlpha (0.35f)); g.drawEllipse (o, 1.4f); if (used) { const float s = d * (0.25f + 0.7f * std::abs (shown)); g.setColour (k); g.fillEllipse (o.withSizeKeepingCentre (s, s)); }
    g.setColour (col::text); g.setFont (font (12.5f, sel)); g.drawFittedText (text, getLocalBounds().withTrimmedLeft (22).withTrimmedRight (2), juce::Justification::centredLeft, 1, 0.65f);
}
void Chip::mouseDrag (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() < 6) return;
    if (auto* d = juce::DragAndDropContainer::findParentDragContainerFor (this)) if (! d->isDragAndDropActive())
    { juce::Image im (juce::Image::ARGB, 44, 44, true); juce::Graphics g (im); g.setColour (col::source (source).withAlpha (0.35f)); g.fillEllipse (2, 2, 40, 40); g.setColour (col::source (source)); g.fillEllipse (14, 14, 16, 16); d->startDragging ("mod:" + juce::String (source), this, juce::ScaledImage (im), true); }
}

void SourceView::refresh() { const float v = c.p.engine.sourceValue[c.source].load(); std::rotate (hist.begin(), hist.begin() + 1, hist.end()); hist.back() = v; repaint(); }
void SourceView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat(); g.setColour (col::bg.withAlpha (0.65f)); g.fillRoundedRectangle (r, 7); const auto k = col::source (c.source); r = r.reduced (6, 6); auto& p = c.p;
    const int l = c.source - msLfo1; const bool isLfo = l >= 0 && l < numLfos;
    if (isLfo)
    {
        auto v = [&] (int q) { return p.value (lfoP (l, q)); }; const int shape = (int) v (lShape); const float mid = r.getCentreY(), hh = r.getHeight() * 0.45f;
        g.setColour (col::line); g.drawHorizontalLine ((int) mid, r.getX(), r.getRight());
        auto warp = [&] (float ph) { const float b = v (lBalance); return ph < b ? ph / b * 0.5f : 0.5f + (ph - b) / (1 - b) * 0.5f; };
        auto gl = [] (float a, float b, float t, float q) { if (q <= 0.001f || t < 1 - q) return a; const float x = (t - (1 - q)) / q; return a + (b - a) * x * x * (3 - 2 * x); };
        const float G = v (lGlide); const int n = (int) v (lSteps); float ry[9]; juce::Random rr (7 + l); for (float& q : ry) q = rr.nextFloat() * 2 - 1;
        auto f = [&] (float ph) -> float { const float g01 = juce::jlimit (0.0f, 1.0f, G); switch (shape) { case lsSine: return std::sin (2 * kPi * ph); case lsTriangle: return ph < .25f ? 4 * ph : ph < .75f ? 2 - 4 * ph : 4 * ph - 4; case lsSawUp: return 2 * ph - 1; case lsSawDown: return 1 - 2 * ph; case lsSquare: return ph < .5f ? gl (1, -1, ph * 2, g01) : gl (-1, 1, ph * 2 - 1, g01);
            case lsRandom: case lsSmooth: { const float x = ph * 7.999f; const int i = (int) x; return gl (ry[i], ry[i + 1], x - (float) i, shape == lsSmooth ? 1 : g01); } case lsDrift: return 0.6f * std::sin (ph * 17 + ry[0]) * std::sin (ph * 7.3f + ry[1]) + 0.3f * std::sin (ph * 41);
            default: { const float x = ph * (float) n; const int i = juce::jmin ((int) x, n - 1); return gl (p.step (l, i), p.step (l, (i + 1) % n), x - (float) i, juce::jlimit (0.0f, 1.0f, G + p.stepGlide (l, i))); } } };
        if (shape == lsSteps) for (int i = 0; i < n; ++i)
        {
            const float w = r.getWidth() / (float) n, x = r.getX() + w * (float) i, y = mid - hh * p.step (l, i); g.setColour (k.withAlpha (0.25f)); g.fillRect (x + 1, juce::jmin (y, mid), w - 2, std::abs (y - mid));
            g.setColour (col::line); g.fillRoundedRectangle (x + 2, r.getBottom() - 5, w - 4, 5, 2); g.setColour (k.withAlpha (0.7f)); g.fillRoundedRectangle (x + 2, r.getBottom() - 5, (w - 4) * p.stepGlide (l, i), 5, 2);
        }
        juce::Path q; const int W = (int) r.getWidth(); for (int i = 0; i <= W; ++i) { const float y = mid - hh * f (juce::jmin (0.9999f, warp ((float) i / (float) W))); if (i == 0) q.startNewSubPath (r.getX(), y); else q.lineTo (r.getX() + (float) i, y); } g.setColour (k); g.strokePath (q, juce::PathStrokeType (1.8f));
        const float px = r.getX() + r.getWidth() * p.engine.lfoPhase[l].load(); const float y = v (lUni) > 0.5f ? p.engine.sourceValue[c.source].load() * 2 - 1 : p.engine.sourceValue[c.source].load(); g.setColour (col::text.withAlpha (0.35f)); g.drawVerticalLine ((int) px, r.getY(), r.getBottom()); g.setColour (col::text); g.fillEllipse (px - 4, mid - hh * y - 4, 8, 8);
        if (shape == lsSteps && r.getWidth() > 420) { g.setColour (col::dim); g.setFont (font (10.5f)); g.drawText ("Draw the steps. Bottom strip: glide", r, juce::Justification::topRight); }
        return;
    }
    const int e = c.source - msEnv1;
    if (e >= 0 && e < numEnvs)
    {
        auto v = [&] (int q) { return paramDefs()[(size_t) envP (e, q)].to01 (p.value (envP (e, q))); }; const float u = r.getWidth() / 4, b = r.getBottom(), t = r.getY() + 4, s = b - (b - t) * p.value (envP (e, nSustain)); float x = r.getX(); juce::Path q; q.startNewSubPath (x, b); x += u * v (nAttack) + 2; q.lineTo (x, t); const float dx = u * v (nDecay) + 3; q.quadraticTo (x + dx * 0.25f, s, x + dx, s); x += dx + u * 0.6f; q.lineTo (x, s); const float rx = u * v (nRelease) + 3; q.quadraticTo (x + rx * 0.25f, b, x + rx, b); g.setColour (k); g.strokePath (q, juce::PathStrokeType (2));
    }
    juce::Path h; bool neg = c.source == msPitchBend; for (size_t i = 0; i < hist.size(); ++i) { const float x = r.getX() + r.getWidth() * (float) i / (float) (hist.size() - 1), y = r.getBottom() - r.getHeight() * (neg ? hist[i] * 0.5f + 0.5f : juce::jlimit (0.0f, 1.0f, hist[i])); if (i == 0) h.startNewSubPath (x, y); else h.lineTo (x, y); } g.setColour (k.withAlpha (e >= 0 && e < numEnvs ? 0.4f : 1.0f)); g.strokePath (h, juce::PathStrokeType (1.5f));
}
void SourceView::mouseDrag (const juce::MouseEvent& e)
{
    const int l = c.source - msLfo1; if (l < 0 || l >= numLfos || (int) c.p.value (lfoP (l, lShape)) != lsSteps) return;
    const int n = (int) c.p.value (lfoP (l, lSteps)); const float w = ((float) getWidth() - 12) / (float) n, x = e.position.x - 6; const int i = juce::jlimit (0, n - 1, (int) (x / w));
    if (glide) c.p.setStepGlide (l, i, juce::jlimit (0.0f, 1.0f, x / w - (float) i)); else { float v = ((float) getHeight() * 0.5f - e.position.y) / (((float) getHeight() - 12) * 0.45f); if (std::abs (v) < 0.05f) v = 0; c.p.setStep (l, i, juce::jlimit (-1.0f, 1.0f, v)); }
}

Connections::Connections (Shared& s) : c (s) { addAndMakeVisible (view); view.setViewedComponent (&holder, false); view.setScrollBarThickness (8); if (s.touch) view.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::nonHover); }
void Connections::rebuildRows() { rows.clear(); for (int i = 0; i < numModSlots; ++i) if (c.p.modSource (i) > 0 && c.p.modDest (i) >= 0) holder.addAndMakeVisible (rows.add (new Row (*this, i))); resized(); repaint(); }
void Connections::refresh() { juce::String k; for (int i = 0; i < numModSlots; ++i) k << c.p.modSource (i) << "," << c.p.modDest (i) << ";"; if (k != key) { key = k; rebuildRows(); } }
void Connections::resized() { auto r = getLocalBounds().withTrimmedTop (20); view.setBounds (r); const int h = c.touch ? 40 : 28; holder.setSize (r.getWidth() - 9, rows.size() * h); for (int i = 0; i < rows.size(); ++i) rows[i]->setBounds (0, i * h, holder.getWidth(), h - 3); }
void Connections::paint (juce::Graphics& g)
{
    g.setColour (col::dim); g.setFont (font (12, true)); g.drawText ("What moves what", getLocalBounds().removeFromTop (18), juce::Justification::centredLeft);
    if (rows.isEmpty()) { g.setFont (font (12.5f)); g.drawFittedText (c.touch ? "Nothing yet. Hold a finger on any knob and choose \"Move it with\"." : "Nothing yet. Drag LFO 1 (or any source) onto a knob, or right-click a knob.", getLocalBounds().withTrimmedTop (24).removeFromTop (54), juce::Justification::topLeft, 3); }
}
void Connections::Row::refresh() { const float v = o.c.p.value (modBase + slot); if (v != shown) { shown = v; repaint(); } }
void Connections::Row::paint (juce::Graphics& g)
{
    const int s = o.c.p.modSource (slot), d = o.c.p.modDest (slot); if (s <= 0 || d < 0) return; const auto k = col::source (s); auto r = getLocalBounds(); const float v = o.c.p.value (modBase + slot);
    g.setColour (col::raised); g.fillRoundedRectangle (r.toFloat(), 5); auto x = r.removeFromRight (r.getHeight()).toFloat(); const float mx = r.toFloat().getCentreX(), w = (float) r.getWidth() * 0.5f * v;
    const float by = (float) getHeight() - 4; g.setColour (col::line); g.fillRoundedRectangle (6, by, (float) r.getWidth() - 12, 3, 1.5f); g.setColour (k); g.fillRect (juce::jmin (mx, mx + w), by, std::abs (w), 3.0f); g.fillEllipse (mx + w * 0.97f - 3, by - 2, 6, 6);
    const auto nm = s >= msMacro1 && s <= msMacro4 ? o.c.p.macroName (s - msMacro1) : modSourceNames()[s];
    auto t = r.reduced (8, 0); g.setFont (font (12, true)); g.drawFittedText (nm, t.removeFromLeft (t.getWidth() * 3 / 10), juce::Justification::centredLeft, 1, 0.7f); g.setColour (col::dim); g.setFont (font (12)); g.drawText (paramDefs()[(size_t) (modBase + slot)].text (v), t.removeFromRight (42), juce::Justification::centredRight); g.setColour (col::text);
    g.drawFittedText (paramDefs()[(size_t) d].name, t, juce::Justification::centredLeft, 1, 0.65f);
    x = x.withSizeKeepingCentre (8, 8); g.setColour (col::dim); g.drawLine ({ x.getTopLeft(), x.getBottomRight() }, 1.5f); g.drawLine ({ x.getTopRight(), x.getBottomLeft() }, 1.5f);
}
void Connections::Row::mouseDown (const juce::MouseEvent& e) { dragging = false; if (e.x < getWidth() - getHeight()) { start = o.c.p.value (modBase + slot); o.c.p.newUndoStep(); o.c.p.param (modBase + slot)->beginChangeGesture(); dragging = true; } }
void Connections::Row::mouseDrag (const juce::MouseEvent& e) { if (dragging) { auto* p = o.c.p.param (modBase + slot); p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (-1.0f, 1.0f, start + (float) e.getDistanceFromDragStartX() / (float) getWidth() * 2))); refresh(); } }
void Connections::Row::mouseUp (const juce::MouseEvent& e) { if (dragging) { o.c.p.param (modBase + slot)->endChangeGesture(); if (e.getDistanceFromDragStart() < 4) { o.c.source = o.c.p.modSource (slot); const int d = o.c.p.modDest (slot); if (d >= bandBase && d < lfoBase) o.c.band = juce::jmin ((d - bandBase) / bandSize, (int) o.c.p.value (gBands) - 1); juce::MessageManager::callAsync ([f = o.c.rebuild] { f(); }); } } else { o.c.p.newUndoStep(); o.c.p.removeMod (slot); } }

MotionPanel::MotionPanel (Shared& s) : c (s), view (s), list (s)
{
    static const struct { int s; const char* n; } k[] = { { msLfo1, "LFO 1" }, { msLfo2, "LFO 2" }, { msLfo3, "LFO 3" }, { msLfo4, "LFO 4" }, { msFol1, "Follow 1" }, { msFol2, "Follow 2" }, { msEnv1, "Env 1" }, { msEnv2, "Env 2" } };
    for (auto& q : k) addAndMakeVisible (chips.add (new Chip (s, q.s, q.n)));
    addAndMakeVisible (view); addAndMakeVisible (list); bind();
}
void MotionPanel::bind()
{
    knobs.clear(); choices.clear(); toggles.clear(); const auto k = col::source (c.source);
    auto kn = [&] (int p, const char* n) { auto* q = knobs.add (new Knob (c, p, n)); q->setAccent (k); addAndMakeVisible (q); }; auto ch = [&] (int p, const char* n) { addAndMakeVisible (choices.add (new Choice (c, p, n))); }; auto to = [&] (int p, const char* n) { addAndMakeVisible (toggles.add (new Toggle (c, p, n, k))); };
    if (c.source >= msLfo1 && c.source <= msLfo4) { const int i = c.source - msLfo1; ch (lfoP (i, lShape), "Shape"); ch (lfoP (i, lSync), "Speed"); ch (lfoP (i, lTrig), "Restart"); ch (lfoP (i, lSteps), "Steps"); to (lfoP (i, lUni), "Up only"); to (lfoP (i, lOneShot), "One shot"); kn (lfoP (i, lRate), "Free Rate"); kn (lfoP (i, lGlide), "Glide"); kn (lfoP (i, lBalance), "Balance"); kn (lfoP (i, lPhase), "Phase"); }
    else if (c.source == msFol1 || c.source == msFol2) { const int i = c.source - msFol1; ch (folP (i, fSource), "Listen to"); ch (folP (i, fMode), "Follow"); kn (folP (i, fAttack), "Attack"); kn (folP (i, fRelease), "Release"); kn (folP (i, fGain), "Gain"); }
    else if (c.source == msEnv1 || c.source == msEnv2) { const int i = c.source - msEnv1; ch (envP (i, nSource), "Started by"); kn (envP (i, nThresh), "Threshold"); kn (envP (i, nAttack), "Attack"); kn (envP (i, nDecay), "Decay"); kn (envP (i, nSustain), "Sustain"); kn (envP (i, nRelease), "Release"); }
    resized(); repaint();
}
void MotionPanel::paint (juce::Graphics& g) { card (g, getLocalBounds()); }
void MotionPanel::resized()
{
    auto r = getLocalBounds().reduced (8); const bool thin = getWidth() < 560, narrow = thin && getHeight() > 300; const int ch = c.touch ? 32 : 25, cols = thin ? 4 : chips.size();
    for (int i = 0; i < chips.size(); ++i) { const int w = r.getWidth() / cols; chips[i]->setBounds (r.getX() + (i % cols) * w, r.getY() + (i / cols) * (ch + 3), w - 4, ch); } r.removeFromTop (((chips.size() + cols - 1) / cols) * (ch + 3) + 4);
    juce::Rectangle<int> left; if (narrow) { left = r.removeFromTop (juce::jmin (r.getHeight() * 3 / 5, 300)); r.removeFromTop (6); } else { list.setBounds (r.removeFromRight (r.getWidth() * 37 / 100)); r.removeFromRight (10); left = r; } if (narrow) list.setBounds (r);
    const int boxes = choices.size() + (toggles.size() + 1) / 2, bh = c.touch ? 30 : 24;
    if (boxes > 0)
    {
        if (narrow) { const int w = left.getWidth() / 2; int i = 0; auto place = [&] (juce::Component* k) { k->setBounds (left.getX() + (i % 2) * w, left.getY() + (i / 2) * (bh + 4), w - 4, bh); ++i; }; for (auto* k : choices) place (k); for (auto* k : toggles) place (k); left.removeFromTop ((i + 1) / 2 * (bh + 4)); }
        else { auto a = left.removeFromLeft (juce::jlimit (130, 185, left.getWidth() * 3 / 10)); left.removeFromLeft (8); const int h = juce::jmin (bh + 4, a.getHeight() / boxes); for (auto* k : choices) k->setBounds (a.removeFromTop (h).withTrimmedBottom (4)); if (! toggles.isEmpty()) { auto t = a.removeFromTop (h).withTrimmedBottom (4); const int w = t.getWidth() / toggles.size(); for (auto* k : toggles) k->setBounds (t.removeFromLeft (w).reduced (1, 0)); } }
    }
    if (! knobs.isEmpty()) { auto k = left.removeFromBottom (juce::jlimit (62, 84, left.getHeight() / 2)); const int w = juce::jmin (90, k.getWidth() / knobs.size()); k = k.withSizeKeepingCentre (w * knobs.size(), k.getHeight()); for (auto* q : knobs) q->setBounds (k.removeFromLeft (w)); left.removeFromBottom (4); }
    view.setBounds (left);
}

// =========================================================================== macros and XY
void XYPad::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat(); g.setColour (col::bg.withAlpha (0.7f)); g.fillRoundedRectangle (r, 8); r = r.reduced (9); g.setColour (col::line.withAlpha (0.6f)); for (int i = 1; i < 4; ++i) { g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / 4), r.getY(), r.getBottom()); g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / 4), r.getX(), r.getRight()); }
    const auto k = col::source (msXyX); const float px = r.getX() + r.getWidth() * c.p.value (xyBase), py = r.getBottom() - r.getHeight() * c.p.value (xyBase + 1); g.setGradientFill (juce::ColourGradient (k.withAlpha (0.4f), px, py, k.withAlpha (0.0f), px + 60, py, true)); g.fillEllipse (px - 60, py - 60, 120, 120); g.setColour (k); g.fillEllipse (px - 8, py - 8, 16, 16); g.setColour (col::text); g.drawEllipse (px - 8, py - 8, 16, 16, 1.5f);
}
void XYPad::mouseDown (const juce::MouseEvent& e) { c.p.newUndoStep(); for (int i : { 0, 1 }) c.p.param (xyBase + i)->beginChangeGesture(); mouseDrag (e); }
void XYPad::mouseDrag (const juce::MouseEvent& e) { auto r = getLocalBounds().toFloat().reduced (9); c.p.param (xyBase)->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (e.position.x - r.getX()) / r.getWidth())); c.p.param (xyBase + 1)->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight())); refresh(); }
void XYPad::mouseUp (const juce::MouseEvent&) { for (int i : { 0, 1 }) c.p.param (xyBase + i)->endChangeGesture(); }

PlayPanel::PlayPanel (Shared& s) : c (s), pad (s), cx (s, msXyX, "Across"), cy (s, msXyY, "Up")
{
    for (int i = 0; i < numMacros; ++i) { auto* k = macros.add (new Knob (s, macroBase + i, {}, true)); k->setAccent (col::text); addAndMakeVisible (k); addAndMakeVisible (names.add (new Name (*this, i))); } addAndMakeVisible (pad); addAndMakeVisible (cx); addAndMakeVisible (cy);
}
void PlayPanel::refresh() { if (version != c.p.stateVersion.load()) { version = c.p.stateVersion.load(); for (int i = 0; i < numMacros; ++i) { bool used = false; for (int s = 0; s < numModSlots; ++s) used |= c.p.modSource (s) == msMacro1 + i; macros[i]->setFaded (! used); names[i]->repaint(); } } }
void PlayPanel::paint (juce::Graphics& g) { card (g, getLocalBounds()); }
void PlayPanel::resized()
{
    auto r = getLocalBounds().reduced (8); const bool wide = getWidth() > getHeight() * 21 / 20; auto a = wide ? r.removeFromLeft (r.getWidth() * 55 / 100) : r.removeFromTop (juce::jmin (r.getHeight() / 2, 230)); if (wide) r.removeFromLeft (8); else r.removeFromTop (8);
    const int cw = a.getWidth() / 2, ch = a.getHeight() / 2; for (int i = 0; i < 4; ++i) { auto q = juce::Rectangle<int> (a.getX() + (i % 2) * cw, a.getY() + (i / 2) * ch, cw, ch).reduced (2); macros[i]->setBounds (q); names[i]->setBounds (q.removeFromTop (17)); names[i]->toFront (false); }
    auto b = r.removeFromBottom (c.touch ? 30 : 24); cx.setBounds (b.removeFromLeft (b.getWidth() / 2).reduced (1, 0)); cy.setBounds (b.reduced (1, 0)); r.removeFromBottom (4); pad.setBounds (r);
}
void PlayPanel::Name::paint (juce::Graphics& g) { g.setColour (col::panel); g.fillRect (getLocalBounds()); g.setColour (col::text); g.setFont (font (12.5f, true)); g.drawFittedText (o.c.p.macroName (i), getLocalBounds(), juce::Justification::centred, 1, 0.7f); }
void PlayPanel::Name::mouseDrag (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() < 6) return; if (auto* d = juce::DragAndDropContainer::findParentDragContainerFor (this)) if (! d->isDragAndDropActive()) { juce::Image im (juce::Image::ARGB, 44, 44, true); juce::Graphics g (im); g.setColour (juce::Colours::white.withAlpha (0.3f)); g.fillEllipse (2, 2, 40, 40); g.setColour (juce::Colours::white); g.fillEllipse (14, 14, 16, 16); d->startDragging ("mod:" + juce::String (msMacro1 + i), this, juce::ScaledImage (im), true); }
}
void PlayPanel::Name::mouseDoubleClick (const juce::MouseEvent&)
{
    auto* w = new juce::AlertWindow ("Name this macro", {}, juce::MessageBoxIconType::NoIcon); w->addTextEditor ("n", o.c.p.macroName (i)); w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey)); juce::Component::SafePointer<Name> me (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([me, w] (int r) { if (me != nullptr && r == 1) { me->o.c.p.setMacroName (me->i, w->getTextEditorContents ("n").trim()); me->repaint(); } }), true);
}

// =========================================================================== output
OutputPanel::OutputPanel (Shared& s) : c (s), in (s, gInput, "Input"), mix (s, gMix, "Mix"), out (s, gOutput, "Output"), safety (s, gSafety), channel (s, gChannel), autoGain (s, gAutoGain, "Auto gain"), delta (s, gDelta, "Difference"), freeFb (s, gFreeFb, "Wild feedback"), bypass (s, gBypass, "Bypass")
{
    for (juce::Component* k : std::initializer_list<juce::Component*> { &in, &mix, &out, &safety, &channel, &autoGain, &delta, &freeFb, &bypass }) addAndMakeVisible (k);
    for (auto* k : { &in, &mix, &out }) k->setAccent (col::text); autoGain.setTooltip ("Keeps the loudness the same when you add drive"); delta.setTooltip ("Hear only what Omnidrive adds"); freeFb.setTooltip ("Lets feedback howl on its own");
}
void OutputPanel::refresh() { auto& e = c.p.engine; std::atomic<float>* a[4] = { &e.peakIn[0], &e.peakIn[1], &e.peakOut[0], &e.peakOut[1] }; for (int i = 0; i < 4; ++i) m[i] = juce::jmax (a[i]->exchange (0), m[i] * 0.87f); lim = e.limiterDb.load(); repaint (meters); }
void OutputPanel::paint (juce::Graphics& g)
{
    card (g, getLocalBounds()); auto r = meters.toFloat(); const float w = (r.getWidth() - 12) / 4; const float H = r.getHeight() - 13;
    for (int i = 0; i < 4; ++i) { auto b = juce::Rectangle<float> (r.getX() + (float) i * (w + 2) + (i > 1 ? 6 : 0), r.getY(), w, H); g.setColour (col::bg); g.fillRoundedRectangle (b, 2); const float h = H * juce::jlimit (0.0f, 1.0f, (linToDb (m[i]) + 54) / 57); g.setColour (m[i] >= 0.995f ? juce::Colour (0xffff4040) : i < 2 ? col::dim : col::hot); g.fillRoundedRectangle (b.removeFromBottom (h), 2); }
    g.setColour (col::dim); g.setFont (font (10)); auto t = r.removeFromBottom (12); g.drawText ("in", t.removeFromLeft (t.getWidth() / 2), juce::Justification::centred); g.drawText ("out", t, juce::Justification::centred);
}
void OutputPanel::resized()
{
    auto r = getLocalBounds().reduced (8); meters = r.removeFromLeft (getWidth() > 260 ? 52 : 34); r.removeFromLeft (6); const int bh = c.touch ? 30 : 24; const bool wide = getWidth() > 420;
    auto k = wide ? r.removeFromLeft (r.getWidth() / 2) : r.removeFromTop (juce::jlimit (66, 110, r.getHeight() - (bh + 4) * 3)); if (wide) { r.removeFromLeft (8); k = k.withSizeKeepingCentre (k.getWidth(), juce::jmin (k.getHeight(), 120)); } const int w = k.getWidth() / 3; in.setBounds (k.removeFromLeft (w)); mix.setBounds (k.removeFromLeft (w)); out.setBounds (k); r.removeFromTop (3);
    juce::Component* cs[] = { &autoGain, &delta, &channel, &safety, &freeFb, &bypass }; const int h = juce::jmin (bh + 4, r.getHeight() / 3); for (int i = 0; i < 6; ++i) cs[i]->setBounds (juce::Rectangle<int> (r.getX() + (i % 2) * r.getWidth() / 2, r.getY() + (i / 2) * h, r.getWidth() / 2, h).reduced (1, 1));
}
}
