#pragma once
#include "Blocks.h"
#include <array>

// The reverb building blocks: an 8-line feedback delay network, early reflections,
// a Dattorro plate tank, a dispersive spring, a tap cloud (nonlinear / reverse),
// plus small helpers. All memory is allocated in prepare(); process calls never allocate.
namespace ov::dsp
{
inline float t60Gain (float delaySamples, float t60Seconds, float sampleRate)
{
    if (t60Seconds >= 59.5f) return 1.0f;
    return std::pow (10.0f, -3.0f * delaySamples / (std::max (0.05f, t60Seconds) * sampleRate));
}

// Simple linear-interpolating smoother for per-sample parameter glides.
struct Smooth
{
    float v = 0, target = 0, coef = 0.999f;
    void setTime (float ms, float sr) { coef = std::exp (-1.0f / std::max (1.0f, ms * 0.001f * sr)); }
    void reset (float x) { v = target = x; }
    inline float next() { v = target + coef * (v - target); return v; }
};

// RBJ biquad (only the shapes Omniverb needs).
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    void lowShelf (float fc, float gainDb, float sr)  { shelf (fc, gainDb, sr, false); }
    void highShelf (float fc, float gainDb, float sr) { shelf (fc, gainDb, sr, true); }
    void shelf (float fc, float gainDb, float sr, bool high)
    {
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float w = twoPi * clampf (fc, 10.0f, sr * 0.45f) / sr;
        const float cw = std::cos (w), sw = std::sin (w);
        const float alpha = sw * 0.5f * std::sqrt (2.0f);   // S = 1
        const float sq = 2.0f * std::sqrt (A) * alpha;
        float B0, B1, B2, A0, A1, A2;
        if (! high)
        {
            B0 = A * ((A + 1) - (A - 1) * cw + sq);
            B1 = 2 * A * ((A - 1) - (A + 1) * cw);
            B2 = A * ((A + 1) - (A - 1) * cw - sq);
            A0 = (A + 1) + (A - 1) * cw + sq;
            A1 = -2 * ((A - 1) + (A + 1) * cw);
            A2 = (A + 1) + (A - 1) * cw - sq;
        }
        else
        {
            B0 = A * ((A + 1) + (A - 1) * cw + sq);
            B1 = -2 * A * ((A - 1) + (A + 1) * cw);
            B2 = A * ((A + 1) + (A - 1) * cw - sq);
            A0 = (A + 1) - (A - 1) * cw + sq;
            A1 = 2 * ((A - 1) - (A + 1) * cw);
            A2 = (A + 1) - (A - 1) * cw - sq;
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    inline float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// Allpass with an inspectable buffer (for plate output taps). u = x + g*d, y = d - g*u.
struct TapAllpass
{
    DelayLine line;
    float len = 100;
    void prepare (int maxSamples) { line.prepare (maxSamples); }
    void clear() { line.clear(); }
    inline float process (float x, float g, float delay)
    {
        const float d = line.read (delay);
        const float u = x + g * d;
        line.write (u);
        return d - g * u;
    }
    inline float tap (float d) const { return line.read (d); }
};

// ============================== FDN ==============================
// 8 delay lines, Householder feedback, per-line damping and slow modulation.
struct FDN8
{
    static constexpr int N = 8;
    DelayLine line[N];
    OnePole damp[N];
    Allpass diffL[4], diffR[4];
    Smooth scale;
    float sr = 48000, g[N] {}, phase[N] {}, modDepthSmp = 0, modInc = 0;
    float dampHz = 8000, diffG = 0.6f, spread = 1.0f, t60 = 2.0f, gAvg = 0.8f;
    bool frozen = false;
    static constexpr float baseMs[N] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.1f, 73.3f };
    static constexpr float maxScale = 3.2f;

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        for (int i = 0; i < N; ++i)
        {
            line[i].prepare ((int) (baseMs[i] * 0.001f * sr * maxScale + 0.006f * sr) + 16);
            phase[i] = (float) i / (float) N;
        }
        const float apMs[4] = { 4.1f, 6.3f, 9.7f, 13.9f };
        for (int i = 0; i < 4; ++i)
        {
            diffL[i].prepare ((int) (apMs[i] * 0.001f * sr));
            diffR[i].prepare ((int) (apMs[i] * 1.13f * 0.001f * sr));
        }
        scale.setTime (120.0f, sr);
        scale.reset (1.0f);
        clear();
    }
    void clear()
    {
        for (auto& l : line) l.clear();
        for (auto& d : damp) d.reset();
        for (auto& a : diffL) a.clear();
        for (auto& a : diffR) a.clear();
    }
    void set (float sizeScale, float t60s, float dampingHz, float diffusion, float modDepth01, float modRateHz,
              float spread01, bool freeze)
    {
        scale.target = clampf (sizeScale, 0.03f, maxScale);
        t60 = t60s;
        dampHz = dampingHz;
        diffG = 0.75f * clampf (diffusion, 0.0f, 1.0f);
        modDepthSmp = clampf (modDepth01, 0.0f, 1.0f) * 0.0022f * sr;
        modInc = modRateHz / sr;
        spread = spread01;
        frozen = freeze;
        gAvg = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            const float len = baseMs[i] * 0.001f * sr * scale.target;
            g[i] = frozen ? 1.0f : std::min (0.99995f, t60Gain (len, t60, sr));
            damp[i].set (frozen ? sr * 0.49f : dampHz, sr);
            gAvg += g[i] / (float) N;
        }
    }
    // Processes one stereo sample. `extra` is added straight into the loop (shimmer / cloud feedback).
    inline void process (float inL, float inR, float& outL, float& outR, float extraL = 0.0f, float extraR = 0.0f)
    {
        const float sc = scale.next();
        if (frozen) { inL = 0.0f; inR = 0.0f; extraL = 0.0f; extraR = 0.0f; }
        for (int i = 0; i < 4; ++i) { inL = diffL[i].process (inL, diffG); inR = diffR[i].process (inR, diffG); }
        inL += extraL; inR += extraR;

        float y[N];
        float sum = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            phase[i] += modInc * (1.0f + 0.13f * (float) i);
            if (phase[i] >= 1.0f) phase[i] -= 1.0f;
            const float m = modDepthSmp > 0.0f ? modDepthSmp * (0.5f + 0.5f * std::sin (twoPi * phase[i])) : 0.0f;
            float v = line[i].read (baseMs[i] * 0.001f * sr * sc + m + 2.0f);
            v = frozen ? v : damp[i].lp (v);
            v *= g[i];
            y[i] = v;
            sum += v;
        }
        sum *= 2.0f / (float) N;
        for (int i = 0; i < N; ++i)
        {
            const float in = (i & 1) ? inR * ((i & 2) ? -1.0f : 1.0f) : inL * ((i & 2) ? -1.0f : 1.0f);
            line[i].write (y[i] - sum + in * 0.6f);
        }
        float l = 0.0f, r = 0.0f, mono = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            // even lines feed left at full level, odd lines bleed in at 0.35 (and vice versa)
            const float s2 = (i & 2) ? -1.0f : 1.0f;
            l += ((i & 1) == 0 ? s2 : ((i & 2) ? 0.35f : -0.35f)) * y[i];
            r += ((i & 1) == 1 ? s2 : ((i & 4) ? 0.35f : -0.35f)) * y[i];
            mono += ((i * 3) & 4 ? -1.0f : 1.0f) * y[i];
        }
        mono *= 0.5f;
        outL = 0.55f * (spread * l + (1.0f - spread) * mono);
        outR = 0.55f * (spread * r + (1.0f - spread) * mono);
    }
};

