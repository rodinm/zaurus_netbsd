#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
export WLAB=${WLAB:-29}
case $WLAB in 29|30) ;; *) exit 2 ;; esac
case ${1:-C860_W100} in
    QEMU|C860_W100) ;;
    *) exit 2 ;;
esac
export REUSE28=${REUSE_WLAB:-no}
bash scripts/build_w28.sh "${1:-C860_W100}"
