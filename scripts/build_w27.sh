#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
target=${1:-C860_W100}
case "$target" in
C860_W100) kernel=C860_STR_W100; flags= ;;
QEMU) kernel=QEMU_STR; flags=-DW27_SIM ;;
*) exit 2 ;;
esac
out=build/w27/$target
mkdir -p "$out/root"/{dev,sbin}
if [[ ${REUSE27:-no} != yes ]]; then RAM27=yes bash scripts/build_str.sh "$target"; fi
scripts/cross-cc.sh -static -Os -Wall -Werror -s $flags experimental/w27/init.c -o "$out/root/sbin/init"
cat >"$out/spec" <<'SPEC'
/set uid=0 gid=0 mode=0755 type=dir
.
./dev
./dev/console type=char device=netbsd,2,0 mode=0600
SPEC
build/tools/bin/nbmakefs -t ffs -B le -s 1048576 -o version=1,bsize=4096,fsize=512 -F "$out/spec" "$out/md.img" "$out/root"
cp "build/str/netbsd-ZAURUS_${kernel}_RAM27" "$out/netbsd.w27"
build/tools/bin/arm--netbsdelf-eabi-mdsetimage -v "$out/netbsd.w27" "$out/md.img"
test "$(wc -c < "$out/netbsd.w27")" -lt 5242880
