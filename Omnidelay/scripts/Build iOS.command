#!/bin/bash
# Makes the iPhone/iPad Xcode project (AUv3 + standalone app) and opens it.
# In Xcode: pick the "Omnidelay_Standalone" scheme, choose your iPhone/iPad, press Run.
# The AUv3 is embedded in the app, so hosts like GarageBand, AUM and Logic for iPad see it.
set -e
cd "$(dirname "$0")/.."
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

[ -e JUCE ] || ln -s "$HOME/Documents/Claude Workbench/JUCE" JUCE

TEAM_FILE="$HOME/Documents/Claude Workbench/apple_team_id.txt"
TEAM="${TEAM:-$(cat "$TEAM_FILE" 2>/dev/null || true)}"
if [ -z "$TEAM" ]; then
  read -p "Apple Developer Team ID (10 characters, from developer.apple.com > Membership): " TEAM
  mkdir -p "$(dirname "$TEAM_FILE")" && echo "$TEAM" > "$TEAM_FILE"
fi

cmake -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
  -DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM="$TEAM" \
  -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic
open build-ios/Omnidelay.xcodeproj
osascript -e 'tell application "Terminal" to close (every window whose name contains "Build iOS")' >/dev/null 2>&1 &
exit 0
