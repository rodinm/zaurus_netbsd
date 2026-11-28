#!/usr/bin/env bash
# scripts/01_fetch_src.sh — NetBSD release source sets -> src/
# Release tarballs instead of a git clone: curl resumes them after a dropped
# connection (git clone cannot), they are verified against SHA512 and match the
# binary sets of the same release exactly.
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

NETBSD_VERSION="10.2"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DL_DIR="${ROOT_DIR}/downloads/source"
SRC_DIR="${ROOT_DIR}/src"
MIRRORS=(
    "https://ftp.fau.de/netbsd/NetBSD-${NETBSD_VERSION}/source/sets"
    "https://ftp.funet.fi/pub/NetBSD/NetBSD-${NETBSD_VERSION}/source/sets"
    "https://ftp.jaist.ac.jp/pub/NetBSD/NetBSD-${NETBSD_VERSION}/source/sets"
)
# src: userland + tools, gnusrc: toolchain (gcc, binutils), syssrc: kernel, sharesrc: share/mk etc.
SETS=(src gnusrc syssrc sharesrc)

if [ -f "${SRC_DIR}/.release" ]; then
    echo "=== NetBSD $(cat "${SRC_DIR}/.release") sources already in ${SRC_DIR} ==="
    exit 0
fi

mkdir -p "${DL_DIR}"

fetch() {
    # $2: index of the mirror to start with, so parallel downloads use different mirrors
    local name="$1" dest="${DL_DIR}/$1" first="${2:-0}"
    local n=${#MIRRORS[@]} order=() i
    for ((i = 0; i < n; i++)); do order+=("${MIRRORS[$(( (first + i) % n ))]}"); done
    for attempt in 1 2 3 4 5 6 7 8 9 10; do
        for mirror in "${order[@]}"; do
            if curl -fSL --connect-timeout 10 --retry 3 -C - "${mirror}/${name}" -o "${dest}"; then
                return 0
            fi
            # 416: already complete
            [ "$(curl -s -o /dev/null -w '%{http_code}' -r "$(stat -f %z "${dest}" 2>/dev/null || echo 0)-" "${mirror}/${name}")" = "416" ] && return 0
            echo "  retry ${name} (attempt ${attempt}, mirror ${mirror})"
        done
        sleep 5
    done
    echo "Error: could not download ${name}"; return 1
}

SEGMENTS="${SEGMENTS:-4}"

# Download the rest of a large file as SEGMENTS byte ranges in parallel, each from
# one of the two fast mirrors (mirrors cap speed per connection; jaist is too slow). Bytes already in the file are
# kept; each segment resumes into its own .partN file, then all are appended.
# A .seg file records the split so an interrupted run resumes the same segments.
fetch_segmented() {
    local name="$1" dest="${DL_DIR}/$1" meta="${DL_DIR}/$1.seg"
    local size have chunk k
    size="$(curl -sfIL --connect-timeout 10 "${MIRRORS[0]}/${name}" | tr -d '\r' \
        | awk 'tolower($1)=="content-length:"{n=$2} END{print n}')"
    [ -n "${size}" ] || { fetch "${name}"; return; }
    if [ -f "${meta}" ]; then
        read -r have chunk < "${meta}"
    else
        have="$(stat -f %z "${dest}" 2>/dev/null || echo 0)"
        [ "${have}" -lt "${size}" ] || return 0
        chunk=$(( (size - have + SEGMENTS - 1) / SEGMENTS ))
        echo "${have} ${chunk}" > "${meta}"
    fi
    local pids=()
    for ((k = 0; k < SEGMENTS; k++)); do
        (
            local start=$(( have + k * chunk )) end=$(( have + (k + 1) * chunk - 1 ))
            [ "${end}" -lt "${size}" ] || end=$(( size - 1 ))
            [ "${start}" -le "${end}" ] || exit 0
            local part="${dest}.part${k}" want=$(( end - start + 1 )) m="${k}" got
            for attempt in $(seq 1 60); do
                got="$(stat -f %z "${part}" 2>/dev/null || echo 0)"
                [ "${got}" -lt "${want}" ] || exit 0
                curl -fsS --connect-timeout 10 -r "$(( start + got ))-${end}" \
                    "${MIRRORS[$(( m % 2 ))]}/${name}" >> "${part}" || sleep 3
                m=$(( m + 1 ))
            done
            echo "Error: segment ${k} of ${name} failed"; exit 1
        ) > "${DL_DIR}/${name}.part${k}.log" 2>&1 &
        pids+=($!)
    done
    for k in "${!pids[@]}"; do wait "${pids[$k]}" || return 1; done
    for ((k = 0; k < SEGMENTS; k++)); do
        [ -f "${dest}.part${k}" ] && cat "${dest}.part${k}" >> "${dest}"
        rm -f "${dest}.part${k}" "${dest}.part${k}.log"
    done
    rm -f "${meta}"
}

echo "=== Downloading NetBSD ${NETBSD_VERSION} source sets ==="
fetch SHA512
# Mirrors limit speed per connection (~100 KB/s each), so download all sets at
# once, each split into SEGMENTS parallel ranges.
pids=()
for i in "${!SETS[@]}"; do
    s="${SETS[$i]}"
    echo "--- ${s}.tgz"
    fetch_segmented "${s}.tgz" > "${DL_DIR}/${s}.log" 2>&1 &
    pids+=($!)
done
failed=0
for i in "${!pids[@]}"; do
    wait "${pids[$i]}" || { echo "Error: ${SETS[$i]}.tgz (see ${DL_DIR}/${SETS[$i]}.log)"; failed=1; }
done
[ "${failed}" = 0 ] || exit 1

echo "=== Verifying SHA512 ==="
for s in "${SETS[@]}"; do
    expected="$(sed -n "s/^SHA512 (${s}.tgz) = //p" "${DL_DIR}/SHA512")"
    actual="$(shasum -a 512 "${DL_DIR}/${s}.tgz" | awk '{print $1}')"
    [ -n "${expected}" ] && [ "${expected}" = "${actual}" ] || { echo "[FAIL] ${s}.tgz checksum mismatch"; exit 1; }
    echo "[OK] ${s}.tgz"
done

echo "=== Extracting into ${SRC_DIR} ==="
# The tarballs contain usr/src/...; strip that prefix.
mkdir -p "${SRC_DIR}"
for s in "${SETS[@]}"; do
    tar -xzf "${DL_DIR}/${s}.tgz" -C "${SRC_DIR}" --strip-components 2
done
# Local fixes for building on macOS (patches/*.patch, paths relative to src/).
for patch in "${ROOT_DIR}"/patches/*.patch; do
    echo "Applying $(basename "${patch}")"
    patch -d "${SRC_DIR}" -p1 -N -s < "${patch}"
done
echo "${NETBSD_VERSION}" > "${SRC_DIR}/.release"
echo "=== Source tree ready: ${SRC_DIR} ($(du -sh "${SRC_DIR}" | cut -f1)) ==="
