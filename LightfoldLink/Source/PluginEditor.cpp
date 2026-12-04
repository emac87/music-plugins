#include "PluginEditor.h"

LinkEditor::LinkEditor (LinkProcessor& p) : juce::AudioProcessorEditor (&p), link (p)
{
    setSize (400, 210);
    startTimerHz (15);
}

void LinkEditor::paint (juce::Graphics& g)
{
    const auto amber = juce::Colour (0xffffd23f), cool = juce::Colour (0xff5fd4ff), dim = juce::Colour (0xff8b93a7);
    g.fillAll (juce::Colour (0xff0b0d12));
    auto area = getLocalBounds().reduced (20);

    g.setColour (amber);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("LIGHTFOLD LINK", area.removeFromTop (28), juce::Justification::centredLeft);

    g.setColour (juce::Colours::white.withAlpha (0.85f));
    g.setFont (juce::FontOptions (14.0f));
    g.drawFittedText ("Sends this track's sound, MIDI and the host's tempo to Lightfold on this computer. "
                      "The sound passes through unchanged.",
                      area.removeFromTop (58), juce::Justification::topLeft, 3);

    auto& hub = link.getHub();
    juce::String status;
    juce::Colour colour = dim;
    if (hub.lightfoldConnected())     { status = "Lightfold is connected"; colour = cool; }
    else if (hub.isListening())       { status = "Waiting for Lightfold. Open it on this computer."; }
    else                              { status = "Another music app on this computer is already linked to Lightfold."; }
    g.setColour (colour);
    g.drawFittedText (status, area.removeFromTop (40), juce::Justification::centredLeft, 2);

    // level meter
    auto meter = area.removeFromTop (12).toFloat();
    g.setColour (juce::Colour (0xff1b2030));
    g.fillRoundedRectangle (meter, 4.0f);
    g.setColour (cool);
    g.fillRoundedRectangle (meter.withWidth (meter.getWidth() * juce::jlimit (0.0f, 1.0f, link.currentLevel() * 3.0f)), 4.0f);
}
