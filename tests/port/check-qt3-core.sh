#!/bin/sh
#
# check-qt3-core.sh - report Qt 3 core-API uses that remain in src/.
#
# Usage: tests/port/check-qt3-core.sh [--summary]
#   --summary   print only the per-pattern counts, not every hit
#
# Patterns and replacement hints: tests/port/qt3-core-apis.txt
# ("<grep -E pattern> => <hint>", one per line, # comments).
#
# Exit codes: 0 no hits, 1 hits remain, 2 usage error or missing input.
#
# Environment: VERBOSE=0 prints only the final result line.

set -eu

LC_ALL=C
export LC_ALL

VERBOSE=${VERBOSE:-1}

log() {
	if [ "$VERBOSE" != "0" ]; then
		echo "[qt3scan] $*"
	fi
}

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$SCRIPT_DIR/../.." && pwd)
PATTERNS="$SCRIPT_DIR/qt3-core-apis.txt"

SUMMARY=0
case "${1:-}" in
"") ;;
--summary) SUMMARY=1 ;;
*)
	echo "usage: $0 [--summary]" >&2
	exit 2
	;;
esac

if [ ! -r "$PATTERNS" ]; then
	echo "[qt3scan] ERROR: pattern file not found: $PATTERNS" >&2
	exit 2
fi

cd "$REPO"
FILES=$(ls src/*.cpp src/*.h src/*.ypp src/*.lpp 2>/dev/null)
nfiles=$(echo "$FILES" | wc -l | tr -d ' ')
log "scanning $nfiles files"

total=0
# Read "pattern => hint" lines; skip comments and blank lines.
grep -v '^[[:space:]]*#' "$PATTERNS" | grep -v '^[[:space:]]*$' | {
	while IFS= read -r line; do
		pattern=${line%% => *}
		hint=${line#* => }
		# shellcheck disable=SC2086
		hits=$(grep -nE "$pattern" $FILES || true)
		if [ -z "$hits" ]; then
			count=0
		else
			count=$(echo "$hits" | wc -l | tr -d ' ')
		fi
		total=$((total + count))
		if [ "$count" -gt 0 ]; then
			log "$(printf '%4d  %-45s -> %s' "$count" "$pattern" "$hint")"
			if [ "$SUMMARY" = "0" ] && [ "$VERBOSE" != "0" ]; then
				echo "$hits" | sed 's/^/        /'
			fi
		fi
	done
	if [ "$total" -eq 0 ]; then
		echo "[qt3scan] OK: no Qt 3 core-API uses in $nfiles files"
		exit 0
	fi
	echo "[qt3scan] $total hit(s) remain"
	exit 1
}
