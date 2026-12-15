#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <vector>

namespace od
{
constexpr float kPi = 3.14159265358979f;

inline float clampf (float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }
inline float dbToLin (float db) { return std::exp (db * 0.11512925f); }
inline float linToDb (float v) { return 8.6858896f * std::log (std::max (v, 1.0e-6f)); }

// Accurate rational tanh (error < 1e-4 inside the clamp)
inline float tsat (float x)
{
    x = clampf (x, -4.9f, 4.9f);
    const float x2 = x * x;
    return x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2))) / (135135.0f + x2 * (62370.0f + x2 * (3150.0f + 28.0f * x2)));
}

inline float onePoleK (float hz, float fs) { return 1.0f - std::exp (-2.0f * kPi * std::min (hz, fs * 0.45f) / fs); }

struct Rng
{
    uint32_t s = 0x1234567u;
    float uni() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s >> 8) * (1.0f / 16777216.0f); }   // 0..1
    float bi()  { return uni() * 2.0f - 1.0f; }
};

// State variable filter (trapezoidal), safe to modulate fast.
struct SvfCoef
{
    float a1 = 1, a2 = 0, a3 = 0, k = 1, m0 = 1, m1 = 0, m2 = 0;
    void base (float g, float kk) { k = kk; a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    static float tanw (float hz, float fs) { return std::tan (kPi * clampf (hz, 5.0f, fs * 0.46f) / fs); }
    void pass (float hz, float q, float fs) { base (tanw (hz, fs), 1.0f / q); }
    void bell (float hz, float q, float db, float fs)
    {
        const float A = std::pow (10.0f, db / 40.0f);
        base (tanw (hz, fs), 1.0f / (q * A)); m0 = 1; m1 = k * (A * A - 1.0f); m2 = 0;
    }
    void lowShelf (float hz, float q, float db, float fs)
    {
        const float A = std::pow (10.0f, db / 40.0f);
        base (tanw (hz, fs) / std::sqrt (A), 1.0f / q); m0 = 1; m1 = k * (A - 1.0f); m2 = A * A - 1.0f;
    }
    void highShelf (float hz, float q, float db, float fs)
    {
        const float A = std::pow (10.0f, db / 40.0f);
        base (tanw (hz, fs) * std::sqrt (A), 1.0f / q); m0 = A * A; m1 = k * (1.0f - A) * A; m2 = 1.0f - A * A;
    }
};

struct Svf
{
    float s1 = 0, s2 = 0, band = 0, low = 0;
    void reset() { s1 = s2 = band = low = 0; }
    inline void tick (float x, const SvfCoef& c)
    {
        const float v3 = x - s2;
        band = c.a1 * s1 + c.a2 * v3;
        low  = s2 + c.a2 * s1 + c.a3 * v3;
        s1 = 2.0f * band - s1;
        s2 = 2.0f * low - s2;
    }
    inline float lp (float x, const SvfCoef& c) { tick (x, c); return low; }
    inline float hp (float x, const SvfCoef& c) { tick (x, c); return x - c.k * band - low; }
    inline float bp (float x, const SvfCoef& c) { tick (x, c); return c.k * band; }
    inline float ap (float x, const SvfCoef& c) { tick (x, c); return x - 2.0f * c.k * band; }
    inline float eq (float x, const SvfCoef& c) { tick (x, c); return c.m0 * x + c.m1 * band + c.m2 * low; }
};

// Straight-line ramp over one control block
struct Ramp
{
    float cur = 0, inc = 0;
    void snap (float v) { cur = v; inc = 0; }
    void begin (float target, int n) { inc = (target - cur) / (float) n; }
    float at (int i) const { return cur + inc * (float) i; }
    void end (int n) { cur += inc * (float) n; }
};
}
