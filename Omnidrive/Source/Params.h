#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Dsp/Types.h"
#include "Dsp/Math.h"

namespace od
{
constexpr int numBands = 6, numStages = 4, numLfos = 4, numFollowers = 2, numEnvs = 2, numMacros = 4, numModSlots = 32, numSteps = 16;

// The order here is the order of the plug-in's parameters. IDs are what sessions save: never rename them.
enum G : int { gInput, gOutput, gMix, gBands, gX1, gX2, gX3, gX4, gX5, gS1, gS2, gS3, gS4, gS5, gChannel, gQuality, gPhase, gAutoGain, gSafety, gDelta, gFreeFb, gBypass, gCount };
enum B : int { bOn, bMute, bSolo, bRouting, bDyn, bFbAmt, bFbFreq, bFiltType, bFiltFreq, bFiltRes, bFiltPost, bBass, bMid, bTreble, bPresence,
               bDrivePan, bLevel, bLevelPan, bWidth, bMix, bCount };
enum S : int { sOn, sType, sDrive, sChar, sBias, sTone, sMix, sLevel, sCount };
enum L : int { lRate, lSync, lShape, lSteps, lGlide, lBalance, lPhase, lTrig, lOneShot, lUni, lCount };
enum F : int { fAttack, fRelease, fSource, fMode, fGain, fCount };
enum N : int { nAttack, nDecay, nSustain, nRelease, nThresh, nSource, nCount };

constexpr int bandSize = bCount + numStages * sCount;
constexpr int bandBase = gCount, lfoBase = bandBase + numBands * bandSize, folBase = lfoBase + numLfos * lCount, envBase = folBase + numFollowers * fCount,
              xyBase = envBase + numEnvs * nCount, macroBase = xyBase + 2, modBase = macroBase + numMacros, numParams = modBase + numModSlots;

constexpr int bandP (int band, int p) { return bandBase + band * bandSize + p; }
constexpr int stageP (int band, int stage, int p) { return bandBase + band * bandSize + bCount + stage * sCount + p; }
constexpr int lfoP (int i, int p) { return lfoBase + i * lCount + p; }
constexpr int folP (int i, int p) { return folBase + i * fCount + p; }
constexpr int envP (int i, int p) { return envBase + i * nCount + p; }

inline float kMaxDrive() { return 48.0f; }
enum class Kind { linear, log, choice, toggle, integer };
struct ParamDef
{
    juce::String id, name;
    Kind kind = Kind::linear;
    float lo = 0, hi = 1, def = 0;
    juce::String unit;
    juce::StringArray choices;
    bool continuous() const { return kind == Kind::linear || kind == Kind::log; }
    float from01 (float x) const { x = clampf (x, 0, 1); return kind == Kind::log ? lo * std::pow (hi / lo, x) : lo + (hi - lo) * x; }
    float to01 (float v) const { v = clampf (v, lo, hi); return kind == Kind::log ? std::log (v / lo) / std::log (hi / lo) : (v - lo) / (hi - lo); }
    juce::String text (float v) const;
};
const std::vector<ParamDef>& paramDefs();
int paramIndex (const juce::String& id);

enum Quality { qOff, q2x, q4x, q8x, q16x };
enum Routing { rSerial, rParallel, rPairs, rMidSide };
enum FiltType { ftOff, ftLp12, ftLp24, ftHp12, ftHp24, ftBand, ftNotch, ftPeak, ftVowel };
enum LfoShape { lsSine, lsTriangle, lsSawUp, lsSawDown, lsSquare, lsRandom, lsSmooth, lsDrift, lsSteps };
enum LfoTrig { ltFree, ltSong, ltAudio, ltMidi };

// Modulation sources, by number (saved in sessions)
enum ModSource { msNone, msLfo1, msLfo2, msLfo3, msLfo4, msFol1, msFol2, msEnv1, msEnv2, msXyX, msXyY, msMacro1, msMacro2, msMacro3, msMacro4,
                 msVelocity, msNote, msModWheel, msPitchBend, msPressure, numModSources };
const juce::StringArray& modSourceNames();
double syncBeats (int choice);   // length of one LFO cycle in beats, 0 = free running
}
