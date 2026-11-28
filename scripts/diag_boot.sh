#!/usr/bin/env bash
# scripts/diag_boot.sh — headless boot diagnostics for the Zaurus CF image.
# Boots the image with the ZAURUS_QEMU kernel without a window,
# logs the serial console and takes LCD screendumps every STEP seconds.
# Results: build/diag/<kernel>/serial.log, shot_XXs.ppm, monitor.log
#
# Usage: ./scripts/diag_boot.sh [total_seconds=120] [step_seconds=15]
set -uo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
QEMU_BIN="${ROOT_DIR}/tools/qemu-8.2.2/build/qemu-system-arm"
[ -x "${QEMU_BIN}" ] || QEMU_BIN="$(command -v qemu-system-arm)"
# PROFILE=public: the image for publishing (make public)
CF_IMG="${ROOT_DIR}/images/zaurus_cf.img"
[ "${PROFILE:-home}" != public ] || CF_IMG="${ROOT_DIR}/images/zaurus_cf_public.img"
SD_IMG="${ROOT_DIR}/images/zaurus_sd.img"
TOTAL="${1:-120}"
STEP="${2:-15}"
OUT="${ROOT_DIR}/build/diag"
KERNEL="${ROOT_DIR}/build/kernels/netbsd-ZAURUS_QEMU"

rm -rf "${OUT}"
mkdir -p "${OUT}"

{
  echo "date: $(date)"
  echo "qemu: ${QEMU_BIN}"
  "${QEMU_BIN}" --version | head -1
  ls -l "${CF_IMG}" "${SD_IMG}" "${KERNEL}" 2>&1
  shasum "${KERNEL}" 2>&1
  echo "--- running qemu processes:"
  pgrep -fl qemu-system-arm || echo "(none)"
} > "${OUT}/env.txt" 2>&1

run_one() {
  local name="$1" kernel="$2"
  local dir="${OUT}/${name}"
  mkdir -p "${dir}"
  echo "=== [${name}] booting for ${TOTAL}s (screendump every ${STEP}s) ==="

  # Feed the HMP monitor on stdin: screendumps on a timer, then quit.
  (
    t=0
    while [ "${t}" -lt "${TOTAL}" ]; do
      sleep "${STEP}"
      t=$((t + STEP))
      printf 'screendump %s/shot_%03ds.ppm\n' "${dir}" "${t}"
    done
    echo "info registers"
    echo "quit"
  ) | "${QEMU_BIN}" \
        -M spitz -m 64M \
        -display none -rotate 90 -audiodev wav,id=snd0,path=${dir}/audio.wav -machine audiodev=snd0 \
        -monitor stdio \
        -serial "file:${dir}/serial.log" \
        -kernel "${kernel}" \
        -drive "file=${CF_IMG},if=ide,format=raw,snapshot=on,file.locking=off" \
        -drive "file=${SD_IMG},if=sd,format=raw,snapshot=on,file.locking=off" \
        > "${dir}/monitor.log" 2>&1
  echo "    exit code: $?   serial.log: $(wc -l < "${dir}/serial.log" 2>/dev/null) lines"
}

run_one qemu "${KERNEL}"

echo "=== Done. Results in ${OUT} ==="
ls -l "${OUT}"/*/
