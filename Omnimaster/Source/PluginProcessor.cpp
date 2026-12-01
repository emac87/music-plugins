#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace om;

namespace
{
juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pct = AudioParameterFloatAttributes().withLabel ("%");
    auto db  = AudioParameterFloatAttributes().withLabel ("dB");
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "character", 1 }, "Character",
                                                          StringArray { "Clean", "Valve", "Punch", "Transparent" }, 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "eqAmount", 1 }, "Auto EQ", NormalisableRange<float> (0, 100, 1), 60, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "tilt", 1 }, "Tone", NormalisableRange<float> (-3, 3, 0.1f), 0, db));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "glue", 1 }, "Glue", NormalisableRange<float> (0, 100, 1), 40, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "width", 1 }, "Width", NormalisableRange<float> (0, 150, 1), 100, pct));
    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { "monoBass", 1 }, "Mono Bass", true));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "target", 1 }, "Target", NormalisableRange<float> (-20, -8, 0.5f), -13,
                                                         AudioParameterFloatAttributes().withLabel ("LUFS")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "ceiling", 1 }, "Ceiling", NormalisableRange<float> (-3, -0.1f, 0.1f), -1,
                                                         AudioParameterFloatAttributes().withLabel ("dBTP")));
    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { "autoLoud", 1 }, "Hold Loudness", true));
    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { "bypass", 1 }, "Bypass", false));
    return { p.begin(), p.end() };
}

float param (juce::AudioProcessorValueTreeState& s, const char* id) { return s.getRawParameterValue (id)->load(); }
}

OmnimasterProcessor::OmnimasterProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", makeLayout())
{
    for (auto& a : bandMeasured)   a = 0.0f;
    for (auto& a : bandCorrection) a = 0.0f;
    for (auto& a : bandApplied)    a = 0.0f;
    writerThread.startThread();
    startTimerHz (10);
}

OmnimasterProcessor::~OmnimasterProcessor()
{
    stopTimer();
    stopRecording();
    writerThread.stopThread (2000);
}

bool OmnimasterProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return l.getMainInputChannelSet() == out;
}

void OmnimasterProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    for (int b = 0; b < kBands; ++b)
    {
        for (auto& f : eq[b]) { f.c = bandCoefs (sr, b, eqSmoothed[b]); f.reset(); }
        analysisBand[b].c = makeBandPass (sr, kBandHz[b], 1.2);
        analysisBand[b].reset();
    }
    glue.prepare (sr);
    limiter.prepare (sr);
    inMeter.prepare (sr); preMeter.prepare (sr); outMeter.prepare (sr); rideInit = false; tpMeter.reset();
    sideHp.c = makeHighPass (sr, 120.0, 0.7071); sideHp.reset();
    dcL.c = dcR.c = makeHighPass (sr, 8.0, 0.7071); dcL.reset(); dcR.reset();
    dry.setSize (2, std::max (1, samplesPerBlock));
    setLatencySamples (limiter.latency());
}

void OmnimasterProcessor::startListening()
{
    // audio thread picks this up on the next block; plain writes are fine for these POD counters
    listenSamples = 0; listenBlocks = 0; listenInEnergy = 0;
    for (auto& e : bandEnergy) e = 0;
    listenProgress = 0;
    listening = true;
}

void OmnimasterProcessor::finishAnalysis()
{
    const int character = (int) param (apvts, "character");
    float measured[kBands], diff[kBands], mean = 0;
    for (int b = 0; b < kBands; ++b)
    {
        measured[b] = (float) (10.0 * std::log10 (bandEnergy[b] / std::max (1L, listenSamples) + 1e-20));
    }
    float mMean = 0; for (float m : measured) mMean += m; mMean /= kBands;
    for (int b = 0; b < kBands; ++b)
    {
        bandMeasured[(size_t) b] = measured[b] - mMean;
        diff[b] = targetCurve (character, b) - measured[b];
        mean += diff[b];
    }
    mean /= kBands;
    for (int b = 0; b < kBands; ++b)
        bandCorrection[(size_t) b] = std::clamp ((diff[b] - mean) * 0.75f, -4.5f, 4.5f);

    compRefDb = LoudnessMeter::lufs (listenInEnergy / (double) std::max (1L, listenBlocks));
    // first guess for the loudness gain; "Hold Loudness" then rides it to the exact target
    gainDb = std::clamp (param (apvts, "target") - compRefDb + 1.0f, -12.0f, 30.0f);
    rideInit = false; lossDb = 0; trimDb = 0; outWinFilled = 0;
    listening = false;
    analyzed = true;
    listenProgress = 1.0f;
}

