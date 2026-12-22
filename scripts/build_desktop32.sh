#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
b=build/d32/pkg/inbox/update
mkdir -p "$b/usr/bin" "$b/etc"
for a in pda_home pda_files pda_personal pda_library pda_games pda_draw pda_settings pda_media pda_maps pda_unix power_lab pda_idle; do
    lib=
    case $a in
        pda_home) lib=-lsqlite3;;
        pda_draw) lib="-lsqlite3 -lz";;
        pda_maps) lib="-lsqlite3 -lexpat -lm";;
        pda_unix) lib="-llua -larchive -lm";;
        pda_media|pda_personal) lib="-lsqlite3 -lm";;
        pda_library) lib="-lsqlite3 -lexpat -larchive -lm";;
        pda_idle) lib="-lXss -lXext";;
    esac
    dir=pda; [ "$a" != pda_idle ] || dir=pda_idle
    case $a in pda_maps|pda_unix) dir=unix;; esac
    scripts/cross-cc.sh -O2 -Wall -Werror "apps/$dir/$a.c" -o "$b/usr/bin/$a" -lX11 $lib
    build/tools/bin/arm--netbsdelf-eabi-strip --strip-unneeded "$b/usr/bin/$a"
done
cp apps/pda/pda-ksh "$b/etc/"
cp apps/tools/pda-power apps/tools/pda-sd apps/tools/pda-session "$b/usr/bin/"
scripts/build_terminal.sh
cp build/native/rettyx-term apps/pda/pda-term apps/pda/pda-shell "$b/usr/bin/"
mkdir -p "$b/usr/share/pocket" "$b/etc/rc.d"
sed -n '/^cat .*ROOTFS_DIR}\/etc\/rc.d\/exchange"$/,/^EOF$/p' scripts/02_create_image.sh |
    sed '1d;$d' > "$b/etc/rc.d/exchange"
grep -q '^exchange_stop()' "$b/etc/rc.d/exchange"
sh -n "$b/etc/rc.d/exchange"
cp apps/unix/*.lua "$b/usr/share/pocket/"
cp apps/pda/pda-tmux.conf "$b/etc/"
mkdir -p "$b/etc/powerd/scripts" "$b/usr/share/doc/zaurus_os"
cp apps/tools/power_button "$b/etc/powerd/scripts/"
cp build/native/libvterm-0.3.3/LICENSE "$b/usr/share/doc/zaurus_os/libvterm-license.txt"
python3 - <<'PY'
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
root = Path("build/d32/pkg")
with ZipFile("build/rettyx-desktop32.zip","w",ZIP_DEFLATED) as z:
    for path in sorted((root/"inbox/update").rglob("*")):
        if path.is_file() and not path.name.startswith("."):
            z.write(path,path.relative_to(root))
PY
