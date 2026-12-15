#include "PluginProcessor.h"
#if ! OMNIDRIVE_HEADLESS
 #include "PluginEditor.h"
#endif

using namespace od;

// These belong to the session, not to the sound: presets leave them alone.
static bool isSessionParam (int i) { return i == gQuality || i == gPhase || i == gBypass || i == gDelta; }

juce::AudioProcessorValueTreeState::ParameterLayout OmnidriveProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (const auto& d : paramDefs())
    {
        const juce::ParameterID id { d.id, 1 };
        switch (d.kind)
        {
            case Kind::toggle:  l.add (std::make_unique<juce::AudioParameterBool> (id, d.name, d.def > 0.5f)); break;
            case Kind::choice:  l.add (std::make_unique<juce::AudioParameterChoice> (id, d.name, d.choices, (int) d.def)); break;
            case Kind::integer: l.add (std::make_unique<juce::AudioParameterInt> (id, d.name, (int) d.lo, (int) d.hi, (int) d.def)); break;
            default:
            {
                const float lo = d.lo, hi = d.hi;
                juce::NormalisableRange<float> r (lo, hi);
                if (d.kind == Kind::log)
                    r = juce::NormalisableRange<float> (lo, hi, [] (float a, float b, float x) { return a * std::pow (b / a, x); },
                                                        [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
                                                        [] (float a, float b, float v) { return juce::jlimit (a, b, v); });
                const ParamDef* pd = &d;
                l.add (std::make_unique<juce::AudioParameterFloat> (id, d.name, r, d.def, juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([pd] (float v, int) { return pd->text (v); })
                    .withValueFromStringFunction ([pd] (const juce::String& t)
                    {
                        float v = t.getFloatValue();
                        if (pd->unit == "%") v *= 0.01f;
                        if (pd->unit == "pan") v *= t.containsIgnoreCase ("L") ? -0.01f : 0.01f;
                        if (pd->unit == "Hz" && t.containsIgnoreCase ("k")) v *= 1000.0f;
                        if (pd->unit == "ms" && t.containsIgnoreCase ("s") && ! t.containsIgnoreCase ("ms")) v *= 1000.0f;
                        if (t.containsIgnoreCase ("inf")) v = pd->lo;
                        return juce::jlimit (pd->lo, pd->hi, v);
                    })));
            }
        }
    }
    return l;
}

OmnidriveProcessor::OmnidriveProcessor()
    : AudioProcessor (BusesProperties()
        .withInput ("Input", juce::AudioChannelSet::stereo(), true)
       #if ! JUCE_IOS
        .withInput ("Side-chain", juce::AudioChannelSet::stereo(), false)
       #endif
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undo, "OMNIDRIVE", layout())
{
    for (const auto& d : paramDefs()) { params.push_back (apvts.getParameter (d.id)); raw.push_back (apvts.getRawParameterValue (d.id)); }
    for (auto& c : ccMap) c = -1;
    for (auto& c : ccValue) c = -1.0f;
    apvts.state.addListener (this);
    loadFactory (0);
    undo.clearUndoHistory();
    other = fullState();
    startTimerHz (30);
}

OmnidriveProcessor::~OmnidriveProcessor() { stopTimer(); apvts.state.removeListener (this); }

bool OmnidriveProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != stereo && out != mono) return false;
    if (in != out && ! (in == mono && out == stereo)) return false;
    if (l.inputBuses.size() > 1) { const auto sc = l.getChannelSet (true, 1); if (! sc.isDisabled() && sc != mono && sc != stereo) return false; }
    return true;
}

void OmnidriveProcessor::prepareToPlay (double sr, int n)
{
    engine.prepare (sr, n);
    if (isApp()) makeDemos (sr);
    scratch.setSize (4, juce::jmax (16, n));
    setLatencySamples (engine.latencyFor ((int) value (gQuality), (int) value (gPhase)));
}

void OmnidriveProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int total = buffer.getNumSamples();
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (! msg.isController()) continue;
        const int cc = msg.getControllerNumber();
        const int want = learn.exchange (-1);
        if (want >= 0) { ccMap[cc] = want; lastMidiCc = cc; }
        if (ccMap[cc].load() >= 0) ccValue[cc] = (float) msg.getControllerValue() / 127.0f;
    }

    Transport t;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            t.bpm = pos->getBpm().orFallback (120.0); t.ppq = pos->getPpqPosition().orFallback (0.0); t.playing = pos->getIsPlaying();
            if (t.bpm < 10) t.bpm = 120;
        }

    auto main = getBusBuffer (buffer, true, 0);
    auto out = getBusBuffer (buffer, false, 0);
    const bool hasSc = getBusCount (true) > 1 && getBus (true, 1)->isEnabled() && getBusBuffer (buffer, true, 1).getNumChannels() > 0;
    const int cap = scratch.getNumSamples();
    if (total == 0 || cap == 0) return;
    const int dm = demo.load();
    if (isApp() && dm == 0) main.clear(); // the app only listens to the microphone when "Live input" is chosen, so it can't howl
    if (dm > 0 && dm <= 4 && demos[dm - 1].getNumSamples() > 0)
    {
        const auto& d = demos[dm - 1];
        t.playing = true; t.bpm = 120; t.ppq = demoPos / getSampleRate() * 2.0;
        for (int i = 0; i < total; ++i)
        {
            for (int c = 0; c < main.getNumChannels(); ++c) main.setSample (c, i, d.getSample (juce::jmin (c, 1), demoPos));
            demoPos = (demoPos + 1) % d.getNumSamples();
        }
    }
    for (int pos = 0; pos < total; pos += cap)          // some hosts send more than they promised
    {
        const int n = juce::jmin (cap, total - pos);
        scratch.copyFrom (0, 0, main, 0, pos, n);
        scratch.copyFrom (1, 0, main, main.getNumChannels() > 1 ? 1 : 0, pos, n);
        if (hasSc)
        {
            auto sc = getBusBuffer (buffer, true, 1);
            scratch.copyFrom (2, 0, sc, 0, pos, n); scratch.copyFrom (3, 0, sc, sc.getNumChannels() > 1 ? 1 : 0, pos, n);
        }
        Transport tt = t; tt.ppq += (double) pos / getSampleRate() * t.bpm / 60.0;
        engine.process (scratch.getWritePointer (0), scratch.getWritePointer (1), hasSc ? scratch.getReadPointer (2) : nullptr, hasSc ? scratch.getReadPointer (3) : nullptr,
                        n, raw.data(), tt, pos == 0 ? &midi : nullptr);
        if (out.getNumChannels() > 1) { out.copyFrom (0, pos, scratch, 0, 0, n); out.copyFrom (1, pos, scratch, 1, 0, n); }
        else { out.copyFrom (0, pos, scratch.getReadPointer (0), n, 0.5f); out.addFrom (0, pos, scratch.getReadPointer (1), n, 0.5f); }
    }
}

