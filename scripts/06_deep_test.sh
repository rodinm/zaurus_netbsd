#!/bin/bash
# scripts/06_deep_test.sh - Deep Verification Suite for Sharp Zaurus SL-C860 Builds
# Usage:
#   ./scripts/06_deep_test.sh --preflight  # Ultra-fast (<1s) ELF ABI, note & config checks
#   ./scripts/06_deep_test.sh --serial     # Headless VM serial test (~15s) with binary execution
#   ./scripts/06_deep_test.sh --gui        # GUI framebuffer analysis & UI interaction test (~35s)
#   ./scripts/06_deep_test.sh --fast       # Preflight + Runtime Serial (~16s)
#   ./scripts/06_deep_test.sh --all        # Complete end-to-end multi-tier test suite (~50s)

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"

if [ ! -f "${ROOT_DIR}/images/zaurus_cf.img" ]; then
    echo "Error: CF image not found at ${ROOT_DIR}/images/zaurus_cf.img"
    echo "Please build the image first using ./scripts/02_create_image.sh"
    exit 1
fi

python3 "${ROOT_DIR}/tests/deep_test_runner.py" "$@"
