#pragma once
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>

// Small, allocation-free (after prepare) DSP building blocks used by the reverb engines.
namespace ov::dsp
{
constexpr float pi    = 3.14159265358979f;
constexpr float twoPi = 6.28318530717959f;

inline int nextPow2 (int v) { int p = 1; while (p < v) p <<= 1; return p; }
inline float clampf (float v, float lo, float hi) { return std::min (hi, std::max (lo, v)); }
inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }

// Soft clipper that leaves small signals untouched and caps at +-limit.
inline float softClip (float x, float limit = 1.5f) { return limit * std::tanh (x / limit); }

// Fast xorshift random in [-1, 1].
struct Rng
{
    uint32_t s = 0x12345678u;
    explicit Rng (uint32_t seed = 0x12345678u) : s (seed ? seed : 1u) {}
    inline float next()
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (float) (int32_t) s * (1.0f / 2147483648.0f);
    }
    inline float uni() { return 0.5f * (next() + 1.0f); }
};

// Circular delay line with 4-point Hermite interpolation.
// read(d) returns the sample written d samples before the next write (d >= 2).
struct DelayLine
{
    std::vector<float> buf;
    int mask = 0, w = 0;

    void prepare (int maxSamples)
    {
        const int size = nextPow2 (maxSamples + 8);
        buf.assign ((size_t) size, 0.0f);
        mask = size - 1;
        w = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    int capacity() const { return mask - 4; }

    inline void write (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }

    inline float read (float d) const
    {
        d = clampf (d, 2.0f, (float) (mask - 4));
        const float pos = (float) w - d + (float) (mask + 1);
        const int i0 = (int) pos;
        const float f = pos - (float) i0;
        const float xm1 = buf[(size_t) ((i0 - 1) & mask)];
        const float x0  = buf[(size_t) (i0 & mask)];
        const float x1  = buf[(size_t) ((i0 + 1) & mask)];
        const float x2  = buf[(size_t) ((i0 + 2) & mask)];
        const float c = (x1 - xm1) * 0.5f;
        const float v = x0 - x1;
        const float ww = c + v;
        const float a = ww + v + (x2 - x0) * 0.5f;
        const float bneg = ww + a;
        return ((a * f - bneg) * f + c) * f + x0;
    }
};

// Topology-preserving state variable filter (Cytomic / Simper).
struct SVF
{
    float ic1 = 0, ic2 = 0, a1 = 1, a2 = 0, a3 = 0, k = 1.414f;

    void reset() { ic1 = ic2 = 0; }
    void set (float fc, float sampleRate, float res01)
    {
        fc = clampf (fc, 10.0f, sampleRate * 0.45f);
        const float g = std::tan (pi * fc / sampleRate);
        k = 2.0f - 1.96f * clampf (res01, 0.0f, 1.0f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void setButterworth (float fc, float sampleRate) { set (fc, sampleRate, 0.29887f); }

    struct Out { float lp, bp, hp, notch; };
    inline Out process (float v0)
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return { v2, v1, v0 - k * v1 - v2, v0 - k * v1 };
    }
    inline float lp (float x) { return process (x).lp; }
    inline float hp (float x) { return process (x).hp; }

};

struct OnePole
{
    float z = 0, a = 0;
    void reset() { z = 0; }
    void set (float fc, float sampleRate) { a = std::exp (-twoPi * clampf (fc, 1.0f, sampleRate * 0.49f) / sampleRate); }
    inline float lp (float x) { z = x + a * (z - x); return z; }
};

// Schroeder allpass used for diffusion.
struct Allpass
{
    std::vector<float> buf;
    int len = 1, idx = 0;
    void prepare (int samples) { len = std::max (1, samples); buf.assign ((size_t) len, 0.0f); idx = 0; }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    inline float process (float x, float g)
    {
        const float d = buf[(size_t) idx];
        const float y = -g * x + d;
        buf[(size_t) idx] = x + g * y;
        if (++idx >= len) idx = 0;
        return y;
    }
};

struct Diffuser
{
    Allpass ap[4];
    void prepare (float sampleRate, float offsetMs)
    {
        const float ms[4] = { 4.7f, 7.3f, 11.9f, 17.3f };
        for (int i = 0; i < 4; ++i)
            ap[i].prepare ((int) ((ms[i] + offsetMs * (float) (i + 1) * 0.37f) * 0.001f * sampleRate));
    }
    void clear() { for (auto& a : ap) a.clear(); }
    inline float process (float x, float amount)
    {
        if (amount <= 0.0001f) return x;
        const float g = 0.72f * amount;
        float y = x;
        for (auto& a : ap) y = a.process (y, g);
        return x + amount * (y - x);
    }
};

// Bipolar LFO with classic shapes plus sample & hold and smooth drift.
struct Lfo
{
    float phase = 0, prevRand = 0, nextRand = 0, shOut = 0;
    Rng rng { 0xBEEF1234u };

    void reset() { phase = 0; prevRand = 0; nextRand = rng.next(); shOut = rng.next(); }

