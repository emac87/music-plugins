#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Math.h"

namespace od
{
constexpr int maxBands = 6;

// Splits stereo into up to six bands that add back up to the original.
// Minimum phase: Linkwitz-Riley filters (12/24/48 dB per octave), no latency.
// Linear phase: FFT filters, no phase change, with latency.
class Splitter
{
public:
    void prepare (double baseRate)
    {
        hopBase = baseRate < 50000 ? 2048 : baseRate < 100000 ? 4096 : 8192;
        for (int o = 0; o < 5; ++o) ffts[o].reset (new juce::dsp::FFT (juce::roundToInt (std::log2 (hopBase * 2)) + o));
        const size_t n = (size_t) hopBase * 2 * 16;
        in.assign (n, {}); spec.assign (n, {}); tmp.assign (n, {}); tmp2.assign (n, {});
        for (auto& k : kern) k.assign (n, {});
        for (auto& o : out) o.assign (n / 2, {});
    }
    int latencyBase() const { return hopBase + hopBase / 2; }

    void configure (float fsNow, int osLog2, bool linearPhase, int bands)
    {
        fs = fsNow; osOrder = osLog2; linear = linearPhase; num = bands;
        hop = hopBase << osOrder;
        pos = 0;
        std::fill (in.begin(), in.end(), std::complex<float>());
        for (auto& o : out) std::fill (o.begin(), o.end(), std::complex<float>());
        for (auto& a : lp) for (auto& b : a) for (auto& c : b) c.reset();
        for (auto& a : hp) for (auto& b : a) for (auto& c : b) c.reset();
        for (auto& a : ap) for (auto& b : a) for (auto& c : b) for (auto& d : c) d.reset();
        for (auto& f : lastF) f = -1;
    }

    void setCrossovers (const float* freqs, const int* slopes)
    {
        float prev = 20.0f;
        for (int i = 0; i < num - 1; ++i)
        {
            const float f = clampf (std::max (freqs[i], prev * 1.06f), 25.0f, fs * 0.44f);
            prev = f;
            if (std::abs (f - lastF[i]) > f * 1.0e-5f || slopes[i] != slope[i])
            {
                slope[i] = slopes[i]; lastF[i] = f; dirty[i] = true;
                if (slope[i] == 0)      { co[i][0].pass (f, 0.5f, fs); const float g = SvfCoef::tanw (f, fs); apK[i] = g / (1.0f + g); }
                else if (slope[i] == 1) co[i][0].pass (f, 0.70710678f, fs);
                else                    { co[i][0].pass (f, 0.54119610f, fs); co[i][1].pass (f, 1.30656296f, fs); }
            }
        }
    }

    // bands[b][ch][i]
    void process (const float* l, const float* r, float* const (*bands)[2], int n)
    {
        if (linear) { processLinear (l, r, bands, n); return; }
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* x = ch ? r : l;
            float* rest = bands[num - 1][ch];
            std::memcpy (rest, x, sizeof (float) * (size_t) n);
            for (int i = 0; i < num - 1; ++i)
            {
                float* lo = bands[i][ch];
                auto& L = lp[i][ch]; auto& H = hp[i][ch];
                const auto& c0 = co[i][0]; const auto& c1 = co[i][1];
                if (slope[i] == 0)
                    for (int s = 0; s < n; ++s) { const float v = rest[s]; L[0].tick (v, c0); lo[s] = L[0].low; rest[s] = -(v - c0.k * L[0].band - L[0].low); }
                else if (slope[i] == 1)
                    for (int s = 0; s < n; ++s) { const float v = rest[s]; lo[s] = L[1].lp (L[0].lp (v, c0), c0); rest[s] = H[1].hp (H[0].hp (v, c0), c0); }
                else
                    for (int s = 0; s < n; ++s)
                    {
                        const float v = rest[s];
                        lo[s] = L[3].lp (L[2].lp (L[1].lp (L[0].lp (v, c0), c1), c0), c1);
                        rest[s] = H[3].hp (H[2].hp (H[1].hp (H[0].hp (v, c0), c1), c0), c1);
                    }
                // keep the lower bands in phase with the ones above
                for (int b = 0; b < i; ++b)
                {
                    float* y = bands[b][ch]; auto& A = ap[b][i][ch];
                    allpass (y, n, i, A[0], A[1]);
                }
            }
        }
    }

private:
    void allpass (float* y, int n, int i, Svf& a, Svf& b)
    {
        if (slope[i] == 0)      for (int s = 0; s < n; ++s) { const float v = (y[s] - a.s1) * apK[i], l = v + a.s1; a.s1 = l + v; y[s] = 2.0f * l - y[s]; }
        else if (slope[i] == 1) for (int s = 0; s < n; ++s) y[s] = a.ap (y[s], co[i][0]);
        else                    for (int s = 0; s < n; ++s) y[s] = b.ap (a.ap (y[s], co[i][0]), co[i][1]);
    }

