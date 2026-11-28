#!/usr/bin/env bash
# scripts/build_nnn.sh — nnn, the file manager of the Zaurus desktop (card "Files"):
# one small C program on NetBSD's own curses (BSD-2-Clause, fetched here into
# third_party/nnn). Installs build/rootfs/usr/pkg/bin/nnn. No readline, no mouse
# (NetBSD curses has no mouse support: keyboard only), no sessions.
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
NNN_VERSION=4.9
NNN_SHA256=9e25465a856d3ba626d6163046669c0d4010d520f2fb848b0d611e1ec6af1b22
TARBALL="${ROOT_DIR}/downloads/libs/nnn-${NNN_VERSION}.tar.gz"
SRC_DIR="${ROOT_DIR}/third_party/nnn"
OUT="${ROOTFS_DIR:-${ROOT_DIR}/build/rootfs}/usr/pkg/bin/nnn"
CC="${ROOT_DIR}/scripts/cross-cc.sh"
STRIP="${ROOT_DIR}/build/tools/bin/arm--netbsdelf-eabi-strip"

mkdir -p "$(dirname "${TARBALL}")" "$(dirname "${OUT}")"
[ -f "${TARBALL}" ] || curl -fSL --retry 3 -o "${TARBALL}" \
    "https://github.com/jarun/nnn/archive/refs/tags/v${NNN_VERSION}.tar.gz"
echo "${NNN_SHA256}  ${TARBALL}" | shasum -a 256 -c - >/dev/null || { echo "Error: ${TARBALL} checksum mismatch"; exit 1; }
if [ ! -f "${SRC_DIR}/.version" ] || [ "$(cat "${SRC_DIR}/.version")" != "${NNN_VERSION}" ]; then
    rm -rf "${SRC_DIR}"
    mkdir -p "${SRC_DIR}"
    tar -xzf "${TARBALL}" -C "${SRC_DIR}" --strip-components 1
    echo "${NNN_VERSION}" > "${SRC_DIR}/.version"
fi

echo "=== Compiling nnn ${NNN_VERSION} ==="
"${CC}" -O2 -std=c11 -w -D_GNU_SOURCE -D_DEFAULT_SOURCE -DNORL -DNOMOUSE -DNOSSN \
    -o "${OUT}" "${SRC_DIR}/src/nnn.c" -lcurses -lterminfo -lpthread
"${STRIP}" --strip-unneeded "${OUT}"
mkdir -p "${ROOTFS_DIR:-${ROOT_DIR}/build/rootfs}/usr/pkg/share/doc/nnn"
cp "${SRC_DIR}/LICENSE" "${ROOTFS_DIR:-${ROOT_DIR}/build/rootfs}/usr/pkg/share/doc/nnn/LICENSE"
ls -lh "${OUT}"
