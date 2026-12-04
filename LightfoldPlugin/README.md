# Lightfold (plug-in)

All of Lightfold, Evan's projection mapping app, inside a DAW: VST3 on Windows and Mac, Audio Unit on Mac.
Put it on a track. The plug-in window is the Lightfold editor; **Open output window** puts the picture on a
second display (full screen) or in a window you can drag to the projector. The sound passes through unchanged,
and the track's bass, mids, highs, loudness, MIDI and the host's tempo and beat drive the visuals. The project
is saved with the DAW session.

How it is built: `web/` is a copy of Lightfold's web core (the same files as ~/Documents/Lightfold/web). It is
compiled into the plug-in and shown in two web views (WebView2 on Windows, WKWebView on Mac): the editor and the
output. The editor is in charge and sends the project to the output about ten times a second.

Limits of this first version:
- Cue lists, scene fades and MIDI-linked knobs run in the editor page, so they pause while the plug-in window is
  closed. The output keeps showing the last look and still reacts to sound and MIDI.
- Videos and pictures are kept by the web view on that computer, not inside the DAW session.
- Windows needs the WebView2 Runtime (part of Windows 11, and on most Windows 10 PCs).
- On Mac the plug-in can't use the camera. Screen capture is not shown on the output window.
- When Lightfold's web core changes, copy it into `web/` here and push.

Build: `tools/build_mac.command` on Evan's Mac, or the GitHub build (`.github/workflows/lightfoldplugin.yml`):
`https://github.com/emac87/music-plugins/releases/download/lightfold-latest/LightfoldPlugin-windows.zip` and
`LightfoldPlugin-macos.zip`. Audio Unit: `aumf Lfld Evmc`.

Project brief (status and Next up): https://claude.ai/artifact/HWYGiDVG1mmmY7pTHTDXxD
