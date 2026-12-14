#!/bin/sh
#
# check-kscoperc-roundtrip.sh - configuration files written by the Qt 6 port
# must read the same in KDE 3 KConfig (KScope 1.6.2) as files written by
# KDE 3 itself.
#
# Usage: tests/port/kde3/check-kscoperc-roundtrip.sh <path to cfgtool>
#
# For every case, cfgtool (the port) writes a kscoperc file, kde3cfgtool
# (KDE 3, in the reference image) reads it, and the dump must equal the
# committed KDE 3 dump fixtures/kscoperc/kde3/<case>.out.
#
# Exit status: 0 all cases equal, 1 a difference or failure, 2 Docker or the
# reference image missing (CTest reports the test as skipped).

set -eu

VERBOSE=${VERBOSE:-1}

log() {
	if [ "$VERBOSE" != "0" ]; then
		echo "[kde3] $*" >&2
	fi
}

if [ $# -ne 1 ]; then
	echo "usage: $0 <cfgtool>" >&2
	exit 1
fi
CFGTOOL=$1

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd -P)
FIXTURES=$(cd "$SCRIPT_DIR/../fixtures/kscoperc" && pwd -P)
TOOL=$SCRIPT_DIR/kde3cfgtool.sh

KDE3_WORK=$(mktemp -d "${TMPDIR:-/tmp}/kde3-roundtrip.XXXXXX")
KDE3_WORK=$(cd "$KDE3_WORK" && pwd -P)
export KDE3_WORK
# shellcheck disable=SC2064
trap "rm -rf '$KDE3_WORK'" EXIT INT TERM

failed=0
total=0
for case_file in $(ls "$FIXTURES"/cases/*.in | sort); do
	name=$(basename "$case_file" .in)
	total=$((total + 1))
	mkdir -p "$KDE3_WORK/$name"
	"$CFGTOOL" write "$case_file" "$KDE3_WORK/$name/kscoperc"
	set +e
	"$TOOL" read "$KDE3_WORK/$name/kscoperc" > "$KDE3_WORK/$name.out"
	rc=$?
	set -e
	if [ $rc -eq 2 ]; then
		exit 2
	fi
	if [ $rc -ne 0 ]; then
		echo "[kde3] FAIL $name: kde3cfgtool exited with $rc" >&2
		failed=$((failed + 1))
		continue
	fi
	if diff -u "$FIXTURES/kde3/$name.out" "$KDE3_WORK/$name.out" >&2; then
		log "ok   $name"
	else
		echo "[kde3] FAIL $name: KDE 3 reads the port's file differently" >&2
		failed=$((failed + 1))
	fi
done

log "$((total - failed)) of $total cases equal"
[ $failed -eq 0 ]
