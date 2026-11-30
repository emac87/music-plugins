#include "PluginEditor.h"

using namespace sb;

namespace {
const juce::Colour kBg(0xff0d0f14), kPanel(0xff161a23), kText(0xffe8ecf4), kDim(0xff7d8799);
const juce::Colour kCyan(0xff00e5ff), kPink(0xffff2e88), kLime(0xffb6ff3b), kAmber(0xffffb020);

struct Div { double beats; const char* label; };
const Div kDivs[] = { {4, "1/1"}, {2, "1/2"}, {1, "1/4"}, {2.0 / 3, "1/4T"}, {0.5, "1/8"}, {1.0 / 3, "1/8T"},
                      {0.25, "1/16"}, {1.0 / 6, "1/16T"}, {0.125, "1/32"}, {1.0 / 12, "1/32T"}, {0.0625, "1/64"} };
constexpr int kNumDivs = (int)(sizeof(kDivs) / sizeof(kDivs[0]));
int divIndex(double beats) {
    int best = 0;
    for (int i = 1; i < kNumDivs; ++i) if (std::abs(kDivs[i].beats - beats) < std::abs(kDivs[best].beats - beats)) best = i;
    return best;
}
const double kQuant[] = { 0, 0.125, 0.25, 0.5, 1, 4 };
const char* kQuantNames[] = { "Off", "1/32", "1/16", "1/8", "Beat", "Bar" };

juce::Colour modeColour(TimeMode m) {
    switch (m) {
        case TimeMode::Stutter: return kCyan;
        case TimeMode::Riser: return kPink;
        case TimeMode::TimeEnvelope: return kAmber;
        case TimeMode::SliceShuffle: return kLime;
        default: return juce::Colour(0xff9b7bff);
    }
}
} // namespace

// ---------------------------------------------------------------- pads
void PadButton::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat().reduced(3.f);
    auto base = kPanel.brighter(held ? 0.15f : 0.f);
    g.setColour(base); g.fillRoundedRectangle(r, 8.f);
    if (active) {
        g.setColour(colour.withAlpha(0.85f)); g.fillRoundedRectangle(r, 8.f);
        g.setColour(colour.withAlpha(0.35f)); g.drawRoundedRectangle(r.expanded(2.f), 10.f, 3.f);
    }
    g.setColour(selected ? juce::Colours::white : colour.withAlpha(0.6f));
    g.drawRoundedRectangle(r, 8.f, selected ? 2.f : 1.f);
    g.setColour(active ? kBg : kText);
    g.setFont(juce::FontOptions(14.f, juce::Font::bold));
    g.drawFittedText(name, r.reduced(6.f).toNearestInt(), juce::Justification::centred, 2);
    g.setFont(juce::FontOptions(11.f));
    g.setColour(active ? kBg.withAlpha(0.7f) : kDim);
    g.drawText(modeTag, r.reduced(6.f, 4.f).toNearestInt(), juce::Justification::bottomRight);
}

void PedalMeter::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();
    g.setColour(kPanel); g.fillRoundedRectangle(r, 6.f);
    auto fill = r.reduced(3.f);
    fill = fill.withTrimmedTop(fill.getHeight() * (1.f - value));
    juce::ColourGradient grad(kCyan, 0, r.getBottom(), kPink, 0, r.getY(), false);
    g.setGradientFill(grad); g.fillRoundedRectangle(fill, 4.f);
    g.setColour(kText); g.setFont(juce::FontOptions(11.f));
    g.drawText(juce::String((int)std::round(value * 100)) + "%", getLocalBounds().removeFromTop(18), juce::Justification::centred);
}

