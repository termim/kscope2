#!/bin/bash
#
# run-local.sh - run the steps of the GitHub workflow in Docker: build, test and package
# in one container, then check the package in a fresh one.
#
# Usage:
#   tools/ci/run-local.sh [image...]      by default all the images of the workflow
#
# The source tree is mounted read-only. The results are in build/ci/<image>/: the package,
# for an rpm also the source rpm, build.log, package.log and, after a failure, logs/.
#   KSCOPE_CI_JOBS         compilers that run at the same time (default: all processors)
#   KSCOPE_CI_DOCKER_ARGS  further arguments of "docker run", such as "--memory 3g"
#
# Exit status: 0 if every image passes, 1 otherwise.

set -uo pipefail

LOG_TAG=local
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
. "$ROOT/tools/ci/common.sh"

IMAGES=("$@")
[ $# -gt 0 ] || IMAGES=(debian:13 ubuntu:26.04 fedora:45 opensuse/leap:16.0
	rosalab/rosa13)
read -ra DOCKER_ARGS <<< "${KSCOPE_CI_DOCKER_ARGS:-}"
command -v docker > /dev/null || die "docker is not installed"

# $1: image, $2: results directory, $3: log file, $4: commands
in_container() {
	docker run --rm ${DOCKER_ARGS[@]+"${DOCKER_ARGS[@]}"} \
		-e KSCOPE_CI_JOBS="${KSCOPE_CI_JOBS:-}" \
		-v "$ROOT:/src:ro" -v "$2:/out" "$1" bash -c "$4" > "$3" 2>&1
}

SUMMARY=()
STATUS=0
for image in "${IMAGES[@]}"; do
	out=$ROOT/build/ci/${image//[:\/]/-}
	rm -rf "$out"
	mkdir -p "$out"
	start=$SECONDS
	result=passed
	log "$image: building, see $out/build.log"
	if ! in_container "$image" "$out" "$out/build.log" \
		'/src/tools/ci/install-deps.sh && /src/tools/ci/build.sh /out'; then
		result="build FAILED"
	else
		# The pattern matches amd64.deb and x86_64.rpm, but not the source rpm
		log "$image: checking the package, see $out/package.log"
		if ! in_container "$image" "$out" "$out/package.log" \
			'/src/tools/ci/check-package.sh /out/kscope2[-_]*64.[dr]*'; then
			result="package check FAILED"
		fi
	fi
	if [ "$result" != passed ]; then
		STATUS=1
		tail -n 40 "$out"/build.log "$out"/package.log 2> /dev/null
	fi
	log "$image: $result after $((SECONDS - start)) s"
	SUMMARY+=("$image: $result")
done

log "summary:"
for line in "${SUMMARY[@]}"; do
	log "  $line"
done
exit $STATUS
