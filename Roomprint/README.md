# Roomprint

Capture the sound of any room by clapping your hands, then play any instrument through that room as a reverb.

* **Formats:** Audio Unit (AU), AUv3 and VST3 on Mac, plus a standalone Mac app. On iPhone/iPad: an AUv3 plugin and a standalone app.
* **Capture methods:** hand claps (guided), sine sweep through a speaker (most accurate), or import a recording of a balloon pop / starter pistol / claps.
* **Reverb:** zero-latency convolution with Mix, Pre-delay, Size, Decay, Length, Low/High Cut, Width, Output and Reverse.
* **Export:** 24-bit WAV (stereo or mono) for Space Designer, Hybrid Reverb, ReaVerb or any other IR reverb.
* **Starter rooms:** 7 synthetic rooms (vocal booth up to a stone cathedral) so it makes sound straight away.

![Reverb page](docs/screenshots/desktop_1_reverb.png)

## How the clap trick works (short version)

An impulse response (IR) is a recording of how a space answers one instant, perfectly short sound. A convolution reverb
replays that answer for every sample of your instrument and adds them together, which recreates the instrument "in" the room.

A clap, balloon or starter pistol is a real-world stand-in for that perfect instant sound. Roomprint:

1. finds every clap in your recording,
2. picks the cleanest one (or averages several),
3. removes the clap's own tone, either with a generic EQ or by **deconvolving** with a *reference clap* recorded right at the mic,
4. finds where the tail drops into background noise, subtracts that noise, then trims and fades the end,
5. measures RT60 (the time the reverb takes to fall 60 dB) and a quality score (dB above noise),
6. spreads the mono capture into stereo (shared direct sound, decorrelated tail).

The sine sweep method plays an exponential 20 Hz to 20 kHz sweep and convolves the recording with an inverse filter
(the Farina method). Distortion products land before the real IR and get discarded, and the noise is much lower.

The full plain-language explanation is in the app's **Guide** tab.

## Build on your Mac (M1)

Requirements: Xcode and CMake (`brew install cmake`). JUCE 8 is downloaded automatically, or reused from
`../JUCE` or `~/Documents/Claude Workbench/JUCE` if one is already there.

```bash
cd Roomprint
./scripts/build_mac.sh
```

This builds everything, installs the AU and VST3 into `~/Library/Audio/Plug-Ins`, copies `Roomprint.app` (standalone + AUv3)
to `~/Applications`, opens it once so macOS registers the AUv3, and runs `auval`.
In Logic: Audio FX > Audio Units > Evan McIntosh > Roomprint.

## Build for iPhone / iPad

```bash
./scripts/build_ios.sh YOUR_TEAM_ID
```

This generates an Xcode project and opens it. Pick the **Roomprint_Standalone** scheme and your device, then press Run.
The AUv3 is installed with the app and shows up in AUM, Logic Pro for iPad, GarageBand and Cubasis.
With a free Apple ID the app has to be re-run from Xcode every 7 days.

## Using it

* **Capture tab:** follow the steps. Output is muted while capturing so the mic can't feed back.
  In a DAW, put Roomprint on a track whose input is your mic, with input monitoring on.
* **Reverb tab:** best on an aux/send bus with Mix at 100%.
* **Export IR:** "as you hear it" (with Size/Decay/Length applied) or the original capture.

## Project layout

```
Source/DSP/IRCapture.*    clap detection, deconvolution, sweep maths, noise trimming, RT60
Source/DSP/IRShaper.*     size/decay/length/reverse, mono-to-stereo, synthetic rooms, WAV writing
Source/PluginProcessor.*  convolution engine, parameters, capture buffer, state saving (IR stored in the session)
Source/UI/*               reverb page, capture wizard, guide, widgets
tests/                    maths tests + headless plugin test (renders screenshots)
```

Run the tests on any desktop:

```bash
cmake -S . -B build -DROOMPRINT_BUILD_TESTS=ON && cmake --build build --config Release
./build/RoomprintTests_artefacts/Release/RoomprintTests
./build/RoomprintPluginTests_artefacts/Release/RoomprintPluginTests
```