// ============================== Early reflections ==============================
struct EarlyReflections
{
    static constexpr int maxTaps = 24;
    DelayLine lineL, lineR;
    float tL[maxTaps] {}, tR[maxTaps] {}, gL[maxTaps] {}, gR[maxTaps] {};
    OnePole toneL, toneR;
    Smooth scale;
    float sr = 48000;
    int taps = 12;

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        lineL.prepare ((int) (0.40f * sr));
        lineR.prepare ((int) (0.40f * sr));
        Rng rng (0xE4A11u);
        for (int k = 0; k < maxTaps; ++k)
        {
            // spread taps from 3 ms to 95 ms (at scale 1), denser early, random signs
            const float x = ((float) k + 0.5f + 0.4f * rng.next()) / (float) maxTaps;
            tL[k] = 3.0f + 92.0f * x * x * (0.8f + 0.2f * x);
            tR[k] = 3.0f + 92.0f * x * (x + 0.07f * rng.next()) * (0.8f + 0.2f * x);
            const float amp = std::pow (1.0f - 0.85f * x, 1.5f);
            gL[k] = amp * (rng.next() > 0.0f ? 1.0f : -1.0f);
            gR[k] = amp * (rng.next() > 0.0f ? 1.0f : -1.0f);
        }
        scale.setTime (120.0f, sr);
        scale.reset (1.0f);
        clear();
    }
    void clear() { lineL.clear(); lineR.clear(); toneL.reset(); toneR.reset(); }
    void set (float sizeScale, float toneHz, int numTaps)
    {
        scale.target = clampf (sizeScale, 0.05f, 4.0f);
        toneL.set (toneHz, sr);
        toneR.set (toneHz, sr);
        taps = std::max (2, std::min (maxTaps, numTaps));
    }
    inline void process (float inL, float inR, float& outL, float& outR)
    {
        lineL.write (inL);
        lineR.write (inR);
        const float sc = scale.next() * 0.001f * sr;
        float l = 0.0f, r = 0.0f;
        for (int k = 0; k < taps; ++k)
        {
            l += gL[k] * lineL.read (2.0f + tL[k] * sc) + 0.25f * gR[k] * lineR.read (2.0f + tR[k] * sc * 1.03f);
            r += gR[k] * lineR.read (2.0f + tR[k] * sc) + 0.25f * gL[k] * lineL.read (2.0f + tL[k] * sc * 0.97f);
        }
        const float norm = 1.3f / std::sqrt ((float) taps);
        outL = toneL.lp (l * norm);
        outR = toneR.lp (r * norm);
    }
};

