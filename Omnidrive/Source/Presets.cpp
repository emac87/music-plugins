#include "Presets.h"

namespace od
{
namespace
{
enum Sync { Free, B16, B8, B4, B2, B1, N2, N2T, N4D, N4, N4T, N8D, N8, N8T, N16D, N16, N16T, N32, N64 };

struct P
{
    Preset p;
    P (const char* n, const char* g, const char* a) { p.name = n; p.group = g; p.about = a; }
    P& set (const juce::String& id, float v) { p.values.push_back ({ id, v }); return *this; }
    P& cross (std::initializer_list<float> f) { set ("bands", (float) f.size() + 1); int i = 1; for (float x : f) set ("x" + juce::String (i++), x); return *this; }
    P& st (int b, int s, int type, float drive, float chr = -1, float mix = 1, float level = 0, float tone = 0, float bias = 0)
    {
        const juce::String q = "b" + juce::String (b) + "_s" + juce::String (s) + "_";
        return set (q + "on", 1).set (q + "type", (float) type).set (q + "drive", drive).set (q + "char", chr < 0 ? typeInfo (type).characterDefault : chr)
              .set (q + "mix", mix).set (q + "level", level).set (q + "tone", tone).set (q + "bias", bias);
    }
    P& clean (int b) { return set ("b" + juce::String (b) + "_s1_on", 0); }
    P& b (int band, const char* id, float v) { return set ("b" + juce::String (band) + "_" + id, v); }
    P& filt (int band, int type, float f, float res, bool post = true) { return b (band, "ftype", (float) type).b (band, "ffreq", f).b (band, "fres", res).b (band, "fpost", post ? 1.0f : 0.0f); }
    P& lfo (int i, int shape, int sync, float glide = 0, int trig = ltSong)
    {
        const juce::String q = "lfo" + juce::String (i) + "_";
        return set (q + "shape", (float) shape).set (q + "sync", (float) sync).set (q + "glide", glide).set (q + "trig", (float) trig);
    }
    P& lfoHz (int i, int shape, float hz, int trig = ltFree) { lfo (i, shape, Free, 0, trig); return set ("lfo" + juce::String (i) + "_rate", hz); }
    P& steps (int i, int sync, std::vector<float> v, float glide = 0.1f)
    {
        lfo (i, lsSteps, sync); set ("lfo" + juce::String (i) + "_steps", (float) v.size());
        p.steps.push_back ({ i - 1, v, glide }); return *this;
    }
    P& mod (int src, const juce::String& dst, float amt) { p.mods.push_back ({ src, dst, amt }); return *this; }
    P& macro (int i, const char* name, float v = 0) { p.macroNames[i - 1] = name; return set ("macro" + juce::String (i), v); }
};

std::vector<Preset> build()
{
    std::vector<Preset> out;
    auto add = [&] (const P& p) { out.push_back (p.p); };

    add (P ("Start Here", "Basics", "One band, one warm tube. Turn up Heat.").st (1, 1, WarmTube, 6).macro (1, "Heat").mod (msMacro1, "b1_s1_drive", 0.6f));

    // ------------------------------------------------------------------ mixing
    const char* M = "Mixing";
    add (P ("Tape Glue", M, "Gentle tape over the whole mix").st (1, 1, WarmTape, 7, 0.4f).b (1, "dyn", 0.06f).macro (1, "Tape").mod (msMacro1, "b1_s1_drive", 0.35f));
    add (P ("Master Warmth", M, "Iron on the lows, tube in the middle, air on top. Try Linear phase.")
        .cross ({ 160, 3500 }).st (1, 1, SubtleIron, 9).st (2, 1, CleanTube, 8).st (3, 1, CleanTube, 5).st (3, 2, Exciter, 8, 0.5f, 0.5f)
        .macro (1, "Amount").mod (msMacro1, "b1_s1_drive", 0.2f).mod (msMacro1, "b2_s1_drive", 0.25f).mod (msMacro1, "b3_s2_drive", 0.3f));
    add (P ("Wide Sides Tape", M, "Mid/Side: clean centre, saturated sides").set ("channel", 1).st (1, 1, WarmTape, 12).b (1, "dpan", 0.8f).b (1, "width", 1.15f));
    add (P ("Console Channel", M, "Desk colour in two stages").st (1, 1, Console, 8).st (1, 2, SubtleIron, 8).macro (1, "Push").mod (msMacro1, "b1_s1_drive", 0.4f));
    add (P ("Mix Sparkle", M, "Only the air band is touched").cross ({ 6000 }).clean (1).st (2, 1, Exciter, 14, 0.5f, 0.7f).b (2, "mix", 0.7f));
    add (P ("Loud and Proud", M, "Four bands clipped a little each, for loudness").cross ({ 120, 900, 5000 })
        .st (1, 1, SmoothClip, 9).st (2, 1, SoftClip, 8).st (3, 1, KneeClip, 8, 0.6f).st (4, 1, SoftClip, 6).macro (1, "Louder")
        .mod (msMacro1, "b1_s1_drive", 0.2f).mod (msMacro1, "b2_s1_drive", 0.2f).mod (msMacro1, "b3_s1_drive", 0.2f).mod (msMacro1, "b4_s1_drive", 0.15f));
    add (P ("Dull to Bright", M, "Harmonics for sounds with no top end").cross ({ 2500 }).clean (1).st (2, 1, HarmMorph, 12, 0.05f, 0.5f).st (2, 2, Exciter, 22, 0.3f));

    // ------------------------------------------------------------------ drums
    const char* D = "Drums";
    add (P ("Drum Bus Punch", D, "Punchy clip with the lows kept tight").cross ({ 140 }).st (1, 1, SmoothClip, 8).st (2, 1, Pentode, 14, 0.6f).b (2, "dyn", 0.2f)
        .macro (1, "Smack").mod (msMacro1, "b2_s1_drive", 0.35f));
    add (P ("Crushed Room", D, "Flattened, pumping room mics").st (1, 1, Crusher, 26, 0.5f).st (1, 2, AmpTweed, 14, 0.5f, 0.6f).b (1, "mix", 0.6f).macro (1, "Parallel").mod (msMacro1, "b1_mix", 0.4f));
    add (P ("808 Growl", D, "Sub stays clean, the upper bass growls").cross ({ 90, 1200 }).clean (1).st (2, 1, AmpBass, 24).st (2, 2, WarmTape, 10).st (3, 1, SoftClip, 12)
        .macro (1, "Growl").mod (msMacro1, "b2_s1_drive", 0.35f).b (2, "level", -0.5f));
    add (P ("Snare Rip", D, "Each hit opens the fuzz").cross ({ 220, 4500 }).clean (1).st (2, 1, Rodent, 12, 0.6f).st (3, 1, NoiseBurn, 16, 0.8f).b (2, "level", -2.5f).b (3, "level", -2)
        .set ("ef1_mode", 1).mod (msFol1, "b2_s1_drive", 0.6f).mod (msFol1, "b3_s1_drive", 0.6f));
    add (P ("Gated Bit Drums", D, "Crushed and gated breakbeat").st (1, 1, Destroy, 20, 0.4f).b (1, "dyn", -0.45f).b (1, "mix", 0.8f));
    add (P ("Hat Grinder", D, "Steps change the sample rate of the top end").cross ({ 5000 }).clean (1).st (2, 1, Downsample, 12)
        .steps (1, B1, { 0, 0.6f, 0.2f, 0.9f, 0, 0.8f, 0.4f, 1, 0, 0.6f, 0.2f, 0.7f, 0.1f, 0.9f, 0.5f, 1 }, 0).mod (msLfo1, "b2_s1_drive", 0.35f));
    add (P ("Kick Click Maker", D, "Adds a beater click to every kick").cross ({ 1500 }).st (1, 1, WarmIron, 10).st (2, 1, HardClip, 24, 0.6f)
        .set ("eg1_attack", 0.5f).set ("eg1_decay", 35).set ("eg1_thresh", -22).b (2, "level", -14).mod (msEnv1, "b2_level", 0.3f));

    // ------------------------------------------------------------------ bass
    const char* Ba = "Bass";
    add (P ("Bass on Small Speakers", Ba, "Harmonics so phones can hear the bass").cross ({ 110, 800 }).clean (1).st (2, 1, EvenHarm, 18, 0.8f).st (2, 2, WarmTube, 10).st (3, 1, SoftClip, 8).b (2, "level", 1.5f));
    add (P ("Bass Amp Stack", Ba, "Amp and clean sub side by side").cross ({ 100 }).st (1, 1, SubtleIron, 8).st (2, 1, GreenDrive, 12, 0.5f).st (2, 2, AmpBass, 18)
        .macro (1, "Grit").mod (msMacro1, "b2_s1_drive", 0.5f));
    add (P ("Reese Shredder", Ba, "Drifting folder with a moving filter").cross ({ 120 }).st (1, 1, SoftClip, 8).st (2, 1, WestFold, 14, 0.2f).st (2, 2, AmpModern, 10, 0.6f)
        .filt (2, ftLp24, 2200, 0.35f).lfo (1, lsSine, B2).lfo (2, lsDrift, N4).mod (msLfo1, "b2_ffreq", 0.18f).mod (msLfo2, "b2_s1_drive", 0.2f).b (2, "width", 1.4f).b (2, "level", -2));
    add (P ("Wobble Machine", Ba, "Synced wobble. Macro 1 makes it angrier.").cross ({ 90 }).st (1, 1, SoftClip, 6).st (2, 1, SineFold, 14, 0.4f).st (2, 2, SoftClip, 14)
        .filt (2, ftLp24, 500, 0.55f).lfo (1, lsSine, N8T).mod (msLfo1, "b2_ffreq", 0.25f).mod (msLfo1, "b2_s1_drive", 0.15f).macro (1, "Anger").mod (msMacro1, "b2_s1_drive", 0.35f).mod (msMacro1, "b2_fres", 0.2f).b (2, "level", -3));
    add (P ("Sub Factory", Ba, "Adds an octave below").st (1, 1, SubOctave, 26).st (1, 2, WarmTape, 6).macro (1, "Sub").mod (msMacro1, "b1_s1_drive", 0.4f));
    add (P ("Talking Bass", Ba, "Vowel filter after a fuzz, steps spell it out").cross ({ 100 }).st (1, 1, SoftClip, 6).st (2, 1, WallFuzz, 16, 0.4f).filt (2, ftVowel, 400, 0.6f)
        .steps (1, B1, { -0.9f, 0.1f, 0.8f, -0.3f, -0.8f, 0.5f, 1, -1 }, 0.5f).mod (msLfo1, "b2_ffreq", 0.45f));

    // ------------------------------------------------------------------ guitar
    const char* Gt = "Guitar";
    add (P ("Tweed Breakup", Gt, "Small combo on the edge").st (1, 1, AmpTweed, 16).macro (1, "Gain").mod (msMacro1, "b1_s1_drive", 0.4f));
    add (P ("British Stack", Gt, "Overdrive pedal into a British head").st (1, 1, GreenDrive, 6, 0.5f).st (1, 2, AmpBritish, 20).b (1, "pres", 1.5f));
    add (P ("Modern Metal", Gt, "Tight high gain with a gate").st (1, 1, GreenDrive, 4, 0.6f).st (1, 2, AmpModern, 26).b (1, "dyn", -0.3f).b (1, "bass", 2));
    add (P ("Singing Lead", Gt, "Long sustain with feedback at the tip").st (1, 1, AmpLead, 24).b (1, "dyn", 0.2f).b (1, "fb", 0.35f).b (1, "fbfreq", 440));
    add (P ("Swedish Chainsaw", Gt, "Everything on ten").st (1, 1, Chainsaw, 26).st (1, 2, AmpBritish, 8));
    add (P ("Wall of Fuzz", Gt, "Wide, thick fuzz").st (1, 1, WallFuzz, 22, 0.4f).st (1, 2, WarmTape, 8).b (1, "width", 1.3f).b (1, "level", -2));
    add (P ("Octave Screamer", Gt, "Octave up fuzz, best high on the neck").st (1, 1, OctaveFuzz, 22).st (1, 2, AmpTweed, 8).b (1, "level", -2));
    add (P ("Velcro Fuzz", Gt, "Rips shut between notes").st (1, 1, GatedFuzz, 24, 0.5f).st (1, 2, AmpBritish, 4, 0.8f));
    add (P ("Two Amps Wide", Gt, "Two different amps at once (Pairs routing)").b (1, "routing", rPairs).st (1, 1, GreenDrive, 6).st (1, 2, AmpBritish, 18).st (1, 3, GermFuzz, 12).st (1, 4, AmpTweed, 14).b (1, "width", 1.2f));

    // ------------------------------------------------------------------ vocals
    const char* V = "Vocals";
    add (P ("Vocal Warmth", V, "Body and air without harshness").cross ({ 250, 5000 }).st (1, 1, CleanTube, 5).st (2, 1, WarmTube, 11, 0.4f).st (3, 1, Exciter, 10, 0.4f, 0.6f).macro (1, "Warmth").mod (msMacro1, "b2_s1_drive", 0.35f));
    add (P ("Vocal in Your Face", V, "Levelled and saturated, up front").st (1, 1, Broadcast, 12).b (1, "dyn", 0.35f).b (1, "pres", 2).b (1, "mix", 0.7f));
    add (P ("Megaphone", V, "Street protest").st (1, 1, AmpBritish, 24, 0.3f).filt (1, ftBand, 1500, 0.15f, false).b (1, "dyn", 0.3f));
    add (P ("Bad Phone Line", V, "Codec with drop-outs").st (1, 1, Codec, 22, 0.35f).macro (1, "Worse").mod (msMacro1, "b1_s1_drive", 0.4f).mod (msMacro1, "b1_s1_char", 0.5f));
    add (P ("Demon Voice", V, "Pitched-down, torn double").b (1, "routing", rParallel).st (1, 1, WarmTube, 10).st (1, 2, Breakdown, 24, 0.5f).st (1, 3, RingBurn, 14, 0.1f, 1, -6).b (1, "bass", 3));
    add (P ("Robot Choir", V, "Tuned feedback turns speech into a chord tone").st (1, 1, SoftClip, 14).b (1, "fb", 0.92f).b (1, "fbfreq", 110).b (1, "mix", 0.75f)
        .steps (1, B2, { -0.5f, -0.5f, 0, 0.35f }, 0.05f).mod (msLfo1, "b1_fbfreq", 0.12f));

    // ------------------------------------------------------------------ keys and synths
    const char* K = "Keys and Synths";
    add (P ("Electric Piano Bark", K, "Harder playing barks more").st (1, 1, WarmTube, 10, 0.6f).mod (msFol1, "b1_s1_drive", 0.35f).mod (msFol1, "b1_s1_char", 0.3f).lfoHz (1, lsSine, 4.5f)
        .mod (msLfo1, "b1_pan", 0.15f).macro (1, "Tremolo").mod (msMacro1, "mod3", 0.2f));
    add (P ("Lo-Fi Keys", K, "Cassette and old tape, gently seasick").st (1, 1, OldTape, 10, 0.5f).st (1, 2, Cassette, 12, 0.5f).macro (1, "Age").mod (msMacro1, "b1_s1_char", 0.45f).mod (msMacro1, "b1_s2_char", 0.5f));
    add (P ("Synth Lead Fold", K, "XY pad: across folds, up opens the filter").st (1, 1, TripleFold, 8, 0.4f).st (1, 2, SoftClip, 8).filt (1, ftLp24, 1800, 0.3f)
        .mod (msXyX, "b1_s1_drive", 0.5f).mod (msXyX, "b1_s1_char", 0.4f).mod (msXyY, "b1_ffreq", 0.35f).set ("xy_x", 0.3f).set ("xy_y", 0.4f));
    add (P ("Pad Shimmer Grit", K, "Harmonics sweep slowly through a pad").cross ({ 700 }).st (1, 1, CleanTape, 8).st (2, 1, HarmMorph, 14, 0.3f, 0.7f).lfo (1, lsTriangle, B8).mod (msLfo1, "b2_s1_char", 0.3f)
        .lfo (2, lsSine, B4).mod (msLfo2, "b2_pan", 0.4f).b (2, "width", 1.5f));
    add (P ("Organ Rotary Grit", K, "Spinning speaker with growl").st (1, 1, WarmTube, 14, 0.5f).st (1, 2, AmpTweed, 8, 0.7f).lfoHz (1, lsSine, 6.2f).mod (msLfo1, "b1_pan", 0.35f).mod (msLfo1, "b1_s1_drive", 0.06f).mod (msLfo1, "b1_s2_tone", 0.2f)
        .macro (1, "Slow down").mod (msMacro1, "lfo1_rate", -0.2f));

    // ------------------------------------------------------------------ movement: what the LFOs can do
    const char* Mo = "Movement";
    add (P ("Rhythm Gate Crunch", Mo, "16-step gate into an amp").st (1, 1, AmpBritish, 20).steps (1, B1, { 1, -1, 1, 1, -1, 1, -1, 1, 1, -1, 1, -1, 1, 1, -1, 1 }, 0.05f).b (1, "level", -24).mod (msLfo1, "b1_level", 0.34f));
    add (P ("Sweeping Bands", Mo, "The crossovers themselves move").cross ({ 300, 2500 }).st (1, 1, WarmTape, 8).st (2, 1, LinearFold, 14, 0.3f).st (3, 1, SoftClip, 8)
        .lfo (1, lsSine, B2).mod (msLfo1, "x1", 0.15f).mod (msLfo1, "x2", 0.15f));
    add (P ("Four Band Chase", Mo, "Each band lights up in turn").cross ({ 200, 900, 4000 })
        .st (1, 1, HeavyIron, 14).st (2, 1, Rodent, 18, 0.6f).st (3, 1, WestFold, 16).st (4, 1, Downsample, 20)
        .b (1, "mix", 0).b (2, "mix", 0).b (3, "mix", 0).b (4, "mix", 0)
        .steps (1, B1, { 1, 0, 0, 0, 1, 0, 0, 0 }, 0.2f).steps (2, B1, { 0, 1, 0, 0, 0, 1, 0, 0 }, 0.2f).steps (3, B1, { 0, 0, 1, 0, 0, 0, 1, 0 }, 0.2f).steps (4, B1, { 0, 0, 0, 1, 0, 0, 0, 1 }, 0.2f)
        .mod (msLfo1, "b1_mix", 1).mod (msLfo2, "b2_mix", 1).mod (msLfo3, "b3_mix", 1).mod (msLfo4, "b4_mix", 1));
    add (P ("Pulse Pump", Mo, "Side-chain style pump on every beat").st (1, 1, WarmTube, 12).lfo (1, lsSawDown, N4).b (1, "level", 2).set ("lfo1_uni", 1).mod (msLfo1, "b1_level", -0.2f));
    add (P ("Random Circuit", Mo, "Sample and hold on everything").st (1, 1, TripleFold, 10).st (1, 2, BitCrush, 20).filt (1, ftBand, 1200, 0.45f).lfo (1, lsRandom, N16, 0.1f).lfo (2, lsRandom, N8, 0.1f)
        .mod (msLfo1, "b1_ffreq", 0.25f).mod (msLfo2, "b1_s2_drive", 0.25f).mod (msLfo1, "b1_s1_char", 0.4f).mod (msLfo2, "b1_pan", 0.35f).b (1, "mix", 0.8f).b (1, "level", 7));
    add (P ("Polyrhythm Fold", Mo, "3 against 4 against 5").cross ({ 600 }).st (1, 1, SineFold, 10).st (2, 1, LinearFold, 12).lfo (1, lsTriangle, N4T).lfo (2, lsTriangle, N4D)
        .mod (msLfo1, "b1_s1_drive", 0.2f).mod (msLfo2, "b2_s1_drive", 0.25f).steps (3, B1, { 1, -0.5f, 0.3f, -1, 0.6f }, 0.3f).mod (msLfo3, "b2_s1_bias", 0.4f));
    add (P ("Hit Triggered Sweep", Mo, "Every hit restarts a filter sweep").st (1, 1, AmpModern, 18, 0.7f).filt (1, ftLp24, 350, 0.45f).lfo (1, lsSawDown, N4, 0, ltAudio).set ("lfo1_oneshot", 1).set ("lfo1_uni", 1).mod (msLfo1, "b1_ffreq", 0.45f));
    add (P ("LFO on an LFO", Mo, "One LFO speeds another up and down").st (1, 1, WarmTube, 16).filt (1, ftLp12, 1500, 0.5f).lfoHz (1, lsSine, 3).lfo (2, lsTriangle, B2).mod (msLfo1, "b1_ffreq", 0.22f).mod (msLfo2, "lfo1_rate", 0.18f));

    // ------------------------------------------------------------------ stacks
    const char* Sk = "Stacks";
    add (P ("Tube into Tape into Iron", Sk, "Three gentle stages in a row").st (1, 1, WarmTube, 8).st (1, 2, WarmTape, 8).st (1, 3, WarmIron, 8)
        .macro (1, "All of it").mod (msMacro1, "b1_s1_drive", 0.25f).mod (msMacro1, "b1_s2_drive", 0.25f).mod (msMacro1, "b1_s3_drive", 0.25f));
    add (P ("Parallel Universe", Sk, "Four distortions side by side").b (1, "routing", rParallel).st (1, 1, WarmTube, 14).st (1, 2, WallFuzz, 18).st (1, 3, WestFold, 16).st (1, 4, Downsample, 22, 0, 1, -4));
    add (P ("Clean Middle, Filthy Sides", Sk, "Mid/Side routing inside one band").b (1, "routing", rMidSide).st (1, 1, CleanTube, 8).st (1, 3, LinearFold, 14).st (1, 4, WarmTape, 10).b (1, "width", 1.2f));
    add (P ("Six Band Surgery", Sk, "A different flavour in every band").cross ({ 90, 300, 1200, 4000, 9000 })
        .st (1, 1, SubtleIron, 10).st (2, 1, WarmTape, 12).st (3, 1, Pentode, 14).st (4, 1, DiodeClip, 14).st (5, 1, OddHarm, 12, 0.3f).st (6, 1, Exciter, 14));

    // ------------------------------------------------------------------ wild
    const char* W = "Wild";
    add (P ("Total Destruction", W, "You asked for it").st (1, 1, WallFuzz, 26).st (1, 2, Destroy, 26, 0.6f).st (1, 3, TornSpeaker, 20).macro (1, "Survivors").mod (msMacro1, "b1_mix", -0.7f).b (1, "level", -2));
    add (P ("Smudged Memory", W, "Smeared grains on old tape").st (1, 1, Smudge, 26, 0.7f).st (1, 2, OldTape, 10, 0.6f).b (1, "mix", 0.75f).b (1, "width", 1.5f).lfo (1, lsDrift, B1).mod (msLfo1, "b1_s1_drive", 0.3f));
    add (P ("Glitch Engine", W, "Stutters that get worse every bar").st (1, 1, Glitch, 10, 0.4f).st (1, 2, BitCrush, 10).lfo (1, lsSawUp, B2).set ("lfo1_uni", 1).mod (msLfo1, "b1_s1_drive", 0.7f).mod (msLfo1, "b1_s2_drive", 0.35f));
    add (P ("Dying Robot", W, "Bits flip while the pitch of the ring falls").st (1, 1, RingBurn, 24, 0.6f).st (1, 2, BitMangle, 14).lfo (1, lsSawDown, B4).mod (msLfo1, "b1_s1_char", 0.4f).lfo (2, lsRandom, N8).mod (msLfo2, "b1_s2_char", 0.5f));
    add (P ("Howling Feedback", W, "Unrestricted loop: play the pitch with the XY pad. Watch your ears.").set ("freefb", 1).set ("safety", 2).st (1, 1, AmpLead, 18).b (1, "fb", 0.35f).b (1, "fbfreq", 110)
        .mod (msXyX, "b1_fbfreq", 0.4f).mod (msXyY, "b1_fb", 0.4f).b (1, "level", -6));
    add (P ("Broken Radio", W, "Sputtering tube drifting between stations").st (1, 1, BrokenTube, 18, 0.7f).st (1, 2, Codec, 12, 0.1f).st (1, 3, NoiseBurn, 14, 0.4f).lfo (1, lsSmooth, N2).mod (msLfo1, "b1_ffreq", 0.2f).filt (1, ftPeak, 1400, 0.4f));
    add (P ("Alien Speech", W, "Phase warp and vowels").st (1, 1, PhaseWarp, 30, 0.6f).st (1, 2, SoftClip, 12).filt (1, ftVowel, 600, 0.7f).lfoHz (1, lsSmooth, 5).mod (msLfo1, "b1_ffreq", 0.45f).lfoHz (2, lsSine, 31).mod (msLfo2, "b1_s1_drive", 0.2f).b (1, "level", 6));
    return out;
}
}
const std::vector<Preset>& factoryPresets() { static const std::vector<Preset> p = build(); return p; }
}
