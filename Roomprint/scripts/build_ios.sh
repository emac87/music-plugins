#!/bin/bash
# Generates and builds the iPhone/iPad version: Standalone app + AUv3 plugin.
# Usage:  ./scripts/build_ios.sh YOUR_TEAM_ID
# Find your Team ID in Xcode > Settings > Accounts (a free Apple ID works; apps then expire after 7 days).
set -euo pipefail
cd "$(dirname "$0")/.."
TEAM="${1:-}"
[ -z "$TEAM" ] && { echo "Usage: $0 YOUR_TEAM_ID   (Xcode > Settings > Accounts > your team)"; exit 1; }
command -v cmake >/dev/null || brew install cmake

cmake -S . -B build-ios -G Xcode \
  -DCMAKE_SYSTEM_NAME=iOS \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
  -DROOMPRINT_TEAM_ID="$TEAM" \
  -DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM="$TEAM" \
  -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic

echo
echo "Opening Xcode. Then:"
echo "  1. Plug in your iPhone/iPad (trust the computer, enable Developer Mode if asked)."
echo "  2. Choose the scheme 'Roomprint_Standalone' and your device at the top."
echo "  3. Press Run. The AUv3 plugin is installed with the app."
echo "  4. In AUM / Logic for iPad / GarageBand / Cubasis, add Roomprint as an effect."
open build-ios/Roomprint.xcodeproj
