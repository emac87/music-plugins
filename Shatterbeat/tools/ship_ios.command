#!/bin/bash
# Shatterbeat iPhone/iPad app (AUv3 inside) -> TestFlight. Log: build-ios-ship/tools/testflight.log
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
cd "$(dirname "$0")/.." || exit 1
J="$HOME/Documents/Claude Workbench/JUCE"
WB="$HOME/Documents/Claude Workbench/scripts/testflight"; source "$WB/asc.env"
OUT=build-ios-ship; mkdir -p "$OUT/tools"; : > "$OUT/tools/testflight.log"; BUILD=$(date +%Y%m%d%H%M)
cmake -S . -B "$OUT" -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 -DSHATTERBEAT_JUCE_DIR="$J" -DEVAN_BUILD="$BUILD" -DEVAN_TEAM_ID="$TEAM_ID" \
  -DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM="$TEAM_ID" -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic -DCMAKE_XCODE_GENERATE_SCHEME=ON > tools/generate.log 2>&1 \
  || { echo "GENERATE FAILED (tools/generate.log)" | tee -a "$OUT/tools/testflight.log"; exit 1; }
SHIP_BUNDLE=com.evanmcintosh.shatterbeat bash "$WB/ship_testflight.sh" "$PWD/$OUT" Shatterbeat_Standalone
osascript -e 'tell application "Terminal" to close (every window whose name contains "ship_ios")' >/dev/null 2>&1 &
exit 0
