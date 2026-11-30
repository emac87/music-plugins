#!/bin/bash
# Makes (or refreshes) the Mac Xcode project and opens it.
set -e
cd "$(dirname "$0")/.."
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
[ -e JUCE ] || ln -s "$HOME/Documents/Claude Workbench/JUCE" JUCE
cmake -B build-mac -G Xcode -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
open build-mac/Omniverb.xcodeproj
osascript -e 'tell application "Terminal" to close (every window whose name contains "Open in Xcode")' >/dev/null 2>&1 &
exit 0
