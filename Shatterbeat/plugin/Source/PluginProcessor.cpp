#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace sb;

juce::AudioProcessorValueTreeState::ParameterLayout ShatterbeatProcessor::layout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<AudioParameterFloat>(ParameterID { "mix", 1 }, "Mix", 0.f, 1.f, 1.f));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID { "pedal", 1 }, "Pedal", 0.f, 1.f, 0.f));
    l.add(std::make_unique<AudioParameterInt>(ParameterID { "pedalcc", 1 }, "Pedal CC", 1, 127, 11));
    l.add(std::make_unique<AudioParameterInt>(ParameterID { "notebase", 1 }, "Pad Note Base", 0, 112, 36));
    return l;
}

ShatterbeatProcessor::ShatterbeatProcessor()
    : AudioProcessor(BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      params(*this, nullptr, "PARAMS", layout()) {
    loadFactoryPresets(engine_);
    mixParam_ = params.getRawParameterValue("mix");
    pedalParam_ = params.getRawParameterValue("pedal");
    pedalCcParam_ = params.getRawParameterValue("pedalcc");
    noteBaseParam_ = params.getRawParameterValue("notebase");
}

bool ShatterbeatProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void ShatterbeatProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    engine_.prepare(sampleRate, juce::jmax(64, samplesPerBlock));
    monoScratch_.assign((size_t)juce::jmax(64, samplesPerBlock) * 2, 0.f);
}

void ShatterbeatProcessor::uiPad(int pad, bool down) {
    const auto scope = fifo_.write(1);
    if (scope.blockSize1 > 0) fifoData_[(size_t)scope.startIndex1] = { pad, down };
    else if (scope.blockSize2 > 0) fifoData_[(size_t)scope.startIndex2] = { pad, down };
}

void ShatterbeatProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch) buffer.clear(ch, 0, n);

    // ---- transport
    Transport t;
    if (auto* ph = getPlayHead()) {
        if (auto pos = ph->getPosition()) {
            if (auto bpm = pos->getBpm()) t.bpm = *bpm;
            t.playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition(); ppq && t.playing) { t.ppq = *ppq; t.hostProvidesPpq = true; }
        }
    }

    // ---- UI events
    if (int b = pendingBank_.exchange(-1); b >= 0) engine_.setBank(b);
    {
        const auto scope = fifo_.read(fifo_.getNumReady());
        auto run = [&](int start, int size) {
            for (int i = 0; i < size; ++i) {
                auto [pad, down] = fifoData_[(size_t)(start + i)];
                if (down) engine_.padDown(pad); else engine_.padUp(pad);
            }
        };
        run(scope.startIndex1, scope.blockSize1);
        run(scope.startIndex2, scope.blockSize2);
    }

    // ---- MIDI: notes = pads, program change = bank, CC = expression pedal (learnable)
    const int base = (int)*noteBaseParam_;
    for (const auto meta : midi) {
        const auto m = meta.getMessage();
        if (m.isNoteOn()) { int p = m.getNoteNumber() - base; if (p >= 0 && p < Engine::kPads) engine_.padDown(p); }
        else if (m.isNoteOff()) { int p = m.getNoteNumber() - base; if (p >= 0 && p < Engine::kPads) engine_.padUp(p); }
        else if (m.isProgramChange()) engine_.setBank(m.getProgramChangeNumber() % Engine::kBanks);
        else if (m.isController()) {
            if (learnPedal_.exchange(false)) {
                if (auto* p = params.getParameter("pedalcc"))
                    p->setValueNotifyingHost(p->convertTo0to1((float)m.getControllerNumber()));
            }
            if (m.getControllerNumber() == (int)*pedalCcParam_) {
                float v = (float)m.getControllerValue() / 127.f;
                engine_.setPedal(v);
            }
        }
    }
    // host automation / on-screen "Pedal" parameter: applies only when it moves, so MIDI CC and it can coexist
    const float pp = pedalParam_->load();
    if (std::abs(pp - lastPedalParam_) > 1e-4f) {
        if (lastPedalParam_ >= 0.f) engine_.setPedal(pp);
        lastPedalParam_ = pp;
    }

    engine_.setMix(mixParam_->load());

    float* L = buffer.getWritePointer(0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : L;
    if (L == R) {
        // mono: process a copy as stereo
        if ((int)monoScratch_.size() < n) monoScratch_.resize((size_t)n);   // only if host exceeds prepared size
        std::copy(L, L + n, monoScratch_.begin());
        engine_.process(L, monoScratch_.data(), n, t);
    } else {
        engine_.process(L, R, n, t);
    }

    uint32_t mask = 0;
    for (int i = 0; i < Engine::kPads; ++i) if (engine_.isPadActive(i)) mask |= (1u << i);
    activeMask_.store(mask);
    bankShown_.store(engine_.bank());
    pedalShown_.store(engine_.pedalSmoothed());
}

