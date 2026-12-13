#!/bin/sh
# Run every host regression; fail on the first failed suite.
set -eu
cd "$(dirname "$0")/.."
for suite in startup events los orders artillery panel rail label-tile crash-log; do
    sh "tests/run-$suite.sh"
done
