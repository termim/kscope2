#!/bin/bash
#
# build.sh - build the package of KScope from the files in packaging/, with all tests, as
# a distribution does: from a source archive and with the packages of install-deps.sh.
# Works on a copy of the source tree, so that the tree is not changed; changes that are
# not committed are included.
#
# Usage:
#   tools/ci/build.sh <output-dir>
#
#   <output-dir>  gets the deb, or the rpm and its source rpm; if a step fails, also the
#                 directory "logs"
#
# Started as root, it creates the user "builder" and continues as that user, as some
# tests need files that they may not read or write.
# KSCOPE_CI_JOBS limits the number of compilers that run at the same time.
#
# Exit status: 0 if the package is made, every test ran and passed, the source rpm is
# complete, and the linter of the system reports no error; 1 otherwise.

set -euo pipefail

LOG_TAG=build
SELF=$(readlink -f "$0")
ROOT=$(cd "$(dirname "$SELF")/../.." && pwd)
. "$ROOT/tools/ci/common.sh"

# Tests that may be skipped, as extended regular expressions with their reason:
#   KNOWN_SKIPS=("TestName::function")  # why
KNOWN_SKIPS=()

JOBS=${KSCOPE_CI_JOBS:-$(nproc)}
VERSION=$(sed -n 's/^project(kscope2 VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")
[ -n "$VERSION" ] || die "no version in CMakeLists.txt"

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

# Runs a command and keeps its output in $OUTPUT.
keep_output() {
	"$@" 2>&1 | tee "$OUTPUT"
}

# Changes the first line of a file that matches, so that our own packages are older than
# those of the distribution with the same version (docs/packaging.md). The files may have
# any release number; debian/changelog can have older entries for the same version.
# $1: file, $2: extended regular expression for the line, $3: sed command for it
set_release() {
	local line
	line=$(grep -nE -m 1 "$2" "$1" | cut -d : -f 1) || die "$1: no line matches \"$2\""
	sed -i -E "$line$3" "$1"
	log "release: $(grep -nE -m 1 '^Release:|^kscope2 \(' "$1")"
}

# --- The packages ------------------------------------------------------------------------
# Each sets PACKAGES to all the binary packages that were made, and build_rpm also sets
# SOURCE_PACKAGE to the source rpm. $1: working directory

build_rpm() {
	local top=$1/rpm spec=$1/rpm/SPECS/kscope2.spec name
	local -a sources
	mkdir -p "$top/SPECS" "$top/SOURCES"
	cp "$ARCHIVE" "$top/SOURCES/"
	cp "$ROOT/packaging/$PACKAGING"/* "$top/SOURCES/"
	mv "$top/SOURCES/kscope2.spec" "$spec"
	case "$OS_ID" in
	fedora)
		set_release "$spec" '^Release:[[:space:]]+[0-9]+%\{\?dist\}$' 's/[0-9]+%/0%/'
		;;
	opensuse-leap)
		set_release "$spec" '^Release:[[:space:]]+0$' "s/0\$/bp${OS_VERSION//./}.0/"
		;;
	rosa)
		set_release "$spec" '^Release:[[:space:]]+[0-9]+$' 's/[0-9]+$/0/'
		;;
	esac
	# --noclean: newer versions of rpm would delete the build directory with the results
	# of the tests
	step package keep_output rpmbuild -ba --noclean --define "_topdir $top" \
		--define "_smp_build_ncpus $JOBS" "$spec"
	mapfile -t PACKAGES < <(find "$top/RPMS" -name '*.rpm' | sort)
	mapfile -t sources < <(find "$top/SRPMS" -name '*.src.rpm' | sort)
	[ "${#sources[@]}" -eq 1 ] || die "expected one source rpm, got ${#sources[@]}"
	SOURCE_PACKAGE=${sources[0]}
	if [ "$OS_ID" = rosa ]; then
		# rpmbuild adds the tag of ROSA only to the names of the binary packages, but the
		# name of a download must tell its system
		name=${SOURCE_PACKAGE%.src.rpm}-rosa$OS_VERSION.src.rpm
		log "renamed: $(basename "$SOURCE_PACKAGE") to $(basename "$name")"
		mv "$SOURCE_PACKAGE" "$name"
		SOURCE_PACKAGE=$name
	fi
}

build_deb() {
	local suffix=$OS_ID$OS_VERSION
	[ "$OS_ID" != debian ] || suffix=deb$OS_VERSION
	tar -C "$1" -xf "$ARCHIVE"
	cp -a "$1/kscope2-$VERSION/packaging/debian" "$1/kscope2-$VERSION/debian"
	cd "$1/kscope2-$VERSION"
	set_release debian/changelog "^kscope2 \\(${VERSION//./\\.}-[0-9]+\\) " \
		"s/-([0-9]+)\\)/-\\1~$suffix)/"
	step package keep_output env "DEB_BUILD_OPTIONS=parallel=$JOBS" \
		dpkg-buildpackage -b -us -uc
	cd "$1"
	mapfile -t PACKAGES < <(find "$1" -maxdepth 1 -name '*.*deb' | sort)
}

# --- Checks of the result ----------------------------------------------------------------
# A skipped test counts as passed for CTest, so look for them in the results. A test that
# is no Qt Test tells it by its exit status, which only the output of CTest shows.
check_skips() {
	local known found
	[ -s "$TEST_LOG" ] || die "no results of the tests"
	grep -aE '^100% tests passed' "$OUTPUT" || die "no summary of the tests in $OUTPUT"
	found=$(
		grep -aE '^SKIP +:' "$TEST_LOG" || true
		grep -aE '\*\*\*(Skipped|Not Run)' "$OUTPUT" || true
	)
	for known in "${KNOWN_SKIPS[@]}"; do
		found=$(grep -vE "$known" <<< "$found" || true)
	done
	if [ -n "$found" ]; then
		echo "$found"
		return 1
	fi
}

# Sets PACKAGE to the only package that is not one with debugging information.
choose_package() {
	local file
	local -a chosen=()
	for file in "${PACKAGES[@]}"; do
		case "$(basename "$file")" in
		*-debuginfo-* | *-debugsource-* | *-dbgsym_* | *.ddeb)
			log "made, not used: $(basename "$file")"
			;;
		*)
			log "made: $(basename "$file")"
			chosen+=("$file")
			;;
		esac
	done
	[ "${#chosen[@]}" -eq 1 ] || die "expected one package, got ${#chosen[@]}"
	PACKAGE=${chosen[0]}
}

# Checks the name of the source rpm, and that it has the spec and the sources, only.
check_source_package() {
	local expected actual
	expected=$(basename "$PACKAGE" ".$(uname -m).rpm").src.rpm
	actual=$(basename "$SOURCE_PACKAGE")
	[ "$actual" = "$expected" ] || die "source rpm: expected \"$expected\", got \"$actual\""
	expected="kscope2-$VERSION.tar.gz kscope2.spec"
	actual=$(rpm -qpl "$SOURCE_PACKAGE" | LC_ALL=C sort | paste -sd ' ')
	[ "$actual" = "$expected" ] ||
		die "files in the source rpm: expected \"$expected\", got \"$actual\""
	log "source rpm: $(basename "$SOURCE_PACKAGE") with $actual"
}

# Runs rpmlint or lintian on the package. Counts the errors, as rpmlint can end with
# status 0 in spite of them.
run_linter() {
	local status=0 errors accepted='^$'
	local -a linter files=("$PACKAGE")
	# In one call with the package: alone, the source rpm does not use the filter in
	# kscope2-rpmlintrc, which is an error
	[ -z "$SOURCE_PACKAGE" ] || files+=("$SOURCE_PACKAGE")
	case "$PKG" in
	apt)
		linter=(lintian)
		;;
	zypper)
		linter=(rpmlint -r "$ROOT/packaging/opensuse/kscope2-rpmlintrc")
		# The changelog is in kscope2.changes, which only the Open Build Service adds to
		# the package. A filter in kscope2-rpmlintrc would have no use there.
		accepted=': E: no-changelogname-tag$'
		;;
	dnf)
		linter=(rpmlint)
		;;
	esac
	log "${linter[*]} ${files[*]##*/}"
	"${linter[@]}" "${files[@]}" > "$LINT" 2>&1 || status=$?
	cat "$LINT"
	errors=$(grep -E '(^|: )E: ' "$LINT" | grep -vE "$accepted" || true)
	log "linter: status $status, $(grep -cE '(^|: )W: ' "$LINT" || true) warnings," \
		"$(grep -c . <<< "$errors" || true) errors that are not accepted"
	[ "$status" -eq 0 ] && [ -z "$errors" ]
}