    // Advances by `inc` cycles and returns the value at the new phase.
    inline float advance (float inc, int shape)
    {
        phase += inc;
        if (phase >= 1.0f)
        {
            phase -= std::floor (phase);
            prevRand = nextRand;
            nextRand = rng.next();
            shOut = rng.next();
        }
        return value (shape);
    }
    inline float value (int shape) const
    {
        switch (shape)
        {
            case 0: return std::sin (twoPi * phase);
            case 1: return 1.0f - 4.0f * std::abs (phase - 0.5f);
            case 2: return 2.0f * phase - 1.0f;
            case 3: return 1.0f - 2.0f * phase;
            case 4: return phase < 0.5f ? 1.0f : -1.0f;
            case 5: return shOut;
            default:
            {
                const float t = 0.5f - 0.5f * std::cos (pi * phase);
                return prevRand + (nextRand - prevRand) * t;
            }
        }
    }
};

struct EnvFollower
{
    float env = 0, att = 0, rel = 0;
    void set (float attackMs, float releaseMs, float sampleRate)
    {
        att = std::exp (-1.0f / (std::max (0.1f, attackMs) * 0.001f * sampleRate));
        rel = std::exp (-1.0f / (std::max (1.0f, releaseMs) * 0.001f * sampleRate));
    }
    inline float process (float x)
    {
        const float a = std::abs (x);
        const float c = a > env ? att : rel;
        env = a + c * (env - a);
        return env;
    }
};

// Two-head Doppler pitch shifter with Hann crossfades.
struct PitchShifter
{
    DelayLine line;
    float phase = 0, window = 2048;

    void prepare (float sampleRate)
    {
        window = 0.07f * sampleRate;
        line.prepare ((int) (window * 2.0f) + 16);
        phase = 0;
    }
    void clear() { line.clear(); phase = 0; }
    inline float process (float x, float ratio)
    {
        line.write (x);
        phase += (1.0f - ratio) / window;
        phase -= std::floor (phase);
        float p2 = phase + 0.5f; if (p2 >= 1.0f) p2 -= 1.0f;
        const float g1 = std::sin (pi * phase), g2 = std::sin (pi * p2);
        return g1 * g1 * line.read (3.0f + phase * window) + g2 * g2 * line.read (3.0f + p2 * window);
    }
};

// Reads a delay line backwards in windowed chunks of length T.
struct ReverseReader
{
    float phase = 0;
    void reset() { phase = 0; }
    inline float process (const DelayLine& line, float T)
    {
        T = std::max (64.0f, T);
        phase += 1.0f / T;
        phase -= std::floor (phase);
        float p2 = phase + 0.5f; if (p2 >= 1.0f) p2 -= 1.0f;
        const float g1 = std::sin (pi * phase), g2 = std::sin (pi * p2);
        // delay grows 2 samples per sample -> read head moves backwards at normal speed
        return g1 * g1 * line.read (2.0f + 2.0f * phase * T) + g2 * g2 * line.read (2.0f + 2.0f * p2 * T);
    }
};

// Grain cloud reading from the main delay line around the delay time.
struct GrainCloud
{
    struct Grain { bool on = false; float d = 0, rate = 0; int len = 0, age = 0; };
    static constexpr int maxGrains = 48;
    Grain g[maxGrains];
    float untilNext = 0;
    Rng rng;

    explicit GrainCloud (uint32_t seed = 777u) : rng (seed) {}
    void reset() { for (auto& x : g) x.on = false; untilNext = 0; }

    inline float process (const DelayLine& line, float baseDelay, float grainLen, float overlaps,
                          float spray, float pitchRatio, float pitchedChance)
    {
        untilNext -= 1.0f;
        if (untilNext <= 0.0f)
        {
            const float interval = grainLen / std::max (1.0f, overlaps);
            untilNext = interval * (0.6f + 0.8f * rng.uni());
            for (auto& x : g)
                if (! x.on)
                {
                    const float ratio = rng.uni() < pitchedChance ? pitchRatio : 1.0f;
                    x.len = std::max (16, (int) grainLen);
                    x.rate = 1.0f - ratio;
                    float d = baseDelay * (1.0f + spray * rng.next() * 0.5f);
                    const float needed = (float) x.len * std::max (0.0f, ratio - 1.0f) + 4.0f;
                    d = clampf (d, needed, (float) line.capacity() - std::abs (x.rate) * (float) x.len - 4.0f);
                    x.d = d;
                    x.age = 0;
                    x.on = true;
                    break;
                }
        }
        float out = 0.0f;
        for (auto& x : g)
        {
            if (! x.on) continue;
            const float t = (float) x.age / (float) x.len;
            const float w = std::sin (pi * t);
            out += w * w * line.read (x.d);
            x.d += x.rate;
            if (++x.age >= x.len) x.on = false;
        }
        return out / std::sqrt (std::max (1.0f, overlaps * 0.5f));
    }
};
} // namespace ov::dsp
