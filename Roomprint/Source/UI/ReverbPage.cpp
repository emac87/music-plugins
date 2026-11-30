#include "ReverbPage.h"

using namespace juce;

ReverbPage::ReverbPage (RoomprintProcessor& p) : proc (p)
{
    addAndMakeVisible (irView);

    presetBox.setTextWhenNothingSelected ("Starter rooms...");
    int id = 1;
    for (auto& pr : rp::getSyntheticPresets()) presetBox.addItem (pr.name, id++);
    presetBox.onChange = [this]
    {
        if (presetBox.getSelectedId() > 0) proc.loadSyntheticPreset (presetBox.getSelectedId() - 1);
        presetBox.setSelectedId (0, dontSendNotification);
    };
    addAndMakeVisible (presetBox);

    loadButton.onClick = [this]
    {
        rpui::chooseAudioFile (this, chooser, "Load an impulse response", [this] (std::unique_ptr<InputStream> s, String name)
        {
            String err;
            if (s == nullptr || ! proc.loadIRFromStream (std::move (s), name, err))
                rpui::showMessage (this, "Couldn't load IR", err.isEmpty() ? "The file couldn't be opened." : err);
        });
    };
    addAndMakeVisible (loadButton);

    rpui::makePrimary (captureButton);
    captureButton.onClick = [this] { if (onCaptureRequested) onCaptureRequested(); };
    addAndMakeVisible (captureButton);

    exportButton.onClick = [this] { showExportMenu(); };
    addAndMakeVisible (exportButton);

    const std::pair<const char*, const char*> params[] = {
        { "mix", "MIX" }, { "predelay", "PRE-DELAY" }, { "size", "SIZE" }, { "decay", "DECAY" }, { "length", "LENGTH" },
        { "lowcut", "LOW CUT" }, { "highcut", "HIGH CUT" }, { "width", "WIDTH" }, { "output", "OUTPUT" } };
    for (auto& [pid, label] : params)
        addAndMakeVisible (knobs.add (new rpui::Knob (proc.apvts, pid, label)));

    reverseAttachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "reverse", reverseButton);
    addAndMakeVisible (reverseButton);

    shapeHint.setText ("Tip: on a send/aux bus set Mix to 100%. Size, Decay & Length reshape the captured room.", dontSendNotification);
    shapeHint.setFont (rpui::font (12.5f));
    shapeHint.setColour (Label::textColourId, rpui::Colours::dim);
    addAndMakeVisible (shapeHint);

    proc.addChangeListener (this);
    refresh();
}

ReverbPage::~ReverbPage() { proc.removeChangeListener (this); }

void ReverbPage::changeListenerCallback (ChangeBroadcaster*) { refresh(); }

void ReverbPage::refresh()
{
    auto shaped = proc.getShapedIR();
    const double sr = proc.getIRSampleRate();
    AudioBuffer<float> mono (1, shaped.getNumSamples());
    if (shaped.getNumSamples() > 0)
    {
        mono.copyFrom (0, 0, shaped, 0, 0, shaped.getNumSamples());
        if (shaped.getNumChannels() > 1) mono.addFrom (0, 0, shaped, 1, 0, shaped.getNumSamples());
    }
    const float rt = rp::estimateRT60 (mono.getReadPointer (0), mono.getNumSamples(), sr);
    irView.setIR (shaped, sr, rt, proc.getIRName());
}

void ReverbPage::showExportMenu()
{
    PopupMenu m;
    m.addItem (1, "Export as you hear it (with Size / Decay / Length)");
    m.addItem (2, "Export the original IR");
    m.showMenuAsync (rpui::menuFor (&exportButton), [this] (int r)
    {
        if (r == 0) return;
        auto ir = r == 1 ? proc.getShapedIR() : proc.getSourceIR();
        if (ir.getNumSamples() == 0) return;
        auto name = proc.getIRName().replace (" (synthetic)", "");
        rpui::exportWav (this, chooser, ir, proc.getIRSampleRate(), name, [this] (bool ok, String msg)
        {
            if (onStatus) onStatus (msg);
            if (! ok) rpui::showMessage (this, "Export failed", msg);
        });
    });
}

void ReverbPage::paint (Graphics& g)
{
    g.fillAll (rpui::Colours::bg);
}

void ReverbPage::resized()
{
    auto r = getLocalBounds().reduced (14);
    const bool narrow = r.getWidth() < 640;

    // Buttons
    auto top = r.removeFromTop (narrow ? 84 : 38);
    if (narrow)
    {
        auto row1 = top.removeFromTop (38);
        captureButton.setBounds (row1.removeFromLeft (row1.getWidth() / 2).reduced (0, 0).withTrimmedRight (4));
        presetBox.setBounds (row1.withTrimmedLeft (4));
        top.removeFromTop (8);
        loadButton.setBounds (top.removeFromLeft (top.getWidth() / 2).withTrimmedRight (4));
        exportButton.setBounds (top.withTrimmedLeft (4));
    }
    else
    {
        captureButton.setBounds (top.removeFromLeft (170));
        top.removeFromLeft (10);
        presetBox.setBounds (top.removeFromLeft (200));
        exportButton.setBounds (top.removeFromRight (130));
        top.removeFromRight (10);
        loadButton.setBounds (top.removeFromRight (120));
    }
    r.removeFromTop (12);

    // Knobs: one row if there's room, otherwise wrap
    const int n = knobs.size();
    const int knobW = 86;
    const int perRow = jmax (3, jmin (n, (r.getWidth()) / knobW));
    const int rows = (n + perRow - 1) / perRow;
    const int knobH = narrow ? 112 : 116;
    auto bottom = r.removeFromBottom (rows * knobH + 30);
    auto hintRow = bottom.removeFromBottom (24);
    reverseButton.setBounds (hintRow.removeFromRight (120));
    shapeHint.setBounds (hintRow);
    shapeHint.setVisible (! narrow);
    for (int i = 0; i < n; ++i)
    {
        const int row = i / perRow, col = i % perRow;
        const int inRow = jmin (perRow, n - row * perRow);
        const int w = bottom.getWidth() / perRow;
        const int xOff = (bottom.getWidth() - inRow * w) / 2;
        knobs[i]->setBounds (bottom.getX() + xOff + col * w, bottom.getY() + row * knobH, w, knobH);
    }

    r.removeFromBottom (8);
    irView.setBounds (r);
}
