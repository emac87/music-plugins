#!/bin/bash
# Regenerate the Xcode project, then archive Overture (iPhone/iPad app + AUv3) and upload it to TestFlight.
cd "$HOME/Documents/music-plugins/Overture" && "$HOME/Documents/Claude Workbench/tools/xcodegen/bin/xcodegen" generate >/dev/null 2>&1
SHIP_BUNDLE=com.emac.Overture "$HOME/Documents/Claude Workbench/scripts/testflight/ship_testflight.sh" "$HOME/Documents/music-plugins/Overture" OvertureiOS
osascript -e 'tell application "Terminal" to close (every window whose name contains "ship_testflight")' >/dev/null 2>&1 &
