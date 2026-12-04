#!/bin/bash
# Build the Lightfold plug-in on this Mac (Apple silicon), install the Audio Unit and the VST3, and run Apple's AU check.
#   Log: tools/build_mac.log     Last line: BUILD_MAC_RESULT=...
# Uses the JUCE copy in Claude Workbench, so JUCE isn't downloaded.
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
cd "$(dirname "$0")/.." || exit 1
ROOT="$PWD"; WB="$HOME/Documents/Claude Workbench"
LOG="$ROOT/tools/build_mac.log"; : > "$LOG"
say () { echo "$@" | tee -a "$LOG"; }
done_ () { say "$1"; nohup bash -c 'sleep 1.5; osascript -e "tell application \"Terminal\" to close (every window whose name contains \"build_mac.command\") saving no"' >/dev/null 2>&1 & disown; exit "$2"; }
fail () { done_ "BUILD_MAC_RESULT=FAILED at: $1" 1; }
bash ../tools/sync.sh; [ $? -eq 2 ] && fail "local changes not on GitHub (tools/sync.log in music-plugins)"
say "== Lightfold plug-in Mac build, $(date) =="
command -v cmake >/dev/null || brew install cmake >> "$LOG" 2>&1
command -v cmake >/dev/null || fail "cmake is missing and Homebrew couldn't install it"
GEN="Unix Makefiles"; command -v ninja >/dev/null && GEN="Ninja"
B="$ROOT/build-mac"
say "Configuring ($GEN)..."
cmake -S . -B "$B" -G "$GEN" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DJUCE_DIR_LOCAL="$WB/JUCE" >> "$LOG" 2>&1 || fail "configure"
say "Building (a few minutes)..."
cmake --build "$B" --config Release -j "$(sysctl -n hw.ncpu)" >> "$LOG" 2>&1 || fail "build"
say "BUILT"
A="$B/LightfoldPlugin_artefacts/Release"; n="Lightfold"
[ -d "$A/AU/$n.component" ] && [ -d "$A/VST3/$n.vst3" ] || fail "a built plug-in is missing"
say "Installing..."
put () { mkdir -p "$2"; rm -rf "$2/$(basename "$1")"; cp -R "$1" "$2/" && codesign --force --deep --sign - "$2/$(basename "$1")" >> "$LOG" 2>&1; }
put "$A/AU/$n.component" "$HOME/Library/Audio/Plug-Ins/Components" || fail "install AU"
put "$A/VST3/$n.vst3" "$HOME/Library/Audio/Plug-Ins/VST3" || fail "install VST3"
killall -9 AudioComponentRegistrar 2>/dev/null
say "INSTALLED"
say "Checking the Audio Unit with auval..."
AUVAL=passed
auval -v aumf Lfld Evmc > "$ROOT/tools/auval_Lfld.log" 2>&1 || AUVAL=failed
say "AUVAL $AUVAL"
# the standalone version of the same plug-in, opened so the editor can be looked at without a DAW
[ -d "$A/Standalone/$n.app" ] && { codesign --force --deep --sign - "$A/Standalone/$n.app" >> "$LOG" 2>&1; open "$A/Standalone/$n.app"; say "OPENED standalone"; }
done_ "BUILD_MAC_RESULT=OK auval=$AUVAL" 0
