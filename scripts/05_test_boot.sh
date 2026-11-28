#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

echo "=== Running NetBSD 10.2 Zaurus QEMU Boot Tests ==="
python3 "${ROOT_DIR}/tests/run_tests.py" "$@"
