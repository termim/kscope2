# Building the Qt 6 port

KScope builds with CMake and KDE's Extra CMake Modules (ECM). The autotools build of
1.6.2 has been removed; it is preserved in the `v1.6.2` git tag, which the reference
container uses (`tools/reference/`).

**Current state:** the build system is complete, but the application does not compile
yet. The Qt 3 core types ([details](qt3-core-types.md)), the external-tool back-ends
([details](backends.md)), the project module with the source scanner
([details](project-scanning.md)), the Designer forms ([details](designer-forms.md)), the
item views ([details](item-views.md)), the call graph ([details](call-graph.md)), the
editor ([details](editor.md)) and the configuration with the preferences dialogue
([details](configuration.md)) are ported; the other sources still use KDE 3 APIs and
Qt 3 widgets, which the remaining milestones in `.ai-factory/ROADMAP.md` port. The
default build runs the code generators, generates all 20 forms and compiles the already
ported files (`kscope_ported`).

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
- runs **uic** on the 20 Designer forms of `KSCOPE_UI_FORMS` through `ki18n_wrap_ui`,
  so the generated `ui_*.h` headers use `tr2i18n()` (gettext); the headers are sources
  of `kscope_ported`, so a broken form fails the default build. `AUTOUIC` stays off on
  both targets
