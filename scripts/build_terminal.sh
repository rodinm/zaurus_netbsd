#!/usr/bin/env bash
# Build libvterm into the binary so the CF update needs no shared library.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
dir=build/native
archive="$dir/vterm.tgz"
mkdir -p "$dir"
if [ ! -f "$archive" ]; then
    curl -fsSL --retry 2 https://www.leonerd.org.uk/code/libvterm/libvterm-0.3.3.tar.gz -o "$archive.part"
    mv "$archive.part" "$archive"
fi
echo "09156f43dd2128bd347cbeebe50d9a571d32c64e0cf18d211197946aff7226e0  $archive" | shasum -a 256 -c -
tar -xzf "$archive" -C "$dir"
lib="$dir/libvterm-0.3.3"
scripts/cross-cc.sh -O2 -I"$lib/include" -I"$lib/src" apps/pda/rettyx_term.c "$lib"/src/*.c -o "$dir/rettyx-term" -lX11 -lutil
build/tools/bin/arm--netbsdelf-eabi-strip --strip-unneeded "$dir/rettyx-term"
