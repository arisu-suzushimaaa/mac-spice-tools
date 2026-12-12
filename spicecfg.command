#!/bin/bash
set -eu
game="$HOME/Library/Application Support/CrossOver/Bottles/WineTools/drive_c/MWT"
cd "$game"
exec "/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine" \
    --bottle WineTools --workdir "$game" --wait 'C:\MWT\spicecfg.exe' \
    -runas user -forcesoftware > spicecfg-mac.log 2>&1
