#!/usr/bin/env bash
# scripts/dev_put_fat.sh — dev helper: copy files onto the FAT partition of a copy
# of the CF image (build/dev_cf.img), to run test binaries in QEMU without
# rebuilding the image. Usage: scripts/dev_put_fat.sh file... ; then boot
# build/dev_cf.img and run them from /exchange.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMG="${ROOT_DIR}/build/dev_cf.img"
cp -c "${ROOT_DIR}/images/zaurus_cf.img" "${IMG}" 2>/dev/null || cp "${ROOT_DIR}/images/zaurus_cf.img" "${IMG}"
DISK="$(hdiutil attach -nomount "${IMG}" | awk 'NR==1 {print $1}')"
MNT="$(mktemp -d)"
trap 'umount "${MNT}" 2>/dev/null; hdiutil detach "${DISK}" >/dev/null; rmdir "${MNT}"' EXIT
mount -t msdos "${DISK}s1" "${MNT}"
cp "$@" "${MNT}/"
ls "${MNT}"
