#!/bin/sh
#
# convert-qt3-forms.sh - convert the 20 KScope 1.6.2 Qt 3 Designer forms to the
# Qt 6 .ui format.
#
# Usage:
#   tools/forms/convert-qt3-forms.sh <out-dir>
#
# The forms are taken from the git tag v1.6.2, converted to Qt 4 by "uic3 -convert"
# inside the reference image (kscope-reference:1.6.2, built by
# tools/reference/run.sh --build; qt4-dev-tools is installed from
# archive.debian.org on each run), then post-processed by fixup-forms.py.
# welcomedlg.ui is written as welcomelayout.ui.
#
# Connections moved out of the forms are reported on stdout, or written to
# <out-dir>/moved-connections.txt when <out-dir> is not the repository's src/.
#
# Exit status: 0 on success, 1 on usage errors, 2 if Docker or the image is not
# available, other non-zero values when a conversion step fails.

set -eu

IMAGE=kscope-reference:1.6.2

if [ $# -ne 1 ]; then
	echo "usage: convert-qt3-forms.sh <out-dir>" >&2
	exit 1
fi

REPO=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
mkdir -p "$1"
OUT=$(cd "$1" && pwd)

if ! command -v docker >/dev/null 2>&1 ||
	! docker image inspect "$IMAGE" >/dev/null 2>&1; then
	echo "convert-qt3-forms: docker or $IMAGE missing" >&2
	exit 2
fi

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

git -C "$REPO" archive v1.6.2 src | tar -x -C "$WORK" --wildcards 'src/*.ui'

docker run --rm -v "$WORK:/work" "$IMAGE" sh -c '
	set -e
	apt-get -qq update
	apt-get -qq install -y --force-yes qt4-dev-tools >/dev/null
	mkdir /work/q4
	for f in /work/src/*.ui; do
		uic3 -convert "$f" -o "/work/q4/$(basename "$f")"
	done
	chown -R '"$(id -u):$(id -g)"' /work/q4' ||
	{ echo "convert-qt3-forms: uic3 conversion failed" >&2; exit 3; }

if [ "$OUT" = "$REPO/src" ]; then
	REPORT=/dev/stdout
else
	REPORT=$OUT/moved-connections.txt
	: > "$REPORT"
fi

N=0
for f in $(ls "$WORK"/q4/*.ui | sort); do
	BASE=$(basename "$f")
	TARGET=$BASE
	if [ "$BASE" = "welcomedlg.ui" ]; then
		TARGET=welcomelayout.ui
	fi
	python3 -I "$REPO/tools/forms/fixup-forms.py" "$f" "$OUT/$TARGET" "$BASE" \
		>> "$REPORT"
	N=$((N + 1))
done

echo "convert-qt3-forms: $N forms written to $OUT"
