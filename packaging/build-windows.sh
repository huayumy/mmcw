#!/usr/bin/env bash
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=common.sh
source "$HERE/common.sh"

WIN_ARCH=${WIN_ARCH:-x86_64}
WIN_TARGET=${WIN_TARGET:-x86_64-windows-gnu}
STAGE_NAME="$PKGNAME-$PKGVER-windows-$WIN_ARCH"
STAGE_ROOT="$HERE/.build/windows"
STAGE="$STAGE_ROOT/$STAGE_NAME"
ZIP="$DIST/$STAGE_NAME.zip"

MINGW_CC=${MINGW_CC:-}
if [[ -z "$MINGW_CC" ]]; then
    if command -v x86_64-w64-mingw32-gcc >/dev/null 2>&1; then
        MINGW_CC=$(command -v x86_64-w64-mingw32-gcc)
    elif [[ -x "$ROOT/.toolchains/mingw/usr/bin/x86_64-w64-mingw32-gcc" ]]; then
        MINGW_CC="$ROOT/.toolchains/mingw/usr/bin/x86_64-w64-mingw32-gcc"
    else
        die "x86_64-w64-mingw32-gcc not found; set MINGW_CC"
    fi
fi

require_command zip
log "Using compiler: $MINGW_CC"
log "Building $PKGNAME $PKGVER for $WIN_TARGET ($WIN_ARCH)"

rm -rf "$STAGE_ROOT"
mkdir -p "$STAGE"

"$MINGW_CC" \
    -std=c17 -O2 -Wall -Wextra -Wpedantic \
    -Isrc \
    src/*.c \
    -o "$STAGE/mmcw.exe" \
    -static -lshell32

cp "$ROOT/README.md" "$STAGE/README.md"
cp "$ROOT/LICENSE" "$STAGE/LICENSE"
cp "$HERE/windows/INSTALL-WINDOWS.txt" "$STAGE/INSTALL-WINDOWS.txt"
cp "$HERE/windows/install-windows.ps1" "$STAGE/install-windows.ps1"
cp "$HERE/windows/install-windows.cmd" "$STAGE/install-windows.cmd"

if command -v file >/dev/null 2>&1; then
    file "$STAGE/mmcw.exe"
fi

log "Creating $ZIP"
(
    cd "$STAGE_ROOT"
    rm -f "$ZIP"
    zip -q -r "$ZIP" "$STAGE_NAME"
)

rm -rf "$STAGE_ROOT"
"$HERE/checksums.sh"

log "Windows package ready: $ZIP"
ls -lh "$ZIP"
