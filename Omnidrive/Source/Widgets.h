#pragma once
#include "PluginProcessor.h"

namespace ui
{
namespace col
{
    const juce::Colour bg { 0xff141218 }, panel { 0xff1e1b24 }, raised { 0xff2a2632 }, line { 0xff3a3544 }, text { 0xfff1ecf5 }, dim { 0xff9d95ab }, hot { 0xffff7a3c };
    juce::Colour band (int i);
    juce::Colour source (int s);
}
juce::Font font (float size, bool bold = false);

// What the whole screen shares
struct Shared
{
    OmnidriveProcessor& p;
    int band = 0, stage = 0, source = od::msLfo1;
    bool touch = false, linkBands = false;
    std::function<void()> rebuild;                              // the selection changed
    std::function<void (int band, int stage)> chooseType;
    std::function<void()> choosePreset;
    std::function<void (int param)> typeValue;
};

struct Live { virtual ~Live() = default; virtual void refresh() = 0; };
void refreshAll (juce::Component&);

// Menus open inside the plug-in's own window, so they get our look and never fall outside an iPhone/iPad host's view.
inline juce::PopupMenu::Options menuAt (juce::Component& c) { return juce::PopupMenu::Options().withTargetComponent (c).withParentComponent (c.findParentComponentOfClass<juce::AudioProcessorEditor>()); }

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    bool touch = false;
    void drawPopupMenuBackground (juce::Graphics&, int, int) override;
    juce::Font getPopupMenuFont() override { return font (touch ? 17.0f : 14.0f); }
    void getIdealPopupMenuItemSize (const juce::String&, bool, int, int&, int&) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int, int, int, int, bool, int, int, bool, bool) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int, int) override;
};

class Knob : public juce::Component, public Live, public juce::DragAndDropTarget, private juce::Timer
{
public:
    Knob (Shared&, int param, juce::String label, bool big = false);
    void set (int param, juce::String label);
    void setAccent (juce::Colour c) { accent = c; repaint(); }
    void setFaded (bool f) { if (faded != f) { faded = f; repaint(); } }
    int param() const { return idx; }
    void refresh() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("mod:"); }
    void itemDragEnter (const SourceDetails&) override { over = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { over = false; repaint(); }
    void itemDropped (const SourceDetails&) override;
private:
    void timerCallback() override;
    void menu();
    void reset();
    void showSource (int);
    void change (float norm);
    juce::Rectangle<float> dial() const;
    juce::Rectangle<float> dot (int n) const;
    juce::Array<int> slots() const;
    Shared& c; int idx; juce::String label; bool big, over = false, faded = false, dragging = false; juce::Colour accent = col::hot;
    float shown = -1, liveShown = -1, start = 0, startY = 0, startX = 0; int dotSlot = -1, version = -1; float modSum = 0;
    std::vector<float> linkStart;
};

// A button that shows one of a parameter's choices and opens a list
class Choice : public juce::Component, public Live
{
public:
    Choice (Shared& s, int param, juce::String title = {}) : c (s), idx (param), label (title) {}
    void set (int param) { idx = param; repaint(); }
    void setTitle (const juce::String& t) { label = t; repaint(); }
    void refresh() override { const float v = c.p.value (idx); if (v != shown) { shown = v; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    Shared& c; int idx; juce::String label; float shown = -1;
};

class Toggle : public juce::Component, public Live, public juce::SettableTooltipClient
{
public:
    Toggle (Shared& s, int param, juce::String t, juce::Colour on = col::hot) : c (s), idx (param), text (t), onCol (on) {}
    void set (int param) { idx = param; repaint(); }
    void setOnColour (juce::Colour k) { onCol = k; repaint(); }
    void refresh() override { const float v = c.p.value (idx); if (v != shown) { shown = v; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition())) { c.p.newUndoStep(); c.p.setValue (idx, c.p.value (idx) > 0.5f ? 0.0f : 1.0f); refresh(); } }
private:
    Shared& c; int idx; juce::String text; juce::Colour onCol; float shown = -1;
};

class Push : public juce::Component, public juce::SettableTooltipClient
{
public:
    Push (juce::String t, std::function<void()> f) : text (t), click (f) {}
    void setText (const juce::String& t) { if (t != text) { text = t; repaint(); } }
    void setLit (bool b, juce::Colour k = col::hot) { if (b != lit || k != litCol) { lit = b; litCol = k; repaint(); } }
    void setEnabledLook (bool b) { if (b != live) { live = b; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition()) && click) click(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
private:
    juce::String text; std::function<void()> click; bool lit = false, live = true; juce::Colour litCol = col::hot;
};

// Full-screen list of tiles in groups, used for distortion types and presets
class Browser : public juce::Component
{
public:
    struct Item { juce::String name, about, group; std::function<void()> pick; std::vector<float> wave; bool current = false; };
    Browser (Shared&, juce::String title, std::vector<Item>, std::function<void()> close);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent& e) override { if (! card().contains (e.getPosition())) close(); }
private:
    struct Grid : juce::Component { Browser& b; int hover = -1; Grid (Browser& x) : b (x) {} void paint (juce::Graphics&) override; void mouseUp (const juce::MouseEvent&) override; void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); } int at (juce::Point<int>) const; };
    juce::Rectangle<int> card() const;
    void layoutGrid();
    Shared& c; juce::String title; std::vector<Item> items; std::function<void()> close;
    juce::StringArray groups; int group = 0;
    juce::OwnedArray<Push> tabs; Push shut;
    juce::Viewport view; Grid grid;
    std::vector<std::pair<int, juce::Rectangle<int>>> cells;
};

std::vector<float> waveOf (int type, float drive, float chr, float bias, int points);
void drawWave (juce::Graphics&, juce::Rectangle<float>, const std::vector<float>&, juce::Colour, bool withInput);
}
