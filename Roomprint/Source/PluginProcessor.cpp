#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // JUCE's Convolution normalises IRs to about -18 dB of energy; this brings the
    // wet signal back up to roughly the loudness of the dry signal.
    constexpr float wetMakeup = 4.0f;
    constexpr int maxCaptureSeconds = 40;
    const juce::StringArray shapeParamIDs { "size", "decay", "length", "reverse" };
}

RoomprintProcessor::RoomprintProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Roomprint", createLayout())
{
    pMix      = apvts.getRawParameterValue ("mix");
    pPredelay = apvts.getRawParameterValue ("predelay");
    pLowCut   = apvts.getRawParameterValue ("lowcut");
    pHighCut  = apvts.getRawParameterValue ("highcut");
    pWidth    = apvts.getRawParameterValue ("width");
    pOutput   = apvts.getRawParameterValue ("output");

    for (auto& id : shapeParamIDs)
        apvts.addParameterListener (id, this);

    lowCut.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    highCut.setType (juce::dsp::StateVariableTPTFilterType::lowpass);

    loadSyntheticPreset (2); // "Studio Live Room" so it makes sound straight away
    rebuildShapedIR();
    startTimerHz (8);
}

RoomprintProcessor::~RoomprintProcessor()
{
    stopTimer();
    for (auto& id : shapeParamIDs)
        apvts.removeParameterListener (id, this);
}

juce::AudioProcessorValueTreeState::ParameterLayout RoomprintProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto pct = [] (float v, int) { return String (roundToInt (v)) + "%"; };
    auto hz  = [] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; };

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix",
                    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "predelay", 1 }, "Pre-delay",
                    NormalisableRange<float> (0.0f, 250.0f, 0.1f, 0.5f), 0.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " ms"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "size", 1 }, "Size",
                    NormalisableRange<float> (50.0f, 200.0f, 1.0f), 100.0f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "decay", 1 }, "Decay",
                    NormalisableRange<float> (25.0f, 200.0f, 1.0f), 100.0f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "length", 1 }, "Length",
                    NormalisableRange<float> (5.0f, 100.0f, 1.0f), 100.0f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "lowcut", 1 }, "Low Cut",
                    NormalisableRange<float> (20.0f, 1000.0f, 1.0f, 0.4f), 20.0f, AudioParameterFloatAttributes().withStringFromValueFunction (hz)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "highcut", 1 }, "High Cut",
                    NormalisableRange<float> (1000.0f, 20000.0f, 1.0f, 0.4f), 20000.0f, AudioParameterFloatAttributes().withStringFromValueFunction (hz)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "width", 1 }, "Width",
                    NormalisableRange<float> (0.0f, 200.0f, 1.0f), 100.0f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output",
                    NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "reverse", 1 }, "Reverse", false));

    return { p.begin(), p.end() };
}

bool RoomprintProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    const bool inOk  = in  == juce::AudioChannelSet::mono() || in  == juce::AudioChannelSet::stereo();
    return outOk && inOk;
}

double RoomprintProcessor::getTailLengthSeconds() const
{
    return (double) shapedLengthSeconds.load() + 0.25;
}

//==============================================================================
void RoomprintProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, 2 };

    convolution.prepare (spec);
    predelay.setMaximumDelayInSamples ((int) (sampleRate * 0.3) + 4);
    predelay.prepare (spec);
    lowCut.prepare (spec);
    highCut.prepare (spec);

    dryBuffer.setSize (2, samplesPerBlock, false, false, true);
    wetBuffer.setSize (2, samplesPerBlock, false, false, true);

    for (auto* s : { &dryGain, &wetGain, &outGain, &widthSm, &predelaySm })
        s->reset (sampleRate, 0.05);

    const size_t capLen = (size_t) (sampleRate * maxCaptureSeconds);
    if (captureBuffer.size() != capLen)
    {
        captureBuffer.assign (capLen, 0.0f);
        captureEnvelope.assign (capLen / envelopeBlock + 1, 0.0f);
    }

    shapeDirty = true;
}

void RoomprintProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    if (n == 0) return;
    if (dryBuffer.getNumSamples() < n)  // host sent a bigger block than promised
    {
        buffer.clear();
        return;
    }

    // ---- Gather input --------------------------------------------------------
    float* dL = dryBuffer.getWritePointer (0);
    float* dR = dryBuffer.getWritePointer (1);
    if (numIn > 0)
    {
        std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + n, dL);
        if (numIn > 1) std::copy (buffer.getReadPointer (1), buffer.getReadPointer (1) + n, dR);
        else           std::copy (dL, dL + n, dR);
    }
    else
    {
        dryBuffer.clear (0, n);
    }

    float pk = 0;
    for (int i = 0; i < n; ++i) pk = std::max (pk, std::max (std::abs (dL[i]), std::abs (dR[i])));
    if (pk > inputPeak.load()) inputPeak = pk;

    // ---- Capture -------------------------------------------------------------
    if (capturing.load (std::memory_order_acquire))
    {
        const auto mode = captureMode.load();
        int pos = captureWritePos.load();
        const int limit = std::min (captureLimit.load(), (int) captureBuffer.size());
        const int sp = sweepPos.load();

        for (int i = 0; i < n && pos < limit; ++i, ++pos)
        {
            const float s = numIn > 1 ? 0.5f * (dL[i] + dR[i]) : dL[i];
            captureBuffer[(size_t) pos] = s;
            envAccum = std::max (envAccum, std::abs (s));
            if (++envCount >= envelopeBlock)
            {
                const size_t e = (size_t) pos / envelopeBlock;
                if (e < captureEnvelope.size()) captureEnvelope[e] = envAccum;
                envAccum = 0.0f; envCount = 0;
            }
        }
        captureWritePos.store (pos, std::memory_order_release);

        buffer.clear();
        if (mode == CaptureMode::sweep)
        {
            for (int i = 0; i < n; ++i)
            {
                const int idx = sp + i;
                const float s = idx < (int) sweep.size() ? sweep[(size_t) idx] : 0.0f;
                for (int c = 0; c < numOut; ++c) buffer.setSample (c, i, s);
            }
            sweepPos.store (sp + n);
        }
        if (pos >= limit) capturing = false;
        return;
    }

    if (inputArmed.load())
    {
        buffer.clear();
        return;
    }

    // ---- Reverb --------------------------------------------------------------
    const float mix = pMix->load() * 0.01f;
    dryGain.setTargetValue (std::cos (mix * juce::MathConstants<float>::halfPi));
    wetGain.setTargetValue (std::sin (mix * juce::MathConstants<float>::halfPi) * wetMakeup);
    outGain.setTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));
    widthSm.setTargetValue (pWidth->load() * 0.01f);
    predelaySm.setTargetValue (pPredelay->load() * 0.001f * (float) currentSampleRate.load());
    lowCut.setCutoffFrequency (pLowCut->load());
    highCut.setCutoffFrequency (std::min (pHighCut->load(), (float) currentSampleRate.load() * 0.45f));

    float* wL = wetBuffer.getWritePointer (0);
    float* wR = wetBuffer.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        predelay.setDelay (predelaySm.getNextValue());
        predelay.pushSample (0, dL[i]);
        predelay.pushSample (1, dR[i]);
        wL[i] = predelay.popSample (0);
        wR[i] = predelay.popSample (1);
    }

    juce::dsp::AudioBlock<float> wetBlock (wetBuffer.getArrayOfWritePointers(), 2, (size_t) n);
    juce::dsp::ProcessContextReplacing<float> ctx (wetBlock);
    convolution.process (ctx);
    if (pLowCut->load() > 21.0f)      lowCut.process (ctx);
    if (pHighCut->load() < 19900.0f)  highCut.process (ctx);

    float outPk = 0;
    for (int i = 0; i < n; ++i)
    {
        const float w = widthSm.getNextValue();
        const float mid = 0.5f * (wL[i] + wR[i]), side = 0.5f * (wL[i] - wR[i]) * w;
        const float dg = dryGain.getNextValue(), wg = wetGain.getNextValue(), og = outGain.getNextValue();
        const float l = (dL[i] * dg + (mid + side) * wg) * og;
        const float r = (dR[i] * dg + (mid - side) * wg) * og;
        if (numOut >= 2) { buffer.setSample (0, i, l); buffer.setSample (1, i, r); }
        else if (numOut == 1) buffer.setSample (0, i, 0.5f * (l + r));
        outPk = std::max (outPk, std::max (std::abs (l), std::abs (r)));
    }
    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    if (outPk > outputPeak.load()) outputPeak = outPk;
}

