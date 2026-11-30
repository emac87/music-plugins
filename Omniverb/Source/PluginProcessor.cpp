#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace ov;

OmniverbProcessor::OmniverbProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "OMNIVERB", createLayout())
{
    for (auto* p : getParameters())
        if (auto* pid = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
            raw.set (pid->paramID, apvts.getRawParameterValue (pid->paramID));

    for (auto& c : ccMap) c.store (-1);
    formats.registerBasicFormats();
    startTimerHz (20);
}

OmniverbProcessor::~OmniverbProcessor() { stopTimer(); }

bool OmniverbProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void OmniverbProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    engine.prepare (sampleRate, samplesPerBlock);
    monoScratch.assign ((size_t) juce::jmax (1, samplesPerBlock) * 2, 0.0f);
    for (auto& k : irKey) k.clear();   // rebuild IRs for the new rate
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr
        && juce::MessageManager::getInstance()->isThisTheMessageThread())
        updateImpulses (true);
}

float OmniverbProcessor::getRaw (const juce::String& id) const
{
    if (auto* a = raw[id]) return a->load();
    jassertfalse;
    return 0.0f;
}

float OmniverbProcessor::getHistory (int index) const
{
    const int w = engine.historyWrite.load();
    return engine.history[(size_t) ((w - index + historySize * 4) % historySize)];
}

void OmniverbProcessor::fillEngineParams (EngineParams& e, double bpm, double ppq, bool playing)
{
    const double beatMs = 60000.0 / juce::jlimit (20.0, 400.0, bpm);
    for (int s = 0; s < numSlots; ++s)
    {
        auto S = [s] (const char* n) { return ID::slot (s, n); };
        auto& sp = e.slot[s];
        sp.algo = (int) getRaw (S (ID::algo));
        sp.preMs = getRaw (S (ID::preSync)) > 0.5f ? (float) juce::jmin (2000.0, beatMs * divisionBeats ((int) getRaw (S (ID::preDiv))))
                                                    : getRaw (S (ID::pre));
        uiPreMs[s] = sp.preMs;
        sp.size = getRaw (S (ID::size));
        sp.decay = getRaw (S (ID::decay));
        sp.damp = getRaw (S (ID::damp));
        sp.diff = getRaw (S (ID::diff));
        sp.early = getRaw (S (ID::early));
        sp.modDepth = getRaw (S (ID::modDepth));
        sp.modRate = getRaw (S (ID::modRate));
        sp.chr = getRaw (S (ID::chr));
        sp.level = getRaw (S (ID::level));
    }
    e.routing     = (int) getRaw (ID::routing);
    e.blend       = getRaw (ID::blend);
    e.mix         = getRaw (ID::mix);
    e.inGainDb    = getRaw (ID::inputGain);
    e.outGainDb   = getRaw (ID::outputGain);
    e.width       = getRaw (ID::width);
    e.preLowCut   = getRaw (ID::preLowCut);
    e.preHighCut  = getRaw (ID::preHighCut);
    e.postLowCut  = getRaw (ID::postLowCut);
    e.postHighCut = getRaw (ID::postHighCut);
    e.bass        = getRaw (ID::bass);
    e.treble      = getRaw (ID::treble);
    e.duck        = getRaw (ID::duck);
    e.duckRelease = getRaw (ID::duckRelease);
    e.gate        = getRaw (ID::gate);
    e.gateHold    = getRaw (ID::gateHold);
    e.drive       = getRaw (ID::drive);
    e.shimmerPitch= getRaw (ID::shimmerPitch);
    e.freeze      = getRaw (ID::freeze) > 0.5f;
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
        e.modSrc[i] = (int) getRaw (ID::modSrc (i));
        e.modDst[i] = (int) getRaw (ID::modDst (i));
        e.modAmt[i] = getRaw (ID::modAmt (i));
    }
}

void OmniverbProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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

    uiWetPeak.store (std::max (engine.lastWetPeak, uiWetPeak.load() * 0.9f));
    uiOutPeak.store (std::max (engine.lastOutPeak, uiOutPeak.load() * 0.9f));
    uiLfo1.store (engine.lastLfo[0]);
    uiLfo2.store (engine.lastLfo[1]);
    uiEnv.store (engine.lastEnv);
}

void OmniverbProcessor::timerCallback()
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

    updateImpulses();
}

// ---------------- impulse responses ----------------
juce::File OmniverbProcessor::getImpulseFolder() const
{
   #if JUCE_IOS
    auto f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Impulses");
   #else
    auto f = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Omniverb").getChildFile ("Impulses");
   #endif
    f.createDirectory();
    return f;
}

bool OmniverbProcessor::loadImpulseFile (int slot, const juce::File& file)
{
    if (! juce::isPositiveAndBelow (slot, numSlots)) return false;
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples < 2) return false;

    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 20.0));
    juce::AudioBuffer<float> buf (2, len);
    reader->read (&buf, 0, len, 0, true, true);
    if (reader->numChannels == 1) buf.copyFrom (1, 0, buf, 0, 0, len);

    irFile[slot] = std::move (buf);
    irFileRate[slot] = reader->sampleRate;
    irPath[slot] = file.getFullPathName();
    irKey[slot].clear();
    updateImpulses (true);
    return true;
}