// ============================== Dattorro plate ==============================
struct Plate
{
    TapAllpass inAp[4], tankAp1L, tankAp1R, tankAp2L, tankAp2R;
    DelayLine dL1, dL2, dR1, dR2;
    OnePole bandwidth, dampL, dampR;
    Smooth scale;
    float sr = 48000, k = 1, decayG = 0.5f, dd1 = 0.7f, dd2 = 0.5f, inDiff1 = 0.75f, inDiff2 = 0.625f;
    float exc = 16, modPhase = 0, modInc = 0, fbL = 0, fbR = 0;
    bool frozen = false;
    static constexpr float maxScale = 1.8f;

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        k = sr / 29761.0f;
        auto P = [this] (float s) { return (int) (s * k * maxScale) + 64; };
        const float inLens[4] = { 142, 107, 379, 277 };
        for (int i = 0; i < 4; ++i) inAp[i].prepare (P (inLens[i]));
        tankAp1L.prepare (P (672 + 32)); tankAp1R.prepare (P (908 + 32));
        tankAp2L.prepare (P (1800));     tankAp2R.prepare (P (2656));
        dL1.prepare (P (4453)); dL2.prepare (P (3720)); dR1.prepare (P (4217)); dR2.prepare (P (3163));
        scale.setTime (150.0f, sr);
        scale.reset (1.0f);
        clear();
    }
    void clear()
    {
        for (auto& a : inAp) a.clear();
        tankAp1L.clear(); tankAp1R.clear(); tankAp2L.clear(); tankAp2R.clear();
        dL1.clear(); dL2.clear(); dR1.clear(); dR2.clear();
        bandwidth.reset(); dampL.reset(); dampR.reset();
        fbL = fbR = 0;
    }
    void set (float sizeScale, float t60, float dampingHz, float diffusion, float modDepth01, float modRateHz,
              float metal, bool freeze)
    {
        scale.target = clampf (sizeScale, 0.25f, maxScale);
        frozen = freeze;
        // decay is applied twice per half-loop, so each application covers half its length
        const float halfLoop = (672.0f + 4453.0f + 1800.0f + 3720.0f) * k * scale.target;
        decayG = freeze ? 1.0f : std::min (0.9995f, t60Gain (halfLoop * 0.5f, t60, sr));
        bandwidth.set (18000.0f, sr);
        dampL.set (freeze ? sr * 0.49f : dampingHz, sr);
        dampR.set (freeze ? sr * 0.49f : dampingHz, sr);
        inDiff1 = 0.75f * diffusion;
        inDiff2 = 0.625f * diffusion;
        dd1 = 0.55f + 0.22f * metal;
        dd2 = clampf (0.62f - 0.3f * metal * 0.0f + 0.1f * metal, 0.3f, 0.72f);
        exc = 16.0f * k * clampf (modDepth01, 0.0f, 1.0f) * 1.5f;
        modInc = modRateHz / sr;
    }
    inline void process (float inL, float inR, float& outL, float& outR)
    {
        const float s = scale.next() * k;
        float x = frozen ? 0.0f : bandwidth.lp (0.5f * (inL + inR));
        x = inAp[0].process (x, inDiff1, 142 * s);
        x = inAp[1].process (x, inDiff1, 107 * s);
        x = inAp[2].process (x, inDiff2, 379 * s);
        x = inAp[3].process (x, inDiff2, 277 * s);

        modPhase += modInc;
        if (modPhase >= 1.0f) modPhase -= 1.0f;
        const float m1 = exc * (1.0f + std::sin (twoPi * modPhase));
        const float m2 = exc * (1.0f + std::cos (twoPi * modPhase));

        // left half
        float a = x + decayG * fbR;
        a = tankAp1L.process (a, -dd1, 672 * s + m1);
        dL1.write (a);
        float b = dampL.lp (dL1.read (4453 * s)) * decayG;
        b = tankAp2L.process (b, dd2, 1800 * s);
        dL2.write (b);
        const float leftEnd = dL2.read (3720 * s);

        // right half
        float c = x + decayG * fbL;
        c = tankAp1R.process (c, -dd1, 908 * s + m2);
        dR1.write (c);
        float d = dampR.lp (dR1.read (4217 * s)) * decayG;
        d = tankAp2R.process (d, dd2, 2656 * s);
        dR2.write (d);
        const float rightEnd = dR2.read (3163 * s);

        fbL = leftEnd;
        fbR = rightEnd;

        outL = 0.6f * (dR1.read (266 * s) + dR1.read (2974 * s) - tankAp2R.tap (1913 * s) + dR2.read (1996 * s)
                       - dL1.read (1990 * s) - tankAp2L.tap (187 * s) - dL2.read (1066 * s));
        outR = 0.6f * (dL1.read (353 * s) + dL1.read (3627 * s) - tankAp2L.tap (1228 * s) + dL2.read (2673 * s)
                       - dR1.read (2111 * s) - tankAp2R.tap (335 * s) - dR2.read (121 * s));
    }
};

