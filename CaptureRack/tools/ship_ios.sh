#!/bin/bash
# Build Capture Rack's iPad/iPhone app (AUv3 inside) and send it to TestFlight.
# Logs: tools/generate.log (CMake) and build-ios/tools/testflight.log (archive + upload)
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
cd "$(dirname "$0")/.." || exit 1
# Match GitHub first; stop if the repo has changes that aren't on GitHub (see ../tools/sync.sh).
bash ../tools/sync.sh; [ $? -eq 2 ] && { echo "STOPPED: local changes not on GitHub (tools/sync.log in music-plugins)" | tee -a tools/ship_stopped.log; exit 2; }
WB="$HOME/Documents/Claude Workbench/scripts/testflight"; source "$WB/asc.env"
OUT="build-ios"; mkdir -p tools "$OUT/tools"; GEN="tools/generate.log"; : > "$GEN"; : > "$OUT/tools/testflight.log"
command -v cmake >/dev/null || brew install cmake >> "$GEN" 2>&1
BUILD=$(date +%Y%m%d%H%M)
echo "Generating the iOS Xcode project for Capture Rack (build $BUILD)..." | tee -a "$GEN"
cmake -S . -B "$OUT" -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
  -DJUCE_DIR_LOCAL="$HOME/Documents/Claude Workbench/JUCE" \
  -DEVAN_TEAM_ID="$TEAM_ID" -DEVAN_BUILD="$BUILD" \
  -DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM="$TEAM_ID" -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic \
  -DCMAKE_XCODE_GENERATE_SCHEME=ON >> "$GEN" 2>&1
if [ $? -ne 0 ]; then echo "GENERATE FAILED - see CaptureRack/$GEN" | tee -a "$OUT/tools/testflight.log"; exit 1; fi
echo "GENERATED" >> "$GEN"
SHIP_BUNDLE="com.evanmcintosh.capturerack" bash "$WB/ship_testflight.sh" "$PWD/$OUT" "CaptureRack_Standalone"