void OmnimasterProcessor::updateEq (int numSamples)
{
    const float amount = param (apvts, "eqAmount") / 100.0f;
    const float tilt = param (apvts, "tilt");
    const int character = (int) param (apvts, "character");
    const float charScale = character == Transparent ? 0.5f : 1.0f;
    const float k = 1.0f - std::exp (-(float) numSamples / (float) (0.8 * sr));   // ~0.8 s glide
    for (int b = 0; b < kBands; ++b)
    {
        const float tiltDb = tilt * std::log2 (kBandHz[b] / 1000.0f) / std::log2 (12.0f);
        const float want = (analyzed ? bandCorrection[(size_t) b].load() * amount * charScale : 0.0f) + tiltDb;
        if (std::abs (want - eqSmoothed[b]) < 0.001f && std::abs (bandApplied[(size_t) b].load() - want) < 0.001f) continue;
        eqSmoothed[b] += (want - eqSmoothed[b]) * k;
        if (std::abs (want - eqSmoothed[b]) < 0.01f) eqSmoothed[b] = want;
        const Coefs c = bandCoefs (sr, b, eqSmoothed[b]);
        eq[b][0].c = c; eq[b][1].c = c;
        bandApplied[(size_t) b] = eqSmoothed[b];
    }
}

void OmnimasterProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numCh = std::min (2, buffer.getNumChannels());
    if (n == 0 || numCh == 0) return;
    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, n);

    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
    if (R == nullptr) { if (dry.getNumSamples() < n) return; R = dry.getWritePointer (1); std::copy (L, L + n, R); }

    if (meterResetRequest.exchange (false)) { outMeter.resetIntegrated(); tpMeter.reset(); }

    const int character = (int) param (apvts, "character");
    const bool bypass = param (apvts, "bypass") > 0.5f;
    const float target = param (apvts, "target");
    const float ceiling = dbToGain (param (apvts, "ceiling"));

    // ---- input loudness + listening
    const int inBlocks = inMeter.process (L, R, n);
    inShort = inMeter.shortTerm;
    const bool signalPresent = inMeter.momentary > -50.0f;
    if (listening && signalPresent)
    {
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (L[i] + R[i]);
            for (int b = 0; b < kBands; ++b) { const float y = analysisBand[b].process (m); bandEnergy[b] += (double) y * y; }
        }
        listenSamples += n;
        if (inBlocks > 0) { listenInEnergy += inMeter.lastBlockEnergy * inBlocks; listenBlocks += inBlocks; }
        listenProgress = (float) std::min (1.0, listenSamples / (kListenSeconds * sr));
        if (listenSamples >= (long) (kListenSeconds * sr)) finishAnalysis();
    }

    // keep a dry copy (delayed by nothing; loudness-matched bypass doesn't need sample alignment)
    if (bypass && dry.getNumSamples() >= n)
    {
        dry.copyFrom (0, 0, L, n);
        if (numCh > 1) dry.copyFrom (1, 0, R, n);
    }

    // ---- EQ
    updateEq (n);
    for (int b = 0; b < kBands; ++b)
        for (int i = 0; i < n; ++i) { L[i] = eq[b][0].process (L[i]); R[i] = eq[b][1].process (R[i]); }

    // ---- glue compression
    const float glueAmt = param (apvts, "glue") / 100.0f;
    {
        float ratio = 2.0f, attack = 30.0f, release = 250.0f;
        if (character == Punch)       { ratio = 2.5f; attack = 12.0f; release = 120.0f; }
        if (character == Transparent) { ratio = 1.6f; attack = 40.0f; release = 300.0f; }
        const float thr = analyzed ? compRefDb + 1.0f - glueAmt * 8.0f : 0.0f;
        glue.setup (thr, glueAmt > 0.001f ? ratio : 1.0f, attack, release);
        compGr = glue.process (L, R, n);
    }

    // ---- width / mono bass
    const float width = param (apvts, "width") / 100.0f;
    const bool monoBass = param (apvts, "monoBass") > 0.5f;
    if (numCh > 1 && (std::abs (width - 1.0f) > 0.001f || monoBass))
    {
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (L[i] + R[i]);
            float s = 0.5f * (L[i] - R[i]);
            if (monoBass) s = sideHp.process (s);
            s *= width;
            L[i] = m + s; R[i] = m - s;
        }
    }

    preMeter.process (L, R, n);   // loudness before the gain stage, for the loudness rider

    // ---- loudness gain (smoothed per sample)
    const float startGain = dbToGain (gainDbSmoothed);
    const float k = 1.0f - std::exp (-(float) n / (float) (0.5 * sr));
    gainDbSmoothed += (gainDb - gainDbSmoothed) * k;
    const float endGain = dbToGain (gainDbSmoothed);
    for (int i = 0; i < n; ++i)
    {
        const float g = startGain + (endGain - startGain) * (float) i / (float) n;
        L[i] *= g; R[i] *= g;
    }
    loudGainDb = gainDbSmoothed;

    // ---- character saturation (after gain so it reacts the same at any mix level)
    if (character == Valve || character == Punch)
    {
        const float mix = character == Valve ? 0.45f : 0.25f, even = character == Valve ? 0.06f : 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float l = L[i], r = R[i];
            L[i] = dcL.process (l + mix * (std::tanh (l) - l) + even * l * l);
            R[i] = dcR.process (r + mix * (std::tanh (r) - r) + even * r * r);
        }
    }

    // ---- true-peak limiter
    limiterGr = limiter.process (L, R, n, ceiling);

    // ---- output metering + loudness riding
    const int outBlocks = outMeter.process (L, R, n);
    tpMeter.process (L, R, n);
    outMomentary = outMeter.momentary; outShort = outMeter.shortTerm; outIntegrated = outMeter.integrated;
    outTruePeak = gainToDb (tpMeter.peak);

    // Loudness rider: long-term (~6 s) loudness going into the gain stage, plus a learned estimate of what the
    // saturation + limiter take off, gives the gain that lands the integrated loudness on the target.
    if (outBlocks > 0 && analyzed && ! listening && param (apvts, "autoLoud") > 0.5f && preMeter.momentary > -50.0f)
    {
        const double a = 1.0 - std::exp (-0.1 * outBlocks / 6.0);
        const double g2 = std::pow (10.0, gainDbSmoothed / 10.0);
        if (! rideInit)
        {
            ePre = preMeter.lastBlockEnergy; ePreGained = ePre * g2; eOut = outMeter.lastBlockEnergy; rideInit = true;
        }
        else
        {
            ePre       += (preMeter.lastBlockEnergy - ePre) * a;
            ePreGained += (preMeter.lastBlockEnergy * g2 - ePreGained) * a;
            eOut       += (outMeter.lastBlockEnergy - eOut) * a;
        }
        lossDb = std::clamp (LoudnessMeter::lufs (eOut) - LoudnessMeter::lufs (ePreGained), -20.0f, 3.0f);
        // slow integral trim on the gated 10 s loudness removes what the model misses (gating, limiter non-linearity)
        for (int b = 0; b < outBlocks; ++b)
        {
            outWin[(size_t) outWinPos] = outMeter.lastBlockEnergy;
            outWinPos = (outWinPos + 1) % (int) outWin.size();
            outWinFilled = std::min (outWinFilled + 1, (int) outWin.size());
        }
        if (outWinFilled >= 30)
            trimDb = std::clamp (trimDb + std::clamp (target - gatedWindowLufs(), -1.0f, 1.0f) * 0.015f * (float) outBlocks, -4.0f, 4.0f);
        const float want = std::clamp (target - LoudnessMeter::lufs (ePre) - lossDb + trimDb, -12.0f, 30.0f);
        const float maxStep = 0.08f * (float) outBlocks;
        gainDb += std::clamp (want - gainDb, -maxStep, maxStep);
    }

    // ---- loudness-matched bypass (Logic's "compare" behaviour)
    if (bypass && dry.getNumSamples() >= n)
    {
        if (outMeter.shortTerm > -60.0f && inMeter.shortTerm > -60.0f)
            matchDb += ((outMeter.shortTerm - inMeter.shortTerm) - matchDb) * k;
        const float g = dbToGain (std::clamp (matchDb, -24.0f, 30.0f));
        for (int i = 0; i < n; ++i)
        {
            L[i] = std::clamp (dry.getSample (0, i) * g, -ceiling, ceiling);
            if (numCh > 1) R[i] = std::clamp (dry.getSample (1, i) * g, -ceiling, ceiling);
        }
    }

    // ---- recorder
    if (recording.load())
    {
        const juce::ScopedTryLock sl (writerLock);
        if (sl.isLocked() && activeWriter != nullptr)
        {
            const float* chans[2] = { L, numCh > 1 ? R : L };
            activeWriter->write (chans, n);
            const long long total = recSamples.load() + n;
            recSamples = total;
            const int stopAfter = recStopAfterSeconds.load();
            if (stopAfter > 0 && total >= (long long) (stopAfter * sr)) autoStopRequested = true;
        }
    }
}

