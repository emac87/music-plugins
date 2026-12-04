#!/bin/bash
# Archive Web Tap and upload it to TestFlight.
"$HOME/Documents/Claude Workbench/scripts/testflight/ship_testflight.sh" "$HOME/Documents/music-plugins/WebTap" WebTap
echo "Done. This window will close."
nohup bash -c 'sleep 1.5; osascript -e "tell application \"Terminal\" to close (every window whose name contains \"ship_testflight\") saving no"' >/dev/null 2>&1 &
disown
exit 0
