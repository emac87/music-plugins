#include "IRCapture.h"
#include <complex>
#include <algorithm>
#include <numeric>
#include <cmath>
#include <limits>

namespace rp
{
namespace
{
    using cd = std::complex<double>;
    constexpr double kPi = 3.14159265358979323846;

    int nextPow2 (int n) { int p = 1; while (p < n) p <<= 1; return p; }

    void fft (std::vector<cd>& a, bool invert)
    {
        const int n = (int) a.size();
        for (int i = 1, j = 0; i < n; ++i)
        {
            int bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[(size_t) i], a[(size_t) j]);
        }
        for (int len = 2; len <= n; len <<= 1)
        {
            const double ang = 2.0 * kPi / len * (invert ? 1.0 : -1.0);
            const cd wlen (std::cos (ang), std::sin (ang));
            for (int i = 0; i < n; i += len)
            {
                cd w (1.0);
                for (int k = 0; k < len / 2; ++k)
                {
                    const cd u = a[(size_t) (i + k)];
                    const cd v = a[(size_t) (i + k + len / 2)] * w;
                    a[(size_t) (i + k)] = u + v;
                    a[(size_t) (i + k + len / 2)] = u - v;
                    w *= wlen;
                }
            }
        }
        if (invert)
            for (auto& x : a) x /= (double) n;
    }

