# Overture

Classical MIDI generator: AUv3 MIDI FX + standalone app (Mac, iPhone, iPad). Writes a piece in a style
(Baroque, Classical, Romantic, Film/Epic, Minimalist) and plays each orchestral part on its own MIDI channel / output:
Piano melody, accomp, bass · Strings lead, bass · Brass lead, bass · Woodwinds lead, bass.

- `Shared/Engine` – Model (settings, parts, roles), Composer (form → harmony → themes → orchestration → parts),
  Events (MIDI events + .mid writer), PlaybackKernel (host-synced playback), OvertureEngine
- `Shared/UI` – SwiftUI editor (Mac + iOS + AU), `Shared/Preview` – standalone playback (TimGM6mb GM sounds) + virtual MIDI out
- `AUCommon` – the AUv3 (`aumi` / `ovtr` / `EvOv`), `AUMac` / `AUiOS` – view controllers, `App` / `AppiOS` – standalone apps
- `Tests` – engine tests (iOS simulator scheme OvertureEngineTests)
- Build: `tools/build.command` (xcodegen → xcodebuild → /Applications → auval → iOS sim check), log `tools/build.log`
- Sounds: TimGM6mb.sf2 (GPL, by Tim Brechbill, from MuseScore)
