#pragma once
// Omnimaster DSP building blocks: biquads, BS.1770 loudness meter, glue compressor, true-peak limiter.
// Everything here is allocation-free after prepare() and safe to call on the audio thread.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace om
{
constexpr double kPi = 3.14159265358979323846;

inline float dbToGain (float db)   { return std::pow (10.0f, db / 20.0f); }
inline float gainToDb (float g)    { return g > 1.0e-6f ? 20.0f * std::log10 (g) : -120.0f; }

// ---------------------------------------------------------------- auto-EQ bands
constexpr int kBands = 7;
inline constexpr float kBandHz[kBands] = { 80.0f, 200.0f, 500.0f, 1200.0f, 3000.0f, 6000.0f, 12000.0f };

enum Character { Clean = 0, Valve, Punch, Transparent };

// Target spectral balance (dB per constant-Q band, relative to pink noise) of a modern, balanced master.
// Each character nudges the target, the way Logic's characters lean warm / punchy / neutral.
inline float targetCurve (int character, int band)
{
    static const float base[kBands]  = { 3.0f, 1.5f, 0.0f, -1.0f, -2.5f, -4.5f, -8.0f };
    static const float valve[kBands] = { 0.5f, 1.0f, 0.5f,  0.0f, -0.5f, -1.0f, -1.5f };
    static const float punch[kBands] = { 1.5f, -0.5f, -0.5f, 0.0f, 1.0f,  0.5f,  0.0f };
    float v = base[band];
    if (character == Valve) v += valve[band];
    if (character == Punch) v += punch[band];
    return v;
}

// ---------------------------------------------------------------- biquad (RBJ cookbook, TDF-II)
struct Coefs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

inline double clampFreq (double fs, double f) { return std::min (f, fs * 0.45); }

inline Coefs norm (double b0, double b1, double b2, double a0, double a1, double a2)
{
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}

inline Coefs makePeak (double fs, double f, double q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0), w = 2 * kPi * clampFreq (fs, f) / fs;
    const double c = std::cos (w), al = std::sin (w) / (2 * q);
    return norm (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
}

inline Coefs makeLowShelf (double fs, double f, double q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0), w = 2 * kPi * clampFreq (fs, f) / fs;
    const double c = std::cos (w), al = std::sin (w) / (2 * q), sa = 2 * std::sqrt (A) * al;
    return norm (A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
                 (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
}

inline Coefs makeHighShelf (double fs, double f, double q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0), w = 2 * kPi * clampFreq (fs, f) / fs;
    const double c = std::cos (w), al = std::sin (w) / (2 * q), sa = 2 * std::sqrt (A) * al;
    return norm (A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
                 (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
}

inline Coefs makeHighPass (double fs, double f, double q)
{
    const double w = 2 * kPi * clampFreq (fs, f) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
    return norm ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
}

inline Coefs makeBandPass (double fs, double f, double q)
{
    const double w = 2 * kPi * clampFreq (fs, f) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
    return norm (al, 0, -al, 1 + al, -2 * c, 1 - al);
}

// Coefficients of auto-EQ band i at the given gain (shared by the processor and the curve display).
inline Coefs bandCoefs (double fs, int i, double gainDb)
{
    if (i == 0)          return makeLowShelf  (fs, kBandHz[i], 0.7, gainDb);
    if (i == kBands - 1) return makeHighShelf (fs, kBandHz[i], 0.7, gainDb);
    return makePeak (fs, kBandHz[i], 0.9, gainDb);
}

// |H(f)| in dB of one biquad.
inline double magnitudeDb (const Coefs& k, double fs, double f)
{
    const double w = 2 * kPi * f / fs;
    const double cr = std::cos (w), ci = -std::sin (w), c2r = std::cos (2 * w), c2i = -std::sin (2 * w);
    const double nr = k.b0 + k.b1 * cr + k.b2 * c2r, ni = k.b1 * ci + k.b2 * c2i;
    const double dr = 1 + k.a1 * cr + k.a2 * c2r,    di = k.a1 * ci + k.a2 * c2i;
    return 10 * std::log10 ((nr * nr + ni * ni) / std::max (1e-30, dr * dr + di * di));
}

struct Biquad
{
    Coefs c;
    double z1 = 0, z2 = 0;
    inline float process (float xf)
    {
        const double x = xf, y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return (float) y;
    }
    void reset() { z1 = z2 = 0; }
};

// ---------------------------------------------------------------- BS.1770 / EBU R128 loudness meter
// Momentary (400 ms), short-term (3 s) and gated integrated loudness, in LUFS.
class LoudnessMeter
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        blockLen = std::max (1, (int) std::lround (fs * 0.1));
        for (int ch = 0; ch < 2; ++ch)
        {
            pre[ch].c = makeHighShelf (fs, 1681.9744509555319, 0.7071752369554193, 3.99984385397);
            rlb[ch].c = makeHighPass  (fs, 38.13547087613982, 0.5003270373253953);
        }
        reset();
    }

    void reset()
    {
        for (int ch = 0; ch < 2; ++ch) { pre[ch].reset(); rlb[ch].reset(); }
        ring.fill (0.0); ringPos = 0; filled = 0; acc = 0; count = 0;
        momentary = shortTerm = -100.0f;
        resetIntegrated();
    }

    void resetIntegrated()
    {
        hist.fill (0); histE.fill (0.0);
        integrated = -100.0f;
    }

    // Returns the number of 100 ms blocks completed during this call.
    int process (const float* L, const float* R, int n)
    {
        int done = 0;
        for (int i = 0; i < n; ++i)
        {
            const double l = rlb[0].process (pre[0].process (L[i]));
            const double r = R != nullptr ? rlb[1].process (pre[1].process (R[i])) : 0.0;
            acc += l * l + r * r;
            if (++count == blockLen) { pushBlock (acc / blockLen); acc = 0; count = 0; ++done; }
        }
        return done;
    }

    static float lufs (double energy) { return energy > 1e-12 ? (float) (-0.691 + 10 * std::log10 (energy)) : -100.0f; }

    float momentary = -100.0f, shortTerm = -100.0f, integrated = -100.0f;
    double lastBlockEnergy = 0;    // energy of the newest 400 ms window

private:
    void pushBlock (double e)
    {
        ring[(size_t) ringPos] = e;
        ringPos = (ringPos + 1) % kRing;
        filled = std::min (filled + 1, kRing);

        double m = 0; const int nm = std::min (filled, 4);
        for (int k = 1; k <= nm; ++k) m += ring[(size_t) ((ringPos - k + kRing) % kRing)];
        m /= nm;
        double s = 0;
        for (int k = 1; k <= filled; ++k) s += ring[(size_t) ((ringPos - k + kRing) % kRing)];
        s /= filled;
        momentary = lufs (m); shortTerm = lufs (s); lastBlockEnergy = m;

        if (filled >= 4 && momentary > -70.0f)
        {
            const int bin = std::clamp ((int) ((momentary + 70.0f) * 10.0f), 0, kBins - 1);
            hist[(size_t) bin] += 1; histE[(size_t) bin] += m;
            // two-stage gating (absolute -70 LUFS, then relative -10 LU)
            double tot = 0; long cnt = 0;
            for (int b = 0; b < kBins; ++b) { tot += histE[(size_t) b]; cnt += hist[(size_t) b]; }
            if (cnt > 0)
            {
                const float rel = lufs (tot / (double) cnt) - 10.0f;
                const int firstBin = std::clamp ((int) ((rel + 70.0f) * 10.0f), 0, kBins - 1);
                double t2 = 0; long c2 = 0;
                for (int b = firstBin; b < kBins; ++b) { t2 += histE[(size_t) b]; c2 += hist[(size_t) b]; }
                integrated = c2 > 0 ? lufs (t2 / (double) c2) : -100.0f;
            }
        }
    }

    static constexpr int kRing = 30, kBins = 800;
    double fs = 44100;
    int blockLen = 4410, count = 0, ringPos = 0, filled = 0;
    double acc = 0;
    Biquad pre[2], rlb[2];
    std::array<double, kRing> ring {};
    std::array<long, kBins> hist {};
    std::array<double, kBins> histE {};
};

// ---------------------------------------------------------------- glue compressor (stereo-linked, soft knee)
class GlueCompressor
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { ms = 0; grDb = 0; }

    void setup (float thresholdDb, float ratio_, float attackMs, float releaseMs)
    {
        thr = thresholdDb; ratio = ratio_;
        att = (float) std::exp (-1.0 / (attackMs * 0.001 * fs));
        rel = (float) std::exp (-1.0 / (releaseMs * 0.001 * fs));
        rmsCoef = (float) (1.0 - std::exp (-1.0 / (0.010 * fs)));
    }

    // Returns the deepest gain reduction (dB, <= 0) in this block.
    float process (float* L, float* R, int n)
    {
        float deepest = 0;
        const float k = 6.0f, slope = 1.0f / ratio - 1.0f;
        for (int i = 0; i < n; ++i)
        {
            const float x = std::max (std::abs (L[i]), std::abs (R[i]));
            ms += (x * x - ms) * rmsCoef;
            const float lvl = 10.0f * std::log10 (ms + 1e-12f);
            const float over = lvl - thr;
            float want = 0;
            if (over > k * 0.5f)       want = slope * over;
            else if (over > -k * 0.5f) want = slope * (over + k * 0.5f) * (over + k * 0.5f) / (2 * k);
            const float c = want < grDb ? att : rel;
            grDb = want + (grDb - want) * c;
            const float g = dbToGain (grDb);
            L[i] *= g; R[i] *= g;
            deepest = std::min (deepest, grDb);
        }
        return deepest;
    }

private:
    double fs = 44100;
    float thr = 0, ratio = 2, att = 0.99f, rel = 0.999f, rmsCoef = 0.01f, ms = 0, grDb = 0;
};

