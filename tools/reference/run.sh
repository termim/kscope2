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

build_image() {
	log "building $IMAGE from $REPO"
	docker build -f "$SCRIPT_DIR/Dockerfile" -t "$IMAGE" "$REPO"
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
