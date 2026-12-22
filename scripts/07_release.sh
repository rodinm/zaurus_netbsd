#!/usr/bin/env bash
# scripts/07_release.sh — the files of a public release (make release), from the
# public build (make public: images/zaurus_cf_public.img, build/public/rootfs):
#
#   build/release/<version>/
#     reTTYx-Z860-<version>.img.xz    the card image (xz -dc ... | dd of=...)
#     netbsd-ZAURUS_C860-<version>.gz      the C860 kernel alone
#     reTTYx-Z860-<version>-sources.tar.gz   this repository at HEAD (git archive) and
#                                          the upstream sources the image is built
#                                          from (doomgeneric, SDL, InfoNES, nes,
#                                          Fallout CE, adecode, fpattern, nnn)
#     netbsd-10.2-<set>.tgz                with NETBSD_SOURCES=1: the NetBSD source
#                                          sets the system is built from, as released
#     RELEASE_NOTES.md, SHA256SUMS
#
# VERSION=<name> (default: the date). Before anything is written, the public root
# and FAT are checked for the owner's game data: no file of gamedata/, no doom1.wad,
# no NES ROM but the generated test one, no Fallout data.
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
export COPYFILE_DISABLE=1           # no ._* AppleDouble files in the archives

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="${VERSION:-$(date +%Y%m%d)}"
IMG="${ROOT_DIR}/images/zaurus_cf_public.img"
ROOTFS="${ROOT_DIR}/build/public/rootfs"
FAT="${ROOT_DIR}/build/public/fat"
KERNEL="${ROOT_DIR}/build/str/netbsd-ZAURUS_C860_STR_W100_W33"
RESCUE="${ROOT_DIR}/build/kernels/netbsd-ZAURUS_C860"
case "$VERSION" in
    [a-zA-Z0-9]*) ;;
    *) echo "VERSION must start with a letter or digit" >&2; exit 1 ;;
esac
case "$VERSION" in
    *[!a-zA-Z0-9._-]*) echo "Invalid VERSION" >&2; exit 1 ;;
esac
DEST="${ROOT_DIR}/build/release/${VERSION}"
[ ! -e "$DEST" ] || { echo "Release exists: $DEST (choose another VERSION)" >&2; exit 1; }
if [ -n "$(git -C "${ROOT_DIR}" status --porcelain)" ]; then
    echo "Commit or set aside changes before packaging HEAD" >&2
    exit 1
fi
cd "$ROOT_DIR"
REV=$(git -C "$ROOT_DIR" rev-parse HEAD)

for f in "${IMG}" "${KERNEL}"; do
    [ -f "${f}" ] || { echo "Error: ${f} missing, run make public"; exit 1; }
done
[ -d "${ROOTFS}" ] && [ -d "${FAT}" ] || { echo "Error: build/public missing, run make public"; exit 1; }
[ "${IMG}" -nt "${ROOTFS}/netbsd" ] || { echo "Error: ${IMG} is older than its root, run make public"; exit 1; }

# --- 1. nothing of the owner's game data in the public build -------------------
echo "=== Checking the public build for game data ==="
python3 -I - "${ROOT_DIR}/gamedata" "${ROOTFS}" "${FAT}" << 'EOF'
import hashlib, os, sys
gamedata, roots = sys.argv[1], sys.argv[2:]
def files(top):
    for d, _, names in os.walk(top):
        for n in names:
            p = os.path.join(d, n)
            if os.path.isfile(p) and not os.path.islink(p):
                yield p
def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()
# files of gamedata/ by size, then by hash (zips: their members are ROMs too,
# caught below by name)
own = {}
if os.path.isdir(gamedata):
    for p in files(gamedata):
        own.setdefault(os.path.getsize(p), []).append(p)
bad = []
for top in roots:
    for p in files(top):
        rel = os.path.relpath(p, top)
        low = rel.lower()
        size = os.path.getsize(p)
        if size in own and size > 0:
            h = sha(p)
            if any(sha(q) == h for q in own[size]):
                bad.append(f"{rel}: same as a file in gamedata/")
        if low.endswith(".wad") and os.path.basename(low) != "freedoom1.wad":
            bad.append(f"{rel}: a WAD other than Freedoom")
        if low.endswith(".nes") and os.path.basename(low) != "retro_zaurus.nes":
            bad.append(f"{rel}: a NES ROM other than the test one")
        if low.endswith((".dat", ".acm", ".mve")) and "fallout" in low:
            bad.append(f"{rel}: Fallout data")
if bad:
    print("Error: the public build holds game data:")
    print("\n".join("  " + b for b in bad))
    sys.exit(1)
print("ok: no game data")
EOF

cmp "$RESCUE" "$ROOTFS/netbsd"
cmp "$RESCUE" "$FAT/netbsd"
cmp "$KERNEL" "$FAT/netbsd.w33"
python3 tests/public_boot.py
mkdir -p "$ROOT_DIR/build/release"
WORK=$(mktemp -d "$ROOT_DIR/build/release/.candidate.XXXXXX")
trap 'rm -rf "$WORK"' EXIT
OUT="$WORK/out"
mkdir "$OUT"
# Verify the image we will compress, not an earlier build with the same name.
HASH=$(shasum -a 256 "$IMG")
make -C "$ROOT_DIR" test-policy test-transfers test-power test PROFILE=public

