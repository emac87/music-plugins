#pragma once
// Overture Orchestra: the sample library (orchestra.json + 16-bit WAVs), memory-mapped so every instrument is ready
// at once without filling RAM. One Library is shared by every plug-in instance in the process.
#include <juce_core/juce_core.h>
#include <atomic>
#include <memory>
#include <vector>

namespace oo
{
struct Sample
{
    const int16_t* data = nullptr;   // interleaved stereo
    int64_t frames = 0;
    double rate = 44100.0;
    void* mapBase = nullptr;
    size_t mapSize = 0;
    std::atomic<bool> warmed { false };
};

struct Zone
{
    int sample = -1;
    int root = 60, lo = 0, hi = 127, vl = 1, vh = 127;
    float gain = 1.0f;               // linear
    int64_t loopStart = -1, loopEnd = -1;
    int rr = 0, rrn = 1;
};

struct Instrument
{
    juce::String id, name, family;
    float attack = 0.005f, release = 0.3f;
    std::vector<Zone> zones, releaseZones;
};

// The instrument menu. Ids match orchestra.json (made by Claude Workbench/scripts/overture/prep_samples.py).
struct MenuItem { const char* id; const char* name; };
static constexpr MenuItem kMenu[] = {
    { "grand", "Concert Grand Piano" },
    { "strings", "Strings (Violins + Violas)" }, { "violins", "Violins" }, { "violas", "Violas" },
    { "lowstrings", "Low Strings (Cellos + Basses)" }, { "cellos", "Cellos" }, { "basses", "Basses" },
    { "pizz", "Pizzicato Strings" }, { "harp", "Harp" },
    { "brasslead", "Horns + Trumpet (top)" }, { "horn", "French Horn" }, { "trumpet", "Trumpet" },
    { "lowbrass", "Low Brass (Trombone + Tuba)" }, { "trombone", "Trombone" }, { "tuba", "Tuba" },
    { "windslead", "Flute + Clarinet (low)" }, { "flute", "Flute" }, { "oboe", "Oboe" },
    { "clarinet", "Clarinet" }, { "bassoon", "Bassoon" },
};
static constexpr int kMenuSize = (int) (sizeof (kMenu) / sizeof (kMenu[0]));

class Library
{
public:
    static std::shared_ptr<Library> get();     // loads on first use
    ~Library();

    bool ok() const { return loaded; }
    juce::String status() const { return message; }
    juce::File folder() const { return root; }
    juce::String credits;

    // menu index (0-based in kMenu) -> instrument or nullptr
    const Instrument* instrumentForMenu (int menuIndex) const;
    const Sample& sample (int i) const { return *samples[(size_t) i]; }

    // Audio thread: a voice is about to read this sample; the warm-up thread pages it in ahead of the play head.
    void requestWarm (int sampleIndex);

    static juce::File findSamplesFolder();
    explicit Library (const juce::File& folder);   // public for tests

private:
    bool loaded = false;
    juce::String message;
    juce::File root;
    std::vector<std::unique_ptr<Sample>> samples;
    std::vector<Instrument> instruments;
    std::vector<int> menuToInstrument;

    bool mapFile (const juce::File& f, Sample& s);
    class Warmer;
    std::unique_ptr<Warmer> warmer;
};
} // namespace oo
