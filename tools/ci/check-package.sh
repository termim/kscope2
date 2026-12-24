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

# $1: what the package requires, one per line and without versions and "(x86-64)"
check_requirements() {
	local svg name
	case "$OS_ID" in
	debian | ubuntu) svg=qt6-svg-plugins ;;
	fedora) svg=qt6-qtsvg ;;
	opensuse-leap) svg=libQt6Svg6 ;;
	# The package of the library has the plugin, too; rpm finds the library
	rosa) svg='libQt6Svg.so.6()(64bit)' ;;
	esac
	for name in cscope "$svg"; do
		if grep -qxF "$name" <<< "$1"; then
			ok "requires $name"
		else
			bad "does not require $name"
		fi
	done
}

# Prints the files that the package must have, from those that "cmake --install" installs:
# the packaging files move, compress and add some.
expected_files() {
	local docs=usr/share/doc/kscope2 man=gz
	[ "$OS_ID" != opensuse-leap ] || docs=usr/share/doc/packages/kscope2
	[ "$OS_ID" != rosa ] || man=xz
	bash "$ROOT/tests/check-install.sh" --list | sed "
		s|^|usr/|
		s|^\(usr/share/man/man1/kscope2.1\)\$|\1.$man|
		/^usr\/share\/doc\/kscope2\/LICENSE/d
		s|^usr/share/doc/kscope2/|$docs/|"
	if [ "$PKG" = apt ]; then
		printf "$docs/%s\n" changelog.Debian.gz copyright
		# debhelper of Ubuntu does not install the ChangeLog of the program
		[ "$OS_ID" = ubuntu ] || echo "$docs/changelog.gz"
	else
		printf "$docs/%s\n" ChangeLog NEWS
		printf 'usr/share/licenses/kscope2/%s\n' LICENSE LICENSE.FDL
	fi
}

# The images of some systems leave out documentation and translations
case "$PKG" in
apt)
	rm -f /etc/dpkg/dpkg.cfg.d/excludes
	;;
dnf)
	sed -i '/^tsflags=nodocs/d' /etc/dnf/dnf.conf
	# Fedora: only the files marked as English, but %find_lang marks the translations
	rm -f /etc/rpm/macros.image-language-conf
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
	SUFFIX=$OS_ID$OS_VERSION
	[ "$OS_ID" != debian ] || SUFFIX=deb$OS_VERSION
	REVISION=$(sed -n '1s/^kscope2 ([0-9.]*-\([0-9]*\)) .*/\1/p' \
		"$ROOT/packaging/debian/changelog")
	[ -n "$REVISION" ] || die "no revision in packaging/debian/changelog"
	compare version "$VERSION-$REVISION~$SUFFIX" "$(dpkg-deb -f "$PACKAGE" Version)"
	compare "file name" "kscope2_$VERSION-$REVISION~${SUFFIX}_$(dpkg --print-architecture).deb" \
		"$(basename "$PACKAGE")"
	compare architecture "$(dpkg --print-architecture)" \
		"$(dpkg-deb -f "$PACKAGE" Architecture)"
	dpkg-deb -c "$PACKAGE" | awk '{print $1, $6}' > "$TMP/contents"
	sed -n 's|^[^d][^ ]* \./||p' "$TMP/contents" | LC_ALL=C sort > "$TMP/files"
	log "recommends: $(dpkg-deb -f "$PACKAGE" Recommends)"
	check_requirements "$(dpkg-deb -f "$PACKAGE" Depends | tr ',' '\n' |
		sed 's/^ *//; s/ .*//')"
