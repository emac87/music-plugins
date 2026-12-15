#include "PluginEditor.h"
#if JucePlugin_Build_Standalone
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif
using namespace od; using namespace ui;

OmnidriveEditor::OmnidriveEditor (OmnidriveProcessor& p)
    : AudioProcessorEditor (p), shared { p }, proc (p),
      prev ("<", [this] { proc.stepPreset (-1); bindAll(); }), preset ("", [this] { shared.choosePreset(); }), next (">", [this] { proc.stepPreset (1); bindAll(); }), save ("Save", [this] { presetMenu(); }), dice ("Dice", [this] { proc.randomise(); bindAll(); }),
      undo ("Undo", [this] { proc.undo.undo(); bindAll(); }), redo ("Redo", [this] { proc.undo.redo(); bindAll(); }), ab ("A", [this] { proc.switchAB(); bindAll(); }), copy ("Copy A to B", [this] { proc.copyAB(); }), demo ("Try it", [this] { demoMenu(); }),
      quality (shared, gQuality, "Quality"), phase (shared, gPhase), spectrum (shared), stages (shared), band (shared), motion (shared), play (shared), output (shared)
{
    setLookAndFeel (&look);
   #if JUCE_IOS || JUCE_ANDROID
    shared.touch = look.touch = true; constexpr bool corner = false;
   #else
    constexpr bool corner = true;
   #endif
    shared.rebuild = [this] { bindAll(); };
    shared.typeValue = [this] (int i) { typeValue (i); };
    shared.chooseType = [this] (int b, int s)
    {
        std::vector<Browser::Item> items; const int now = (int) proc.value (stageP (b, s, sType));
        for (int t = 0; t < numTypes; ++t) { const auto& i = typeInfo (t); items.push_back ({ i.name, i.about, i.group, [this, b, s, t] { proc.newUndoStep(); proc.setValue (stageP (b, s, sType), (float) t); proc.setValue (stageP (b, s, sChar), typeInfo (t).characterDefault); proc.setValue (stageP (b, s, sOn), 1); bindAll(); }, waveOf (t, 16, i.characterDefault, 0, 60), t == now }); }
        showBrowser ("Choose a distortion for stage " + juce::String (s + 1), std::move (items));
    };
    shared.choosePreset = [this]
    {
        std::vector<Browser::Item> items; const auto& f = factoryPresets(); const auto now = proc.presetName();
        for (const auto& u : proc.userPresets()) items.push_back ({ u.getFileNameWithoutExtension(), "Saved " + u.getLastModificationTime().toString (true, false), "Yours", [this, u] { proc.loadUserPreset (u); bindAll(); }, {}, u.getFileNameWithoutExtension() == now });
        for (size_t i = 0; i < f.size(); ++i) items.push_back ({ f[i].name, f[i].about, f[i].group, [this, i] { proc.loadFactory ((int) i); bindAll(); }, {}, f[i].name == now });
        showBrowser ("Presets", std::move (items));
    };
    for (juce::Component* k : std::initializer_list<juce::Component*> { &prev, &preset, &next, &save, &dice, &undo, &redo, &ab, &copy, &quality, &phase, &spectrum, &scroll }) addAndMakeVisible (k);
    addChildComponent (demo); demo.setVisible (proc.isApp());
    dice.setTooltip ("Make a random sound"); ab.setTooltip ("Switch between two versions"); copy.setTooltip ("Copy this version to the other one");
    const char* names[] = { "Stack", "Band", "Motion", "Play", "Output" };
    for (int i = 0; i < 5; ++i) addChildComponent (tabs.add (new Push (names[i], [this, i] { showTab (i); })));
    scroll.setViewedComponent (&scrolled, false); scroll.setScrollBarThickness (8);
    for (juce::Component* k : std::initializer_list<juce::Component*> { &stages, &band, &motion, &play, &output }) addAndMakeVisible (k);
    ready = true;
    const auto s = proc.editorSize; // read first: setting the limits resizes the window, which stores a new size
    setResizable (true, corner); setResizeLimits (360, 300, 2400, 1600);
    setSize (s.x >= 360 ? s.x : 1180, s.y >= 300 ? s.y : 780);
   #if JucePlugin_Build_Standalone
    if (proc.isApp()) if (auto* h = juce::StandalonePluginHolder::getInstance()) h->getMuteInputValue() = false; // we do our own muting (see processBlock), without JUCE's yellow strip
   #endif
    bindAll(); startTimerHz (30);
}
OmnidriveEditor::~OmnidriveEditor() { stopTimer(); browser.reset(); setLookAndFeel (nullptr); }