# --- 2. image and kernel ---------------------------------------------------------
echo "=== Compressing the image (xz) ==="
xz -T2 -7 -c "${IMG}" > "${OUT}/reTTYx-Z860-${VERSION}.img.xz"
gzip -9 -c "${KERNEL}" > "${OUT}/netbsd-ZAURUS_C860-${VERSION}.gz"

# --- 3. sources --------------------------------------------------------------------
echo "=== Sources ==="
SRC_WORK="$WORK/sources"
NAME="reTTYx-Z860-${VERSION}"
mkdir -p "${SRC_WORK}/${NAME}/upstream"
git -C "${ROOT_DIR}" archive --format=tar --prefix="${NAME}/" "$REV" | tar -x -C "${SRC_WORK}"
cp "${ROOT_DIR}/build/native/vterm.tgz" "${SRC_WORK}/${NAME}/upstream/libvterm-0.3.3.tar.gz"
mkdir -p "${SRC_WORK}/${NAME}/upstream/wsfb"
while read -r hash file; do
    cp "${ROOT_DIR}/build/w100/xsrc/$file" "${SRC_WORK}/${NAME}/upstream/wsfb/"
done < "${ROOT_DIR}/experimental/w100/x11/SHA256"
cp "${ROOT_DIR}/build/mc/lite.tar.gz" "${SRC_WORK}/${NAME}/upstream/libxmp-lite-4.6.2.tar.gz"
cp "${ROOT_DIR}"/downloads/libs/*.tar.gz "${SRC_WORK}/${NAME}/upstream/"
DOOMGENERIC_COMMIT=$(git -C "${ROOT_DIR}/third_party/doomgeneric" rev-parse --short HEAD)
git -C "${ROOT_DIR}/third_party/doomgeneric" archive --format=tar.gz \
    --prefix="doomgeneric-${DOOMGENERIC_COMMIT}/" HEAD > "${SRC_WORK}/${NAME}/upstream/doomgeneric-${DOOMGENERIC_COMMIT}.tar.gz"
cat > "${SRC_WORK}/${NAME}/upstream/README.txt" << EOF
The upstream sources the reTTYx Z860 ${VERSION} image is built from, as the build
downloads them (scripts/04_build_libs.sh, scripts/build_*.sh check their sha256).
Our changes to them are in ../patches and ../apps. See ../THIRD_PARTY.md.
NetBSD 10.2's own sources: https://cdn.netbsd.org/pub/NetBSD/NetBSD-10.2/source/sets/
EOF
tar -czf "${OUT}/${NAME}-sources.tar.gz" -C "${SRC_WORK}" "${NAME}"
rm -rf "${SRC_WORK}"

if [ "${NETBSD_SOURCES:-0}" = 1 ]; then
    for set in src syssrc gnusrc sharesrc xsrc; do
        f="${ROOT_DIR}/downloads/source/${set}.tgz"
        [ -f "${f}" ] && cp "${f}" "${OUT}/netbsd-10.2-${set}.tgz"
    done
fi

# --- 4. notes and checksums ------------------------------------------------------
IMG_MB=$(( $(stat -f%z "${IMG}") / 1048576 ))
cat > "${OUT}/RELEASE_NOTES.md" << EOF
# reTTYx Z860 ${VERSION}

NetBSD 10.2 for the Sharp Zaurus SL-C860, the public image: no commercial game
data; Doom comes with Freedoom: Phase 1. Time zone UTC (change it in Settings).
Built from ${REV} of the repository.

| File | What it is |
|---|---|
| \`reTTYx-Z860-${VERSION}.img.xz\` | the CF card image, ${IMG_MB} MiB unpacked: for a card of 2 GB or more, grows to the whole card at first boot |
| \`netbsd-ZAURUS_C860-${VERSION}.gz\` | W33 kernel from the FAT partition (netbsd.w33). Keep /netbsd for recovery |
| \`${NAME}-sources.tar.gz\` | the sources: this repository and the upstream code the image is built from |
| \`SHA256SUMS\` | checksums: \`shasum -a 256 -c SHA256SUMS\` |

Write the card (check the disk number with \`diskutil list\` first, \`dd\` overwrites
the whole disk):

    xz -dc reTTYx-Z860-${VERSION}.img.xz | sudo dd of=/dev/rdiskN bs=1m

Booting from the Sharp firmware, what works on the real device and what only in
QEMU: README.md of the repository. The user guide is GUIDE_EN.md on the card's FAT
partition. Licences: LICENSE.txt and THIRD_PARTY.md there.
EOF
cat "$ROOT_DIR/docs/RELEASE-W33.md" >> "$OUT/RELEASE_NOTES.md"
(cd "${OUT}" && shasum -a 256 $(ls | grep -v '^SHA256SUMS$') > SHA256SUMS)

(cd "$OUT" && shasum -a 256 -c SHA256SUMS)
xz -dc "$OUT/reTTYx-Z860-$VERSION.img.xz" | cmp - "$IMG"
gzip -dc "$OUT/netbsd-ZAURUS_C860-$VERSION.gz" | cmp - "$KERNEL"
tar -tzf "$OUT/$NAME-sources.tar.gz" >/dev/null
[ "$HASH" = "$(shasum -a 256 "$IMG")" ] || { echo "Image changed during tests"; exit 1; }
[ "$REV" = "$(git -C "$ROOT_DIR" rev-parse HEAD)" ] || exit 1
[ ! -e "$DEST" ] || exit 1
mv "$OUT" "$DEST"
echo "=== Release ${VERSION}: ${DEST} ==="
ls -lh "$DEST"
