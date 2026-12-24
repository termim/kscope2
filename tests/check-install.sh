#!/bin/bash
#
# check-install.sh - install a KScope build into a temporary directory and compare the
# installed files with the packaging contract (docs/packaging.md).
#
# Usage:
#   tests/check-install.sh <build-dir> <build-app ON|OFF>
#   tests/check-install.sh --list
#
#   <build-dir>  the configured and built CMake build directory
#   <build-app>  ON if the kscope2 executable is built (KSCOPE_BUILD_APP)
#   --list       only print the expected files, relative to the prefix and sorted; used
#                by tools/ci/check-package.sh
#
# The files go to <temporary directory>/usr with DESTDIR, which also works if the build
# has absolute install directories below /usr, as the rpm macros of Fedora and ROSA set
# them. The configured CMAKE_INSTALL_PREFIX is never touched. Exit status: 0 if the files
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
			echo "bin/kscope2"
		fi
		echo "share/applications/io.github.termim.kscope2.desktop"
		for f in "$ROOT"/doc/en/*.md "$ROOT"/doc/en/*.png; do
			echo "share/kscope2/handbook/$(basename "$f")"
		done
		# "manual" is a link to the handbook
		for f in AUTHORS LICENSE LICENSE.FDL manual; do
			echo "share/doc/kscope2/$f"
		done
		echo "share/icons/hicolor/scalable/apps/kscope2.svg"
		for po in "$ROOT"/po/*/kscope2.po; do
			echo "share/locale/$(basename "$(dirname "$po")")/LC_MESSAGES/kscope2.mo"
		done
		echo "share/man/man1/kscope2.1"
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

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
DEST=$TMP/root
mkdir "$DEST"

log "DESTDIR=$DEST cmake --install $BUILD --prefix /usr"
if ! DESTDIR="$DEST" cmake --install "$BUILD" --prefix /usr > "$TMP/log" 2>&1; then
	cat "$TMP/log"
	log "cmake --install failed"
	exit 1
fi

expected_files "$BUILD_APP" > "$TMP/expected"

# Links count as files
(cd "$DEST" && find . ! -type d) | sed 's|^\./||' | LC_ALL=C sort > "$TMP/all"
if grep -v '^usr/' "$TMP/all"; then
	log "the files above are installed outside of the prefix"
	exit 1
fi
sed 's|^usr/||' "$TMP/all" > "$TMP/actual"
while IFS= read -r f; do
	[ ! -L "$DEST/usr/$f" ] || log "link: $f -> $(readlink "$DEST/usr/$f")"
done < "$TMP/actual"

# Packages of the old program have paths such as bin/kscope, share/doc/kscope and
# kscope.mo; a file with such a name would collide with them
COLLISIONS=$(grep -E '(^|/)kscope(/|\.|$)' "$TMP/actual" || true)
if [ -n "$COLLISIONS" ]; then
	while IFS= read -r f; do
		log "$f has the name of a file of the old kscope packages"
	done <<< "$COLLISIONS"
	exit 1
fi

if ! diff -u --label expected --label installed "$TMP/expected" "$TMP/actual"; then
	log "installed files differ from the packaging contract"
	exit 1
fi

log "$(wc -l < "$TMP/actual") files as expected"
