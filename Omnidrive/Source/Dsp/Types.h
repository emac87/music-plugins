#pragma once
namespace od
{
// Order is saved in sessions and presets: only ever add at the end.
enum Type : int
{
    CleanTube, WarmTube, Pentode, BrokenTube,
    CleanTape, WarmTape, OldTape, Cassette,
    SubtleIron, WarmIron, HeavyIron,
    Console, Transistor, Broadcast, ClassB,
    AmpTweed, AmpBritish, AmpModern, AmpLead, AmpBass,
    GreenDrive, Rodent, WallFuzz, GermFuzz, OctaveFuzz, GatedFuzz, Chainsaw,
    SoftClip, SmoothClip, ArcClip, HardClip, KneeClip, DiodeClip,
    SineFold, LinearFold, WestFold, TripleFold, Wrap,
    HalfRect, FullRect, CrunchRect,
    EvenHarm, OddHarm, HarmMorph, Exciter,
    BitCrush, Downsample, Destroy, BitMangle, Codec, Glitch,
    Smudge, Breakdown, RingBurn, PhaseWarp, SlewRate, TornSpeaker, SubOctave, Crusher, NoiseBurn,
    numTypes
};

struct TypeInfo
{
    const char* name;
    const char* group;
    const char* character;    // what the Character knob does for this type
    float characterDefault;
    bool gainDriven;          // true: Drive pushes the signal into the shaper; false: Drive is the amount of the effect
    const char* about;
};
const TypeInfo& typeInfo (int type);
}
