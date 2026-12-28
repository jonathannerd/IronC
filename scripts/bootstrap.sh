#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
build=${BUILD:-build}
cmake -S . -B "$build"
cmake --build "$build" -j4
exec python3 scripts/bootstrap.py "$build" "$@"
