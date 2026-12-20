#!/bin/bash
#
# install-deps.sh - install the packages that are needed to build, test and package
# KScope on Debian, Ubuntu, Fedora or openSUSE Leap. Run as root, in a container.
#
# Usage:
#   tools/ci/install-deps.sh
#
# Exit status: 0 if everything is installed, 1 on an unknown system or a failure.

set -euo pipefail

LOG_TAG=deps
. "$(dirname "$0")/common.sh"

[ "$(id -u)" -eq 0 ] || die "must run as root"
detect_system

case "$PKG" in
apt)
	PACKAGES=(g++ cmake ninja-build extra-cmake-modules qt6-base-dev qt6-base-dev-tools
		qt6-svg-dev qt6-svg-plugins
		libkf6texteditor-dev libkf6config-dev libkf6i18n-dev libkf6xmlgui-dev
		libkf6coreaddons-dev gettext python3 cscope universal-ctags graphviz make
		desktop-file-utils appstream dpkg-dev file fonts-dejavu-core locales git)
	;;
dnf)
	# util-linux: runuser, for build.sh
	PACKAGES=(gcc-c++ cmake ninja-build extra-cmake-modules qt6-qtbase-devel
		qt6-qtsvg-devel qt6-qtsvg
		kf6-ktexteditor-devel kf6-kconfig-devel kf6-ki18n-devel kf6-kxmlgui-devel
		kf6-kcoreaddons-devel gettext python3 cscope ctags graphviz make
		desktop-file-utils appstream rpm-build dejavu-sans-fonts glibc-langpack-en git
		diffutils findutils util-linux)
	;;
zypper)
	PACKAGES=(gcc-c++ cmake ninja kf6-extra-cmake-modules qt6-base-devel qt6-widgets-devel
		qt6-test-devel qt6-svg-devel libQt6Svg6 kf6-ktexteditor-devel kf6-kconfig-devel
		kf6-ki18n-devel
		kf6-kxmlgui-devel kf6-kcoreaddons-devel gettext-tools python3 cscope
		universal-ctags graphviz make desktop-file-utils AppStream rpm-build dejavu-fonts
		git diffutils findutils util-linux)
	;;
esac

update_package_lists
install_packages required "${PACKAGES[@]}"

if [ "$PKG" = apt ]; then
	# For the tests of the translations; the other systems have it already
	log "creating the locale en_US.UTF-8"
	sed -i 's/^# *\(en_US.UTF-8 UTF-8\)/\1/' /etc/locale.gen
	locale-gen
fi
locale -a | grep -qix 'en_US.utf-\?8' || die "the locale en_US.UTF-8 is missing"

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
