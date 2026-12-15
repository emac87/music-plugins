// Headless checks of Omnidrive's sound. Run: OmnidriveTests [folder for WAV files]
#include "../Source/PluginProcessor.h"
#include <chrono>
#include <iostream>
using namespace od;
static int fails = 0, checks = 0;
static void check (bool ok, const juce::String& what) { ++checks; if (! ok) { ++fails; std::cout << "  FAIL  " << what << "\n"; } }
using Buf = juce::AudioBuffer<float>;

struct Head : juce::AudioPlayHead
{
    double bpm = 120, sr = 48000; juce::int64 pos = 0;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setIsPlaying (true); p.setPpqPosition ((double) pos / sr * bpm / 60.0); return p; }
};
static void render (OmnidriveProcessor& p, Buf& b, double sr, int block, Head* head = nullptr)
{
    if (head) { head->sr = sr; head->pos = 0; p.setPlayHead (head); }
    juce::MidiBuffer m;
    for (int i = 0; i < b.getNumSamples(); i += block)
    {
        const int n = juce::jmin (block, b.getNumSamples() - i);
        float* ch[] = { b.getWritePointer (0, i), b.getWritePointer (1, i) };
        Buf s (ch, 2, n); if (head) head->pos = i; p.processBlock (s, m);
    }
    p.setPlayHead (nullptr);
}
static void neutral (OmnidriveProcessor& p, int bands)
{
    p.loadFactory (0);
    for (int i = 0; i < numModSlots; ++i) p.removeMod (i);
    p.setValue (gBands, (float) bands); p.setValue (gSafety, 0);
    for (int b = 0; b < numBands; ++b) p.setValue (stageP (b, 0, sOn), 0);
}
static float rms (const Buf& b, int from = 0) { double e = 0; for (int c = 0; c < 2; ++c) for (int i = from; i < b.getNumSamples(); ++i) e += b.getSample (c, i) * (double) b.getSample (c, i); return (float) std::sqrt (e / (2.0 * (b.getNumSamples() - from))); }
static bool finite (const Buf& b) { for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false; return true; }

// A little beat: kick, snare, hats, bass line and chord
static Buf music (double sr, double secs)
{
    Buf b (2, (int) (sr * secs)); juce::Random r (5);
    double ph = 0, bph = 0, cph[3] {};
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / sr, beat = t * 2, fr = beat - std::floor (beat), e8 = beat * 2 - std::floor (beat * 2);
        const int bi = (int) beat, ei = (int) (beat * 2);
        ph += (45 + 140 * std::exp (-fr * 22)) / sr;
        double v = bi % 2 == 0 ? 0.5 * std::sin (6.28318 * ph) * std::exp (-fr * 5) : 0.28 * (r.nextDouble() * 2 - 1) * std::exp (-fr * 14) + 0.2 * std::sin (6.28318 * 190 * t) * std::exp (-fr * 18);
        const double hat = 0.08 * (r.nextDouble() * 2 - 1) * std::exp (-e8 * 18);
        static const double notes[] = { 55, 55, 82.4, 55, 65.4, 65.4, 49, 73.4 };
        bph += notes[ei % 8] / sr;
        v += 0.16 * (2 * (bph - std::floor (bph)) - 1) * std::exp (-e8 * 1.5);
        double c = 0, cr = 0; static const double ch[] = { 220, 277.2, 329.6 };
        for (int k = 0; k < 3; ++k) { cph[k] += ch[k] / sr; c += 0.035 * std::sin (6.28318 * cph[k]); cr += 0.035 * std::sin (6.28318 * cph[k] * 1.003); }
        b.setSample (0, i, (float) (v + hat + c)); b.setSample (1, i, (float) (v + hat * 0.7 + cr));
    }
    return b;
}

