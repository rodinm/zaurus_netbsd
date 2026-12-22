#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
if [[ ${1:-} != --apps-only ]]; then
    W33=yes bash scripts/build_str.sh C860_W100
fi
# The launcher, clients, Lua interface and power daemon are one update.
scripts/build_desktop32.sh
mkdir -p build/w33/bin
cp build/d32/pkg/inbox/update/usr/bin/* build/w33/bin/
