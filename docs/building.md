# Building and testing

KScope2 builds with CMake and KDE's Extra CMake Modules (ECM).

## Requirements

| Tool / library                                   | Required | Tested with                            | Used for                                |
|--------------------------------------------------|----------|----------------------------------------|-----------------------------------------|
| CMake                                            | 3.16     | 3.31 to 4.3                            |                                         |
| C++ compiler                                     | C++17    | GCC 14 to 16                           |                                         |
| Qt 6 (Core, Widgets, Svg, Test)                  | 6.6      | 6.8 to 6.12                            |                                         |
| ECM (extra-cmake-modules)                        | 6.0      | 6.13 to 6.33                           | Finding KF6, install directories, icons |
| KF6 TextEditor, Config, I18n, XmlGui, CoreAddons | 6        | 6.13 to 6.33                           | See [dependencies](#dependencies)       |
| Python 3                                         | 3        |                                        | Tests only                              |
| SVG plugin of Qt 6                               | as Qt    | 6.8 to 6.12                            | Running KScope2, tests                  |
| cscope, ctags, dot, make, cc                     |          | see `tests/tooldata/fixtures/VERSIONS` | Running KScope2, tests                  |
| groff or mandoc                                  |          |                                        | Test of the manual page only            |

The [CI](packaging.md#continuous-integration) builds and tests KScope2 on these systems:

| System             | Qt     | KF6  | CMake | GCC  |
|--------------------|--------|------|-------|------|
| Debian 13          | 6.8.2  | 6.13 | 3.31  | 14.2 |
| Ubuntu 26.04       | 6.10.2 | 6.24 | 4.2   | 15.2 |
| Fedora 45          | 6.12.1 | 6.33 | 4.3   | 16.2 |
| openSUSE Leap 16.0 | 6.9.1  | 6.16 | 3.31  | 15.3 |
| ROSA 13            | 6.11.3 | 6.32 | 3.31  | 14.3 |

The files in `packaging/` name the required packages for each of them: `BuildRequires` in
the specs, `Build-Depends` in `packaging/debian/control`. `tools/ci/run-local.sh` builds
and tests on all five with Docker.

## Configure, build, test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Without installing it, start the program with `build/src/kscope2`. It finds the handbook
of the source tree through a link in `build/src/share`, which the configure step creates.
See [Data files](front-ends.md#data-files).

| Option             | Default | Meaning                                               |
|--------------------|---------|-------------------------------------------------------|
| `KSCOPE_BUILD_APP` | `ON`    | Build and install the `kscope2` executable by default |
| `BUILD_TESTING`    | `ON`    | Build and register the tests (standard CTest option)  |

With `-DKSCOPE_BUILD_APP=OFF` the executable can still be built with
`cmake --build build --target kscope2`. Add `--log-level=VERBOSE` to the configure step to
see the number of sources per module.

`cmake --install build` installs the files listed in
[Translations and packaging](packaging.md#installed-files). The
[packages](packaging.md#packages) are built from the files in `packaging/`.

## How the build is organised

- The sources are in one directory per module: `src/app`, `src/config`,
  `src/frontends`, `src/project`, `src/query`, `src/calltree`, `src/editor` and
  `src/make`; each `.cpp` has its `.h` and its forms beside it. The pictures are in
  `src/images/`. `main.cpp`, `kscope.qrc`, `kscopeui.rc`, the desktop entry and the
  metainfo file stay in `src/`.
- One `src/CMakeLists.txt` builds all modules. It lists the sources of each module by
  file name (`kscope_<module>_SRCS`) and prepends the directory of the module.
  Configure fails if a `src/<module>/*.cpp` is in no list or in more than one, or if a
  source other than `main.cpp` (a `.cpp`, `.h` or `.ui`) lies directly in `src/`. Add a
  new file to its module directory and to the list of that module.
- Includes name the module: `#include "query/queryview.h"`, also within a module.
  `src/` is the include root, and no module directory is on an include path. Generated
  headers (`ui_*.h`, `config.h`) are included without a directory.
- Every source except `main.cpp` is compiled into the object library `kscope_core`. The
  `kscope2` executable is `main.cpp` linked with it, and the tests link it, too.
- `ki18n_wrap_ui` runs `uic` on the forms of `KSCOPE_UI_FORMS`, so that their strings go
  through gettext. `AUTOUIC` is off for this reason.
- `src/kscope.qrc` embeds `kscopeui.rc` (menus and toolbar) and KScope2's own pictures, so
  the program shows its full user interface without being installed.

### Pictures

KScope2's own pictures are the SVG files in `src/images/`. To add one:

1. Put the file into `src/images/`, with the copyright and licence comment of the other
   files. Small icons are drawn on 16 x 16 pixels, those of the call tree window on
   22 x 22.
2. Use only simple shapes: `path`, `rect`, `circle`, `ellipse` and `g`. The SVG plugin
   ignores clip paths, so they and masks, filters, styles, text and references are not
   allowed. The one exception is a `linearGradient` of the same file as `fill`.
3. Add it to `src/kscope.qrc`, and for an icon to `KScopePixmaps`.

The test `mainwindow` compares the directory with `kscope.qrc`, checks the elements of
each file and draws the icons. The application icon is `sc-apps-kscope2.svg`, as ECM reads
the size (`sc`, scalable) and the group from the file name.

## Dependencies

Of Qt, KScope2 links `Qt6::Widgets` and `Qt6::Svg`. It calls no function of `Qt6::Svg`:
the SVG plugin of Qt draws the pictures, and it is a package of its own on Debian and
Ubuntu.
A linker that drops unused libraries (`--as-needed`) leaves `Qt6::Svg` out of the program.

KScope2 links these libraries of five KDE frameworks directly:

| Framework         | Used for                                               |
|-------------------|--------------------------------------------------------|
| `KF6::TextEditor` | The embedded editor                                    |
| `KF6::ConfigCore` | `cscope.proj` and `kscope2rc`                          |
| `KF6::ConfigGui`  | Fonts in `kscope2rc`                                   |
| `KF6::I18n`       | `i18n()` and the gettext catalogues in `po/`           |
| `KF6::XmlGui`     | `KXmlGuiWindow`, `kscopeui.rc`, the shortcuts dialogue |
| `KF6::CoreAddons` | `KAboutData`, which the Help menu of XmlGui needs      |

The rule is: use plain Qt, and a KDE framework only if KTextEditor loads it anyway **and**
Qt has no equivalent. This keeps KScope2 easy to package, as the other four frameworks add
nothing to what the editor brings in. `QSettings` is not an alternative to KConfig. It
reads the list entries of project files wrongly (`a\,b.c` becomes `ab.c`). When it saves a
project, it moves `Version` into a group `[General]`, so that KScope2 refuses the project,
and drops the quotes in values such as `make CFLAGS="-O2 -g"`.

Message boxes, file dialogs, processes, tabs and icons therefore use Qt classes
(`QMessageBox`, `QFileDialog`, `QProcess`, `QTabWidget`, `QIcon::fromTheme()`), not their
KDE counterparts.

`KDECompilerSettings` and `KDECMakeSettings` of ECM are left out on purpose. They define
`QT_NO_KEYWORDS`, which does not allow the bare `signals`, `slots` and `emit` that the
KScope2 sources use.

KScope2 is developed and tested on Linux only. The make command and the external editor
need `/bin/sh`.

## Version number

The build takes the version from one place, `project()` in `CMakeLists.txt`. `ChangeLog`,
`NEWS`, the metainfo file, the catalogues and the files in `packaging/` name it, too. Do
not change it by hand: `tools/release/release.py create <version>` changes all of them
when it makes a release. The tests `i18n-catalog`, `appstream` and `release` check these
files. See [Making a release](releasing.md#making-a-release).

## Tests

The tests are Qt Tests and scripts in `tests/`. Those that show widgets run on Qt's
`offscreen` platform and need no display. They use temporary directories and leave
`~/.config` alone.

| Test             | Label       | What it checks                                                                                               |
|------------------|-------------|--------------------------------------------------------------------------------------------------------------|
| `tool-output`    | `tools`     | The installed cscope, ctags, dot and make give the output recorded in `tests/tooldata/`                      |
| `encoder`        | `unit`      | Quoted names in the input and output of dot                                                                  |
| `sessionfile`    | `unit`      | Names, reading, writing and deleting of saved query pages and call trees                                     |
| `frontends`      | `unit`      | Command lines and parsers of the [front-ends](front-ends.md#tests)                                           |
| `classquery`     | `unit`      | The [class data](front-ends.md#class-data): rules of names, queries, builds                                  |
| `project`        | `unit`      | [Project files](project.md#tests), also those written by KScope 1.6                                          |
| `dirscanner`     | `unit`      | The source tree scanner                                                                                      |
| `forms-format`   | `unit`      | The Designer forms are valid and their strings can be translated                                             |
| `formwidgets`    | `unit`      | `UrlRequester` and `HistoryCombo`                                                                            |
| `forms`          | `unit`      | The forms and the project, search, progress and Welcome dialogues                                            |
| `queryviews`     | `unit`      | Query views and pages, history, call trees, make errors                                                      |
| `querywidget`    | `unit`      | The query window: pages, captions, lock, closing, page menu                                                  |
| `lists`          | `unit`      | Search list, file list and tree, project files, tag list, symbol hints                                       |
| `callgraph`      | `unit`      | The graph view, its menus and the layout by dot                                                              |
| `calltree`       | `unit`      | The call tree window, saved call trees, graph preferences                                                    |
| `classtree`      | `unit`      | The class hierarchy window, saved class hierarchies                                                          |
| `editor`         | `unit`      | Editor pages and symbol completion on a real KTextEditor document                                            |
| `editortabs`     | `unit`      | Tabs, moving them, their menu, Window menu, bookmarks, closing, saving                                       |
| `theme`          | `unit`      | The colour theme of the editor and the colours made from it                                                  |
| `kscopeconfig`   | `unit`      | Settings, also those written by KScope 1.6                                                                   |
| `preferences`    | `unit`      | The preferences dialogue                                                                                     |
| `mainwindow`     | `unit`      | Menus, actions, shortcuts, window state, command line                                                        |
| `application`    | `unit`      | The whole program on the sample project, with the real tools                                                 |
| `i18n`           | `unit`      | The Chinese catalogue is used by code, forms and menus; the Russian one is found                             |
| `i18n-catalog`   | `packaging` | The template is current, the catalogues compile, desktop entry and metainfo are current                      |
| `i18n-tools`     | `packaging` | Translation tools: `init`, `stats`, desktop entry and metainfo                                               |
| `desktop-file`   | `packaging` | `desktop-file-validate` accepts the desktop entry                                                            |
| `appstream`      | `packaging` | `appstreamcli` accepts the metainfo file                                                                     |
| `handbook-links` | `packaging` | Links, anchors and pictures of the handbook                                                                  |
| `readme-links`   | `packaging` | Links and screenshots of `README.md`                                                                         |
| `names`          | `packaging` | No old name of the program in the messages, the handbook, the manual page, `README.md` and the desktop files |
| `release`        | `packaging` | `release.py check` and `notes`; the version is the same in all files, also in `packaging/`                   |
| `release-create` | `packaging` | `release.py create` and `ci-run`, in a temporary git repository with a fake `gh`; needs git                  |
| `man-page`       | `packaging` | The manual page has no errors and the options of the program                                                 |
| `install-layout` | `packaging` | Exactly the expected files are installed                                                                     |

A test is reported as skipped when a tool that it needs is missing. Run a group with
`ctest --test-dir build -L unit`, or one test with `-R '^editor$'`.

Test data:

| Directory                   | Contents                                                                        |
|-----------------------------|---------------------------------------------------------------------------------|
| `tests/tooldata/sample/`    | A small C project that the tools run on                                         |
| `tests/tooldata/classes/`   | One small source per language for the class data                                |
| `tests/tooldata/fixtures/`  | Recorded output of the tools for the sample and the classes                     |
| `tests/fixtures/`           | Project and settings files, saved pages, replacements for cscope, ctags and dot |
| `tests/fixtures/saved-1.6/` | A project saved by KScope 1.6.2; its query pages and call tree are not restored |
| `tests/fixtures/old-tools/` | Output of old make and ctags versions that the parsers still accept             |

After an update of cscope, ctags, dot or make, the test `tool-output` can fail because the
output changed. The class data needs Universal Ctags. Look at the difference, then run
`tests/tooldata/capture-fixtures.sh` to record the new output.

## Log messages

Every part of KScope2 has a `QLoggingCategory` named `kscope.<module>...`; each page of
this documentation lists those of its part. Debug messages are off by default; use
`qCDebug` for everything that a user does not need to see. The environment variable
`QT_LOGGING_RULES` turns them on:

```sh
QT_LOGGING_RULES="kscope.*.debug=true" QT_FORCE_STDERR_LOGGING=1 build/src/kscope2
```

To see only one part, name its category, such as `kscope.frontend.debug=true`. Separate
several rules with semicolons.

`QT_FORCE_STDERR_LOGGING` is needed when standard error is not a terminal, as Qt may write
to the system journal instead.
