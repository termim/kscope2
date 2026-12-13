#!/bin/sh
#
# run-probe.sh - configure, build and self-test the Qt 6 + KTextEditor stack probe,
# then list the Qt/KF6 libraries it actually links.
#
# Usage: tools/stack-probe/run-probe.sh [BUILD_DIR]
#   BUILD_DIR defaults to a temporary directory that is removed afterwards.
#
# Environment:
#   VERBOSE=0   only print errors and the final result (default 1)
#   PROBE_DEBUG=1   also enable the probe's qCDebug output (kscope.probe.debug)
#
# Exit codes: 0 all checks passed, 1 a probe check failed,
#             2 a tool is missing or configure/build failed.

set -eu

VERBOSE=${VERBOSE:-1}
PROBE_DEBUG=${PROBE_DEBUG:-0}

log() {
	if [ "$VERBOSE" != "0" ]; then
		echo "[probe] $*" >&2
	fi
}

die() {
	echo "[probe] ERROR: $*" >&2
	exit 2
}

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$SCRIPT_DIR/../.." && pwd)

for tool in cmake ldd; do
	command -v "$tool" >/dev/null 2>&1 || die "$tool not found"
done

if [ $# -ge 1 ]; then
	BUILD=$1
	mkdir -p "$BUILD"
else
	BUILD=$(mktemp -d "${TMPDIR:-/tmp}/kscope-probe.XXXXXX")
	trap 'rm -rf "$BUILD"' EXIT INT TERM
fi

log "repository: $REPO"
log "build dir: $BUILD"

start=$(date +%s)
log "configure: cmake -S $SCRIPT_DIR -B $BUILD"
if ! cmake -S "$SCRIPT_DIR" -B "$BUILD" >"$BUILD/configure.log" 2>&1; then
	cat "$BUILD/configure.log" >&2
	die "configure failed"
fi
grep 'stack-probe:' "$BUILD/configure.log" | sed 's/^-- /[probe]   /' >&2 || true

log "build: cmake --build $BUILD"
if ! cmake --build "$BUILD" >"$BUILD/build.log" 2>&1; then
	cat "$BUILD/build.log" >&2
	die "build failed"
fi
end=$(date +%s)
log "configure + build took $((end - start)) s"

# Force Qt logging to stderr (otherwise it may go to journald when not on a tty).
QT_FORCE_STDERR_LOGGING=1
QT_QPA_PLATFORM=offscreen
export QT_FORCE_STDERR_LOGGING QT_QPA_PLATFORM
if [ "$PROBE_DEBUG" = "1" ]; then
	QT_LOGGING_RULES="kscope.probe.debug=true"
	export QT_LOGGING_RULES
fi

log "self-test: stack-probe --self-test --repo $REPO"
status=0
"$BUILD/stack-probe" --self-test --repo "$REPO" || status=$?

echo
echo "Direct link libraries (CMake): Qt6::Widgets KF6::TextEditor KF6::ConfigCore"
echo "Shared libraries loaded (ldd):"
ldd "$BUILD/stack-probe" | awk '{print $1}' | grep -E '^lib(KF6|Qt6)' | LC_ALL=C sort \
	| sed 's/^/  /'
kf6=$(ldd "$BUILD/stack-probe" | grep -c '^[[:space:]]*libKF6' || true)
qt6=$(ldd "$BUILD/stack-probe" | grep -c '^[[:space:]]*libQt6' || true)
echo "Totals: $kf6 KF6 libraries, $qt6 Qt 6 libraries"

if [ "$status" -ne 0 ]; then
	log "self-test FAILED (exit $status)"
	exit 1
fi
log "self-test passed"
