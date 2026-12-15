# Omnidrive

Multiband saturation and distortion with stacking and modulation. Audio Unit + VST3 + app on Mac, AUv3 inside an app on iPhone/iPad.

![Mac](docs/screenshots/mac.jpg)

* **60 distortion types** in 12 groups: Tube, Tape, Transformer, Console, Amp, Pedal, Clipper, Wavefolder, Rectifier, Harmonics, Digital, Weird.
* **Up to 6 bands** (12/24/48 dB crossovers, low latency or linear phase), each with solo, mute, mix, level, pan, width, drive pan, dynamics, tuned feedback, tone (bass/mid/treble/presence) and a filter (including Vowel) before or after the stages.
* **4 stages stacked in every band**, in Series, Parallel, Pairs or Mid/Side order.
* **Motion:** 4 LFOs (incl. drawable 16 steps with glide), 2 envelope followers, 2 envelopes, XY pad, 4 macros, MIDI sources; 32 connections. Drag a source onto a knob.
* **Quality** Off to 16x oversampling, auto gain, Left/Right or Mid/Side, Difference (hear only what is added), soft clip or limiter at the end, "Wild feedback" for self-oscillation.
* **60 presets**, Dice (random sound), undo/redo, A/B, your own presets. MIDI learn and the side-chain input are Mac only.
* The app has built-in Drums, Bass, Keys and Guitar loops ("Try it") and a live input.

## Build
* Mac: `tools/build_mac.command` builds, installs and runs auval. JUCE is a symlink `JUCE -> ~/Documents/Claude Workbench/JUCE`.
* iPhone/iPad: `tools/ship_ios.sh` sends it to TestFlight (push to GitHub first, or it stops).
* Tests: `cmake -S . -B build-test -DCMAKE_BUILD_TYPE=Release -DOMNIDRIVE_TESTS=ON`, then run `OmnidriveTests [folder for preset WAVs]` (about 90 s) and `OmnidriveScreens <folder>` (draws every screen, and the icon).

## Rules for changes
* Never rename or renumber parameters, and only add distortion types at the end of the list: saved songs point at them.
* Source map: `Source/Dsp` (the sound), `Engine` (bands, oversampling, modulation), `Presets`, `Panels` and `Widgets` (the screen), `PluginEditor` (the layouts).
