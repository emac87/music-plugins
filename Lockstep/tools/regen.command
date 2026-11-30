#!/bin/bash
# Regenerates Lockstep.xcodeproj from project.yml (no build).
cd "$(dirname "$0")/.."
"$HOME/Documents/Claude Workbench/tools/xcodegen/bin/xcodegen" generate > tools/regen.log 2>&1; echo "REGEN_EXIT=$?" >> tools/regen.log
