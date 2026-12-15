#include "Engine.h"

namespace od
{
Engine::Engine (ModState& m) : ms (m)
{
    AutoGain::get();
    for (auto& s : sourceValue) s = 0;
    for (auto& s : live) s = -1;
    for (auto& s : lfoPhase) s = 0;
    for (int b = 0; b < numBands; ++b) { bandIn[b] = bandOut[b] = bandDyn[b] = 0; bandPtr[b][0] = bandBuf[b][0]; bandPtr[b][1] = bandBuf[b][1]; }
    for (auto& p : peakIn) p = 0;
    for (auto& p : peakOut) p = 0;
    scopeIn.assign (scopeSize, 0.0f); scopeOut.assign (scopeSize, 0.0f);
    for (int i = 0; i < numLfos; ++i) lfo[i].rng.s = 0xA5A5u * (uint32_t) (i + 3);
    smooth.assign (numParams, 0.0f); v.assign (numParams, 0.0f); target.assign (numParams, 0.0f);
}

int Engine::osFor (int q) const
{
    int o = juce::jlimit (0, 4, q);
    while (o > 0 && sr * (1 << o) > 800000.0) --o;
    return o;
}

int Engine::latencyFor (int q, int phase) const
{
    const int o = osFor (q), ph = phase ? 1 : 0;
    return (o > 0 && os[ph][o] ? juce::roundToInt (os[ph][o]->getLatencyInSamples()) : 0) + (ph ? split.latencyBase() : 0);
}

void Engine::prepare (double sampleRate, int blockSize)
{
    sr = sampleRate; maxBlock = juce::jmax (16, blockSize);
    for (int ph = 0; ph < 2; ++ph)
        for (int o = 1; o < 5; ++o)
        {
            os[ph][o] = std::make_unique<juce::dsp::Oversampling<float>> (2, (size_t) o,
                ph ? juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple : juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
            os[ph][o]->initProcessing ((size_t) maxBlock);
        }
    split.prepare (sr);
    for (auto& b : bands) b.prepare (40000);
    work.setSize (2, maxBlock); osOut.setSize (2, maxBlock * 16); osDry.setSize (2, maxBlock * 16);
    for (auto& d : bypassDelay) d.assign (65536, 0.0f);
    smoothK = 1.0f - std::exp (-(float) block / (float) (sr * 0.008));
    primed = false; curQuality = -1; lim = 1;
    for (auto& f : fol) f = Fol(); 
    for (auto& e : env) e = Env();
    notesHeld = 0; hitFast = hitSlow = 0;
}

void Engine::applyStructure (const float* p)
{
    curQuality = (int) p[gQuality]; curPhase = (int) p[gPhase]; curBands = (int) p[gBands];
    osLog2 = osFor (curQuality);
    const float fs = (float) (sr * (1 << osLog2));
    if (osLog2 > 0) os[curPhase][osLog2]->reset();
    split.configure (fs, osLog2, curPhase == 1, curBands);
    for (auto& b : bands) b.setRate (fs);
    latencyNow = latencyFor (curQuality, curPhase);
}

void Engine::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())  { ++notesHeld; noteOn = true; midiVal[0] = m.getFloatVelocity(); midiVal[1] = (float) m.getNoteNumber() / 127.0f; }
    else if (m.isNoteOff()) notesHeld = juce::jmax (0, notesHeld - 1);
    else if (m.isAllNotesOff() || m.isAllSoundOff()) notesHeld = 0;
    else if (m.isControllerOfType (1)) midiVal[2] = (float) m.getControllerValue() / 127.0f;
    else if (m.isPitchWheel()) midiVal[3] = ((float) m.getPitchWheelValue() - 8192.0f) / 8192.0f;
    else if (m.isChannelPressure()) midiVal[4] = (float) m.getChannelPressureValue() / 127.0f;
}

