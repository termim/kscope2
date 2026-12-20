#!/bin/bash
#
# messages.sh - extract, merge and check KScope's gettext catalogues.
#
# Usage: tools/i18n/messages.sh <mode>...
#        tools/i18n/messages.sh init <lang>
#
# Modes, run in the given order:
#   extract  write po/kscope2.pot from src/main.cpp, src/*/*.cpp, src/*/*.h,
#            src/*/*.ui, src/kscopeui.rc, the desktop entry and the AppStream
#            metainfo
#   merge    merge every po/<lang>/kscope2.po with po/kscope2.pot (msgmerge), then
#            write their translations into the desktop entry and the metainfo
#   check    verify that po/kscope2.pot, the desktop entry and the metainfo are
#            current and every catalogue compiles; changes no file
#   stats    print the translated, fuzzy and untranslated messages per language
#   init     create po/<lang>/kscope2.po from po/kscope2.pot (only mode of the call);
#            <lang> is a language code such as de, pt_BR or sr@latin
#
# Exit codes:
#   0  success
#   1  failure (or bad usage)
#   2  a required tool is missing (CTest reports the test as skipped)
#
# Environment: VERBOSE=1 traces every command; VERBOSE=0 prints only results and
# errors.
#
# This is the only way to update the catalogues; never edit po/kscope2.pot by hand.
# KDE's extractrc is replaced by tools/i18n/extract_ui_rc.py; KDE's scripty, which
# translates desktop files, by tools/i18n/desktop_i18n.py.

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
	echo "usage: tools/i18n/messages.sh extract|merge|check|stats..." >&2
	echo "       tools/i18n/messages.sh init <lang>" >&2
	exit 1
}

DESKTOP=src/io.github.termim.kscope2.desktop
METAINFO=src/io.github.termim.kscope2.metainfo.xml
INIT_LANG=

[ $# -gt 0 ] || usage
if [ "$1" = "init" ]; then
	[ $# -eq 2 ] || usage
	INIT_LANG=$2
else
	for mode in "$@"; do
		case "$mode" in
			extract|merge|check|stats) ;;
			*) usage ;;
		esac
	done
fi

for tool in python3 xgettext msgmerge msgfmt msgcat msginit; do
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
	log "$(echo "$forms" | wc -l) forms, 1 XMLGUI file, 1 desktop entry, 1 metainfo file," \
		"$(echo "$sources" | wc -l) sources"

	# shellcheck disable=SC2086 # word splitting of the file lists is intended
	python3 -I tools/i18n/extract_ui_rc.py "$TMP/rc.cpp" $forms src/kscopeui.rc
	python3 -I tools/i18n/desktop_i18n.py extract "$TMP/desktop.cpp" "$DESKTOP" "$METAINFO"

	version=$(sed -n 's/^project(kscope2 VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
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
		--package-name=kscope2 --package-version="$version" \
		--msgid-bugs-address=https://github.com/termim/kscope2/issues --copyright-holder="Elad Lahav" \
		-D "$ROOT" -D "$TMP" -o "$pot" rc.cpp desktop.cpp $sources
}

# count_messages <po-or-pot>: number of messages without the header
count_messages() {
	echo $(( $(grep -c '^msgid ' "$1") - 1 ))
}

catalogues() {
	local list
	list=$(printf '%s\n' po/*/kscope2.po | LC_ALL=C sort)
	if [ "$list" = "po/*/kscope2.po" ]; then
		log "no catalogs under po/"
		exit 1
	fi
	echo "$list"
}

do_extract() {
	log "extract"
	extract_to po/kscope2.pot
	log "po/kscope2.pot: $(count_messages po/kscope2.pot) messages"
}

do_merge() {
	local po lang stats
	log "merge"
	for po in $(catalogues); do
		lang=$(basename "$(dirname "$po")")
		msgmerge --quiet --update --backup=none --previous "$po" po/kscope2.pot
		stats=$(msgfmt --check --statistics -o /dev/null "$po" 2>&1)
		log "$lang: $stats"
	done
	# shellcheck disable=SC2046 # one argument per catalogue
	python3 -I tools/i18n/desktop_i18n.py merge "$DESKTOP" "$METAINFO" $(catalogues)
}

# normalise <in> <out>: a template without locations, wrapping, order or date
normalise() {
	msgcat --no-location --no-wrap --sort-output "$1" | sed '/^"POT-Creation-Date:/d' > "$2"
}

do_check() {
	local po
	log "check"
	extract_to "$TMP/kscope2.pot"
	normalise po/kscope2.pot "$TMP/old.pot"
	normalise "$TMP/kscope2.pot" "$TMP/new.pot"
	if ! diff -u "$TMP/old.pot" "$TMP/new.pot"; then
		log "po/kscope2.pot is out of date: run tools/i18n/messages.sh extract merge"
		exit 1
	fi
	for po in $(catalogues); do
		if ! msgfmt --check -o /dev/null "$po"; then
			log "$po does not compile"
			exit 1
		fi
	done
	# shellcheck disable=SC2046
	if ! python3 -I tools/i18n/desktop_i18n.py check "$DESKTOP" "$METAINFO" $(catalogues); then
		log "desktop entry or metainfo out of date: run tools/i18n/messages.sh merge"
		exit 1
	fi
	log "catalogs are up to date"
}

# count_of <word> <msgfmt-statistics>: the number before <word>, 0 if absent
count_of() {
	local n
	n=$(echo "$2" | grep -o "[0-9]* $1" | cut -d' ' -f1 || true)
	echo "${n:-0}"
}

do_stats() {
	local po lang stats t f u total
	for po in $(catalogues); do
		lang=$(basename "$(dirname "$po")")
		stats=$(msgfmt --statistics -o /dev/null "$po" 2>&1)
		t=$(count_of translated "$stats")
		f=$(count_of fuzzy "$stats")
		u=$(count_of untranslated "$stats")
		total=$((t + f + u))
		printf '%s: %d translated, %d fuzzy, %d untranslated (%d%%)\n' "$lang" "$t" "$f" \
			"$u" $(( total > 0 ? t * 100 / total : 0 ))
	done
}

do_init() {
	local po="po/$INIT_LANG/kscope2.po"
	if ! [[ $INIT_LANG =~ ^[a-z]{2,3}(_[A-Z]{2})?(@[a-z]+)?$ ]]; then
		log "invalid language: $INIT_LANG"
		exit 1
	fi
	if [ -e "$po" ]; then
		log "$po exists"
		exit 1
	fi
	mkdir -p "po/$INIT_LANG"
	if ! msginit --no-translator -i po/kscope2.pot -l "$INIT_LANG.UTF-8" -o "$po" \
		> "$TMP/msginit.log" 2>&1; then
		cat "$TMP/msginit.log" >&2
		rm -f "$po"
		rmdir "po/$INIT_LANG" 2> /dev/null || true
		log "msginit failed for $INIT_LANG"
		exit 1
	fi
	# msginit writes charset=ASCII even for <lang>.UTF-8
	sed -i 's/charset=[A-Za-z0-9-]*/charset=UTF-8/' "$po"
	if ! msgfmt --check -o /dev/null "$po"; then
		rm -f "$po"
		rmdir "po/$INIT_LANG" 2> /dev/null || true
		log "$po does not compile"
		exit 1
	fi
	log "created $po: $(count_messages "$po") messages; run cmake again to build it"
}

if [ -n "$INIT_LANG" ]; then
	do_init
	exit 0
fi

for mode in "$@"; do
	case "$mode" in
		extract) do_extract ;;
		merge) do_merge ;;
		check) do_check ;;
		stats) do_stats ;;
	esac
done
