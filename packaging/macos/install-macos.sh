#!/bin/sh
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PREFIX=${PREFIX:-"$HOME/.local"}
BINDIR="$PREFIX/bin"
MANDIR="$PREFIX/share/man/man1"
DOCDIR="$PREFIX/share/doc/mmcw"
LICENSEDIR="$PREFIX/share/licenses/mmcw"

mkdir -p "$BINDIR" "$MANDIR" "$DOCDIR" "$LICENSEDIR"

cp "$HERE/mmcw" "$BINDIR/mmcw"
chmod 0755 "$BINDIR/mmcw"
cp "$HERE/README.md" "$DOCDIR/README.md"
cp "$HERE/LICENSE" "$LICENSEDIR/LICENSE"
cp "$HERE/mmcw.1" "$MANDIR/mmcw.1"

# Downloaded files may carry a quarantine flag. It is harmless to remove it.
xattr -d com.apple.quarantine "$BINDIR/mmcw" 2>/dev/null || true

if command -v codesign >/dev/null 2>&1; then
    if codesign --force --sign - "$BINDIR/mmcw"; then
        echo "Ad-hoc signed $BINDIR/mmcw"
    else
        echo "warning: ad-hoc code signing failed" >&2
    fi
else
    echo "warning: codesign not found; Apple Silicon may refuse to run mmcw" >&2
    echo "         install Xcode Command Line Tools, then run:" >&2
    echo "         codesign --force --sign - \"$BINDIR/mmcw\"" >&2
fi

echo
echo "Installed mmcw to $BINDIR/mmcw"
case ":$PATH:" in
    *":$BINDIR:"*) ;;
    *)
        echo "Add it to PATH:"
        echo "  export PATH=\"$BINDIR:\$PATH\""
        ;;
esac
echo "Try:"
echo "  mmcw version"
echo "  mmcw new hello"
