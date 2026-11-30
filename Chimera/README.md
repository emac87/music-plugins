# Chimera

Evan's multi-engine synth: analog, wavetable, DX7-style FM (with carts), sampler and pluck; 4 layers, mod matrix, FX,
52 factory presets. Brief: https://claude.ai/artifact/HoZnGo3Cau4ivJb8cugMRm

Builds: Mac AU / VST3 / Standalone, Windows VST3 / Standalone, iPhone/iPad AUv3 (TestFlight), web (web/build.sh).
Started inside ELooper (moved out 2026-11-30); plug-in codes Elpr / Chmr and bundle IDs are unchanged, so
projects and presets made with the old builds still load.

```
cmake -S . -B build-mac -G Xcode -DCHIMERA_JUCE_DIR="$HOME/Documents/Claude Workbench/JUCE"
cmake --build build-mac --config Release
ctest --test-dir build-mac -C Release        # DSP tests
```
iPhone/iPad: tools/ship_chimera_ios.sh (Dock: My Apps/Chimera/Ship Chimera to TestFlight).
