// Shatterbeat — shared glitch/stutter DSP core (Mac AU/VST3/Standalone + iOS AUv3).
// Plain C++17, no framework dependency, real-time safe after prepare().
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace sb {

// ---------------------------------------------------------------- presets
enum class TriggerMode : uint8_t { Momentary, Latch, Toggle };
enum class TimeMode    : uint8_t { None, Stutter, TimeEnvelope, SliceShuffle, Riser };
enum class Capture     : uint8_t { Live, Past };   // stutter: repeat the slice that starts now, or the one just played
enum class FilterType  : uint8_t { Off, LowPass, HighPass, BandPass };
enum class MacroSource : uint8_t { None, Pedal, AutoRamp };

// Grid values in beats (quarter notes). 0 = no quantize.
namespace grid {
    constexpr double off = 0.0, n32 = 0.125, n16 = 0.25, n8 = 0.5, beat = 1.0, bar = 4.0;
}

struct EnvPoint { float t; float v; };   // t in 0..1 of envelope length, v in envelope units

struct StutterParams {
    double  division     = 0.25;   // repeat length in beats (0.25 = 1/16)
    Capture capture      = Capture::Live;
    float   repeatDecay  = 1.0f;   // gain multiplier per repeat (1 = none)
    float   pitchStep    = 0.0f;   // semitones added per repeat
    float   rateStart    = 1.0f;   // playback speed at trigger
    float   rateEnd      = 1.0f;   // playback speed after rampBeats
    double  rampBeats    = 0.0;    // 0 = no speed ramp
    float   rampCurve    = 1.0f;   // >1 slow start, <1 fast start
    bool    reverseAlternate = false;
    float   gate         = 1.0f;   // audible portion of each repeat (0..1)
    float   filterStepOct = 0.0f;  // filter cutoff change per repeat in octaves
};

struct TimeEnvParams {             // Gross Beat style: delay (in beats) vs position in the loop
    double lengthBeats = 1.0;
    std::vector<EnvPoint> points { {0.f, 0.f}, {1.f, 0.f} };  // v = delay in beats (>= 0)
    bool   loop = true;            // false = play once
    bool   muteAfter = false;      // when not looping: silence after the end (tape stop)
};

struct SliceStep { int8_t source; bool reverse; bool mute; };
struct SliceParams {               // Beat Breaker style
    double lengthBeats = 4.0;      // one bar
    int    slices      = 8;
    std::vector<SliceStep> pattern; // size == slices; empty = identity
    bool   randomise   = false;    // new random pattern every loop
    uint32_t seed      = 1;
};

struct RiserParams {               // stutter + speed ramp on one control (expression pedal)
    double divisionStart = 0.25;   // beats at heel
    double divisionEnd   = 1.0 / 32.0; // beats at toe
    bool   stepped       = true;   // snap division to 1/4,1/8,1/16... (and triplets if allowed)
    float  rateStart     = 1.0f;
    float  rateEnd       = 3.0f;   // playback speed at toe (3x ≈ +19 st)
    float  cutoffStartHz = 20000.f;
    float  cutoffEndHz   = 20000.f;
    FilterType filter    = FilterType::Off;
    float  amountCurve   = 1.0f;   // pedal response curve
    float  engageThreshold = 0.02f;
    double autoRampBeats = 4.0;    // used when MacroSource::AutoRamp (pad-triggered build-up)
};

struct GateParams {                // volume envelope
    bool   enabled     = false;
    double lengthBeats = 1.0;
    std::vector<EnvPoint> points { {0.f, 1.f}, {1.f, 1.f} };  // v = gain 0..1
    float  depth       = 1.0f;
};

struct ColourParams {
    float bits        = 0.f;       // 0 = off, else 1..16
    int   downsample  = 1;         // sample-and-hold factor
    FilterType filter = FilterType::Off;
    float cutoffHz    = 20000.f;
    float resonance   = 0.2f;      // 0..1
    float ringHz      = 0.f;       // 0 = off
    float ringMix     = 0.f;
};

struct Preset {
    std::string  name = "Init";
    TriggerMode  trigger = TriggerMode::Momentary;
    double       quantize = grid::n16;   // trigger snap (beats)
    bool         quantizeRelease = false;
    TimeMode     time = TimeMode::Stutter;
    MacroSource  macro = MacroSource::None;
    StutterParams stutter;
    TimeEnvParams timeEnv;
    SliceParams   slice;
    RiserParams   riser;
    GateParams    gate;
    ColourParams  colour;
    float         wet = 1.0f;
    float         outGain = 1.0f;
};

// ---------------------------------------------------------------- transport
struct Transport {
    double bpm = 120.0;
    double ppq = 0.0;          // position in beats at the first sample of the block
    bool   playing = true;
    bool   hostProvidesPpq = false; // false => engine runs its own clock
};

// ---------------------------------------------------------------- engine
class Voice;

class Engine {
public:
    static constexpr int kPads = 16;
    static constexpr int kBanks = 8;
    static constexpr int kVoices = 4;           // effects active at the same time (series)
    static constexpr double kHistorySeconds = 10.0;

    Engine();
    ~Engine();

    void prepare(double sampleRate, int maxBlock);
    void reset();

    // Pads: bank-local index 0..15. Thread note: call from the audio thread (e.g. from MIDI in processBlock)
    // or through a lock-free queue in the wrapper.
    void padDown(int pad);
    void padUp(int pad);
    void releaseAll();
    bool isPadActive(int pad) const;          // in the current bank

    void setBank(int bank);
    int  bank() const { return bank_; }
    Preset&       preset(int bank, int pad)       { return presets_[(size_t)bank][(size_t)pad]; }
    const Preset& preset(int bank, int pad) const { return presets_[(size_t)bank][(size_t)pad]; }

    // Expression pedal 0..1 (smoothed internally). Drives every active preset whose macro == Pedal,
    // and auto-engages the pedal pad (if set) when it leaves heel position.
    void setPedal(float v01);
    void setPedalPad(int bank, int pad) { pedalId_ = (pad < 0 || bank < 0) ? -1 : bank * kPads + pad; }   // pad -1 = none
    int  pedalPadId() const { return pedalId_; }   // bank*16+pad

    void setMix(float wet) { globalWet_ = wet; }

    // Stereo in-place processing.
    void process(float* left, float* right, int numSamples, const Transport& t);

    // UI helpers
    double currentPpq() const { return ppq_; }
    float  pedalSmoothed() const { return pedalSmooth_; }

private:
    struct Pending { int id; bool on; double at; };   // at = target ppq (-1 = immediately)
    void request(int id, bool on, double q);
    void activate(int id, long long absSample);
    void deactivate(int id);
    Voice* findVoice(int id);
    const Preset& presetById(int id) const { return presets_[(size_t)(id / kPads)][(size_t)(id % kPads)]; }
    double nextGrid(double q) const;
    long long abs_ = 0;                 // absolute sample counter
    std::vector<float> pedalBuf_;

    double sr_ = 48000.0;
    int maxBlock_ = 512;
    std::array<std::array<Preset, kPads>, kBanks> presets_;
    std::vector<Voice*> voices_;
    int bank_ = 0;
    // ids are bank*kPads+pad so pads in different banks never collide
    std::array<bool, kPads * kBanks> held_ {};
    std::array<bool, kPads * kBanks> active_ {};
    std::vector<Pending> pending_;       // quantized trigger requests (reserved, no RT alloc)
    double ppq_ = 0.0;
    float pedalTarget_ = 0.f, pedalSmooth_ = 0.f;
    int   pedalId_ = -1;
    bool  pedalEngaged_ = false;
    float globalWet_ = 1.f;
    double lastBpm_ = 120.0;
    std::vector<float> dryL_, dryR_;
};

// Factory content
void loadFactoryPresets(Engine& e);
std::vector<std::string> factoryPresetNames();

} // namespace sb
