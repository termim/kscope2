#!/bin/sh
#
# capture-fixtures.sh - record the output of the external tools KScope drives
# (cscope, ctags, dot, make) for the sample project, and their checks.
#
# Usage: capture-fixtures.sh [OUTPUT_DIR]
#   OUTPUT_DIR defaults to tests/tooldata/fixtures. Existing tool subdirectories in it
#   are replaced.
#
# Environment:
#   VERBOSE=0   only print errors (default 1: log every step to stderr)
#   CSCOPE, CTAGS, DOT, MAKE, CC   override the tool commands
#
# Each tool is run with the exact arguments KScope uses (see docs/formats.md):
#   cscope  src/frontends/cscopetool.cpp run()/query()/rebuild()
#   ctags   src/frontends/ctagstool.cpp run(), with DEF_CTAGS_COMMAND from
#           src/project/projectbase.h
#   classes src/frontends/classindex.cpp startBuild(), but with "-f -", for the sources in
#           tests/tooldata/classes; one case per language
#   dot     src/frontends/dottool.cpp run(), input in the GraphWidget::write() format
#   probe   src/frontends/*tool.cpp checkProgram(): the checks of the tools
#   make    src/frontends/makefrontend.cpp run(): sh -c "<cmd> 2>&1"
# stdout is stored as <case>.out and stderr as <case>.err (only when non-empty),
# because KScope parses the two streams separately (src/frontends/frontend.cpp).
#
# Exit codes: 0 success, 2 missing tool or bad usage.

set -eu

LC_ALL=C
export LC_ALL

VERBOSE=${VERBOSE:-1}
CSCOPE=${CSCOPE:-cscope}
CTAGS=${CTAGS:-ctags}
DOT=${DOT:-dot}
MAKE=${MAKE:-make}
CC=${CC:-cc}

log() {
	if [ "$VERBOSE" != "0" ]; then
		echo "[capture] $*" >&2
	fi
}

die() {
	echo "[capture] ERROR: $*" >&2
	exit 2
}

# Resolve the repository layout from the script location.
SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$SCRIPT_DIR/../.." && pwd)
SAMPLE_SRC="$SCRIPT_DIR/sample"
CLASSES_SRC="$SCRIPT_DIR/classes"
QUERIES="$SCRIPT_DIR/queries.txt"
GRAPH_INPUT="$SCRIPT_DIR/graph/callgraph.dot"

if [ $# -gt 1 ]; then
	echo "usage: $0 [OUTPUT_DIR]" >&2
	exit 2
fi
OUT=${1:-"$SCRIPT_DIR/fixtures"}

for tool in "$CSCOPE" "$CTAGS" "$DOT" "$MAKE" "$CC"; do
	command -v "$tool" >/dev/null 2>&1 || die "$tool not found"
done
CSCOPE_BIN=$(command -v "$CSCOPE")
CTAGS_BIN=$(command -v "$CTAGS")
DOT_BIN=$(command -v "$DOT")

mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)

WORK=$(mktemp -d "${TMPDIR:-/tmp}/kscope-capture.XXXXXX")
trap 'rm -rf "$WORK"' EXIT INT TERM
PROJ="$WORK/sample"

log "repository: $REPO"
log "output: $OUT"
log "work dir: $WORK"

# Replace host-specific paths with stable placeholders. Longest paths first.
normalize() {
	sed -e "s|$PROJ|\$SAMPLE|g" \
	    -e "s|$WORK|\$WORK|g" \
	    -e "s|$REPO|\$REPO|g" \
	    -e "s|$CSCOPE_BIN|\$CSCOPE_PATH|g" \
	    -e "s|$CTAGS_BIN|\$CTAGS_PATH|g" \
	    -e "s|$DOT_BIN|\$DOT_PATH|g"
}

