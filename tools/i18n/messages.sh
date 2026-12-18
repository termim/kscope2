#!/bin/bash
#
# messages.sh - extract, merge and check KScope's gettext catalogues.
#
# Usage: tools/i18n/messages.sh <mode>...
#
# Modes, run in the given order:
#   extract  write po/kscope.pot from src/main.cpp, src/*/*.cpp, src/*/*.h,
#            src/*/*.ui and src/kscopeui.rc
#   merge    merge every po/<lang>/kscope.po with po/kscope.pot (msgmerge)
#   check    verify that po/kscope.pot is current and every catalogue compiles;
#            changes no file
#
# Exit codes:
#   0  success
#   1  failure (or bad usage)
#   2  a required tool is missing (CTest reports the test as skipped)
#
# Environment: VERBOSE=1 traces every command; VERBOSE=0 prints only results and
# errors.
#
# This is the only way to update the catalogues; never edit po/kscope.pot by hand.
# KDE's extractrc is replaced by tools/i18n/extract_ui_rc.py.

set -euo pipefail

VERBOSE=${VERBOSE:-}
if [ "$VERBOSE" = "1" ]; then
	set -x
fi

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT"

log() {
	echo "[i18n] $*" >&2
}

usage() {
	echo "usage: tools/i18n/messages.sh extract|merge|check..." >&2
	exit 1
}

[ $# -gt 0 ] || usage
for mode in "$@"; do
	case "$mode" in
		extract|merge|check) ;;
		*) usage ;;
	esac
done

for tool in python3 xgettext msgmerge msgfmt msgcat; do
	if ! command -v "$tool" > /dev/null 2>&1; then
		log "missing tool: $tool"
		exit 2
	fi
done

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# extract_to <pot-path>: writes a fresh template to <pot-path>
extract_to() {
	local pot=$1
	local forms sources version
	forms=$(printf '%s\n' src/*/*.ui | LC_ALL=C sort)
	sources=$(printf '%s\n' src/main.cpp src/*/*.cpp src/*/*.h | LC_ALL=C sort)
	log "$(echo "$forms" | wc -l) forms, 1 XMLGUI file, $(echo "$sources" | wc -l) sources"

	# shellcheck disable=SC2086 # word splitting of the file lists is intended
	python3 -I tools/i18n/extract_ui_rc.py "$TMP/rc.cpp" $forms src/kscopeui.rc

	version=$(sed -n 's/^project(kscope VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
	if [ -z "$version" ]; then
		log "cannot read the version from CMakeLists.txt"
		exit 1
	fi

	# No tr2i18n keyword: forms are extracted through rc.cpp, and the generated
	# ui_*.h headers are not scanned.
	# shellcheck disable=SC2086
	xgettext --from-code=UTF-8 -C --kde -ci18n --keyword= \
		-ki18n:1 -ki18nc:1c,2 -ki18np:1,2 -ki18ncp:1c,2,3 \
		-ki18nd:2 -ki18ndc:2c,3 -kki18n:1 -kki18nc:1c,2 -kkli18n:1 -kkli18nc:1c,2 \
		-kI18N_NOOP:1 -kI18N_NOOP2:1c,2 \
		--package-name=kscope --package-version="$version" \
		--msgid-bugs-address=https://github.com/termim/kscope2/issues --copyright-holder="Elad Lahav" \
		-D "$ROOT" -D "$TMP" -o "$pot" rc.cpp $sources
}

# count_messages <po-or-pot>: number of messages without the header
count_messages() {
	echo $(( $(grep -c '^msgid ' "$1") - 1 ))
}

catalogues() {
	local list
	list=$(printf '%s\n' po/*/kscope.po | LC_ALL=C sort)
	if [ "$list" = "po/*/kscope.po" ]; then
		log "no catalogs under po/"
		exit 1
	fi
	echo "$list"
}

do_extract() {
	log "extract"
	extract_to po/kscope.pot
	log "po/kscope.pot: $(count_messages po/kscope.pot) messages"
}

do_merge() {
	local po lang stats
	log "merge"
	for po in $(catalogues); do
		lang=$(basename "$(dirname "$po")")
		msgmerge --quiet --update --backup=none --previous "$po" po/kscope.pot
		stats=$(msgfmt --check --statistics -o /dev/null "$po" 2>&1)
		log "$lang: $stats"
	done
}

# normalise <in> <out>: a template without locations, wrapping, order or date
normalise() {
	msgcat --no-location --no-wrap --sort-output "$1" | sed '/^"POT-Creation-Date:/d' > "$2"
}

do_check() {
	local po
	log "check"
	extract_to "$TMP/kscope.pot"
	normalise po/kscope.pot "$TMP/old.pot"
	normalise "$TMP/kscope.pot" "$TMP/new.pot"
	if ! diff -u "$TMP/old.pot" "$TMP/new.pot"; then
		log "po/kscope.pot is out of date: run tools/i18n/messages.sh extract merge"
		exit 1
	fi
	for po in $(catalogues); do
		if ! msgfmt --check -o /dev/null "$po"; then
			log "$po does not compile"
			exit 1
		fi
	done
	log "catalogs are up to date"
}

for mode in "$@"; do
	case "$mode" in
		extract) do_extract ;;
		merge) do_merge ;;
		check) do_check ;;
	esac
done