- compiles the **ported sources** as the OBJECT library `kscope_ported` (currently 55 of
  the 61 `src/*.cpp` files: `encoder.cpp`, the six `*frontend.cpp` back-ends,
  `cscopeprogress.cpp`, `projectbase.cpp`, `project.cpp`, `projectmanager.cpp`,
  `dirscanner.cpp`, `historycombo.cpp`, `urlrequester.cpp`, `cscopemsgdlg.cpp`,
  `newprojectdlg.cpp`, `scanprogressdlg.cpp`, `searchresultsdlg.cpp`, `welcomedlg.cpp`,
  the 17 item-view sources listed in [item-views.md](item-views.md#scope), the 7
  call-graph sources listed in [call-graph.md](call-graph.md#scope), the editor sources
  listed in [editor.md](editor.md#scope) and the 7 configuration sources listed in
  [configuration.md](configuration.md#scope), plus the generated parser `dotparse.cpp`
  and `dotscan.cpp`; each milestone adds files to `KSCOPE_PORTED_SRCS` in
  `src/CMakeLists.txt`), the Qt Test executables and the `projtool` and `cfgtool` test
  helpers
- does **not** compile the `kscope` executable

AutoMoc prints an `AutoMoc warning` ("includes the moc file `<name>.moc`, but does not
contain a Q_OBJECT ... macro") for the 1.6.2 sources that end with `#include
"<name>.moc"` while their `Q_OBJECT` class is in the header (the KDE 3
`METASOURCES = AUTO` pattern). These warnings are harmless; 4 remain, all in sources
that are not ported yet.

## Options

| Option / variable    | Default    | Meaning                                                                                 |
|----------------------|------------|-----------------------------------------------------------------------------------------|
| `KSCOPE_BUILD_APP`   | `OFF`      | Build the `kscope` executable as part of the default target and install it              |
| `BUILD_TESTING`      | `ON`       | Register the CTest tests (standard CTest option)                                        |
| `KSCOPE_UI_FORMS`    | 20 forms   | In `src/CMakeLists.txt`: the Qt 6 Designer forms, all passed to `uic` (`ki18n_wrap_ui`) |
| `KSCOPE_PORTED_SRCS` | 55 sources | In `src/CMakeLists.txt`: sources compiled in the default build as `kscope_ported`       |

The `kscope` target can also be built explicitly: `cmake --build build --target kscope`.

## Tests

| Test                | Label       | What it does                                                                                                                                                             |
|---------------------|-------------|--------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `baseline-fixtures` | `baseline`  | Runs `tests/baseline/check-fixtures.sh`; **skipped** if cscope, ctags, dot, make or cc is missing                                                                        |
| `stack-probe`       | `probe`     | Runs `tools/stack-probe/run-probe.sh` (separate CMake build + self-test)                                                                                                 |
| `encoder`           | `port`      | Qt Test for `src/encoder.cpp` (`tests/port/tst_encoder.cpp`)                                                                                                             |
| `frontends`         | `port`      | Qt Test for the back-ends over both fixture sets (`tests/port/tst_frontends.cpp`, [details](backends.md))                                                                |
| `project`           | `port`      | Qt Test for the project module against the KDE 3 fixtures (`tests/port/tst_project.cpp`, [details](project-scanning.md))                                                 |
| `dirscanner`        | `port`      | Qt Test for `DirScanner` (`tests/port/tst_dirscanner.cpp`)                                                                                                               |
| `forms-format`      | `port`      | `tests/port/check-forms.sh`: 20 Qt 6 forms without Qt 3 / KDE classes, unique names, accepted by `uic`, generated with `tr2i18n` ([details](designer-forms.md))          |
| `formwidgets`       | `port`      | Qt Test for `UrlRequester` and `HistoryCombo` against measured KDE 3 behaviour (`tests/port/tst_formwidgets.cpp`, offscreen)                                             |
| `forms`             | `port`      | Qt Test: forms set up through `Ui::` classes, kept connections, the five compiled dialogs (`tests/port/tst_forms.cpp`, offscreen)                                        |
| `queryviews`        | `port`      | Qt Test: query views, pages, history, call tree, make errors on fixtures (`tests/port/tst_queryviews.cpp`, offscreen, [details](item-views.md#tests))                    |
| `lists`             | `port`      | Qt Test for search, file, tag and symbol hint lists, the file tree and project files (`tests/port/tst_lists.cpp`, offscreen)                                             |
| `callgraph`         | `port`      | Qt Test for the call graph: items, dot layout (recorded and real `dot`), menus, export (`tests/port/tst_callgraph.cpp`, offscreen, [details](call-graph.md#tests))       |
| `calltree`          | `port`      | Qt Test for the call tree dialog, saved files and parser, manager, graph preferences, progress dialog (`tests/port/tst_calltree.cpp`, offscreen)                         |
| `editor`            | `port`      | Qt Test for the editor manager, editor pages and symbol completion on a real KTextEditor 6 document (`tests/port/tst_editor.cpp`, offscreen, [details](editor.md#tests)) |
| `editortabs`        | `port`      | Qt Test for the tab widget and the editor tabs (`tests/port/tst_editortabs.cpp`, offscreen)                                                                              |
| `kscopeconfig`      | `port`      | Qt Test for `KScopeConfig` and the KDE 3 value helpers on the KDE 3 `kscoperc` fixtures (`tests/port/tst_kscopeconfig.cpp`, [details](configuration.md#tests))           |
| `preferences`       | `port`      | Qt Test for the preferences dialogue and its pages: start page, Apply, path check, Defaults, options (`tests/port/tst_preferences.cpp`, offscreen)                       |
| `project-kde3`      | `reference` | KDE 3 `KConfig` reads files written by the port (`tests/port/kde3/check-project-roundtrip.sh`); **skipped** without Docker or the `kscope-reference:1.6.2` image         |
| `kscoperc-kde3`     | `reference` | KDE 3 `KConfig` reads `kscoperc` files written by the port (`tests/port/kde3/check-kscoperc-roundtrip.sh`); **skipped** without Docker or the reference image            |
| `qt3-core-apis`     | `port`      | `tests/port/check-qt3-core.sh`: fails if any Qt 3 core API is left in `src/`                                                                                             |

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

Recorded 2026-12-13 with `cmake --build build --target kscope -- -k`, after the
Configuration & preferences port: 6 of 64 compile units fail (13 of 63 after the Editor
integration port, 18 after the Call graph port, 26 after the Item views port, 43 after
the Designer forms port, 47 of 60 after the Project & scanning port, 51 after the Tool
backends port, 57 of 58 after the Qt core types port; the count of units grew with the
generated parser sources, the new form widgets and `kde3config.cpp`). The 58 units that
compile are the 55 ported sources, the generated `dotparse.cpp` and `dotscan.cpp`, and
`openprojectdlg.cpp` (not ported yet, but it no longer reaches a KDE 3 header). The 6
failing units stop at their first missing header, always a KDE 3 one:

| Unit                   | First missing header                  |
|------------------------|---------------------------------------|
| `mocs_compilation.cpp` | `kcmdlineargs.h` (through `kscope.h`) |
| `main.cpp`             | `kcmdlineargs.h`                      |
| `kscope.cpp`           | `kfiledialog.h`                       |
| `kscopeactions.cpp`    | `klocale.h`                           |
| `kscopepixmaps.cpp`    | `kglobal.h`                           |
| `querywidget.cpp`      | `klocale.h`                           |

| Cause of the first failure                     | Files | Fixed by milestone                                                          |
|------------------------------------------------|-------|-----------------------------------------------------------------------------|
| KDE 3 header                                   | 6     | Main window & actions (see `docs/port/kde-api-inventory.md`)                |
| `kdockwidget.h` through `kscopeconfig.h`       | 0     | Configuration & preferences (done; was 4)                                   |
| Editor header (`editormanager.h`, ...)         | 0     | Editor integration (done; `mocs_compilation.cpp` stopped at `klibloader.h`) |
| Qt 3 widget header (`qcanvas.h`)               | 0     | Call graph port (done; was 5)                                               |
| Qt 3 item-view header (`qheader.h`, `qhbox.h`) | 0     | Item views port (done; was 3)                                               |
| Qt 3 Designer form header (`*layout.h`)        | 0     | Designer forms port (done; was 9)                                           |

Only the first missing header per file is reported, so these counts are a lower bound.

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
- [Designer forms → Qt 6](designer-forms.md): form conversion, replacement widgets, Ui::
  dialogs
- [Item views → Qt 6](item-views.md): the ported lists, the file tree, settings passed in
- [Call graph → Qt 6](call-graph.md): the graph view, call tree dialog, settings passed in
- [KDE 3 API inventory](kde-api-inventory.md): what has to be ported per API
- [Behavior baseline](../baseline/README.md): the checks and fixtures the tests use
