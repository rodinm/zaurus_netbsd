#!/usr/bin/env bash
# scripts/04_build_libs.sh — third-party libraries for games, cross-built for NetBSD/zaurus.
#   SDL 1.2.15  wscons (framebuffer, no X) and X11 video, NetBSD audio
#   SDL2 2.30.9 X11 video, NetBSD audio
# Both with patches/sdl: their X11 drivers write the changed lines of a window
# straight into the frame buffer when they can (SDL_zaurusfb.c).
# Installed with prefix /usr/pkg into build/pkgroot (copied into the image by
# 02_create_image.sh) and into build/sysroot (headers and libraries for building games).
# Usage: ./scripts/04_build_libs.sh [sdl12|sdl2 ...]   (default: all)
set -euo pipefail
# The macOS default stack can crash cross-cc1 on SDL_audiocvt.c.
if [[ $(uname -s) == Darwin ]]; then ulimit -S -s "$(ulimit -H -s)"; fi
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DL_DIR="${ROOT_DIR}/downloads/libs"
WORK_DIR="${ROOT_DIR}/build/libs"
PKGROOT="${ROOT_DIR}/build/pkgroot"
SYSROOT="${ROOT_DIR}/build/sysroot"
TOOLS_BIN="${ROOT_DIR}/build/tools/bin"
HOST=arm--netbsdelf-eabi
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

