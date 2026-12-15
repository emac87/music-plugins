#!/bin/bash
# Build Omnidrive on this Mac (AU, VST3, app), install it, and run Apple's AU validation.
#   Log: tools/build_mac.log     Last line: BUILD_MAC_RESULT=...
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
cd "$(dirname "$0")/.." || exit 1
ROOT="$PWD"; WB="$HOME/Documents/Claude Workbench"
LOG="$ROOT/tools/build_mac.log"; : > "$LOG"
say () { echo "$@" | tee -a "$LOG"; }
fail () { say "BUILD_MAC_RESULT=FAILED at: $1"; exit 1; }
bash ../tools/sync.sh; [ $? -eq 2 ] && say "(warning: music-plugins has local changes; building the files here)"
say "== Omnidrive Mac build, $(date) =="
{ sw_vers; xcodebuild -version; uname -m; } >> "$LOG" 2>&1
command -v cmake >/dev/null || brew install cmake >> "$LOG" 2>&1
command -v cmake >/dev/null || fail "cmake is missing and Homebrew couldn't install it"
GEN="Unix Makefiles"; command -v ninja >/dev/null && GEN="Ninja"
B="$ROOT/build-mac"
say "Configuring ($GEN)..."
cmake -S . -B "$B" -G "$GEN" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DJUCE_DIR="$WB/JUCE" >> "$LOG" 2>&1 || fail "configure"
say "Building (a few minutes)..."
cmake --build "$B" --config Release -j "$(sysctl -n hw.ncpu)" >> "$LOG" 2>&1 || fail "build"
say "BUILT"

say "Packaging..."
A="$B/Omnidrive_artefacts/Release"; n="Omnidrive"; PKG="$B/pkg/$n"; rm -rf "$B/pkg"; mkdir -p "$PKG"
cp -R "$A/AU/$n.component" "$A/VST3/$n.vst3" "$A/Standalone/$n.app" "$PKG/" >> "$LOG" 2>&1 || fail "packaging (a built plug-in is missing)"
for b in "$PKG"/*.component "$PKG"/*.vst3 "$PKG"/*.app; do codesign --force --deep --sign - "$b" >> "$LOG" 2>&1; done
mkdir -p "$WB/installers/plugins"; ZIP="$WB/installers/plugins/Omnidrive-macos.zip"
[ -f "$ZIP" ] && mv -f "$ZIP" "$WB/installers/plugins/Omnidrive-macos.previous.zip"
(cd "$B/pkg" && ditto -c -k --keepParent "$n" "$ZIP") >> "$LOG" 2>&1 || fail "zip"

say "Installing..."
bash "$WB/scripts/plugins/install_plugin.sh" "Omnidrive" >> "$LOG" 2>&1 || fail "install"
say "INSTALLED"

say "Validating the Audio Unit with auval (a minute)..."
if auval -v aufx Omdr Evmc > "$ROOT/tools/auval_Omdr.log" 2>&1; then say "AUVAL PASSED"; A2=passed; else say "AUVAL FAILED (tools/auval_Omdr.log)"; A2=failed; fi
say "BUILD_MAC_RESULT=OK auval=$A2"
osascript -e 'tell application "Terminal" to close (every window whose name contains "build_mac")' >/dev/null 2>&1 &
exit 0
