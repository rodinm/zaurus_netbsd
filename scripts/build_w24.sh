#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
target=${1:-C860_W100}
case "$target" in
C860_W100) kernel=C860_STR_W100; flags= ;;
QEMU) kernel=QEMU_STR; flags=-DW24_SIM ;;
*) exit 2 ;;
esac
out=build/w24/$target
mkdir -p "$out/root"/{cf,dev,sbin}
if [[ ${REUSE24:-no} != yes ]]; then RAM24=yes bash scripts/build_str.sh "$target"; fi
scripts/cross-cc.sh -static -Os -Wall -Werror -s $flags experimental/w24/init.c -o "$out/root/sbin/init"
cat >"$out/spec" <<'SPEC'
/set uid=0 gid=0 mode=0755 type=dir
.
./dev
./dev/console type=char device=netbsd,2,0 mode=0600
./dev/rwd0d type=char device=netbsd,16,3 mode=0400
./dev/wd0e type=block device=netbsd,16,4 mode=0600
SPEC
build/tools/bin/nbmakefs -t ffs -B le -s 1048576 -o version=1,bsize=4096,fsize=512 -F "$out/spec" "$out/md.img" "$out/root"
cp "build/str/netbsd-ZAURUS_${kernel}_RAM24" "$out/netbsd.w24"
build/tools/bin/arm--netbsdelf-eabi-mdsetimage -v "$out/netbsd.w24" "$out/md.img"
test "$(wc -c < "$out/netbsd.w24")" -lt 5242880
