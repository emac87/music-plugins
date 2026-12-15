#pragma once
#include "Widgets.h"

namespace ui
{
// The frequency display: analyser, bands, crossovers
class Spectrum : public juce::Component, public Live
{
public:
    explicit Spectrum (Shared&);
    void refresh() override;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverX = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    float xFor (float hz) const { return (float) getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); }
    float hzFor (float x) const { return 20.0f * std::pow (1000.0f, x / (float) getWidth()); }
    float levelY (float db) const { return (float) getHeight() * (0.58f - db / 24.0f * 0.28f); }
    juce::Rectangle<float> bandArea (int b) const;
    juce::Rectangle<float> button (int b, int which) const;      // 0 on, 1 solo, 2 mute, 3 remove
    int crossAt (float x) const;
    void crossMenu (int i);
    Shared& c; juce::dsp::FFT fft { 12 }; std::vector<float> win, buf, inDb, outDb; float hoverX = -1;
    int dragCross = -1, dragLevel = -1; float start = 0, bandMeter[od::numBands] {}; bool moved = false; int lastPos = -1;
};

class StageCard : public juce::Component, public Live, public juce::DragAndDropTarget
{
public:
    StageCard (Shared&, int stage);
    void bind();
    void refresh() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("stage:"); }
    void itemDragEnter (const SourceDetails&) override { over = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { over = false; repaint(); }
    void itemDropped (const SourceDetails& d) override { over = false; c.p.swapStages (c.band, d.description.toString().getLastCharacter() - '0', stage); repaint(); }
private:
    int P (int p) const { return od::stageP (c.band, stage, p); }
    void menu();
    Shared& c; int stage; bool over = false;
    Toggle on; Push more, next, prev; Knob drive, chr, bias, tone, mix, level;
    juce::Rectangle<int> name, wave; std::vector<float> shape; float key[4] { -1, -1, -1, -1 };
};

class StagesPanel : public juce::Component, public Live
{
public:
    explicit StagesPanel (Shared&);
    void bind (bool oneAtATime);
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    Shared& c; juce::OwnedArray<StageCard> cards; juce::OwnedArray<Push> tabs; Choice routing; bool single = false;
};

class BandPanel : public juce::Component, public Live
{
public:
    explicit BandPanel (Shared&);
    void bind();
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    int heightFor (int width) const;
private:
    int P (int p) const { return od::bandP (c.band, p); }
    Shared& c; juce::OwnedArray<Knob> knobs; Choice filter; Toggle post; Push link, more;
};

class Chip : public juce::Component, public Live
{
public:
    Chip (Shared& s, int src, juce::String t) : c (s), source (src), text (t) {}
    void refresh() override { const float v = c.p.engine.sourceValue[source].load(); if (std::abs (v - shown) > 0.01f || (c.source == source) != sel) { shown = v; sel = c.source == source; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mouseWasDraggedSinceMouseDown()) { c.source = source; c.rebuild(); } }
private:
    Shared& c; int source; juce::String text; float shown = 0; bool sel = false;
};

// Picture of the chosen source: LFO curve and steps, envelope, follower
class SourceView : public juce::Component, public Live
{
public:
    explicit SourceView (Shared& s) : c (s) {}
    void refresh() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { c.p.newUndoStep(); glide = e.y > getHeight() - 16; mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent&) override;
private:
    Shared& c; std::array<float, 160> hist {}; bool glide = false;
};

class Connections : public juce::Component, public Live
{
public:
    explicit Connections (Shared&);
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    int rowsHeight() const { return juce::jmax (1, rows.size()) * (c.touch ? 40 : 28); }
private:
    struct Row : juce::Component, Live { Connections& o; int slot; float shown = -2; Row (Connections& a, int s) : o (a), slot (s) {} void refresh() override; void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; float start = 0; bool dragging = false; };
    void rebuildRows();
    Shared& c; juce::Viewport view; juce::Component holder; juce::OwnedArray<Row> rows; juce::String key;
};

class MotionPanel : public juce::Component, public Live
{
public:
    explicit MotionPanel (Shared&);
    void bind();
    void refresh() override {}
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    Shared& c; juce::OwnedArray<Chip> chips; SourceView view; juce::OwnedArray<Knob> knobs; juce::OwnedArray<Choice> choices; juce::OwnedArray<Toggle> toggles; Connections list;
};

class XYPad : public juce::Component, public Live
{
public:
    explicit XYPad (Shared& s) : c (s) {}
    void refresh() override { const float a = c.p.value (od::xyBase), b = c.p.value (od::xyBase + 1); if (a != x || b != y) { x = a; y = b; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    Shared& c; float x = -1, y = -1;
};

class PlayPanel : public juce::Component, public Live
{
public:
    explicit PlayPanel (Shared&);
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    struct Name : juce::Component { PlayPanel& o; int i; Name (PlayPanel& a, int k) : o (a), i (k) {} void mouseDrag (const juce::MouseEvent&) override; void mouseDoubleClick (const juce::MouseEvent&) override; void paint (juce::Graphics&) override; };
    Shared& c; XYPad pad; juce::OwnedArray<Knob> macros; juce::OwnedArray<Name> names; Chip cx, cy; int version = -1;
};

class OutputPanel : public juce::Component, public Live
{
public:
    explicit OutputPanel (Shared&);
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    Shared& c; Knob in, mix, out; Choice safety, channel; Toggle autoGain, delta, freeFb, bypass; float m[4] {}; float lim = 0; juce::Rectangle<int> meters;
};
}
