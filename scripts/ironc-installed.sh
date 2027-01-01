#!/bin/sh
set -eu
root=$(CDPATH='' cd -P "$(dirname "$0")/.." && pwd)
export IRONC_RESOURCE_DIR="$root/share/ironc"
exec "$root/libexec/ironc/ironc" "$@"
