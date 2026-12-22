#!/bin/bash
set -eu
cd "$(dirname "$0")"
archive=linux-6.1.128.tar.xz
if [ ! -f "$archive" ]; then
    curl -fSL "https://cdn.kernel.org/pub/linux/kernel/v6.x/$archive" -o "$archive"
fi
echo "874d67d3181570e69ac6b33853f0448f05fc90d4cf3e4baaadc4a9cede7c50f3  $archive" | sha256sum -c -
test ! -e linux-6.1.128 || exit 1
tar xf "$archive"
