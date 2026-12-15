#!/bin/bash
# Static ARM libxmp-lite, MIT. Reuse its own object lists.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$root/build/mc"
cd "$root/build/mc"
pkg=libxmp-lite-4.6.2
if [ ! -f lite.tar.gz ]; then
    curl --retry 3 -fL "https://github.com/libxmp/libxmp/releases/download/libxmp-4.6.2/$pkg.tar.gz" -o lite.tmp
    mv lite.tmp lite.tar.gz
fi
echo 'f4d03ea076c4beecd1c834d07cf7adadb6e680ae45dcc9cf8aff279c4748d003  lite.tar.gz' | shasum -a 256 -c -
tar xzf lite.tar.gz
cd "$pkg"
make -j4 -f - CC="$root/scripts/cross-cc.sh" AR="$root/build/tools/bin/arm--netbsdelf-eabi-ar" all <<'MAKE'
include src/Makefile
include src/loaders/Makefile
CFLAGS=-O2 -DLIBXMP_CORE_PLAYER -DLIBXMP_STATIC -Iinclude/libxmp-lite -Isrc -DHAVE_UNISTD_H -DHAVE_STDINT_H -DHAVE_INTTYPES_H
all: $(OBJS)
	$(AR) rcs ../libxmp.a $(OBJS)
MAKE
cp include/libxmp-lite/xmp.h ../
sed -n '/^LICENSE$/,$p' README > ../libxmp-LICENSE
