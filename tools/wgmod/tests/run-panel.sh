#!/bin/sh
# Renders the panel redraw test pattern on the host (no game needed): build/panel-s100.ppm and panel-s150.ppm.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
clang -O2 -Wall -Wextra -Wno-unused-function tests/panel.c -o build/test-panel
./build/test-panel