float Engine::lfoValue (int i, float ph, int shape)
{
    auto& L = lfo[i];
    const float glide = v[(size_t) lfoP (i, lGlide)];
    auto glideTo = [] (float a, float b, float t, float g)
    {
        if (g <= 0.001f || t < 1.0f - g) return a;
        const float x = (t - (1.0f - g)) / g;
        return a + (b - a) * x * x * (3.0f - 2.0f * x);
    };
    switch (shape)
    {
        case lsSine:     return std::sin (2.0f * kPi * ph);
        case lsTriangle: return ph < 0.25f ? 4 * ph : ph < 0.75f ? 2 - 4 * ph : 4 * ph - 4;
        case lsSawUp:    return 2 * ph - 1;
        case lsSawDown:  return 1 - 2 * ph;
        case lsSquare:   { const float g = clampf (glide, 0, 1); return ph < 0.5f ? glideTo (1, -1, ph * 2, g) : glideTo (-1, 1, ph * 2 - 1, g); }
        case lsRandom:   return glideTo (L.cur, L.next, ph, clampf (glide, 0, 1));
        case lsSmooth:   return glideTo (L.cur, L.next, ph, 1.0f);
        case lsDrift:    return L.drift;
        default:
        {
            const int n = juce::jlimit (2, numSteps, (int) v[(size_t) lfoP (i, lSteps)]);
            const float p = ph * (float) n; const int s = juce::jmin ((int) p, n - 1);
            return glideTo (ms.step[i][s].load (std::memory_order_relaxed), ms.step[i][(s + 1) % n].load (std::memory_order_relaxed),
                            p - (float) s, clampf (glide + ms.stepGlide[i][s].load (std::memory_order_relaxed), 0, 1));
        }
    }
}

void Engine::updateSources (const float* l, const float* r, const float* scL, const float* scR, int n, const Transport& t, double ppq)
{
    const float dt = (float) n / (float) sr;
    auto peakOf = [n] (const float* a, const float* b) { float p = 0; for (int i = 0; i < n; ++i) p = std::max (p, std::max (std::abs (a[i]), std::abs (b[i]))); return p; };
    const float pkIn = peakOf (l, r), pkSc = scL != nullptr ? peakOf (scL, scR) : 0.0f;

    // hit detector for LFO restarts
    hitFast += (pkIn > hitFast ? 0.7f : 1.0f - std::exp (-dt / 0.03f)) * (pkIn - hitFast);
    hitSlow += (1.0f - std::exp (-dt / 0.08f)) * (pkIn - hitSlow);
    hitWait = juce::jmax (0, hitWait - n);
    hit = false;
    if (hitWait == 0 && hitFast > 0.01f && hitFast > hitSlow * 2.0f) { hit = true; hitWait = (int) (sr * 0.07); hitSlow = hitFast; }

    for (int i = 0; i < numLfos; ++i)
    {
        auto& L = lfo[i];
        const float* p = v.data() + lfoP (i, 0);
        const double beats = syncBeats ((int) p[lSync]);
        const double hz = beats > 0 ? t.bpm / 60.0 / beats : (double) p[lRate];
        const int trig = (int) p[lTrig];
        const bool one = p[lOneShot] > 0.5f && trig >= ltAudio;
        if ((trig == ltAudio && hit) || (trig == ltMidi && noteOn)) { L.ph = 0; L.cycle = -1; L.done = false; }
        if (trig == ltSong && t.playing && beats > 0) L.ph = ppq / beats;
        else if (! L.done) L.ph += hz * dt;
        if (one && L.ph >= 1.0) { L.ph = 0.99999; L.done = true; }
        if (! one) L.done = false;
        const double q = L.ph + (one ? 0.0 : (double) p[lPhase]);
        const int cyc = (int) std::floor (q);
        float ph = (float) (q - std::floor (q));
        if (cyc != L.cycle) { L.cycle = cyc; L.cur = L.next; L.next = L.rng.bi(); }
        if (L.ph > 1.0e6) L.ph -= 1.0e6;
        lfoPhase[i].store (ph, std::memory_order_relaxed);
        const float b = p[lBalance];
        ph = ph < b ? ph / b * 0.5f : 0.5f + (ph - b) / (1.0f - b) * 0.5f;
        const float dk = std::min (0.5f, (float) hz * dt * 2.0f);
        L.drift = clampf (L.drift * (1.0f - dk * 0.3f) + L.rng.bi() * std::sqrt (dk) * 0.9f, -1, 1);
        float y = lfoValue (i, ph, (int) p[lShape]);
        L.last += (y - L.last) * (1.0f - std::exp (-dt / 0.0006f));       // takes the click out of hard edges
        y = L.last;
        src[msLfo1 + i] = p[lUni] > 0.5f ? 0.5f + 0.5f * y : y;
    }
    for (int i = 0; i < numFollowers; ++i)
    {
        const float* p = v.data() + folP (i, 0);
        const int s = (int) p[fSource];
        const float in = s == 0 ? pkIn : s == 1 ? pkSc : bandPk[juce::jlimit (0, numBands - 1, s - 2)];
        auto& f = fol[i];
        f.env += (1.0f - std::exp (-dt * 1000.0f / (in > f.env ? p[fAttack] : p[fRelease]))) * (in - f.env);
        f.slow += (1.0f - std::exp (-dt / 0.12f)) * (in - f.slow);
        src[msFol1 + i] = clampf (((int) p[fMode] == 0 ? f.env : std::max (0.0f, f.env - f.slow) * 2.0f) * dbToLin (p[fGain]), 0, 1);
    }
    for (int i = 0; i < numEnvs; ++i)
    {
        const float* p = v.data() + envP (i, 0);
        auto& e = env[i];
        bool gate;
        if ((int) p[nSource] == 2) { gate = notesHeld > 0; if (noteOn) e.stage = 1; }
        else
        {
            const float in = (int) p[nSource] == 1 ? pkSc : hitFast, th = dbToLin (p[nThresh]);
            gate = e.stage != 0 && e.stage != 4 ? in > th * 0.5f : in > th;
            if (gate && hit && (int) p[nSource] == 0) e.stage = 1;
        }
        if (gate && (e.stage == 0 || e.stage == 4)) e.stage = 1;
        if (! gate && e.stage > 0 && e.stage < 4 && ! (p[nSustain] < 0.001f && e.stage < 3)) e.stage = 4;
        if (e.stage == 1) { e.v += dt * 1000.0f / p[nAttack]; if (e.v >= 1) { e.v = 1; e.stage = 2; } }
        else if (e.stage == 2) { e.v += (1.0f - std::exp (-dt * 3000.0f / p[nDecay])) * (p[nSustain] - e.v); if (std::abs (e.v - p[nSustain]) < 0.002f) e.stage = 3; }
        else if (e.stage == 3) { e.v = p[nSustain]; if (! gate) e.stage = 4; }
        else if (e.stage == 4) { e.v *= std::exp (-dt * 3000.0f / p[nRelease]); if (e.v < 0.0005f) { e.v = 0; e.stage = 0; } }
        src[msEnv1 + i] = e.v;
    }
    src[msXyX] = v[(size_t) xyBase]; src[msXyY] = v[(size_t) xyBase + 1];
    for (int i = 0; i < numMacros; ++i) src[msMacro1 + i] = v[(size_t) (macroBase + i)];
    for (int i = 0; i < 5; ++i) src[msVelocity + i] += (midiVal[i] - src[msVelocity + i]) * 0.2f;
    noteOn = false;
}

