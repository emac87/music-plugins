#include "ReverbSlot.h"

namespace ov
{
using dsp::clampf; using dsp::softClip; using dsp::twoPi;

void ReverbSlot::prepare (double sampleRate, int maxBlockSize)
{
    sr = (float) sampleRate;
    maxBlock = std::max (1, maxBlockSize);

    preL.prepare ((int) (2.1f * sr));
    preR.prepare ((int) (2.1f * sr));
    preSmp.setTime (60.0f, sr);
    preSmp.reset (0.02f * sr);

    fdn.prepare (sr);
    er.prepare (sr);
    plate.prepare (sr);
    spring.prepare (sr);
    taps.prepare (sr);
    bloom.prepare (sr, 1.0f);
    shiftL.prepare (sr);
    shiftR.prepare (sr);
    cloudL.prepare ((int) (2.0f * sr));
    cloudR.prepare ((int) (2.0f * sr));
    wowL.prepare ((int) (0.06f * sr));
    wowR.prepare ((int) (0.06f * sr));
    gateEnv.set (0.5f, 40.0f, sr);
    lofiEnv.set (5.0f, 200.0f, sr);

    convBuf.setSize (2, maxBlock, false, true, true);
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlock, 2 };
    conv.prepare (spec);

    activeAlgo = -1;
    reset();
}

void ReverbSlot::reset()
{
    preL.clear(); preR.clear();
    fdn.clear(); er.clear(); plate.clear(); spring.clear(); taps.clear(); bloom.clear();
    shiftL.clear(); shiftR.clear(); grainsL.reset(); grainsR.reset();
    cloudL.clear(); cloudR.clear(); wowL.clear(); wowR.clear();
    lofiToneL.reset(); lofiToneR.reset(); vintAAL.reset(); vintAAR.reset();
    conv.reset();
    fbL = fbR = 0; gateGain = 0; gateHoldLeft = 0; holdL = holdR = 0; holdCount = 0;
    lastPeak = 0;
}

void ReverbSlot::loadImpulse (juce::AudioBuffer<float>&& ir, double irSampleRate)
{
    if (ir.getNumSamples() < 2) return;
    conv.loadImpulseResponse (std::move (ir), irSampleRate, juce::dsp::Convolution::Stereo::yes,
                              juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::yes);
    impulseLoaded.store (true);
}

void ReverbSlot::configure (const SlotParams& p)
{
    const int a = activeAlgo;
    const auto shape = algoShape (a);
    const float size = clampf (p.size, 0.0f, 1.0f);
    const float scale = shape.scaleLo + (shape.scaleHi - shape.scaleLo) * size;
    const float chr = clampf (p.chr, 0.0f, 1.0f);
    const bool frz = p.freeze && algoSupportsFreeze (a);

    erGain = 0.0f;
    lateGain = 1.0f;
    if (shape.usesEarly)
    {
        int erTaps = 16;
        float tone = std::min (p.damp * 1.4f, 18000.0f);
        if (a == Room)      { tone = 3000.0f + 14000.0f * chr; }
        if (a == Cathedral) { tone = 2500.0f + 12000.0f * chr; erTaps = 24; }
        if (a == EarlyRef)  { erTaps = 4 + (int) (chr * 20.0f); tone = p.damp; }
        er.set (shape.erScale * (0.5f + size), tone, erTaps);
        erGain = p.early * 1.6f * (a == Room ? (0.6f + 0.9f * chr) : 1.0f);
        lateGain = 1.0f - 0.55f * p.early;
    }

    float spread = 0.85f, diff = p.diff, mod = p.modDepth, damp = p.damp, t60 = p.decay;
    switch (a)
    {
        case Chamber:   diff = clampf (p.diff * (0.7f + 0.6f * chr), 0.0f, 1.0f); mod *= 0.4f + chr; break;
        case Hall:      spread = 0.35f + 0.65f * chr; break;
        case Cathedral: spread = 0.95f; break;
        case Ambience:  damp = std::min (20000.0f, p.damp * (1.0f + 1.5f * chr)); t60 = std::min (t60, 2.0f); break;
        case Infinite:  t60 = 15.0f + 45.0f * chr; break;
        case LoFi:      damp = std::min (p.damp, 7500.0f - 4500.0f * chr); break;
        case Vintage:   damp = std::min (p.damp, 10000.0f); break;
        default: break;
    }

    switch (a)
    {
        case Plate:     plate.set (scale, p.decay, p.damp, p.diff, p.modDepth, p.modRate, chr, frz); break;
        case Spring:    spring.set (size, p.decay, p.damp, chr, frz); break;
        case Nonlinear: taps.set (clampf (p.decay, 0.05f, 1.2f) * (0.5f + size), chr, false); break;
        case Reverse:   taps.set (clampf (p.decay, 0.05f, 1.2f) * (0.5f + size), chr, true); break;
        case EarlyRef:
        case Convolution: break;
        default:        fdn.set (scale, t60, damp, diff, mod, p.modRate, spread, frz); break;
    }

    if (a == Vintage)
    {
        const int factor = 2 + (int) (chr * 3.0f);
        vintAAL.set (sr * 0.45f / (float) factor, sr);
        vintAAR.set (sr * 0.45f / (float) factor, sr);
    }
    if (a == LoFi)
    {
        lofiToneL.set (7000.0f - 4500.0f * chr, sr);
        lofiToneR.set (7000.0f - 4500.0f * chr, sr);
    }
}