// ============================== Spring ==============================
// A dispersive loop: a chain of first-order allpasses (the "chirp"/drip) inside a feedback delay.
struct SpringLine
{
    static constexpr int maxStages = 48;
    float ax[maxStages] {}, ay[maxStages] {};
    DelayLine loop;
    OnePole lp;
    SVF hp;
    float sr = 48000, fb = 0, a = 0.6f, y = 0;
    int stages = 24;

    void prepare (float sampleRate) { sr = sampleRate; loop.prepare ((int) (0.12f * sr)); hp.setButterworth (110.0f, sr); clear(); }
    void clear() { std::fill (std::begin (ax), std::end (ax), 0.0f); std::fill (std::begin (ay), std::end (ay), 0.0f); loop.clear(); lp.reset(); hp.reset(); y = 0; }
    inline float process (float x, float delaySmp)
    {
        float v = x + fb * y;
        for (int i = 0; i < stages; ++i)
        {
            const float out = -a * v + ax[i] + a * ay[i];
            ax[i] = v;
            ay[i] = out;
            v = out;
        }
        loop.write (softClip (v, 2.0f));
        y = lp.lp (loop.read (delaySmp));
        return hp.hp (y);
    }
};

struct Spring
{
    SpringLine s[4];   // two per side, slightly different lengths
    Smooth len;
    float sr = 48000;
    void prepare (float sampleRate)
    {
        sr = sampleRate;
        for (auto& x : s) x.prepare (sr);
        len.setTime (200.0f, sr);
        len.reset (0.04f * sr);
    }
    void clear() { for (auto& x : s) x.clear(); }
    void set (float size01, float t60, float dampingHz, float drip, bool freeze)
    {
        len.target = (0.022f + 0.05f * clampf (size01, 0.0f, 1.0f)) * sr;
        const float mult[4] = { 1.0f, 1.37f, 1.13f, 1.61f };
        for (int i = 0; i < 4; ++i)
        {
            s[i].fb = freeze ? 0.995f : std::min (0.97f, t60Gain (len.target * mult[i], t60, sr));
            s[i].lp.set (std::min (dampingHz, 5500.0f), sr);
            s[i].stages = 6 + (int) (clampf (drip, 0.0f, 1.0f) * 42.0f);
            s[i].a = 0.52f + 0.1f * (float) (i & 1);
        }
    }
    inline void process (float inL, float inR, float& outL, float& outR, bool freeze)
    {
        const float L = len.next();
        if (freeze) { inL = 0; inR = 0; }
        outL = 0.7f * (s[0].process (inL, L) + s[1].process (inL, L * 1.37f));
        outR = 0.7f * (s[2].process (inR, L * 1.13f) + s[3].process (inR, L * 1.61f));
    }
};