else
	# The tag of ROSA is no part of the release, but of the file name
	TAG=
	case "$OS_ID" in
	fedora) RELEASE=0.fc$OS_VERSION ;;
	opensuse-leap) RELEASE=bp${OS_VERSION//./}.0 ;;
	rosa)
		RELEASE=0
		TAG=-rosa$OS_VERSION
		;;
	esac
	compare name kscope2 "$(rpm -qp --qf '%{NAME}' "$PACKAGE" 2> /dev/null)"
	compare version "$VERSION-$RELEASE" \
		"$(rpm -qp --qf '%{VERSION}-%{RELEASE}' "$PACKAGE" 2> /dev/null)"
	compare "file name" "kscope2-$VERSION-$RELEASE$TAG.$(uname -m).rpm" \
		"$(basename "$PACKAGE")"
	compare architecture "$(uname -m)" "$(rpm -qp --qf '%{ARCH}' "$PACKAGE" 2> /dev/null)"
	rpm -qp --qf '[%{FILEMODES:perms} %{FILENAMES}\n]' "$PACKAGE" 2> /dev/null \
		> "$TMP/contents"
	# Fedora adds links named after the build id of the program
	sed -n 's|^[^d][^ ]* /||p' "$TMP/contents" | LC_ALL=C sort > "$TMP/all"
	if [ "$OS_ID" = fedora ]; then
		compare "links in .build-id" 1 "$(grep -c '^usr/lib/\.build-id/' "$TMP/all" || true)"
		sed -i '/^usr\/lib\/\.build-id\//d' "$TMP/all"
	fi
	mv "$TMP/all" "$TMP/files"
	log "recommends: $(rpm -qp --recommends "$PACKAGE" 2> /dev/null | tr '\n' ' ')"
	check_requirements "$(rpm -qp --requires "$PACKAGE" 2> /dev/null |
		sed 's/ .*//; s/(x86-64)$//')"
	# Directories of other packages must not belong to this one
	sed -n 's|^d[^ ]* /||p' "$TMP/contents" | sed '/^usr\/lib\/\.build-id/d' |
		LC_ALL=C sort > "$TMP/dirs"
	DOCS=usr/share/doc/kscope2
	[ "$OS_ID" != opensuse-leap ] || DOCS=usr/share/doc/packages/kscope2
	compare "directories of the rpm" "$DOCS usr/share/kscope2 usr/share/kscope2/handbook \
usr/share/licenses/kscope2" \
		"$(tr '\n' ' ' < "$TMP/dirs" | sed 's/ $//')"
fi

if grep '^d' "$TMP/contents" | grep -v '^drwxr-xr-x ' > "$TMP/modes"; then
	bad "directories without the permissions 755" "$TMP/modes"
else
	ok "permissions of the directories"
fi

expected_files | LC_ALL=C sort > "$TMP/expected"
LC_ALL=C comm -3 "$TMP/expected" "$TMP/files" > "$TMP/diff"
if [ -s "$TMP/diff" ]; then
	bad "files: missing (left) or unexpected (right)" "$TMP/diff"
else
	ok "$(wc -l < "$TMP/files") files as expected"
fi
: > "$TMP/absent"
while IFS= read -r f; do
	[ -e "/$f" ] || [ -L "/$f" ] || echo "/$f" >> "$TMP/absent"
done < "$TMP/files"
if [ -s "$TMP/absent" ]; then
	bad "files that were not installed" "$TMP/absent"
else
	ok "all files are installed"
fi

MANUAL=$(grep '/manual$' "$TMP/files" || true)
if [ -n "$MANUAL" ] && [ -f "/$MANUAL/index.md" ]; then
	ok "the link /$MANUAL leads to $(readlink -f "/$MANUAL")"
else
	bad "the link \"/$MANUAL\" does not lead to the handbook"
fi
if command -v man > /dev/null; then
	compare "manual page" 0 "$(man -w kscope2 > "$TMP/man" 2>&1; echo $?)"
else
	ok "manual page: only its file is checked, as man is not installed"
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
	echo "/$f"
done < "$TMP/files" > "$TMP/paths"
printf '%s\n' /usr/share/doc/kscope2 /usr/share/doc/packages/kscope2 /usr/share/kscope2 \
	/usr/share/licenses/kscope2 >> "$TMP/paths"
while IFS= read -r f; do
	# -e alone does not see a link without a target, such as "manual"
	[ ! -e "$f" ] && [ ! -L "$f" ] || echo "$f" >> "$TMP/left"
done < "$TMP/paths"
if [ -s "$TMP/left" ]; then
	bad "files left after removing the package" "$TMP/left"
else
	ok "removed without leaving files"
fi

[ "$FAILED" -eq 0 ] || die "the package $(basename "$PACKAGE") has failed checks"
log "all checks passed: $(basename "$PACKAGE")"
