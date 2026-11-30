#!/bin/bash
# Builds Lockstep (Mac), installs it to /Applications, registers the Audio Unit and runs auval.
# Log for Claude: tools/build.log
cd "$(dirname "$0")/.."
LOG="$PWD/tools/build.log"
WB="$HOME/Documents/Claude Workbench"
: > "$LOG"
say() { echo "$@" | tee -a "$LOG"; }

XG="$(command -v xcodegen)"
if [ -z "$XG" ]; then
  XG="$WB/tools/xcodegen/bin/xcodegen"
  if [ ! -x "$XG" ] && [ -f "$WB/installers/xcodegen.zip" ]; then
    mkdir -p "$WB/tools" && (cd "$WB/tools" && unzip -oq "$WB/installers/xcodegen.zip")
    chmod +x "$XG"; xattr -dr com.apple.quarantine "$WB/tools/xcodegen" 2>/dev/null
  fi
fi
say "== xcodegen: $XG"
"$XG" generate >> "$LOG" 2>&1 || { say "XCODEGEN FAILED"; exit 1; }

say "== building Mac (Release)"
xcodebuild -project Lockstep.xcodeproj -scheme LockstepMac -configuration Release \
  -derivedDataPath build -allowProvisioningUpdates build >> "$LOG" 2>&1
RC=$?
grep -E "error:|BUILD (SUCCEEDED|FAILED)" "$LOG" | tail -40
say "BUILD_EXIT=$RC"
if [ $RC -ne 0 ]; then say "Build failed - tell Claude."; exit 1; fi

say "== installing to /Applications"
APP="build/Build/Products/Release/Lockstep.app"
osascript -e 'tell application "Lockstep" to quit' >/dev/null 2>&1
rm -rf /Applications/Lockstep.app && cp -R "$APP" /Applications/ >> "$LOG" 2>&1 || say "COPY FAILED"
open /Applications/Lockstep.app
sleep 4
pluginkit -a /Applications/Lockstep.app/Contents/PlugIns/LockstepAU.appex >> "$LOG" 2>&1
say "== pluginkit"
pluginkit -mv -p com.apple.AudioUnit-UI 2>&1 | grep -i lockstep | tee -a "$LOG"
say "== auval"
killall -9 AudioComponentRegistrar >/dev/null 2>&1; sleep 3
auval -v aumi lkst LkSt >> "$LOG" 2>&1
AV=$?
tail -5 "$LOG"
say "AUVAL_EXIT=$AV"

say "== iOS simulator build check"
xcodebuild -project Lockstep.xcodeproj -scheme LockstepiOS -configuration Debug \
  -destination 'generic/platform=iOS Simulator' -derivedDataPath build build >> "$LOG" 2>&1
IRC=$?
grep -E "error:" "$LOG" | tail -20
say "IOS_SIM_BUILD_EXIT=$IRC"
say "Done. You can close this window."
osascript -e 'tell application "Terminal" to close (every window whose name contains "build.command")' >/dev/null 2>&1 &
