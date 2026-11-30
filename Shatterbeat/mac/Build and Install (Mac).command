#!/bin/bash
# Builds Shatterbeat AU + VST3 + Standalone and installs the plugins for Logic / any DAW.
cd "$(dirname "$0")/.." || exit 1
exec > >(tee mac/build_mac.log) 2>&1
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
if ! command -v cmake >/dev/null; then echo "cmake missing: run  brew install cmake  then try again"; read -n1; exit 1; fi
cmake -S . -B build-mac -G Xcode -DSHATTERBEAT_JUCE_DIR="$HOME/Documents/Claude Workbench/JUCE" || { echo "BUILD_RESULT=FAILED"; exit 1; }
cmake --build build-mac --config Release --target Shatterbeat_AU Shatterbeat_VST3 Shatterbeat_Standalone || { echo "BUILD_RESULT=FAILED"; exit 1; }
A=build-mac/Shatterbeat_artefacts/Release
mkdir -p ~/Library/Audio/Plug-Ins/Components ~/Library/Audio/Plug-Ins/VST3
rm -rf ~/Library/Audio/Plug-Ins/Components/Shatterbeat.component ~/Library/Audio/Plug-Ins/VST3/Shatterbeat.vst3
cp -R "$A/AU/Shatterbeat.component" ~/Library/Audio/Plug-Ins/Components/
cp -R "$A/VST3/Shatterbeat.vst3" ~/Library/Audio/Plug-Ins/VST3/
killall -9 AudioComponentRegistrar 2>/dev/null
sleep 2; auval -v aumf Shbt Evmc > mac/auval.log 2>&1 && echo "AUVAL PASSED" || echo "AUVAL FAILED (mac/auval.log)"
mkdir -p ~/Applications; rm -rf ~/Applications/Shatterbeat.app; cp -R "$A/Standalone/Shatterbeat.app" ~/Applications/
echo "BUILD_RESULT=OK"
echo "Installed. In Logic: Audio FX > Audio Units > Evan > Shatterbeat. To send MIDI to it, pick it in a MIDI track's MIDI input (side-chain/MIDI FX routing)."
osascript -e 'tell application "Terminal" to close (every window whose name contains "Build and Install")' >/dev/null 2>&1 &
