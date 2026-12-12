#!/bin/bash
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
ff="${FFMPEG_PREFIX:-/opt/homebrew/opt/ffmpeg}"
flags=(-std=c++17 -Wall -Wextra -O2 "-I$ff/include" "-L$ff/lib" -lavformat -lavcodec -lavutil -framework Accelerate)
audio=(-framework AudioToolbox -framework CoreAudio)
clang -Wall -O2 -DMWT_TRACKER -c output.c -o "$tmp/output.o"
clang++ "${flags[@]}" "${audio[@]}" tracker.cpp "$tmp/output.o" -o "$tmp/mwt-sync"
clang++ "${flags[@]}" test_tracker.cpp -o "$tmp/test_tracker"
(cd "$tmp" && MWT_ONLINE=1 ./test_tracker --test-append > test-append.log)
grep -q 'Sync: unsupported bank' "$tmp/test-append.log"
clang -Wall -O2 -c test_clock.c -o "$tmp/test_clock.o"
clang++ "${flags[@]}" "${audio[@]}" test_clock.cpp "$tmp/test_clock.o" -o "$tmp/test_clock"
(cd "$tmp" && ./test_clock)
clang -Wall -O2 test_output.c "${audio[@]}" -o "$tmp/test_output"
"$tmp/test_output"
mkdir -p bin
install -m 700 "$tmp/mwt-sync" bin/mwt-sync
echo "Replay test binary: $tmp/test_tracker"
