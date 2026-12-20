#!/bin/bash
#
# check-install.sh - install a KScope build into a temporary prefix and compare the
# installed files with the packaging contract (docs/packaging.md).
#
# Usage:
#   tests/check-install.sh <build-dir> <build-app ON|OFF>
#   tests/check-install.sh --list
#
#   <build-dir>  the configured and built CMake build directory
#   <build-app>  ON if the kscope executable is built (KSCOPE_BUILD_APP)
#   --list       only print the expected files, relative to the prefix and sorted; used
#                by tools/ci/check-package.sh
#
# The configured CMAKE_INSTALL_PREFIX is never touched. Exit status: 0 if the files
# match, 1 if they differ (a unified diff is printed) or the install fails.

set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)

log() {
	echo "[install] $*"
}

# Prints the files of the packaging contract.
# $1: ON if the executable is installed
expected_files() {
	{
		if [ "$1" = "ON" ]; then
			echo "bin/kscope"
		fi
		echo "share/applications/io.github.termim.kscope2.desktop"
		for f in "$ROOT"/doc/en/*.md "$ROOT"/doc/en/*.png; do
			echo "share/doc/kscope/handbook/$(basename "$f")"
		done
		for f in AUTHORS LICENSE LICENSE.FDL; do
			echo "share/doc/kscope/$f"
		done
		echo "share/icons/hicolor/16x16/apps/kscope.png"
		echo "share/icons/hicolor/32x32/apps/kscope.png"
		for po in "$ROOT"/po/*/kscope.po; do
			echo "share/locale/$(basename "$(dirname "$po")")/LC_MESSAGES/kscope.mo"
		done
		echo "share/metainfo/io.github.termim.kscope2.metainfo.xml"
	} | LC_ALL=C sort
}

if [ "${1:-}" = "--list" ]; then
	expected_files ON
	exit 0
fi

if [ $# -ne 2 ]; then
	echo "usage: check-install.sh <build-dir> <build-app ON|OFF> | --list" >&2
	exit 1
fi
BUILD=$1
BUILD_APP=$2

PREFIX=$(mktemp -d)
trap 'rm -rf "$PREFIX" "$PREFIX.log" "$PREFIX.expected" "$PREFIX.actual"' EXIT

if ! cmake --install "$BUILD" --prefix "$PREFIX" > "$PREFIX.log" 2>&1; then
	cat "$PREFIX.log"
	log "cmake --install failed"
	exit 1
fi

expected_files "$BUILD_APP" > "$PREFIX.expected"

(cd "$PREFIX" && find . -type f -o -type l) | sed 's|^\./||' | LC_ALL=C sort \
	> "$PREFIX.actual"

if ! diff -u --label expected --label installed "$PREFIX.expected" "$PREFIX.actual"; then
	log "installed files differ from the packaging contract"
	exit 1
fi

# KScope checks the tools itself; no script is installed any more
if [ -e "$PREFIX/share/kscope" ]; then
	log "share/kscope is installed, but KScope has no data files there"
	exit 1
fi

log "$(wc -l < "$PREFIX.actual") files as expected"
