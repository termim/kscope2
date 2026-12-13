# Building the Qt 6 port

KScope builds with CMake and KDE's Extra CMake Modules (ECM). The autotools build of
1.6.2 has been removed; it is preserved in the `v1.6.2` git tag, which the reference
container uses (`tools/reference/`).

**Current state:** the build system is complete, but the application does not compile
yet. The Qt 3 core types ([details](qt3-core-types.md)), the external-tool back-ends
([details](backends.md)) and the project module with the source scanner
([details](project-scanning.md)) are ported; the other sources still use KDE 3 APIs,
Qt 3 widgets and Qt 3 Designer forms, which the remaining milestones in
`.ai-factory/ROADMAP.md` port. The default build runs the code generators and compiles
the already ported files (`kscope_ported`).

## Prerequisites

| Tool / library                                   | Tested version                         | Notes                        |
|--------------------------------------------------|----------------------------------------|------------------------------|
| CMake                                            | 3.31.1                                 | 3.16 or newer required       |
| C++ compiler                                     | GCC 14.3                               | C++17                        |
| Qt 6 (Core, Widgets, Test)                       | 6.12.1                                 | 6.6 or newer required        |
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
- compiles the **ported sources** as the OBJECT library `kscope_ported` (currently 12
  files: `encoder.cpp`, the six `*frontend.cpp` back-ends, `cscopeprogress.cpp`,
  `projectbase.cpp`, `project.cpp`, `projectmanager.cpp` and `dirscanner.cpp`; each
  milestone adds files to `KSCOPE_PORTED_SRCS` in `src/CMakeLists.txt`), the Qt Test
  executables and the `projtool` test helper
- does **not** compile the `kscope` executable

AutoMoc prints an `AutoMoc warning` ("includes the moc file `<name>.moc`, but does not
contain a Q_OBJECT ... macro") for the 1.6.2 sources that end with `#include
"<name>.moc"` while their `Q_OBJECT` class is in the header (the KDE 3
`METASOURCES = AUTO` pattern). These warnings are harmless.

## Options

| Option / variable     | Default    | Meaning                                                                                           |
|-----------------------|------------|---------------------------------------------------------------------------------------------------|
| `KSCOPE_BUILD_APP`    | `OFF`      | Build the `kscope` executable as part of the default target and install it                        |
| `BUILD_TESTING`       | `ON`       | Register the CTest tests (standard CTest option)                                                  |
| `KSCOPE_PORTED_FORMS` | empty      | In `src/CMakeLists.txt`: Designer forms already converted to Qt 6; only these are passed to `uic` |
| `KSCOPE_PORTED_SRCS`  | 12 sources | In `src/CMakeLists.txt`: sources compiled in the default build as `kscope_ported`                 |

The `kscope` target can also be built explicitly: `cmake --build build --target kscope`.

## Tests

| Test                | Label       | What it does                                                                                                                                                     |
|---------------------|-------------|------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `baseline-fixtures` | `baseline`  | Runs `tests/baseline/check-fixtures.sh`; **skipped** if cscope, ctags, dot, make or cc is missing                                                                |
| `stack-probe`       | `probe`     | Runs `tools/stack-probe/run-probe.sh` (separate CMake build + self-test)                                                                                         |
| `encoder`           | `port`      | Qt Test for `src/encoder.cpp` (`tests/port/tst_encoder.cpp`)                                                                                                     |
| `frontends`         | `port`      | Qt Test for the back-ends over both fixture sets (`tests/port/tst_frontends.cpp`, [details](backends.md))                                                        |
| `project`           | `port`      | Qt Test for the project module against the KDE 3 fixtures (`tests/port/tst_project.cpp`, [details](project-scanning.md))                                         |
| `dirscanner`        | `port`      | Qt Test for `DirScanner` (`tests/port/tst_dirscanner.cpp`)                                                                                                       |
| `project-kde3`      | `reference` | KDE 3 `KConfig` reads files written by the port (`tests/port/kde3/check-project-roundtrip.sh`); **skipped** without Docker or the `kscope-reference:1.6.2` image |
| `qt3-core-apis`     | `port`      | `tests/port/check-qt3-core.sh`: fails if any Qt 3 core API is left in `src/`                                                                                     |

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

Recorded 2026-12-12 with `cmake --build build --target kscope -- -k`, after the Project
& scanning port: 47 of 60 compile units fail (51 after the Tool backends port, 57 of 58
after the Qt core types port; the count of units grew with the generated parser
sources). The 13 units that compile are the 12 ported sources and the generated
`dotscan.cpp`. 45 failing units stop at their first missing header:

| First missing header per file                                                                  | Files | Fixed by milestone                                      |
|------------------------------------------------------------------------------------------------|-------|---------------------------------------------------------|
| KDE 3 header (`klocale.h` ×16, `kfiledialog.h`, ...)                                           | 29    | Several (see `docs/port/kde-api-inventory.md`)          |
| Qt 3 widget header (`qcanvas.h` ×2, `qheader.h` ×2, `qhbox.h`, `qlistbox.h`, `qwidgetstack.h`) | 7     | Item views port, Call graph port, Main window & actions |
| Qt 3 Designer form header (`*layout.h`)                                                        | 9     | Designer forms port                                     |

No file stops at a removed Qt 3 **core** header any more (before the port: 19 files did,
for example on `qregexp.h` and `qdict.h`). The other 2 failing units (`historyview.cpp`,
`treewidget.cpp`) get past their includes and fail on Qt 3 widget classes, mostly
`QListView`/`QListViewItem` (Item views port). Only the first missing header per file is
reported, so these counts are a lower bound.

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
- [Qt 3 core types → Qt 6](qt3-core-types.md): the core-type mapping and its rules
- [Tool backends → Qt 6](backends.md): the QProcess front-ends and their tests
- [Project & scanning → Qt 6](project-scanning.md): project files, KDE 3 checks, scanner
- [KDE 3 API inventory](kde-api-inventory.md): what has to be ported per API
- [Behavior baseline](../baseline/README.md): the checks and fixtures the tests use
