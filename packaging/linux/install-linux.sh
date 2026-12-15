#!/bin/sh
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PREFIX=${PREFIX:-"$HOME/.local"}
BINDIR="$PREFIX/bin"
MANDIR="$PREFIX/share/man/man1"
DOCDIR="$PREFIX/share/doc/mmcw"
LICENSEDIR="$PREFIX/share/licenses/mmcw"

mkdir -p "$BINDIR" "$MANDIR" "$DOCDIR" "$LICENSEDIR"
install -m 0755 "$HERE/mmcw" "$BINDIR/mmcw"
install -m 0644 "$HERE/README.md" "$DOCDIR/README.md"
install -m 0644 "$HERE/LICENSE" "$LICENSEDIR/LICENSE"
install -m 0644 "$HERE/mmcw.1" "$MANDIR/mmcw.1"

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
