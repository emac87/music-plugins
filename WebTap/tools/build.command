#!/bin/bash
# Builds Web Tap for the iPhone/iPad simulator (a compile check). Log for Claude: tools/build.log
cd "$(dirname "$0")/.." || exit 1
LOG="$PWD/tools/build.log"; : > "$LOG"
say() { echo "$@" | tee -a "$LOG"; }
say "== iPhone/iPad (simulator)"
xcodebuild -project WebTap.xcodeproj -scheme WebTap -sdk iphonesimulator -configuration Debug \
  -destination 'generic/platform=iOS Simulator' -derivedDataPath build CODE_SIGNING_ALLOWED=NO build >> "$LOG" 2>&1
say "IOS_EXIT=$?"
grep -E "error:|BUILD (SUCCEEDED|FAILED)" "$LOG" | sort -u | tail -40
say "BUILD_DONE"
nohup bash -c 'sleep 1.5; osascript -e "tell application \"Terminal\" to close (every window whose name contains \"build.command\") saving no"' >/dev/null 2>&1 &
disown
exit 0
