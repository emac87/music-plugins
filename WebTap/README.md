# Web Tap (working name)

An AUv3 instrument with a web browser inside it. Whatever plays in the browser comes out of the plugin in the DAW.
Brief (status, Next up, session log): https://claude.ai/artifact/Te6uPRRYnyvrcqx1biMXGG

- `AU/` the plugin: `WebTapAudioUnit.swift` (audio out), `WebTapCore.swift` (browser, sound pipe, Page/Broadcast switch),
  `WebTapViewController.swift` (address bar, Page/Broadcast picker, status line), `tap.js` (runs in every page: taps Web Audio, plain
  audio/video files, and Media Source streams such as YouTube by copying the AAC on its way into the player and decoding it with
  WebCodecs), `start.html` (start page with three tests).
- `Broadcast/` the broadcast extension (ReplayKit): passes everything the phone plays to the plugin. `Shared/` is compiled into both
  extensions: `TapRing.c/.h` (page pipe, shared broadcast pipe in the app group `group.com.evanmcintosh.webtap`, switch), `SharedConfig.swift`.
- `App/` the carrier app, which is also a tiny test host: it loads the plugin like a DAW does and shows the level it hears.
- `WebTap.xcodeproj` is hand-made (folders are synced: new files in `AU/` and `App/` are picked up on their own). iPhone + iPad for now.
- Plugin id: type `aumu`, subtype `WbTp`, manufacturer `EvMc`. Bundle ids `com.evanmcintosh.webtap` and `.au`.
- Self-tests (launch argument `-autotest <mode>`, host pulls audio without the speaker): `pipe` sends a ready-made tone through the pipe
  (works in the simulator), `stream` plays the Media Source test (works in the simulator), `-autourl <address>` opens any page instead;
  `tone` and `media` need a real device (the simulator's audio clock did not run on Evan's Mac). Demuxer check: `node` can `require('AU/tap.js')`
  with `global.window={}` and gets `{Demuxer}`.
