#!/usr/bin/env bash
set -euo pipefail

if [[ ${EUID:-$(id -u)} -eq 0 ]]; then
    echo "build-package.sh: do not run makepkg as root" >&2
    exit 1
fi

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
DIST="$ROOT/dist"
STAGE_ROOT="$HERE/.build"

# PKGBUILD is the single source of truth for package metadata.
# shellcheck source=PKGBUILD
source "$HERE/PKGBUILD"

SOURCE_VERSION=$(sed -n 's/^#define MMCW_VERSION "\(.*\)"$/\1/p' "$ROOT/src/version.h")
if [[ "$SOURCE_VERSION" != "$pkgver" ]]; then
    echo "build-package.sh: src/version.h is $SOURCE_VERSION, but PKGBUILD pkgver is $pkgver" >&2
    exit 1
fi

export PACKAGER="${PACKAGER:-mmcw contributors <mmcw@example.invalid>}"

PKG_SRC="$pkgname-$pkgver"
STAGE="$STAGE_ROOT/$PKG_SRC"
TARBALL="$HERE/$pkgname-$pkgver.tar.gz"

echo "==> Staging $PKG_SRC"
rm -rf "$STAGE_ROOT"
mkdir -p "$STAGE" "$DIST"

cp -a \
    "$ROOT/Makefile" \
    "$ROOT/README.md" \
    "$ROOT/LICENSE" \
    "$ROOT/.gitignore" \
    "$ROOT/src" \
    "$ROOT/tests" \
    "$ROOT/docs" \
    "$STAGE/"

find "$STAGE/src" -type f \( -name '*.o' -o -name '*.d' \) -delete
find "$STAGE/tests" -mindepth 1 -maxdepth 1 -name 'tmp.*' -exec rm -rf {} +

echo "==> Creating source tarball"
tar -C "$STAGE_ROOT" -czf "$TARBALL" "$PKG_SRC"
SUM=$(sha256sum "$TARBALL" | awk '{print $1}')
sed -i "s/^sha256sums=.*/sha256sums=('$SUM')/" "$HERE/PKGBUILD"
( cd "$HERE" && makepkg --printsrcinfo > .SRCINFO )

echo "==> Running makepkg"
cd "$HERE"
rm -rf "$HERE/src" "$HERE/pkg"
makepkg -f

shopt -s nullglob
for package in "$HERE/$pkgname-$pkgver-$pkgrel-"*.pkg.tar.zst; do
    mv -f "$package" "$DIST/"
done
rm -rf "$HERE/src" "$HERE/pkg" "$HERE/$PKG_SRC" "$STAGE_ROOT"

"$HERE/checksums.sh"

echo
echo "==> Package ready"
ls -lh "$DIST/$pkgname-$pkgver-$pkgrel-"*.pkg.tar.zst
