#!/usr/bin/env bash
# scripts/04_make_sysroot.sh — host-side cross sysroot for building userland programs.
# Unpacks from the NetBSD release sets:
#   base, xbase  -> runtime shared libraries and ld.elf_so
#   comp, xcomp  -> headers, crt*.o, static and link-time libraries
# into build/sysroot. Programs are then built with scripts/cross-cc.sh.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SETS_DIR="${ROOT_DIR}/downloads/sets"
SYSROOT="${ROOT_DIR}/build/sysroot"

for s in base comp xbase xcomp; do
    [ -f "${SETS_DIR}/${s}.tgz" ] || { echo "Error: ${s}.tgz not found, run ./scripts/01_fetch_netbsd.sh"; exit 1; }
done

if [ -f "${SYSROOT}/.done" ] && [ "${SYSROOT}/.done" -nt "${SETS_DIR}/comp.tgz" ] \
   && [ "${SYSROOT}/.done" -nt "${SETS_DIR}/xcomp.tgz" ]; then
    echo "=== Sysroot up to date: ${SYSROOT} ==="
    exit 0
fi

rm -rf "${SYSROOT}"
mkdir -p "${SYSROOT}"

echo "=== Unpacking libraries from base/xbase ==="
# Only what the linker needs; binaries and data stay out of the sysroot.
# base also carries the usr/include/machine -> arm link
tar -xpf "${SETS_DIR}/base.tgz" -C "${SYSROOT}" ./lib ./usr/lib ./libexec/ld.elf_so ./usr/include
tar -xpf "${SETS_DIR}/xbase.tgz" -C "${SYSROOT}" ./usr/X11R7/lib

echo "=== Unpacking headers and link libraries from comp/xcomp ==="
tar -xpf "${SETS_DIR}/comp.tgz" -C "${SYSROOT}" ./usr/include ./usr/lib
tar -xpf "${SETS_DIR}/xcomp.tgz" -C "${SYSROOT}" ./usr/X11R7/include ./usr/X11R7/lib

# Release sets use absolute symlinks for a few libraries (e.g. /lib/libc.so.12);
# make them relative to the sysroot so the host linker resolves them.
find "${SYSROOT}" -type l | while read -r link; do
    target="$(readlink "${link}")"
    case "${target}" in
        /*) ln -sfn "${SYSROOT}${target}" "${link}" ;;
    esac
done

echo "=== Sysroot ready: ${SYSROOT} ($(du -sh "${SYSROOT}" | cut -f1)) ==="
ls "${SYSROOT}/usr/lib/crt0.o" "${SYSROOT}/usr/include/stdio.h" "${SYSROOT}/usr/X11R7/include/X11/Xlib.h"
touch "${SYSROOT}/.done"
