#!/bin/bash
#
# check-man.sh - check the manual page of KScope2.
#
# Usage:
#   tests/check-man.sh <manual-page> [<program>]
#
#   <manual-page>  doc/man/kscope2.1
#   <program>      the built kscope2; if given, the options in the page must be those of
#                  "kscope2 --help". The options of Qt (--help-all) are not compared, as
#                  they change with the version of Qt.
#
# The page is formatted with groff, or checked with mandoc without groff; every message
# is an error.
#
# Exit status: 0 if the page is right, 1 if not, 2 if neither groff nor mandoc is
# installed (CTest reports the test as skipped).

set -euo pipefail

log() {
	echo "[man] $*"
}

if [ $# -lt 1 ] || [ $# -gt 2 ] || [ ! -f "$1" ]; then
	echo "usage: check-man.sh <manual-page> [<program>]" >&2
	exit 1
fi
PAGE=$1
PROGRAM=${2:-}

# -Tutf8: the package groff-base of some systems has no device "ps", the default
if command -v groff > /dev/null; then
	CHECK=(groff -Tutf8 -man -ww -z "$PAGE")
elif command -v mandoc > /dev/null; then
	CHECK=(mandoc -T lint "$PAGE")
else
	log "missing tool: groff or mandoc"
	exit 2
fi
log "${CHECK[*]}"
status=0
out=$("${CHECK[@]}" 2>&1) || status=$?
if [ "$status" -ne 0 ] || [ -n "$out" ]; then
	echo "$out"
	log "the page has errors (exit $status)"
	exit 1
fi

# Prints the options at the start of the lines of the standard input, one per line.
options() {
	sed 's/\\//g' | sed -n '/^ *-/{s/^ *//; s/   .*//; p}' |
		{ grep -oE -- '(^|[^a-z-])--?[a-z][a-z-]*' || true; } |
		sed 's/^[^-]*//' | LC_ALL=C sort -u
}

if [ -z "$PROGRAM" ]; then
	log "no program given: the options are not compared"
	exit 0
fi
help=$(QT_QPA_PLATFORM=offscreen LANGUAGE=en_US "$PROGRAM" --help) || {
	log "$PROGRAM --help failed"
	exit 1
}
expected=$(sed -n '/^Options:/,/^Arguments:/p' <<< "$help" | options)
# The lines after .TP in the section OPTIONS, without the macro and quotes
actual=$(sed -n '/^\.SH OPTIONS/,/^\.SH FILES/p' "$PAGE" | grep -A 1 '^\.TP' |
	sed -n 's/^\.B[RI]* //p' | tr -d '"' | options)
[ -n "$expected" ] || { log "no options in the output of $PROGRAM --help"; exit 1; }
if ! diff -u --label "kscope2 --help" --label "$PAGE" <(echo "$expected") <(echo "$actual")
then
	log "the options differ"
	exit 1
fi
log "the page is right; options: $(tr '\n' ' ' <<< "$actual")"
