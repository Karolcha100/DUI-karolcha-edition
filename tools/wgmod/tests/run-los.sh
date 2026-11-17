#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
python3 tests/check-los.py
clang -O2 -ffreestanding -fno-builtin -fno-strict-aliasing -fno-stack-protector -fno-pie -no-pie \
    -Wall -Wextra -Wno-unused-function -Wno-ignored-attributes -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast \
    tests/los.c -o build/test-los
./build/test-los
