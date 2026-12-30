#!/bin/sh
# Bomb markers, flight paths and spotting: host tests, then the prediction against the game's own code.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
clang -O2 -ffreestanding -fno-builtin -fno-strict-aliasing -fno-stack-protector -fno-pie -no-pie \
    -Wall -Wextra -Wno-unused-function -Wno-ignored-attributes -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast \
    tests/aircraft.c -o build/test-aircraft
./build/test-aircraft
python3 tests/check-aircraft.py