    // RBJ biquads -------------------------------------------------------------
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float process (float in)
        {
            const double out = b0 * in + z1;
            z1 = b1 * in - a1 * out + z2;
            z2 = b2 * in - a2 * out;
            return (float) out;
        }
        void processBlock (std::vector<float>& x) { for (auto& s : x) s = process (s); }
    };

    Biquad shelf (double sr, double f, double gainDb, bool low)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w0 = 2.0 * kPi * f / sr, cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / 2.0 * std::sqrt (2.0); // S = 1
        const double sA = 2.0 * std::sqrt (A) * alpha;
        double b0, b1, b2, a0, a1, a2;
        if (low)
        {
            b0 = A * ((A + 1) - (A - 1) * cw + sA);
            b1 = 2 * A * ((A - 1) - (A + 1) * cw);
            b2 = A * ((A + 1) - (A - 1) * cw - sA);
            a0 = (A + 1) + (A - 1) * cw + sA;
            a1 = -2 * ((A - 1) + (A + 1) * cw);
            a2 = (A + 1) + (A - 1) * cw - sA;
        }
        else
        {
            b0 = A * ((A + 1) + (A - 1) * cw + sA);
            b1 = -2 * A * ((A - 1) + (A + 1) * cw);
            b2 = A * ((A + 1) + (A - 1) * cw - sA);
            a0 = (A + 1) - (A - 1) * cw + sA;
            a1 = 2 * ((A - 1) - (A + 1) * cw);
            a2 = (A + 1) - (A - 1) * cw - sA;
        }
        Biquad b; b.b0 = b0 / a0; b.b1 = b1 / a0; b.b2 = b2 / a0; b.a1 = a1 / a0; b.a2 = a2 / a0;
        return b;
    }

    Biquad peaking (double sr, double f, double gainDb, double q)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w0 = 2.0 * kPi * f / sr, alpha = std::sin (w0) / (2.0 * q), cw = std::cos (w0);
        const double a0 = 1 + alpha / A;
        Biquad b;
        b.b0 = (1 + alpha * A) / a0; b.b1 = (-2 * cw) / a0; b.b2 = (1 - alpha * A) / a0;
        b.a1 = (-2 * cw) / a0;       b.a2 = (1 - alpha / A) / a0;
        return b;
    }

    // A hand clap is loud around 1–3 kHz and thin below ~300 Hz. This curve is a
    // gentle average correction so the reverb tail isn't tinny.
    void applyGenericClapEQ (std::vector<float>& x, double sr)
    {
        auto lo  = shelf (sr, 220.0, 9.0, true);
        auto mid = peaking (sr, 1800.0, -3.5, 0.8);
        auto hi  = shelf (sr, std::min (9000.0, sr * 0.4), 2.5, false);
        lo.processBlock (x); mid.processBlock (x); hi.processBlock (x);
    }

    float percentile (std::vector<float> v, float p)
    {
        if (v.empty()) return 0.0f;
        const size_t k = (size_t) juce::jlimit (0, (int) v.size() - 1, (int) (p * (float) (v.size() - 1)));
        std::nth_element (v.begin(), v.begin() + (long) k, v.end());
        return v[k];
    }

    std::vector<float> frameRms (const float* x, int n, int frame)
    {
        std::vector<float> out;
        for (int i = 0; i + frame <= n; i += frame)
        {
            double e = 0;
            for (int j = 0; j < frame; ++j) e += (double) x[i + j] * x[i + j];
            out.push_back ((float) std::sqrt (e / frame));
        }
        return out;
    }

    float toDb (float lin) { return 20.0f * std::log10 (std::max (lin, 1.0e-9f)); }

    int argmaxAbs (const float* x, int from, int to)
    {
        int best = from; float m = -1.0f;
        for (int i = from; i < to; ++i) if (std::abs (x[i]) > m) { m = std::abs (x[i]); best = i; }
        return best;
    }

    // First arrival: the first sample reaching half the maximum, then the local
    // peak within the next millisecond. More robust than a global argmax when a
    // reflection happens to be louder than the direct sound.
    int onsetPeak (const float* x, int from, int to, double sr)
    {
        if (to <= from) return from;
        float mx = 0; for (int i = from; i < to; ++i) mx = std::max (mx, std::abs (x[i]));
        int i = from;
        while (i < to && std::abs (x[i]) < mx * 0.5f) ++i;
        return argmaxAbs (x, i, std::min (to, i + std::max (1, (int) (sr * 0.001))));
    }

    struct FinaliseInfo { float snrDb = 0; bool tailCutShort = false; };

    // Trim the start, cut the tail where it meets the noise floor, gently
    // subtract the noise energy so the decay is clean, fade and normalise.
    std::vector<float> finaliseIR (std::vector<float> h, double sr, float externalNoise, FinaliseInfo& info)
    {
        if (h.empty()) return h;
        const int pre = std::max (1, (int) (sr * 0.001));
        const int p = onsetPeak (h.data(), 0, std::min ((int) h.size(), (int) (sr * 0.05) + pre), sr);
        const float peakAmp = std::abs (h[(size_t) p]);
        if (p >= pre) h.erase (h.begin(), h.begin() + (p - pre));
        else          h.insert (h.begin(), (size_t) (pre - p), 0.0f);

        const int frame = std::max (16, (int) (sr * 0.010));
        auto rms = frameRms (h.data(), (int) h.size(), frame);
        if (rms.size() < 4) { info.snrDb = 0; return h; }

        float noise = percentile (rms, 0.10f);
        if (externalNoise > 0.0f) noise = std::min (noise, externalNoise);
        noise = std::max (noise, 1.0e-9f);

        info.snrDb = toDb (peakAmp) - toDb (noise);

        // Smoothed envelope in dB (5-frame moving average)
        std::vector<float> envDb (rms.size());
        for (size_t i = 0; i < rms.size(); ++i)
        {
            double s = 0; int c = 0;
            for (int k = -2; k <= 2; ++k)
            {
                const long j = (long) i + k;
                if (j >= 0 && j < (long) rms.size()) { s += (double) rms[(size_t) j] * rms[(size_t) j]; ++c; }
            }
            envDb[i] = toDb ((float) std::sqrt (s / c));
        }

        const float noiseDb = toDb (noise);
        size_t cutFrame = rms.size();
        for (size_t i = 3; i < envDb.size(); ++i)
            if (envDb[i] <= noiseDb + 3.0f) { cutFrame = i; break; }

        info.tailCutShort = (cutFrame == rms.size()) && (envDb.back() > noiseDb + 10.0f);

        int cut = std::min ((int) h.size(), (int) (cutFrame + 1) * frame);
        cut = std::max (cut, std::min ((int) h.size(), (int) (sr * 0.05)));
        h.resize ((size_t) cut);

        // Energy subtraction gain, interpolated between frame centres.
        const float N2 = noise * noise;
        std::vector<float> gains;
        for (size_t i = 0; i * (size_t) frame < h.size(); ++i)
        {
            const float r = i < rms.size() ? rms[i] : noise;
            const float E = r * r;
            gains.push_back (E > 0 ? std::sqrt (std::max (0.0f, E - N2) / E) : 0.0f);
        }
        const int protect = (int) (sr * 0.03); // never touch the first 30 ms (direct sound / early reflections)
        for (int i = protect; i < (int) h.size(); ++i)
        {
            const float pos = (float) i / frame - 0.5f;
            const int a = juce::jlimit (0, (int) gains.size() - 1, (int) std::floor (pos));
            const int b = std::min ((int) gains.size() - 1, a + 1);
            const float t = juce::jlimit (0.0f, 1.0f, pos - (float) a);
            h[(size_t) i] *= gains[(size_t) a] + (gains[(size_t) b] - gains[(size_t) a]) * t;
        }

        // Fades
        for (int i = 0; i < pre && i < (int) h.size(); ++i)
            h[(size_t) i] *= 0.5f - 0.5f * std::cos ((float) kPi * (float) i / (float) pre);
        const int fade = std::min ((int) h.size() / 2, std::max ((int) (sr * 0.05), (int) h.size() / 7));
        for (int i = 0; i < fade; ++i)
        {
            const float g = 0.5f + 0.5f * std::cos ((float) kPi * (float) i / (float) fade);
            h[h.size() - (size_t) fade + (size_t) i] *= g;
        }

        float mx = 0; for (auto s : h) mx = std::max (mx, std::abs (s));
        if (mx > 0) for (auto& s : h) s *= 0.9f / mx;
        return h;
    }

    void fillResult (CaptureResult& r, const std::vector<float>& h, double sr, float snr)
    {
        r.ir.setSize (1, (int) h.size());
        r.ir.copyFrom (0, 0, h.data(), (int) h.size());
        r.sampleRate = sr;
        r.snrDb = snr;
        r.rt60Seconds = estimateRT60 (h.data(), (int) h.size(), sr);
        r.ok = true;
    }
}