# run_case <tool-dir> <case-name> <command...>
# Runs the command in $PROJ and stores normalized stdout/stderr.
CASES=0
run_case() {
	dir=$1
	name=$2
	shift 2
	mkdir -p "$OUT/$dir"
	log "$dir/$name: $*"
	status=0
	(cd "$PROJ" && "$@") >"$WORK/stdout" 2>"$WORK/stderr" || status=$?
	normalize <"$WORK/stdout" >"$OUT/$dir/$name.out"
	if [ -s "$WORK/stderr" ]; then
		normalize <"$WORK/stderr" >"$OUT/$dir/$name.err"
	fi
	echo "$status" >"$OUT/$dir/$name.status"
	log "$dir/$name: exit $status"
	CASES=$((CASES + 1))
}

first_line() {
	"$@" 2>&1 | head -n 1 | normalize
}

# Start from a clean copy of the sample with KScope-style absolute paths in
# cscope.files (src/project/project.cpp writes full paths).
fresh_project() {
	rm -rf "$PROJ"
	cp -R "$SAMPLE_SRC" "$PROJ"
	rm -f "$PROJ"/cscope.* "$PROJ"/tags "$PROJ"/sample
	find "$PROJ" -name '*.o' -exec rm -f {} \;
	(cd "$PROJ" && find "$PROJ/include" "$PROJ/src" -type f \
		\( -name '*.c' -o -name '*.h' \) | LC_ALL=C sort >cscope.files)
}

# Replace previous outputs so removed cases do not linger.
for d in cscope ctags classes dot probe make; do
	rm -rf "${OUT:?}/$d"
done

# --- versions --------------------------------------------------------------
log "recording tool versions"
{
	echo "cscope: $(first_line "$CSCOPE" -V)"
	echo "ctags: $(first_line "$CTAGS" --version)"
	echo "dot: $(first_line "$DOT" -V)"
	echo "cc: $(first_line "$CC" --version)"
	echo "make: $(first_line "$MAKE" --version)"
} >"$OUT/VERSIONS"
if [ "$VERBOSE" != "0" ]; then
	sed 's/^/[capture]   /' "$OUT/VERSIONS" >&2
fi

# --- cscope: database build -------------------------------------------------
# rebuild(): cscope -b [-v] [-k] [-q] [-c] [-D], run in the project directory.
fresh_project
run_case cscope build-q "$CSCOPE" -b -v -q
fresh_project
run_case cscope build-c "$CSCOPE" -b -v -c
fresh_project
run_case cscope build "$CSCOPE" -b -v

# With -v, cscope prints "> Building symbol database N of M" progress lines depending
# on elapsed time, so their presence varies between runs. Drop them from the build
# fixtures to keep the check deterministic. KScope's CscopeTool parses these lines
# for its progress bar: the parser test for them uses a hand-written fixture
# (tests/fixtures/cscope-progress.out).
for f in "$OUT"/cscope/build*.out; do
	n=$(grep -c '^> Building symbol database [0-9][0-9]* of [0-9][0-9]*$' "$f" || true)
	grep -v '^> Building symbol database [0-9][0-9]* of [0-9][0-9]*$' "$f" \
		>"$WORK/filtered" || true
	cat "$WORK/filtered" >"$f"
	log "filtered $n progress line(s) from cscope/$(basename "$f" .out)"
done

# --- cscope: queries --------------------------------------------------------
# query(): cscope -L<type> <text> -d [-C] -v
grep -v '^#' "$QUERIES" | grep -v '^[[:space:]]*$' >"$WORK/queries"
while read -r qtype qtext qcase; do
	safe=$(echo "$qtext" | sed 's/[^A-Za-z0-9_.]/_/g')
	case "$qcase" in
	case)
		run_case cscope "query-L$qtype-$safe" "$CSCOPE" "-L$qtype" "$qtext" -d -v
		;;
	nocase)
		run_case cscope "query-L$qtype-$safe-nocase" \
			"$CSCOPE" "-L$qtype" "$qtext" -d -C -v
		;;
	*)
		die "bad case flag '$qcase' in $QUERIES"
		;;
	esac
