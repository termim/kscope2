#!/bin/bash
#
# install-deps.sh - install the packages that are needed to build, test and package
# KScope on Debian, Ubuntu, Fedora, openSUSE Leap or ROSA: the tools for packaging, and
# the build dependencies declared in packaging/. Run as root, in a container.
#
# Usage:
#   tools/ci/install-deps.sh
#
# Exit status: 0 if everything is installed, 1 on an unknown system or a failure.

set -euo pipefail

LOG_TAG=deps
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
. "$ROOT/tools/ci/common.sh"

[ "$(id -u)" -eq 0 ] || die "must run as root"
detect_system

# What the scripts themselves need. Everything else must be declared by the packaging
# files: a list here would hide a dependency that they forget.
case "$PKG" in
apt)
	TOOLS=(dpkg-dev lintian file git)
	;;
dnf | zypper)
	# util-linux: runuser, for build.sh
	TOOLS=(rpm-build rpmlint diffutils file findutils git gzip tar util-linux)
	;;
esac

# Installs the build dependencies that the packaging files of this system declare.
install_declared() {
	local -a deps
	local list dir
	if [ "$PKG" = apt ]; then
		dir=$(mktemp -d)
		cp -r "$ROOT/packaging/debian" "$dir/debian"
		log "build dependencies in packaging/debian/control:"
		sed -n '/^Build-Depends:/,/^[^ B]/p' "$dir/debian/control" | sed '$d'
		download apt-get build-dep -y --no-install-recommends --download-only "$dir"
		apt-get build-dep -y --no-install-recommends "$dir"
		rm -r "$dir"
		return
	fi
	list=$(rpmspec -q --buildrequires "$ROOT/packaging/$PACKAGING/kscope2.spec")
	mapfile -t deps <<< "$list"
	[ -n "$list" ] || die "no build dependencies in packaging/$PACKAGING/kscope2.spec"
	log "${#deps[@]} build dependencies in packaging/$PACKAGING/kscope2.spec: ${deps[*]}"
	install_packages required "${deps[@]}"
}

update_package_lists
install_packages required "${TOOLS[@]}"
install_declared

# No pipe: grep ends at the first match, and "locale -a" could fail as it still writes
grep -qix 'en_US.utf-\?8' <<< "$(locale -a)" || die "the locale en_US.UTF-8 is missing"

# Prints the version in the first line of a command's output.
version() {
	local out
	out=$(LC_ALL=C.UTF-8 "$@" 2>&1) || die "$1 does not run: $out"
	log "$1: ${out%%$'\n'*}"
}
QMAKE=$(command -v qmake6 || command -v qmake-qt6) || die "no qmake of Qt 6"
version "$QMAKE" -query QT_VERSION
KF6=$(find /usr/lib* -name KF6TextEditorConfigVersion.cmake 2> /dev/null | head -n 1)
[ -n "$KF6" ] || die "KF6 TextEditor is not installed"
log "KF6 TextEditor: $(sed -n 's/^set(PACKAGE_VERSION "\(.*\)")/\1/p' "$KF6")"
version cmake --version
version c++ --version
version cscope -V
version ctags --version
version dot -V
version make --version