//==============================================================================
juce::String CaptureResult::qualityLabel() const
{
    int level = snrDb >= 55 ? 3 : snrDb >= 42 ? 2 : snrDb >= 30 ? 1 : 0;
    if (clipped) level = std::max (0, level - 1);
    static const char* names[] = { "Poor", "Fair", "Good", "Excellent" };
    return names[level];
}

std::vector<float> makeExpSweep (double sr, float seconds, float f1, float f2, float amplitude)
{
    const int n = (int) (sr * seconds);
    std::vector<float> s ((size_t) n);
    const double T = seconds, L = std::log ((double) f2 / f1);
    const int fadeIn = (int) (sr * 0.05), fadeOut = (int) (sr * 0.01);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        double v = std::sin (2.0 * kPi * f1 * T / L * (std::exp (t * L / T) - 1.0));
        if (i < fadeIn)     v *= 0.5 - 0.5 * std::cos (kPi * i / fadeIn);
        if (i > n - fadeOut) v *= 0.5 - 0.5 * std::cos (kPi * (n - i) / fadeOut);
        s[(size_t) i] = (float) (v * amplitude);
    }
    return s;
}

std::vector<float> fftConvolve (const float* a, int na, const float* b, int nb)
{
    if (na <= 0 || nb <= 0) return {};
    const int N = nextPow2 (na + nb - 1);
    std::vector<cd> A ((size_t) N), B ((size_t) N);
    for (int i = 0; i < na; ++i) A[(size_t) i] = a[i];
    for (int i = 0; i < nb; ++i) B[(size_t) i] = b[i];
    fft (A, false); fft (B, false);
    for (int i = 0; i < N; ++i) A[(size_t) i] *= B[(size_t) i];
    fft (A, true);
    std::vector<float> out ((size_t) (na + nb - 1));
    for (size_t i = 0; i < out.size(); ++i) out[i] = (float) A[i].real();
    return out;
}