LIBS=("$@")
[ ${#LIBS[@]} -gt 0 ] || LIBS=(sdl12 sdl2)

[ -f "${SYSROOT}/.done" ] || { echo "Error: no sysroot, run ./scripts/04_make_sysroot.sh"; exit 1; }
if [[ ${W100_SDL_TRIAL:-0} == 1 ]]; then
    WORK_DIR="$ROOT_DIR/build/w100/sdl-build"
    PKGROOT="$ROOT_DIR/build/w100/sdl"
fi
mkdir -p "${DL_DIR}" "${WORK_DIR}" "${PKGROOT}"

# Cross environment for autoconf projects
export CC="${ROOT_DIR}/scripts/cross-cc.sh"
export CXX="${ROOT_DIR}/scripts/cross-c++.sh"
export AR="${TOOLS_BIN}/${HOST}-ar" RANLIB="${TOOLS_BIN}/${HOST}-ranlib" STRIP="${TOOLS_BIN}/${HOST}-strip"
export NM="${TOOLS_BIN}/${HOST}-nm" OBJDUMP="${TOOLS_BIN}/${HOST}-objdump"
export CFLAGS="-O2" CXXFLAGS="-O2"
# libtool only sees library paths given on its command line (not the ones inside
# cross-cc.sh), and its file-format check of dependencies does not work across
# hosts: without these it silently builds static libraries only.
export LDFLAGS="-L${SYSROOT}/usr/X11R7/lib -L${SYSROOT}/usr/pkg/lib"
export lt_cv_deplibs_check_method=pass_all
export PKG_CONFIG_SYSROOT_DIR="${SYSROOT}"
export PKG_CONFIG_LIBDIR="${SYSROOT}/usr/X11R7/lib/pkgconfig:${SYSROOT}/usr/lib/pkgconfig:${SYSROOT}/usr/pkg/lib/pkgconfig"

fetch() {   # fetch <url> <sha256>
    local url="$1" sum="$2" file="${DL_DIR}/$(basename "$1")"
    [ -f "${file}" ] || curl -fSL --retry 3 -o "${file}" "${url}"
    echo "${sum}  ${file}" | shasum -a 256 -c - >/dev/null || { echo "Error: checksum mismatch for ${file}"; exit 1; }
    echo "${file}"
}

unpack() {  # unpack <tarball> -> prints source dir
    local tarball="$1" dir="${WORK_DIR}/$(basename "${1%.tar.gz}")"
    rm -rf "${dir}"
    tar -xzf "${tarball}" -C "${WORK_DIR}"
    echo "${dir}"
}

add_zaurusfb() {   # add_zaurusfb <patch name>: direct frame-buffer output (patches/sdl)
    cp "${ROOT_DIR}"/patches/sdl/SDL_zaurusfb.[ch] src/video/x11/
    cp "$ROOT_DIR"/experimental/w100/{game_video,bench,pages}.h src/video/x11/
    cp "$ROOT_DIR/patches/sdl/w100_present.inc" src/video/x11/
    export CFLAGS="$CFLAGS -DZAURUS_W100_SDL"
    patch -p1 -s < "${ROOT_DIR}/patches/sdl/$1" || { echo "Error: patches/sdl/$1 does not apply"; exit 1; }
}

install_to_sysroot() {
    # The sysroot needs the headers and link-time libraries for building games.
    mkdir -p "${SYSROOT}/usr/pkg"
    cp -Rp "${PKGROOT}/usr/pkg/." "${SYSROOT}/usr/pkg/"
}

build_sdl2() {
    local src
    src="$(unpack "$(fetch https://www.libsdl.org/release/SDL2-2.30.9.tar.gz \
        24b574f71c87a763f50704bbb630cbe38298d544a1f890f099a4696b1d6beba4)")"
    cd "${src}"
    add_zaurusfb sdl2-x11-zaurusfb.patch
    ./configure --host=${HOST} --prefix=/usr/pkg \
        --disable-static --enable-shared \
        --enable-video-x11 --disable-x11-shared \
        --disable-video-opengl --disable-video-opengles --disable-video-vulkan \
        --disable-video-wayland --disable-video-kmsdrm --disable-video-offscreen \
        --disable-render-d3d \
        --disable-joystick --disable-haptic --disable-sensor --disable-hidapi \
        --disable-pulseaudio --disable-pipewire --disable-jack --disable-sndio \
        --disable-esd --disable-arts --disable-nas --disable-alsa --disable-oss \
        --disable-libudev --disable-dbus --disable-ime --disable-ibus --disable-fcitx \
        --disable-video-x11-xinput --disable-video-x11-xrandr --disable-video-x11-scrnsaver \
        --disable-video-x11-xshape --disable-video-x11-xfixes \
        > "${WORK_DIR}/sdl2-configure.log" 2>&1 || { tail -30 "${WORK_DIR}/sdl2-configure.log"; exit 1; }
    make -j"${JOBS}" > "${WORK_DIR}/sdl2-build.log" 2>&1 || { tail -30 "${WORK_DIR}/sdl2-build.log"; exit 1; }
    make install DESTDIR="${PKGROOT}" > /dev/null
    echo "SDL2: $(grep -E '^(Video|Audio) drivers' "${WORK_DIR}/sdl2-configure.log" | tr -s ' ' | tr '\n' ';')"
}

build_sdl12() {
    local src
    src="$(unpack "$(fetch https://www.libsdl.org/release/SDL-1.2.15.tar.gz \
        d6d316a793e5e348155f0dd93b979798933fb98aa1edebcc108829d6474aad00)")"
    cd "${src}"
    # 2012 config.sub does not know earm/eabi NetBSD triples; use SDL2's newer one.
    cp "${WORK_DIR}/SDL2-2.30.9/build-scripts/config.sub" build-scripts/config.sub 2>/dev/null \
        || curl -fsSL -o build-scripts/config.sub "https://git.savannah.gnu.org/cgit/config.git/plain/config.sub"
    add_zaurusfb sdl12-x11-zaurusfb.patch
    ./configure --host=${HOST} --prefix=/usr/pkg \
        --disable-static --enable-shared \
        --enable-video-wscons --enable-video-x11 --disable-x11-shared \
        --disable-video-opengl --disable-video-dga --disable-dga \
        --disable-cdrom --disable-joystick \
        --disable-esd --disable-pulseaudio --disable-arts --disable-nas --disable-alsa \
        --disable-oss \
        > "${WORK_DIR}/sdl12-configure.log" 2>&1 || { tail -30 "${WORK_DIR}/sdl12-configure.log"; exit 1; }
    make -j"${JOBS}" > "${WORK_DIR}/sdl12-build.log" 2>&1 || { tail -30 "${WORK_DIR}/sdl12-build.log"; exit 1; }
    make install DESTDIR="${PKGROOT}" > /dev/null
    echo "SDL 1.2: built"
}

# A library is rebuilt only when this script or patches/sdl changed after its
# last build or its files are gone from build/pkgroot.
up_to_date() {   # up_to_date <name> <a file it installs>
    local f
    [ -f "${WORK_DIR}/.$1.done" ] && [ -e "${PKGROOT}/usr/pkg/lib/$2" ] || return 1
    for f in "${BASH_SOURCE[0]}" "${ROOT_DIR}"/patches/sdl/* "${ROOT_DIR}"/experimental/w100/*.h; do
        [ "${WORK_DIR}/.$1.done" -nt "${f}" ] || return 1
    done
}

if [[ ${W100_SDL_TRIAL:-0} == 1 ]]; then
    if [[ ${1:-} == sdl2 ]]; then ( build_sdl2 ); exit 0; fi
    tar -xzf "$(fetch https://www.libsdl.org/release/SDL2-2.30.9.tar.gz \
        24b574f71c87a763f50704bbb630cbe38298d544a1f890f099a4696b1d6beba4)" \
        -C "$WORK_DIR" SDL2-2.30.9/build-scripts/config.sub
    ( build_sdl12 )
    exit 0
fi
for lib in "${LIBS[@]}"; do
    case "${lib}" in
    sdl2)  so=libSDL2.so ;;
    sdl12) so=libSDL.so ;;
    *) echo "Unknown library: ${lib}"; exit 1 ;;
    esac
    if up_to_date "${lib}" "${so}"; then
        echo "${lib}: up to date"
        continue
    fi
    case "${lib}" in
    sdl2)  ( build_sdl2 ) ;;
    # SDL 1.2 borrows SDL2's newer config.sub
    sdl12) ( [ -d "${WORK_DIR}/SDL2-2.30.9" ] || ( build_sdl2 ); build_sdl12 ) ;;
    esac
    touch "${WORK_DIR}/.${lib}.done"
done
install_to_sysroot
echo "=== Libraries in ${PKGROOT}/usr/pkg ==="
ls "${PKGROOT}/usr/pkg/lib" | grep -E '\.so' || true
