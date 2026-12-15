#!/usr/bin/env bash
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=common.sh
source "$HERE/common.sh"

MACOS_MIN=${MACOS_MIN:-11.0}
STAGE_NAME="$PKGNAME-$PKGVER-macos-universal"
STAGE_ROOT="$HERE/.build/macos"
BUILD_ROOT="$STAGE_ROOT/build"
STAGE="$STAGE_ROOT/$STAGE_NAME"
TARBALL="$DIST/$STAGE_NAME.tar.gz"

ZIG=${ZIG:-}
ZIG_PREFIX=
if [[ -z "$ZIG" ]]; then
    if command -v zig >/dev/null 2>&1; then
        ZIG=$(command -v zig)
    elif [[ -x "$ROOT/.toolchains/zig/usr/bin/zig" ]]; then
        ZIG="$ROOT/.toolchains/zig/usr/bin/zig"
        ZIG_PREFIX="$ROOT/.toolchains/zig"
    else
        die "zig not found; set ZIG=/path/to/zig"
    fi
fi

LIPO=${LIPO:-}
if [[ -z "$LIPO" ]]; then
    if command -v llvm-lipo >/dev/null 2>&1; then
        LIPO=$(command -v llvm-lipo)
    elif command -v lipo >/dev/null 2>&1; then
        LIPO=$(command -v lipo)
    else
        die "llvm-lipo/lipo not found; set LIPO"
    fi
fi

if [[ -n "$ZIG_PREFIX" ]]; then
    export LD_LIBRARY_PATH="$ZIG_PREFIX/usr/lib:$ZIG_PREFIX/usr/lib/llvm22/lib:${LD_LIBRARY_PATH:-}"
    export ZIG_LIB_DIR="$ZIG_PREFIX/usr/lib/zig"
fi
export ZIG_GLOBAL_CACHE_DIR="$STAGE_ROOT/zig-cache"
export ZIG_LOCAL_CACHE_DIR="$STAGE_ROOT/zig-local-cache"

log "Using Zig: $ZIG"
log "Using lipo: $LIPO"
log "Building $PKGNAME $PKGVER for macOS $MACOS_MIN (x86_64 + arm64)"

rm -rf "$STAGE_ROOT"
mkdir -p "$BUILD_ROOT/x86_64" "$BUILD_ROOT/arm64" "$STAGE"

for arch in x86_64 arm64; do
    case "$arch" in
        x86_64) target="x86_64-macos.$MACOS_MIN" ;;
        arm64) target="aarch64-macos.$MACOS_MIN" ;;
    esac

    "$ZIG" cc \
        -target "$target" \
        -std=c17 -O2 -Wall -Wextra -Wpedantic \
        -Isrc \
        src/*.c \
        -o "$BUILD_ROOT/$arch/mmcw"
done

"$LIPO" -create \
    "$BUILD_ROOT/x86_64/mmcw" \
    "$BUILD_ROOT/arm64/mmcw" \
    -output "$STAGE/mmcw"
chmod 0755 "$STAGE/mmcw"

cp "$ROOT/README.md" "$STAGE/README.md"
cp "$ROOT/LICENSE" "$STAGE/LICENSE"
cp "$ROOT/docs/mmcw.1" "$STAGE/mmcw.1"
cp "$HERE/macos/INSTALL-MACOS.txt" "$STAGE/INSTALL-MACOS.txt"
cp "$HERE/macos/install-macos.sh" "$STAGE/install-macos.sh"
chmod 0755 "$STAGE/install-macos.sh"

if command -v file >/dev/null 2>&1; then
    file "$STAGE/mmcw"
fi
"$LIPO" -info "$STAGE/mmcw"

log "Creating $TARBALL"
rm -f "$TARBALL"
tar -C "$STAGE_ROOT" -czf "$TARBALL" "$STAGE_NAME"

rm -rf "$STAGE_ROOT"
"$HERE/checksums.sh"

log "macOS package ready: $TARBALL"
ls -lh "$TARBALL"
