#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
target=${1:-C860_W100}
case "$target" in
C860_W100) kernel=C860_STR_W100; flags= ;;
QEMU) kernel=QEMU_STR; flags=-DW28_SIM ;;
QEMU_LOST) [[ ${W31:-} == yes ]] || exit 2
    kernel=QEMU_STR; flags="-DW28_SIM -DSIM_CF_LOST" ;;
QEMU_VETO) kernel=QEMU_STR; flags="-DW28_SIM -DSIM_W29_VETO" ;;
*) exit 2 ;;
esac
lab=30
tag=w30cf
if [[ ${W31:-} == yes ]]; then lab=31; tag=w31; fi
out=build/$tag/$target
mkdir -p "$out/root"/{cf,dev,sbin}
if [[ ${REUSE30CF:-no} != yes ]]; then
    base=${target%_VETO}
    W30_CF=yes bash scripts/build_str.sh "${base%_LOST}"
fi
scripts/cross-cc.sh -static -Os -Wall -Werror -s $flags -DWLAB=$lab -DW30_CF experimental/w28/init.c -o "$out/root/sbin/init"
cat >"$out/spec" <<'SPEC'
/set uid=0 gid=0 mode=0755 type=dir
.
./dev
./dev/console type=char device=netbsd,2,0 mode=0600
./dev/rwd0d type=char device=netbsd,16,3 mode=0400
./dev/wd0e type=block device=netbsd,16,4 mode=0600
SPEC
build/tools/bin/nbmakefs -t ffs -B le -s 1048576 -o version=1,bsize=4096,fsize=512 -F "$out/spec" "$out/md.img" "$out/root"
cp "build/str/netbsd-ZAURUS_${kernel}_RAM${lab}CF" "$out/netbsd.$tag"
build/tools/bin/arm--netbsdelf-eabi-mdsetimage -v "$out/netbsd.$tag" "$out/md.img"
test "$(wc -c < "$out/netbsd.$tag")" -lt 5242880