# --- The part for the normal user ----------------------------------------------------------
# $1: working directory, with the copy of the sources in kscope2-<version>
save_logs() {
	mkdir -p "$1/out/logs"
	find "$1" -path "$1/out" -prune -o \( -name LastTest.log -o -name CMakeCache.txt \) \
		-exec cp -f {} "$1/out/logs/" \;
	cp -f "$OUTPUT" "$LINT" "$1/out/logs/" 2> /dev/null || true
}

build_in() {
	cd "$1"
	umask 022
	export LANG=en_US.UTF-8
	unset LC_ALL LANGUAGE
	detect_system
	OUTPUT=$1/package.out
	LINT=$1/lint.out
	ARCHIVE=$1/kscope2-$VERSION.tar.gz
	PACKAGES=()
	SOURCE_PACKAGE=
	trap "save_logs '$1'" EXIT
	step "source archive" tar -C "$1" -czf "$ARCHIVE" "kscope2-$VERSION"
	mkdir "$1/work"
	if [ "$PKG" = apt ]; then
		build_deb "$1/work"
	else
		build_rpm "$1/work"
	fi
	TEST_LOG=$(find "$1/work" -name LastTest.log)
	step "check for skipped tests" check_skips
	choose_package
	[ -z "$SOURCE_PACKAGE" ] || step "source package" check_source_package
	step linter run_linter
	cp "$PACKAGE" "$1/out/"
	[ -z "$SOURCE_PACKAGE" ] || cp "$SOURCE_PACKAGE" "$1/out/"
	trap - EXIT
}

