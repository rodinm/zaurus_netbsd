#!/usr/bin/env bash
# Separate config overlay and objects. Never install into rootfs or the CF image.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
src=${STR_SRC:-$root/src}
out=$root/build/str
if [[ ${1:-} == C860_W100 ]]; then
    [[ $# == 1 ]] || exit 2
    out=$(mktemp -d /private/tmp/str-w100.XXXXXXXX)
    trap 'rm -rf "$out"' EXIT
fi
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
# A fresh W100 overlay cannot rely on a previous STR build's patched dev/.
# Materialize a private driver for both kernels, never edit the source tree.
z="$sys/arch/zaurus"
power="$src/sys/arch/zaurus/dev/zapm.c"
if grep -Fq 'ZAURUS_ISC860 ? high : !high' "$power"; then
    cp "$power" "$z/str_power.c.new"
else
    patch -s -F 0 -o "$z/str_power.c.new" "$power" < patches/kernel-zaurus-c860-zapm-ac.patch
fi
grep -Fq 'ZAURUS_ISC860 ? high : !high' "$z/str_power.c.new"
grep -Fq 'sc->sc_temp < 0' "$z/str_power.c.new"
mv "$z/str_power.c.new" "$z/str_power.c"
sed -i '' 's@<zaurus/dev/zapm.c>@"str_power.c"@' "$z/str_zapm.c"
grep -Fq '#include "str_power.c"' "$z/str_zapm.c"
python3 tests/c860_ac.py "$z/str_power.c"
patch -s -o "$sys/arch/zaurus/str_zkbd.c.new" "$src/sys/arch/zaurus/dev/zkbd.c" < experimental/str/zkbd.patch
mv "$sys/arch/zaurus/str_zkbd.c.new" "$sys/arch/zaurus/str_zkbd.c"
sed 's@arch/zaurus/dev/zkbd.c@arch/zaurus/str_zkbd.c@;s@arch/zaurus/dev/zapm.c@arch/zaurus/str_zapm.c@' "$src/sys/arch/zaurus/conf/files.zaurus" > "$sys/arch/zaurus/conf/files.zaurus"
cat >> "$sys/arch/zaurus/conf/files.zaurus" <<'END'

file arch/zaurus/str.c
file arch/zaurus/str_cpu.S
END
if (( $# == 0 )); then set -- QEMU C860; fi
for machine in "$@"; do
    case $machine in
        QEMU|C860) ;;
        C860_W100)
            machine=C860
            cp experimental/w100/*.h "$sys/arch/zaurus/"
            python3 experimental/w100/overlay.py "$src/sys/arch/zaurus" "$sys/arch/zaurus"
            ;;
        *) exit 2 ;;
    esac
    name=ZAURUS_${machine}_STR
    if [[ $1 == C860_W100 ]]; then name=${name}_W100; fi
    obj=$out/$name
    mkdir -p "$obj"
    "$tools/nbconfig" -s "$sys" -b "$obj" "$sys/arch/zaurus/conf/$name"
    (cd "$obj" && "$tools/nbmake-zaurus" -j "${JOBS:-6}" MAKEOBJDIR=. depend &&
        "$tools/nbmake-zaurus" -j "${JOBS:-6}" MAKEOBJDIR=. netbsd)
    if [[ $machine == C860 ]]; then
        limit=$(sed -n 's|^static u_int bsdimage\[\([0-9]*\)/sizeof(u_int)\];.*|\1|p' "$src/sys/arch/zaurus/stand/zbsdmod/zbsdmod.c")
        test "$(wc -c < "$obj/netbsd")" -lt "$limit"
    fi
    mkdir -p "$root/build/str"
    cp "$obj/netbsd" "$root/build/str/netbsd-$name"
done
