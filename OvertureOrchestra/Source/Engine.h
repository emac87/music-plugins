#pragma once
// Overture Orchestra engine: 16 parts (one per MIDI channel), each playing one instrument from the Library,
// orchestral seating (pan + width), a concert-hall reverb and a safety limiter. No JUCE plug-in classes here,
// so the headless test can use it directly.
#include "Library.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>

namespace oo
{
static constexpr int kParts = 16;
static constexpr int kVoices = 192;

struct PartSettings
{
    int menu = -1;          // index into kMenu, -1 = off
    float volumeDb = 0.0f;
    float pan = 0.0f;       // -1 left .. +1 right
    float width = 1.0f;     // 0 mono .. 1 full stereo
    float reverb = 0.3f;    // send 0..1
    bool mute = false, solo = false;
};

// What each channel plays by default: exactly what Overture sends on channels 1-9.
struct PartDefault { const char* role; const char* inst; float vol, pan, width, reverb; };
static constexpr PartDefault kDefaults[kParts] = {
    { "Piano Melody",   "grand",      0.0f, -0.05f, 1.00f, 0.22f },
    { "Piano Accomp",   "grand",     -4.0f, -0.05f, 1.00f, 0.22f },
    { "Piano Bass",     "grand",     -2.0f, -0.05f, 1.00f, 0.22f },
    { "Strings Lead",   "strings",    0.0f, -0.40f, 0.60f, 0.38f },
    { "Strings Bass",   "lowstrings",-1.0f,  0.35f, 0.60f, 0.38f },
    { "Brass Lead",     "brasslead", -3.0f, -0.20f, 0.50f, 0.45f },
    { "Brass Bass",     "lowbrass",  -4.0f,  0.25f, 0.50f, 0.45f },
    { "Woodwinds Lead", "flute",     -2.0f, -0.10f, 0.40f, 0.35f },
    { "Woodwinds Bass", "bassoon",   -3.0f,  0.12f, 0.40f, 0.35f },
    { "", "", 0, 0, 0.8f, 0.3f }, { "", "", 0, 0, 0.8f, 0.3f }, { "", "", 0, 0, 0.8f, 0.3f },
    { "", "", 0, 0, 0.8f, 0.3f }, { "", "", 0, 0, 0.8f, 0.3f }, { "", "", 0, 0, 0.8f, 0.3f },
    { "", "", 0, 0, 0.8f, 0.3f },
};
int menuIndexOf (const char* id);   // -1 if not found

class Engine
{
public:
    Engine();
    void prepare (double sampleRate, int maxBlock);
    void setPart (int part, const PartSettings& s);
    void setMaster (float volumeDb, float hall) { masterDb = volumeDb; hallLevel = hall; }
    void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi);
    void allNotesOff();

    bool libraryOk() const { return lib && lib->ok(); }
    juce::String libraryStatus() const { return lib ? lib->status() : juce::String ("No library"); }
    juce::String credits() const { return lib ? lib->credits : juce::String(); }

    // UI (any thread)
    void playDemo()        { request.store (1); }
    void stopDemo()        { request.store (-1); }
    void testPart (int p)  { request.store (100 + p); }
    bool demoPlaying() const { return seqActive.load(); }
    float meter (int p) const { return meters[(size_t) p].load(); }
    int voiceCount() const { return activeCount.load(); }
    double demoSeconds() const { return demoLength; }

private:
    struct Voice
    {
        bool active = false, released = false, pedalHeld = false, isRelease = false;
        int part = 0, note = 0;
        const Zone* zone = nullptr;
        const Sample* sample = nullptr;
        double pos = 0, baseInc = 1;
        float gain = 1, env = 0, attackStep = 1, releaseCoef = 0.999f;
        uint64_t started = 0;
    };
    struct Part
    {
        PartSettings set;
        const Instrument* inst = nullptr;
        bool sustain = false;
        float cc7 = 1, cc11 = 1, bend = 1;
        uint32_t rr = 0;
        std::array<uint8_t, 128> vel {};
        std::array<uint64_t, 128> onAt {};
        float gainNow = 0, gainPrev = 0;
        juce::AudioBuffer<float> buf;
        bool used = false;
    };
    struct SeqEvent { double t; uint8_t ch, note, vel; bool on; };

    std::shared_ptr<Library> lib;
    double sr = 48000;
    int maxBlock = 512;
    uint64_t clock = 0;
    std::array<Part, kParts> parts;
    std::array<Voice, kVoices> voices;
    juce::AudioBuffer<float> wet;
    juce::MidiBuffer merged;
    juce::dsp::Convolution hall { juce::dsp::Convolution::NonUniform { 256 } };
    float masterDb = 0, hallLevel = 0.7f, limGain = 1;
    std::array<std::atomic<float>, kParts> meters {};
    std::atomic<int> activeCount { 0 }, request { 0 };
    std::atomic<bool> seqActive { false };
    std::vector<SeqEvent> demo, test;
    const std::vector<SeqEvent>* seq = nullptr;
    size_t seqIndex = 0;
    double seqTime = 0, demoLength = 0;

    void buildDemo();
    void buildTest (int part);
    void handle (const juce::MidiMessage& m);
    void noteOn (int ch, int note, int vel);
    void noteOff (int ch, int note);
    void startVoice (int ch, int note, const Zone& z, float gain, float attack, float release, bool isRelease);
    void render (int start, int num);
    void renderVoice (Voice& v, float* l, float* r, int num);
    static float velGain (int vel);
    juce::AudioBuffer<float> makeHall (double rate) const;
};
} // namespace oo