void ReverbSlot::runAlgo (float inL, float inR, float& outL, float& outR, const SlotParams& p)
{
    const int a = activeAlgo;
    const float chr = p.chr;
    const bool frz = p.freeze && algoSupportsFreeze (a);
    float l = 0.0f, r = 0.0f;

    switch (a)
    {
        case Plate:     plate.process (inL, inR, l, r); break;
        case Spring:    spring.process (inL, inR, l, r, frz); break;
        case Nonlinear:
        case Reverse:   taps.process (inL, inR, l, r, p.diff); break;
        case EarlyRef:  er.process (inL, inR, l, r); l *= 1.2f; r *= 1.2f; break;
        default:
        {
            float eL = 0.0f, eR = 0.0f;
            if (erGain > 0.0001f) er.process (inL, inR, eL, eR);

            float xl = inL, xr = inR;
            if (a == Bloom) bloom.process (xl, xr, 0.45f + 0.35f * chr);
            if (a == Infinite) { xl *= 1.0f - 0.7f * chr; xr *= 1.0f - 0.7f * chr; }
            fdn.process (xl, xr, l, r, fbL, fbR);

            if (a == Shimmer)
            {
                const float ratio = std::pow (2.0f, p.shimmerSemis / 12.0f);
                // loop gain follows the tank's own recirculation so long decays don't run away
                const float amt = shimmerK * chr * (1.0f - fdn.gAvg);
                fbL = softClip (shiftL.process (l, ratio) * amt, 0.8f);
                fbR = softClip (shiftR.process (r, ratio) * amt, 0.8f);
            }
            else if (a == Cloud)
            {
                cloudL.write (l);
                cloudR.write (r);
                const float base = (0.12f + 0.35f * p.size) * sr;
                const float len = (0.05f + 0.2f * (1.0f - 0.5f * chr)) * sr;
                const float overlaps = 2.0f + 10.0f * chr;
                const float spray = 0.2f + 0.7f * chr;
                const float ratio = std::pow (2.0f, p.shimmerSemis / 12.0f);
                const float gL = grainsL.process (cloudL, base, len, overlaps, spray, ratio, 0.25f * chr);
                const float gR = grainsR.process (cloudR, base * 1.07f, len, overlaps, spray, ratio, 0.25f * chr);
                const float amt = cloudK * chr * (1.0f - fdn.gAvg);
                fbL = softClip (gL * amt, 0.8f);
                fbR = softClip (gR * amt, 0.8f);
                l = 0.5f * l + 0.9f * gL;
                r = 0.5f * r + 0.9f * gR;
            }
            else if (a == Vintage)
            {
                const int factor = 2 + (int) (chr * 3.0f);
                l = vintAAL.lp (l);
                r = vintAAR.lp (r);
                if (++holdCount >= factor) { holdCount = 0; holdL = l; holdR = r; }
                const float bits = 12.0f - 6.0f * chr;
                const float q = std::pow (2.0f, bits - 1.0f);
                l = std::round (holdL * q) / q;
                r = std::round (holdR * q) / q;
            }
            else if (a == LoFi)
            {
                wowPhase += 0.55f / sr;  if (wowPhase >= 1.0f) wowPhase -= 1.0f;
                flutPhase += 6.5f / sr;  if (flutPhase >= 1.0f) flutPhase -= 1.0f;
                const float d = (0.004f + (0.0008f + 0.003f * chr) * std::sin (twoPi * wowPhase)
                                 + 0.00012f * std::sin (twoPi * flutPhase)) * sr;
                wowL.write (l); wowR.write (r);
                const float k = 1.0f + 3.0f * chr;
                l = lofiToneL.lp (std::tanh (wowL.read (d) * k) / k);
                r = lofiToneR.lp (std::tanh (wowR.read (d * 1.01f) * k) / k);
                // hiss rides on the signal so the tail still fades to silence
                const float hiss = 0.004f * chr * std::min (1.0f, lofiEnv.process (l + r) * 8.0f);
                l += hiss * noise.next();
                r += hiss * noise.next();
            }
            else if (a == Gated)
            {
                const float env = gateEnv.process (0.5f * (inL + inR));
                if (env > 0.012f) gateHoldLeft = (0.03f + 0.7f * chr) * sr;
                else if (gateHoldLeft > 0.0f) gateHoldLeft -= 1.0f;
                const float target = gateHoldLeft > 0.0f ? 1.0f : 0.0f;
                const float c = target > gateGain ? 0.02f : 0.0015f;
                gateGain += c * (target - gateGain);
                l *= gateGain;
                r *= gateGain;
            }

            l = l * lateGain + eL * erGain;
            r = r * lateGain + eR * erGain;
            break;
        }
    }
    outL = l;
    outR = r;
}

