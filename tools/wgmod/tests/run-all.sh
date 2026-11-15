#!/bin/sh
# Run every host regression; fail on the first failed suite.
set -eu
cd "$(dirname "$0")/.."
for suite in startup events los panel rail; do
    sh "tests/run-$suite.sh"
done
