#!/usr/bin/env bash
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=common.sh
source "$HERE/common.sh"

cd "$DIST"
LIST=$(mktemp)
trap 'rm -f "$LIST"' EXIT

while IFS= read -r artifact; do
    sha256sum "$artifact"
done < <(find . -maxdepth 1 -type f ! -name SHA256SUMS \
    -printf '%f\n' | sort) > "$LIST"

mv "$LIST" SHA256SUMS
chmod 0644 SHA256SUMS
trap - EXIT

log "Updated $DIST/SHA256SUMS"
cat SHA256SUMS