    void buildKernel (int i)
    {
        auto& fft = *ffts[osOrder];
        const int N = hop * 2, half = hop / 2;
        const float p = slope[i] == 0 ? 2.0f : slope[i] == 1 ? 4.0f : 8.0f;
        for (int b = 0; b <= hop; ++b)
        {
            const float m = 1.0f / (1.0f + std::pow ((float) b * fs / (float) N / lastF[i], p));
            tmp[(size_t) b] = m;
            if (b > 0 && b < hop) tmp[(size_t) (N - b)] = m;
        }
        fft.perform (tmp.data(), tmp2.data(), true);
        std::fill (tmp.begin(), tmp.begin() + N, std::complex<float>());
        for (int t = -half; t <= half; ++t)
        {
            const float w = 0.5f + 0.5f * std::cos (kPi * (float) t / (float) (half + 1));
            tmp[(size_t) (t + half)] = tmp2[(size_t) ((t + N) % N)].real() * w;
        }
        fft.perform (tmp.data(), kern[i].data(), false);
        dirty[i] = false;
    }

    void processLinear (const float* l, const float* r, float* const (*bands)[2], int n)
    {
        for (int s = 0; s < n; ++s)
        {
            for (int b = 0; b < num; ++b) { const auto v = out[b][(size_t) pos]; bands[b][0][s] = v.real(); bands[b][1][s] = v.imag(); }
            in[(size_t) (hop + pos)] = { l[s], r[s] };
            if (++pos == hop) { pos = 0; frame(); }
        }
    }

    void frame()
    {
        auto& fft = *ffts[osOrder];
        const size_t N = (size_t) hop * 2;
        for (int i = 0; i < num - 1; ++i) if (dirty[i]) buildKernel (i);
        if (num > 1) fft.perform (in.data(), spec.data(), false);
        // out[b] first holds the low-pass at each crossover, then neighbours are subtracted
        for (int i = 0; i < num - 1; ++i)
        {
            for (size_t k = 0; k < N; ++k) tmp[k] = spec[k] * kern[i][k];
            fft.perform (tmp.data(), tmp2.data(), true);
            std::copy (tmp2.begin() + hop, tmp2.begin() + (long) N, out[i].begin());
        }
        auto& top = out[num - 1];
        std::copy (in.begin() + hop / 2, in.begin() + hop / 2 + hop, top.begin());
        for (int b = num - 1; b > 0; --b)
            for (int s = 0; s < hop; ++s) out[b][(size_t) s] -= out[b - 1][(size_t) s];
        std::copy (in.begin() + hop, in.begin() + (long) N, in.begin());
    }

    float fs = 48000; int osOrder = 0, num = 1, hopBase = 2048, hop = 2048, pos = 0; bool linear = false;
    SvfCoef co[maxBands][2]; float apK[maxBands] {}, lastF[maxBands] {}; int slope[maxBands] {}; bool dirty[maxBands] {};
    Svf lp[maxBands][2][4], hp[maxBands][2][4], ap[maxBands][maxBands][2][2];
    std::unique_ptr<juce::dsp::FFT> ffts[5];
    std::vector<std::complex<float>> in, spec, tmp, tmp2, kern[maxBands], out[maxBands];
};
}
