#!/bin/sh
#
# check-fixtures.sh - regenerate the baseline tool-output fixtures and compare them
# with the committed golden files in tests/baseline/fixtures/.
#
# Usage: check-fixtures.sh
#
# Exit codes:
#   0  regenerated output matches the golden files
#   1  drift: the diff is printed (tool versions are compared first)
#   2  a required tool is missing or the capture failed
#
# tests/baseline/fixtures-2008/ is a frozen historical reference and is not checked.
#
# Environment: VERBOSE=0 only prints the result and errors.

set -eu

LC_ALL=C
export LC_ALL

VERBOSE=${VERBOSE:-1}

log() {
	if [ "$VERBOSE" != "0" ]; then
		echo "[check] $*" >&2
	fi
}

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
GOLDEN="$SCRIPT_DIR/fixtures"

if [ ! -d "$GOLDEN" ]; then
	echo "[check] ERROR: golden fixtures not found: $GOLDEN" >&2
	exit 2
fi

TMP=$(mktemp -d "${TMPDIR:-/tmp}/kscope-check.XXXXXX")
trap 'rm -rf "$TMP"' EXIT INT TERM

log "regenerating fixtures into $TMP"
status=0
VERBOSE=$VERBOSE "$SCRIPT_DIR/capture-fixtures.sh" "$TMP/fixtures" || status=$?
if [ "$status" -ne 0 ]; then
	echo "[check] ERROR: capture-fixtures.sh failed with exit $status" >&2
	exit 2
fi

if ! cmp -s "$GOLDEN/VERSIONS" "$TMP/fixtures/VERSIONS"; then
	echo "[check] WARN: tool versions differ (golden vs. current):" >&2
	diff "$GOLDEN/VERSIONS" "$TMP/fixtures/VERSIONS" >&2 || true
fi

total=$(cd "$GOLDEN" && find . -type f | wc -l | tr -d ' ')

log "comparing $total golden files"
if diff -ru "$GOLDEN" "$TMP/fixtures" >"$TMP/diff"; then
	echo "[check] OK: $total files match"
	exit 0
fi

changed=$(grep -c '^diff -ru\|^Only in' "$TMP/diff" || true)
cat "$TMP/diff"
echo "[check] FAIL: $changed files differ"
exit 1
