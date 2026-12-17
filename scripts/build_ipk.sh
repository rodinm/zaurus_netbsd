#!/usr/bin/env bash
# scripts/build_ipk.sh — packages for the Sharp firmware (Settings -> ソフトウェアの追加/削除)
# that boot NetBSD from the CF card without a terminal (apps/sharp/netbsd-boot):
#   netbsd-boot_<v>_arm.ipk      "reTTYx Z860" icon in the Applications tab
#   netbsd-boot-now_<v>_arm.ipk  boots NetBSD a few seconds after it is installed
#                                (the installer runs as root, no su needed)
#   netbsd-autoboot_<v>_arm.ipk  boots NetBSD at every power-on when our card is in:
#                                /etc/rc.d/rc5.d/S07netbsd, right after the CF card
#                                service (S06pcmcia), before network, USB and Qtopia;
#                                removing the package undoes it (1.0 hooked qpe.sh,
#                                which runs later; 1.1 removes that hook)
# Output: build/ipk/. Format: gzipped tar of ./debian-binary, ./control.tar.gz,
# ./data.tar.gz, as the ipkg of the Sharp ROM expects.
set -euo pipefail
export COPYFILE_DISABLE=1           # no ._* AppleDouble files in the archives

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION=1.1
OUT_DIR="${ROOT_DIR}/build/ipk"
WORK="${ROOT_DIR}/build/obj/ipk"
QPE=home/QtPalmtop

mktar() {   # mktar <archive.tar.gz> <dir> <entries...>: ustar, owned by root
    local out="$1" dir="$2"; shift 2
    tar --format ustar --uid 0 --gid 0 --uname root --gname root --no-xattrs \
        -czf "${out}" -C "${dir}" "$@"
}

# 32x32 icon: orange NetBSD-style flag on a dark square
make_icon() {
    python3 -I - "$1" <<'PYEOF'
import struct, sys, zlib
W = H = 32
rows = []
for y in range(H):
    row = b"\x00"
    for x in range(W):
        if 6 <= x <= 8 and 4 <= y <= 28:
            px = (200, 200, 200)                    # pole
        elif 9 <= x <= 26 and 5 <= y <= 17 and (x - 9) < 18 - abs(y - 11) // 2:
            px = (249, 115, 22)                     # flag
        else:
            px = (15, 23, 42)
        row += bytes(px)
    rows.append(row)
def chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0)) \
    + chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b"")
open(sys.argv[1], "wb").write(png)
PYEOF
}

build_pkg() {   # build_pkg <name> <script name> <description> [postinst body] [prerm body]
    local name="$1" bin="$2" desc="$3" postinst="${4:-}" prerm="${5:-}"
    local d="${WORK}/${name}"
    rm -rf "${d}"
    mkdir -p "${d}/data/${QPE}/bin" "${d}/control"
    install -m 755 "${ROOT_DIR}/apps/sharp/netbsd-boot" "${d}/data/${QPE}/bin/${bin}"

    cat > "${d}/control/control" <<EOF
Package: ${name}
Version: ${VERSION}
Architecture: arm
Priority: optional
Section: Applications
Maintainer: reTTYx Z860
Description: ${desc}
EOF
    if [ -n "${postinst}" ]; then
        printf '#!/bin/sh\n%s\nexit 0\n' "${postinst}" > "${d}/control/postinst"
        chmod 755 "${d}/control/postinst"
    fi
    if [ -n "${prerm}" ]; then
        printf '#!/bin/sh\n%s\nexit 0\n' "${prerm}" > "${d}/control/prerm"
        chmod 755 "${d}/control/prerm"
    fi
    if [ "${name}" = netbsd-boot ]; then
        mkdir -p "${d}/data/${QPE}/apps/Applications" "${d}/data/${QPE}/pics"
        cat > "${d}/data/${QPE}/apps/Applications/netbsd.desktop" <<EOF
[Desktop Entry]
Comment=Boot reTTYx Z860 from the CF card
Exec=${bin}
Icon=netbsd
Type=Application
Name=reTTYx Z860
EOF
        make_icon "${d}/data/${QPE}/pics/netbsd.png"
    fi

    echo "2.0" > "${d}/debian-binary"
    (cd "${d}/control" && mktar ../control.tar.gz . ./*)
    (cd "${d}/data" && mktar ../data.tar.gz . ./home)
    mkdir -p "${OUT_DIR}"
    mktar "${OUT_DIR}/${name}_${VERSION}_arm.ipk" "${d}" ./debian-binary ./data.tar.gz ./control.tar.gz
    echo "built ${OUT_DIR}/${name}_${VERSION}_arm.ipk"
}

rm -f "${OUT_DIR}"/*.ipk        # no packages of an older version on the card
build_pkg netbsd-boot netbsd-boot "NetBSD launcher: boots NetBSD from the CF card"
build_pkg netbsd-boot-now netbsd-boot-now "Boots NetBSD from the CF card right after installation" \
    "( trap '' HUP; sleep 5; /${QPE}/bin/netbsd-boot-now ) </dev/null >/dev/null 2>&1 &"

# Autoboot: /etc/rc.d/rc5.d/S07netbsd (/etc is /home/etc, writable). The rc of
# the Sharp ROM runs it with "start" after S06pcmcia. Version 1.0 added a line
# to /home/QtPalmtop/qpe.sh instead (later in the start): removed here.
RC5=/etc/rc.d/rc5.d/S07netbsd
QPE_UNHOOK='Q=/home/QtPalmtop/qpe.sh
if grep -q netbsd-autoboot $Q; then
	if [ -f $Q.before-netbsd ]; then
		cat $Q.before-netbsd > $Q && rm -f $Q.before-netbsd
	else
		grep -v netbsd-autoboot $Q > $Q.new && cat $Q.new > $Q && rm -f $Q.new
	fi
fi'
AUTOBOOT_POSTINST="${QPE_UNHOOK}
cat > ${RC5} << 'EOF'
#!/bin/sh
# reTTYx Z860 (netbsd-autoboot.ipk): NetBSD from the CF card right after the card
# service, before network, USB and Qtopia; no card or NOAUTO on it: Sharp ROM
[ \"\$1\" = start ] && [ -x /home/QtPalmtop/bin/netbsd-autoboot ] && /home/QtPalmtop/bin/netbsd-autoboot
exit 0
EOF
chmod 755 ${RC5}"
AUTOBOOT_PRERM="rm -f ${RC5}
${QPE_UNHOOK}"
build_pkg netbsd-autoboot netbsd-autoboot "Boots NetBSD from the CF card at power-on (remove the card or add NOAUTO to stay in the Sharp ROM)" \
    "${AUTOBOOT_POSTINST}" "${AUTOBOOT_PRERM}"
