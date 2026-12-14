#pragma once
#include "PluginProcessor.h"
#include <juce_audio_utils/juce_audio_utils.h>

class OrchestraLook : public juce::LookAndFeel_V4
{
public:
    OrchestraLook();
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (fontSize)); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::Font (juce::FontOptions (fontSize, juce::Font::bold)); }
    juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (15.0f)); }
    float fontSize = 13.0f;
    static const juce::Colour bg, panel, gold, ink, dim;
};

class OrchestraEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit OrchestraEditor (OrchestraProcessor&);
    ~OrchestraEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Row : public juce::Component
    {
        Row (OrchestraProcessor&, int channel);
        void paint (juce::Graphics&) override;
        void layout (float s);
        int ch;
        float led = 0, scale = 1;
        uint32_t seen = 0;
        juce::Label role;
        juce::ComboBox inst;
        juce::Slider vol, pan, rev;
        juce::TextButton mute { "M" }, solo { "S" }, test { "Play" };
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> aInst;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> aVol, aPan, aRev;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> aMute, aSolo;
    };
    struct Content : public juce::Component
    {
        OrchestraEditor& ed;
        explicit Content (OrchestraEditor& e) : ed (e) {}
        void paint (juce::Graphics& g) override { ed.paintContent (g); }
    };

    OrchestraProcessor& proc;
    OrchestraLook look;
    juce::Viewport viewport;
    Content content { *this };
    juce::OwnedArray<Row> rows;
    juce::TextButton demo { "Play demo" }, defaults { "Overture defaults" };
    juce::Slider hall, master;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> aHall, aMaster;
    float scale = 1;
    juce::String status;

    void paintContent (juce::Graphics&);
    void timerCallback() override;
    static constexpr int designW = 940, headerH = 112, rowH = 36, footerH = 44;
};
