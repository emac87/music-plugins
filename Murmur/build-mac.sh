#!/usr/bin/env bash
# Build Murmur on macOS, install the AU and VST3 bundles, and run auval.
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"

if ! xcode-select -p >/dev/null 2>&1; then
    echo "Install Xcode command line tools: xcode-select --install"
    exit 1
fi

if ! command -v cmake >/dev/null 2>&1; then
    echo "Install CMake: brew install cmake  (or download from cmake.org)"
    exit 1
fi

# Use the Xcode generator only when the full Xcode app is present.
if xcodebuild -version >/dev/null 2>&1; then
    GENERATOR="Xcode"
else
    GENERATOR="Unix Makefiles"
    echo "Full Xcode not found, using the Unix Makefiles generator."
fi

echo "==> Configuring (generator: ${GENERATOR})"
cmake -B build -G "${GENERATOR}"

echo "==> Building (Release)"
cmake --build build --config Release -j

echo "==> Refreshing the AudioComponent registry"
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo "==> Validating the Audio Unit with auval"
set +e
AUVAL_OUTPUT="$(auval -v aufx Mm2m Mrmu 2>&1)"
AUVAL_STATUS=$?
set -e
echo "${AUVAL_OUTPUT}" | tail -n 5
if [[ ${AUVAL_STATUS} -ne 0 ]]; then
    echo "WARNING: auval did not pass (exit ${AUVAL_STATUS}). The build itself succeeded." >&2
fi

APP_PATH="$(find build -name 'Murmur.app' -maxdepth 6 2>/dev/null | head -n 1 || true)"

echo
echo "Installed:"
echo "  Audio Unit: ~/Library/Audio/Plug-Ins/Components/Murmur.component"
echo "  VST3:       ~/Library/Audio/Plug-Ins/VST3/Murmur.vst3"
if [[ -n "${APP_PATH}" ]]; then
    echo "  Standalone: $(pwd)/${APP_PATH}"
    echo
    echo "To install the standalone app, run:"
    echo "  cp -R \"$(pwd)/${APP_PATH}\" /Applications/"
else
    echo "  Standalone: (Murmur.app not found under build/)"
fi
