#!/usr/bin/env bash
# scripts/cross-cc.sh — C/C++ compiler driver for NetBSD/zaurus (earm, soft-float, XScale).
# Uses the NetBSD cross gcc from build/tools (scripts/04_build_tools.sh) with headers and
# libraries from build/sysroot (scripts/04_make_sysroot.sh). Use it like cc:
#   scripts/cross-cc.sh -O2 -o hello hello.c -lX11
# For C++ call it as cross-c++.sh (symlink) or set CROSS_CXX=1.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SYSROOT="${ROOT_DIR}/build/sysroot"
TOOLS_BIN="${ROOT_DIR}/build/tools/bin"

[ -f "${SYSROOT}/usr/lib/crt0.o" ] || { echo "cross-cc: no sysroot, run ./scripts/04_make_sysroot.sh" >&2; exit 1; }

DRIVER="gcc"
case "$(basename "$0")" in *c++*) DRIVER="g++" ;; esac
[ "${CROSS_CXX:-0}" = 1 ] && DRIVER="g++"
CC="${TOOLS_BIN}/arm--netbsdelf-eabi-${DRIVER}"
[ -x "${CC}" ] || { echo "cross-cc: no ${CC}, run ./scripts/04_build_tools.sh" >&2; exit 1; }

exec "${CC}" \
    --sysroot="${SYSROOT}" \
    -mcpu=xscale \
    -isystem "${SYSROOT}/usr/X11R7/include" \
    -L"${SYSROOT}/usr/X11R7/lib" -L"${SYSROOT}/usr/pkg/lib" \
    -Wl,-rpath-link,"${SYSROOT}/lib:${SYSROOT}/usr/lib:${SYSROOT}/usr/X11R7/lib:${SYSROOT}/usr/pkg/lib" \
    -Wl,-rpath,/usr/X11R7/lib \
    "$@"
