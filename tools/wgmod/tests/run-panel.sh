#!/bin/sh
# Renders the redrawn panel from sample data on the host (no game needed): build/panel-<sample>-s100/s150.ppm.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
clang -O2 -Wall -Wextra -Wno-unused-function tests/panel.c -o build/test-panel
./build/test-panel