// ---------------------------------------------------------------- editor
ShatterbeatEditor::ShatterbeatEditor(ShatterbeatProcessor& p) : AudioProcessorEditor(&p), proc(p) {
    for (int i = 0; i < 16; ++i) {
        pads[(size_t)i].onPress = [this, i](bool down) { if (down) selectPad(i); proc.uiPad(i, down); };
        addAndMakeVisible(pads[(size_t)i]);
    }
    for (int b = 0; b < 8; ++b) {
        auto& bb = bankButtons[(size_t)b];
        bb.setButtonText(juce::String(b + 1));
        bb.setClickingTogglesState(false);
        bb.onClick = [this, b] { proc.uiBank(b); };
        addAndMakeVisible(bb);
    }
    addAndMakeVisible(pedalMeter);
    learnButton.onClick = [this] { proc.armPedalLearn(); };
    addAndMakeVisible(learnButton);
    pedalLabel.setColour(juce::Label::textColourId, kDim);
    pedalLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(pedalLabel);
    pedalSlider.setSliderStyle(juce::Slider::LinearVertical);
    pedalSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    pedalSlider.setAlpha(0.0f);   // invisible touch strip over the meter: drag to play the pedal on screen
    addAndMakeVisible(pedalSlider);
    pedalAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.params, "pedal", pedalSlider);
    mixSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    mixSlider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 60, 18);
    addAndMakeVisible(mixSlider); addAndMakeVisible(mixLabel);
    mixLabel.setJustificationType(juce::Justification::centred);
    mixAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.params, "mix", mixSlider);

    editTitle.setFont(juce::FontOptions(18.f, juce::Font::bold));
    editTitle.setColour(juce::Label::textColourId, kText);
    editTitle.setEditable(true);
    editTitle.onTextChange = [this] { proc.engine().preset(proc.bank(), selectedPad).name = editTitle.getText().toStdString(); refreshPads(); };
    addAndMakeVisible(editTitle);

    triggerBox.addItemList({ "Momentary", "Latch", "Toggle" }, 1);
    for (int i = 0; i < 6; ++i) quantizeBox.addItem(juce::String("Quantize ") + kQuantNames[i], i + 1);
    modeBox.addItemList({ "Gate/FX only", "Stutter", "Speed/Time", "Slice Shuffle", "Riser" }, 1);
    macroBox.addItemList({ "No macro", "Expression pedal", "Auto ramp" }, 1);
    for (auto* cb : { &triggerBox, &quantizeBox, &modeBox, &macroBox }) {
        addAndMakeVisible(*cb);
        cb->onChange = [this, cb] {
            if (loading) return;
            auto& pr = proc.engine().preset(proc.bank(), selectedPad);
            if (cb == &triggerBox) pr.trigger = (TriggerMode)(triggerBox.getSelectedItemIndex());
            if (cb == &quantizeBox) pr.quantize = kQuant[quantizeBox.getSelectedItemIndex()];
            if (cb == &modeBox) { pr.time = (TimeMode)modeBox.getSelectedItemIndex(); rebuildModeControls(); }
            if (cb == &macroBox) pr.macro = (MacroSource)macroBox.getSelectedItemIndex();
            refreshPads();
        };
    }
    for (auto& k : knobs) {
        k.s.setSliderStyle(juce::Slider::RotaryVerticalDrag);
        k.s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 18);
        k.l.setJustificationType(juce::Justification::centred);
        k.l.setColour(juce::Label::textColourId, kDim);
        addAndMakeVisible(k.s); addAndMakeVisible(k.l);
    }

    getLookAndFeel().setColour(juce::ResizableWindow::backgroundColourId, kBg);
    getLookAndFeel().setColour(juce::Slider::rotarySliderFillColourId, kCyan);
    getLookAndFeel().setColour(juce::Slider::thumbColourId, kPink);
    getLookAndFeel().setColour(juce::TextButton::buttonColourId, kPanel);
    getLookAndFeel().setColour(juce::ComboBox::backgroundColourId, kPanel);

    setResizable(true, true);
    setResizeLimits(640, 420, 1600, 1100);
    setSize(960, 600);
    selectPad(0);
    startTimerHz(30);
}

void ShatterbeatEditor::paint(juce::Graphics& g) {
    g.fillAll(kBg);
    auto top = getLocalBounds().removeFromTop(44).reduced(12, 6);
    g.setColour(kText); g.setFont(juce::FontOptions(24.f, juce::Font::bold));
    g.drawText("SHATTERBEAT", top, juce::Justification::centredLeft);
    g.setColour(kPink); g.setFont(juce::FontOptions(12.f));
    g.drawText("glitch / stutter / riser", top.withTrimmedLeft(190), juce::Justification::centredLeft);
    g.setColour(kDim); g.setFont(juce::FontOptions(11.f));
    g.drawText("Pads: MIDI notes from C1 - bank: program change - pedal: MIDI CC", getLocalBounds().removeFromBottom(18).reduced(12, 0), juce::Justification::centredLeft);
}