void ReverbSlot::process (const float* inL, const float* inR, float* outL, float* outR, int n, const SlotParams& p)
{
    n = std::min (n, maxBlock);

    // Algorithm switching: fade out, clear, fade in (10 ms each way).
    if (activeAlgo < 0) { activeAlgo = p.algo; reset(); }
    if (p.algo != activeAlgo && switchStage == 0) { pendingAlgo = p.algo; switchStage = 1; }
    configure (p);

    preSmp.target = clampf (p.preMs, 0.0f, 2000.0f) * 0.001f * sr;
    float* bl = convBuf.getWritePointer (0);
    float* br = convBuf.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        preL.write (inL[i]);
        preR.write (inR[i]);
        const float d = preSmp.next() + 2.0f;
        bl[i] = preL.read (d);
        br[i] = preR.read (d);
    }

    if (activeAlgo == Convolution)
    {
        if (impulseLoaded.load())
        {
            juce::dsp::AudioBlock<float> block (convBuf.getArrayOfWritePointers(), 2, (size_t) n);
            conv.process (juce::dsp::ProcessContextReplacing<float> (block));
        }
        else
        {
            std::fill (bl, bl + n, 0.0f);
            std::fill (br, br + n, 0.0f);
        }
        for (int i = 0; i < n; ++i) { outL[i] = bl[i] * 0.8f; outR[i] = br[i] * 0.8f; }
    }
    else
    {
        for (int i = 0; i < n; ++i)
        {
            float l, r;
            runAlgo (bl[i], br[i], l, r, p);
            outL[i] = softClip (l, 2.0f);
            outR[i] = softClip (r, 2.0f);
        }
    }

    // loudness match between algorithms (measured with the render tests)
    static constexpr float makeup[NumAlgos] = { 0.85f, 0.9f, 1.0f, 1.05f, 0.7f, 0.85f,
                                                0.6f, 0.55f, 1.0f, 1.0f,
                                                1.0f, 1.4f, 1.0f, 1.05f, 1.0f, 0.8f, 1.0f,
                                                4.0f };
    const float mk = makeup[juce::jlimit (0, NumAlgos - 1, activeAlgo)];
    const float step = 1.0f / (0.01f * sr);
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        if (switchStage == 1)      { switchGain -= step; if (switchGain <= 0.0f) { switchGain = 0.0f; } }
        else if (switchStage == 2) { switchGain += step; if (switchGain >= 1.0f) { switchGain = 1.0f; switchStage = 0; } }
        const float g = switchGain * p.level * mk;
        outL[i] *= g;
        outR[i] *= g;
        peak = std::max (peak, std::max (std::abs (outL[i]), std::abs (outR[i])));
    }
    lastPeak = peak;

    if (switchStage == 1 && switchGain <= 0.0f)
    {
        activeAlgo = pendingAlgo;
        reset();
        switchStage = 2;
    }
}
} // namespace ov
