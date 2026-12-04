# Lightfold Link

A pass-through effect (VST3 on Mac and Windows, Audio Unit on Mac) for Lightfold, Evan's projection mapping app.
Put it on a track: the sound goes through unchanged, and the plug-in reports that track's bass, mids, highs and
loudness, the MIDI arriving on the track, and the host's tempo, beat and play state.

Lightfold on the same computer (browser version, Mac app, later Windows) reads it from
`http://127.0.0.1:47801/link` about 30 times a second and shows a **Link** badge while it does. Only this
computer can reach that address. Several instances in one host share it: Lightfold gets the loudest track's
levels and everyone's MIDI. A second host on the same computer can't link at the same time.

- Audio Unit type: music effect (`aumf LfLk Evmc`), so hosts can send it MIDI.
- Build: `tools/build_mac.command` on Evan's Mac (builds, installs, runs auval), or the GitHub build
  (`.github/workflows/lightfoldlink.yml`), which publishes
  `https://github.com/emac87/music-plugins/releases/download/lightfoldlink-latest/LightfoldLink-macos.zip`
  and `LightfoldLink-windows.zip`.
- The iPhone/iPad AUv3 with the same name lives in the Lightfold app project (~/Documents/Lightfold/app/Link), not here.

Project brief (status and Next up): https://claude.ai/artifact/HWYGiDVG1mmmY7pTHTDXxD
