# KScope baseline sample project

A small, deterministic C project used as the input for the KScope 1.6.2 behavior
checklist (`docs/baseline/checklist.md`) and the tool-output fixtures
(`tests/baseline/fixtures/`). Line numbers below are part of the contract: if you edit a
source file, update this table, `tests/baseline/queries.txt` and the fixtures.

## Layout

```
sample/
├── Makefile            # all: build ./sample; broken: recurse into src/util and fail
├── include/
│   ├── config.h        # macros: MAX_ITEMS, SQUARE, BASELINE_MARKER
│   ├── shapes.h        # struct shape, area_fn, area/recursion prototypes
│   └── util.h          # logging, counting and string helpers
└── src/
    ├── main.c          # main -> run_app -> process_items -> compute_area
    ├── shapes.c        # function-pointer dispatch, recursion, mutual recursion
    └── util/
        ├── Makefile    # "broken" target used by the top-level Makefile
        ├── broken.c    # one error and warnings; built only by "make broken"
        ├── log.c       # log_msg; non-ASCII comment
        └── strutil.c   # count_items / Count_Items, str_reverse
```

`make` builds cleanly with gcc and `-Wall`. `make broken` produces
`make[1]: Entering directory`/`Leaving directory` lines, an `error:` and at least one
`warning:` for `src/util/broken.c`, and exits non-zero.

## Constructs

| ID  | Construct                                   | Symbol / text                                         | Location                                                                  |
|-----|---------------------------------------------|-------------------------------------------------------|---------------------------------------------------------------------------|
| S01 | Call chain 4 deep                           | `main` → `run_app` → `process_items` → `compute_area` | `src/main.c:34`, `:19`, `:7`; `src/shapes.c:16`                           |
| S02 | Function pointer call                       | `area_table`, `fn(s)`                                 | `src/shapes.c:4`, `src/shapes.c:20`                                       |
| S03 | Direct recursion (graph self-loop)          | `factorial`                                           | `src/shapes.c:24`, call at `:26`                                          |
| S04 | Mutual recursion (graph cycle)              | `is_even` ↔ `is_odd`                                  | `src/shapes.c:30`, `:35`                                                  |
| S05 | Multiple calls from one caller (multi-call) | `log_msg` from `process_items`                        | `src/main.c:11`, `:14`, `:15`                                             |
| S06 | Multiple calls from another caller          | `log_msg` from `run_app`                              | `src/main.c:28`, `:29`, `:30`                                             |
| S07 | Cross-file definition/reference             | `log_msg` defined                                     | `src/util/log.c:7`; declared `include/util.h:5`                           |
| S08 | Macro definition and use                    | `SQUARE`                                              | `include/config.h:6`; used `src/shapes.c:8`                               |
| S09 | Distinctive string (text/egrep query)       | `KSCOPE_BASELINE_MARKER`                              | `include/config.h:7` (text); macro `BASELINE_MARKER` used `src/main.c:15` |
| S10 | Symbols differing only by case              | `count_items`, `Count_Items`                          | `src/util/strutil.c:5`, `:16`                                             |
| S11 | `#include` relationships                    | `config.h`, `shapes.h`, `util.h`                      | `src/main.c:3-5`, `include/shapes.h:5`, `src/shapes.c:2`                  |
| S12 | Non-ASCII text in a comment                 | `Grüße`, `Привет`, `日本語`                           | `src/util/log.c:2`                                                        |
| S13 | Struct and typedef                          | `struct shape`, `area_fn`                             | `include/shapes.h:7`, `:12`                                               |
| S14 | Compiler error and warning                  | `undeclared_symbol`, `unused_variable`                | `src/util/broken.c:8`, `:6`                                               |
| S15 | Files in a subdirectory                     | `src/util/*.c`                                        | `src/util/`                                                               |

Generated files (`cscope.*`, `tags`, objects, `./sample`) are ignored by `.gitignore`.
