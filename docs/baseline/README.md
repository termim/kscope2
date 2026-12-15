# KScope 1.6.2 behavior baseline

A record of what KScope 1.6.2 does, made before the Qt 6 port changes any code. The port
is checked against these artifacts: the checklist for user-visible behavior, the
fixtures for the external-tool parsers, and the reference build for side-by-side
comparison.

## Contents

| Artifact                   | Path                                     | What it is                                                   |
|----------------------------|------------------------------------------|--------------------------------------------------------------|
| Behavior checklist         | [checklist.md](checklist.md)             | 134 `BL-NNN` items: steps, expected result, source reference |
| Formats and tool contracts | [formats.md](formats.md)                 | On-disk formats, exact tool command lines, known 1.6.2 bugs  |
| Reference build            | [reference-build.md](reference-build.md) | Running original 1.6.2 in a Debian lenny container           |
| Sample project             | `tests/baseline/sample/`                 | Deterministic C project; constructs S01–S15 in its README    |
| Cscope queries             | `tests/baseline/queries.txt`             | Query list used for the cscope fixtures                      |
| Graph input                | `tests/baseline/graph/callgraph.dot`     | DOT input in KScope's `GraphWidget` format                   |
| Capture script             | `tests/baseline/capture-fixtures.sh`     | Runs cscope/ctags/dot/make/kscope_config like KScope does    |
| Check script               | `tests/baseline/check-fixtures.sh`       | Regenerates fixtures and diffs them against the golden set   |
| Current-tool fixtures      | `tests/baseline/fixtures/`               | Golden output from the host tools (checked)                  |
| 2008-tool fixtures         | `tests/baseline/fixtures-2008/`          | Frozen output from lenny's tools (not checked)               |
| Reference container        | `tools/reference/`                       | `Dockerfile`, `run.sh` (X11, VNC or shell)                   |

## Quick use

```sh
tests/baseline/check-fixtures.sh       # exit 0: fixtures match, 1: drift, 2: tool missing
tests/baseline/capture-fixtures.sh     # regenerate tests/baseline/fixtures/ after a deliberate change
tools/reference/run.sh --vnc           # run the original 1.6.2; VNC on localhost:5900
```

`check-fixtures.sh` warns first when tool versions differ from the recorded `VERSIONS`,
so drift from a tool upgrade is easy to tell from a script change.

## Fixture layout

Each case is stored per tool (`cscope/`, `ctags/`, `dot/`, `make/`, `config/`) as:

| File            | Content                                                   |
|-----------------|-----------------------------------------------------------|
| `<case>.out`    | stdout                                                    |
| `<case>.err`    | stderr, only when non-empty (KScope parses it separately) |
| `<case>.status` | exit code                                                 |

The port must parse both: the 2008 output for 1.6.2 compatibility, the current output for
modern hosts.

cscope's `-v` progress lines (`> Building symbol database N of M`) appear depending on
elapsed time, so `capture-fixtures.sh` removes them from the `cscope/build*` cases.
KScope parses them for its progress bar; parser tests need a hand-written fixture.

`fixtures-2008/saved/` is different: it is a project directory with a session, saved by
KScope 1.6.2 itself ([details](reference-build.md#saved-project-fixtures-2008saved)). It
is complete: project, locked query and history pages and a call graph. The tests
`parity`, `querywidget` and `calltree` load it.

Host paths are replaced by `$SAMPLE`, `$WORK`, `$REPO`, `$CSCOPE_PATH`, `$CTAGS_PATH` and
`$DOT_PATH`. `VERSIONS` records the tool versions and the `/bin/sh` target.

## How later milestones use the baseline

| Milestone                           | Uses                                                                                             |
|-------------------------------------|--------------------------------------------------------------------------------------------------|
| Tool backends port                  | Both fixture sets as Qt Test data for the ported `Frontend` parsers                              |
| Project & scanning                  | `cscope.proj`, `cscope.files` and settings formats in `formats.md`                               |
| Call graph port, Editor integration | Saved call-tree/graph format and grammar in `formats.md`                                         |
| Parity verification & 2.0 release   | Every `BL-NNN` item in `checklist.md`; results in [parity-results.md](../port/parity-results.md) |

### How the 2.0 release was verified

- An item counts as covered where a Qt Test checks everything under "Expected". Most of
  these tests are in `tests/port/tst_parity.cpp`; they drive the main window on the sample
  project with the real tools.
- The remaining parts were run in the application.
- The reference build was used where an expectation was doubtful or the port differed. The
  observation is in the item's "Reference result".
- `tests/port/check-parity.py . --release` passes when no item is open or failed.

## Known gaps and findings

- The "Reference result" fields in the checklist are empty for items that nobody has run
  on the reference build.
- 1.6.2 issues found while building the baseline, documented in [formats.md](formats.md):
  `RE_ENTER_DIR` does not match GNU make 4.x quoting; `Encoder` decodes the hex digit
  `A` wrongly; `kscope_config` always prints its debug prefixes (fixed in the
  port); Universal Ctags warns about the reuse of kind letter `l` in the default label
  regex.
