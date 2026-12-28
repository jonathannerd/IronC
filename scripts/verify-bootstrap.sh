#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
if [ "$#" = 0 ]; then
    exec scripts/bootstrap.sh --flag=-fintegrated-as --flag=-O1 --flag=--verify-each --verify
fi
exec python3 scripts/verify.py "$1"
