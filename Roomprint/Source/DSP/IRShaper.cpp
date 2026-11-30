#include "IRShaper.h"
#include "IRCapture.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>

namespace rp
{
namespace
{
    struct AllPass
    {
        std::vector<float> buf; int pos = 0; float g = 0.5f;
        AllPass (int len, float gain) : buf ((size_t) std::max (1, len), 0.0f), g (gain) {}
        float process (float x)
        {
            const float d = buf[(size_t) pos];
            const float y = -g * x + d;
            buf[(size_t) pos] = x + g * y;
            pos = (pos + 1) % (int) buf.size();
            return y;
        }
    };

    void decorrelate (float* x, int n, double sr, const float (&delaysMs)[3])
    {
        std::vector<AllPass> aps;
        for (auto ms : delaysMs) aps.emplace_back ((int) (sr * ms * 0.001), 0.55f);
        for (int i = 0; i < n; ++i)
        {
            float v = x[i];
            for (auto& ap : aps) v = ap.process (v);
            x[i] = v;
        }
    }

    int peakIndex (const juce::AudioBuffer<float>& b)
    {
        int best = 0; float m = -1;
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (std::abs (b.getSample (c, i)) > m) { m = std::abs (b.getSample (c, i)); best = i; }
        return best;
    }
}

juce::AudioBuffer<float> monoToStereo (const juce::AudioBuffer<float>& mono, double sr)
{
    const int n = mono.getNumSamples();
    juce::AudioBuffer<float> out (2, n);
    if (n == 0) return out;

    const float* src = mono.getReadPointer (0);
    std::vector<float> l (src, src + n), r (src, src + n);
    static const float dl[3] = { 1.7f, 4.3f, 7.9f };
    static const float dr[3] = { 2.3f, 5.1f, 9.7f };
    decorrelate (l.data(), n, sr, dl);
    decorrelate (r.data(), n, sr, dr);

    // Crossfade from the untouched signal (direct + early) to the decorrelated tail.
    const int p = peakIndex (mono);
    const int a = p + (int) (sr * 0.012), b = p + (int) (sr * 0.035);
    for (int i = 0; i < n; ++i)
    {
        const float t = i <= a ? 0.0f : i >= b ? 1.0f : (float) (i - a) / (float) (b - a);
        out.setSample (0, i, src[i] * (1 - t) + l[(size_t) i] * t);
        out.setSample (1, i, src[i] * (1 - t) + r[(size_t) i] * t);
    }
    return out;
}

juce::AudioBuffer<float> shapeIR (const juce::AudioBuffer<float>& source, double sr, float sourceRT60, const ShapeParams& p)
{
    if (source.getNumSamples() == 0) return juce::AudioBuffer<float> (2, 0);

    juce::AudioBuffer<float> st = source.getNumChannels() >= 2 ? juce::AudioBuffer<float> (source)
                                                               : monoToStereo (source, sr);
    if (st.getNumChannels() > 2) st.setSize (2, st.getNumSamples(), true);

    // 1. Size = time-stretch (resample).
    const float size = juce::jlimit (0.5f, 2.0f, p.size);
    const int inLen = st.getNumSamples();
    const int outLen = std::max (1, (int) std::round (inLen * size));
    juce::AudioBuffer<float> out (2, outLen);
    for (int c = 0; c < 2; ++c)
    {
        if (std::abs (size - 1.0f) < 1.0e-3f) { out.copyFrom (c, 0, st, c, 0, std::min (inLen, outLen)); continue; }
        juce::LagrangeInterpolator interp;
        std::vector<float> padded ((size_t) inLen + 8, 0.0f);
        std::copy (st.getReadPointer (c), st.getReadPointer (c) + inLen, padded.begin());
        interp.process (1.0 / size, padded.data(), out.getWritePointer (c), outLen);
    }

    // 2. Decay: re-envelope relative to the measured RT60.
    const float rt0 = (sourceRT60 > 0.05f ? sourceRT60 : 1.0f) * size;
    const float rt1 = rt0 * juce::jlimit (0.25f, 2.0f, p.decay);
    if (std::abs (rt1 - rt0) > 1.0e-3f)
    {
        const int pk = peakIndex (out);
        const double k = 3.0 * (1.0 / rt0 - 1.0 / rt1);           // dB/20 per second
        const double maxGain = std::pow (10.0, 18.0 / 20.0);      // never lift the tail more than +18 dB
        for (int i = pk; i < outLen; ++i)
        {
            const double t = (i - pk) / sr;
            const float g = (float) std::min (maxGain, std::pow (10.0, k * t));
            out.setSample (0, i, out.getSample (0, i) * g);
            out.setSample (1, i, out.getSample (1, i) * g);
        }
    }

    // 3. Length.
    const int keep = std::max ((int) (sr * 0.02), (int) (outLen * juce::jlimit (0.02f, 1.0f, p.length)));
    if (keep < outLen) out.setSize (2, keep, true);
    const int n = out.getNumSamples();
    const int fade = std::min (n / 3, std::max ((int) (sr * 0.02), n / 10));
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < fade; ++i)
            out.setSample (c, n - fade + i, out.getSample (c, n - fade + i)
                           * (0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) i / (float) fade)));

    // 4. Reverse.
    if (p.reverse) out.reverse (0, n);

    const float mag = out.getMagnitude (0, n);
    if (mag > 0) out.applyGain (0.9f / mag);
    return out;
}