done <"$WORK/queries"

# --- ctags -----------------------------------------------------------------
# CtagsTool::run(): ctags --excmd=n -u -f - <DEF_CTAGS_COMMAND args> <file>
# The regexes below are DEF_CTAGS_COMMAND after KShell::splitArgs().
while read -r file; do
	rel=$(echo "$file" | sed "s|^$PROJ/||")
	safe=$(echo "$rel" | sed 's|/|_|g')
	run_case ctags "$safe" "$CTAGS" --excmd=n -u -f - \
		'--regex-c=/^[ \t]*([_a-zA-Z][_a-zA-Z0-9]*):/\1/b,label/' \
		'--regex-c=/^[ \t]*#[ \t]*include[ \t]*["<]([_a-zA-Z0-9\.\/]*)[">]/\1/i,include/' \
		'--regex-c++=/^[ \t]*#[ \t]*include[ \t]*["<]([_a-zA-Z0-9\.\/]*)[">]/\1/i,include/' \
		"$file"
done <"$PROJ/cscope.files"

# --- classes ---------------------------------------------------------------
# ClassIndex::startBuild(). The paths are relative, because ctags makes the names of
# unnamed types out of them.
cp -R "$CLASSES_SRC" "$PROJ/classes"
run_classes() {
	name=$1
	shift
	printf '%s\n' "$@" >"$PROJ/classes.list"
	run_case classes "$name" sh -c 'cd classes && exec "$@" <../classes.list' sh \
		"$CTAGS" --quiet=yes --options=NONE --sort=no --output-format=u-ctags \
		--excmd=pattern --pattern-length-limit=250 --fields=+KnSsiaelzZ \
		--kinds-C++=+p -L - -f -
}
run_classes cpp zoo.h zoo.cpp using.cpp
run_classes c shapes.c
run_classes java Zoo.java
run_classes cs Zoo.cs
run_classes ts zoo.ts
run_classes php zoo.php
run_classes js zoo.js
run_classes py zoo.py
run_classes rb zoo.rb
run_classes go zoo.go
run_classes rs zoo.rs
run_classes kt Zoo.kt

# --- dot -------------------------------------------------------------------
# DotTool::run(): dot -Tplain <file>; input written by GraphWidget::write()
# with "graph"/"--" and no call attributes (src/calltree/graphwidget.cpp:385).
cp "$GRAPH_INPUT" "$PROJ/callgraph.dot"
run_case dot callgraph "$DOT" -Tplain "$PROJ/callgraph.dot"

# --- probe -----------------------------------------------------------------
# The checks of the tools (src/frontends/*tool.cpp checkProgram()): cscope -V and
# -h, ctags --help, and dot -Tplain with a small graph on the standard input.
run_case probe cscope-V "$CSCOPE" -V
run_case probe cscope-h "$CSCOPE" -h
run_case probe ctags-help "$CTAGS" --help
run_case probe dot-plain sh -c "echo 'digraph G {Hello->World}' | \"$DOT\" -Tplain"

# --- make ------------------------------------------------------------------
# MakeFrontend::run(): sh -c "<command> 2>&1". Disable gcc colours when the
# compiler supports it.
MAKE_CFLAGS=""
if echo 'int x;' | "$CC" -fdiagnostics-color=never -x c -c -o /dev/null - \
	>/dev/null 2>&1; then
	MAKE_CFLAGS="-fdiagnostics-color=never"
fi
log "make CFLAGS: '$MAKE_CFLAGS'"
run_case make broken sh -c "$MAKE broken CC=$CC CFLAGS=$MAKE_CFLAGS 2>&1"

# make runs through /bin/sh
SH_TARGET=$(readlink /bin/sh || echo "(not a symlink)")
echo "sh: /bin/sh -> $SH_TARGET" >>"$OUT/VERSIONS"

log "wrote $CASES cases to $OUT"
