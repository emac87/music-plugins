#!/bin/bash
# Murmur -> TestFlight: builds the iPhone/iPad app (AUv3 inside) and uploads it.
# Logs: tools/generate-ios.log (CMake) and build-ios/tools/testflight.log (archive + upload)
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
cd "$(dirname "$0")/.." || exit 1
WB="$HOME/Documents/Claude Workbench/scripts/testflight"; source "$WB/asc.env"
OUT=build-ios; mkdir -p tools "$OUT/tools"; GEN=tools/generate-ios.log; : > "$GEN"; : > "$OUT/tools/testflight.log"
command -v cmake >/dev/null || brew install cmake >> "$GEN" 2>&1
BUILD=$(date +%Y%m%d%H%M)
echo "Generating the iOS Xcode project for Murmur (build $BUILD)..." | tee -a "$GEN"
cmake -S . -B "$OUT" -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
  -DJUCE_DIR="$HOME/Documents/Claude Workbench/JUCE" \
  -DMURMUR_TEAM_ID="$TEAM_ID" -DMURMUR_BUILD="$BUILD" \
  -DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM="$TEAM_ID" -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic \
  -DCMAKE_XCODE_GENERATE_SCHEME=ON >> "$GEN" 2>&1
if [ $? -ne 0 ]; then echo "GENERATE FAILED — see $GEN" | tee -a "$OUT/tools/testflight.log"; exit 1; fi
echo "GENERATED" >> "$GEN"
SHIP_BUNDLE=com.evanmcintosh.murmur bash "$WB/ship_testflight.sh" "$PWD/$OUT" Murmur_Standalone
