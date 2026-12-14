#include "PluginProcessor.h"
#include "PluginEditor.h"
#if JucePlugin_Build_Standalone
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

using namespace oo;

juce::AudioProcessorValueTreeState::ParameterLayout OrchestraProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    juce::StringArray choices { "Off" };
    for (auto& m : kMenu) choices.add (m.name);
    for (int c = 0; c < kParts; ++c)
    {
        const auto& d = kDefaults[c];
        const auto name = "Ch " + juce::String (c + 1) + " ";
        const int def = juce::String (d.inst).isEmpty() ? 0 : menuIndexOf (d.inst) + 1;
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { pid (c, "inst"), 1 }, name + "Instrument", choices, juce::jmax (0, def)));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { pid (c, "vol"), 1 }, name + "Volume",
               juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f, 2.5f), d.vol, juce::AudioParameterFloatAttributes().withLabel ("dB")));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { pid (c, "pan"), 1 }, name + "Pan",
               juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), d.pan));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { pid (c, "width"), 1 }, name + "Width",
               juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), d.width));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { pid (c, "rev"), 1 }, name + "Hall",
               juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), d.reverb));
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { pid (c, "mute"), 1 }, name + "Mute", false));
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { pid (c, "solo"), 1 }, name + "Solo", false));
    }
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "master", 1 }, "Master",
           juce::NormalisableRange<float> (-30.0f, 6.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "hall", 1 }, "Concert Hall",
           juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.7f));
    return l;
}

OrchestraProcessor::OrchestraProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "OvertureOrchestra", layout())
{
    for (int c = 0; c < kParts; ++c)
        pp[(size_t) c] = { params.getRawParameterValue (pid (c, "inst")), params.getRawParameterValue (pid (c, "vol")),
                           params.getRawParameterValue (pid (c, "pan")), params.getRawParameterValue (pid (c, "width")),
                           params.getRawParameterValue (pid (c, "rev")), params.getRawParameterValue (pid (c, "mute")),
                           params.getRawParameterValue (pid (c, "solo")) };
    master = params.getRawParameterValue ("master");
    hallAmt = params.getRawParameterValue ("hall");
    for (auto& n : noteCount) n.store (0);
    if (wrapperType == wrapperType_Standalone) startTimer (1500);
}

OrchestraProcessor::~OrchestraProcessor() { stopTimer(); }

void OrchestraProcessor::timerCallback()
{
#if JucePlugin_Build_Standalone
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
        for (auto& dev : juce::MidiInput::getAvailableDevices())
            if (! holder->deviceManager.isMidiInputDeviceEnabled (dev.identifier))
                holder->deviceManager.setMidiInputDeviceEnabled (dev.identifier, true);
#endif
}

void OrchestraProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
}

bool OrchestraProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void OrchestraProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    for (int c = 0; c < kParts; ++c)
    {
        const auto& p = pp[(size_t) c];
        PartSettings s;
        s.menu = (int) p.inst->load() - 1;
        s.volumeDb = p.vol->load();
        s.pan = p.pan->load();
        s.width = p.width->load();
        s.reverb = p.rev->load();
        s.mute = p.mute->load() > 0.5f;
        s.solo = p.solo->load() > 0.5f;
        engine.setPart (c, s);
    }
    engine.setMaster (master->load(), hallAmt->load());
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.isNoteOn() && msg.getChannel() >= 1 && msg.getChannel() <= kParts)
            noteCount[(size_t) msg.getChannel() - 1].fetch_add (1);
    }
    engine.process (buffer, midi);
    midi.clear();
}

void OrchestraProcessor::resetToOvertureDefaults()
{
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            r->setValueNotifyingHost (r->getDefaultValue());
}

void OrchestraProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = params.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void OrchestraProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (params.state.getType()))
            params.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* OrchestraProcessor::createEditor() { return new OrchestraEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OrchestraProcessor(); }
