// Offline check: loops a WAV through Omnimaster for N seconds and writes the result.
// Usage: OmnimasterRender in.wav out.wav [seconds] [character 0-3]
#include "../Source/PluginProcessor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) { std::puts ("usage: OmnimasterRender in.wav out.wav [seconds] [character]"); return 1; }
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (argv[1])));
    if (rd == nullptr) { std::puts ("cannot read input"); return 1; }
    const double sr = rd->sampleRate;
    juce::AudioBuffer<float> src (2, (int) rd->lengthInSamples);
    rd->read (&src, 0, (int) rd->lengthInSamples, 0, true, true);
    const double secs = argc > 3 ? std::atof (argv[3]) : 45.0;
    OmnimasterProcessor p;
    if (argc > 4) p.apvts.getParameter ("character")->setValueNotifyingHost (p.apvts.getParameter ("character")->convertTo0to1 ((float) std::atoi (argv[4])));
    p.setPlayConfigDetails (2, 2, sr, 512);
    p.prepareToPlay (sr, 512);
    const int total = (int) (secs * sr);
    juce::AudioBuffer<float> out (2, total), blk (2, 512);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < total; pos += 512)
    {
        const int n = std::min (512, total - pos);
        blk.setSize (2, n, false, false, true);
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) blk.setSample (ch, i, src.getSample (ch, (pos + i) % src.getNumSamples()));
        p.processBlock (blk, midi);
        for (int ch = 0; ch < 2; ++ch) out.copyFrom (ch, pos, blk, ch, 0, n);
    }
    std::printf ("window=%.2f trim=%.2f loss=%.2f\n", p.debugWindow(), p.debugTrim(), p.debugLoss());
    std::printf ("analyzed=%d gain=%.1f dB  shortTerm=%.1f integrated(all)=%.1f truePeak=%.2f\n", (int) p.analyzed.load(), p.loudGainDb.load(),
                 p.outShort.load(), p.outIntegrated.load(), p.outTruePeak.load());
    for (int b = 0; b < om::kBands; ++b) std::printf ("  band %5.0f Hz  measured %+5.1f  correction %+4.1f\n", om::kBandHz[b], p.bandMeasured[(size_t) b].load(), p.bandCorrection[(size_t) b].load());
    { om::LoudnessMeter a, b; a.prepare (sr); b.prepare (sr);
      a.process (src.getReadPointer (0), src.getReadPointer (1), src.getNumSamples());
      b.process (out.getReadPointer (0), out.getReadPointer (1), total);
      std::printf ("meter check: input file I=%.2f  whole output I=%.2f\n", a.integrated, b.integrated); }
    juce::File o (argv[2]); o.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (new juce::FileOutputStream (o));
    auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    w->writeFromAudioSampleBuffer (out, 0, total);
    return 0;
}
