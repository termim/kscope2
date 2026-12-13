#!/bin/sh
#
# kde3projtool.sh - build and run kde3projtool (KDE 3 KConfig project-file
# reader/writer) inside the KScope 1.6.2 reference image.
#
# Usage:
#   tests/port/kde3/kde3projtool.sh write <case.in> <dir>
#   tests/port/kde3/kde3projtool.sh read <dir>
#
# Paths must be absolute and lie inside the repository (mounted read-only) or
# inside $KDE3_WORK (mounted read-write; a new temporary directory if unset).
# The helper binary is compiled once into $KDE3_WORK/.kde3projtool.
#
# Environment:
#   IMAGE      reference image (default kscope-reference:1.6.2, built by
#              tools/reference/run.sh --build)
#   KDE3_WORK  host work directory shared with the container
#   VERBOSE=0  only print errors
#
# Exit status: the helper's status; 2 if Docker or the image is not available.

set -eu

IMAGE=${IMAGE:-kscope-reference:1.6.2}
VERBOSE=${VERBOSE:-1}

log() {
	if [ "$VERBOSE" != "0" ]; then
		echo "[kde3] $*" >&2
	fi
}

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd -P)
REPO=$(cd "$SCRIPT_DIR/../../.." && pwd -P)

if ! command -v docker >/dev/null 2>&1; then
	echo "[kde3] SKIP: docker not found" >&2
	exit 2
fi
if ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
	echo "[kde3] SKIP: image $IMAGE not found (build it with tools/reference/run.sh --build)" >&2
	exit 2
fi

if [ -z "${KDE3_WORK:-}" ]; then
	KDE3_WORK=$(mktemp -d "${TMPDIR:-/tmp}/kde3projtool.XXXXXX")
	log "work directory $KDE3_WORK"
fi
WORK=$(cd "$KDE3_WORK" && pwd -P)

# Translate host paths to container paths
n=0
for arg in "$@"; do
	case "$arg" in
	"$WORK"|"$WORK"/*) arg="/work${arg#"$WORK"}" ;;
	"$REPO"|"$REPO"/*) arg="/repo${arg#"$REPO"}" ;;
	/*)
		echo "[kde3] ERROR: path outside the repository and KDE3_WORK: $arg" >&2
		exit 1
		;;
	esac
	if [ $n -eq 0 ]; then
		set --
	fi
	set -- "$@" "$arg"
	n=$((n + 1))
done

log "run kde3projtool $*"
exec docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp \
	-v "$REPO:/repo:ro" -v "$WORK:/work" --entrypoint /bin/sh "$IMAGE" -c '
set -e
src=/repo/tests/port/kde3/kde3projtool.cpp
bin=/work/.kde3projtool
if [ ! -x "$bin" ] || [ "$src" -nt "$bin" ]; then
	g++ -O0 -o "$bin" "$src" -I/usr/include/kde -I/usr/share/qt3/include \
		-lkdecore -lqt-mt
fi
exec "$bin" "$@"' sh "$@"