// ---------------------------------------------------------------- true-peak lookahead limiter
// Detects inter-sample peaks with 4x interpolation and keeps the output under the ceiling.
class TruePeakLimiter
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        look = std::max (16, (int) std::lround (fs * 0.0015));
        delay = look + 4;
        int size = 1; while (size < delay + 16) size <<= 1;
        mask = size - 1;
        bufL.assign ((size_t) size, 0.0f); bufR.assign ((size_t) size, 0.0f); tp.assign ((size_t) size, 0.0f);
        attCoef = (float) (1.0 - std::exp (-5.0 / look));
        relCoef = (float) std::exp (-1.0 / (0.08 * fs));
        // interpolation kernels for fractional positions 0.25 / 0.5 / 0.75 between samples, 8 taps (offsets -3..+4)
        for (int p = 0; p < 3; ++p)
        {
            const double frac = 0.25 * (p + 1);
            double sum = 0;
            for (int k = 0; k < 8; ++k)
            {
                const double t = frac - (k - 3);
                const double sinc = std::abs (t) < 1e-9 ? 1.0 : std::sin (kPi * t) / (kPi * t);
                const double win  = std::abs (t) < 4.0 ? 0.5 * (1 + std::cos (kPi * t / 4.0)) : 0.0;
                kern[p][k] = (float) (sinc * win); sum += sinc * win;
            }
            for (int k = 0; k < 8; ++k) kern[p][k] = (float) (kern[p][k] / sum);
        }
        reset();
    }

    void reset()
    {
        std::fill (bufL.begin(), bufL.end(), 0.0f); std::fill (bufR.begin(), bufR.end(), 0.0f);
        std::fill (tp.begin(), tp.end(), 0.0f);
        pos = 0; gain = 1.0f;
    }

    int latency() const { return delay; }

    // Returns the deepest gain reduction (dB, <= 0) in this block.
    float process (float* L, float* R, int n, float ceiling)
    {
        float lowest = 1.0f;
        const int W = delay - 3;
        for (int i = 0; i < n; ++i)
        {
            bufL[(size_t) pos] = L[i]; bufR[(size_t) pos] = R[i];
            const int s0 = (pos - 4) & mask;
            float pk = std::max (std::abs (bufL[(size_t) s0]), std::abs (bufR[(size_t) s0]));
            for (int p = 0; p < 3; ++p)
            {
                float vl = 0, vr = 0;
                for (int k = 0; k < 8; ++k)
                {
                    const size_t idx = (size_t) ((pos - 7 + k) & mask);
                    vl += bufL[idx] * kern[p][k]; vr += bufR[idx] * kern[p][k];
                }
                pk = std::max (pk, std::max (std::abs (vl), std::abs (vr)));
            }
            tp[(size_t) s0] = pk;

            float hold = 0;
            for (int j = 0; j < W; ++j) hold = std::max (hold, tp[(size_t) ((s0 - j) & mask)]);
            const float target = hold > ceiling ? ceiling / hold : 1.0f;
            if (target < gain) gain += (target - gain) * attCoef;
            else               gain = target + (gain - target) * relCoef;

            const size_t out = (size_t) ((pos - delay) & mask);
            L[i] = std::clamp (bufL[out] * gain, -ceiling, ceiling);
            R[i] = std::clamp (bufR[out] * gain, -ceiling, ceiling);
            lowest = std::min (lowest, gain);
            pos = (pos + 1) & mask;
        }
        return gainToDb (lowest);
    }