void ShatterbeatEditor::resized() {
    auto r = getLocalBounds().reduced(12);
    r.removeFromTop(36);
    r.removeFromBottom(14);
    auto banks = r.removeFromTop(34);
    banks.removeFromLeft(0);
    for (auto& b : bankButtons) { b.setBounds(banks.removeFromLeft(42).reduced(2)); }

    auto right = r.removeFromRight(juce::jmax(280, r.getWidth() * 34 / 100));
    auto pedalCol = r.removeFromRight(70);
    auto grid = r.reduced(4);
    int cw = grid.getWidth() / 4, ch = grid.getHeight() / 4;
    for (int i = 0; i < 16; ++i)
        pads[(size_t)i].setBounds(grid.getX() + (i % 4) * cw, grid.getY() + (3 - i / 4) * ch, cw, ch);   // pad 1 bottom-left, MPC style

    pedalCol.reduce(8, 4);
    learnButton.setBounds(pedalCol.removeFromBottom(30));
    pedalLabel.setBounds(pedalCol.removeFromBottom(20));
    pedalMeter.setBounds(pedalCol);
    pedalSlider.setBounds(pedalCol);

    right.reduce(8, 4);
    auto mixArea = right.removeFromBottom(90);
    mixLabel.setBounds(mixArea.removeFromTop(16));
    mixSlider.setBounds(mixArea.withSizeKeepingCentre(90, 74));
    editTitle.setBounds(right.removeFromTop(30));
    for (auto* cb : { &triggerBox, &quantizeBox, &modeBox, &macroBox }) cb->setBounds(right.removeFromTop(30).reduced(0, 2));
    right.removeFromTop(6);
    int kw = right.getWidth() / 3, kh = juce::jmin(110, right.getHeight() / 2);
    for (int i = 0; i < 6; ++i) {
        juce::Rectangle<int> cell(right.getX() + (i % 3) * kw, right.getY() + (i / 3) * kh, kw, kh);
        knobs[(size_t)i].l.setBounds(cell.removeFromTop(16));
        knobs[(size_t)i].s.setBounds(cell.reduced(4));
    }
}

void ShatterbeatEditor::selectPad(int pad) {
    selectedPad = pad;
    loadEditorFromPreset();
    refreshPads();
}

void ShatterbeatEditor::loadEditorFromPreset() {
    loading = true;
    const auto& pr = proc.engine().preset(proc.bank(), selectedPad);
    editTitle.setText(pr.name, juce::dontSendNotification);
    triggerBox.setSelectedItemIndex((int)pr.trigger, juce::dontSendNotification);
    int qi = 0;
    for (int i = 0; i < 6; ++i) if (std::abs(kQuant[i] - pr.quantize) < 1e-6) qi = i;
    quantizeBox.setSelectedItemIndex(qi, juce::dontSendNotification);
    modeBox.setSelectedItemIndex((int)pr.time, juce::dontSendNotification);
    macroBox.setSelectedItemIndex((int)pr.macro, juce::dontSendNotification);
    loading = false;
    rebuildModeControls();
}

