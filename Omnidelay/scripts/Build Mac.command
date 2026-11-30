#!/bin/bash
# Builds Omnidelay for Mac (AU + VST3 + Standalone) and installs the plugins.
# Double-click in Finder. Needs Xcode and CMake (brew install cmake).
set -e
cd "$(dirname "$0")/.."
exec > >(tee scripts/build_mac.log) 2>&1
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

[ -e JUCE ] || ln -s "$HOME/Documents/Claude Workbench/JUCE" JUCE

cmake -B build-mac -G Xcode -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
cmake --build build-mac --config Release --target Omnidelay_AU Omnidelay_VST3 Omnidelay_Standalone

# Plugins are copied to ~/Library/Audio/Plug-Ins by the build. Refresh the AU cache and validate.
killall -9 AudioComponentRegistrar 2>/dev/null || true
auval -v aumf Omdl Evmc > scripts/auval.log 2>&1 && echo "AUVAL PASSED" || echo "AUVAL FAILED (scripts/auval.log)"

mkdir -p ~/Applications
rm -rf ~/Applications/Omnidelay.app
cp -R build-mac/Omnidelay_artefacts/Release/Standalone/Omnidelay.app ~/Applications/
echo "BUILD_RESULT=OK"; echo "Done. Omnidelay is in Logic under Audio Units > Evan, and the app is in ~/Applications."
osascript -e 'tell application "Terminal" to close (every window whose name contains "Build Mac")' >/dev/null 2>&1 &
exit 0
