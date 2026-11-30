# Shatterbeat (working name)
Glitch / stutter / riser plugin for Mac (AU, VST3, Standalone) and iPhone/iPad (AUv3 + app).

- `core/` — shared DSP engine (plain C++17): stutter, speed/time envelopes, Beat Breaker slices, gates, colour FX, pedal riser, 8 banks x 16 pads.
- `plugin/Source/` — JUCE wrapper + pad-grid UI.
- `tools/` — headless demo renderer and click test (`sb_render_demos`, `sb_click_test`).
- `mac/` — double-click scripts: build + install on Mac, open the iOS project in Xcode.

Playing it: pads = MIDI notes from C1 (36) up, bank = program change, expression pedal = any MIDI CC
(default 11, press "Learn pedal" and move it). The on-screen pedal strip and the automatable "Pedal" parameter work too.
Pad 16 of bank 1 is the Pedal Riser: it switches itself on as soon as the pedal leaves heel position.
