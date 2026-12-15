#!/usr/bin/env bash
# scripts/build_nes.sh — fallback NES emulator for the Zaurus (/games/nes/nes-accurate, for
# mappers InfoNES lacks; scripts/build_infones.sh builds /games/nes/nes): PeakRacing/nes core (C, Apache-2.0,
# third_party/nes, fetched here) + SDL 1.2 front-end (apps/nes/zaurus_port.c).
# Installs build/rootfs/games/nes/nes. Needs the sysroot and SDL (04_build_libs.sh).
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
NES_VERSION=1.0.0
NES_SHA256=7a0601aa7681055545fe1de947206b4fc4790e78b492433bbd38599538d9cb54
TARBALL="${ROOT_DIR}/downloads/libs/nes-${NES_VERSION}.tar.gz"
NES_DIR="${ROOT_DIR}/third_party/nes"
APP_DIR="${ROOT_DIR}/apps/nes"
OBJ_DIR="${ROOT_DIR}/build/obj/nes${NES_OPT:+-${NES_OPT#-}}"   # NES_OPT=-O2 etc.: separate objects; -O3 measured best on the C860
OUT="${ROOTFS_DIR:-${ROOT_DIR}/build/rootfs}/games/nes/nes-accurate"   # the fallback; /games/nes/nes is InfoNES
CC="${ROOT_DIR}/scripts/cross-cc.sh"
STRIP="${ROOT_DIR}/build/tools/bin/arm--netbsdelf-eabi-strip"
SDLINC="${ROOT_DIR}/build/sysroot/usr/pkg/include/SDL"

mkdir -p "$(dirname "${TARBALL}")" "${OBJ_DIR}" "$(dirname "${OUT}")"
[ -f "${TARBALL}" ] || curl -fSL --retry 3 -o "${TARBALL}" \
    "https://github.com/PeakRacing/nes/archive/refs/tags/v${NES_VERSION}.tar.gz"
echo "${NES_SHA256}  ${TARBALL}" | shasum -a 256 -c - >/dev/null || { echo "Error: ${TARBALL} checksum mismatch"; exit 1; }

if [ ! -f "${NES_DIR}/.version" ] || [ "$(cat "${NES_DIR}/.version")" != "${NES_VERSION}" ]; then
    rm -rf "${NES_DIR}"
    mkdir -p "${NES_DIR}"
    tar -xzf "${TARBALL}" -C "${NES_DIR}" --strip-components 1
    # The APU sample rate is fixed at 44100 Hz; 22050 Hz halves the sound work
    # on the 400 MHz XScale. Make it overridable (-DNES_APU_SAMPLE_RATE=...).
    sed -i '' 's/^#define NES_APU_SAMPLE_RATE[[:space:]]*(44100)$/#ifndef NES_APU_SAMPLE_RATE\
#define NES_APU_SAMPLE_RATE         (44100)\
#endif/' "${NES_DIR}/inc/nes_apu.h"
    grep -q '^#ifndef NES_APU_SAMPLE_RATE' "${NES_DIR}/inc/nes_apu.h" || { echo "Error: cannot patch nes_apu.h"; exit 1; }
    echo "${NES_VERSION}" > "${NES_DIR}/.version"
fi

echo "=== Compiling NES emulator (PeakRacing/nes ${NES_VERSION}) ==="
CFLAGS=("${NES_OPT:--O3}" -std=gnu11 -w -DNES_APU_SAMPLE_RATE=22050 -D_REENTRANT
        -I"${APP_DIR}" -I"${NES_DIR}/inc" -I"${SDLINC}")
OBJS=()
for src in "${NES_DIR}"/src/*.c "${NES_DIR}"/src/nes_mapper/*.c "${APP_DIR}/zaurus_port.c"; do
    obj="${OBJ_DIR}/$(basename "${src%.c}").o"
    OBJS+=("${obj}")
    if [ ! -f "${obj}" ] || [ "${src}" -nt "${obj}" ] || [ "${APP_DIR}/nes_conf.h" -nt "${obj}" ] ||
        [[ "$src" == */zaurus_port.c && ( "$ROOT_DIR/experimental/w100/game_video.h" -nt "$obj" ||
        "$ROOT_DIR/experimental/w100/pages.h" -nt "$obj" || "$ROOT_DIR/experimental/w100/bench.h" -nt "$obj" ) ]]; then
        "${CC}" "${CFLAGS[@]}" -c "${src}" -o "${obj}"
    fi
done
"${CC}" -o "${OUT}" "${OBJS[@]}" -lSDL -lpthread -lm -Wl,-rpath,/usr/pkg/lib
"${STRIP}" --strip-unneeded "${OUT}"
cp "${NES_DIR}/LICENSE" "$(dirname "${OUT}")/LICENSE.nes-core"
ls -lh "${OUT}"