std::vector<float> deconvolve (const float* y, int ny, const float* x, int nx, double maxBoostDb)
{
    if (ny <= 0 || nx <= 0) return {};
    const int N = nextPow2 (ny + nx);
    std::vector<cd> Y ((size_t) N), X ((size_t) N);
    for (int i = 0; i < ny; ++i) Y[(size_t) i] = y[i];
    for (int i = 0; i < nx; ++i) X[(size_t) i] = x[i];
    fft (Y, false); fft (X, false);

    double maxMag = 0;
    for (auto& v : X) maxMag = std::max (maxMag, std::abs (v));
    const double floorMag = maxMag * std::pow (10.0, -maxBoostDb / 20.0);
    for (int i = 0; i < N; ++i)
    {
        const double m = std::abs (X[(size_t) i]);
        const double d = std::max (m * m, floorMag * floorMag);
        Y[(size_t) i] = Y[(size_t) i] * std::conj (X[(size_t) i]) / std::max (d, 1e-30);
        if (m < floorMag && m > 0) Y[(size_t) i] *= floorMag / m; // keep weak bands at max boost, not attenuated
    }
    fft (Y, true);
    std::vector<float> out ((size_t) ny);
    for (int i = 0; i < ny; ++i) out[(size_t) i] = (float) Y[(size_t) i].real();
    return out;
}

std::vector<int> findImpulses (const float* x, int n, double sr, float* noiseOut)
{
    std::vector<int> peaks;
    if (n <= 0) return peaks;

    const int frame = std::max (16, (int) (sr * 0.010));
    auto rms = frameRms (x, n, frame);
    const float noise = std::max (1.0e-6f, percentile (rms, 0.10f));
    if (noiseOut) *noiseOut = noise;

    float globalPeak = 0;
    for (int i = 0; i < n; ++i) globalPeak = std::max (globalPeak, std::abs (x[i]));
    const float thr = std::max (noise * 15.0f, globalPeak * 0.2f);
    if (globalPeak < noise * 8.0f) return peaks; // nothing impulsive at all

    std::vector<double> prefix ((size_t) n + 1, 0.0);
    for (int i = 0; i < n; ++i) prefix[(size_t) i + 1] = prefix[(size_t) i] + std::abs (x[i]);

    const int refractory = (int) (sr * 0.5);
    const int guard = (int) (sr * 0.02);
    const int search = (int) (sr * 0.005);
    int last = -refractory;

    for (int i = 0; i < n; ++i)
    {
        if (std::abs (x[i]) <= thr || i < last + refractory) continue;
        const int g0 = std::max (0, i - guard);
        const double meanBefore = (i - g0) > 0 ? (prefix[(size_t) i] - prefix[(size_t) g0]) / (i - g0) : 0.0;
        if (meanBefore > thr * 0.5) continue; // we're inside a tail, not at a new onset
        const int p = argmaxAbs (x, i, std::min (n, i + search));
        peaks.push_back (p);
        last = p;
        i = p;
    }
    return peaks;
}

float estimateRT60 (const float* ir, int n, double sr)
{
    if (n < 16) return -1.0f;
    const int p = onsetPeak (ir, 0, n, sr);
    std::vector<double> s ((size_t) (n - p) + 1, 0.0);
    for (int i = n - 1; i >= p; --i) s[(size_t) (i - p)] = s[(size_t) (i - p) + 1] + (double) ir[i] * ir[i];
    const double s0 = s[0];
    if (s0 <= 0) return -1.0f;
    auto timeAt = [&] (double db) -> double
    {
        for (size_t i = 0; i + 1 < s.size(); ++i)
            if (10.0 * std::log10 (std::max (s[i], 1e-30) / s0) <= db) return (double) i / sr;
        return -1.0;
    };
    const double t5 = timeAt (-5.0), t25 = timeAt (-25.0), t15 = timeAt (-15.0);
    if (t5 >= 0 && t25 > t5) return (float) (3.0 * (t25 - t5));
    if (t5 >= 0 && t15 > t5) return (float) (6.0 * (t15 - t5));
    return -1.0f;
}

