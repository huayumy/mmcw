#!/usr/bin/env bash
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)

if [[ "${SKIP_ARCH:-0}" != "1" ]]; then
    "$HERE/build-package.sh"
fi
if [[ "${SKIP_WINDOWS:-0}" != "1" ]]; then
    "$HERE/build-windows.sh"
fi
if [[ "${SKIP_MACOS:-0}" != "1" ]]; then
    "$HERE/build-macos.sh"
fi
if [[ "${SKIP_LINUX:-0}" != "1" ]]; then
    "$HERE/build-linux-portable.sh"
fi

"$HERE/checksums.sh"