// Four short loops at 120 bpm, made here from scratch
void OmnidriveProcessor::makeDemos (double sr)
{
    if (demos[0].getNumSamples() == (int) (sr * 8)) return;
    juce::Random r (5);
    const double tau = juce::MathConstants<double>::twoPi;
    const int N = (int) (sr * 8);
    for (auto& d : demos) { d.setSize (2, N); d.clear(); }
    demoPos = 0;
    double kph = 0, bph = 0, sub = 0;
    for (int i = 0; i < N; ++i)
    {
        const double t = i / sr, beat = t * 2, s8 = beat * 2, s16 = beat * 4;
        const int bar16 = (int) s16 % 16;
        // drums
        static const int kick[] = { 1,0,0,0, 0,0,1,0, 0,0,1,0, 0,0,0,0 }, snare[] = { 0,0,0,0, 1,0,0,0, 0,0,0,0, 1,0,0,1 };
        auto since = [&] (const int* pat) { for (int b = 0; b < 16; ++b) if (pat[(bar16 - b + 16) % 16]) return (b + s16 - std::floor (s16)) / 8.0; return 9.0; };
        const double tk = since (kick), ts = since (snare), th = (s8 - std::floor (s8)) / 4.0;
        kph += (46 + 150 * std::exp (-tk * 45)) / sr;
        const double nz = r.nextDouble() * 2 - 1;
        const double k = 0.6 * std::sin (tau * kph) * std::exp (-tk * 9), sn = 0.3 * nz * std::exp (-ts * 24) + 0.25 * std::sin (tau * 185 * ts) * std::exp (-ts * 30), h = 0.09 * (r.nextDouble() * 2 - 1) * std::exp (-th * 45);
        demos[0].setSample (0, i, (float) (k + sn + h)); demos[0].setSample (1, i, (float) (k + sn * 0.9 + h * 0.6));
        // bass
        static const double bn[] = { 55, 55, 82.41, 55, 65.41, 65.41, 49, 73.42 };
        const double f = bn[(int) s8 % 8], e = s8 - std::floor (s8), amp = std::min (1.0, e * 120) * std::exp (-e * 1.2) * std::min (1.0, (1 - e) * 60);
        bph += f / sr; sub += f / sr;
        const double b = amp * (0.3 * std::sin (tau * sub) + 0.14 * (2 * (bph - std::floor (bph)) - 1));
        demos[1].setSample (0, i, (float) b); demos[1].setSample (1, i, (float) b);
        // keys
        static const double ch[4][4] = { { 220, 261.63, 329.63, 392 }, { 174.61, 220, 261.63, 329.63 }, { 130.81, 196, 261.63, 329.63 }, { 196, 246.94, 293.66, 392 } };
        const double bt = t - std::floor (t); double kl = 0, kr = 0;
        for (int n = 0; n < 4; ++n) { const double w = tau * ch[(int) t % 4][n] * bt, env = std::min (1.0, bt * 300) * std::exp (-bt * 2.2) * std::min (1.0, (1 - bt) * 80);
                                      kl += 0.09 * env * std::sin (w + 1.2 * std::exp (-bt * 6) * std::sin (w)); kr += 0.09 * env * std::sin (w * 1.0015 + 1.2 * std::exp (-bt * 6) * std::sin (w)); }
        demos[2].setSample (0, i, (float) kl); demos[2].setSample (1, i, (float) kr);
    }
    // guitar: plucked strings
    static const double gn[] = { 82.41, 123.47, 164.81, 98, 146.83, 196, 110, 164.81 };
    for (int n = 0; n < 16; ++n)
        for (int str = 0; str < 2; ++str)
        {
            const int len = juce::jmax (8, (int) (sr / (gn[n % 8] * (str ? 1.4983 : 1)))), start = (int) (n * sr * 0.5), dur = (int) (sr * 0.49);
            std::vector<float> line ((size_t) len); for (auto& x : line) x = r.nextFloat() * 2 - 1;
            float lp = 0;
            for (int i = 0; i < dur && start + i < N; ++i)
            {
                auto& x = line[(size_t) (i % len)]; const float nx = line[(size_t) ((i + 1) % len)], y = x; x = 0.4985f * (x + nx); lp += 0.35f * (y - lp);
                const float g = 0.28f * lp * juce::jmin (1.0f, (float) (dur - i) / (float) (sr * 0.01));
                demos[3].addSample (0, start + i, g); demos[3].addSample (1, start + i, g);
            }
        }
}

// =================================================================================== timer: things the audio thread asks for
void OmnidriveProcessor::timerCallback()
{
    if (getSampleRate() > 0)
    {
        const int want = engine.latencyFor ((int) value (gQuality), (int) value (gPhase));
        if (want != getLatencySamples()) setLatencySamples (want);
    }
    for (int cc = 0; cc < 128; ++cc)
    {
        const float v = ccValue[cc].exchange (-1.0f);
        const int p = ccMap[cc].load();
        if (v >= 0 && p >= 0) params[(size_t) p]->setValueNotifyingHost (v);
    }
    const int cc = lastMidiCc.exchange (-1);
    if (cc >= 0)
    {
        for (int i = 0; i < 128; ++i) if (i != cc && ccMap[i].load() == ccMap[cc].load()) { ccMap[i] = -1; extra().removeProperty ("cc" + juce::String (i), nullptr); }
        extra().setProperty ("cc" + juce::String (cc), paramDefs()[(size_t) ccMap[cc].load()].id, nullptr);
    }
}

