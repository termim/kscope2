# Building the Qt 6 port

KScope builds with CMake and KDE's Extra CMake Modules (ECM). The autotools build of
1.6.2 has been removed; it is preserved in the `v1.6.2` git tag, which the reference
container uses (`tools/reference/`).

**Current state:** the `kscope` executable builds in the default target and starts. The
Qt 3 core types ([details](qt3-core-types.md)), the external-tool back-ends
([details](backends.md)), the project module with the source scanner
([details](project-scanning.md)), the Designer forms ([details](designer-forms.md)), the
item views ([details](item-views.md)), the call graph ([details](call-graph.md)), the
editor ([details](editor.md)), the configuration with the preferences dialogue
([details](configuration.md)) and the main window with its actions and start-up code
([details](main-window.md)) are ported, and the translations, the handbook and the
packaging files are built and installed ([details](i18n-packaging.md)). The default
build runs the code generators, generates all 20 forms, compiles the ported files
(`kscope_ported`), compiles the gettext catalogues and links the `kscope` executable.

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
- compiles the **ported sources** as the OBJECT library `kscope_ported` (61 of the 62
  `src/*.cpp` files, all but `main.cpp`: `encoder.cpp`, the six `*frontend.cpp` back-ends,
  `cscopeprogress.cpp`, `projectbase.cpp`, `project.cpp`, `projectmanager.cpp`,
  `dirscanner.cpp`, `historycombo.cpp`, `urlrequester.cpp`, `cscopemsgdlg.cpp`,
  `newprojectdlg.cpp`, `scanprogressdlg.cpp`, `searchresultsdlg.cpp`, `welcomedlg.cpp`,
  the 17 item-view sources listed in [item-views.md](item-views.md#scope), the 7
  call-graph sources listed in [call-graph.md](call-graph.md#scope), the editor sources
  listed in [editor.md](editor.md#scope) and the 7 configuration sources listed in
  [configuration.md](configuration.md#scope) and the 5 main-window sources listed in
  [main-window.md](main-window.md#scope) and the handbook viewer `handbookdlg.cpp`
  ([i18n-packaging.md](i18n-packaging.md#viewer)), plus the generated parser
  `dotparse.cpp` and `dotscan.cpp`; `src/kscope.qrc` embeds `kscopeui.rc` and the 10
  pictures), the Qt Test executables and the `projtool` and `cfgtool` test helpers
- links the **`kscope` executable** (`main.cpp` with `kscope_ported`) to
  `build/src/kscope`

AutoMoc prints an `AutoMoc warning` ("includes the moc file `<name>.moc`, but does not
contain a Q_OBJECT ... macro") for the 1.6.2 sources that end with `#include
"<name>.moc"` while their `Q_OBJECT` class is in the header (the KDE 3
`METASOURCES = AUTO` pattern). These warnings are harmless; none remain since the main
window port.

## Options

| Option / variable    | Default    | Meaning                                                                                 |
|----------------------|------------|-----------------------------------------------------------------------------------------|
| `KSCOPE_BUILD_APP`   | `ON`       | Build the `kscope` executable as part of the default target and install it              |
| `BUILD_TESTING`      | `ON`       | Register the CTest tests (standard CTest option)                                        |
| `KSCOPE_UI_FORMS`    | 20 forms   | In `src/CMakeLists.txt`: the Qt 6 Designer forms, all passed to `uic` (`ki18n_wrap_ui`) |
| `KSCOPE_PORTED_SRCS` | 61 sources | In `src/CMakeLists.txt`: sources compiled in the default build as `kscope_ported`       |

With `-DKSCOPE_BUILD_APP=OFF` the executable is left out of the default build; it can
still be built with `cmake --build build --target kscope`.

## Tests

| Test                | Label       | What it does                                                                                                                                                                                                              |
|---------------------|-------------|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `baseline-fixtures` | `baseline`  | Runs `tests/baseline/check-fixtures.sh`; **skipped** if cscope, ctags, dot, make or cc is missing                                                                                                                         |
| `stack-probe`       | `probe`     | Runs `tools/stack-probe/run-probe.sh` (separate CMake build + self-test)                                                                                                                                                  |
| `encoder`           | `port`      | Qt Test for `src/encoder.cpp` (`tests/port/tst_encoder.cpp`)                                                                                                                                                              |
| `frontends`         | `port`      | Qt Test for the back-ends over both fixture sets (`tests/port/tst_frontends.cpp`, [details](backends.md))                                                                                                                 |
| `project`           | `port`      | Qt Test for the project module against the KDE 3 fixtures (`tests/port/tst_project.cpp`, [details](project-scanning.md))                                                                                                  |
| `dirscanner`        | `port`      | Qt Test for `DirScanner` (`tests/port/tst_dirscanner.cpp`)                                                                                                                                                                |
| `forms-format`      | `port`      | `tests/port/check-forms.sh`: 20 Qt 6 forms without Qt 3 / KDE classes, unique names, accepted by `uic`, generated with `tr2i18n` ([details](designer-forms.md))                                                           |
| `formwidgets`       | `port`      | Qt Test for `UrlRequester` and `HistoryCombo` against measured KDE 3 behaviour (`tests/port/tst_formwidgets.cpp`, offscreen)                                                                                              |
| `forms`             | `port`      | Qt Test: forms set up through `Ui::` classes, kept connections, the five compiled dialogs (`tests/port/tst_forms.cpp`, offscreen)                                                                                         |
| `queryviews`        | `port`      | Qt Test: query views, pages, history, call tree, make errors on fixtures (`tests/port/tst_queryviews.cpp`, offscreen, [details](item-views.md#tests))                                                                     |
| `querywidget`       | `port`      | Qt Test for the query widget: pages, history, captions, lock, closing, page menu (`tests/port/tst_querywidget.cpp`, offscreen)                                                                                            |
| `mainwindow`        | `port`      | Qt Test for the main window: XMLGUI, actions, shortcuts, docks, window state, command line, drops, Help > KScope Handbook (`tests/port/tst_mainwindow.cpp`, offscreen, [details](main-window.md#tests))                   |
| `i18n`              | `port`      | Qt Test: `i18n()`, forms and XMLGUI menus use the Chinese catalogue (`tests/port/tst_i18n.cpp`, offscreen, [details](i18n-packaging.md#tests))                                                                            |
| `parity`            | `port`      | Qt Test of the main window on the sample project with the real cscope, ctags, dot and make, by checklist item (`tests/port/tst_parity.cpp`, offscreen, [results](parity-results.md)); **skipped** without cscope or ctags |
| `lists`             | `port`      | Qt Test for search, file, tag and symbol hint lists, the file tree and project files (`tests/port/tst_lists.cpp`, offscreen)                                                                                              |
| `callgraph`         | `port`      | Qt Test for the call graph: items, dot layout (recorded and real `dot`), menus, export (`tests/port/tst_callgraph.cpp`, offscreen, [details](call-graph.md#tests))                                                        |
| `calltree`          | `port`      | Qt Test for the call tree dialog, saved files and parser, manager, graph preferences, progress dialog (`tests/port/tst_calltree.cpp`, offscreen)                                                                          |
| `editor`            | `port`      | Qt Test for the editor manager, editor pages and symbol completion on a real KTextEditor 6 document (`tests/port/tst_editor.cpp`, offscreen, [details](editor.md#tests))                                                  |
| `editortabs`        | `port`      | Qt Test for the tab widget and the editor tabs (`tests/port/tst_editortabs.cpp`, offscreen)                                                                                                                               |
| `kscopeconfig`      | `port`      | Qt Test for `KScopeConfig` and the KDE 3 value helpers on the KDE 3 `kscoperc` fixtures (`tests/port/tst_kscopeconfig.cpp`, [details](configuration.md#tests))                                                            |
| `preferences`       | `port`      | Qt Test for the preferences dialogue and its pages: start page, Apply, path check, Defaults, options (`tests/port/tst_preferences.cpp`, offscreen)                                                                        |
| `project-kde3`      | `reference` | KDE 3 `KConfig` reads files written by the port (`tests/port/kde3/check-project-roundtrip.sh`); **skipped** without Docker or the `kscope-reference:1.6.2` image                                                          |
| `kscoperc-kde3`     | `reference` | KDE 3 `KConfig` reads `kscoperc` files written by the port (`tests/port/kde3/check-kscoperc-roundtrip.sh`); **skipped** without Docker or the reference image                                                             |
| `qt3-core-apis`     | `port`      | `tests/port/check-qt3-core.sh`: fails if any Qt 3 core API is left in `src/`                                                                                                                                              |
| `i18n-catalog`      | `packaging` | `tools/i18n/messages.sh check`: template current, catalogues compile ([details](i18n-packaging.md#tests))                                                                                                                 |
| `desktop-file`      | `packaging` | `tests/port/check-packaging.sh desktop`: `desktop-file-validate`; **skipped** if it is missing                                                                                                                            |
| `appstream`         | `packaging` | `tests/port/check-packaging.sh appstream`: `appstreamcli validate --no-net`; **skipped** if it is missing                                                                                                                 |
| `handbook-links`    | `packaging` | `tests/port/check-handbook.py doc/en`: handbook links, anchors, images, no DocBook left                                                                                                                                   |
| `parity-results`    | `packaging` | `tests/port/check-parity.py .`: one valid row per checklist item in [parity-results.md](parity-results.md), and the named tests exist                                                                                     |
| `install-layout`    | `packaging` | `tests/port/check-install.sh`: installs into a temporary prefix and compares the file list                                                                                                                                |

To check the skip path, point a tool at a missing program:

```sh
CSCOPE=/nonexistent ctest --test-dir build -R baseline-fixtures
```

## Installed files

`cmake --install build` installs the `kscope` executable (with `KSCOPE_BUILD_APP=ON`)
and these data files ([full list](i18n-packaging.md#installed-files), checked by
`install-layout`):

| File                                       | Destination                                  |
|--------------------------------------------|----------------------------------------------|
| `kscope_config`                            | `share/kscope/`                              |
| `net.sourceforge.kscope.desktop`           | `share/applications/`                        |
| `net.sourceforge.kscope.metainfo.xml`      | `share/metainfo/`                            |
| `16-apps-kscope.png`, `32-apps-kscope.png` | `share/icons/hicolor/<size>/apps/kscope.png` |
| `po/<lang>/kscope.po` (compiled)           | `share/locale/<lang>/LC_MESSAGES/kscope.mo`  |
| `doc/en/*.md`, `doc/en/*.png`              | `share/doc/kscope/handbook/`                 |

`kscopeui.rc` and the 10 pictures are embedded in the executable (`src/kscope.qrc`) and
not installed.

The KDE 3 icon names (`hi16-app-kscope.png`) were renamed because ECM only accepts
freedesktop icon groups (`apps`). The low-colour `lo16`/`lo32` icons are not installed.

## Adding a source file

Add the `.cpp` to its module list in `src/CMakeLists.txt` (`kscope_<module>_SRCS`,
modules as in `.ai-factory/ARCHITECTURE.md`). Configure fails if a `src/*.cpp` is in no
list or in more than one.

<a id="why-the-kscope-target-fails-today"></a>

## How the `kscope` target came to build

Recorded 2026-12-13: after the Main window & actions port, all compile units of the
`kscope` target build and the default build has no warnings. The failing units, counted
with `cmake --build build --target kscope -- -k` after each milestone (each unit stops
at its first missing header, so the counts are a lower bound):

| After milestone             | Failing units |
|-----------------------------|---------------|
| Qt core types               | 57 of 58      |
| Tool backends               | 51            |
| Project & scanning          | 47 of 60      |
| Designer forms              | 43            |
| Item views                  | 26            |
| Call graph                  | 18            |
| Editor integration          | 13 of 63      |
| Configuration & preferences | 6 of 64       |
| Main window & actions       | 0             |

The count of units grew with the generated parser sources, the new form widgets,
`kde3config.cpp` and the resource file. The last six units and their first missing
KDE 3 headers were `mocs_compilation.cpp` (`kcmdlineargs.h` through `kscope.h`),
`main.cpp` (`kcmdlineargs.h`), `kscope.cpp` (`kfiledialog.h`), `kscopeactions.cpp` and
`querywidget.cpp` (`klocale.h`) and `kscopepixmaps.cpp` (`kglobal.h`); see
[main-window.md](main-window.md).

## Deliberate choices

- **No `KDECompilerSettings`/`KDECMakeSettings`.** They define `QT_NO_KEYWORDS`, which
  breaks KScope's bare `signals`/`slots`/`emit` (ADR-0001).
- **Markdown handbook, no KDocTools.** The handbook in `doc/en/` is Markdown, shown by
  a built-in viewer; the catalogues are built with `ki18n_install`
  ([i18n-packaging.md](i18n-packaging.md)).
- **Version** is set in one place, `project()` in `CMakeLists.txt` (2.0.0). After changing
  it, run `tools/i18n/messages.sh extract merge` and add a `<release>` entry with a date
  to the metainfo; the tests `i18n-catalog` and `appstream` check both.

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
- [Main window & actions → Qt 6](main-window.md): the window, actions, state and
  start-up
- [Item views → Qt 6](item-views.md): the ported lists, the file tree, settings passed in
- [Call graph → Qt 6](call-graph.md): the graph view, call tree dialog, settings passed in
- [Translations, handbook and packaging](i18n-packaging.md): catalogues, handbook,
  desktop entry, installed files
- [KDE 3 API inventory](kde-api-inventory.md): what has to be ported per API
- [Behavior baseline](../baseline/README.md): the checks and fixtures the tests use
