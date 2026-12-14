#!/bin/bash
# Run on macOS without starting Wine, reading a profile or loading game files.
set -eu
cd "$(dirname "$0")/.."
for script in ./*.command Audio/*.sh launch/*.sh runtime.sh tests/*.sh; do
    bash -n "$script"
done
/usr/bin/python3 -B -m unittest discover -s tests -p 'test_*.py'
tmp=$(mktemp -d)
trap 'rm -f "$tmp/output" "$tmp/refill"; rmdir "$tmp"' EXIT
clang -O2 -Wall Audio/test_output.c -framework AudioToolbox -framework CoreAudio -o "$tmp/output"
"$tmp/output"
clang++ -std=c++17 -O2 -Wall -Wextra tests/test_refill.cpp -o "$tmp/refill"
"$tmp/refill"