// ---------------------------------------------------------------- state
namespace {
juce::ValueTree presetToTree(const Preset& p) {
    juce::ValueTree v("PRESET");
    v.setProperty("name", juce::String(p.name), nullptr);
    v.setProperty("trigger", (int)p.trigger, nullptr);
    v.setProperty("quantize", p.quantize, nullptr);
    v.setProperty("time", (int)p.time, nullptr);
    v.setProperty("macro", (int)p.macro, nullptr);
    v.setProperty("wet", p.wet, nullptr);
    const auto& s = p.stutter;
    v.setProperty("st_div", s.division, nullptr); v.setProperty("st_cap", (int)s.capture, nullptr);
    v.setProperty("st_decay", s.repeatDecay, nullptr); v.setProperty("st_pitch", s.pitchStep, nullptr);
    v.setProperty("st_r0", s.rateStart, nullptr); v.setProperty("st_r1", s.rateEnd, nullptr);
    v.setProperty("st_ramp", s.rampBeats, nullptr); v.setProperty("st_rev", s.reverseAlternate, nullptr);
    v.setProperty("st_gate", s.gate, nullptr);
    const auto& r = p.riser;
    v.setProperty("rs_d0", r.divisionStart, nullptr); v.setProperty("rs_d1", r.divisionEnd, nullptr);
    v.setProperty("rs_r1", r.rateEnd, nullptr); v.setProperty("rs_auto", r.autoRampBeats, nullptr);
    v.setProperty("rs_filter", (int)r.filter, nullptr); v.setProperty("rs_c0", r.cutoffStartHz, nullptr);
    v.setProperty("rs_c1", r.cutoffEndHz, nullptr); v.setProperty("rs_step", r.stepped, nullptr);
    return v;
}
void treeToPreset(const juce::ValueTree& v, Preset& p) {
    p.name = v.getProperty("name", juce::String(p.name)).toString().toStdString();
    p.trigger = (TriggerMode)(int)v.getProperty("trigger", (int)p.trigger);
    p.quantize = v.getProperty("quantize", p.quantize);
    p.time = (TimeMode)(int)v.getProperty("time", (int)p.time);
    p.macro = (MacroSource)(int)v.getProperty("macro", (int)p.macro);
    p.wet = v.getProperty("wet", p.wet);
    auto& s = p.stutter;
    s.division = v.getProperty("st_div", s.division); s.capture = (Capture)(int)v.getProperty("st_cap", (int)s.capture);
    s.repeatDecay = v.getProperty("st_decay", s.repeatDecay); s.pitchStep = v.getProperty("st_pitch", s.pitchStep);
    s.rateStart = v.getProperty("st_r0", s.rateStart); s.rateEnd = v.getProperty("st_r1", s.rateEnd);
    s.rampBeats = v.getProperty("st_ramp", s.rampBeats); s.reverseAlternate = v.getProperty("st_rev", s.reverseAlternate);
    s.gate = v.getProperty("st_gate", s.gate);
    auto& r = p.riser;
    r.divisionStart = v.getProperty("rs_d0", r.divisionStart); r.divisionEnd = v.getProperty("rs_d1", r.divisionEnd);
    r.rateEnd = v.getProperty("rs_r1", r.rateEnd); r.autoRampBeats = v.getProperty("rs_auto", r.autoRampBeats);
    r.filter = (FilterType)(int)v.getProperty("rs_filter", (int)r.filter);
    r.cutoffStartHz = v.getProperty("rs_c0", r.cutoffStartHz); r.cutoffEndHz = v.getProperty("rs_c1", r.cutoffEndHz);
    r.stepped = v.getProperty("rs_step", r.stepped);
}
} // namespace

void ShatterbeatProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = params.copyState();
    juce::ValueTree banks("BANKS");
    for (int b = 0; b < Engine::kBanks; ++b)
        for (int i = 0; i < Engine::kPads; ++i) {
            auto t = presetToTree(engine_.preset(b, i));
            t.setProperty("bank", b, nullptr); t.setProperty("pad", i, nullptr);
            banks.appendChild(t, nullptr);
        }
    state.removeChild(state.getChildWithName("BANKS"), nullptr);
    state.appendChild(banks, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void ShatterbeatProcessor::setStateInformation(const void* data, int sizeInBytes) {
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (!xml) return;
    auto state = juce::ValueTree::fromXml(*xml);
    if (auto banks = state.getChildWithName("BANKS"); banks.isValid()) {
        for (auto t : banks) {
            int b = t.getProperty("bank", -1), i = t.getProperty("pad", -1);
            if (b >= 0 && b < Engine::kBanks && i >= 0 && i < Engine::kPads) treeToPreset(t, engine_.preset(b, i));
        }
        state.removeChild(banks, nullptr);
    }
    params.replaceState(state);
}

juce::AudioProcessorEditor* ShatterbeatProcessor::createEditor() { return new ShatterbeatEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShatterbeatProcessor(); }
