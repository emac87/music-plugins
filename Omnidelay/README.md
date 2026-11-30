# Omnidelay

The ultimate delay: 13 delay modes, tempo sync, filters, 2 LFOs, an envelope follower and a 6-slot mod matrix.
Mac (AU, VST3, standalone app) and iPhone/iPad (AUv3 + standalone app). JUCE 8 + CMake.

## Build

- **Mac:** double-click `scripts/Build Mac.command` (needs Xcode + `brew install cmake`). Installs the AU/VST3 and puts the app in ~/Applications.
- **Xcode (Mac):** `scripts/Open in Xcode.command`.
- **iPhone/iPad:** `scripts/Build iOS.command`, then in Xcode choose the `Omnidelay_Standalone` scheme and your device, press Run. The AUv3 comes with the app.
- **Tests (any OS):** `cmake -B build -DOMNIDELAY_TESTS=ON && cmake --build build --target OmnidelayTests && build/OmnidelayTests_artefacts/Release/OmnidelayTests demo_out`

## Modes

| Mode | What it does |
| --- | --- |
| Digital | Clean repeats |
| Tape | Wow, flutter, saturation, age (darker + hiss) |
| Analog | BBD-style: darker on long times, soft clipping, light modulation |
| Ping-Pong | Echoes bounce L to R |
| Dual | Separate L/R times (turn off Link) with cross feed |
| Multi-Tap | Up to 8 taps, swing, decay, pan spread |
| Reverse | Each repeat plays backwards |
| Pitch | Pitch shifter in the loop (+/-24 st); Shimmer sets how much |
| Granular | Grain cloud: size, density, spray, pitched grains |
| Diffused | Echoes smear into an ambient wash |
| Lo-Fi | Bit crush + sample rate reduction, band-limited |
| Filter | Resonant filter in the loop with drive |
| Slapback | Short slap; Width sets a Haas offset on the right |

Everywhere: tempo sync (straight / dotted / triplet, 1/64 to 4 bars) or free time, tap tempo, linked or separate L/R,
glide (tape-style pitch) or crossfade time changes, feedback up to 120% (safe self-oscillation), cross feed, low/high cut,
loop filter (LP/HP/BP/notch) with resonance, tilt EQ, drive, diffusion, ducking, freeze, width, input/output, limiter.

Modulation: 2 LFOs (sine, triangle, saw up/down, square, S&H, drift; free or synced), envelope follower,
6-slot matrix to 15 destinations.

Also: 27 factory presets, user presets (saved to ~/Music/Omnidelay/Presets, or the app's Documents folder on iOS),
A/B compare, echo display with meters, MIDI learn (right-click any knob; Mac/standalone).

## Code map

- `Source/Params.h` - every parameter, choice list, division table
- `Source/DSP/Blocks.h` - delay line, filters, LFO, pitch shifter, reverse reader, grain cloud, diffuser
- `Source/DSP/DelayEngine.*` - the delay engine (all modes)
- `Source/PluginProcessor.*` - host glue, presets, A/B, tap tempo, MIDI learn, state
- `Source/PluginEditor.*` - UI (scales to any size, 960x620 design)
- `Source/Presets.h` - factory presets
- `Tests/RenderTests.cpp` - offline tests + demo WAVs
