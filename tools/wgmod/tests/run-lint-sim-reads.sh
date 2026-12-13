#!/bin/sh
# Lint: every pointer loaded out of sim memory is probed before it is dereferenced.
set -eu
cd "$(dirname "$0")/.."
python3 -I tests/lint-sim-reads.py --selftest
python3 -I tests/lint-sim-reads.py