int OmnidriveProcessor::ccFor (int p) const { for (int i = 0; i < 128; ++i) if (ccMap[i].load() == p) return i; return -1; }
void OmnidriveProcessor::forgetMidi (int p) { const int cc = ccFor (p); if (cc >= 0) { ccMap[cc] = -1; extra().removeProperty ("cc" + juce::String (cc), nullptr); } }

// =================================================================================== routing, steps, names
juce::ValueTree OmnidriveProcessor::extra() { return apvts.state.getOrCreateChildWithName ("EXTRA", nullptr); }

void OmnidriveProcessor::syncExtra()
{
    const auto e = extra();
    for (int i = 0; i < numModSlots; ++i)
    {
        const int d = paramIndex (e.getProperty ("d" + juce::String (i)).toString());
        mods.dst[i] = d; mods.src[i] = d < 0 ? 0 : (int) e.getProperty ("s" + juce::String (i), 0);
    }
    for (int l = 0; l < numLfos; ++l)
        for (int s = 0; s < numSteps; ++s)
        {
            const juce::String k = juce::String (l) + "_" + juce::String (s);
            static const float def[] = { 1, -0.5f, 0.5f, -1, 0.75f, -0.25f, 0.25f, -0.75f };
            mods.step[l][s] = juce::jlimit (-1.0f, 1.0f, (float) e.getProperty ("v" + k, def[s & 7]));
            mods.stepGlide[l][s] = juce::jlimit (0.0f, 1.0f, (float) e.getProperty ("g" + k, 0.1f));
        }
    for (int c = 0; c < 128; ++c) ccMap[c] = paramIndex (e.getProperty ("cc" + juce::String (c)).toString());
    ++stateVersion;
}

void OmnidriveProcessor::valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier&) { if (t.hasType ("EXTRA")) syncExtra(); }

int OmnidriveProcessor::addMod (int source, int dest, float amount)
{
    if (dest < 0 || ! paramDefs()[(size_t) dest].continuous()) return -1;
    int slot = -1;
    for (int i = 0; i < numModSlots; ++i) if (modSource (i) == source && modDest (i) == dest) return i;
    for (int i = numModSlots; --i >= 0;) if (modSource (i) == 0) slot = i;
    if (slot < 0) return -1;
    auto e = extra();
    e.setProperty ("s" + juce::String (slot), source, &undo);
    e.setProperty ("d" + juce::String (slot), paramDefs()[(size_t) dest].id, &undo);
    setValue (modBase + slot, amount);
    return slot;
}
void OmnidriveProcessor::setModSource (int slot, int s) { extra().setProperty ("s" + juce::String (slot), s, &undo); }
void OmnidriveProcessor::removeMod (int slot)
{
    auto e = extra();
    e.removeProperty ("s" + juce::String (slot), &undo); e.removeProperty ("d" + juce::String (slot), &undo);
    setValue (modBase + slot, 0);
    syncExtra();
}
void OmnidriveProcessor::setStep (int l, int s, float v) { extra().setProperty ("v" + juce::String (l) + "_" + juce::String (s), v, &undo); }
void OmnidriveProcessor::setStepGlide (int l, int s, float v) { extra().setProperty ("g" + juce::String (l) + "_" + juce::String (s), v, &undo); }
juce::String OmnidriveProcessor::macroName (int i) const
{
    const auto n = apvts.state.getChildWithName ("EXTRA").getProperty ("m" + juce::String (i)).toString();
    return n.isEmpty() ? "Macro " + juce::String (i + 1) : n;
}
void OmnidriveProcessor::setMacroName (int i, const juce::String& n) { extra().setProperty ("m" + juce::String (i), n, &undo); }

void OmnidriveProcessor::setValue (int i, float v)
{
    auto* p = params[(size_t) i];
    const float x = p->convertTo0to1 (v);
    if (std::abs (p->getValue() - x) < 1.0e-7f) return;
    p->beginChangeGesture(); p->setValueNotifyingHost (x); p->endChangeGesture();
}

// =================================================================================== bands
void OmnidriveProcessor::copyBand (int from, int to) { for (int i = 0; i < bandSize; ++i) setValue (bandP (to, i), value (bandP (from, i))); }

