#!/bin/bash
#
# check-packaging.sh - validate the KScope desktop entry and AppStream metainfo.
#
# Usage:
#   tests/check-packaging.sh desktop|appstream
#
#   desktop    desktop-file-validate src/io.github.termim.kscope2.desktop
#   appstream  appstreamcli validate --no-net src/io.github.termim.kscope2.metainfo.xml
#
# Exit status: 0 valid, 1 invalid (the tool output is printed), 2 the validator is
# not installed (CTest reports the test as skipped).

set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)

log() {
	echo "[pkg] $*"
}

need() {
	if ! command -v "$1" > /dev/null; then
		log "missing tool: $1"
		exit 2
	fi
}

case "${1:-}" in
desktop)
	need desktop-file-validate
	file="$ROOT/src/io.github.termim.kscope2.desktop"
	status=0
	out=$(desktop-file-validate "$file" 2>&1) || status=$?
	if [ "$status" -ne 0 ] || [ -n "$out" ]; then
		echo "$out"
		log "desktop file invalid: $file (exit $status)"
		exit 1
	fi
	log "desktop file valid"
	;;
appstream)
	need appstreamcli
	file="$ROOT/src/io.github.termim.kscope2.metainfo.xml"
	if ! appstreamcli validate --no-net "$file"; then
		log "metainfo invalid: $file"
		exit 1
	fi
	log "metainfo valid"
	;;
*)
	echo "usage: check-packaging.sh desktop|appstream" >&2
	exit 1
	;;
esac
