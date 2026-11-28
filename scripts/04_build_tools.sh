#!/usr/bin/env bash
# scripts/04_build_tools.sh — full NetBSD cross toolchain for zaurus (earm) into build/tools:
# gcc, binutils, nbconfig, nbmake-zaurus, nbmakefs, nbdisklabel and the other host tools
# build.sh needs for kernels and userland. Takes 20-40 minutes the first time.
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SRC_DIR="${ROOT_DIR}/src"
OBJ_DIR="${ROOT_DIR}/build/obj"
TOOLS_DIR="${ROOT_DIR}/build/tools"
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

if [ ! -f "${SRC_DIR}/.release" ]; then
    echo "=== Fetching NetBSD release source sets ==="
    bash "${ROOT_DIR}/scripts/01_fetch_src.sh"
fi

mkdir -p "${OBJ_DIR}" "${TOOLS_DIR}"

echo "=== Building NetBSD cross toolchain (zaurus/earm, -j${JOBS}) ==="
cd "${SRC_DIR}"
./build.sh -U -u -j "${JOBS}" -m zaurus -O "${OBJ_DIR}" -T "${TOOLS_DIR}" tools

echo "=== Toolchain ready ==="
ls -la "${TOOLS_DIR}/bin/arm--netbsdelf-eabi-gcc" "${TOOLS_DIR}/bin/nbconfig" \
       "${TOOLS_DIR}/bin/nbmakefs" "${TOOLS_DIR}/bin/nbdisklabel"