void OmnidriveProcessor::remapBands (std::function<int (int)> newIndex)
{
    for (int s = 0; s < numModSlots; ++s)
    {
        const int d = modDest (s);
        if (d < bandBase || d >= lfoBase) continue;
        const int b = (d - bandBase) / bandSize, nb = newIndex (b);
        if (nb < 0) removeMod (s);
        else if (nb != b) extra().setProperty ("d" + juce::String (s), paramDefs()[(size_t) (d + (nb - b) * bandSize)].id, &undo);
    }
}

int OmnidriveProcessor::splitBandAt (float f)
{
    const int n = (int) value (gBands);
    if (n >= numBands) return -1;
    undo.beginNewTransaction();
    int k = 0; while (k < n - 1 && value (gX1 + k) < f) ++k;
    remapBands ([k] (int b) { return b > k ? b + 1 : b; });
    for (int i = n; i > k; --i) copyBand (i - 1, i);
    for (int i = n - 1; i > k; --i) { setValue (gX1 + i, value (gX1 + i - 1)); setValue (gS1 + i, value (gS1 + i - 1)); }
    setValue (gX1 + k, f); setValue (gS1 + k, 1);
    setValue (gBands, (float) (n + 1));
    return k + 1;
}

void OmnidriveProcessor::removeBand (int k)
{
    const int n = (int) value (gBands);
    if (n <= 1 || k < 0 || k >= n) return;
    undo.beginNewTransaction();
    remapBands ([k] (int b) { return b == k ? -1 : b > k ? b - 1 : b; });
    for (int i = k; i < n - 1; ++i) copyBand (i + 1, i);
    for (int i = juce::jmax (0, k - 1); i < n - 2; ++i) { setValue (gX1 + i, value (gX1 + i + 1)); setValue (gS1 + i, value (gS1 + i + 1)); }
    setValue (gBands, (float) (n - 1));
}

void OmnidriveProcessor::copyToClipboard (int first, int count, juce::ValueTree& clip)
{
    clip = juce::ValueTree ("CLIP");
    for (int i = 0; i < count; ++i) clip.setProperty ("p" + juce::String (i), value (first + i), nullptr);
}
void OmnidriveProcessor::pasteFromClipboard (int first, const juce::ValueTree& clip)
{
    if (! clip.isValid()) return;
    undo.beginNewTransaction();
    for (int i = 0; i < clip.getNumProperties(); ++i) setValue (first + i, (float) clip.getProperty ("p" + juce::String (i)));
}
void OmnidriveProcessor::swapStages (int band, int a, int b)
{
    if (a == b) return;
    undo.beginNewTransaction();
    for (int i = 0; i < sCount; ++i)
    {
        const float x = value (stageP (band, a, i)), y = value (stageP (band, b, i));
        setValue (stageP (band, a, i), y); setValue (stageP (band, b, i), x);
    }
    for (int s = 0; s < numModSlots; ++s)          // the modulation travels with the stage
    {
        const int d = modDest (s), ra = d - stageP (band, a, 0), rb = d - stageP (band, b, 0);
        if (ra >= 0 && ra < sCount) extra().setProperty ("d" + juce::String (s), paramDefs()[(size_t) stageP (band, b, ra)].id, &undo);
        else if (rb >= 0 && rb < sCount) extra().setProperty ("d" + juce::String (s), paramDefs()[(size_t) stageP (band, a, rb)].id, &undo);
    }
}