void ShatterbeatEditor::rebuildModeControls() {
    loading = true;
    auto& pr = proc.engine().preset(proc.bank(), selectedPad);
    struct Spec { const char* label; double lo, hi, step; double value; std::function<void(double)> set; std::function<juce::String(double)> fmt; };
    std::vector<Spec> specs;
    auto divFmt = [](double v) { return juce::String(kDivs[juce::jlimit(0, kNumDivs - 1, (int)v)].label); };
    auto xFmt = [](double v) { return juce::String(v, 2) + "x"; };

    switch (pr.time) {
    case TimeMode::Stutter: {
        auto& s = pr.stutter;
        specs.push_back({ "Repeat", 0, kNumDivs - 1, 1, (double)divIndex(s.division), [&s](double v) { s.division = kDivs[(int)v].beats; }, divFmt });
        specs.push_back({ "Decay", 0.5, 1, 0.01, s.repeatDecay, [&s](double v) { s.repeatDecay = (float)v; }, nullptr });
        specs.push_back({ "Pitch step", -12, 12, 0.5, s.pitchStep, [&s](double v) { s.pitchStep = (float)v; }, [](double v) { return juce::String(v, 1) + " st"; } });
        specs.push_back({ "Speed start", 0.25, 4, 0.01, s.rateStart, [&s](double v) { s.rateStart = (float)v; }, xFmt });
        specs.push_back({ "Speed end", 0.25, 4, 0.01, s.rateEnd, [&s](double v) { s.rateEnd = (float)v; }, xFmt });
        specs.push_back({ "Ramp beats", 0, 16, 0.25, s.rampBeats, [&s](double v) { s.rampBeats = v; }, nullptr });
        break; }
    case TimeMode::Riser: {
        auto& r = pr.riser;
        specs.push_back({ "Heel repeat", 0, kNumDivs - 1, 1, (double)divIndex(r.divisionStart), [&r](double v) { r.divisionStart = kDivs[(int)v].beats; }, divFmt });
        specs.push_back({ "Toe repeat", 0, kNumDivs - 1, 1, (double)divIndex(r.divisionEnd), [&r](double v) { r.divisionEnd = kDivs[(int)v].beats; }, divFmt });
        specs.push_back({ "Toe speed", 0.25, 8, 0.01, r.rateEnd, [&r](double v) { r.rateEnd = (float)v; }, xFmt });
        specs.push_back({ "Auto ramp", 0.5, 32, 0.5, r.autoRampBeats, [&r](double v) { r.autoRampBeats = v; }, [](double v) { return juce::String(v, 1) + " beats"; } });
        specs.push_back({ "Filter heel", 20, 20000, 1, r.cutoffStartHz, [&r](double v) { r.cutoffStartHz = (float)v; }, [](double v) { return juce::String((int)v) + " Hz"; } });
        specs.push_back({ "Filter toe", 20, 20000, 1, r.cutoffEndHz, [&r](double v) { r.cutoffEndHz = (float)v; }, [](double v) { return juce::String((int)v) + " Hz"; } });
        break; }
    case TimeMode::SliceShuffle: {
        auto& s = pr.slice;
        specs.push_back({ "Slices", 2, 32, 1, (double)s.slices, [&s](double v) { s.slices = (int)v; }, nullptr });
        specs.push_back({ "Random", 0, 1, 1, s.randomise ? 1.0 : 0.0, [&s](double v) { s.randomise = v > 0.5; }, [](double v) { return v > 0.5 ? juce::String("On") : juce::String("Off"); } });
        break; }
    default: break;
    }
    specs.push_back({ "Wet", 0, 1, 0.01, pr.wet, [&pr](double v) { pr.wet = (float)v; }, nullptr });

    for (size_t i = 0; i < knobs.size(); ++i) {
        auto& k = knobs[i];
        if (i < specs.size()) {   // modes with 6 controls drop Wet (global Mix covers it)
            const auto& sp = specs[i];
            k.s.setVisible(true); k.l.setVisible(true);
            k.l.setText(sp.label, juce::dontSendNotification);
            k.s.setRange(sp.lo, sp.hi, sp.step);
            if (juce::String(sp.label).startsWith("Filter")) k.s.setSkewFactorFromMidPoint(1000.0);
            else k.s.setSkewFactor(1.0);
            k.s.setValue(sp.value, juce::dontSendNotification);
            auto setter = sp.set; auto fmt = sp.fmt;
            k.s.textFromValueFunction = fmt ? fmt : std::function<juce::String(double)>(nullptr);
            k.s.updateText();
            k.s.onValueChange = [this, &k, setter] { if (!loading) setter(k.s.getValue()); };
        } else {
            k.s.setVisible(false); k.l.setVisible(false); k.s.onValueChange = nullptr;
        }
    }
    loading = false;
}

void ShatterbeatEditor::refreshPads() {
    for (int i = 0; i < 16; ++i) {
        const auto& pr = proc.engine().preset(proc.bank(), i);
        auto& pb = pads[(size_t)i];
        pb.name = pr.name;
        pb.modeTag = pr.trigger == TriggerMode::Momentary ? "HOLD" : pr.trigger == TriggerMode::Latch ? "LATCH" : "TOGGLE";
        if (pr.macro == MacroSource::Pedal) pb.modeTag = "PEDAL";
        pb.colour = modeColour(pr.time);
        pb.selected = (i == selectedPad);
        pb.repaint();
    }
    for (int b = 0; b < 8; ++b)
        bankButtons[(size_t)b].setColour(juce::TextButton::buttonColourId, b == proc.bank() ? kPink.darker(0.3f) : kPanel);
}

void ShatterbeatEditor::timerCallback() {
    if (shownBank != proc.bank()) { shownBank = proc.bank(); loadEditorFromPreset(); refreshPads(); }
    for (int i = 0; i < 16; ++i) {
        bool a = proc.padActive(i);
        if (pads[(size_t)i].active != a) { pads[(size_t)i].active = a; pads[(size_t)i].repaint(); }
    }
    pedalMeter.value = proc.pedalValue(); pedalMeter.repaint();
    pedalLabel.setText(proc.isLearningPedal() ? "move pedal..." : "CC " + juce::String(proc.pedalCC()), juce::dontSendNotification);
}
