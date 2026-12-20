#!/bin/bash
#
# check-package.sh - install a package of KScope in a clean system, check it and remove
# it again. Run as root in a container without the build packages.
#
# Usage:
#   tools/ci/check-package.sh <package>
#
# Exit status: 0 if every check passes, 1 otherwise.

set -euo pipefail

LOG_TAG=package
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
. "$ROOT/tools/ci/common.sh"

[ $# -eq 1 ] && [ -f "$1" ] || die "usage: check-package.sh <package>"
[ "$(id -u)" -eq 0 ] || die "must run as root"
PACKAGE=$(readlink -f "$1")
VERSION=$(sed -n 's/^project(kscope2 VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")
[ -n "$VERSION" ] || die "no version in CMakeLists.txt"
detect_system

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
FAILED=0

ok() {
	log "ok: $*"
}

# $1: what is wrong; the rest: files with the full output
bad() {
	log "FAILED: $1"
	shift
	[ $# -eq 0 ] || cat "$@"
	FAILED=1
}

# $1: what is compared, $2: expected, $3: actual
compare() {
	if [ "$2" = "$3" ]; then
		ok "$1: $3"
	else
		bad "$1: expected \"$2\", got \"$3\""
	fi
}

# $1: the packages that the package requires, one per line and without versions
check_requirements() {
	local svg name
	case "$PKG" in
	apt) svg=qt6-svg-plugins ;;
	dnf) svg=qt6-qtsvg ;;
	zypper) svg=libQt6Svg6 ;;
	esac
	for name in cscope "$svg"; do
		if grep -qxF "$name" <<< "$1"; then
			ok "requires $name"
		else
			bad "does not require $name"
		fi
	done
}

# The images of some systems leave out documentation and translations
case "$PKG" in
apt)
	rm -f /etc/dpkg/dpkg.cfg.d/excludes
	;;
dnf)
	sed -i '/^tsflags=nodocs/d' /etc/dnf/dnf.conf
	;;
zypper)
	sed -i 's/^rpm.install.excludedocs *=.*/rpm.install.excludedocs = no/' /etc/zypp/zypp.conf
	;;
esac

update_package_lists
install_packages recommended "$PACKAGE"

# --- The package ----------------------------------------------------------------------
if [ "$PKG" = apt ]; then
	compare name kscope2 "$(dpkg-deb -f "$PACKAGE" Package)"
	compare version "$VERSION-1$OS_ID$OS_VERSION" \
		"$(dpkg-deb -f "$PACKAGE" Version | sed 's/-1deb/-1debian/')"
	compare architecture "$(dpkg --print-architecture)" \
		"$(dpkg-deb -f "$PACKAGE" Architecture)"
	dpkg-deb -c "$PACKAGE" | awk '{print $1, $6}' > "$TMP/contents"
	sed -n 's|^[^d][^ ]* \./||p' "$TMP/contents" | LC_ALL=C sort > "$TMP/files"
	EXTRA=usr/share/doc/kscope2/copyright
	log "recommends: $(dpkg-deb -f "$PACKAGE" Recommends)"
	check_requirements "$(dpkg-deb -f "$PACKAGE" Depends | tr ',' '\n' |
		sed 's/^ *//; s/ .*//')"
