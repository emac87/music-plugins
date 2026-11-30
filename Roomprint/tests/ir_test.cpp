// Simulates a room: a known IR (RT60 = 1.2 s), a few hand claps of varying
// loudness, background noise. Checks that Roomprint recovers the room.
#include "../Source/DSP/IRCapture.h"
#include "../Source/DSP/IRShaper.h"
#include <cstdio>
#include <cmath>
#include <random>

using namespace rp;

static std::vector<float> makeRoom (double sr, float rt60, unsigned seed)
{
    std::mt19937 g (seed); std::normal_distribution<float> nd (0, 1);
    std::vector<float> h ((size_t) (sr * rt60 * 1.4));
    for (size_t i = 0; i < h.size(); ++i)
        h[i] = nd (g) * std::pow (10.0f, -3.0f * (float) i / (float) sr / rt60) * 0.12f;
    h[0] = 1.0f;
    h[(size_t) (sr * 0.007)] += 0.5f; // early reflection
    return h;
}

static std::vector<float> makeClap (double sr, unsigned seed, float gain)
{
    std::mt19937 g (seed); std::normal_distribution<float> nd (0, 1);
    std::vector<float> c ((size_t) (sr * 0.004));
    float bp1 = 0, bp2 = 0;
    for (size_t i = 0; i < c.size(); ++i)
    {
        const float x = nd (g) * std::exp (-(float) i / (float) (sr * 0.0008));
        bp1 += 0.35f * (x - bp1); bp2 += 0.35f * (bp1 - bp2);
        c[i] = (bp1 - bp2) * gain * 4.0f;   // band-passed burst, like a clap
    }
    return c;
}

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++failures; }

