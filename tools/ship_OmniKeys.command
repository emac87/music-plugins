#!/bin/bash
# Omni Keys -> TestFlight (iPad/iPhone app with the AUv3 inside)
bash "$(dirname "$0")/ship_ios.sh" OmniKeys
echo "Finished."
osascript -e 'tell application "Terminal" to close (every window whose name contains "ship_OmniKeys")' >/dev/null 2>&1 &
exit 0
