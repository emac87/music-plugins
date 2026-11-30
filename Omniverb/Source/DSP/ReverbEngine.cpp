#include "ReverbEngine.h"

namespace ov
{
using namespace ov::dsp;

void ReverbEngine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& s : slots) s.prepare (sampleRate, chunk);
    const float fsr = (float) sr;
    modEnv.set (10.0f, 250.0f, fsr);
    duckEnv.set (5.0f, 300.0f, fsr);
    gateEnv.set (0.5f, 30.0f, fsr);
    histLen = std::max (64, (int) (0.015 * sr));
    reset();
}

void ReverbEngine::reset()
{
    for (auto& s : slots) s.reset();
    for (auto* f : { &preHpL, &preHpR, &preLpL, &preLpR, &postHpL, &postHpR, &postLpL, &postLpR }) f->reset();
    for (auto* b : { &bassL, &bassR, &trebL, &trebR }) b->reset();
    for (auto& l : lfo) l.reset();
    gateGain = 1; gateHoldLeft = 0; envVal = 0;
    std::fill (std::begin (history), std::end (history), 0.0f);
}

float ReverbEngine::modValue (int dest) const { return modSum[dest]; }

void ReverbEngine::process (float* left, float* right, int n, const EngineParams& p)
{
    // Host-synced LFOs: lock phase at the start of each block.
    for (int i = 0; i < 2; ++i)
        if (p.lfoPhase[i] >= 0.0f) lfo[i].phase = p.lfoPhase[i];

    wetPeakAcc = outPeakAcc = 0.0f;
    for (int pos = 0; pos < n; pos += chunk)
        processChunk (left + pos, right + pos, std::min (chunk, n - pos), p);
    lastWetPeak = wetPeakAcc;
    lastOutPeak = outPeakAcc;
}