int main()
{
    const double sr = 48000;
    const float trueRT = 1.2f;
    auto room = makeRoom (sr, trueRT, 7);
    std::printf ("true RT60 (estimator on clean room IR): %.2f s\n", estimateRT60 (room.data(), (int) room.size(), sr));

    // ---- Clap session: 4 claps, 3 s apart, -60 dB noise ----
    std::vector<float> rec ((size_t) (sr * 14.0), 0.0f);
    std::mt19937 g (1); std::normal_distribution<float> nd (0, 1);
    for (auto& s : rec) s = nd (g) * 0.0005f;
    const float gains[] = { 0.5f, 0.8f, 0.6f, 0.7f };
    for (int k = 0; k < 4; ++k)
    {
        auto clap = makeClap (sr, (unsigned) (100 + k), gains[k]);
        auto wet = fftConvolve (clap.data(), (int) clap.size(), room.data(), (int) room.size());
        const size_t at = (size_t) (sr * (1.0 + 3.0 * k));
        for (size_t i = 0; i < wet.size() && at + i < rec.size(); ++i) rec[at + i] += wet[i] * 0.25f;
    }

    auto peaks = findImpulses (rec.data(), (int) rec.size(), sr);
    std::printf ("claps detected: %zu\n", peaks.size());
    check (peaks.size() == 4, "detects all 4 claps and no false triggers");

    ClapSettings cs;
    auto r = processImpulseRecording (rec.data(), (int) rec.size(), sr, cs);
    std::printf ("clap IR: ok=%d len=%.2fs RT60=%.2fs SNR=%.1fdB quality=%s warnings=%d\n",
                 r.ok, r.ir.getNumSamples() / sr, r.rt60Seconds, r.snrDb, r.qualityLabel().toRawUTF8(), r.warnings.size());
    for (auto& w : r.warnings) std::printf ("   warn: %s\n", w.toRawUTF8());
    check (r.ok, "clap capture succeeds");
    check (std::abs (r.rt60Seconds - trueRT) < 0.25f, "clap RT60 within 0.25 s of the real room");

    cs.averageClaps = true;
    auto ra = processImpulseRecording (rec.data(), (int) rec.size(), sr, cs);
    std::printf ("averaged: used=%d RT60=%.2f SNR=%.1f\n", ra.impulsesUsed, ra.rt60Seconds, ra.snrDb);
    check (ra.ok && ra.impulsesUsed >= 3, "averaging uses the good claps");

    // Reference clap path
    auto refClap = makeClap (sr, 101, 0.8f);
    std::vector<float> refRec ((size_t) (sr * 1.0), 0.0f);
    for (size_t i = 0; i < refClap.size(); ++i) refRec[(size_t) (sr * 0.3) + i] = refClap[i];
    cs.averageClaps = false; cs.correction = Correction::reference;
    auto rr = processImpulseRecording (rec.data(), (int) rec.size(), sr, cs, refRec.data(), (int) refRec.size());
    std::printf ("reference-corrected: ok=%d RT60=%.2f SNR=%.1f\n", rr.ok, rr.rt60Seconds, rr.snrDb);
    check (rr.ok && std::abs (rr.rt60Seconds - trueRT) < 0.3f, "reference-clap deconvolution keeps the room's decay");

    // ---- Sweep session ----
    auto sweep = makeExpSweep (sr, 5.0f, 20.0f, 20000.0f);
    auto srec = fftConvolve (sweep.data(), (int) sweep.size(), room.data(), (int) room.size());
    srec.resize ((size_t) (sr * 8.0), 0.0f);
    std::vector<float> latency ((size_t) (sr * 0.012), 0.0f);           // 12 ms audio-interface latency
    srec.insert (srec.begin(), latency.begin(), latency.end());
    for (auto& s : srec) s = s * 0.3f + nd (g) * 0.0003f;
    auto rs = processSweepRecording (srec.data(), (int) srec.size(), sweep, sr, 20.0f, 20000.0f);
    std::printf ("sweep IR: ok=%d len=%.2fs RT60=%.2fs SNR=%.1fdB quality=%s\n",
                 rs.ok, rs.ir.getNumSamples() / sr, rs.rt60Seconds, rs.snrDb, rs.qualityLabel().toRawUTF8());
    check (rs.ok && std::abs (rs.rt60Seconds - trueRT) < 0.15f, "sweep RT60 within 0.15 s");

    // Correlation of sweep IR with the true room (first 300 ms)
    {
        const int n = (int) (sr * 0.3);
        double xy = 0, xx = 0, yy = 0;
        for (int i = 0; i < n; ++i) { const double a = rs.ir.getSample (0, i + (int) (sr * 0.001)), b = room[(size_t) i]; xy += a * b; xx += a * a; yy += b * b; }
        const double corr = xy / std::sqrt (xx * yy);
        int pk=0; float m=0; for (int i=0;i<rs.ir.getNumSamples();++i) if (std::abs(rs.ir.getSample(0,i))>m){m=std::abs(rs.ir.getSample(0,i));pk=i;}
        std::printf("sweep ir peak at %d, first samples %.3f %.3f %.3f\n", pk, rs.ir.getSample(0,pk), rs.ir.getSample(0,pk+1), rs.ir.getSample(0,pk+2));
        std::printf ("sweep IR correlation with true room: %.3f\n", corr);
        check (corr > 0.85, "sweep recovers the actual room waveform");
    }

    // ---- Nothing but noise ----
    std::vector<float> quiet ((size_t) (sr * 3.0));
    for (auto& s : quiet) s = nd (g) * 0.001f;
    auto rq = processImpulseRecording (quiet.data(), (int) quiet.size(), sr, ClapSettings());
    check (! rq.ok, "pure noise is rejected with a helpful error");

    // ---- Shaper ----
    ShapeParams sp; sp.decay = 0.5f;
    auto shaped = shapeIR (r.ir, sr, r.rt60Seconds, sp);
    auto shapedMono = shaped; shapedMono.setSize (1, shaped.getNumSamples(), true);
    const float rtHalf = estimateRT60 (shapedMono.getReadPointer (0), shapedMono.getNumSamples(), sr);
    std::printf ("decay 50%%: RT60 %.2f -> %.2f\n", r.rt60Seconds, rtHalf);
    check (shaped.getNumChannels() == 2 && std::abs (rtHalf - r.rt60Seconds * 0.5f) < 0.2f, "decay knob halves RT60, output is stereo");

    sp = {}; sp.size = 1.5f;
    auto bigger = shapeIR (r.ir, sr, r.rt60Seconds, sp);
    check (std::abs (bigger.getNumSamples() - r.ir.getNumSamples() * 1.5) < 4, "size 150% stretches the IR");

    for (auto& p : getSyntheticPresets())
    {
        auto s = makeSyntheticIR (p, sr);
        const float rt = estimateRT60 (s.getReadPointer (0), s.getNumSamples(), sr);
        std::printf ("preset %-18s target %.2f measured %.2f\n", p.name, p.rt60, rt);
    }

    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("roomprint_test.wav");
    check (writeWav (tmp, shaped, sr), "writes 24-bit stereo WAV");
    std::printf ("wav size: %lld bytes\n", (long long) tmp.getSize());

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILURES", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
