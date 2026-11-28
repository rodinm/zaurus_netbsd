#!/usr/bin/env bash
set -euo pipefail

# Default to the latest stable release: NetBSD 10.2
NETBSD_VERSION="${1:-10.2}"

MIRRORS=(
    # Fastest from Moscow in Oct 2026 (~2.8 MB/s); jaist ~75 KB/s.
    "https://ftp.funet.fi/pub/NetBSD/NetBSD-${NETBSD_VERSION}/zaurus"
    "https://ftp.jaist.ac.jp/pub/NetBSD/NetBSD-${NETBSD_VERSION}/zaurus"
    "https://ftp.riken.jp/pub/NetBSD/NetBSD-${NETBSD_VERSION}/zaurus"
    "https://mirror.yandex.ru/NetBSD/NetBSD-${NETBSD_VERSION}/zaurus"
    "http://ftp.de.netbsd.org/pub/NetBSD/NetBSD-${NETBSD_VERSION}/zaurus"
    "https://ftp.netbsd.org/pub/NetBSD/NetBSD-${NETBSD_VERSION}/zaurus"
)

DOWNLOAD_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../downloads" && pwd)"

mkdir -p "${DOWNLOAD_DIR}/sets"
mkdir -p "${DOWNLOAD_DIR}/kernel"
mkdir -p "${DOWNLOAD_DIR}/installation"

echo "=== Target NetBSD Version: ${NETBSD_VERSION} (Latest Stable 10.x) ==="

download_file() {
    local target_filename="$1"
    local dest="$2"
    shift 2
    local possible_subpaths=("$@")

    if [ -s "${dest}" ]; then
        # Skip only complete files; a partial one (interrupted download) is resumed below.
        local remote_size=""
        for mirror in "${MIRRORS[@]}"; do
            remote_size="$(curl -sfIL --connect-timeout 8 "${mirror}/$1" 2>/dev/null \
                | tr -d '\r' | awk 'tolower($1)=="content-length:"{n=$2} END{print n}')"
            [ -n "${remote_size}" ] && break
        done
        if [ -z "${remote_size}" ] || [ "$(stat -f %z "${dest}")" = "${remote_size}" ]; then
            echo "[OK] Already exists: $(basename "${dest}")"
            return 0
        fi
        echo "Resuming partial download: $(basename "${dest}")"
    fi

    echo "Downloading ${target_filename}..."
    local success=0

    for mirror in "${MIRRORS[@]}"; do
        for subpath in "${possible_subpaths[@]}"; do
            local url="${mirror}/${subpath}"
            echo "  -> Checking: ${url}"
            if curl -fSL --connect-timeout 8 -C - "${url}" -o "${dest}"; then
                echo "  -> Success from ${url}"
                success=1
                break 2
            else
                rm -f "${dest}" 2>/dev/null || true
            fi
        done
    done

    if [ ${success} -eq 0 ]; then
        echo "Warning: Could not download ${target_filename} from tested locations."
        rm -f "${dest}" 2>/dev/null || true
        return 1
    fi
}

echo "=== 1. Downloading Installation Tools (zboot, zbsdmod.o) ==="
download_file "zboot" "${DOWNLOAD_DIR}/installation/zboot" "installation/zboot"
chmod +x "${DOWNLOAD_DIR}/installation/zboot" 2>/dev/null || true

download_file "zbsdmod.o" "${DOWNLOAD_DIR}/installation/zbsdmod.o" "installation/zbsdmod.o"

echo "=== 2. Downloading NetBSD ${NETBSD_VERSION} Kernels for Zaurus ==="
download_file "netbsd-INSTALL" "${DOWNLOAD_DIR}/kernel/netbsd-INSTALL" \
    "installation/kernel/netbsd-INSTALL" \
    "installation/kernel/netbsd-INSTALL.gz"

download_file "netbsd-INSTALL_C700" "${DOWNLOAD_DIR}/kernel/netbsd-INSTALL_C700" \
    "installation/kernel/netbsd-INSTALL_C700" \
    "installation/kernel/netbsd-INSTALL_C700.gz"

download_file "netbsd-GENERIC.gz" "${DOWNLOAD_DIR}/kernel/netbsd-GENERIC.gz" \
    "binary/kernel/netbsd-GENERIC.gz" \
    "binary/kernel/netbsd-C700.gz" \
    "binary/kernel/netbsd.gz" || true

echo "=== 3. Downloading Binary Sets for CF-card installation (.tgz) ==="
SETS=(
    "base.tgz"
    "etc.tgz"
    "modules.tgz"
    "xbase.tgz"
    "xetc.tgz"
    "xfont.tgz"
    "xserver.tgz"
    # Host-only: headers, crt*.o and link libraries for the cross sysroot
    # (scripts/04_make_sysroot.sh). Not installed on the CF card.
    "comp.tgz"
    "xcomp.tgz"
)

for s in "${SETS[@]}"; do
    download_file "${s}" "${DOWNLOAD_DIR}/sets/${s}" \
        "binary/sets/${s}" \
        "binary/sets/${s%.tgz}.tar.xz"
done

echo "=== 4. Verifying sets against SHA512 ==="
download_file "SHA512" "${DOWNLOAD_DIR}/sets/SHA512" "binary/sets/SHA512"
(
    cd "${DOWNLOAD_DIR}/sets"
    for s in "${SETS[@]}"; do
        [ -f "${s}" ] || continue
        expected="$(sed -n "s/^SHA512 (${s}) = //p" SHA512)"
        actual="$(shasum -a 512 "${s}" | awk '{print $1}')"
        if [ -n "${expected}" ] && [ "${expected}" = "${actual}" ]; then
            echo "[OK] ${s}"
        else
            echo "[FAIL] ${s}: checksum mismatch, delete it and re-run"
            exit 1
        fi
    done
)

echo "=== All components processed in ${DOWNLOAD_DIR} ==="