void OmniverbProcessor::clearImpulseFile (int slot)
{
    if (! juce::isPositiveAndBelow (slot, numSlots)) return;
    irFile[slot].setSize (0, 0);
    irPath[slot].clear();
    irKey[slot].clear();
    updateImpulses (true);
}

juce::String OmniverbProcessor::getImpulseName (int slot) const
{
    if (! juce::isPositiveAndBelow (slot, numSlots) || irPath[slot].isEmpty()) return "Built-in room IR";
    return juce::File (irPath[slot]).getFileNameWithoutExtension();
}

// Makes the impulse for a slot: the loaded file (or a generated room tail), then
// SIZE stretches it, DECAY fades it out, DAMPING darkens it and CHARACTER > 50% reverses it.
juce::AudioBuffer<float> OmniverbProcessor::buildImpulse (int s, double& irRate)
{
    auto S = [s] (const char* n) { return ID::slot (s, n); };
    const float size = getRaw (S (ID::size)), decay = getRaw (S (ID::decay)), damp = getRaw (S (ID::damp));
    const bool reverse = getRaw (S (ID::chr)) > 0.5f;

    juce::AudioBuffer<float> src;
    if (irFile[s].getNumSamples() > 1)
    {
        src.makeCopyOf (irFile[s]);
        irRate = irFileRate[s];
    }
    else
    {
        // Generated: exponentially decaying stereo noise that darkens over time, plus a few early reflections.
        irRate = currentSampleRate;
        const int len = (int) (irRate * juce::jlimit (0.2f, 8.0f, decay * 1.1f));
        src.setSize (2, len);
        src.clear();
        juce::Random rng (1234);
        for (int c = 0; c < 2; ++c)
        {
            float lp = 0.0f;
            auto* d = src.getWritePointer (c);
            for (int i = 0; i < len; ++i)
            {
                const float t = (float) i / (float) irRate;
                const float env = std::exp (-6.9f * t / std::max (0.1f, decay));
                const float cutoff = 0.95f - 0.8f * juce::jmin (1.0f, t / std::max (0.1f, decay));
                lp += cutoff * ((rng.nextFloat() * 2.0f - 1.0f) - lp);
                d[i] = lp * env;
            }
            const float erMs[] = { 7.1f, 11.3f, 17.9f, 23.4f, 31.0f, 41.7f };
            for (int k = 0; k < 6; ++k)
            {
                const int at = (int) (erMs[k] * (c ? 1.07f : 1.0f) * 0.001f * irRate);
                if (at < len) d[at] += (k % 2 ? -0.5f : 0.6f) * (1.0f - 0.1f * (float) k);
            }
        }
    }

    // Stretch by SIZE (0.5x .. 1.5x)
    const double stretch = 0.5 + juce::jlimit (0.0f, 1.0f, size);
    const int outLen = juce::jmax (2, (int) (src.getNumSamples() * stretch));
    juce::AudioBuffer<float> ir (2, outLen);
    for (int c = 0; c < 2; ++c)
    {
        const auto* in = src.getReadPointer (juce::jmin (c, src.getNumChannels() - 1));
        auto* out = ir.getWritePointer (c);
        for (int i = 0; i < outLen; ++i)
        {
            const double pos = i / stretch;
            const int i0 = (int) pos;
            const float f = (float) (pos - i0);
            const float a = in[juce::jmin (i0, src.getNumSamples() - 1)];
            const float b = in[juce::jmin (i0 + 1, src.getNumSamples() - 1)];
            out[i] = a + f * (b - a);
        }
    }
    // DECAY fade (only shortens a file IR), DAMPING, reverse
    const bool fileIR = irFile[s].getNumSamples() > 1;
    for (int c = 0; c < 2; ++c)
    {
        auto* d = ir.getWritePointer (c);
        float lp = 0.0f;
        const float a = std::exp (-2.0f * 3.14159265f * damp / (float) irRate);
        for (int i = 0; i < outLen; ++i)
        {
            if (fileIR && decay < 59.0f)
                d[i] *= std::exp (-6.9f * ((float) i / (float) irRate) / std::max (0.05f, decay));
            if (damp < 19000.0f) { lp = d[i] + a * (lp - d[i]); d[i] = lp; }
        }
        if (reverse) std::reverse (d, d + outLen);
    }
    return ir;
}

void OmniverbProcessor::updateImpulses (bool force)
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    for (int s = 0; s < numSlots; ++s)
    {
        auto S = [s] (const char* n) { return ID::slot (s, n); };
        if ((int) getRaw (S (ID::algo)) != Convolution) continue;
        const juce::String key = irPath[s] + "|" + juce::String (getRaw (S (ID::size)), 2) + "|" + juce::String (getRaw (S (ID::decay)), 2)
                                 + "|" + juce::String ((int) getRaw (S (ID::damp))) + "|" + juce::String (getRaw (S (ID::chr)) > 0.5f ? 1 : 0)
                                 + "|" + juce::String (currentSampleRate);
        if (key == irKey[s]) continue;
        if (! force && now - lastIrBuild[s] < 150.0) continue;
        double rate = currentSampleRate;
        auto ir = buildImpulse (s, rate);
        engine.slots[s].loadImpulse (std::move (ir), rate);
        irKey[s] = key;
        lastIrBuild[s] = now;
    }
}

