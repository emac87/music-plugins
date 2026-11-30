#pragma once
#include "Widgets.h"

// "How it works": explains impulse responses, convolution and how to get a
// good capture, in plain language.
class GuidePage : public juce::Component
{
public:
    GuidePage();
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Content : public juce::Component
    {
        struct Section { const char* heading; const char* text; };  // UTF-8
        std::vector<Section> sections;
        int layout (int width);   // returns height
        void paint (juce::Graphics&) override;
        std::vector<std::pair<juce::Rectangle<float>, juce::TextLayout>> blocks;
    };
    juce::Viewport viewport;
    Content content;
};