void ReverbEngine::processChunk (float* left, float* right, int n, const EngineParams& base)
{
    const float fsr = (float) sr;

    // ---- modulation sources (advanced once per chunk) ----
    modEnv.set (base.envAttack, base.envRelease, fsr);
    float envPeak = 0.0f;
    for (int i = 0; i < n; ++i) envPeak = modEnv.process (0.5f * (left[i] + right[i]));
    envVal = clampf (envPeak * 2.5f, 0.0f, 1.0f);
    for (int i = 0; i < 2; ++i)
        lfoVal[i] = lfo[i].advance (base.lfoHz[i] * (float) n / fsr, base.lfoShape[i]);
    lastLfo[0] = lfoVal[0]; lastLfo[1] = lfoVal[1]; lastEnv = envVal;

    std::fill (std::begin (modSum), std::end (modSum), 0.0f);
    for (int m = 0; m < numModSlots; ++m)
    {
        const int s = base.modSrc[m], d = base.modDst[m];
        if (s == SrcNone || d <= DNone || d >= NumDests) continue;
        const float v = s == SrcLfo1 ? lfoVal[0] : s == SrcLfo2 ? lfoVal[1] : envVal;
        modSum[d] += v * base.modAmt[m];
    }

    // ---- apply modulation to a local copy ----
    EngineParams p = base;
    auto modSlot = [this] (SlotParams& sp, int dSize, int dDecay, int dDamp, int dChar)
    {
        sp.size  = clampf (sp.size + 0.5f * modValue (dSize), 0.0f, 1.0f);
        sp.decay = clampf (sp.decay * std::pow (2.0f, 2.0f * modValue (dDecay)), 0.1f, 60.0f);
        sp.damp  = clampf (sp.damp * std::pow (2.0f, 2.5f * modValue (dDamp)), 200.0f, 20000.0f);
        sp.chr   = clampf (sp.chr + modValue (dChar), 0.0f, 1.0f);
    };
    modSlot (p.slot[0], DASize, DADecay, DADamp, DAChar);
    modSlot (p.slot[1], DBSize, DBDecay, DBDamp, DBChar);
    p.slot[0].modDepth = clampf (p.slot[0].modDepth + modValue (DAMod), 0.0f, 1.0f);
    p.slot[0].preMs = clampf (p.slot[0].preMs + 200.0f * modValue (DAPre), 0.0f, 2000.0f);
    p.mix = clampf (p.mix + 0.5f * modValue (DMix), 0.0f, 1.0f);
    p.blend = clampf (p.blend + modValue (DBlend), -1.0f, 1.0f);
    p.width = clampf (p.width + modValue (DWidth), 0.0f, 2.0f);
    p.postLowCut = clampf (p.postLowCut * std::pow (2.0f, 3.0f * modValue (DPostLowCut)), 20.0f, 4000.0f);
    p.postHighCut = clampf (p.postHighCut * std::pow (2.0f, 3.0f * modValue (DPostHighCut)), 300.0f, 20000.0f);
    p.drive = clampf (p.drive + modValue (DDrive), 0.0f, 1.0f);
    p.shimmerPitch = clampf (p.shimmerPitch + 12.0f * modValue (DShimmerPitch), -24.0f, 24.0f);
    for (auto& s : p.slot) { s.freeze = p.freeze; s.shimmerSemis = p.shimmerPitch; }

    // ---- filters ----
    preHpL.setButterworth (p.preLowCut, fsr);   preHpR.setButterworth (p.preLowCut, fsr);
    preLpL.setButterworth (p.preHighCut, fsr);  preLpR.setButterworth (p.preHighCut, fsr);
    postHpL.setButterworth (p.postLowCut, fsr); postHpR.setButterworth (p.postLowCut, fsr);
    postLpL.setButterworth (p.postHighCut, fsr); postLpR.setButterworth (p.postHighCut, fsr);
    bassL.lowShelf (250.0f, p.bass, fsr);    bassR.lowShelf (250.0f, p.bass, fsr);
    trebL.highShelf (6000.0f, p.treble, fsr); trebR.highShelf (6000.0f, p.treble, fsr);
    duckEnv.set (5.0f, p.duckRelease, fsr);

    const float inGain = dbToGain (p.inGainDb), outGain = dbToGain (p.outGainDb);
    const bool preHpOn = p.preLowCut > 21.0f, preLpOn = p.preHighCut < 19900.0f;

    // ---- input + pre EQ ----
    for (int i = 0; i < n; ++i)
    {
        left[i] *= inGain;
        right[i] *= inGain;
        float l = left[i], r = right[i];
        if (preHpOn) { l = preHpL.hp (l); r = preHpR.hp (r); }
        if (preLpOn) { l = preLpL.lp (l); r = preLpR.lp (r); }
        inL[i] = l; inR[i] = r;
    }

    // ---- routing ----
    const float ang = (p.blend + 1.0f) * pi * 0.25f;
    const float gA = std::cos (ang) * 1.41421356f, gB = std::sin (ang) * 1.41421356f;
    const bool useB = p.routing != RouteA;
    if (! useB && bWasActive) slots[1].reset();
    bWasActive = useB;

    slots[0].process (inL, inR, wetL, wetR, n, p.slot[0]);
    if (p.routing == RouteA)
    {
        // wet = A
    }
    else if (p.routing == RouteSerial)
    {
        slots[1].process (wetL, wetR, bL, bR, n, p.slot[1]);
        for (int i = 0; i < n; ++i) { wetL[i] = 0.5f * (gA * wetL[i] + gB * bL[i]); wetR[i] = 0.5f * (gA * wetR[i] + gB * bR[i]); }
        for (int i = 0; i < n; ++i) { wetL[i] *= 1.41421356f; wetR[i] *= 1.41421356f; }
    }
    else
    {
        slots[1].process (inL, inR, bL, bR, n, p.slot[1]);
        for (int i = 0; i < n; ++i) { wetL[i] = 0.70710678f * (gA * wetL[i] + gB * bL[i]); wetR[i] = 0.70710678f * (gA * wetR[i] + gB * bR[i]); }
    }

    // ---- post: EQ, saturation, gate, ducking, width, mix ----
    const float gateThresh = dbToGain (-70.0f + 60.0f * p.gate);
    const float k = 1.0f + 6.0f * p.drive;
    const float dryG = std::min (1.0f, 2.0f * (1.0f - p.mix));
    const float wetG = std::min (1.0f, 2.0f * p.mix);
    for (int i = 0; i < n; ++i)
    {
        float l = wetL[i], r = wetR[i];
        if (p.postLowCut > 21.0f) { l = postHpL.hp (l); r = postHpR.hp (r); }
        if (p.postHighCut < 19900.0f) { l = postLpL.lp (l); r = postLpR.lp (r); }
        if (std::abs (p.bass) > 0.05f) { l = bassL.process (l); r = bassR.process (r); }
        if (std::abs (p.treble) > 0.05f) { l = trebL.process (l); r = trebR.process (r); }
        if (p.drive > 0.001f)
        {
            l = l + p.drive * (std::tanh (l * k) / std::sqrt (k) - l);
            r = r + p.drive * (std::tanh (r * k) / std::sqrt (k) - r);
        }

        const float dryMono = 0.5f * (left[i] + right[i]);
        if (p.gate > 0.001f)
        {
            const float e = gateEnv.process (dryMono);
            if (e > gateThresh) gateHoldLeft = p.gateHold * 0.001f * fsr;
            else if (gateHoldLeft > 0.0f) gateHoldLeft -= 1.0f;
            const float target = gateHoldLeft > 0.0f ? 1.0f : 0.0f;
            gateGain += (target > gateGain ? 0.02f : 0.0012f) * (target - gateGain);
            l *= gateGain; r *= gateGain;
        }
        else gateGain = 1.0f;

        if (p.duck > 0.001f)
        {
            const float e = duckEnv.process (dryMono);
            const float g = 1.0f - p.duck * clampf (e * 4.0f, 0.0f, 1.0f);
            l *= g; r *= g;
        }

        const float mid = 0.5f * (l + r), side = 0.5f * (l - r) * p.width;
        l = mid + side; r = mid - side;

        wetPeakAcc = std::max (wetPeakAcc, std::max (std::abs (l), std::abs (r)));
        histAcc = std::max (histAcc, std::abs (l) + std::abs (r));
        if (++histCount >= histLen)
        {
            const int w = (historyWrite.load() + 1) % historySize;
            history[w] = histAcc * 0.5f;
            historyWrite.store (w);
            histAcc = 0.0f; histCount = 0;
        }

        left[i]  = (left[i]  * dryG + l * wetG) * outGain;
        right[i] = (right[i] * dryG + r * wetG) * outGain;
        outPeakAcc = std::max (outPeakAcc, std::max (std::abs (left[i]), std::abs (right[i])));
    }
}
} // namespace ov
