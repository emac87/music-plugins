# music-plugins — Claude Code instructions

> **FIRST SESSION ONLY — do this before anything else.** Remind Evan in your first reply that the Nov 30 commits
> (6 plug-ins moved in, Murmur, Chimera + its GitHub build, DoubleTake) are waiting, and offer to push them now:
> `git push origin main`. Then check the "Chimera" workflow run publishes the chimera-latest release.
> Once done, delete this note from CLAUDE.md, commit and push.

Evan's audio plug-ins, one repo (github.com/emac87/music-plugins). GitHub is the source of truth: pull at the start,
push at the end. Every push builds the root CMake plug-ins on GitHub Actions (Mac + Windows).

| Folder | Plug-in | Brief (status + Next up live there) |
| --- | --- | --- |
| ContourEQ | Contour EQ | https://claude.ai/artifact/6wZwvVXb3mUyL7Vr2aoez2 |
| CaptureRack | Capture Rack (NAM loader) | https://claude.ai/artifact/4RYdjCDgpkZF9atFTssU32 |
| Omnisampler | Omnisampler, Omni Pads, Omni Keys | https://claude.ai/artifact/QtJLperuhtXstswvFc8wou |
| Omnidelay | Omnidelay | https://claude.ai/artifact/2eeYNEdXqZSBKQL5RbeGUD |
| Omniverb | Omniverb | https://claude.ai/artifact/Hq36XTLqBnow4gmmNrLbGK |
| Shatterbeat | Shatterbeat | https://claude.ai/artifact/C8sQeYRqoTh7FsxN6WLvtQ |
| Lockstep | Lockstep (AUv3 MIDI generator, XcodeGen) | https://claude.ai/artifact/5sKY1jxy2AJVkL5uLhSNmf |
| DrumBridge | DrumBridge (AUv3 MIDI FX, XcodeGen) | https://claude.ai/artifact/21bMGPxqJU9CucynQiwCFE |
| Roomprint | Roomprint | https://claude.ai/artifact/VonofLQFoes8RxwVbb8L6t |
| Chimera | Chimera (multi-engine synth: Mac AU/VST3/app, Windows, iPhone/iPad AUv3, web) | https://claude.ai/artifact/HoZnGo3Cau4ivJb8cugMRm |
| DoubleTake | DoubleTake (idea only, guitar double-tracker) | https://claude.ai/artifact/V35NiHbLsSp1chtopEVCj3 |
| Murmur | Murmur (audio to MIDI, AU/VST3 + iPhone/iPad AUv3) | https://claude.ai/artifact/JRkafXbYLSbCXH6KMDEexF |

Read only the brief of the plug-in being worked on: its outline, "Next up" and the newest Session log rows.
Update it and add a one-line Session log entry at the end of every session.

## Layout
- ContourEQ, CaptureRack, Omnisampler share the root CMakeLists.txt and Shared/ (PluginLook.h).
- Omnidelay, Omniverb, Shatterbeat, Roomprint, Murmur, Chimera have their own CMakeLists.txt; Lockstep and DrumBridge are XcodeGen
  (project.yml). They build on their own from their folder and are not in the root build or CI yet.
- Dock launchers: ~/Documents/My Apps/<plug-in>. TestFlight: ~/Documents/Claude Workbench/scripts/testflight.
- JUCE for the standalone folders is a symlink to ~/Documents/Claude Workbench/JUCE (not in git).

## Working with Evan
- Ask before going ahead with changes; he doesn't read code — describe results and show screenshots.
- Back up before a change (<folder>/backups/before_last_change), then ask whether to keep it.
- For plug-ins with an iPhone/iPad version, ask after changes whether to ship to TestFlight.
- Close Terminal windows completely; leave nothing heavy running.