void Engine::process (float* l, float* r, const float* scL, const float* scR, int n, const std::atomic<float>* const* raw,
                      const Transport& t, const juce::MidiBuffer* midi)
{
    jassert (n <= maxBlock);
    const auto& defs = paramDefs();
    for (int i = 0; i < numParams; ++i) target[(size_t) i] = raw[i]->load (std::memory_order_relaxed);
    if (! primed)
    {
        smooth = target; v = target;
        applyStructure (v.data());
        fade.snap (1); inG.snap (dbToLin (v[gInput])); outG.snap (dbToLin (v[gOutput])); mixG.snap (v[gMix]);
        bypassMix = v[gBypass] > 0.5f ? 1.0f : 0.0f;
        primed = true;
    }
    const bool restructure = (int) target[gQuality] != curQuality || (int) target[gPhase] != curPhase || (int) target[gBands] != curBands;
    if (restructure && fade.cur < 0.001f) { applyStructure (target.data()); }
    const bool fadingOut = (int) target[gQuality] != curQuality || (int) target[gPhase] != curPhase || (int) target[gBands] != curBands;

    // Peaks and the picture of the input
    auto peak = [n] (const float* x) { float p = 0; for (int i = 0; i < n; ++i) p = std::max (p, std::abs (x[i])); return p; };
    auto keepMax = [] (std::atomic<float>& a, float x) { if (x > a.load (std::memory_order_relaxed)) a.store (x, std::memory_order_relaxed); };
    keepMax (peakIn[0], peak (l)); keepMax (peakIn[1], peak (r));
    const int sp = scopePos.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i) scopeIn[(size_t) ((sp + i) & (scopeSize - 1))] = 0.5f * (l[i] + r[i]);

    // Delayed clean copy for bypass
    for (int i = 0; i < n; ++i) { const size_t w = (size_t) ((bypassPos + i) & 65535); bypassDelay[0][w] = l[i]; bypassDelay[1][w] = r[i]; }

    work.copyFrom (0, 0, l, n); work.copyFrom (1, 0, r, n);
    float* wp[2] = { work.getWritePointer (0), work.getWritePointer (1) };
    const bool midSide = (int) target[gChannel] == 1;
    if (midSide) for (int i = 0; i < n; ++i) { const float a = wp[0][i], b = wp[1][i]; wp[0][i] = 0.5f * (a + b); wp[1][i] = 0.5f * (a - b); }

    const int osf = 1 << osLog2;
    juce::dsp::AudioBlock<float> base (wp, 2, (size_t) n), up = base;
    if (osLog2 > 0) up = os[curPhase][osLog2]->processSamplesUp (base);
    float* ux[2] = { up.getChannelPointer (0), up.getChannelPointer (1) };

    // Which modulation is connected
    struct Slot { int s, d, a; };
    Slot slots[numModSlots]; int numSlots = 0;
    int dests[numModSlots]; float acc[numModSlots]; int numDests = 0;
    for (int i = 0; i < numModSlots; ++i)
    {
        const int s = ms.src[i].load (std::memory_order_relaxed), d = ms.dst[i].load (std::memory_order_relaxed);
        if (s <= 0 || s >= numModSources || d < 0 || d >= numParams || ! defs[(size_t) d].continuous()) continue;
        int k = 0; while (k < numDests && dests[k] != d) ++k;
        if (k == numDests) dests[numDests++] = d;
        slots[numSlots++] = { s, k, modBase + i };
    }

    auto midiIt = midi != nullptr ? midi->begin() : juce::MidiBufferIterator();
    const auto midiEnd = midi != nullptr ? midi->end() : juce::MidiBufferIterator();

    bool anySolo = false;
    for (int b = 0; b < curBands; ++b) anySolo |= target[(size_t) bandP (b, bSolo)] > 0.5f;

    for (int done = 0; done < n;)
    {
        const int m = juce::jmin (block, n - done), om = m * osf;
        while (midiIt != midiEnd && (*midiIt).samplePosition < done + m) { handleMidi ((*midiIt).getMessage()); ++midiIt; }
        updateSources (l + done, r + done, scL ? scL + done : nullptr, scR ? scR + done : nullptr, m, t, t.ppq + (double) done / sr * t.bpm / 60.0);

        for (int k = 0; k < numDests; ++k) acc[k] = 0;
        for (int k = 0; k < numSlots; ++k) acc[slots[k].d] += src[slots[k].s] * v[(size_t) slots[k].a];
        const float sk = m == block ? smoothK : smoothK * (float) m / (float) block;
        for (int i = 0; i < numParams; ++i)
        {
            const float d = target[(size_t) i] - smooth[(size_t) i];
            if (d == 0) continue;
            if (! defs[(size_t) i].continuous() || std::abs (d) < 1.0e-5f * (defs[(size_t) i].hi - defs[(size_t) i].lo)) smooth[(size_t) i] = target[(size_t) i];
            else smooth[(size_t) i] += d * sk;
        }
        std::copy (smooth.begin(), smooth.end(), v.begin());
        for (int k = 0; k < numDests; ++k)
        {
            const auto& d = defs[(size_t) dests[k]];
            v[(size_t) dests[k]] = d.from01 (d.to01 (v[(size_t) dests[k]]) + acc[k]);
        }
        v[gBands] = (float) curBands;

        inG.begin (dbToLin (v[gInput]), om);
        float* x[2] = { ux[0] + done * osf, ux[1] + done * osf };
        for (int i = 0; i < om; ++i) { const float g = inG.at (i); x[0][i] *= g; x[1][i] *= g; }
        inG.end (om);

        float fr[5]; int sl[5];
        for (int i = 0; i < 5; ++i) { fr[i] = v[(size_t) (gX1 + i)]; sl[i] = (int) v[(size_t) (gS1 + i)]; }
        split.setCrossovers (fr, sl);
        split.process (x[0], x[1], bandPtr, om);

        float* oL = osOut.getWritePointer (0) + done * osf; float* oR = osOut.getWritePointer (1) + done * osf;
        float* dL = osDry.getWritePointer (0) + done * osf; float* dR = osDry.getWritePointer (1) + done * osf;
        for (float* p : { oL, oR, dL, dR }) std::memset (p, 0, sizeof (float) * (size_t) om);
        for (int b = 0; b < curBands; ++b)
        {
            const float* p = v.data() + bandP (b, 0);
            const bool audible = p[bMute] < 0.5f && (! anySolo || p[bSolo] > 0.5f);
            bands[b].inPeak = 0;
            bands[b].process (bandPtr[b], oL, oR, dL, dR, om, p, audible, midSide, v[gAutoGain] > 0.5f, v[gFreeFb] > 0.5f);
            bandPk[b] = bands[b].inPeak;
            keepMax (bandIn[b], bands[b].inPeak);
        }
        // Mix, or only the difference
        mixG.begin (v[gMix], om); outG.begin (dbToLin (v[gOutput]), om);
        const bool delta = v[gDelta] > 0.5f, soft = (int) v[gSafety] == 1;
        for (int i = 0; i < om; ++i)
        {
            const float g = mixG.at (i), o = outG.at (i);
            float a = delta ? (oL[i] - dL[i]) * g : dL[i] + (oL[i] - dL[i]) * g;
            float b = delta ? (oR[i] - dR[i]) * g : dR[i] + (oR[i] - dR[i]) * g;
            if (midSide) { const float mm = a, ss = b; a = mm + ss; b = mm - ss; }
            a *= o; b *= o;
            if (soft)   // untouched below -2 dB, rounded off to 0 dB above
            {
                auto sc = [] (float y) { const float e = std::abs (y); return e <= 0.8f ? y : (y < 0 ? -1.0f : 1.0f) * (0.8f + 0.2f * tsat ((e - 0.8f) * 5.0f)); };
                a = sc (a); b = sc (b);
            }
            x[0][i] = a; x[1][i] = b;
        }
        mixG.end (om); outG.end (om);
        done += m;
    }

    if (osLog2 > 0) os[curPhase][osLog2]->processSamplesDown (base);

    // Limiter, structure fades and bypass, at the normal rate
    const bool limOn = (int) target[gSafety] == 2;
    const float ceil = 0.966f, rel = 1.0f - std::exp (-1.0f / (float) (sr * 0.09));
    const float maxStep = 1.0f / (float) (sr * 0.005);
    const float byT = target[gBypass] > 0.5f ? 1.0f : 0.0f;
    float minLim = 1;
    const float fdTarget = fadingOut ? 0.0f : 1.0f;
    for (int i = 0; i < n; ++i)
    {
        float a = wp[0][i], b = wp[1][i];
        if (! std::isfinite (a) || ! std::isfinite (b)) { a = b = 0; }
        if (limOn)
        {
            const float p = std::max (std::abs (a), std::abs (b)), need = p > ceil ? ceil / p : 1.0f;
            lim = need < lim ? need : lim + (need - lim) * rel;
            a *= lim; b *= lim; minLim = std::min (minLim, lim);
        }
        fade.cur += clampf (fdTarget - fade.cur, -maxStep, maxStep);
        a *= fade.cur; b *= fade.cur;
        bypassMix += clampf (byT - bypassMix, -maxStep, maxStep);
        if (bypassMix > 0)
        {
            const size_t w = (size_t) ((bypassPos + i - latencyNow) & 65535);
            a = lerp (a, bypassDelay[0][w], bypassMix); b = lerp (b, bypassDelay[1][w], bypassMix);
        }
        l[i] = a; r[i] = b;
    }
    if (! limOn) lim = 1;
    bypassPos = (bypassPos + n) & 65535;
    limiterDb.store (linToDb (minLim), std::memory_order_relaxed);

    keepMax (peakOut[0], peak (l)); keepMax (peakOut[1], peak (r));
    for (int i = 0; i < n; ++i) scopeOut[(size_t) ((sp + i) & (scopeSize - 1))] = 0.5f * (l[i] + r[i]);
    scopePos.store ((sp + n) & (scopeSize - 1), std::memory_order_release);
    for (int b = 0; b < numBands; ++b) { keepMax (bandOut[b], bands[b].outPeak); bands[b].outPeak = 0; bandDyn[b].store (bands[b].dynGainDb, std::memory_order_relaxed); }
    for (int i = 0; i < numModSources; ++i) sourceValue[i].store (src[i], std::memory_order_relaxed);
    for (int i = 0; i < numParams; ++i)
        if (live[i].load (std::memory_order_relaxed) >= 0 && std::find (dests, dests + numDests, i) == dests + numDests) live[i].store (-1.0f, std::memory_order_relaxed);
    for (int k = 0; k < numDests; ++k) live[dests[k]].store (defs[(size_t) dests[k]].to01 (v[(size_t) dests[k]]), std::memory_order_relaxed);
}
}