// ---------------- presets ----------------
int OmniverbProcessor::getNumPrograms() { return (int) factoryPresets().size(); }

const juce::String OmniverbProcessor::getProgramName (int index)
{
    if (juce::isPositiveAndBelow (index, (int) factoryPresets().size())) return factoryPresets()[(size_t) index].name;
    return {};
}

void OmniverbProcessor::setCurrentProgram (int index) { loadFactoryPreset (index); }

void OmniverbProcessor::setParamValue (const juce::String& id, float realValue)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
        p->endChangeGesture();
    }
}

void OmniverbProcessor::loadFactoryPreset (int index)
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

juce::File OmniverbProcessor::getUserPresetFolder() const
{
   #if JUCE_IOS
    auto f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Presets");
   #else
    auto f = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Omniverb").getChildFile ("Presets");
   #endif
    f.createDirectory();
    return f;
}

juce::Array<juce::File> OmniverbProcessor::getUserPresets() const
{
    auto files = getUserPresetFolder().findChildFiles (juce::File::findFiles, false, "*.omniverb");
    files.sort();
    return files;
}

bool OmniverbProcessor::saveUserPreset (const juce::String& name)
{
    auto tree = createStateTree();
    tree.setProperty ("presetName", name, nullptr);
    if (auto xml = tree.createXml())
    {
        auto file = getUserPresetFolder().getChildFile (juce::File::createLegalFileName (name) + ".omniverb");
        if (xml->writeTo (file))
        {
            currentPresetName = name;
            return true;
        }
    }
    return false;
}

bool OmniverbProcessor::loadUserPreset (const juce::File& file)
{
    if (auto xml = juce::XmlDocument::parse (file))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        if (tree.hasType (apvts.state.getType()))
        {
            restoreStateTree (tree);
            currentPresetName = file.getFileNameWithoutExtension();
            return true;
        }
    }
    return false;
}

// ---------------- A/B ----------------
void OmniverbProcessor::switchAB (int slot)
{
    if (slot == currentAB) return;
    abSlots[currentAB] = apvts.copyState();
    if (abSlots[slot].isValid()) apvts.replaceState (abSlots[slot].createCopy());
    currentAB = slot;
}

void OmniverbProcessor::copyCurrentToOther() { abSlots[1 - currentAB] = apvts.copyState(); }

// ---------------- MIDI learn ----------------
static int paramIndexFor (juce::AudioProcessor& p, const juce::String& id)
{
    auto& params = p.getParameters();
    for (int i = 0; i < params.size(); ++i)
        if (auto* pid = dynamic_cast<juce::AudioProcessorParameterWithID*> (params[i]))
            if (pid->paramID == id) return i;
    return -1;
}

void OmniverbProcessor::startMidiLearn (const juce::String& id) { learnIndex.store (paramIndexFor (*this, id)); }

void OmniverbProcessor::clearMidiLearn (const juce::String& id)
{
    const int idx = paramIndexFor (*this, id);
    for (auto& c : ccMap) if (c.load() == idx) c.store (-1);
}

int OmniverbProcessor::getMidiCCFor (const juce::String& id) const
{
    const int idx = paramIndexFor (const_cast<OmniverbProcessor&> (*this), id);
    for (int cc = 0; cc < 128; ++cc) if (idx >= 0 && ccMap[(size_t) cc].load() == idx) return cc;
    return -1;
}

// ---------------- state ----------------
juce::ValueTree OmniverbProcessor::createStateTree()
{
    auto tree = apvts.copyState();
    tree.setProperty ("presetName", currentPresetName, nullptr);
    tree.setProperty ("irA", irPath[0], nullptr);
    tree.setProperty ("irB", irPath[1], nullptr);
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

void OmniverbProcessor::restoreStateTree (const juce::ValueTree& tree)
{
    if (! tree.hasType (apvts.state.getType())) return;
    apvts.replaceState (tree);
    currentPresetName = tree.getProperty ("presetName", "Init (Hall)").toString();
    const juce::String paths[2] = { tree.getProperty ("irA").toString(), tree.getProperty ("irB").toString() };
    for (int s = 0; s < numSlots; ++s)
    {
        if (paths[s].isNotEmpty() && juce::File (paths[s]).existsAsFile()) loadImpulseFile (s, juce::File (paths[s]));
        else if (paths[s].isEmpty() && irPath[s].isNotEmpty()) clearImpulseFile (s);
    }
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

void OmniverbProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = createStateTree().createXml()) copyXmlToBinary (*xml, destData);
}

void OmniverbProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes)) restoreStateTree (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* OmniverbProcessor::createEditor() { return new OmniverbEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OmniverbProcessor(); }
