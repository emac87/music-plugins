#!/bin/bash
# Makes (or refreshes) the Mac Xcode project and opens it.
set -e
cd "$(dirname "$0")/.."
[ -d JUCE ] || git clone --depth 1 --branch 8.0.4 https://github.com/juce-framework/JUCE.git JUCE
cmake -B build-mac -G Xcode -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
open build-mac/Omnidelay.xcodeproj
osascript -e 'tell application "Terminal" to close (every window whose name contains "Open in Xcode")' >/dev/null 2>&1 &
exit 0
