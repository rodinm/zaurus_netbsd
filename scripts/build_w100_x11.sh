#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out="$PWD/build/w100"
src="$out/xsrc"
x="$PWD/experimental/w100/x11"
inc="$PWD/build/sysroot/usr/X11R7/include"
mkdir -p "$src"
(cd "$src"
while read -r hash name; do
    if [[ ! -f $name ]]; then
        curl -fsSL "https://raw.githubusercontent.com/NetBSD/xsrc/netbsd-10/external/mit/xf86-video-wsfb/dist/src/$name" -o "$name"
    fi
done < "$x/SHA256"
shasum -a 256 -c "$x/SHA256")
sed '/^#include "wsfb.h"/a\
#include "exa.inc"
 /pScreen->CloseScreen = WsfbCloseScreen;/a\
    wx_init(pScreen,pScrn,fPtr);
 /TRACE_ENTER("WsfbCloseScreen");/a\
    wx_fini(pScreen,fPtr);
' "$src/wsfb_driver.c" > "$out/wsfb.c"
printf '#include "xorg-server.h"\n#undef XFreeXDGA\n' > "$out/wsfb-config.h"
flags=(-O2 -fPIC -shared -I"$src" -I"$x" -isystem "$inc/xorg" -isystem "$inc/pixman-1" -include "$out/wsfb-config.h"
       -DPACKAGE_VERSION_MAJOR=0 -DPACKAGE_VERSION_MINOR=4 -DPACKAGE_VERSION_PATCHLEVEL=0)
scripts/cross-cc.sh "${flags[@]}" "$out/wsfb.c" "$src/wsfb_cursor.c" -o "$out/wsfb_drv.so"
scripts/cross-cc.sh "${flags[@]}" -DW100_X_MOCK "$out/wsfb.c" "$src/wsfb_cursor.c" -o "$out/mock.so"
scripts/cross-cc.sh "${flags[@]}" -DW100_X_MOCK -DW100_X_REJECT "$out/wsfb.c" "$src/wsfb_cursor.c" -o "$out/reject.so"
scripts/cross-cc.sh -O2 -Wall -Werror tests/w100_xclient.c -o "$out/xcheck" -lX11
# Separate module path for a trial X server. Do not replace the bundled wsfb.
mkdir -p "$out/x11/drivers"
cp "$out/wsfb_drv.so" "$out/x11/drivers/"
if [[ -f build/rootfs/etc/X11/xorg.conf.c860 ]]; then
    awk '{print} /Driver[[:space:]]+"wsfb"/ {print "    Option \"ShadowFB\" \"false\""}' \
        build/rootfs/etc/X11/xorg.conf.c860 > "$out/x11/xorg.conf.w100"
fi