//==============================================================================
void RoomprintProcessor::parameterChanged (const juce::String&, float) { shapeDirty = true; }

void RoomprintProcessor::timerCallback()
{
    if (shapeDirty.exchange (false))
        rebuildShapedIR();
}

void RoomprintProcessor::rebuildShapedIR()
{
    rp::ShapeParams sp;
    sp.size    = apvts.getRawParameterValue ("size")->load() * 0.01f;
    sp.decay   = apvts.getRawParameterValue ("decay")->load() * 0.01f;
    sp.length  = apvts.getRawParameterValue ("length")->load() * 0.01f;
    sp.reverse = apvts.getRawParameterValue ("reverse")->load() > 0.5f;

    juce::AudioBuffer<float> src; double sr; float rt;
    {
        const juce::ScopedLock sl (irLock);
        src = sourceIR; sr = irSampleRate; rt = sourceRT60;
    }
    if (src.getNumSamples() == 0) return;

    auto shaped = rp::shapeIR (src, sr, rt, sp);
    shapedLengthSeconds = (float) (shaped.getNumSamples() / sr);
    {
        const juce::ScopedLock sl (irLock);
        shapedIR = shaped;
    }
    convolution.loadImpulseResponse (std::move (shaped), sr, juce::dsp::Convolution::Stereo::yes,
                                     juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::yes);
    sendChangeMessage();
}

//==============================================================================
void RoomprintProcessor::setSourceIR (juce::AudioBuffer<float> ir, double sampleRate, const juce::String& name, bool isCaptured)
{
    if (ir.getNumChannels() > 2) ir.setSize (2, ir.getNumSamples(), true);

    juce::AudioBuffer<float> mono (1, ir.getNumSamples());
    mono.copyFrom (0, 0, ir, 0, 0, ir.getNumSamples());
    if (ir.getNumChannels() > 1) { mono.addFrom (0, 0, ir, 1, 0, ir.getNumSamples()); mono.applyGain (0.5f); }
    const float rt = rp::estimateRT60 (mono.getReadPointer (0), mono.getNumSamples(), sampleRate);

    {
        const juce::ScopedLock sl (irLock);
        sourceIR = std::move (ir);
        irSampleRate = sampleRate;
        irName = name;
        sourceRT60 = rt;
        irCaptured = isCaptured;
    }
    shapeDirty = true;
    sendChangeMessage();
}

bool RoomprintProcessor::loadIRFromStream (std::unique_ptr<juce::InputStream> stream, const juce::String& name, juce::String& error)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (std::move (stream)));
    if (reader == nullptr) { error = "That file isn't an audio format Roomprint can read (try WAV or AIFF)."; return false; }

    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 20.0));
    if (len <= 0) { error = "The file is empty."; return false; }
    const int ch = (int) std::min (2u, reader->numChannels);
    juce::AudioBuffer<float> buf (ch, len);
    reader->read (&buf, 0, len, 0, true, ch > 1);
    setSourceIR (std::move (buf), reader->sampleRate, name, false);
    return true;
}

void RoomprintProcessor::loadSyntheticPreset (int index)
{
    const auto& presets = rp::getSyntheticPresets();
    if (! juce::isPositiveAndBelow (index, (int) presets.size())) return;
    const double sr = 48000.0;
    setSourceIR (rp::makeSyntheticIR (presets[(size_t) index], sr), sr, juce::String (presets[(size_t) index].name) + " (synthetic)", false);
}

juce::AudioBuffer<float> RoomprintProcessor::getSourceIR() const { const juce::ScopedLock sl (irLock); return sourceIR; }
juce::AudioBuffer<float> RoomprintProcessor::getShapedIR() const { const juce::ScopedLock sl (irLock); return shapedIR; }
double RoomprintProcessor::getIRSampleRate() const               { const juce::ScopedLock sl (irLock); return irSampleRate; }
juce::String RoomprintProcessor::getIRName() const               { const juce::ScopedLock sl (irLock); return irName; }
float RoomprintProcessor::getSourceRT60() const                  { const juce::ScopedLock sl (irLock); return sourceRT60; }
bool RoomprintProcessor::isIRCaptured() const                    { const juce::ScopedLock sl (irLock); return irCaptured; }

