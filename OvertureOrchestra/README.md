# Overture Orchestra

A sampled orchestra made to play Overture (the classical MIDI generator) straight away: one instrument, 16 parts, one per
MIDI channel. Channels 1-9 are set up for Overture's parts:

| Ch | Overture part | Instrument |
| --- | --- | --- |
| 1-3 | Piano melody / accomp / bass | Concert Grand (Salamander Grand Piano V3, 8 velocity layers + release noises) |
| 4 | Strings lead | Violins (Violas below G3) |
| 5 | Strings bass | Cellos with Basses underneath |
| 6 | Brass lead | French Horn (Trumpet from D5 up) |
| 7 | Brass bass | Trombone with Tuba underneath |
| 8 | Woodwinds lead | Flute |
| 9 | Woodwinds bass | Bassoon |
| 10-16 | free | Off (pick any instrument) |

Each channel has instrument, volume, pan, width (seating), hall send, mute/solo and a "Play" test. Plus a built-in demo,
a convolution concert hall (made in code), a safety limiter, CC7/11/64, pitch bend and "Overture defaults".

- Formats: Mac AU + VST3 + Standalone app; iPhone/iPad AUv3 inside the app (samples inside the app).
- Logic: Overture Orchestra as the software instrument, Overture in that track's MIDI FX slot.
- AUM / Loopy Pro: route Overture's MIDI to Overture Orchestra (keep channels).
- Standalone app: every MIDI input is switched on by itself, including Overture's virtual "Overture" port.

## Samples
Made by `Claude Workbench/scripts/overture/prep_samples.py` from the raw downloads in
`Claude Workbench/installers/OvertureOrchestra/raw` (list: `scripts/overture/download_list.tsv`, `download.sh`): trimmed,
16-bit WAV, loops with baked-in crossfades on the sustained instruments, loudness-matched, described in `orchestra.json`.
Played memory-mapped (no big RAM use); a background thread pages samples in ahead of playback.
Mac: `~/Music/Overture Orchestra/Samples`. iOS: `Overture Orchestra.app/Samples`.
Credits: Salamander Grand Piano V3 by Alexander Holm (CC BY 3.0); VSCO 2 Community Edition by Versilian Studios (CC0).

## Build
- Mac: `tools/build_mac.command` (build, copy samples, install, auval). Log `tools/build_mac.log`.
- iPhone/iPad: `tools/ship_ios.sh` (TestFlight, bundle com.evanmcintosh.overtureorchestra).
- Test: `-DBUILD_TESTS=ON -DOO_PLUGIN=OFF`, then `oo_render <Samples> <out>` renders the demo and every instrument and checks levels.