// ============================== Tap cloud (nonlinear / reverse) ==============================
struct TapCloud
{
    static constexpr int N = 56;
    DelayLine lineL, lineR;
    Diffuser diffL, diffR;
    float jitL[N] {}, jitR[N] {}, sgnL[N] {}, sgnR[N] {}, gain[N] {};
    Smooth window;
    float sr = 48000;

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        lineL.prepare ((int) (2.0f * sr));
        lineR.prepare ((int) (2.0f * sr));
        diffL.prepare (sr, 0.0f);
        diffR.prepare (sr, 1.7f);
        Rng rng (0x7A9Cu);
        for (int k = 0; k < N; ++k)
        {
            jitL[k] = rng.uni(); jitR[k] = rng.uni();
            sgnL[k] = rng.next() > 0 ? 1.0f : -1.0f;
            sgnR[k] = rng.next() > 0 ? 1.0f : -1.0f;
        }
        window.setTime (150.0f, sr);
        window.reset (0.3f * sr);
        clear();
    }
    void clear() { lineL.clear(); lineR.clear(); diffL.clear(); diffR.clear(); }

    // shape: 0 = decaying, 0.5 = flat/gated, 1 = rising. reverse = steep rising ramp with curve.
    void set (float windowSec, float shape, bool reverse)
    {
        window.target = clampf (windowSec, 0.04f, 1.9f) * sr;
        float total = 0.0f;
        for (int k = 0; k < N; ++k)
        {
            const float x = ((float) k + 0.5f) / (float) N;
            float e;
            if (reverse)
                e = std::pow (x, 0.4f + 3.0f * shape);
            else
            {
                const float dec = std::pow (1.0f - x, 2.0f);
                const float flat = x < 0.85f ? 1.0f : (1.0f - x) / 0.15f;
                const float rise = std::pow (x, 1.5f);
                e = shape < 0.5f ? dec + (flat - dec) * (shape * 2.0f) : flat + (rise - flat) * ((shape - 0.5f) * 2.0f);
            }
            gain[k] = e;
            total += e * e;
        }
        const float norm = 1.1f / std::sqrt (std::max (0.01f, total));
        for (auto& g : gain) g *= norm;
    }
    inline void process (float inL, float inR, float& outL, float& outR, float diffusion)
    {
        lineL.write (inL);
        lineR.write (inR);
        const float W = window.next();
        float l = 0.0f, r = 0.0f;
        for (int k = 0; k < N; ++k)
        {
            l += sgnL[k] * gain[k] * lineL.read (3.0f + W * ((float) k + jitL[k]) / (float) N);
            r += sgnR[k] * gain[k] * lineR.read (3.0f + W * ((float) k + jitR[k]) / (float) N);
        }
        outL = diffL.process (l, diffusion);
        outR = diffR.process (r, diffusion);
    }
};

// Long allpass chain used to smear the attack for Bloom.
struct BloomChain
{
    Allpass apL[6], apR[6];
    void prepare (float sr, float scaleMax)
    {
        const float ms[6] = { 31.0f, 47.0f, 71.0f, 97.0f, 131.0f, 173.0f };
        for (int i = 0; i < 6; ++i)
        {
            apL[i].prepare ((int) (ms[i] * 0.001f * sr * scaleMax));
            apR[i].prepare ((int) (ms[i] * 1.09f * 0.001f * sr * scaleMax));
        }
    }
    void clear() { for (auto& a : apL) a.clear(); for (auto& a : apR) a.clear(); }
    inline void process (float& l, float& r, float g)
    {
        for (int i = 0; i < 6; ++i) { l = apL[i].process (l, g); r = apR[i].process (r, g); }
    }
};
} // namespace ov::dsp
