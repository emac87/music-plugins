#!/bin/bash
# Builds Roomprint for macOS: Audio Unit (AU), AUv3, VST3 and the Standalone app.
# Usage:  ./scripts/build_mac.sh            (from the Roomprint folder)
set -euo pipefail
cd "$(dirname "$0")/.."

command -v xcodebuild >/dev/null || { echo "Install Xcode from the App Store first."; exit 1; }
if ! command -v cmake >/dev/null; then
  if command -v brew >/dev/null; then brew install cmake; else echo "Install CMake (brew install cmake or cmake.org)."; exit 1; fi
fi

cmake -S . -B build-mac -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build-mac --config Release -- -quiet

APP="build-mac/Roomprint_artefacts/Release/Standalone/Roomprint.app"
# The AUv3 lives inside the app; macOS registers it once the app is in Applications and has been opened.
mkdir -p "$HOME/Applications"
rm -rf "$HOME/Applications/Roomprint.app"
cp -R "$APP" "$HOME/Applications/"
open "$HOME/Applications/Roomprint.app"

# Make Logic / GarageBand re-scan Audio Units
killall -9 AudioComponentRegistrar 2>/dev/null || true
sleep 2
echo
echo "Validating the Audio Unit..."
auval -v aufx Rmpt Evmc | tail -3 || true
echo
echo "Done:"
echo "  Standalone + AUv3: ~/Applications/Roomprint.app"
echo "  AU:   ~/Library/Audio/Plug-Ins/Components/Roomprint.component"
echo "  VST3: ~/Library/Audio/Plug-Ins/VST3/Roomprint.vst3"
