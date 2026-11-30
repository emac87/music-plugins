#include "DelayEngine.h"

namespace od
{
using namespace dsp;

void DelayEngine::prepare (double sampleRate, int)
{
    sr = (float) sampleRate;
    // Reverse mode reads back up to 2x the delay time, so allocate for that.
    const int maxSamples = (int) (2.0f * maxDelayMs * 0.001f * sr) + 4096;
    for (int c = 0; c < 2; ++c)
    {
        line[c].prepare (maxSamples);
        diff[c].prepare (sr, c == 0 ? 0.0f : 1.3f);
        shifter[c].prepare (sr);
    }
    limRel = std::exp (-1.0f / (0.12f * sr));
    reset();
}

void DelayEngine::reset()
{
    for (int c = 0; c < 2; ++c)
    {
        line[c].clear();
        lowCutF[c].reset(); highCutF[c].reset(); loopF[c].reset(); bbdLP[c].reset();
        lofiHP[c].reset(); lofiLP[c].reset(); tiltLP[c].reset(); tapeLP[c].reset();
        diff[c].clear(); shifter[c].clear(); rev[c].reset(); grains[c].reset();
        holdVal[c] = 0; holdCount[c] = 0; xfPos[c] = 0;
    }
    for (auto& l : lfo) l.reset();
    wowLfo.reset(); flutterLfo.reset();
    modEnv.env = duckEnv.env = 0;
    limEnv = 0;
    first = true;
}

float DelayEngine::readStandard (int c, float target, float modOffset, int timeMode)
{
    if (timeMode == 0)
    {
        return line[c].read (dSmooth[c] + modOffset);
    }

    // Crossfade mode: jump to a new time with a 50 ms crossfade, no pitch glide.
    const float inc = 1.0f / (0.05f * sr);
    if (xfPos[c] <= 0.0f)
    {
        if (std::abs (target - xfCur[c]) > 1.0f)
        {
            xfNext[c] = target;
            xfPos[c] = inc;
        }
        return line[c].read (xfCur[c] + modOffset);
    }
    const float a = line[c].read (xfCur[c] + modOffset);
    const float b = line[c].read (xfNext[c] + modOffset);
    const float t = xfPos[c];
    xfPos[c] += inc;
    if (xfPos[c] >= 1.0f) { xfCur[c] = xfNext[c]; xfPos[c] = 0.0f; }
    return a + (b - a) * t;
}

float DelayEngine::processLoop (int c, float x, const BlockVals& b)
{
    float y = x;
    switch (b.mode)
    {
        case Tape:
            y = softClip (y, 1.4f - 1.0f * b.drive);
            y = tapeLP[c].lp (y);
            break;
        case Analog:
            y = bbdLP[c].lp (y);
            y = softClip (y, 1.2f - 0.8f * b.drive);
            break;
        case LoFi:
            if (--holdCount[c] <= 0)
            {
                holdCount[c] = b.crushHold;
                holdVal[c] = std::round (y * b.crushLevels) / b.crushLevels;
            }
            y = lofiLP[c].lp (lofiHP[c].hp (holdVal[c]));
            break;
        case Pitch:
            y = y + b.shimmer * (shifter[c].process (y, b.ratio) - y);
            break;
        default:
            if (b.drive > 0.001f) y = softClip (y, 1.5f - 1.2f * b.drive);
            break;
    }

    y = highCutF[c].lp (lowCutF[c].hp (y));

    if (b.filterType != FOff)
    {
        const auto o = loopF[c].process (b.mode == FilterDelay ? softClip (y * (1.0f + 2.0f * b.drive), 1.2f) : y);
        y = b.filterType == FLowPass ? o.lp : b.filterType == FHighPass ? o.hp : b.filterType == FBandPass ? o.bp * loopF[c].k : o.notch;
    }

    const float lo = tiltLP[c].lp (y);
    y = lo * b.tiltLo + (y - lo) * b.tiltHi;

    return diff[c].process (y, b.diffusion);
}

void DelayEngine::process (float* L, float* R, int n, const EngineParams& p)
{
    constexpr int sub = 16;
    float wetPeak = 0, outPeak = 0;
    modEnv.set (p.envAttack, p.envRelease, sr);
    duckEnv.set (2.0f, p.duckRelease, sr);

    for (int c = 0; c < 2; ++c)
        if (p.lfoPhase[c] >= 0.0f) lfo[c].phase = p.lfoPhase[c];

    for (int start = 0; start < n; start += sub)
    {
        const int len = std::min (sub, n - start);

        // ---- modulation sources ----
        float src[NumSources] {};
        for (int c = 0; c < 2; ++c)
            src[SrcLfo1 + c] = lfo[c].advance (p.lfoHz[c] * (float) len / sr, p.lfoShape[c]);
        src[SrcEnv] = clampf (modEnv.env * 2.5f, 0.0f, 1.0f);
        lastLfo[0] = src[SrcLfo1]; lastLfo[1] = src[SrcLfo2]; lastEnv = src[SrcEnv];

        float m[NumDests] {};
        for (int i = 0; i < numModSlots; ++i)
            if (p.modSrc[i] > SrcNone && p.modDst[i] > DNone)
                m[p.modDst[i]] += src[p.modSrc[i]] * p.modAmt[i];

        // ---- per-block values ----
        BlockVals b {};
        b.mode = p.mode;
        b.filterType = p.mode == FilterDelay && p.filterType == FOff ? FBandPass : p.filterType;

        float tL = p.timeLms * std::exp2 (m[DTime] + m[DTimeL]);
        float tR = p.timeRms * std::exp2 (m[DTime] + m[DTimeR]);
        float width = clampf (p.width + m[DWidth], 0.0f, 2.0f);
        if (p.mode == Slapback)
        {
            tL = std::min (tL, 400.0f);
            tR = tL + width * 12.0f;   // Haas offset on the right
        }
        tL = clampf (tL, 1.0f, maxDelayMs);
        tR = clampf (tR, 1.0f, maxDelayMs);
        lastTimeMs[0] = tL; lastTimeMs[1] = tR;
        b.dTarget[0] = std::max (2.0f, tL * 0.001f * sr);
        b.dTarget[1] = std::max (2.0f, tR * 0.001f * sr);

        b.fb = clampf (p.feedback + m[DFeedback] * 0.6f, 0.0f, 1.2f);
        b.cross = p.crossfeed;
        const float mix = clampf (p.mix + m[DMix] * 0.5f, 0.0f, 1.0f);
        b.wetG = std::sin (mix * pi * 0.5f);
        b.dryG = std::cos (mix * pi * 0.5f);
        b.outG = dbToGain (p.outGainDb);
        b.inG = dbToGain (p.inGainDb);
        b.width = width;
        b.drive = clampf (p.drive + m[DDrive], 0.0f, 1.0f);
        if (p.mode == Tape) b.drive = clampf (0.25f + 0.75f * b.drive, 0.0f, 1.0f);
        const float tilt = clampf (p.tilt + m[DTilt], -1.0f, 1.0f);
        b.tiltLo = dbToGain (-6.0f * tilt);
        b.tiltHi = dbToGain (6.0f * tilt);
        b.ratio = std::exp2 (clampf (p.pitch + m[DPitch] * 12.0f, -24.0f, 24.0f) / 12.0f);
        b.shimmer = p.shimmer;
        b.grainLen = clampf (p.grainSize * std::exp2 (m[DGrainSize] * 2.0f), 10.0f, 1000.0f) * 0.001f * sr;
        b.overlaps = 1.0f + 7.0f * p.grainDensity;
        b.spray = p.grainSpray;
        b.diffusion = clampf (p.diffusion + m[DDiffusion], 0.0f, 1.0f);
        if (p.mode == Diffused) b.diffusion = 0.55f + 0.45f * b.diffusion;
        b.duck = p.duck;
        b.crushLevels = std::exp2 (p.bits - 1.0f);
        b.crushHold = std::max (1, (int) std::round (p.downsample));
        b.wowDepth = p.mode == Tape ? p.wow * 0.0045f * sr : (p.mode == Analog ? p.wow * 0.0012f * sr : 0.0f);
        b.flutterDepth = p.mode == Tape ? p.flutter * 0.0006f * sr : 0.0f;

        // Multi-tap layout
        b.taps = juce::jlimit (1, 8, p.taps);
        b.tapPan = p.tapPan;
        {
            float sumSq = 0;
            for (int k = 0; k < b.taps; ++k)
            {
                float pos = (float) (k + 1) / (float) b.taps;
                if ((k & 1) == 0 && k < b.taps - 1) pos += p.tapSpread * 0.5f / (float) b.taps;
                b.tapPos[k] = pos;
                b.tapG[k] = std::pow (1.0f - 0.85f * p.tapDecay, (float) k);
                sumSq += b.tapG[k] * b.tapG[k];
                const float pan = b.taps == 1 ? 0.0f : ((k & 1) ? 1.0f : -1.0f) * (0.4f + 0.6f * (float) k / (float) (b.taps - 1));
                b.tapPL[k] = std::cos ((pan + 1.0f) * pi * 0.25f) * 1.41421f;
                b.tapPR[k] = std::sin ((pan + 1.0f) * pi * 0.25f) * 1.41421f;
            }
            const float norm = 1.0f / std::sqrt (std::max (1.0f, sumSq));
            for (int k = 0; k < b.taps; ++k) b.tapG[k] *= norm;
        }

        // ---- filter coefficients ----
        const float lowCut = clampf (p.lowCut * std::exp2 (m[DLowCut] * 4.0f), 20.0f, 4000.0f);
        const float highCut = clampf (p.highCut * std::exp2 (m[DHighCut] * 4.0f), 200.0f, 20000.0f);
        const float ff = clampf (p.filterFreq * std::exp2 (m[DFilterFreq] * 4.0f), 20.0f, 20000.0f);
        float fres = clampf (p.filterRes + m[DFilterRes], 0.0f, 1.0f);
        if (p.mode == FilterDelay) fres = 0.2f + 0.78f * fres;
        const float bbdFc = clampf (5000.0f * std::sqrt (250.0f / std::max (20.0f, 0.5f * (tL + tR)))
                                     * (1.0f - 0.5f * p.age), 1500.0f, 15000.0f);
        for (int c = 0; c < 2; ++c)
        {
            lowCutF[c].setButterworth (lowCut, sr);
            highCutF[c].setButterworth (highCut, sr);
            loopF[c].set (ff, sr, fres * 0.98f);
            bbdLP[c].setButterworth (bbdFc, sr);
            lofiHP[c].setButterworth (280.0f, sr);
            lofiLP[c].setButterworth (5500.0f, sr);
            tiltLP[c].set (800.0f, sr);
            tapeLP[c].set (16000.0f - 11000.0f * p.age, sr);
        }

        if (first)
        {
            for (int c = 0; c < 2; ++c) { dSmooth[c] = xfCur[c] = xfNext[c] = b.dTarget[c]; }
            wetGs = b.wetG; dryGs = b.dryG; fbS = b.fb; outGs = b.outG; inGs = b.inG;
            first = false;
        }

        const float glide = 1.0f - std::exp (-1.0f / (0.12f * sr));
        const float sm = 1.0f - std::exp (-1.0f / (0.01f * sr));
        const float hiss = p.mode == Tape ? p.age * 0.0015f : (p.mode == Analog ? p.age * 0.0006f : 0.0f);

        // ---- sample loop ----
        for (int i = start; i < start + len; ++i)
        {
            wetGs += (b.wetG - wetGs) * sm;
            dryGs += (b.dryG - dryGs) * sm;
            fbS   += (b.fb - fbS) * sm;
            outGs += (b.outG - outGs) * sm;
            inGs  += (b.inG - inGs) * sm;

            const float dryL = L[i], dryR = R[i];
            float x[2] = { dryL * inGs, dryR * inGs };
            modEnv.process (0.5f * (x[0] + x[1]));
            duckEnv.process (0.5f * (x[0] + x[1]));

            float modOff = 0.0f;
            if (b.wowDepth > 0.0f || b.flutterDepth > 0.0f)
            {
                const float w = 0.6f * wowLfo.advance (0.7f / sr, Sine) + 0.4f * wowLfo.value (Drift);
                const float f = flutterLfo.advance (6.5f / sr, Sine);
                modOff = b.wowDepth * (1.0f + w) + b.flutterDepth * (1.0f + f);
            }

            for (int c = 0; c < 2; ++c) dSmooth[c] += (b.dTarget[c] - dSmooth[c]) * glide;

            float wet[2] {}, raw[2] {}, proc[2] {};
            const bool freeze = p.freeze;

            if (b.mode == MultiTap)
            {
                for (int c = 0; c < 2; ++c) raw[c] = line[c].read (dSmooth[c]);
                for (int k = 0; k < b.taps; ++k)
                {
                    const float tl = k == b.taps - 1 ? raw[0] : line[0].read (dSmooth[0] * b.tapPos[k]);
                    const float tr = k == b.taps - 1 ? raw[1] : line[1].read (dSmooth[1] * b.tapPos[k]);
                    const float mono = 0.5f * (tl + tr);
                    wet[0] += b.tapG[k] * ((1.0f - b.tapPan) * tl + b.tapPan * mono * b.tapPL[k]);
                    wet[1] += b.tapG[k] * ((1.0f - b.tapPan) * tr + b.tapPan * mono * b.tapPR[k]);
                }
                for (int c = 0; c < 2; ++c)
                {
                    if (freeze) line[c].write (raw[c]);
                    else line[c].write (processLoop (c, x[c] + softClip (fbS * raw[c]), b));
                }
            }
            else
            {
                for (int c = 0; c < 2; ++c)
                {
                    float r;
                    if (b.mode == Reverse)       r = rev[c].process (line[c], dSmooth[c]);
                    else if (b.mode == Granular) r = grains[c].process (line[c], dSmooth[c], b.grainLen, b.overlaps,
                                                                        b.spray, b.ratio, b.shimmer);
                    else                         r = readStandard (c, b.dTarget[c], modOff, p.timeMode);

                    raw[c] = (b.mode == Reverse || b.mode == Granular) ? line[c].read (dSmooth[c]) : r;
                    proc[c] = processLoop (c, r, b) + noise.next() * hiss;
                    wet[c] = proc[c];
                }

                if (freeze)
                {
                    line[0].write (raw[0]);
                    line[1].write (raw[1]);
                }
                else if (b.mode == PingPong)
                {
                    const float monoIn = 0.5f * (x[0] + x[1]);
                    const float c = b.cross;   // cross feed keeps some input on the right too
                    line[0].write (monoIn * (1.0f - 0.5f * c) + softClip (fbS * proc[1]));
                    line[1].write (monoIn * 0.5f * c + softClip (fbS * proc[0]));
                }
                else
                {
                    for (int c = 0; c < 2; ++c)
                    {
                        const float f = (1.0f - b.cross) * proc[c] + b.cross * proc[1 - c];
                        line[c].write (x[c] + softClip (fbS * f));
                    }
                }
            }

            // Ducking: pull the echoes down while you play
            if (b.duck > 0.0f)
            {
                const float g = 1.0f - b.duck * clampf (duckEnv.env * 4.0f, 0.0f, 1.0f);
                wet[0] *= g; wet[1] *= g;
            }

            // Stereo width on the wet signal
            const float mid = 0.5f * (wet[0] + wet[1]);
            const float side = 0.5f * (wet[0] - wet[1]) * b.width;
            wet[0] = mid + side; wet[1] = mid - side;

            wetPeak = std::max (wetPeak, std::max (std::abs (wet[0]), std::abs (wet[1])));

            float oL = (dryL * dryGs + wet[0] * wetGs) * outGs;
            float oR = (dryR * dryGs + wet[1] * wetGs) * outGs;

            if (p.limiter)
            {
                const float pk = std::max (std::abs (oL), std::abs (oR));
                limEnv = pk > limEnv ? pk : limEnv * limRel + pk * (1.0f - limRel);
                if (limEnv > 0.966f) { const float g = 0.966f / limEnv; oL *= g; oR *= g; }
                oL = clampf (oL, -1.0f, 1.0f);
                oR = clampf (oR, -1.0f, 1.0f);
            }

            // Guard against NaN/inf ever reaching the host
            if (! std::isfinite (oL) || ! std::isfinite (oR)) { reset(); oL = oR = 0.0f; }

            outPeak = std::max (outPeak, std::max (std::abs (oL), std::abs (oR)));
            L[i] = oL; R[i] = oR;
        }
    }
    lastWetPeak = wetPeak;
    lastOutPeak = outPeak;
}
} // namespace od