//==============================================================================
CaptureResult processImpulseRecording (const float* data, int n, double sr, const ClapSettings& settings,
                                       const float* refClap, int refLen)
{
    CaptureResult r;
    r.sampleRate = sr;
    if (data == nullptr || n < (int) (sr * 0.3))
    {
        r.error = "The recording is too short. Record at least a couple of seconds.";
        return r;
    }

    std::vector<float> x (data, data + n);
    const bool useRef = settings.correction == Correction::reference && refClap != nullptr && refLen > 0;
    if (settings.correction == Correction::generic || (settings.correction == Correction::reference && ! useRef))
        applyGenericClapEQ (x, sr);
    if (settings.correction == Correction::reference && ! useRef)
        r.warnings.add ("No reference clap recorded, so the generic clap EQ was used instead.");

    float noise = 0;
    auto peaks = findImpulses (x.data(), n, sr, &noise);
    r.impulsesFound = (int) peaks.size();
    if (peaks.empty())
    {
        r.error = "No clap was detected. Clap louder or closer to the mic, or turn the input gain up.";
        return r;
    }

    const int pre = std::max (1, (int) (sr * 0.001));
    const int maxLen = (int) (sr * settings.maxLengthSec);
    struct Seg { int start, len; float snr, score; bool clipped; };
    std::vector<Seg> segs;
    for (size_t k = 0; k < peaks.size(); ++k)
    {
        const int p = peaks[k];
        const int start = std::max (0, p - pre);
        int end = std::min (n, p + maxLen);
        if (k + 1 < peaks.size()) end = std::min (end, peaks[k + 1] - (int) (sr * 0.03));
        const int len = end - start;
        if (len < (int) (sr * 0.15)) continue;

        int clipCount = 0;
        for (int i = std::max (0, p - (int) (sr * 0.002)); i < std::min (n, p + (int) (sr * 0.02)); ++i)
            if (std::abs (data[i]) >= 0.985f) ++clipCount;
        const bool clipped = clipCount >= 3;
        const float snr = toDb (std::abs (x[(size_t) p])) - toDb (noise);
        const float score = snr - (clipped ? 20.0f : 0.0f) + 6.0f * std::log10 ((float) len / (float) sr + 0.01f);
        segs.push_back ({ start, len, snr, score, clipped });
    }
    if (segs.empty())
    {
        r.error = "The claps were too close together. Leave 2 to 3 seconds of silence between claps.";
        return r;
    }

    const auto best = *std::max_element (segs.begin(), segs.end(), [] (auto& a, auto& b) { return a.score < b.score; });
    std::vector<float> h (x.begin() + best.start, x.begin() + best.start + best.len);
    r.impulsesUsed = 1;
    r.clipped = best.clipped;

    if (settings.averageClaps && segs.size() > 1)
    {
        std::vector<Seg> good;
        for (auto& s : segs) if (! s.clipped && s.snr > best.snr - 12.0f) good.push_back (s);
        if (good.size() > 1)
        {
            int len = best.len;
            for (auto& s : good) len = std::min (len, s.len);
            std::vector<double> acc ((size_t) len, 0.0);
            const int win = std::min (len, (int) (sr * 0.01)), shiftMax = (int) (sr * 0.001);
            const float* refSeg = x.data() + best.start;
            for (auto& s : good)
            {
                int bestShift = 0; double bestC = -1e300;
                for (int sh = -shiftMax; sh <= shiftMax; ++sh)
                {
                    double c = 0;
                    for (int i = 0; i < win; ++i)
                    {
                        const int j = s.start + i + sh;
                        if (j >= 0 && j < n) c += (double) refSeg[i] * x[(size_t) j];
                    }
                    if (c > bestC) { bestC = c; bestShift = sh; }
                }
                for (int i = 0; i < len; ++i)
                {
                    const int j = s.start + i + bestShift;
                    if (j >= 0 && j < n) acc[(size_t) i] += x[(size_t) j];
                }
            }
            h.assign ((size_t) len, 0.0f);
            for (int i = 0; i < len; ++i) h[(size_t) i] = (float) (acc[(size_t) i] / good.size());
            r.impulsesUsed = (int) good.size();
            noise /= std::sqrt ((float) good.size());
        }
    }

    float externalNoise = noise;
    if (useRef)
    {
        // Short window around the close-mic clap = the clap's own "fingerprint".
        const int rp = onsetPeak (refClap, 0, refLen, sr);
        const int a = std::max (0, rp - pre), b = std::min (refLen, rp + (int) (sr * 0.005));
        std::vector<float> ref (refClap + a, refClap + b);
        const int taper = std::max (1, (int) (sr * 0.0005));
        for (int i = 0; i < taper && i < (int) ref.size(); ++i)
        {
            const float g = 0.5f - 0.5f * std::cos ((float) kPi * (float) i / (float) taper);
            ref[(size_t) i] *= g; ref[ref.size() - 1 - (size_t) i] *= g;
        }
        h.insert (h.begin(), (size_t) pre, 0.0f); // keep the direct sound at +1 ms after deconvolution
        h = deconvolve (h.data(), (int) h.size(), ref.data(), (int) ref.size(), 15.0);
        externalNoise = 0.0f; // different scale after deconvolution; measure from the IR itself
    }

    FinaliseInfo info;
    h = finaliseIR (std::move (h), sr, externalNoise, info);
    fillResult (r, h, sr, info.snrDb);

    if (r.clipped)                r.warnings.add ("The clap clipped (too loud). Turn the input gain down a little or clap further away.");
    if (r.snrDb < 35.0f)          r.warnings.add ("Lots of background noise compared with the clap. Try a quieter moment, turn off fans/AC, or clap louder.");
    if (r.impulsesFound == 1)     r.warnings.add ("Only one clap was found. 3 to 5 claps let Roomprint pick the best one.");
    if (info.tailCutShort)        r.warnings.add ("The reverb tail was cut off by the next clap or by stopping. Wait until the room is completely quiet between claps.");
    if (r.rt60Seconds < 0.0f)     r.warnings.add ("Couldn't measure the decay time; the capture may be too noisy.");
    return r;
}