const std::vector<SyntheticPreset>& getSyntheticPresets()
{
    static const std::vector<SyntheticPreset> presets {
        { "Vocal Booth",        0.22f, 0.55f,  2.0f },
        { "Small Room",         0.45f, 0.70f,  4.0f },
        { "Studio Live Room",   0.85f, 0.75f,  7.0f },
        { "Wood Chamber",       1.40f, 0.60f, 11.0f },
        { "Bright Plate",       1.90f, 0.95f,  0.5f },
        { "Concert Hall",       2.60f, 0.65f, 18.0f },
        { "Stone Cathedral",    5.50f, 0.55f, 28.0f },
    };
    return presets;
}

juce::AudioBuffer<float> makeSyntheticIR (const SyntheticPreset& pr, double sr)
{
    const int n = (int) (sr * std::min (8.0f, pr.rt60 * 1.3f + 0.1f));
    juce::AudioBuffer<float> b (2, n);
    juce::Random rng (0x52504d54 + (int) (pr.rt60 * 1000));
    const int early = (int) (sr * pr.earlyMs * 0.001);

    for (int c = 0; c < 2; ++c)
    {
        float lp = 0;
        for (int i = 0; i < n; ++i)
        {
            const double t = (double) i / sr;
            const float env = (float) std::pow (10.0, -3.0 * t / (pr.rt60 * 1.15)); // 1.15: compensates the darkening filter
            // Air absorbs highs faster than lows: the tail darkens over time.
            const float cutoff = juce::jlimit (0.02f, 0.98f, pr.brightness * (float) std::exp (-t / (pr.rt60 * 0.6)));
            const float noise = rng.nextFloat() * 2.0f - 1.0f;
            lp += cutoff * (noise - lp);
            const float onset = i < early ? 0.0f : std::min (1.0f, (float) (i - early) / (float) (sr * 0.008));
            b.setSample (c, i, lp * env * onset);
        }
        b.setSample (c, 0, 1.0f); // direct sound
        // A handful of discrete early reflections.
        for (int k = 0; k < 6 && pr.earlyMs > 1.0f; ++k)
        {
            const int d = early / 2 + (int) (rng.nextFloat() * early * 1.6f);
            if (d > 0 && d < n) b.setSample (c, d, b.getSample (c, d) + (0.45f - 0.05f * k) * (rng.nextBool() ? 1.f : -1.f));
        }
    }
    b.applyGain (0.9f / std::max (1.0e-6f, b.getMagnitude (0, n)));
    return b;
}

bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& ir, double sr, int bitDepth)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> os (file.createOutputStream());
    if (os == nullptr) return false;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, (unsigned) ir.getNumChannels(), bitDepth, {}, 0));
    if (w == nullptr) return false;
    os.release();
    return w->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
}
}
