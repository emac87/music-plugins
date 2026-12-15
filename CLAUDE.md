# music-plugins — Claude Code instructions

Evan's audio plug-ins, one repo (github.com/emac87/music-plugins). GitHub is the source of truth: pull at the start,
push at the end. Every plug-in is its own independent project: nothing is shared between folders.

| Folder | Plug-in | Brief (status + Next up live there) |
| --- | --- | --- |
| ContourEQ | Contour EQ | https://claude.ai/artifact/6wZwvVXb3mUyL7Vr2aoez2 |
| CaptureRack | Capture Rack (NAM loader) | https://claude.ai/artifact/4RYdjCDgpkZF9atFTssU32 |
| Omnisampler | Omnisampler (Pads + Keys; kept for now, Evan may retire it) | https://claude.ai/artifact/QtJLperuhtXstswvFc8wou |
| OmniPads | Omni Pads (and Omni Pads FX) | same brief as Omnisampler |
| OmniKeys | Omni Keys (and Omni Keys FX) | same brief as Omnisampler |
| Omnidelay | Omnidelay | https://claude.ai/artifact/2eeYNEdXqZSBKQL5RbeGUD |
| Omniverb | Omniverb | https://claude.ai/artifact/Hq36XTLqBnow4gmmNrLbGK |
| Shatterbeat | Shatterbeat | https://claude.ai/artifact/C8sQeYRqoTh7FsxN6WLvtQ |
| Lockstep | Lockstep (AUv3 MIDI generator, XcodeGen) | https://claude.ai/artifact/5sKY1jxy2AJVkL5uLhSNmf |
| DrumBridge | DrumBridge (AUv3 MIDI FX, XcodeGen) | https://claude.ai/artifact/21bMGPxqJU9CucynQiwCFE |
| Roomprint | Roomprint | https://claude.ai/artifact/VonofLQFoes8RxwVbb8L6t |
| Chimera | Chimera (multi-engine synth: Mac AU/VST3/app, Windows, iPhone/iPad AUv3, web) | https://claude.ai/artifact/HoZnGo3Cau4ivJb8cugMRm |
| DoubleTake | DoubleTake (idea only, guitar double-tracker) | https://claude.ai/artifact/V35NiHbLsSp1chtopEVCj3 |
| Murmur | Murmur (audio to MIDI, AU/VST3 + iPhone/iPad AUv3) | https://claude.ai/artifact/JRkafXbYLSbCXH6KMDEexF |
| Omnimaster | Omnimaster (mastering assistant like Logic's, records its output; Mac AU/VST3) | https://claude.ai/artifact/Dq3M4XiuhYfWyCvKXAhfGZ |
| LightfoldLink | Lightfold Link (VST3 + AU; sends a track's sound, MIDI and tempo to the Lightfold projection mapping app) | https://claude.ai/artifact/HWYGiDVG1mmmY7pTHTDXxD (Lightfold's brief) |
| LightfoldPlugin | Lightfold plug-in (all of Lightfold inside a DAW: VST3 + AU, web core in a web view, own projector output window) | https://claude.ai/artifact/HWYGiDVG1mmmY7pTHTDXxD (Lightfold's brief) |
| Overture | Overture (classical MIDI generator: AUv3 MIDI FX + standalone, Mac/iPhone/iPad, XcodeGen) | https://claude.ai/artifact/5PXPXdJhxSo3mygdnHsvJ2 |
| OvertureOrchestra | Overture Orchestra (16-part sampled orchestra set up for Overture's channels 1-9: Mac AU/VST3/app, iPhone/iPad AUv3) | Overture's brief |
| Omnidrive | Omnidrive (App Store name "Omnidrive: Saturation"; multiband saturation/distortion, 60 types, 4 stacked stages per band, LFOs; Mac AU/VST3/app, iPhone/iPad AUv3) | https://claude.ai/artifact/HjsanJETYjDRpFZykbgQSE |
| WebTap | Web Tap (working name; AUv3 instrument with a web browser inside: page audio comes out in the DAW; iPhone/iPad, hand-made Xcode project) | https://claude.ai/artifact/Te6uPRRYnyvrcqx1biMXGG |

Read only the brief of the plug-in being worked on: its outline, "Next up" and the newest Session log rows.
Update it and add a one-line Session log entry at the end of every session.

## Layout
- ContourEQ, CaptureRack, Omnisampler, OmniPads, OmniKeys: each has its own CMakeLists.txt, Source/ (with its own copy of
  PluginLook.h), Resources/ (icon), Tests/, tools/ (ship_ios.sh, build_mac.command) and its own GitHub build
  (.github/workflows/<folder>.yml, runs only when that folder changes). There is no root build and no Shared/ folder any more.
- Omnisampler, OmniPads and OmniKeys started as three copies of the same code (split 2026-11-30). Their Source/ folders differ only
  in the OMNI_SECTION default. **When you change one of them, remind Evan that the other two have the same code and ask whether he
  wants the change there too** (often yes for fixes to loaders, engine or sampling; he may say it's not needed). Same for
  PluginLook.h, which all five have a copy of.
- Omnidelay, Omniverb, Shatterbeat, Roomprint, Murmur, Chimera, Omnimaster, OvertureOrchestra, Omnidrive have their own CMakeLists.txt; Lockstep, DrumBridge and Overture are XcodeGen
  (project.yml). They build on their own from their folder; only Chimera has a GitHub build so far.
- WebTap is a hand-made Xcode project with synced folders (AU/ = the plug-in, App/ = carrier app + test host); see its README.md.
- LightfoldLink has its own CMakeLists.txt, tools/build_mac.command and GitHub build (lightfoldlink.yml). It belongs to the Lightfold project
  (~/Documents/Lightfold, not in this repo); the iPhone/iPad AUv3 of the same name is built there.
- LightfoldPlugin is the whole Lightfold app as a plug-in (own CMakeLists.txt, tools/build_mac.command, GitHub build lightfoldplugin.yml).
  Its web/ folder is a copy of ~/Documents/Lightfold/web: when the web core changes there, copy it here and push.
- Dock launchers: ~/Documents/My Apps/<plug-in>. TestFlight: ~/Documents/Claude Workbench/scripts/testflight.
- JUCE for the standalone folders is a symlink to ~/Documents/Claude Workbench/JUCE (not in git).

## Working with Evan
- Ask before going ahead with changes; he doesn't read code — describe results and show screenshots.
- Back up before a change (<folder>/backups/before_last_change), then ask whether to keep it.
- For plug-ins with an iPhone/iPad version, ask after changes whether to ship to TestFlight.
- Close Terminal windows completely; leave nothing heavy running.
