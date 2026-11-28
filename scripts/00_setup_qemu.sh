#!/usr/bin/env bash
set -euo pipefail

# Ensure Homebrew tools are in PATH on macOS
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
QEMU_BUILD_DIR="${ROOT_DIR}/tools/qemu-8.2.2"

# Check required build dependencies
MISSING_DEPS=()
for dep in ninja pkg-config; do
    if ! command -v "$dep" >/dev/null 2>&1; then
        MISSING_DEPS+=("$dep")
    fi
done

if [ ${#MISSING_DEPS[@]} -ne 0 ]; then
    echo "Missing build tools: ${MISSING_DEPS[*]}"
    echo "Please install them via Homebrew:"
    echo "  brew install ninja pixman glib pkg-config"
    exit 1
fi

echo "=== Checking QEMU for ARM / Zaurus ==="

# Check existing binary
if command -v qemu-system-arm >/dev/null 2>&1; then
    QEMU_BIN="$(command -v qemu-system-arm)"
    if "${QEMU_BIN}" -M help | grep -q "spitz"; then
        echo "Found compatible QEMU: ${QEMU_BIN} (supports spitz/akita/tosa)"
        exit 0
    else
        echo "Warning: Installed ${QEMU_BIN} does not support 'spitz' (likely QEMU >= 9.2)."
    fi
fi

echo "QEMU with Zaurus support (PXA2xx) is required (version <= 9.1)."
echo "Setting up local QEMU 8.2.2 (ARM softmmu only)..."

mkdir -p "${ROOT_DIR}/tools"

# Download QEMU 8.2.2 source if not present
TARBALL="${ROOT_DIR}/downloads/qemu-8.2.2.tar.xz"
if [ ! -f "${TARBALL}" ]; then
    echo "Downloading QEMU 8.2.2 tarball..."
    mkdir -p "${ROOT_DIR}/downloads"
    curl -fSL "https://download.qemu.org/qemu-8.2.2.tar.xz" -o "${TARBALL}"
fi

if [ ! -d "${QEMU_BUILD_DIR}" ]; then
    echo "Extracting QEMU 8.2.2..."
    tar -xf "${TARBALL}" -C "${ROOT_DIR}/tools"
    # Local fixes (patches/qemu/*.patch, paths relative to the QEMU tree).
    for patch in "${ROOT_DIR}"/patches/qemu/*.patch; do
        echo "Applying $(basename "${patch}")"
        patch -d "${QEMU_BUILD_DIR}" -p1 -N -s < "${patch}"
    done
fi

cd "${QEMU_BUILD_DIR}"
if [ ! -f "build/qemu-system-arm" ]; then
    echo "Configuring QEMU (arm-softmmu only for speed)..."
    mkdir -p build
    cd build
    ../configure --target-list=arm-softmmu --enable-cocoa
    echo "Compiling qemu-system-arm..."
    make -j"$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"
fi

echo "=== QEMU 8.2.2 successfully built at: ${QEMU_BUILD_DIR}/build/qemu-system-arm ==="
"${QEMU_BUILD_DIR}/build/qemu-system-arm" -M help | grep -E "spitz|akita|tosa"
