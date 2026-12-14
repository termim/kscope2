#!/bin/sh
#
# generate-kscoperc-fixtures.sh - regenerate the KDE 3 kscoperc fixtures.
#
# For every case in tests/port/fixtures/kscoperc/cases/*.in, KDE 3 KConfig (as
# used by KScope 1.6.2) writes fixtures/kscoperc/kde3/<case>/kscoperc and reads
# it back into fixtures/kscoperc/kde3/<case>.out. The outputs are committed and
# read by the "kscopeconfig" CTest test; never edit them by hand.
#
# Exit status: 0 success, 1 failure, 2 Docker or the reference image missing.

set -eu

VERBOSE=${VERBOSE:-1}

log() {
	if [ "$VERBOSE" != "0" ]; then
		echo "[kde3] $*" >&2
	fi
}

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd -P)
FIXTURES=$(cd "$SCRIPT_DIR/../fixtures/kscoperc" && pwd -P)
TOOL=$SCRIPT_DIR/kde3cfgtool.sh

KDE3_WORK=$(mktemp -d "${TMPDIR:-/tmp}/kde3-fixtures.XXXXXX")
KDE3_WORK=$(cd "$KDE3_WORK" && pwd -P)
export KDE3_WORK
# shellcheck disable=SC2064
trap "rm -rf '$KDE3_WORK'" EXIT INT TERM

mkdir -p "$FIXTURES/kde3"
for case_file in $(ls "$FIXTURES"/cases/*.in | sort); do
	name=$(basename "$case_file" .in)
	log "case $name"
	mkdir -p "$KDE3_WORK/$name"
	"$TOOL" write "$case_file" "$KDE3_WORK/$name/kscoperc"
	mkdir -p "$FIXTURES/kde3/$name"
	cp "$KDE3_WORK/$name/kscoperc" "$FIXTURES/kde3/$name/kscoperc"
	"$TOOL" read "$KDE3_WORK/$name/kscoperc" > "$FIXTURES/kde3/$name.out"
done
log "fixtures written to $FIXTURES/kde3"
