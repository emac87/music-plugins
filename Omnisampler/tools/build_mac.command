#!/bin/bash
# Build Omnisampler on this Mac (Apple silicon only), run its tests, package it like the GitHub build does,
# install it (AU, VST3, app) and run Apple's AU validation.
#   Log: tools/build_mac.log     Last line: BUILD_MAC_RESULT=...
#   BUILD_ONLY=1 stops after build + tests (no GitHub sync check, nothing installed).
# Uses the JUCE copy in Claude Workbench (the one the iPad/iPhone builds use), so JUCE isn't downloaded.
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
cd "$(dirname "$0")/.." || exit 1
ROOT="$PWD"; WB="$HOME/Documents/Claude Workbench"
LOG="$ROOT/tools/build_mac.log"; mkdir -p "$ROOT/tools"; : > "$LOG"
say () { echo "$@" | tee -a "$LOG"; }
fail () { say "BUILD_MAC_RESULT=FAILED at: $1"; exit 1; }
if [ -z "$BUILD_ONLY" ]; then
  bash ../tools/sync.sh; [ $? -eq 2 ] && fail "local changes not on GitHub (tools/sync.log in music-plugins)"
fi
say "== Omnisampler Mac build, $(date) =="
{ sw_vers; xcodebuild -version; uname -m; } >> "$LOG" 2>&1
command -v cmake >/dev/null || brew install cmake >> "$LOG" 2>&1
command -v cmake >/dev/null || fail "cmake is missing and Homebrew couldn't install it"
GEN="Unix Makefiles"; command -v ninja >/dev/null && GEN="Ninja"
B="$ROOT/build-mac"
say "Configuring ($GEN)..."
cmake -S . -B "$B" -G "$GEN" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DJUCE_DIR_LOCAL="$WB/JUCE" >> "$LOG" 2>&1 || fail "configure"
say "Building (a few minutes)..."
cmake --build "$B" --config Release -j "$(sysctl -n hw.ncpu)" >> "$LOG" 2>&1 || fail "build"
say "BUILT"

say "Testing..."
A="$B/Omnisampler_artefacts/Release"
T="$B/omni_tests"; [ -x "$T" ] || T="$B/Release/omni_tests"
TESTS=passed
if [ -x "$T" ]; then
  # Also loads Apple's DLS synth (an Audio Unit) and the built Omnisampler.vst3 inside Omnisampler and auto-samples them.
  OMNI_HOST_VST3="$A/VST3/Omnisampler.vst3" OMNI_HOST_AU="AudioUnit:Synths/aumu,dls ,appl" "$T" "$B/test-output" >> "$LOG" 2>&1 &
  PID=$!
  ( sleep 900; kill -9 $PID 2>/dev/null ) & WATCH=$!
  wait $PID || TESTS=failed
  kill $WATCH 2>/dev/null; wait $WATCH 2>/dev/null
else
  say "missing omni_tests"; TESTS=failed
fi
say "TESTS $TESTS"
[ -n "$BUILD_ONLY" ] && { say "BUILD_MAC_RESULT=OK tests=$TESTS (build only, nothing installed)"; [ "$TESTS" = passed ]; exit $?; }

say "Packaging..."
n="Omnisampler"; PKG="$B/pkg/$n"; rm -rf "$B/pkg"; mkdir -p "$PKG"
cp -R "$A/AU/$n.component" "$A/VST3/$n.vst3" "$A/Standalone/$n.app" "$PKG/" >> "$LOG" 2>&1 || fail "packaging (a built plug-in is missing)"
F="$B/OmnisamplerFX_artefacts/Release"
cp -R "$F/AU/$n FX.component" "$F/VST3/$n FX.vst3" "$PKG/" >> "$LOG" 2>&1 || fail "packaging (the FX version is missing)"
for b in "$PKG"/*.component "$PKG"/*.vst3 "$PKG"/*.app; do codesign --force --deep --sign - "$b" >> "$LOG" 2>&1; done
ZIP="$WB/installers/plugins/Omnisampler-macos.zip"
[ -f "$ZIP" ] && mv -f "$ZIP" "$WB/installers/plugins/Omnisampler-macos.previous.zip"
(cd "$B/pkg" && ditto -c -k --keepParent "$n" "$ZIP") >> "$LOG" 2>&1 || fail "zip"

say "Installing..."
bash "$WB/scripts/plugins/install_plugin.sh" "Omnisampler" >> "$LOG" 2>&1 || fail "install"
say "INSTALLED"

say "Validating the Audio Unit(s) with auval (a few minutes)..."
AUVAL=passed
for spec in "aumu Omns Emac" "aufx OmFx Emac"; do
  code=$(echo "$spec" | cut -d' ' -f2)
  if auval -v $spec > "$ROOT/tools/auval_$code.log" 2>&1; then say "AUVAL PASSED: $spec"; else say "AUVAL FAILED: $spec (tools/auval_$code.log)"; AUVAL=failed; fi
done
say "BUILD_MAC_RESULT=OK tests=$TESTS auval=$AUVAL"
