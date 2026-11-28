#!/usr/bin/env bash
# scripts/diag_cocoa.sh — GLASS kernel in a cocoa window (as 03_run_qemu.sh), monitor on a unix socket,
# serial to file, screendump every STEP seconds -> build/diag/cocoa/
set -uo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
QEMU_BIN="${ROOT_DIR}/tools/qemu-8.2.2/build/qemu-system-arm"
TOTAL="${1:-120}"; STEP="${2:-15}"
DIR="${ROOT_DIR}/build/diag/cocoa"
SOCK="${DIR}/mon.sock"
rm -rf "${DIR}"; mkdir -p "${DIR}"

"${QEMU_BIN}" -M spitz -m 64M \
  -display cocoa -rotate 90 -audiodev coreaudio,id=snd0 -machine audiodev=snd0 \
  -monitor "unix:${SOCK},server,nowait" \
  -serial "file:${DIR}/serial.log" \
  -kernel "${ROOT_DIR}/build/kernels/netbsd-ZAURUS_QEMU" \
  -drive "file=${ROOT_DIR}/images/zaurus_cf.img,if=ide,format=raw,snapshot=on,file.locking=off" \
  -drive "file=${ROOT_DIR}/images/zaurus_sd.img,if=sd,format=raw,snapshot=on,file.locking=off" \
  > "${DIR}/qemu.log" 2>&1 &
QPID=$!

mon() { printf '%s\n' "$1" | nc -U -w 2 "${SOCK}" >> "${DIR}/monitor.log" 2>&1; }

for _ in $(seq 1 50); do [ -S "${SOCK}" ] && break; sleep 0.2; done
t=0
while [ "${t}" -lt "${TOTAL}" ]; do
  sleep "${STEP}"; t=$((t + STEP))
  kill -0 "${QPID}" 2>/dev/null || { echo "qemu exited at ${t}s"; break; }
  mon "screendump ${DIR}/shot_$(printf %03d ${t})s.ppm"
done
mon "info registers"
mon "quit"
wait "${QPID}"
echo "exit code: $?"
ls -l "${DIR}"