if [ "${1:-}" = "--in" ]; then
	build_in "$2"
	exit 0
fi

[ $# -eq 1 ] || die "usage: build.sh <output-dir>"
mkdir -p "$1"
OUT=$(readlink -f "$1")

WORK=$(mktemp -d /var/tmp/kscope-build.XXXXXX)
trap 'rm -rf "$WORK"' EXIT
SOURCES=$WORK/kscope2-$VERSION
mkdir "$SOURCES" "$WORK/home" "$WORK/out"
# Without hidden files at the top, such as .git, and without builds
tar -C "$ROOT" --exclude='./.*' --exclude=./build --exclude='./build-*' -cf - . |
	tar -C "$SOURCES" -xf - --no-same-owner
log "sources of version $VERSION copied to $SOURCES"

status=0
if [ "$(id -u)" -eq 0 ]; then
	id builder > /dev/null 2>&1 || useradd -M -s /bin/bash builder
	chown -R builder "$WORK"
	log "continuing as the user builder"
	runuser -u builder -- env HOME="$WORK/home" USER=builder LOGNAME=builder \
		bash "$SOURCES/tools/ci/build.sh" --in "$WORK" || status=$?
else
	HOME="$WORK/home" bash "$SOURCES/tools/ci/build.sh" --in "$WORK" || status=$?
fi

# The owner of the output directory also gets the files
chown -R --reference="$OUT" "$WORK/out" 2> /dev/null || true
cp -a "$WORK/out/." "$OUT/"
[ "$status" -eq 0 ] || die "failed; see $OUT/logs"
log "package: $(cd "$OUT" && ls kscope2[-_]*)"