void OmnidriveProcessor::randomise()
{
    juce::Random r;
    undo.beginNewTransaction();
    Preset p; p.name = "Surprise"; p.about = "Made by the dice";
    auto set = [&] (juce::String id, float v) { p.values.push_back ({ id, v }); };
    const int n = 1 + r.nextInt (4);
    set ("bands", (float) n);
    float f = 90.0f + r.nextFloat() * 160.0f;
    for (int i = 1; i < n; ++i) { set ("x" + juce::String (i), f); f *= 3.0f + r.nextFloat() * 3.0f; }
    juce::StringArray drives, filters;
    for (int b = 1; b <= n; ++b)
    {
        const juce::String q = "b" + juce::String (b) + "_";
        const int stages = b == 1 && n > 1 ? 1 : 1 + r.nextInt (3);
        for (int s = 1; s <= stages; ++s)
        {
            const juce::String z = q + "s" + juce::String (s) + "_";
            const int type = b == 1 && n > 1 ? r.nextInt (OddHarm) : r.nextInt (numTypes);      // keep the lows sane
            set (z + "on", 1); set (z + "type", (float) type); set (z + "drive", 4.0f + r.nextFloat() * (s == 1 ? 24.0f : 14.0f));
            set (z + "char", juce::String (typeInfo (type).group) == "Amp" ? 1.0f : r.nextFloat()); set (z + "mix", 0.5f + 0.5f * r.nextFloat());
            drives.add (z + "drive"); drives.add (z + "char");
        }
        if (r.nextFloat() < 0.3f) set (q + "routing", (float) r.nextInt (3));
        if (r.nextFloat() < 0.35f) { set (q + "ftype", (float) (1 + r.nextInt (8))); set (q + "ffreq", 200.0f * std::pow (20.0f, r.nextFloat())); set (q + "fres", r.nextFloat() * 0.6f); drives.add (q + "ffreq"); }
        if (r.nextFloat() < 0.25f) { set (q + "fb", r.nextFloat() * 0.7f); set (q + "fbfreq", 50.0f * std::pow (30.0f, r.nextFloat())); }
        set (q + "dyn", r.nextFloat() < 0.4f ? r.nextFloat() * 0.5f : 0.0f);
        drives.add (q + "mix");
    }
    for (int i = 1; i <= 2; ++i)
    {
        const juce::String q = "lfo" + juce::String (i) + "_";
        set (q + "shape", (float) r.nextInt (9)); set (q + "sync", (float) (3 + r.nextInt (13)));
        for (int k = 1 + r.nextInt (2); --k >= 0;) p.mods.push_back ({ msLfo1 + i - 1, drives[r.nextInt (drives.size())], (r.nextFloat() - 0.5f) * 0.8f });
    }
    std::vector<float> st; for (int i = 0; i < 8; ++i) st.push_back (r.nextFloat() * 2 - 1);
    p.steps.push_back ({ 0, st, 0.1f }); p.steps.push_back ({ 1, st, 0.4f });

    applyPreset (p);
}

// =================================================================================== presets and state
void OmnidriveProcessor::setPresetName (const juce::String& n, const juce::String& a)
{
    auto e = extra(); e.setProperty ("preset", n, nullptr); e.setProperty ("about", a, nullptr);
}
juce::String OmnidriveProcessor::presetName() const { return apvts.state.getChildWithName ("EXTRA").getProperty ("preset").toString(); }
juce::String OmnidriveProcessor::presetAbout() const { return apvts.state.getChildWithName ("EXTRA").getProperty ("about").toString(); }

void OmnidriveProcessor::applyPreset (const Preset& p)
{
    std::vector<float> v; for (const auto& d : paramDefs()) v.push_back (d.def);
    for (auto& kv : p.values) { const int i = paramIndex (kv.first); jassert (i >= 0); if (i >= 0) v[(size_t) i] = kv.second; }
    auto e = extra();
    for (int i = e.getNumProperties(); --i >= 0;) if (! e.getPropertyName (i).toString().startsWith ("cc")) e.removeProperty (e.getPropertyName (i), &undo);
    int slot = 0;
    for (auto& m : p.mods)
    {
        jassert (paramIndex (m.dst) >= 0);
        e.setProperty ("s" + juce::String (slot), m.src, &undo); e.setProperty ("d" + juce::String (slot), m.dst, &undo); v[(size_t) (modBase + slot++)] = m.amount;
    }
    for (auto& s : p.steps)
        for (size_t i = 0; i < s.values.size(); ++i)
        {
            const auto k = juce::String (s.lfo) + "_" + juce::String ((int) i);
            e.setProperty ("v" + k, s.values[i], &undo); e.setProperty ("g" + k, s.glide, &undo);
        }
    for (int i = 0; i < numMacros; ++i) if (p.macroNames[i].isNotEmpty()) e.setProperty ("m" + juce::String (i), p.macroNames[i], &undo);
    for (int i = 0; i < numParams; ++i) if (! isSessionParam (i)) setValue (i, v[(size_t) i]);
    syncExtra();
    setPresetName (p.name, p.about);
}