float OmnimasterProcessor::gatedWindowLufs() const
{
    double sum = 0; int cnt = 0;
    for (int i = 0; i < outWinFilled; ++i) if (LoudnessMeter::lufs (outWin[(size_t) i]) > -70.0f) { sum += outWin[(size_t) i]; ++cnt; }
    if (cnt == 0) return -100.0f;
    const float rel = LoudnessMeter::lufs (sum / cnt) - 10.0f;
    double s2 = 0; int c2 = 0;
    for (int i = 0; i < outWinFilled; ++i) if (LoudnessMeter::lufs (outWin[(size_t) i]) > rel) { s2 += outWin[(size_t) i]; ++c2; }
    return c2 > 0 ? LoudnessMeter::lufs (s2 / c2) : -100.0f;
}

// ---------------------------------------------------------------- recorder
juce::File OmnimasterProcessor::recordingsFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Omnimaster Recordings");
}

void OmnimasterProcessor::startRecording()
{
    stopRecording();
    auto folder = recordingsFolder();
    folder.createDirectory();
    auto file = folder.getNonexistentChildFile ("Omnimaster " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S"), ".wav");

    auto stream = std::make_unique<juce::FileOutputStream> (file);
    if (! stream->openedOk()) return;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> out (stream.release());
    auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}
                                                .withSampleRate (sr)
                                                .withNumChannels (2)
                                                .withBitsPerSample (24));
    if (writer == nullptr) return;

    threadedWriter = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), writerThread, 65536);
    { const juce::SpinLock::ScopedLockType l (fileLock); lastFile = file; }
    recSamples = 0;
    autoStopRequested = false;
    resetMeters();   // integrated loudness now describes the recording
    {
        const juce::ScopedLock sl (writerLock);
        activeWriter = threadedWriter.get();
    }
    recording = true;
}