void OmnidriveEditor::bindAll()
{
    if (! ready) return;
    lastBands = (int) proc.value (gBands); shared.band = juce::jlimit (0, lastBands - 1, shared.band);
    stages.bind (compact()); band.bind(); motion.bind(); lastVersion = proc.stateVersion.load(); ab.setText (proc.isB ? "B" : "A"); ab.setLit (true, proc.isB ? juce::Colour (0xff7fb5ff) : col::hot); copy.setText (proc.isB ? "Copy B to A" : "Copy A to B");
    timerCallback(); repaint();
}
// Room the iPhone's camera cut-out and home bar need (the app only: hosts keep the AUv3 clear of them).
juce::BorderSize<int> OmnidriveEditor::safeArea() const
{
    if (! shared.touch || ! proc.isApp()) return {};
    auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()); return d != nullptr ? d->safeAreaInsets : juce::BorderSize<int>();
}
void OmnidriveEditor::timerCallback()
{
    if (! ready) return;
    if ((int) proc.value (gBands) != lastBands) { bindAll(); return; }
    const auto n = proc.presetName(); if (n != lastPreset) { lastPreset = n; preset.setText (n); repaint (hint); }
    undo.setEnabledLook (proc.undo.canUndo()); redo.setEnabledLook (proc.undo.canRedo());
    const int d = proc.demo.load(); demo.setText (d > 0 ? OmnidriveProcessor::demoNames()[d] : juce::String ("Try it"));
    if (proc.isApp() && safeArea() != lastSafe) { lastSafe = safeArea(); resized(); } demo.setLit (d > 0);
    if (browser == nullptr) refreshAll (*this);
}
void OmnidriveEditor::showBrowser (juce::String t, std::vector<Browser::Item> i)
{
    browser = std::make_unique<Browser> (shared, t, std::move (i), [this] { juce::Component::SafePointer<OmnidriveEditor> me (this); juce::MessageManager::callAsync ([me] { if (me != nullptr) me->browser.reset(); }); });
    addAndMakeVisible (*browser); browser->setBounds (safeArea().subtractedFrom (getLocalBounds()));
}
void OmnidriveEditor::typeValue (int i)
{
    const auto& d = paramDefs()[(size_t) i]; auto* w = new juce::AlertWindow (d.name, {}, juce::MessageBoxIconType::NoIcon, this); w->addTextEditor ("v", d.text (proc.value (i))); w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<OmnidriveEditor> me (this); w->enterModalState (true, juce::ModalCallbackFunction::create ([me, w, i] (int r) { if (me != nullptr && r == 1) { auto* p = me->proc.param (i); me->proc.newUndoStep(); me->proc.setValue (i, p->convertFrom0to1 (p->getValueForText (w->getTextEditorContents ("v")))); } }), true);
}
void OmnidriveEditor::presetMenu()
{
    juce::PopupMenu m; m.addItem (1, "Save as a new preset..."); const auto f = proc.userPresetFolder().getChildFile (proc.presetName() + ".omnidrive"); m.addItem (2, "Save over \"" + proc.presetName() + "\"", f.existsAsFile()); m.addItem (3, "Delete \"" + proc.presetName() + "\"", f.existsAsFile());
    juce::Component::SafePointer<OmnidriveEditor> me (this);
    m.showMenuAsync (ui::menuAt (save), [me, f] (int r)
    {
        if (me == nullptr) return;
        if (r == 2) me->proc.saveUserPreset (me->proc.presetName());
        if (r == 3) f.moveToTrash() || f.deleteFile();
        if (r == 1) { auto* w = new juce::AlertWindow ("Save preset", "Name it:", juce::MessageBoxIconType::NoIcon, me); w->addTextEditor ("v", me->proc.presetName()); w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey)); w->enterModalState (true, juce::ModalCallbackFunction::create ([me, w] (int q) { if (me != nullptr && q == 1) me->proc.saveUserPreset (w->getTextEditorContents ("v")); }), true); }
    });
}
void OmnidriveEditor::demoMenu()
{
    juce::PopupMenu m; const auto n = OmnidriveProcessor::demoNames(); for (int i = 0; i < n.size(); ++i) m.addItem (i + 1, n[i] + (i == 5 ? " (use headphones)" : ""), true, i == proc.demo.load());
    juce::Component::SafePointer<OmnidriveEditor> me (this); m.showMenuAsync (ui::menuAt (demo), [me] (int r) { if (me != nullptr && r > 0) me->proc.demo = r - 1; });
}
void OmnidriveEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg); g.setColour (col::hot); g.setFont (font (compact() ? 16.0f : 21.0f, true)); g.drawFittedText ("OMNIDRIVE", logo, juce::Justification::centredLeft, 1, 0.8f);
    if (! hint.isEmpty()) { g.setColour (col::dim); g.setFont (font (12.5f)); g.drawFittedText (proc.presetAbout(), hint, juce::Justification::centredLeft, 1, 0.8f); }
}
void OmnidriveEditor::resized()
{
    if (! ready) return;
    proc.editorSize = { getWidth(), getHeight() };
    auto r = safeArea().subtractedFrom (getLocalBounds());
    r = r.reduced (8); if (browser) browser->setBounds (safeArea().subtractedFrom (getLocalBounds()));
    const bool small = compact(), app = proc.isApp(); stages.bind (small); hint = {}; logo = {};
    juce::Component* pages[] = { &stages, &band, &motion, &play, &output };
    auto showAll = [&] { for (auto* k : pages) { if (k->getParentComponent() != this) addAndMakeVisible (k); k->setVisible (true); } for (auto* t : tabs) t->setVisible (false); scroll.setVisible (false); };
    if (stacked())
    {
        auto h = r.removeFromTop (36), h2 = r.removeFromTop (38).withTrimmedTop (2); logo = h.removeFromLeft (136); quality.setTitle ("Quality");
        auto put = [] (juce::Rectangle<int>& a, juce::Component& k, int w) { k.setBounds (a.removeFromLeft (w).reduced (0, 1)); a.removeFromLeft (4); };
        put (h, prev, 40); next.setBounds (h.removeFromRight (40).reduced (0, 1)); h.removeFromRight (4); preset.setBounds (h.reduced (0, 1));
        const int w = (h2.getWidth() - 40 - 4 * 8 - (app ? 108 : 0)) / 9; for (auto* k : { &save, &dice, &undo, &redo }) put (h2, *k, w); put (h2, ab, 40); put (h2, copy, w * 3 / 2); if (app) put (h2, demo, 104); put (h2, quality, w * 7 / 4); phase.setBounds (h2.reduced (0, 1));
        copy.setVisible (true); phase.setVisible (true); r.removeFromTop (5); const int H = r.getHeight() - 28;
        auto row = [&] (int pc) { auto q = r.removeFromTop (H * pc / 100); r.removeFromTop (7); return q; };
        spectrum.setBounds (row (19)); stages.setBounds (row (26)); band.setBounds (row (22)); motion.setBounds (row (18));
        play.setBounds (r.removeFromLeft (r.getWidth() / 2 - 4)); r.removeFromLeft (7); output.setBounds (r); showAll(); return;
    }
    if (! small)
    {
        auto h = r.removeFromTop (34); logo = h.removeFromLeft (132); auto put = [&] (juce::Component& k, int w) { k.setBounds (h.removeFromLeft (w).reduced (0, 2)); h.removeFromLeft (4); }; put (prev, 28); put (preset, 190); put (next, 28); put (save, 50); put (dice, 50); if (app) put (demo, 104);
        auto pr = [&] (juce::Component& k, int w) { k.setBounds (h.removeFromRight (w).reduced (0, 2)); h.removeFromRight (4); }; pr (phase, 116); pr (quality, 112); pr (copy, 88); pr (ab, 30); pr (redo, 46); pr (undo, 46); if (h.getWidth() > 60) hint = h.reduced (6, 0);
        quality.setTitle ("Quality");
        for (auto* k : { &copy, &undo, &redo, &save, &dice }) k->setVisible (true); phase.setVisible (true);
        r.removeFromTop (7); const int H = r.getHeight(); spectrum.setBounds (r.removeFromTop (H * 28 / 100)); r.removeFromTop (7);
        auto low = r.removeFromBottom (juce::jlimit (186, 270, H * (r.getWidth() < 1120 ? 34 : 29) / 100)); r.removeFromBottom (7); band.setBounds (r.removeFromRight (juce::jlimit (270, 350, r.getWidth() * 28 / 100))); r.removeFromRight (7); stages.setBounds (r);
        play.setBounds (low.removeFromLeft (juce::jlimit (250, 360, low.getWidth() * 27 / 100))); low.removeFromLeft (7); output.setBounds (low.removeFromRight (juce::jlimit (225, 290, low.getWidth() * 29 / 100))); low.removeFromRight (7); motion.setBounds (low);
        showAll(); return;
    }
    const bool tall = getHeight() > getWidth(); quality.setTitle ((tall && getWidth() < 520) || (! tall && app) ? "" : "Quality"); auto h = r.removeFromTop (34);
    auto put = [] (juce::Rectangle<int>& a, juce::Component& k, int w) { k.setBounds (a.removeFromLeft (w).reduced (0, 1)); a.removeFromLeft (4); };
    if (tall)
    {
        auto h2 = r.removeFromTop (36).withTrimmedTop (3); put (h, prev, 36); next.setBounds (h.removeFromRight (36).reduced (0, 1)); h.removeFromRight (4); preset.setBounds (h.reduced (0, 1)); const int n = app ? 6 : 5, w = (h2.getWidth() - 4 * n) / (n + 1); put (h2, save, w); put (h2, dice, w); put (h2, undo, w); put (h2, redo, w); put (h2, ab, juce::jmin (w, 40)); if (app) put (h2, demo, w + 24); quality.setBounds (h2.reduced (0, 1));
    }
    else
    {
        logo = h.removeFromLeft (app ? 90 : 96); put (h, prev, 32); const int rest = (app ? 100 : 0) + 4 * 48 + 36 + (app ? 64 : 110) + 36; put (h, preset, juce::jmax (90, h.getWidth() - rest)); put (h, next, 32); put (h, save, 44); put (h, dice, 44); put (h, undo, 44); put (h, redo, 44); put (h, ab, 32); if (app) put (h, demo, 96); quality.setBounds (h.reduced (0, 1));
    }
    copy.setVisible (false); phase.setVisible (false); r.removeFromTop (5);
    spectrum.setBounds (r.removeFromTop (tall ? juce::jlimit (130, 240, r.getHeight() * 28 / 100) : juce::jlimit (84, 170, r.getHeight() * 28 / 100))); r.removeFromTop (5);
    auto t = r.removeFromTop (34); const int tw = t.getWidth() / 5; for (int i = 0; i < 5; ++i) { tabs[i]->setVisible (true); tabs[i]->setBounds (t.removeFromLeft (tw).reduced (2, 1)); tabs[i]->setLit (i == tab); } r.removeFromTop (5);
    scroll.setVisible (true); scroll.setBounds (r); scroll.setScrollOnDragMode (shared.touch ? juce::Viewport::ScrollOnDragMode::nonHover : juce::Viewport::ScrollOnDragMode::never);
    const int need[] = { tall ? 330 : 178, band.heightFor (r.getWidth()), tall ? 470 : 235, tall ? 380 : 190, tall ? 220 : 150 }; const int hh = juce::jmax (r.getHeight(), need[tab]), ww = r.getWidth() - (hh > r.getHeight() ? 9 : 0); scrolled.setSize (ww, hh);
    for (int i = 0; i < 5; ++i) { if (pages[i]->getParentComponent() != &scrolled) scrolled.addAndMakeVisible (pages[i]); pages[i]->setVisible (i == tab); }
    pages[tab]->setBounds (0, 0, ww, tab == 4 ? juce::jmin (hh, 230) : hh);
}
