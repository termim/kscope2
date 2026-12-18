#!/bin/bash
#
# check-build-share.sh - check that the build directory has the data files that a program
# started from it needs (src/frontends/datafiles.cpp).
#
# Usage:
#   tests/check-build-share.sh <share-dir>
#
#   <share-dir>  the "share" directory next to the built executable
#
# Exit status: 0 if the files are those of the source tree, 1 otherwise.

set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)

if [ $# -ne 1 ]; then
	echo "usage: check-build-share.sh <share-dir>" >&2
	exit 1
fi

cmp "$1/kscope/kscope_config" "$ROOT/src/kscope_config"
cmp "$1/doc/kscope/handbook/index.md" "$ROOT/doc/en/index.md"
echo "[build-share] the script and the handbook are in place"
