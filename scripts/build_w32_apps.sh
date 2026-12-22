#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/w32/bin
for app in power_lab pda_home; do
    libs=(-lX11)
    if [[ $app == pda_home ]]; then libs+=(-lsqlite3); fi
    scripts/cross-cc.sh -O2 -Wall -Werror "apps/pda/$app.c" -o "build/w32/bin/$app" "${libs[@]}"
    build/tools/bin/arm--netbsdelf-eabi-strip --strip-unneeded "build/w32/bin/$app"
done
