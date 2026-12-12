#!/bin/bash
# Usage: ZIG=/path/to/zig ./Audio/build.sh /path/to/output
set -eu
cd "$(dirname "$0")/.."
: "${1:?Choose an output directory for the driver and Core Audio helper}"
out="$1"
mkdir -p "$out"
if [[ ! -r "${ASIO_INCLUDE:-}/iasiodrv.h" ]]; then
    echo "Set ASIO_INCLUDE to the directory containing the Spice2x ASIO headers." >&2
    exit 2
fi
clang -O2 -Wall -framework CoreAudio -framework AudioToolbox Audio/output.c -o "$out/mwt-output"
"${ZIG:-zig}" cc -target x86_64-windows-gnu -x c++ -std=c++17 -fno-exceptions -fno-rtti -nostdlib++ \
    -I"$ASIO_INCLUDE" -O2 -shared Audio/driver.cpp -o "$out/MWTAudio.dll" -lwinmm -luuid
