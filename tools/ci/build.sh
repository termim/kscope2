#!/bin/bash
#
# build.sh - build and test KScope and make its package, with the packages of
# install-deps.sh. Works on a copy of the source tree, so that the tree is not changed.
#
# Usage:
#   tools/ci/build.sh <output-dir>
#
#   <output-dir>  gets the deb or rpm; if a step fails, also the directory "logs"
#
# Started as root, it creates the user "builder" and continues as that user, as some
# tests need files that they may not read or write.
# KSCOPE_CI_JOBS limits the number of compilers that run at the same time.
#
# Exit status: 0 if the package is made and every test ran and passed, 1 otherwise.

set -euo pipefail

LOG_TAG=build
SELF=$(readlink -f "$0")
ROOT=$(cd "$(dirname "$SELF")/../.." && pwd)
. "$ROOT/tools/ci/common.sh"

# Tests that may be skipped, as extended regular expressions with their reason:
#   KNOWN_SKIPS=("TestName::function")  # why
KNOWN_SKIPS=()

JOBS=${KSCOPE_CI_JOBS:-$(nproc)}

# Runs one step and logs its duration.
# $1: name; the rest: the command
step() {
	local name=$1 start=$SECONDS status=0
	shift
	[ -z "${GITHUB_ACTIONS:-}" ] || echo "::group::$name"
	log "$name: $*"
	"$@" || status=$?
	[ -z "${GITHUB_ACTIONS:-}" ] || echo "::endgroup::"
	if [ "$status" -ne 0 ]; then
		log "ERROR: $name failed with status $status after $((SECONDS - start)) s" >&2
		return 1
	fi
	log "$name: done in $((SECONDS - start)) s"
}

# A skipped test counts as passed for CTest, so look for them in the results.
check_skips() {
	local log_file=build/Testing/Temporary/LastTest.log known found
	[ -s "$log_file" ] || die "no results in $log_file"
	found=$(grep -aE '^SKIP +:' "$log_file" || true)
	for known in "${KNOWN_SKIPS[@]}"; do
		found=$(grep -vE "$known" <<< "$found" || true)
	done
	# Tests that are no Qt Tests tell it by their exit status
	found+=$(grep -aE '(Skipped|Not Run)' ctest.out || true)
	if [ -n "$found" ]; then
		echo "$found"
		return 1
	fi
}

# One test at a time: some depend on the time that a step takes.
run_tests() {
	ctest --test-dir build -LE tools --output-on-failure --timeout 300 2>&1 | tee ctest.out
}

make_package() {
	(cd build && cpack)
}

# The part for the normal user. $1: directory with the copy "src" of the sources
build_in() {
	cd "$1/src"
	umask 022
	export LANG=en_US.UTF-8
	unset LC_ALL LANGUAGE
	mkdir -p "$1/out/logs"
	trap 'cp -f build/CMakeCache.txt build/Testing/Temporary/LastTest.log "'"$1"'/out/logs/" \
		2> /dev/null || true' EXIT
	step configure cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_INSTALL_PREFIX=/usr
	step build cmake --build build --parallel "$JOBS"
	step tests run_tests
	step "check for skipped tests" check_skips
	step package make_package
	cp build/kscope2[-_]*.deb build/kscope2[-_]*.rpm "$1/out/" 2> /dev/null || true
	[ "$(find "$1/out" -maxdepth 1 -type f | wc -l)" -eq 1 ] || die "expected one package"
	trap - EXIT
	rm -r "$1/out/logs"
}

if [ "${1:-}" = "--in" ]; then
	build_in "$2"
	exit 0
fi

[ $# -eq 1 ] || die "usage: build.sh <output-dir>"
mkdir -p "$1"
OUT=$(readlink -f "$1")
detect_system

WORK=$(mktemp -d /var/tmp/kscope-build.XXXXXX)
trap 'rm -rf "$WORK"' EXIT
mkdir "$WORK/src" "$WORK/home" "$WORK/out"
# Without hidden files at the top, such as .git, and without builds
tar -C "$ROOT" --exclude='./.*' --exclude=./build --exclude='./build-*' -cf - . |
	tar -C "$WORK/src" -xf - --no-same-owner
log "sources copied to $WORK/src"

status=0
if [ "$(id -u)" -eq 0 ]; then
	id builder > /dev/null 2>&1 || useradd -M -s /bin/bash builder
	chown -R builder "$WORK"
	log "continuing as the user builder"
	runuser -u builder -- env HOME="$WORK/home" USER=builder LOGNAME=builder \
		bash "$WORK/src/tools/ci/build.sh" --in "$WORK" || status=$?
else
	HOME="$WORK/home" bash "$WORK/src/tools/ci/build.sh" --in "$WORK" || status=$?
fi

# The owner of the output directory also gets the files
chown -R --reference="$OUT" "$WORK/out" 2> /dev/null || true
cp -a "$WORK/out/." "$OUT/"
[ "$status" -eq 0 ] || die "failed; see $OUT/logs"
log "package: $(cd "$OUT" && ls kscope2[-_]*)"