void OmnidriveProcessor::loadFactory (int index)
{
    const auto& p = factoryPresets()[(size_t) index];
    undo.beginNewTransaction();
    applyPreset (p);
    program = index;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

juce::File OmnidriveProcessor::userPresetFolder() const
{
   #if JUCE_IOS
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Presets");
   #elif JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets/Evan/Omnidrive");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Evan/Omnidrive/Presets");
   #endif
}
juce::Array<juce::File> OmnidriveProcessor::userPresets() const { auto f = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.omnidrive"); f.sort(); return f; }

bool OmnidriveProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty() || ! userPresetFolder().createDirectory()) return false;
    setPresetName (clean, "Your preset");
    const auto xml = fullState().createXml();
    return xml != nullptr && xml->writeTo (userPresetFolder().getChildFile (clean + ".omnidrive"));
}

void OmnidriveProcessor::loadUserPreset (const juce::File& f)
{
    if (auto xml = juce::XmlDocument::parse (f))
        if (xml->hasTagName (apvts.state.getType()))
        {
            undo.beginNewTransaction();
            restore (juce::ValueTree::fromXml (*xml), true);
            setPresetName (f.getFileNameWithoutExtension(), "Your preset");
        }
}

void OmnidriveProcessor::stepPreset (int dir)
{
    const auto user = userPresets(); const int nf = getNumPrograms(), total = nf + user.size();
    int cur = -1; const auto name = presetName();
    for (int i = 0; i < nf; ++i) if (factoryPresets()[(size_t) i].name == name) cur = i;
    for (int i = 0; i < user.size(); ++i) if (user[i].getFileNameWithoutExtension() == name) cur = nf + i;
    cur = cur < 0 ? program : (cur + dir + total) % total;
    if (cur < nf) loadFactory (cur); else loadUserPreset (user[cur - nf]);
}

juce::ValueTree OmnidriveProcessor::fullState() { auto s = apvts.copyState(); s.setProperty ("version", 1, nullptr); return s; }

void OmnidriveProcessor::restore (const juce::ValueTree& t, bool keepSession)
{
    float keep[4] { value (gQuality), value (gPhase), value (gBypass), value (gDelta) };
    auto s = t.createCopy();
    if (keepSession)
    {
        auto mine = extra(), theirs = s.getOrCreateChildWithName ("EXTRA", nullptr);
        for (int i = 0; i < 128; ++i) { const auto k = "cc" + juce::String (i); if (mine.hasProperty (k)) theirs.setProperty (k, mine[k], nullptr); else theirs.removeProperty (k, nullptr); }
    }
    apvts.replaceState (s);
    if (keepSession) { setValue (gQuality, keep[0]); setValue (gPhase, keep[1]); setValue (gBypass, keep[2]); setValue (gDelta, keep[3]); }
    syncExtra();
}

void OmnidriveProcessor::switchAB() { auto now = fullState(); restore (other, true); other = now; isB = ! isB; }

void OmnidriveProcessor::getStateInformation (juce::MemoryBlock& mb)
{
    auto s = fullState();
    s.setProperty ("w", editorSize.x, nullptr); s.setProperty ("h", editorSize.y, nullptr); s.setProperty ("program", program, nullptr);
    if (auto xml = s.createXml()) copyXmlToBinary (*xml, mb);
}
void OmnidriveProcessor::setStateInformation (const void* d, int n)
{
    if (auto xml = getXmlFromBinary (d, n))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto t = juce::ValueTree::fromXml (*xml);
            editorSize = { (int) t.getProperty ("w", 0), (int) t.getProperty ("h", 0) };
            program = juce::jlimit (0, getNumPrograms() - 1, (int) t.getProperty ("program", 0));
            restore (t, false);
            undo.clearUndoHistory();
        }
}

juce::AudioProcessorEditor* OmnidriveProcessor::createEditor() 
{
   #if OMNIDRIVE_HEADLESS
    return nullptr;
   #else
    return new OmnidriveEditor (*this);
   #endif
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OmnidriveProcessor(); }
