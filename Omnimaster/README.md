# Omnimaster

Automatic mastering assistant (modelled on Logic Pro's Mastering Assistant). Mac AU + VST3, JUCE 8 + CMake.
It listens to the mix for 12 s, sets a corrective EQ, glue compression and loudness, then holds the output on the
Target LUFS (default -13) under a true-peak ceiling (default -1 dBTP). Characters: Clean, Valve, Punch, Transparent.
A Record button writes its output to ~/Music/Omnimaster Recordings.

## Build

    cmake -S . -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j8        # AU and VST3 copy themselves into ~/Library/Audio/Plug-Ins

Offline test (loops a WAV through the plug-in and prints the loudness it reached):

    cmake -S . -B build -DOMNIMASTER_TESTS=ON && cmake --build build --target OmnimasterRender
    build/OmnimasterRender_artefacts/Release/OmnimasterRender in.wav out.wav 60 0
