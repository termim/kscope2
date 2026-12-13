#!/bin/sh
#
# generate-project-fixtures.sh - regenerate the KDE 3 project-file fixtures.
#
# For every case in tests/port/fixtures/project/cases/*.in, KDE 3 KConfig (as
# used by KScope 1.6.2) writes fixtures/project/kde3/<case>/cscope.proj and
# reads it back into fixtures/project/kde3/<case>.out. The outputs are
# committed and read by the "project" CTest test; never edit them by hand.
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
FIXTURES=$(cd "$SCRIPT_DIR/../fixtures/project" && pwd -P)
TOOL=$SCRIPT_DIR/kde3projtool.sh

KDE3_WORK=$(mktemp -d "${TMPDIR:-/tmp}/kde3-fixtures.XXXXXX")
export KDE3_WORK
# shellcheck disable=SC2064
trap "rm -rf '$KDE3_WORK'" EXIT INT TERM

mkdir -p "$FIXTURES/kde3"
for case_file in $(ls "$FIXTURES"/cases/*.in | sort); do
	name=$(basename "$case_file" .in)
	log "case $name"
	"$TOOL" write "$case_file" "$KDE3_WORK/$name"
	mkdir -p "$FIXTURES/kde3/$name"
	cp "$KDE3_WORK/$name/cscope.proj" "$FIXTURES/kde3/$name/cscope.proj"
	"$TOOL" read "$KDE3_WORK/$name" > "$FIXTURES/kde3/$name.out"
done
log "fixtures written to $FIXTURES/kde3"