else
	if [ "$PKG" = dnf ]; then
		RELEASE=1.fc$OS_VERSION
	else
		RELEASE=1.lp${OS_VERSION//./}
	fi
	compare name kscope2 "$(rpm -qp --qf '%{NAME}' "$PACKAGE" 2> /dev/null)"
	compare version "$VERSION-$RELEASE" \
		"$(rpm -qp --qf '%{VERSION}-%{RELEASE}' "$PACKAGE" 2> /dev/null)"
	compare architecture "$(uname -m)" "$(rpm -qp --qf '%{ARCH}' "$PACKAGE" 2> /dev/null)"
	rpm -qp --qf '[%{FILEMODES:perms} %{FILENAMES}\n]' "$PACKAGE" 2> /dev/null \
		> "$TMP/contents"
	sed -n 's|^[^d][^ ]* /||p' "$TMP/contents" | LC_ALL=C sort > "$TMP/files"
	EXTRA=
	log "recommends: $(rpm -qp --recommends "$PACKAGE" 2> /dev/null | tr '\n' ' ')"
	check_requirements "$(rpm -qp --requires "$PACKAGE" 2> /dev/null | sed 's/ .*//')"
	# Directories of other packages must not belong to this one
	sed -n 's|^d[^ ]* /||p' "$TMP/contents" | LC_ALL=C sort > "$TMP/dirs"
	compare "directories of the rpm" "usr/share/doc/kscope2 usr/share/doc/kscope2/handbook" \
		"$(tr '\n' ' ' < "$TMP/dirs" | sed 's/ $//')"
fi

if grep '^d' "$TMP/contents" | grep -v '^drwxr-xr-x ' > "$TMP/modes"; then
	bad "directories without the permissions 755" "$TMP/modes"
else
	ok "permissions of the directories"
fi

{
	bash "$ROOT/tests/check-install.sh" --list | sed 's|^|usr/|'
	[ -z "$EXTRA" ] || echo "$EXTRA"
} | LC_ALL=C sort > "$TMP/expected"
LC_ALL=C comm -3 "$TMP/expected" "$TMP/files" > "$TMP/diff"
if [ -s "$TMP/diff" ]; then
	bad "files: missing (left) or unexpected (right)" "$TMP/diff"
else
	ok "$(wc -l < "$TMP/files") files as in tests/check-install.sh"
fi
: > "$TMP/absent"
while IFS= read -r f; do
	[ -e "/$f" ] || echo "/$f" >> "$TMP/absent"
done < "$TMP/files"
if [ -s "$TMP/absent" ]; then
	bad "files that were not installed" "$TMP/absent"
else
	ok "all files are installed"
fi

# --- The program ----------------------------------------------------------------------
if ldd /usr/bin/kscope2 > "$TMP/ldd" 2>&1 && ! grep -q 'not found' "$TMP/ldd"; then
	ok "all libraries are found"
else
	bad "libraries" "$TMP/ldd"
fi
if command -v cscope > /dev/null; then
	ok "cscope is installed"
else
	bad "cscope is not installed"
fi

export LC_ALL=C.UTF-8 QT_QPA_PLATFORM=offscreen QT_FORCE_STDERR_LOGGING=1
export HOME="$TMP/home" XDG_RUNTIME_DIR="$TMP/run"
mkdir -m 700 "$HOME" "$XDG_RUNTIME_DIR"
if kscope2 --version > "$TMP/version" 2>&1 && grep -qi "^kscope2 $VERSION\$" "$TMP/version"; then
	ok "--version prints $VERSION"
else
	bad "--version does not print $VERSION" "$TMP/version"
fi
status=0
timeout 5 kscope2 > "$TMP/run.log" 2>&1 || status=$?
if [ "$status" -eq 124 ]; then
	ok "the program still runs after 5 seconds"
else
	bad "the program ended with status $status" "$TMP/run.log"
fi
if grep -q 'icon not found' "$TMP/run.log"; then
	bad "icons are missing" "$TMP/run.log"
else
	ok "all icons are found"
fi
# Also covers the pictures that are no icons, such as the mark of a failed tool
if grep -q 'SVG plugin of Qt is missing' "$TMP/run.log"; then
	bad "Qt cannot read SVG files" "$TMP/run.log"
else
	ok "Qt reads SVG files"
fi

# --- Removal --------------------------------------------------------------------------
case "$PKG" in
apt)
	apt-get purge -y kscope2
	;;
dnf)
	"${DNF[@]}" remove kscope2
	;;
zypper)
	zypper --non-interactive remove kscope2
	;;
esac > "$TMP/remove" 2>&1 || bad "removing the package" "$TMP/remove"
: > "$TMP/left"
while IFS= read -r f; do
	[ ! -e "/$f" ] || echo "/$f" >> "$TMP/left"
done < "$TMP/files"
[ ! -e /usr/share/doc/kscope2 ] || echo /usr/share/doc/kscope2 >> "$TMP/left"
if [ -s "$TMP/left" ]; then
	bad "files left after removing the package" "$TMP/left"
else
	ok "removed without leaving files"
fi

[ "$FAILED" -eq 0 ] || die "the package $(basename "$PACKAGE") has failed checks"
log "all checks passed: $(basename "$PACKAGE")"
