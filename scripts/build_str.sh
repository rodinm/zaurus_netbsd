#!/usr/bin/env bash
# Separate config overlay and objects. Never install into rootfs or the CF image.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
src=${STR_SRC:-$root/src}
out=$root/build/str
tools=$root/build/tools/bin
sys=$out/sys
mkdir -p "$sys/arch/zaurus/conf"
overlay() {
    local path
    for path in "$src/sys/$1"*; do
        case ${path##*/} in str.c|str_cpu.S|str_zapm.c) continue ;; esac
        [[ -e "$sys/$1${path##*/}" ]] || ln -s "$path" "$sys/$1"
    done
}
test -f "$src/sys/arch/zaurus/conf/files.zaurus"
overlay ''
overlay arch/
overlay arch/zaurus/
for f in "$src"/sys/arch/zaurus/conf/*; do
    [[ ! -f $f ]] || cp "$f" "$sys/arch/zaurus/conf/"
done
for dir in common external crypto; do
    [[ -e "$out/$dir" ]] || ln -s "$src/$dir" "$out/$dir"
done
cp config/ZAURUS_{C860,QEMU} "$sys/arch/zaurus/conf/"
cp experimental/str/ZAURUS_* "$sys/arch/zaurus/conf/"
cp experimental/str/str*.[cS] "$sys/arch/zaurus/"
sed 's@arch/zaurus/dev/zapm.c@arch/zaurus/str_zapm.c@' "$src/sys/arch/zaurus/conf/files.zaurus" > "$sys/arch/zaurus/conf/files.zaurus"
cat >> "$sys/arch/zaurus/conf/files.zaurus" <<'END'

file arch/zaurus/str.c
file arch/zaurus/str_cpu.S
END
if (( $# == 0 )); then set -- QEMU C860; fi
for machine in "$@"; do
    case $machine in QEMU|C860) ;; *) exit 2 ;; esac
    name=ZAURUS_${machine}_STR
    obj=$out/$name
    mkdir -p "$obj"
    "$tools/nbconfig" -s "$sys" -b "$obj" "$sys/arch/zaurus/conf/$name"
    (cd "$obj" && "$tools/nbmake-zaurus" -j "${JOBS:-6}" MAKEOBJDIR=. depend &&
        "$tools/nbmake-zaurus" -j "${JOBS:-6}" MAKEOBJDIR=. netbsd)
    if [[ $machine == C860 ]]; then
        limit=$(sed -n 's|^static u_int bsdimage\[\([0-9]*\)/sizeof(u_int)\];.*|\1|p' "$src/sys/arch/zaurus/stand/zbsdmod/zbsdmod.c")
        test "$(wc -c < "$obj/netbsd")" -lt "$limit"
    fi
    cp "$obj/netbsd" "$out/netbsd-$name"
done
