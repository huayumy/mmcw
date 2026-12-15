#!/usr/bin/env bash
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=common.sh
source "$HERE/common.sh"

LINUX_ARCH=${LINUX_ARCH:-$(uname -m)}
CC=${CC:-cc}
STAGE_NAME="$PKGNAME-$PKGVER-linux-$LINUX_ARCH"
STAGE_ROOT="$HERE/.build/linux"
STAGE="$STAGE_ROOT/$STAGE_NAME"
TARBALL="$DIST/$STAGE_NAME.tar.gz"

require_command "$CC"
log "Building $PKGNAME $PKGVER for Linux $LINUX_ARCH with $CC"

rm -rf "$STAGE_ROOT"
mkdir -p "$STAGE"

"$CC" \
    -std=c17 -O2 -Wall -Wextra -Wpedantic \
    -Isrc \
    src/*.c \
    -o "$STAGE/mmcw"

cp "$ROOT/README.md" "$STAGE/README.md"
cp "$ROOT/LICENSE" "$STAGE/LICENSE"
cp "$ROOT/docs/mmcw.1" "$STAGE/mmcw.1"
cp "$HERE/linux/INSTALL-LINUX.txt" "$STAGE/INSTALL-LINUX.txt"
cp "$HERE/linux/install-linux.sh" "$STAGE/install-linux.sh"
chmod 0755 "$STAGE/install-linux.sh" "$STAGE/mmcw"

if command -v file >/dev/null 2>&1; then
    file "$STAGE/mmcw"
fi

log "Creating $TARBALL"
rm -f "$TARBALL"
tar -C "$STAGE_ROOT" -czf "$TARBALL" "$STAGE_NAME"

rm -rf "$STAGE_ROOT"
"$HERE/checksums.sh"

log "Linux package ready: $TARBALL"
ls -lh "$TARBALL"
