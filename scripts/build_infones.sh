#!/usr/bin/env bash
# scripts/build_infones.sh — NES emulator for the Zaurus: InfoNES core (C++, Apache-2.0,
# third_party/infones, fetched here) + SDL 1.2 front-end (apps/nes/infones_zaurus.cpp).
# Installs build/rootfs/games/nes/nes. Needs the sysroot and SDL (04_build_libs.sh).
# Replaced the PeakRacing/nes core (scripts/build_nes.sh), too slow on the PXA255.
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
INFONES_COMMIT=fe3295c0a86bf5bbecc22aeab3b3af11f6f47908
INFONES_SHA256=5af1bac2584c70e27e534734c4e3581e234c00fb9c0a0947c2381ea93296184d
TARBALL="${ROOT_DIR}/downloads/libs/infones-${INFONES_COMMIT:0:7}.tar.gz"
SRC_DIR="${ROOT_DIR}/third_party/infones"
APP_DIR="${ROOT_DIR}/apps/nes"
OBJ_DIR="${ROOT_DIR}/build/obj/infones${NES_OPT:+-${NES_OPT#-}}"   # NES_OPT=-O2 etc.: separate objects; -O3 measured best on the C860
OUT="${ROOTFS_DIR:-${ROOT_DIR}/build/rootfs}/games/nes/nes"
CXX="${ROOT_DIR}/scripts/cross-cc.sh"
STRIP="${ROOT_DIR}/build/tools/bin/arm--netbsdelf-eabi-strip"
SDLINC="${ROOT_DIR}/build/sysroot/usr/pkg/include/SDL"

mkdir -p "$(dirname "${TARBALL}")" "${OBJ_DIR}" "$(dirname "${OUT}")"
[ -f "${TARBALL}" ] || curl -fSL --retry 3 -o "${TARBALL}" \
    "https://codeload.github.com/jay-kumogata/InfoNES/tar.gz/${INFONES_COMMIT}"
echo "${INFONES_SHA256}  ${TARBALL}" | shasum -a 256 -c - >/dev/null || { echo "Error: ${TARBALL} checksum mismatch"; exit 1; }

# our changes to the core (PAL timing, ...): patches/infones/*.patch, part of the stamp
PATCHES=("${ROOT_DIR}"/patches/infones/*.patch)
STAMP="${INFONES_COMMIT} $(cat "${PATCHES[@]}" | shasum -a 256 | cut -c1-16)"
if [ ! -f "${SRC_DIR}/.version" ] || [ "$(cat "${SRC_DIR}/.version")" != "${STAMP}" ]; then
    rm -rf "${SRC_DIR}" "${ROOT_DIR}"/build/obj/infones*   # headers changed: every build variant
    mkdir -p "${SRC_DIR}" "${OBJ_DIR}"
    tar -xzf "${TARBALL}" -C "${SRC_DIR}" --strip-components 1
    for patch in "${PATCHES[@]}"; do
        patch -d "${SRC_DIR}" -p1 -s < "${patch}" || { echo "Error: ${patch} does not apply"; exit 1; }
    done
    # The APU rate is fixed at 44100 Hz (pAPU_QUALITY 3); 22050 Hz halves the sound
    # work on the 400 MHz XScale. Make it overridable (-DpAPU_QUALITY=2).
    sed -i '' 's/^#define pAPU_QUALITY 3$/#ifndef pAPU_QUALITY\
#define pAPU_QUALITY 3\
#endif/' "${SRC_DIR}/src/InfoNES_pAPU.h"
    grep -q '^#ifndef pAPU_QUALITY' "${SRC_DIR}/src/InfoNES_pAPU.h" || { echo "Error: cannot patch InfoNES_pAPU.h"; exit 1; }
    echo "${STAMP}" > "${SRC_DIR}/.version"
fi

echo "=== Compiling NES emulator (InfoNES ${INFONES_COMMIT:0:7}) ==="
CXXFLAGS=("${NES_OPT:--O3}" -fno-exceptions -fno-rtti -w -DpAPU_QUALITY=2 -D_REENTRANT
          -I"${SRC_DIR}/src" -I"${SDLINC}")
# Link order matters: the markers of infones_mark.cpp bracket the core's .data
# and .bss (save states). InfoNES_Mapper.cpp includes every mapper/*.cpp.
for m in BEGIN END; do
    CROSS_CXX=1 "${CXX}" "${CXXFLAGS[@]}" -DMARK_${m} -c "${APP_DIR}/infones_mark.cpp" -o "${OBJ_DIR}/mark_${m}.o"
done
OBJS=("${OBJ_DIR}/mark_BEGIN.o")
for src in "${SRC_DIR}"/src/InfoNES.cpp "${SRC_DIR}"/src/InfoNES_Mapper.cpp \
           "${SRC_DIR}"/src/InfoNES_pAPU.cpp "${SRC_DIR}"/src/K6502.cpp mark_END "${APP_DIR}/infones_zaurus.cpp"; do
    if [ "${src}" = mark_END ]; then OBJS+=("${OBJ_DIR}/mark_END.o"); continue; fi
    obj="${OBJ_DIR}/$(basename "${src%.cpp}").o"
    OBJS+=("${obj}")
    if [ ! -f "${obj}" ] || [ "${src}" -nt "${obj}" ] ||
        [[ "$src" == */infones_zaurus.cpp && ( "$ROOT_DIR/experimental/w100/game_video.h" -nt "$obj" ||
        "$ROOT_DIR/experimental/w100/pages.h" -nt "$obj" || "$ROOT_DIR/experimental/w100/bench.h" -nt "$obj" ) ]]; then
        CROSS_CXX=1 "${CXX}" "${CXXFLAGS[@]}" -c "${src}" -o "${obj}"
    fi
done
CROSS_CXX=1 "${CXX}" -o "${OUT}" "${OBJS[@]}" -lSDL -lpthread -lm -Wl,-rpath,/usr/pkg/lib
# the markers must bracket the core's globals (RAM, PPURAM) and not ours (NesPalette)
NM="${ROOT_DIR}/build/tools/bin/arm--netbsdelf-eabi-nm"
python3 -I "${ROOT_DIR}/scripts/lib/check_nes_markers.py" "${NM}" "${OUT}" \
    || { echo "Error: InfoNES globals are not between the save-state markers"; exit 1; }
cp "${OUT}" "${OBJ_DIR}/nes.unstripped"   # symbols for profiles (NES_PROFILE)
"${STRIP}" --strip-unneeded "${OUT}"
cp "${SRC_DIR}/LICENSE" "$(dirname "${OUT}")/LICENSE.infones"
ls -lh "${OUT}"
