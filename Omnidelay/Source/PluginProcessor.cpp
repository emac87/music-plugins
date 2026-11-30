#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace od;

OmnidelayProcessor::OmnidelayProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "OMNIDELAY", createLayout())
{
    for (auto* p : getParameters())
        if (auto* pid = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
            raw.set (pid->paramID, apvts.getRawParameterValue (pid->paramID));

    for (auto& c : ccMap) c.store (-1);
    startTimerHz (30);
}

OmnidelayProcessor::~OmnidelayProcessor() { stopTimer(); }

bool OmnidelayProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void OmnidelayProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    monoScratch.assign ((size_t) juce::jmax (1, samplesPerBlock) * 2, 0.0f);
}

float OmnidelayProcessor::getRaw (const char* id) const
{
    if (auto* a = raw[juce::String (id)]) return a->load();
    jassertfalse;
    return 0.0f;
}

void OmnidelayProcessor::fillEngineParams (EngineParams& e, double bpm, double ppq, bool playing)
{
    e.mode = (int) getRaw (ID::mode);
    const bool sync = getRaw (ID::sync) > 0.5f;
    const bool link = getRaw (ID::link) > 0.5f;
    const double beatMs = 60000.0 / juce::jlimit (20.0, 400.0, bpm);
    e.timeLms = sync ? (float) (beatMs * divisionBeats ((int) getRaw (ID::divL))) : getRaw (ID::timeL);
    if (link) e.timeRms = e.timeLms;
    else e.timeRms = sync ? (float) (beatMs * divisionBeats ((int) getRaw (ID::divR))) : getRaw (ID::timeR);

    e.timeMode    = (int) getRaw (ID::timeMode);
    e.feedback    = getRaw (ID::feedback);
    e.crossfeed   = getRaw (ID::crossfeed);
    e.mix         = getRaw (ID::mix);
    e.inGainDb    = getRaw (ID::inputGain);
    e.outGainDb   = getRaw (ID::outputGain);
    e.width       = getRaw (ID::width);
    e.lowCut      = getRaw (ID::lowCut);
    e.highCut     = getRaw (ID::highCut);
    e.filterType  = (int) getRaw (ID::filterType);
    e.filterFreq  = getRaw (ID::filterFreq);
    e.filterRes   = getRaw (ID::filterRes);
    e.tilt        = getRaw (ID::tilt);
    e.drive       = getRaw (ID::drive);
    e.wow         = getRaw (ID::wow);
    e.flutter     = getRaw (ID::flutter);
    e.age         = getRaw (ID::age);
    e.taps        = (int) getRaw (ID::taps);
    e.tapSpread   = getRaw (ID::tapSpread);
    e.tapDecay    = getRaw (ID::tapDecay);
    e.tapPan      = getRaw (ID::tapPan);
    e.pitch       = getRaw (ID::pitch);
    e.shimmer     = getRaw (ID::shimmer);
    e.grainSize   = getRaw (ID::grainSize);
    e.grainDensity= getRaw (ID::grainDensity);
    e.grainSpray  = getRaw (ID::grainSpray);
    e.diffusion   = getRaw (ID::diffusion);
    e.bits        = getRaw (ID::bits);
    e.downsample  = getRaw (ID::downsample);
    e.duck        = getRaw (ID::duck);
    e.duckRelease = getRaw (ID::duckRelease);
    e.freeze      = getRaw (ID::freeze) > 0.5f;
    e.limiter     = getRaw (ID::limiter) > 0.5f;
    e.envAttack   = getRaw (ID::envAttack);
    e.envRelease  = getRaw (ID::envRelease);

    const char* shapeIds[2] = { ID::lfo1Shape, ID::lfo2Shape };
    const char* rateIds[2]  = { ID::lfo1Rate, ID::lfo2Rate };
    const char* syncIds[2]  = { ID::lfo1Sync, ID::lfo2Sync };
    const char* divIds[2]   = { ID::lfo1Div, ID::lfo2Div };
    for (int i = 0; i < 2; ++i)
    {
        e.lfoShape[i] = (int) getRaw (shapeIds[i]);
        e.lfoPhase[i] = -1.0f;
        if (getRaw (syncIds[i]) > 0.5f)
        {
            const double beats = divisionBeats ((int) getRaw (divIds[i]));
            e.lfoHz[i] = (float) (bpm / 60.0 / beats);
            if (playing && ppq >= 0.0)
                e.lfoPhase[i] = (float) std::fmod (ppq / beats, 1.0);
        }
        else
            e.lfoHz[i] = getRaw (rateIds[i]);
    }

    for (int i = 0; i < numModSlots; ++i)
    {
        e.modSrc[i] = (int) raw[ID::modSrc (i)]->load();
        e.modDst[i] = (int) raw[ID::modDst (i)]->load();
        e.modAmt[i] = raw[ID::modAmt (i)]->load();
    }
}

void OmnidelayProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();

    // MIDI learn / CC control
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (! msg.isController()) continue;
        const int cc = msg.getControllerNumber();
        const int learn = learnIndex.exchange (-1);
        if (learn >= 0)
        {
            for (auto& c : ccMap) if (c.load() == learn) c.store (-1);
            ccMap[(size_t) cc].store (learn);
        }
        const int target = ccMap[(size_t) cc].load();
        if (target >= 0)
        {
            const auto scope = ccFifo.write (1);
            if (scope.blockSize1 > 0) ccQueue[(size_t) scope.startIndex1] = { target, msg.getControllerValue() / 127.0f };
        }
    }

    double bpm = getRaw (ID::bpm), ppq = -1.0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) { bpm = *b; uiHostBpm.store ((float) *b); }
            else uiHostBpm.store (0.0f);
            if (auto q = pos->getPpqPosition()) ppq = *q;
            playing = pos->getIsPlaying();
        }

    fillEngineParams (ep, bpm, ppq, playing);

    const int inCh = getTotalNumInputChannels();
    const int outCh = getTotalNumOutputChannels();
    if (outCh == 0) return;

    float* left = buffer.getWritePointer (0);
    if (outCh == 1)
    {
        // Mono: run stereo internally into a scratch copy, fold back down.
        if ((int) monoScratch.size() < n) monoScratch.resize ((size_t) n);
        std::memcpy (monoScratch.data(), left, sizeof (float) * (size_t) n);
        float* right = monoScratch.data();
        engine.process (left, right, n, ep);
        for (int i = 0; i < n; ++i) left[i] = 0.5f * (left[i] + right[i]);
    }
    else
    {
        if (inCh == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);
        engine.process (left, buffer.getWritePointer (1), n, ep);
    }

    uiTimeMs[0].store (engine.lastTimeMs[0]);
    uiTimeMs[1].store (engine.lastTimeMs[1]);
    uiWetPeak.store (std::max (engine.lastWetPeak, uiWetPeak.load() * 0.9f));
    uiOutPeak.store (std::max (engine.lastOutPeak, uiOutPeak.load() * 0.9f));
    uiLfo1.store (engine.lastLfo[0]);
    uiLfo2.store (engine.lastLfo[1]);
    uiEnv.store (engine.lastEnv);
}

void OmnidelayProcessor::timerCallback()
{
    const auto scope = ccFifo.read (ccFifo.getNumReady());
    auto apply = [this] (int start, int size)
    {
        auto& params = getParameters();
        for (int i = start; i < start + size; ++i)
        {
            const auto [idx, v] = ccQueue[(size_t) i];
            if (juce::isPositiveAndBelow (idx, params.size()))
            {
                params[idx]->beginChangeGesture();
                params[idx]->setValueNotifyingHost (v);
                params[idx]->endChangeGesture();
            }
        }
    };
    apply (scope.startIndex1, scope.blockSize1);
    apply (scope.startIndex2, scope.blockSize2);
}

// ---------------- presets ----------------
int OmnidelayProcessor::getNumPrograms() { return (int) factoryPresets().size(); }

const juce::String OmnidelayProcessor::getProgramName (int index)
{
    if (juce::isPositiveAndBelow (index, (int) factoryPresets().size())) return factoryPresets()[(size_t) index].name;
    return {};
}

void OmnidelayProcessor::setCurrentProgram (int index) { loadFactoryPreset (index); }

void OmnidelayProcessor::setParamValue (const juce::String& id, float realValue)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
        p->endChangeGesture();
    }
}

void OmnidelayProcessor::loadFactoryPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) factoryPresets().size())) return;
    const auto& preset = factoryPresets()[(size_t) index];
    for (auto* p : getParameters())
    {
        if (auto* pid = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
            if (pid->paramID == ID::bpm) continue;   // keep the user's tempo
        p->setValueNotifyingHost (p->getDefaultValue());
    }
    for (const auto& [id, v] : preset.values) setParamValue (id, v);
    currentPreset = index;
    currentPresetName = preset.name;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

juce::File OmnidelayProcessor::getUserPresetFolder() const
{
   #if JUCE_IOS
    auto f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Presets");
   #else
    auto f = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Omnidelay").getChildFile ("Presets");
   #endif
    f.createDirectory();
    return f;
}

juce::Array<juce::File> OmnidelayProcessor::getUserPresets() const
{
    auto files = getUserPresetFolder().findChildFiles (juce::File::findFiles, false, "*.omnidelay");
    files.sort();
    return files;
}

bool OmnidelayProcessor::saveUserPreset (const juce::String& name)
{
    auto tree = apvts.copyState();
    tree.setProperty ("presetName", name, nullptr);
    if (auto xml = tree.createXml())
    {
        auto file = getUserPresetFolder().getChildFile (juce::File::createLegalFileName (name) + ".omnidelay");
        if (xml->writeTo (file))
        {
            currentPresetName = name;
            return true;
        }
    }
    return false;
}

bool OmnidelayProcessor::loadUserPreset (const juce::File& file)
{
    if (auto xml = juce::XmlDocument::parse (file))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        if (tree.hasType (apvts.state.getType()))
        {
            apvts.replaceState (tree);
            currentPresetName = file.getFileNameWithoutExtension();
            return true;
        }
    }
    return false;
}

