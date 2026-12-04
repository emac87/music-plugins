#include "PluginProcessor.h"
#include "PluginEditor.h"

LinkProcessor::LinkProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    hub->add (&source);
}

LinkProcessor::~LinkProcessor()
{
    hub->remove (&source);
}

void LinkProcessor::prepareToPlay (double sampleRate, int)
{
    const auto sr = (float) juce::jmax (8000.0, sampleRate);
    a1 = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 150.0f / sr);     // bass below about 150 Hz
    a2 = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 2000.0f / sr);    // highs above about 2 kHz
    lp1 = lp2 = 0;
}

bool LinkProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == layouts.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void LinkProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();

    // The audio is left exactly as it came in. Measure the first channel.
    if (n > 0 && buffer.getNumChannels() > 0)
    {
        const float* d = buffer.getReadPointer (0);
        float sb = 0, sm = 0, sh = 0, sl = 0;
        for (int i = 0; i < n; ++i)
        {
            const float x = d[i];
            lp1 += a1 * (x - lp1);
            lp2 += a2 * (x - lp2);
            const float m = lp2 - lp1, hi = x - lp2;
            sb += lp1 * lp1; sm += m * m; sh += hi * hi; sl += x * x;
        }
        const float inv = 1.0f / (float) n, fall = 0.8f;
        source.bass  = juce::jmax (std::sqrt (sb * inv), source.bass.load() * fall);
        source.mid   = juce::jmax (std::sqrt (sm * inv), source.mid.load() * fall);
        source.treb  = juce::jmax (std::sqrt (sh * inv), source.treb.load() * fall);
        source.level = juce::jmax (std::sqrt (sl * inv), source.level.load() * fall);
    }

    // MIDI on this track (notes and controllers; long system messages are skipped)
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        const int size = msg.getRawDataSize();
        if (size < 1 || size > 3 || msg.isSysEx())
            continue;
        const juce::uint8* raw = msg.getRawData();
        const juce::uint32 v = ((juce::uint32) raw[0] << 16) | ((juce::uint32) (size > 1 ? raw[1] : 0) << 8) | (juce::uint32) (size > 2 ? raw[2] : 0);
        int start1, size1, start2, size2;
        source.fifo.prepareToWrite (1, start1, size1, start2, size2);
        if (size1 > 0)
        {
            source.midi[(size_t) start1] = v;
            source.fifo.finishedWrite (1);
        }
    }

    // The host's tempo, beat and play state
    if (auto* playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            if (const auto bpm = position->getBpm())          source.bpm = *bpm;
            if (const auto ppq = position->getPpqPosition())  source.pos = *ppq;
            source.playing = position->getIsPlaying() ? 1 : 0;
        }
    }
    source.lastBlockMs = juce::Time::getMillisecondCounter();
}

juce::AudioProcessorEditor* LinkProcessor::createEditor()
{
    return new LinkEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LinkProcessor();
}