//==============================================================================
void RoomprintProcessor::setInputArmed (bool shouldBeArmed) { inputArmed = shouldBeArmed; }

void RoomprintProcessor::startCapture (CaptureMode mode, float maxSeconds)
{
    capturing = false;
    const double sr = currentSampleRate.load();
    if (mode == CaptureMode::sweep)
    {
        sweepF2 = (float) std::min (20000.0, sr * 0.45);
        sweep = rp::makeExpSweep (sr, sweepSeconds, sweepF1, sweepF2, 0.5f);
        maxSeconds = sweepSeconds + sweepTailSeconds;
    }
    std::fill (captureEnvelope.begin(), captureEnvelope.end(), 0.0f);
    envAccum = 0.0f; envCount = 0;
    sweepPos = 0;
    captureWritePos = 0;
    captureLimit = (int) std::min ((double) captureBuffer.size(), sr * juce::jlimit (0.5f, (float) maxCaptureSeconds, maxSeconds));
    captureMode = mode;
    capturing.store (true, std::memory_order_release);
}

void RoomprintProcessor::stopCapture() { capturing = false; }

bool RoomprintProcessor::isSweepFinished() const
{
    return captureMode.load() == CaptureMode::sweep && ! capturing.load() && captureWritePos.load() > 0;
}

std::vector<float> RoomprintProcessor::getCapturedAudio() const
{
    const int n = captureWritePos.load (std::memory_order_acquire);
    return std::vector<float> (captureBuffer.begin(), captureBuffer.begin() + n);
}

int RoomprintProcessor::copyCaptureEnvelope (std::vector<float>& dest) const
{
    const int count = std::min ((int) captureEnvelope.size(), captureWritePos.load() / envelopeBlock);
    dest.assign (captureEnvelope.begin(), captureEnvelope.begin() + count);
    return count;
}

float RoomprintProcessor::getCaptureSeconds() const
{
    return (float) (captureWritePos.load() / currentSampleRate.load());
}

//==============================================================================
void RoomprintProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::ValueTree irTree ("IR");
    {
        const juce::ScopedLock sl (irLock);
        irTree.setProperty ("name", irName, nullptr);
        irTree.setProperty ("sampleRate", irSampleRate, nullptr);
        irTree.setProperty ("channels", sourceIR.getNumChannels(), nullptr);
        irTree.setProperty ("length", sourceIR.getNumSamples(), nullptr);
        irTree.setProperty ("captured", irCaptured, nullptr);

        juce::MemoryOutputStream raw;
        {
            juce::GZIPCompressorOutputStream gz (raw, 6);
            for (int c = 0; c < sourceIR.getNumChannels(); ++c)
                gz.write (sourceIR.getReadPointer (c), sizeof (float) * (size_t) sourceIR.getNumSamples());
        }
        irTree.setProperty ("data", raw.getMemoryBlock(), nullptr);
    }
    state.removeChild (state.getChildWithName ("IR"), nullptr);
    state.appendChild (irTree, nullptr);

    juce::MemoryOutputStream mos (destData, false);
    state.writeToStream (mos);
}

void RoomprintProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto state = juce::ValueTree::readFromData (data, (size_t) sizeInBytes);
    if (! state.isValid() || ! state.hasType (apvts.state.getType())) return;

    auto irTree = state.getChildWithName ("IR");
    if (irTree.isValid())
    {
        const int ch = irTree["channels"], len = irTree["length"];
        if (auto* mb = irTree["data"].getBinaryData(); mb != nullptr && ch > 0 && len > 0)
        {
            juce::MemoryInputStream mis (*mb, false);
            juce::GZIPDecompressorInputStream gz (mis);
            juce::AudioBuffer<float> buf (ch, len);
            bool ok = true;
            for (int c = 0; c < ch && ok; ++c)
                ok = gz.read (buf.getWritePointer (c), (int) sizeof (float) * len) == (int) sizeof (float) * len;
            if (ok)
                setSourceIR (std::move (buf), (double) irTree["sampleRate"], irTree["name"].toString(), (bool) irTree["captured"]);
        }
        state.removeChild (irTree, nullptr);
    }
    apvts.replaceState (state);
    shapeDirty = true;
}

//==============================================================================
juce::AudioProcessorEditor* RoomprintProcessor::createEditor() { return new RoomprintEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RoomprintProcessor(); }