void OmnimasterProcessor::stopRecording()
{
    recording = false;
    {
        const juce::ScopedLock sl (writerLock);
        activeWriter = nullptr;
    }
    threadedWriter.reset();   // flushes and closes the file
}

void OmnimasterProcessor::timerCallback()
{
    if (autoStopRequested.exchange (false)) stopRecording();
}

// ---------------------------------------------------------------- state
void OmnimasterProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    juce::ValueTree a ("ANALYSIS");
    a.setProperty ("analyzed", analyzed.load(), nullptr);
    a.setProperty ("compRef", compRefDb, nullptr);
    a.setProperty ("gain", gainDb, nullptr);
    a.setProperty ("stopAfter", recStopAfterSeconds.load(), nullptr);
    for (int b = 0; b < kBands; ++b)
    {
        a.setProperty ("c" + juce::String (b), bandCorrection[(size_t) b].load(), nullptr);
        a.setProperty ("m" + juce::String (b), bandMeasured[(size_t) b].load(), nullptr);
    }
    state.removeChild (state.getChildWithName ("ANALYSIS"), nullptr);
    state.appendChild (a, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void OmnimasterProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    auto a = state.getChildWithName ("ANALYSIS");
    if (a.isValid())
    {
        recStopAfterSeconds = (int) a.getProperty ("stopAfter", 0);
        if ((bool) a.getProperty ("analyzed", false))
        {
            compRefDb = (float) a.getProperty ("compRef", -20.0f);
            gainDb = gainDbSmoothed = (float) a.getProperty ("gain", 0.0f);
            for (int b = 0; b < kBands; ++b)
            {
                bandCorrection[(size_t) b] = (float) a.getProperty ("c" + juce::String (b), 0.0f);
                bandMeasured[(size_t) b] = (float) a.getProperty ("m" + juce::String (b), 0.0f);
            }
            analyzed = true; listening = false; listenProgress = 1.0f;
        }
    }
    apvts.replaceState (state);
}

juce::AudioProcessorEditor* OmnimasterProcessor::createEditor() { return new OmnimasterEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OmnimasterProcessor(); }
