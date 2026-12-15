#!/usr/bin/env bash
# Shared package metadata for the cross-platform build scripts.
# shellcheck shell=bash

COMMON_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT=${ROOT:-$(cd "$COMMON_DIR/.." && pwd)}
DIST=${DIST:-$ROOT/dist}
PKGNAME=${PKGNAME:-mmcw}
PKGREL=${PKGREL:-1}
PKGVER=${PKGVER:-$(sed -n 's/^#define MMCW_VERSION "\(.*\)"$/\1/p' \
    "$ROOT/src/version.h")}

if [[ -z "$PKGVER" ]]; then
    echo "common.sh: could not read MMCW_VERSION from src/version.h" >&2
    exit 1
fi

mkdir -p "$DIST"

log() {
    printf '==> %s\n' "$*"
}

die() {
    printf 'error: %s\n' "$*" >&2
    exit 1
}

require_command() {
    command -v "$1" >/dev/null 2>&1 || die "required command not found: $1"
}
