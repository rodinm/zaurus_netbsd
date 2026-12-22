#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
W30_CF=yes W32=yes bash scripts/build_str.sh C860_W100
