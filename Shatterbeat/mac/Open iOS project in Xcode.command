#!/bin/bash
# Generates the iPhone/iPad project (AUv3 + standalone app) and opens it in Xcode.
cd "$(dirname "$0")/.." || exit 1
cmake -S . -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
  -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic -DSHATTERBEAT_JUCE_DIR="$HOME/Documents/Claude Workbench/JUCE" -DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM=4YRKXPJ3P5 || { read -n1; exit 1; }
open build-ios/Shatterbeat.xcodeproj
osascript -e 'tell application "Terminal" to close (every window whose name contains "Open iOS project")' >/dev/null 2>&1 &
