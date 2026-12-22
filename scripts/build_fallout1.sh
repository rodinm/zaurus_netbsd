#!/usr/bin/env bash
# scripts/build_fallout1.sh — Fallout Community Edition (fallout1-ce, C++17 + SDL2,
# Sustainable Use License: non-commercial use, the license goes along) for the Zaurus,
# with its two small C libraries adecode (ACM sound) and fpattern, fetched here into
# third_party/ at the commits fallout1-ce's CMake files pin. Built without CMake from
# the source list in its CMakeLists.txt, with our changes (patches/fallout1/*.patch,
# marked "zaurus_os" as the license asks). Installs build/rootfs/usr/pkg/bin/fallout1-ce
# (the game data — master.dat, critter.dat, data/ of one's own copy — goes to
# /games/fallout1, see scripts/02_create_image.sh). Needs the sysroot and SDL2.
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# name commit sha256 of github.com/alexbatalov/<name>/archive/<commit>.tar.gz
DEPS=(
    "fallout1-ce 0609bcfd0ec40ff0571d0f57fab2821eb461dc8b 3418581734306780551e220e2311cefa26e502599ebf2733826421a4170ceb14"
    "adecode e4a8b0f3b66826e0b7779a25d79df8497f8f8087 9b532446543ae6f39370688c90a4df0951828573f1082f5004f76f76d278c081"
    "fpattern 8523173ec252c3b796fcdfca0fcc6329642fbbe3 20718b12387482ca0f8fdb9da129b8c876dd9cd5086ba4ed1d45e5ef57c06bfc"
)
OBJ_DIR="${ROOT_DIR}/build/obj/fallout1"
OUT="${ROOTFS_DIR:-${ROOT_DIR}/build/rootfs}/usr/pkg/bin/fallout1-ce"
CC="${ROOT_DIR}/scripts/cross-cc.sh"
STRIP="${ROOT_DIR}/build/tools/bin/arm--netbsdelf-eabi-strip"
SDLINC="${ROOT_DIR}/build/sysroot/usr/pkg/include/SDL2"

PATCHES=("${ROOT_DIR}"/patches/fallout1/*.patch)

mkdir -p "${ROOT_DIR}/downloads/libs" "${OBJ_DIR}" "$(dirname "${OUT}")"
for dep in "${DEPS[@]}"; do
    read -r name commit sha <<< "${dep}"
    tarball="${ROOT_DIR}/downloads/libs/${name}-${commit:0:12}.tar.gz"
    src="${ROOT_DIR}/third_party/${name}"
    stamp="${commit}"       # our patches are part of fallout1-ce's stamp
    [ "${name}" = fallout1-ce ] && stamp="${commit} $(cat "${PATCHES[@]}" | shasum -a 256 | cut -c1-16)"
    [ -f "${tarball}" ] || curl -fSL --retry 3 -o "${tarball}" \
        "https://github.com/alexbatalov/${name}/archive/${commit}.tar.gz"
    echo "${sha}  ${tarball}" | shasum -a 256 -c - >/dev/null || { echo "Error: ${tarball} checksum mismatch"; exit 1; }
    if [ ! -f "${src}/.version" ] || [ "$(cat "${src}/.version")" != "${stamp}" ]; then
        rm -rf "${src}" "${OBJ_DIR}"
        mkdir -p "${src}" "${OBJ_DIR}"
        tar -xzf "${tarball}" -C "${src}" --strip-components 1
        if [ "${name}" = fallout1-ce ]; then
            for patch in "${PATCHES[@]}"; do
                patch -d "${src}" -p1 -s < "${patch}" || { echo "Error: ${patch} does not apply"; exit 1; }
            done
        fi
        echo "${stamp}" > "${src}/.version"
    fi
done
F1="${ROOT_DIR}/third_party/fallout1-ce"

echo "=== Compiling Fallout CE ($(cut -c1-7 "${F1}/.version")) ==="
# -fsigned-char: written for x86, where char is signed (on ARM it is unsigned)
CFLAGS=(-O2 -DNDEBUG -D_REENTRANT -w -fsigned-char
        -I"${F1}/src" -I"${ROOT_DIR}/third_party/adecode/include"
        -I"${ROOT_DIR}/third_party/fpattern/include" -I"${SDLINC}")
# the engine's sources as listed in CMakeLists.txt (iOS/Android/Windows parts are
# added there under conditions, with other names), then the two libraries
SRCS=($(grep -o '"src/[^"]*\.cc"' "${F1}/CMakeLists.txt" | tr -d '"' | grep -v '/platform/'))
SRCS=("${SRCS[@]/#/${F1}/}" "${ROOT_DIR}/third_party/adecode/src/adecode.c"
      "${ROOT_DIR}/third_party/fpattern/src/fpattern.c")
compile() {     # compile <source>: object in OBJ_DIR, rebuilt when the source is newer
    local src="$1" obj
    obj="${OBJ_DIR}/$(echo "${src#${ROOT_DIR}/third_party/}" | tr / _).o"
    if [ ! -f "${obj}" ] || [ "${src}" -nt "${obj}" ]; then
        case "${src}" in
        *.cc) CROSS_CXX=1 "${CC}" -std=c++17 "${CFLAGS[@]}" -c "${src}" -o "${obj}" || return 1 ;;
        # fpattern knows Unix by __unix, which NetBSD's gcc does not define (only __unix__)
        *)    "${CC}" -std=c99 -D__unix=1 "${CFLAGS[@]}" -c "${src}" -o "${obj}" || return 1 ;;
        esac
    fi
    echo "${obj}"
}
export -f compile
export CC ROOT_DIR OBJ_DIR
export CFLAGS_STR="${CFLAGS[*]}"
OBJS=()
for src in "${SRCS[@]}"; do OBJS+=("${OBJ_DIR}/$(echo "${src#${ROOT_DIR}/third_party/}" | tr / _).o"); done
printf '%s\n' "${SRCS[@]}" | xargs -P "${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 4)}" -I{} bash -c \
    'CFLAGS=(${CFLAGS_STR}); compile "{}" >/dev/null'
CROSS_CXX=1 "${CC}" -o "${OUT}" "${OBJS[@]}" -lSDL2 -lpthread -lm -Wl,-rpath,/usr/pkg/lib
cp "${OUT}" "${OBJ_DIR}/fallout1-ce.unstripped"
"${STRIP}" --strip-unneeded "${OUT}"
mkdir -p "${ROOTFS_DIR:-${ROOT_DIR}/build/rootfs}/usr/pkg/share/doc/fallout1-ce"
cp "${F1}/LICENSE.md" "${ROOTFS_DIR:-${ROOT_DIR}/build/rootfs}/usr/pkg/share/doc/fallout1-ce/LICENSE.md"
for lib in adecode fpattern; do
    cp "${ROOT_DIR}/third_party/${lib}/LICENSE" "${ROOTFS_DIR:-${ROOT_DIR}/build/rootfs}/usr/pkg/share/doc/fallout1-ce/LICENSE.${lib}"
done
ls -lh "${OUT}"
