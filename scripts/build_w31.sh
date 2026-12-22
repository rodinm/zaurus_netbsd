#!/bin/bash
set -eu
export W31=yes
exec bash "$(dirname "$0")/build_w30cf.sh" "$@"