private:
    double fs = 44100;
    int look = 66, delay = 70, mask = 127, pos = 0;
    float gain = 1, attCoef = 0.1f, relCoef = 0.999f;
    float kern[3][8] {};
    std::vector<float> bufL, bufR, tp;
};

// True-peak meter (same 4x interpolation, no gain change).
class TruePeakMeter
{
public:
    void reset() { for (auto& h : hist) h.fill (0.0f); pos[0] = pos[1] = 0; peak = 0; }
    void process (const float* L, const float* R, int n)
    {
        static const float k[3][8] = {
            { -0.0058f, 0.0360f, -0.1270f, 0.8930f, 0.2650f, -0.0790f, 0.0220f, -0.0042f },
            { -0.0110f, 0.0570f, -0.1640f, 0.6180f, 0.6180f, -0.1640f, 0.0570f, -0.0110f },
            { -0.0042f, 0.0220f, -0.0790f, 0.2650f, 0.8930f, -0.1270f, 0.0360f, -0.0058f } };
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* x = ch == 0 ? L : R;
            for (int i = 0; i < n; ++i)
            {
                auto& h = hist[(size_t) ch];
                h[(size_t) (pos[ch] & 7)] = x[i];
                float pk = std::abs (h[(size_t) ((pos[ch] - 4) & 7)]);
                for (int p = 0; p < 3; ++p)
                {
                    float v = 0;
                    for (int t = 0; t < 8; ++t) v += h[(size_t) ((pos[ch] - 7 + t) & 7)] * k[p][t];
                    pk = std::max (pk, std::abs (v));
                }
                peak = std::max (peak, pk);
                ++pos[ch];
            }
        }
    }
    float peak = 0;
private:
    std::array<std::array<float, 8>, 2> hist {};
    int pos[2] { 0, 0 };
};
}
