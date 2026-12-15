#!/usr/bin/env bash
# scripts/build_doom.sh — doomgeneric (third_party) + Zaurus X11 backend (apps/doom)
# built with scripts/cross-cc.sh; installs into build/rootfs/games/doom (or $ROOTFS_DIR).
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DOOM_DIR="${ROOT_DIR}/third_party/doomgeneric/doomgeneric"
APP_DIR="${ROOT_DIR}/apps/doom"
OBJ_DIR="${ROOT_DIR}/build/obj/doom-cmap256"   # objects depend on the defines below
BIN_DIR="${ROOTFS_DIR:-${ROOT_DIR}/build/rootfs}/games/doom"
CC="${ROOT_DIR}/scripts/cross-cc.sh"
STRIP="${ROOT_DIR}/build/tools/bin/arm--netbsdelf-eabi-strip"

[ -d "${DOOM_DIR}" ] || { echo "Error: ${DOOM_DIR} missing, see third_party/README.md"; exit 1; }
mkdir -p "${OBJ_DIR}" "${BIN_DIR}"

echo "=== Compiling Doom for Sharp Zaurus (NetBSD/earm) ==="

SRC_FILES=(
    dummy.c am_map.c doomdef.c doomstat.c dstrings.c d_event.c d_items.c d_iwad.c
    d_loop.c d_main.c d_mode.c d_net.c f_finale.c f_wipe.c g_game.c hu_lib.c
    hu_stuff.c info.c i_cdmus.c i_endoom.c i_joystick.c i_scale.c
    i_system.c i_timer.c memio.c m_argv.c m_bbox.c m_cheat.c m_config.c
    m_controls.c m_fixed.c m_menu.c m_misc.c m_random.c p_ceilng.c p_doors.c
    p_enemy.c p_floor.c p_inter.c p_lights.c p_map.c p_maputl.c p_mobj.c
    p_plats.c p_pspr.c p_saveg.c p_setup.c p_sight.c p_spec.c p_switch.c
    p_telept.c p_tick.c p_user.c r_bsp.c r_data.c r_draw.c r_main.c r_plane.c
    r_segs.c r_sky.c r_things.c sha1.c sounds.c statdump.c st_lib.c st_stuff.c
    s_sound.c tables.c v_video.c wi_stuff.c w_checksum.c w_file.c w_main.c
    w_wad.c z_zone.c w_file_stdc.c i_input.c i_video.c doomgeneric.c
)

# Doom's native 320x200 in 256 colours: our backend doubles it while writing
# into the frame buffer (apps/doom/doomgeneric_zaurus.c)
DEFS=(-DNORMALUNIX -D_DEFAULT_SOURCE -DCMAP256 -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200)
OBJS=()
compile() {
    local src="$1" obj="${OBJ_DIR}/$(basename "${1%.c}").o"
    OBJS+=("${obj}")
    if [ ! -f "${obj}" ] || [ "${src}" -nt "${obj}" ] ||
        [[ "$src" == */doomgeneric_zaurus.c && ( "$ROOT_DIR/experimental/w100/game_video.h" -nt "$obj" ||
        "$ROOT_DIR/experimental/w100/pages.h" -nt "$obj" || "$ROOT_DIR/experimental/w100/bench.h" -nt "$obj" ) ]]; then
        "${CC}" -O2 -w "${DEFS[@]}" -I"${DOOM_DIR}" -c "${src}" -o "${obj}"
    fi
}
for src in "${SRC_FILES[@]}"; do compile "${DOOM_DIR}/${src}"; done
compile "${APP_DIR}/doomgeneric_zaurus.c"
compile "${APP_DIR}/i_sound_zaurus.c"     # sound effects via /dev/audio, instead of i_sound.c (SDL_mixer)

echo "Linking doomgeneric..."
"${CC}" -o "${BIN_DIR}/doomgeneric" "${OBJS[@]}" -lX11 -lm
"${STRIP}" --strip-unneeded "${BIN_DIR}/doomgeneric"

cp "${DOOM_DIR}/../LICENSE" "${BIN_DIR}/LICENSE.doomgeneric"   # GPLv2

# The game data (an IWAD) is not part of the program: scripts/02_create_image.sh
# puts the owner's doom1.wad (gamedata/doom, home build) or Freedoom (public build)
# next to it.
echo "=== Doom built ==="
ls -lh "${BIN_DIR}/doomgeneric"