// ---------------- A/B ----------------
void OmnidelayProcessor::switchAB (int slot)
{
    if (slot == currentAB) return;
    abSlots[currentAB] = apvts.copyState();
    if (abSlots[slot].isValid()) apvts.replaceState (abSlots[slot].createCopy());
    currentAB = slot;
}

void OmnidelayProcessor::copyCurrentToOther() { abSlots[1 - currentAB] = apvts.copyState(); }

// ---------------- tap tempo ----------------
void OmnidelayProcessor::tap()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (! tapTimes.isEmpty() && now - tapTimes.getLast() > 2000.0) tapTimes.clear();
    tapTimes.add (now);
    while (tapTimes.size() > 5) tapTimes.remove (0);
    if (tapTimes.size() < 2) return;

    const double interval = (tapTimes.getLast() - tapTimes.getFirst()) / (tapTimes.size() - 1);
    const bool sync = getRaw (ID::sync) > 0.5f;
    if (sync && uiHostBpm.load() <= 0.0f)
    {
        // Tempo-synced with no host tempo: tapped quarter notes set the tempo.
        setParamValue (ID::bpm, (float) juce::jlimit (40.0, 240.0, 60000.0 / interval));
    }
    else
    {
        setParamValue (ID::sync, 0.0f);
        setParamValue (ID::timeL, (float) juce::jlimit (1.0, 4000.0, interval));
        if (getRaw (ID::link) > 0.5f) setParamValue (ID::timeR, (float) juce::jlimit (1.0, 4000.0, interval));
    }
}

// ---------------- MIDI learn ----------------
static int paramIndexFor (juce::AudioProcessor& p, const juce::String& id)
{
    auto& params = p.getParameters();
    for (int i = 0; i < params.size(); ++i)
        if (auto* pid = dynamic_cast<juce::AudioProcessorParameterWithID*> (params[i]))
            if (pid->paramID == id) return i;
    return -1;
}

void OmnidelayProcessor::startMidiLearn (const juce::String& id) { learnIndex.store (paramIndexFor (*this, id)); }

void OmnidelayProcessor::clearMidiLearn (const juce::String& id)
{
    const int idx = paramIndexFor (*this, id);
    for (auto& c : ccMap) if (c.load() == idx) c.store (-1);
}

int OmnidelayProcessor::getMidiCCFor (const juce::String& id) const
{
    const int idx = paramIndexFor (const_cast<OmnidelayProcessor&> (*this), id);
    for (int cc = 0; cc < 128; ++cc) if (idx >= 0 && ccMap[(size_t) cc].load() == idx) return cc;
    return -1;
}

// ---------------- state ----------------
juce::ValueTree OmnidelayProcessor::createStateTree()
{
    auto tree = apvts.copyState();
    tree.setProperty ("presetName", currentPresetName, nullptr);
    juce::ValueTree midiTree ("MIDI");
    auto& params = getParameters();
    for (int cc = 0; cc < 128; ++cc)
    {
        const int idx = ccMap[(size_t) cc].load();
        if (idx >= 0 && idx < params.size())
            if (auto* pid = dynamic_cast<juce::AudioProcessorParameterWithID*> (params[idx]))
                midiTree.setProperty ("cc" + juce::String (cc), pid->paramID, nullptr);
    }
    tree.removeChild (tree.getChildWithName ("MIDI"), nullptr);
    tree.appendChild (midiTree, nullptr);
    return tree;
}

void OmnidelayProcessor::restoreStateTree (const juce::ValueTree& tree)
{
    if (! tree.hasType (apvts.state.getType())) return;
    apvts.replaceState (tree);
    currentPresetName = tree.getProperty ("presetName", "Init").toString();
    for (auto& c : ccMap) c.store (-1);
    const auto midiTree = tree.getChildWithName ("MIDI");
    for (int i = 0; i < midiTree.getNumProperties(); ++i)
    {
        const auto name = midiTree.getPropertyName (i).toString();
        const int cc = name.substring (2).getIntValue();
        if (juce::isPositiveAndBelow (cc, 128))
            ccMap[(size_t) cc].store (paramIndexFor (*this, midiTree.getProperty (name).toString()));
    }
}

void OmnidelayProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = createStateTree().createXml()) copyXmlToBinary (*xml, destData);
}

void OmnidelayProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes)) restoreStateTree (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* OmnidelayProcessor::createEditor() { return new OmnidelayEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OmnidelayProcessor(); }
