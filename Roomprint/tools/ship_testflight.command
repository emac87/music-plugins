#!/bin/bash
# Roomprint → TestFlight: generates the iOS Xcode project with CMake, then runs the Workbench ship script.
# Logs: tools/generate.log (CMake) and build-ios/tools/testflight.log (archive + upload)
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
cd "$(dirname "$0")/.." || exit 1
WB="$HOME/Documents/Claude Workbench/scripts/testflight"
source "$WB/asc.env"
mkdir -p tools build-ios/tools; GEN=tools/generate.log; : > "$GEN"; : > build-ios/tools/testflight.log
command -v cmake >/dev/null || brew install cmake >> "$GEN" 2>&1
BUILD=$(date +%Y%m%d%H%M)
echo "Generating Xcode project (build $BUILD)..." | tee -a "$GEN"
cmake -S . -B build-ios -G Xcode \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
  -DROOMPRINT_JUCE_DIR="$HOME/Documents/Claude Workbench/JUCE" \
  -DROOMPRINT_TEAM_ID="$TEAM_ID" -DROOMPRINT_BUILD="$BUILD" \
  -DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM="$TEAM_ID" \
  -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic \
  -DCMAKE_XCODE_GENERATE_SCHEME=ON >> "$GEN" 2>&1
if [ $? -ne 0 ]; then echo "GENERATE FAILED — see tools/generate.log" | tee -a build-ios/tools/testflight.log; exit 1; fi
echo "GENERATED" >> "$GEN"
SHIP_BUNDLE=com.evanmcintosh.roomprint bash "$WB/ship_testflight.sh" "$PWD/build-ios" Roomprint_Standalone
echo "Finished. You can close this window."
