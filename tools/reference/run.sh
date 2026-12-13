#!/bin/sh
#
# run.sh - start the KScope 1.6.2 reference build (see Dockerfile in this directory).
#
# Usage:
#   tools/reference/run.sh            run KScope on the host X display (X11 forwarding)
#   tools/reference/run.sh --vnc      run KScope under Xvfb, reachable via VNC on :5900
#   tools/reference/run.sh --shell    open a shell in the container
#   tools/reference/run.sh --build    (re)build the image first, then exit
#
# The repository is mounted read-write at /repo, so the baseline sample is at
# /repo/tests/baseline/sample. KScope settings persist in a named volume
# (kscope-reference-home), so projects and preferences survive restarts.
#
# Environment:
#   IMAGE     image tag (default kscope-reference:1.6.2)
#   VERBOSE=0 only print errors

set -eu

IMAGE=${IMAGE:-kscope-reference:1.6.2}
VERBOSE=${VERBOSE:-1}

log() {
	if [ "$VERBOSE" != "0" ]; then
		echo "[reference] $*" >&2
	fi
}

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$SCRIPT_DIR/../.." && pwd)
MODE=${1:-x11}

# The image is built from the pristine 1.6.2 source (git tag v1.6.2), not from the
# working tree: the port removes the autotools files that the 1.6.2 build needs.
REF_TAG=v1.6.2

build_image() {
	if ! command -v git >/dev/null 2>&1; then
		echo "[reference] ERROR: git not found" >&2
		exit 2
	fi
	if ! commit=$(git -C "$REPO" rev-parse --verify --quiet "$REF_TAG^{commit}"); then
		echo "[reference] ERROR: tag $REF_TAG missing; create it with: git tag $REF_TAG d18840c" >&2
		exit 2
	fi
	context=$(mktemp -d "${TMPDIR:-/tmp}/kscope-reference.XXXXXX")
	# shellcheck disable=SC2064
	trap "rm -rf '$context'" EXIT INT TERM
	log "archiving $REF_TAG ($commit) into $context"
	git -C "$REPO" archive --format=tar "$REF_TAG" | tar -x -C "$context"
	cp "$SCRIPT_DIR/Dockerfile" "$context/Dockerfile"
	log "building $IMAGE"
	docker build -t "$IMAGE" "$context"
	rm -rf "$context"
	trap - EXIT INT TERM
	log "built $IMAGE ($(docker image inspect --format '{{.Id}}' "$IMAGE"))"
}

if [ "$MODE" = "--build" ]; then
	build_image
	exit 0
fi

if ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
	log "image $IMAGE not found"
	build_image
fi

COMMON="--rm -it -v $REPO:/repo -v kscope-reference-home:/root -w /repo/tests/baseline/sample"
log "image: $IMAGE ($(docker image inspect --format '{{.Id}}' "$IMAGE"))"

case "$MODE" in
x11)
	: "${DISPLAY:?DISPLAY is not set; use --vnc on hosts without X}"
	log "starting kscope on DISPLAY=$DISPLAY"
	log "if the window does not appear, allow local clients: xhost +local:"
	# shellcheck disable=SC2086
	exec docker run $COMMON -e DISPLAY="$DISPLAY" \
		-v /tmp/.X11-unix:/tmp/.X11-unix "$IMAGE" kscope
	;;
--vnc)
	log "starting Xvfb + x11vnc; connect a VNC viewer to localhost:5900"
	# shellcheck disable=SC2086
	exec docker run $COMMON -p 127.0.0.1:5900:5900 "$IMAGE" sh -c '
		Xvfb :1 -screen 0 1600x1000x24 &
		sleep 2
		x11vnc -display :1 -forever -nopw -quiet &
		DISPLAY=:1 kscope'
	;;
--shell)
	log "opening a shell; the repository is at /repo"
	# shellcheck disable=SC2086
	exec docker run $COMMON "$IMAGE" bash
	;;
*)
	echo "usage: $0 [--vnc|--shell|--build]" >&2
	exit 2
	;;
esac