int main (int argc, char** argv)
{
    std::cout << std::unitbuf;
    juce::ScopedJuceInitialiser_GUI init;
    OmnidriveProcessor p;
    p.setPlayConfigDetails (2, 2, 48000, 512);
    p.enableAllBuses(); p.setPlayConfigDetails (2, 2, 48000, 512);
    std::cout << numTypes << " types, " << factoryPresets().size() << " presets, " << numParams << " parameters\n";
    for (int i = 0; i < numParams; ++i) if (p.param (i)->getParameterIndex() != i) { check (false, "parameter order"); break; }

    std::cout << "Splitting is transparent\n";
    for (int bands : { 1, 2, 4, 6 }) for (int slope : { 0, 1, 2 }) for (int phase : { 0, 1 }) for (int q : { 0, 2 })
    {
        neutral (p, bands); for (int i = 0; i < 5; ++i) p.setValue (gS1 + i, (float) slope);
        p.setValue (gPhase, (float) phase); p.setValue (gQuality, (float) q); p.prepareToPlay (48000, 512);
        const int N = 32768, order = 15; Buf b (2, N); b.clear(); b.setSample (0, 4000, 0.5f); b.setSample (1, 4000, 0.5f);
        render (p, b, 48000, 512);
        std::vector<float> f ((size_t) N * 2, 0.0f); std::copy (b.getReadPointer (0), b.getReadPointer (0) + N, f.begin());
        juce::dsp::FFT fft (order); fft.performFrequencyOnlyForwardTransform (f.data());
        float worst = 0; for (int k = (int) (20.0 * N / 48000); k < (int) (18000.0 * N / 48000); ++k) worst = juce::jmax (worst, std::abs (linToDb (f[(size_t) k] * 2)));
        const juce::String n = juce::String (bands) + " bands, slope " + juce::String (slope) + (phase ? ", linear" : ", natural") + ", quality " + juce::String (q);
        check (worst < 0.2f, n + ": response off by " + juce::String (worst, 2) + " dB");
        if (phase == 1) { int pk = 0; for (int i = 0; i < N; ++i) if (std::abs (b.getSample (0, i)) > std::abs (b.getSample (0, pk))) pk = i;
                          check (std::abs (pk - 4000 - p.getLatencySamples()) <= 0, n + ": latency says " + juce::String (p.getLatencySamples()) + ", is " + juce::String (pk - 4000)); }
    }

    std::cout << "Bypass returns the input exactly\n";
    for (int phase : { 0, 1 })
    {
        p.loadFactory (10); p.setValue (gPhase, (float) phase); p.setValue (gQuality, 2); p.setValue (gBypass, 1); p.prepareToPlay (48000, 512);
        auto in = music (48000, 1), out = in; render (p, out, 48000, 333); float d = 0; const int L = p.getLatencySamples();
        for (int i = L; i < out.getNumSamples(); ++i) d = juce::jmax (d, std::abs (out.getSample (0, i) - in.getSample (0, i - L)));
        check (d < 1e-6f, "bypass difference " + juce::String (d)); p.setValue (gBypass, 0);
    }
    p.setValue (gPhase, 0); p.setValue (gQuality, 2);

    std::cout << "Every type, every extreme\n";
    const auto song = music (48000, 2); const float songRms = rms (song);
    juce::String loud;
    for (int t = 0; t < numTypes; ++t)
        for (float drive : { 0.0f, 12.0f, 24.0f, 48.0f }) for (float chr : { -1.0f, 0.0f, 1.0f })
        {
            neutral (p, 1); p.setValue (stageP (0, 0, sOn), 1); p.setValue (stageP (0, 0, sType), (float) t); p.setValue (stageP (0, 0, sDrive), drive);
            p.setValue (stageP (0, 0, sChar), chr < 0 ? typeInfo (t).characterDefault : chr); p.setValue (gQuality, 1); p.prepareToPlay (48000, 512);
            Buf b (2, 72000); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, song, c, 0, 72000);
            b.clear (48000, 24000); render (p, b, 48000, 512);
            const juce::String n = juce::String (typeInfo (t).name) + " drive " + juce::String (drive) + " char " + juce::String (chr);
            check (finite (b), n + " not finite");
            Buf head (b.getArrayOfWritePointers(), 2, 0, 48000), tail (b.getArrayOfWritePointers(), 2, 66000, 6000);
            const float g = linToDb (rms (head) / songRms);
            check (head.getMagnitude (0, 48000) < 8.0f, n + " peak " + juce::String (head.getMagnitude (0, 48000)));
            if (chr < 0) check (std::abs (g) < 7.0f, n + " loudness " + juce::String (g, 1) + " dB");
            if (chr < 0 && drive == 24.0f) loud << typeInfo (t).name << " " << juce::String (g, 1) << "  ";
            check (rms (tail) < 0.002f, n + " not silent afterwards: " + juce::String (linToDb (rms (tail)), 1) + " dB");
        }
    std::cout << "  loudness change at 24 dB drive: " << loud << "\n";
    // types must sound different from each other and from the input
    std::vector<Buf> outs;
    for (int t = 0; t < numTypes; ++t)
    {
        neutral (p, 1); p.setValue (stageP (0, 0, sOn), 1); p.setValue (stageP (0, 0, sType), (float) t); p.setValue (stageP (0, 0, sDrive), 24); p.setValue (stageP (0, 0, sChar), typeInfo (t).characterDefault);
        p.prepareToPlay (48000, 512); Buf b (2, 48000); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, song, c, 0, 48000); render (p, b, 48000, 512); outs.push_back (b);
    }
    for (int a = 0; a < numTypes; ++a) for (int c = a + 1; c < numTypes; ++c)
    {
        double e = 0, r = 0; for (int i = 4000; i < 48000; ++i) { const double d = outs[(size_t) a].getSample (0, i) / songRms - outs[(size_t) c].getSample (0, i) / songRms; e += d * d; r += 1; }
        check (linToDb ((float) std::sqrt (e / r)) > -32.0f, juce::String (typeInfo (a).name) + " and " + typeInfo (c).name + " sound the same");
    }

    std::cout << "Feedback\n";
    for (float drive : { 0.0f, 20.0f, 40.0f })
    {
        neutral (p, 1); p.setValue (stageP (0, 0, sOn), 1); p.setValue (stageP (0, 0, sDrive), drive); p.setValue (bandP (0, bFbAmt), 1); p.setValue (bandP (0, bFbFreq), 220); p.prepareToPlay (48000, 512);
        Buf b (2, 48000 * 3); b.clear(); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, song, c, 0, 24000); render (p, b, 48000, 512);
        Buf tail (b.getArrayOfWritePointers(), 2, 48000 * 3 - 9600, 9600); check (finite (b) && rms (tail) < 0.03f, "normal feedback keeps ringing, drive " + juce::String (drive) + ": " + juce::String (linToDb (rms (tail)), 1));
        p.setValue (gFreeFb, 1); p.prepareToPlay (48000, 512); b.clear(); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, song, c, 0, 24000); render (p, b, 48000, 512);
        check (finite (b) && b.getMagnitude (0, b.getNumSamples()) < 10, "unrestricted feedback explodes"); if (drive > 10) check (rms (Buf (b.getArrayOfWritePointers(), 2, 48000 * 3 - 9600, 9600)) > 0.01f, "unrestricted feedback should howl");
    }
    // the ring is at the right pitch
    {
        neutral (p, 1); p.setValue (gFreeFb, 1); p.setValue (bandP (0, bFbAmt), 0.85f); p.setValue (bandP (0, bFbFreq), 440); p.setValue (gQuality, 2); p.prepareToPlay (48000, 512);
        Buf b (2, 32768); b.clear(); b.setSample (0, 100, 0.9f); b.setSample (1, 100, 0.9f); render (p, b, 48000, 512);
        std::vector<float> f (65536, 0.0f); std::copy (b.getReadPointer (0), b.getReadPointer (0) + 32768, f.begin()); juce::dsp::FFT fft (15); fft.performFrequencyOnlyForwardTransform (f.data());
        int k = 200; for (int i = 200; i < 420; ++i) if (f[(size_t) i] > f[(size_t) k]) k = i; const float hz = (float) k * 48000 / 32768;
        check (std::abs (hz - 440) < 12, "feedback set to 440 Hz rings at " + juce::String (hz));
    }

    std::cout << "Aliasing (5 kHz sine, hard clip, 24 dB)\n";
    float al[5] {};
    for (int q = 0; q < 5; ++q)
    {
        neutral (p, 1); p.setValue (stageP (0, 0, sOn), 1); p.setValue (stageP (0, 0, sType), HardClip); p.setValue (stageP (0, 0, sDrive), 24); p.setValue (gQuality, (float) q); p.prepareToPlay (48000, 512);
        const int N = 32768; const double f0 = 3413.0 * 48000 / N; Buf b (2, N * 2); for (int i = 0; i < N * 2; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.5f * (float) std::sin (6.283185307 * f0 * i / 48000));
        render (p, b, 48000, 512); std::vector<float> f ((size_t) N * 2, 0.0f); std::copy (b.getReadPointer (0) + N, b.getReadPointer (0) + 2 * N, f.begin()); juce::dsp::FFT fft (15); fft.performFrequencyOnlyForwardTransform (f.data());
        double good = 0, bad = 0; for (int i = 40; i < (int) (N * 20000.0 / 48000); ++i) (i % 3413 == 0 ? good : bad) += f[(size_t) i] * (double) f[(size_t) i];
        al[q] = (float) (10 * std::log10 (bad / good)); std::cout << "  quality " << q << ": " << al[q] << " dB\n";
    }
    check (al[2] < al[0] - 15 && al[4] < -50, "oversampling does not reduce aliasing enough");

    std::cout << "Odd sample rates and block sizes\n";
    for (double sr : { 44100.0, 96000.0, 192000.0 }) for (int bs : { 1, 37, 512, 4096 }) for (int phase : { 0, 1 })
    {
        p.loadFactory (50); p.setValue (gPhase, (float) phase); p.prepareToPlay (sr, juce::jmin (bs, 2048)); auto b = music (sr, 0.4); Head h; render (p, b, sr, bs, &h);
        check (finite (b) && rms (b) > 0.01f, "sr " + juce::String (sr) + " block " + juce::String (bs));
    }
    p.setValue (gPhase, 0);
    {   // switch everything while playing
        p.prepareToPlay (48000, 256); juce::Random r (3); juce::MidiBuffer m; bool ok = true; float pk = 0;
        for (int i = 0; i < 1500; ++i)
        {
            if (i % 5 == 0) { const int k = r.nextInt (numParams); if (k != gBypass && k != gSafety) p.param (k)->setValueNotifyingHost (r.nextFloat()); }
            if (i % 100 == 0) p.loadFactory (r.nextInt (p.getNumPrograms()));
            Buf b (2, 256); for (int c = 0; c < 2; ++c) for (int s = 0; s < 256; ++s) b.setSample (c, s, 0.3f * (float) std::sin (0.03 * (i * 256 + s))); p.processBlock (b, m); ok &= finite (b); pk = juce::jmax (pk, b.getMagnitude (0, 256));
        }
        check (ok && pk < 1.3f * 16, "random automation peak " + juce::String (pk));
    }

    for (int i : { (int) gDelta, (int) gBypass, (int) gPhase }) p.setValue (i, 0);
    std::cout << "Presets\n";
    juce::File dir = argc > 1 ? juce::File (juce::String (argv[1])) : juce::File(); if (argc > 1) dir.createDirectory();
    const auto beat = music (48000, 6); const float beatRms = rms (beat);
    for (int i = 0; i < p.getNumPrograms(); ++i)
    {
        const auto& pr = factoryPresets()[(size_t) i];
        for (auto& kv : pr.values) { const int k = paramIndex (kv.first); check (k >= 0, pr.name + ": unknown " + kv.first); if (k >= 0) check (kv.second >= paramDefs()[(size_t) k].lo && kv.second <= paramDefs()[(size_t) k].hi, pr.name + ": out of range " + kv.first); }
        for (auto& mo : pr.mods) { const int k = paramIndex (mo.dst); check (k >= 0 && paramDefs()[(size_t) juce::jmax (0, k)].continuous(), pr.name + ": bad target " + mo.dst); }
        p.loadFactory (i); p.setValue (gQuality, 2); p.prepareToPlay (48000, 512); auto b = beat; Head h;
        const auto t0 = std::chrono::steady_clock::now(); render (p, b, 48000, 512, &h); const double cpu = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 6 * 100;
        const float g = linToDb (rms (b) / beatRms), pk = b.getMagnitude (0, b.getNumSamples());
        double diff = 0; for (int s = 0; s < b.getNumSamples(); ++s) { const double d = b.getSample (0, s) - beat.getSample (0, s); diff += d * d; }
        std::cout << "  " << pr.name.paddedRight (' ', 28) << " level " << juce::String (g, 1).paddedLeft (' ', 5) << " dB  peak " << juce::String (pk, 2) << "  CPU " << juce::String (cpu, 1) << "%\n";
        check (finite (b) && pk < 1.1f, pr.name + " peak " + juce::String (pk)); check (g > -8 && g < 5, pr.name + " level " + juce::String (g, 1));
        for (int m = 0; m < numMacros; ++m) if (pr.macroNames[m].isNotEmpty())
        {
            auto c = beat; p.setValue (macroBase + m, p.value (macroBase + m) > 0.5f ? 0.0f : 1.0f); p.prepareToPlay (48000, 512); render (p, c, 48000, 512, &h); float d = 0; for (int s = 0; s < c.getNumSamples(); ++s) d = juce::jmax (d, std::abs (c.getSample (0, s) - b.getSample (0, s)));
            check (d > 0.01f, pr.name + ": macro does nothing"); check (finite (c), pr.name + " macro"); const float mg = linToDb (rms (c) / beatRms); check (mg > -14 && mg < 6, pr.name + " macro level " + juce::String (mg, 1));
        }
        if (argc > 1) { juce::WavAudioFormat w; auto f = dir.getChildFile (pr.name + ".wav"); f.deleteFile(); std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (new juce::FileOutputStream (f), 48000, 2, 24, {}, 0)); if (wr) wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
    }

    std::cout << "Saving, bands, stages\n";
    {
        p.loadFactory (44); juce::MemoryBlock mb; p.getStateInformation (mb); std::vector<float> v; for (int i = 0; i < numParams; ++i) v.push_back (p.value (i)); std::vector<int> d; for (int i = 0; i < numModSlots; ++i) d.push_back (p.modDest (i));
        const auto nm = p.presetName(); const float st = p.step (0, 3);
        p.loadFactory (3); p.setStateInformation (mb.getData(), (int) mb.getSize()); bool same = true; for (int i = 0; i < numParams; ++i) same &= std::abs (p.value (i) - v[(size_t) i]) < 1e-3f * (paramDefs()[(size_t) i].hi - paramDefs()[(size_t) i].lo + 1); for (int i = 0; i < numModSlots; ++i) same &= p.modDest (i) == d[(size_t) i];
        check (same && p.presetName() == nm && p.step (0, 3) == st, "state does not come back the same");
        p.loadFactory (0); p.setValue (stageP (0, 0, sType), Rodent); const int nb = p.splitBandAt (1000); check (nb == 1 && p.value (gBands) == 2 && p.value (stageP (1, 0, sType)) == Rodent && std::abs (p.value (gX1) - 1000) < 1, "split");
        p.setValue (stageP (1, 0, sType), WarmIron); const int slot = p.addMod (msLfo1, stageP (1, 0, sDrive), 0.5f); p.splitBandAt (200); check (p.value (gBands) == 3 && p.value (stageP (2, 0, sType)) == WarmIron && p.modDest (slot) == stageP (2, 0, sDrive), "split moves the modulation");
        p.removeBand (0); check (p.value (gBands) == 2 && p.value (stageP (1, 0, sType)) == WarmIron && p.modDest (slot) == stageP (1, 0, sDrive) && std::abs (p.value (gX1) - 1000) < 1, "remove band");
        p.swapStages (1, 0, 2); check (p.value (stageP (1, 2, sType)) == WarmIron && p.modDest (slot) == stageP (1, 2, sDrive), "move stage");
        for (int i = 0; i < 40; ++i) { p.randomise(); p.prepareToPlay (48000, 512); Buf b (2, 24000); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, beat, c, 0, 24000); render (p, b, 48000, 512); check (finite (b) && b.getMagnitude (0, 24000) < 1.1f, "dice"); }
    }
    {   // the heaviest thing anybody could build
        neutral (p, 6); for (int b = 0; b < 6; ++b) { for (int s = 0; s < 4; ++s) { p.setValue (stageP (b, s, sOn), 1); p.setValue (stageP (b, s, sType), (float) (s == 0 ? AmpModern : s == 1 ? OldTape : s == 2 ? WarmTube : HarmMorph)); } p.setValue (bandP (b, bFbAmt), 0.3f); p.setValue (bandP (b, bFiltType), ftVowel); }
        for (int q : { 2, 3, 4 }) { p.setValue (gQuality, (float) q); p.prepareToPlay (48000, 512); auto b = beat; const auto t0 = std::chrono::steady_clock::now(); render (p, b, 48000, 512); std::cout << "  24 heavy stages, quality " << q << ": CPU " << std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 6 * 100 << "%\n"; }
    }
    std::cout << checks - fails << " of " << checks << " checks passed\n" << (fails ? "FAILED\n" : "ALL PASSED\n");
    return fails ? 1 : 0;
}
