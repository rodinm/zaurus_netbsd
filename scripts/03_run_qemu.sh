#!/usr/bin/env bash
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# Find qemu-system-arm
QEMU_BIN=""
if [ -x "${ROOT_DIR}/tools/qemu-8.2.2/build/qemu-system-arm" ]; then
    QEMU_BIN="${ROOT_DIR}/tools/qemu-8.2.2/build/qemu-system-arm"
elif command -v qemu-system-arm >/dev/null 2>&1; then
    QEMU_BIN="$(command -v qemu-system-arm)"
else
    echo "Error: qemu-system-arm not found."
    echo "Please run './scripts/00_setup_qemu.sh' first."
    exit 1
fi

# PROFILE=public: the image for publishing (make public)
CF_IMG="${ROOT_DIR}/images/zaurus_cf.img"
[ "${PROFILE:-home}" != public ] || CF_IMG="${ROOT_DIR}/images/zaurus_cf_public.img"
SD_IMG="${ROOT_DIR}/images/zaurus_sd.img"

# Usage: ./scripts/03_run_qemu.sh [gui|nographic]
#   gui (default): desktop in a cocoa window, serial console in this terminal
#   nographic:     serial console only
MODE="${1:-gui}"
case "${MODE}" in nogui|headless) MODE="nographic" ;; esac

# One kernel for QEMU: console on the serial port, desktop on the emulated LCD.
KERNEL="${ROOT_DIR}/build/kernels/netbsd-ZAURUS_QEMU"

MACHINE="spitz"
MEMORY="64M"

echo "=========================================================="
echo " Starting Zaurus Emulation (NetBSD 10.2)"
echo " Machine: ${MACHINE} (PXA270, Sharp Clamshell)"
echo " Memory:  ${MEMORY}"
echo " Kernel:  $(basename "${KERNEL}")"
echo " Disk:    $(basename "${CF_IMG}") (1.9 GB CompactFlash / wd0)"
if [ "${MODE}" = "nographic" ]; then
    echo " Display: Headless / Terminal-only (-nographic)"
else
    echo " Display: Cocoa GUI Window (LCD screen) + Terminal Serial Console"
fi
echo "=========================================================="
echo "Interactive Console is attached directly to this macOS Terminal."
echo "Login as: root (no password, autologin)"
echo "NOTE: NetBSD boots directly into the Sharp Zaurus PDA Home Dashboard."
echo "      Wait ~30s for the LCD window to show the dashboard."
echo "      KNOWN QEMU ISSUE: about one boot in three stalls forever right after 'uhub0'"
echo "      (CF/microdrive attach never completes). If nothing new appears after 'uhub0'"
echo "      for 10s, quit (Ctrl+A then X) and start again."
echo "      Terminal shell is also available inside the PDA GUI (press 2)."
echo "      IMPORTANT: changes are NOT saved to disk (snapshot mode). Data is reset on exit."
echo "To exit QEMU safely: type 'poweroff' in shell, choose Card 4, or press Ctrl+A then X."
echo "----------------------------------------------------------"

QEMU_ARGS=(
    "-M" "${MACHINE}"
    "-m" "${MEMORY}"
    # Sound of the emulated WM8750 to the Mac speakers (guest audio blocks without a backend)
    "-audiodev" "coreaudio,id=snd0" "-machine" "audiodev=snd0"
)

if [ "${MODE}" = "nographic" ]; then
    QEMU_ARGS+=("-nographic" "-serial" "mon:stdio")
else
    QEMU_ARGS+=("-display" "cocoa" "-rotate" "90" "-serial" "mon:stdio")
fi

if [ -f "${KERNEL}" ]; then
    QEMU_ARGS+=("-kernel" "${KERNEL}")
else
    echo "Warning: Kernel ${KERNEL} not found!"
fi

# CF Card: always boot with snapshot=on so the .img file is NEVER written to directly.
# This prevents WAPBL journal corruption on improper shutdown (which causes infinite fsck hang).
# The image on disk stays clean; all changes are in-memory and discarded on exit.
if [ -f "${CF_IMG}" ]; then
    QEMU_ARGS+=("-drive" "file=${CF_IMG},if=ide,format=raw,snapshot=on,file.locking=off")
fi

# Attach dummy SD card image to satisfy pxamci0 MMC controller.
# Without this, the kernel probes for 30-40 seconds before giving up, causing an apparent freeze.
if [ -f "${SD_IMG}" ]; then
    QEMU_ARGS+=("-drive" "file=${SD_IMG},if=sd,format=raw,snapshot=on,file.locking=off")
fi

exec "${QEMU_BIN}" "${QEMU_ARGS[@]}"
