#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Run from the extracted source tree. No Git checkout or network is needed.
set -euo pipefail
cd "$(dirname "$0")/.."
out=$(realpath -m "${1:-out/binaries}")
mkdir -p "$out"
export CC=${CC:-sh-unknown-nto-qnx6.3.0-gcc}
export PYTHONDONTWRITEBYTECODE=1
strip=${STRIP:-ntosh-strip}
unset MBEDTLS_DIR BUILD_WLAN_CORE
work=$(mktemp -d "$out/.compile.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export BMW_ROOT="$work/bmw"
cp -R third_party/bmw-cic-mmi "$BMW_ROOT"
GIT_CEILING_DIRECTORIES="$work" git -C "$BMW_ROOT" apply "$PWD/carplay/patches/bmw-cic-wired.patch"
sh "$BMW_ROOT/cpl/mmi/build.sh" "$work/receiver"
sh carplay/native/build_temporary.sh "$work/view"
"$strip" "$work/view/cp-view" "$work/receiver/mmi-wired"
cp "$work/view/cp-view" "$work/receiver/mmi-wired" "$out/"
