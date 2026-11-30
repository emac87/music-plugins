# Omniverb

Evan's ultimate reverb: 18 reverb types in two slots (A, or A > B in series, or A + B in parallel),
for Mac (AU, VST3, standalone) and iPhone/iPad (AUv3 + app). JUCE 8 + CMake.

**Reverb types:** Room, Chamber, Hall, Cathedral, Ambience, Early Reflections, Plate (Dattorro), Spring,
Vintage 12-bit, Nonlinear 80s, Gated, Reverse, Shimmer, Bloom, Cloud (granular), Infinite, Lo-Fi Tape,
Convolution (load any WAV/AIFF/FLAC IR, e.g. Roomprint captures; built-in room IR if none).

**Per slot:** pre-delay (ms or synced), size, decay, damping, diffusion, early/late, mod depth/rate,
CHARACTER (changes per type: walls, drip, grit, swell...), level.
**Global:** routing, A/B blend, mix, width, in/out; pre + post EQ (low/high cut, bass, treble);
ducking, gate + hold, saturation, shimmer pitch, FREEZE; 2 LFOs, envelope, 6-slot mod matrix;
34 factory presets, user presets, A/B memories, MIDI learn (right-click a knob; Mac/standalone).

## Build
- Mac: double-click `scripts/Build Mac.command` (installs AU/VST3, runs auval, app to ~/Applications).
- iPhone/iPad: `scripts/Build iOS.command` opens Xcode; pick Omniverb_Standalone and your device.
- TestFlight: `tools/ship_ios.command` (uses Claude Workbench/scripts/testflight).
- Tests (any OS): `cmake -B build -DOMNIVERB_TESTS=ON && cmake --build build --target OmniverbTests`,
  then run OmniverbTests `<out folder>` (impulse responses, presets, freeze, switching, state, ui.png).

## Code map
- `Source/Params.h` parameter list (slot params are "a…"/"b…")
- `Source/DSP/Algos.h` FDN, early reflections, plate, spring, tap cloud, bloom chain
- `Source/DSP/ReverbSlot.*` one slot: pre-delay, algorithm per type, convolution, crossfade on type change
- `Source/DSP/ReverbEngine.*` routing, EQ, saturation, gate, ducking, width, mix, LFOs/mod matrix
- `Source/PluginProcessor.*` presets, A/B, MIDI learn, IR loading/building
- `Source/PluginEditor.*` UI (1000x660 design, scales)

AU codes: Evmc / Omvb, aufx. Bundle id com.evanmcintosh.omniverb. IRs: ~/Music/Omniverb/Impulses (Mac), Documents/Impulses (iOS).
