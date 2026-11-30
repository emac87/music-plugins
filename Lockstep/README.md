# Lockstep

AUv3 MIDI generator (Mac + iOS). Two instances on the same Link (A–D) share one pattern:
one set to **Drums**, one to **Melody**. Both follow the host's beat position, so they stay locked.

- `Shared/Engine` – generator (styles, groove, melody fitting), event compiler, MIDI file writer, playback kernel, LinkHub
- `Shared/UI` – SwiftUI editor (Mac + iOS)
- `AUCommon` – the AUv3 (`aumi` / `lkst` / `LkSt`), `AUMac` / `AUiOS` – view controllers
- `App` / `AppiOS` – container apps (register the AU, preview both parts)
- Build: `tools/build.command` (xcodegen → xcodebuild → /Applications → auval → iOS sim check), log `tools/build.log`
