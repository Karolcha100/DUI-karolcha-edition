#!/bin/sh
# Run every host regression; fail on the first failed suite.
set -eu
cd "$(dirname "$0")/.."
for suite in loader startup events los fan orders fuzz-orders lint-sim-reads artillery aircraft panel rail label-tile selection settings crash-log compare-sync; do
    sh "tests/run-$suite.sh"
done
