# Web Tap (working name)

An AUv3 instrument with a web browser inside it. Whatever plays in the browser comes out of the plugin in the DAW.
Brief (status, Next up, session log): https://claude.ai/artifact/Te6uPRRYnyvrcqx1biMXGG

- `AU/` the plugin: `WebTapAudioUnit.swift` (audio out), `WebTapCore.swift` (browser + sound pipe), `WebTapViewController.swift`
  (address bar, status line), `tap.js` (runs in every page, takes its sound before the speaker), `start.html` (start page with tests),
  `TapRing.c/.h` (lock-free pipe to the audio thread).
- `App/` the carrier app, which is also a tiny test host: it loads the plugin like a DAW does and shows the level it hears.
- `WebTap.xcodeproj` is hand-made (folders are synced: new files in `AU/` and `App/` are picked up on their own). iPhone + iPad for now.
- Plugin id: type `aumu`, subtype `WbTp`, manufacturer `EvMc`. Bundle ids `com.evanmcintosh.webtap` and `.au`.
- Self-tests (launch argument `-autotest <mode>`, host pulls audio without the speaker): `pipe` sends a ready-made tone through the pipe
  (works in the simulator), `tone` and `media` play real page audio (need a real device: the simulator's audio clock did not run on Evan's Mac).