CaptureResult processSweepRecording (const float* rec, int n, const std::vector<float>& sweep, double sr,
                                     float f1, float f2, float maxLengthSec)
{
    CaptureResult r;
    r.sampleRate = sr;
    const int ns = (int) sweep.size();
    if (rec == nullptr || n < ns / 2 || ns == 0)
    {
        r.error = "The sweep recording is incomplete. Let it play to the end.";
        return r;
    }

    // Inverse filter: time-reversed sweep with a +6 dB/octave tilt (Farina).
    const double T = (double) ns / sr, L = std::log ((double) f2 / f1);
    std::vector<float> inv ((size_t) ns);
    for (int i = 0; i < ns; ++i)
        inv[(size_t) i] = sweep[(size_t) (ns - 1 - i)] * (float) std::exp (-(i / sr) * L / T);

    int clipCount = 0; float recPeak = 0;
    for (int i = 0; i < n; ++i) { recPeak = std::max (recPeak, std::abs (rec[i])); if (std::abs (rec[i]) >= 0.985f) ++clipCount; }
    if (recPeak < 1.0e-4f)
    {
        r.error = "Nothing was heard by the microphone. Check the speaker volume and mic input.";
        return r;
    }

    auto full = fftConvolve (rec, n, inv.data(), ns);
    // The linear IR starts at (sweep length - 1) + system latency; harmonic
    // distortion products land *before* that point, so search from there.
    const int searchFrom = std::max (0, ns - 1 - (int) (sr * 0.002));
    const int peak = onsetPeak (full.data(), searchFrom, std::min ((int) full.size(), searchFrom + (int) (sr * 0.5)), sr);
    const int pre = std::max (1, (int) (sr * 0.001));
    const int start = std::max (0, peak - pre);
    // Past index n the deconvolution only sees part of the inverse filter, which
    // fakes a too-quiet noise floor — so stop where the recording stopped.
    const int end = std::min ({ (int) full.size(), n, peak + (int) (sr * maxLengthSec) });
    if (end - start < (int) (sr * 0.1))
    {
        r.error = "The recording stopped too early after the sweep. Let it run until the room is silent.";
        return r;
    }
    std::vector<float> h (full.begin() + start, full.begin() + end);

    r.impulsesFound = r.impulsesUsed = 1;
    r.clipped = clipCount > 10;

    FinaliseInfo info;
    h = finaliseIR (std::move (h), sr, 0.0f, info);
    fillResult (r, h, sr, info.snrDb);
    if (r.clipped)          r.warnings.add ("The recording clipped. Turn the speaker or mic gain down and try again.");
    if (r.snrDb < 40.0f)    r.warnings.add ("Fairly noisy result. Turn the speaker up a little (not so loud it rattles) or reduce background noise.");
    if (info.tailCutShort)  r.warnings.add ("The tail was still ringing when recording ended (this room is very long). The tail was faded out.");
    return r;
}
}
