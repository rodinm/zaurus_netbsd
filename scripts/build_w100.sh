#!/usr/bin/env bash
# Build a disposable kernel, never replace the STR or production kernel.
set -euo pipefail
cd "$(dirname "$0")/.."
src=${W100_SRC:-$PWD/src}
out=$PWD/build/w100
tools=$PWD/build/tools/bin
work=$(mktemp -d /private/tmp/w100.XXXXXXXX)
trap 'rm -rf "$work"' EXIT
mkdir -p "$out" "$work/sys/arch/zaurus/conf"
z=$work/sys/arch/zaurus
base=$src/sys/arch/zaurus
test -f "$base/dev/w100.c"
for path in '' sys/ sys/arch/ sys/arch/zaurus/; do
    for f in "$src/$path"*; do
        name=${f##*/}
        if [[ -z $path && $name != common && $name != external && $name != crypto ]]; then continue; fi
        [[ -e "$work/$path$name" ]] || ln -s "$f" "$work/$path$name"
    done
done
for f in "$base"/conf/*; do [[ ! -f $f ]] || cp "$f" "$z/conf/"; done
cp experimental/w100/*.h "$z/"
sed 's/ZAURUS_C860"/ZAURUS_C860_W100"/' config/ZAURUS_C860 >"$z/conf/ZAURUS_C860_W100"
sed 's@arch/zaurus/dev/w100[.]c@arch/zaurus/w100_test.c@' "$base/conf/files.zaurus" >"$z/conf/files.zaurus"
# Cached source trees from before the AC fix must not regress charging.
if ! grep -q 'ZAURUS_ISC860 ? high' "$base/dev/zapm.c"; then
    patch -s -o "$z/w100_power.c" "$base/dev/zapm.c" <patches/kernel-zaurus-c860-zapm-ac.patch
    sed -i '' 's@arch/zaurus/dev/zapm.c@arch/zaurus/w100_power.c@' "$z/conf/files.zaurus"
fi
python3 - "$base/dev/w100.c" "$z/w100_test.c" <<'PY'
from pathlib import Path
import sys
s=Path(sys.argv[1]).read_text()
assert s.count('case W100IO_QVGA:')==1
s=s.replace('int\nw100_ioctl(','''#include <sys/kauth.h>
#include <sys/proc.h>
#include "engine.h"

int
w100_ioctl(''').replace('case W100IO_QVGA:', '''case W100IO_BENCH:
        if (!l || kauth_cred_geteuid(l->l_cred)!=0) return EPERM;
        return wb_run(sc,data);

    case W100IO_QVGA:''')
Path(sys.argv[2]).write_text(s)
PY
obj=$work/ZAURUS_C860_W100
mkdir "$obj"
"$tools/nbconfig" -s "$work/sys" -b "$obj" "$z/conf/ZAURUS_C860_W100"
(cd "$obj" && "$tools/nbmake-zaurus" -j6 MAKEOBJDIR=. depend &&
 "$tools/nbmake-zaurus" -j6 MAKEOBJDIR=. netbsd)
limit=$(sed -n 's|^static u_int bsdimage\[\([0-9]*\)/sizeof(u_int)\];.*|\1|p' "$base/stand/zbsdmod/zbsdmod.c")
test "$(wc -c <"$obj/netbsd")" -lt "$limit"
cp "$obj/netbsd" "$out/netbsd.w1"
scripts/cross-cc.sh -Wall -Werror -O2 apps/tools/w100bench.c -o "$out/w100bench"
"$tools/arm--netbsdelf-eabi-strip" --strip-unneeded "$out/w100bench"
mkdir -p "$out/card/tools"
cp "$out/netbsd.w1" docs/W100.md "$out/card/"
cp "$out/w100bench" "$out/card/tools/"
cp experimental/w100/run.sh "$out/card/tools/w100.sh"
(cd "$out/card" && export COPYFILE_DISABLE=1 &&
 shasum -a 256 netbsd.w1 W100.md tools/w100bench tools/w100.sh >W100.sha &&
 zip -Xq ../w100-c860.zip W100.sha netbsd.w1 W100.md tools/w100bench tools/w100.sh)
