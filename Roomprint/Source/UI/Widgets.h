#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>

namespace rpui
{
    namespace Colours
    {
        const juce::Colour bg       { 0xff0e1116 };
        const juce::Colour panel    { 0xff161b22 };
        const juce::Colour panel2   { 0xff1f2631 };
        const juce::Colour line     { 0xff2b3442 };
        const juce::Colour text     { 0xffe6edf3 };
        const juce::Colour dim      { 0xff8b97a6 };
        const juce::Colour accent   { 0xffffb547 };   // warm amber
        const juce::Colour accent2  { 0xff4fd1c5 };   // teal
        const juce::Colour good     { 0xff5bd67a };
        const juce::Colour warn     { 0xffffb547 };
        const juce::Colour bad      { 0xffff5d5d };
    }

    juce::Font font (float height, bool bold = false);

    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel();
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
        void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override { return font (14.0f); }
        juce::Font getPopupMenuFont() override { return font (15.0f); }
        // An AUv3 on iPhone/iPad (AUM, GarageBand...) can't open windows of its own, so menus and
        // combo-box lists are opened inside the plug-in's own view there.
        juce::Component* getParentComponentForMenuOptions (const juce::PopupMenu::Options&) override;
        juce::Font getTextButtonFont (juce::TextButton&, int h) override { return font (juce::jmin (15.0f, (float) h * 0.45f), true); }
    };

    // Mark a button as the main action on a page (filled amber).
    inline void makePrimary (juce::Button& b) { b.getProperties().set ("primary", true); }

    //==========================================================================
    // Big tappable choice card: icon, title, one-line description.
    class CardButton : public juce::Button
    {
    public:
        enum class Icon { clap, sweep, file };
        CardButton (const juce::String& title, const juce::String& description, Icon, bool highlighted);
        void paintButton (juce::Graphics&, bool over, bool down) override;
    private:
        juce::String desc; Icon icon; bool highlight;
    };

    //==========================================================================
    class Knob : public juce::Component
    {
    public:
        Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramID, const juce::String& label);
        void resized() override;
        juce::Slider slider;
    private:
        juce::Label name, value;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    //==========================================================================
    // Draws an IR: amplitude envelope in dB over time, with time grid and stats.
    class IRView : public juce::Component
    {
    public:
        void setIR (const juce::AudioBuffer<float>& ir, double sampleRate, float rt60, const juce::String& caption);
        void paint (juce::Graphics&) override;
    private:
        std::vector<float> envDb;   // per bin, -72..0
        double lengthSeconds = 0;
        float rt60 = -1;
        juce::String caption;
    };

    //==========================================================================
    class LevelMeter : public juce::Component
    {
    public:
        void pushPeak (float peak);   // call ~30x per second
        float getHeldDb() const { return heldDb; }
        void paint (juce::Graphics&) override;
    private:
        float levelDb = -80.0f, heldDb = -80.0f; int holdFrames = 0;
    };

    //==========================================================================
    // Live view of a capture in progress (one peak per envelope block).
    class LiveWave : public juce::Component
    {
    public:
        void setData (const std::vector<float>& env, float totalSecondsShown, double envRate, const std::vector<int>& markers);
        juce::String emptyText { "Waiting for audio..." };   // shown until there is something to draw
        void paint (juce::Graphics&) override;
    private:
        std::vector<float> env; std::vector<int> markers;
        float totalSeconds = 20.0f; double envRate = 187.5;
    };

    //==========================================================================
    // File helpers that work on macOS and iOS (incl. inside AUv3 sandboxes).
    // `owner` is any component inside the editor. On iPhone/iPad the file picker, menus and
    // messages are attached to the editor, because an AUv3 can't open windows of its own.
    juce::PopupMenu::Options menuFor (juce::Component* target);
    void showMessage (juce::Component* owner, const juce::String& title, const juce::String& text);

    void chooseAudioFile (juce::Component* owner, std::unique_ptr<juce::FileChooser>& holder, const juce::String& title,
                          std::function<void (std::unique_ptr<juce::InputStream>, juce::String name)> onChosen);

    void exportWav (juce::Component* owner, std::unique_ptr<juce::FileChooser>& holder, const juce::AudioBuffer<float>& ir, double sampleRate,
                    const juce::String& suggestedName, std::function<void (bool ok, juce::String message)> onDone);

    juce::String sanitiseFileName (const juce::String&);
}
