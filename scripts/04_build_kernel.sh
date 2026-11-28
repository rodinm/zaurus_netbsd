#!/usr/bin/env bash
# scripts/04_build_kernel.sh — build kernels from config/ with the NetBSD toolchain.
#   ZAURUS_C860         real SL-C860 (PXA255, w100lcd), root on wd0a
#   ZAURUS_QEMU         QEMU -M spitz, console on the serial port, desktop on the LCD
# Usage: ./scripts/04_build_kernel.sh [CONFIG ...]   (default: both)
# Output: build/kernels/netbsd-<CONFIG> (with DDB symbols)
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SRC_DIR="${ROOT_DIR}/src"
OBJ_DIR="${ROOT_DIR}/build/obj"
TOOLS_DIR="${ROOT_DIR}/build/tools"
OUT_DIR="${ROOT_DIR}/build/kernels"
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"
CONFIGS=("$@")
[ ${#CONFIGS[@]} -gt 0 ] || CONFIGS=(ZAURUS_C860 ZAURUS_QEMU)

[ -x "${TOOLS_DIR}/bin/nbconfig" ] || { echo "Error: no toolchain, run ./scripts/04_build_tools.sh"; exit 1; }

# Our configs include each other by "arch/zaurus/conf/NAME", so all of them go
# next to GENERIC in the source tree.
for f in "${ROOT_DIR}"/config/ZAURUS_*; do
    cp "${f}" "${SRC_DIR}/sys/arch/zaurus/conf/"
done

# On the Zaurus zboot hands the kernel file to zbsdmod, which keeps it in a
# fixed buffer (bsdimage, 5 MB) and refuses a bigger one ("File too large",
# no boot): checked here rather than on the device. QEMU loads its own kernel.
ZBSDMOD_MAX=$(sed -n 's|^static u_int bsdimage\[\([0-9]*\)/sizeof(u_int)\];.*|\1|p' \
    "${SRC_DIR}/sys/arch/zaurus/stand/zbsdmod/zbsdmod.c")
[ -n "${ZBSDMOD_MAX}" ] || { echo "Error: no bsdimage size in zbsdmod.c"; exit 1; }

mkdir -p "${OUT_DIR}"
cd "${SRC_DIR}"
for conf in "${CONFIGS[@]}"; do
    echo "=== Building kernel ${conf} ==="
    ./build.sh -U -u -j "${JOBS}" -m zaurus -O "${OBJ_DIR}" -T "${TOOLS_DIR}" kernel="${conf}"
    cp "${OBJ_DIR}/sys/arch/zaurus/compile/${conf}/netbsd" "${OUT_DIR}/netbsd-${conf}"
    ls -l "${OUT_DIR}/netbsd-${conf}"
    [ "${conf}" = ZAURUS_QEMU ] && continue
    size=$(wc -c < "${OUT_DIR}/netbsd-${conf}")
    # zbsdmod_write() refuses a write reaching the end of the buffer
    if [ "${size}" -ge "${ZBSDMOD_MAX}" ]; then
        echo "Error: netbsd-${conf} is ${size} bytes, zbsdmod takes less than ${ZBSDMOD_MAX}"
        exit 1
    fi
    echo "zbsdmod buffer: ${size} of ${ZBSDMOD_MAX} bytes ($(( size * 100 / ZBSDMOD_MAX ))%)"
    [ "${size}" -lt $(( ZBSDMOD_MAX / 10 * 9 )) ] ||
        echo "Warning: netbsd-${conf} is over 90% of zbsdmod's buffer"
done
