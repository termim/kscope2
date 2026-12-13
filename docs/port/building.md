# Building the Qt 6 port

KScope builds with CMake and KDE's Extra CMake Modules (ECM). The autotools build of
1.6.2 has been removed; it is preserved in the `v1.6.2` git tag, which the reference
container uses (`tools/reference/`).

**Current state:** the build system is complete, but the application does not compile
yet. The sources still use Qt 3 / KDE 3 APIs and Qt 3 Designer forms; the porting
milestones in `.ai-factory/ROADMAP.md` fix that. The default build therefore only runs
the code generators.

## Prerequisites

| Tool / library                                   | Tested version                         | Notes                        |
|--------------------------------------------------|----------------------------------------|------------------------------|
| CMake                                            | 3.31.1                                 | 3.16 or newer required       |
| C++ compiler                                     | GCC 14.3                               | C++17                        |
| Qt 6 (Core, Widgets)                             | 6.12.1                                 | 6.5 or newer required        |
| ECM (extra-cmake-modules)                        | 6.33.0                                 |                              |
| KF6 TextEditor, Config, I18n, XmlGui, CoreAddons | 6.33.0                                 | The ADR-0001 allow-list      |
| flex                                             | 2.6.4                                  | Saved call-tree file scanner |
| bison                                            | 3.8.2                                  | Saved call-tree file parser  |
| cscope, ctags, dot, make, cc                     | see `tests/baseline/fixtures/VERSIONS` | Tests only                   |

## Configure, build, test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Add `--log-level=VERBOSE` to the configure step to see the per-module source counts.

What the default build does:

- runs **bison** on `src/dotparse.ypp` (`dotparse.cpp`, `dotparse.h`) and **flex** on
  `src/dotscan.lpp` (`dotscan.cpp`)
- runs **moc** over all sources (target `kscope_autogen`)
- does **not** compile the `kscope` executable

AutoMoc prints `note: No relevant classes found` for the 1.6.2 sources that end with
`#include "<name>.moc"` while their `Q_OBJECT` class is in the header (the KDE 3
`METASOURCES = AUTO` pattern). These notes are harmless.

## Options

| Option / variable     | Default | Meaning                                                                                           |
|-----------------------|---------|---------------------------------------------------------------------------------------------------|
| `KSCOPE_BUILD_APP`    | `OFF`   | Build the `kscope` executable as part of the default target and install it                        |
| `BUILD_TESTING`       | `ON`    | Register the CTest tests (standard CTest option)                                                  |
| `KSCOPE_PORTED_FORMS` | empty   | In `src/CMakeLists.txt`: Designer forms already converted to Qt 6; only these are passed to `uic` |

The `kscope` target can also be built explicitly: `cmake --build build --target kscope`.

## Tests

| Test                | Label      | What it does                                                                                      |
|---------------------|------------|---------------------------------------------------------------------------------------------------|
| `baseline-fixtures` | `baseline` | Runs `tests/baseline/check-fixtures.sh`; **skipped** if cscope, ctags, dot, make or cc is missing |
| `stack-probe`       | `probe`    | Runs `tools/stack-probe/run-probe.sh` (separate CMake build + self-test)                          |

To check the skip path, point a tool at a missing program:

```sh
CSCOPE=/nonexistent ctest --test-dir build -R baseline-fixtures
```

## Installed files

`cmake --install build` installs the data files even while the executable is not built:

| File                                             | Destination                                  |
|--------------------------------------------------|----------------------------------------------|
| `kscopeui.rc`                                    | `share/kxmlgui5/kscope/`                     |
| `kscope_config`                                  | `share/kscope/`                              |
| 10 toolbar/tree images                           | `share/kscope/pics/`                         |
| `kscope.desktop` (KDE 3 format, not yet updated) | `share/applications/`                        |
| `16-apps-kscope.png`, `32-apps-kscope.png`       | `share/icons/hicolor/<size>/apps/kscope.png` |

The KDE 3 icon names (`hi16-app-kscope.png`) were renamed because ECM only accepts
freedesktop icon groups (`apps`). The low-colour `lo16`/`lo32` icons are not installed.

## Adding a source file

Add the `.cpp` to its module list in `src/CMakeLists.txt` (`kscope_<module>_SRCS`,
modules as in `.ai-factory/ARCHITECTURE.md`). Configure fails if a `src/*.cpp` is in no
list or in more than one.

## Why the `kscope` target fails today

Recorded 2026-12-12 with `cmake --build build --target kscope -- -k`: 58 of 59 compile
units fail, each at its first missing header; only the flex output `dotscan.cpp`
compiles.

| First error per file                                              | Files | Fixed by milestone                             |
|-------------------------------------------------------------------|-------|------------------------------------------------|
| KDE 3 header missing (`klocale.h` ×20, `kfiledialog.h`, ...)      | 33    | Several (see `docs/port/kde-api-inventory.md`) |
| Qt 3 header missing (`qregexp.h` ×6, `qdict.h`, `qcanvas.h`, ...) | 19    | Qt core types port, Call graph port            |
| Qt 3 Designer form header missing (`*layout.h`)                   | 6     | Designer forms port                            |

Only the first missing header per file is reported, so these counts are a lower bound.
`encoder.cpp`, the only file without a missing header, fails on Qt 3 string API
(`QString::latin1()` → `toLatin1()`).

## Deliberate choices

- **No `KDECompilerSettings`/`KDECMakeSettings`.** They define `QT_NO_KEYWORDS`, which
  breaks KScope's bare `signals`/`slots`/`emit` (ADR-0001).
- **Translations and the handbook are not built yet.** `po/` (gettext) and the DocBook
  handbook in `doc/en/` belong to the "i18n, docs & packaging" milestone
  (`ki18n_install`, KDocTools decision).
- **Version** stays `1.6.2` (`project()` in `CMakeLists.txt`) until the release milestone.

## Building the original 1.6.2

```sh
git tag v1.6.2 d18840c        # only in a fresh clone; the tag is not pushed
tools/reference/run.sh --build
```

See `docs/baseline/reference-build.md`.

## See also

- [ADR-0001: Target stack](adr-0001-target-stack.md): why ECM, which KF6 frameworks
- [KDE 3 API inventory](kde-api-inventory.md): what has to be ported per API
- [Behavior baseline](../baseline/README.md): the checks and fixtures the tests use
