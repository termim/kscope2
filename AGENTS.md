# AGENTS.md

> Structural map of the project for AI agents and new developers. Keep it factual and
> update it when the project layout changes significantly.

## Project Overview

KScope2 is a source-browsing and editing environment built on Cscope, Ctags and Graphviz.
It uses Qt 6 and a few KDE Frameworks 6 libraries. Version 1.6.2, for Qt 3 and KDE 3, is
kept in the git tag `v1.6.2`; its projects and settings must stay readable.

## Tech Stack

- **Programming language:** C++17 (older parts in C++98 style)
- **Framework:** Qt 6 + KF6 (TextEditor, Config, I18n, XmlGui, CoreAddons)
- **Build system:** CMake + ECM; moc (see `docs/building.md`)
- **Database:** none
- **External tools at runtime:** cscope, ctags, dot (Graphviz), make

## Project Structure

```
kscope2/
├── src/                  # Application sources, one directory per module; includes
│   │                     #   name the module ("query/queryview.h")
│   ├── app/              # Main window, actions, pictures, shared widgets, dialogues
│   ├── config/           # Global settings (kscope2rc) and the preferences dialogue
│   ├── frontends/        # QProcess front-ends of cscope, ctags, dot, make, their checks;
│   │                     #   class data from ctags; data files
│   ├── project/          # Projects, file lists, source tree scanning, their dialogues
│   ├── query/            # Query views, pages and window; cscope messages
│   ├── calltree/         # Call trees, call graphs and class hierarchies
│   ├── editor/           # KTextEditor pages and tabs, tag list, completion, bookmarks
│   ├── make/             # Make dialogue and its find bar
│   ├── images/           # Embedded pictures and the application icon (*.svg)
│   ├── CMakeLists.txt    # Module source lists, kscope_core, kscope2, install rules
│   ├── main.cpp          # Program entry
│   └── kscope.qrc, kscopeui.rc, desktop entry, metainfo
├── doc/en/               # Markdown user handbook with screenshots
├── doc/man/              # Manual page kscope2(1)
├── docs/                 # Developer documentation (one page per part)
├── tests/                # Qt Tests (tst_*.cpp) and check scripts (check-*), such
│   │                     #   as check-names.py for the name of the program
│   ├── fixtures/         # Project and settings files, saved pages, fake tools
│   └── tooldata/         # Sample C project, sources with classes, recorded output
├── tools/
│   ├── i18n/             # Message extraction (messages.sh, extract_ui_rc.py,
│   │                     #   desktop_i18n.py)
│   ├── ci/               # Scripts of the CI: build, test, package, check the package
│   └── release/          # release.py: makes a release, checks it, prints its notes
├── packaging/            # Packaging files of the distributions: fedora/, opensuse/,
│                         #   rosa/ (specs), debian/ (also for Ubuntu)
├── .github/workflows/    # CI and release on GitHub
├── po/                   # gettext catalogues (kscope2.pot, zh_CN, ru)
├── templates/            # File header templates (cpp, h) for new sources
├── libgraph/             # Empty placeholder directory
├── CMakeLists.txt        # Top-level CMake + ECM build
├── config.h.cmake        # Template for the generated config.h (VERSION)
├── README.md             # Overview with screenshots, requirements, build, homepage
├── INSTALL, NEWS         # Build commands, release summary
├── Doxyfile              # Doxygen configuration
├── ChangeLog, TODO       # Release history and open feature ideas
└── .ai-factory/          # AI Factory context (config, description, rules, architecture)
```

## Key Entry Points

| File                               | Purpose                                                                     |
|------------------------------------|-----------------------------------------------------------------------------|
| src/main.cpp                       | Application entry: KAboutData, QCommandLineParser, KScope                   |
| src/app/kscope.h/.cpp              | Main window (`KXmlGuiWindow`, `QDockWidget`s), connects all parts           |
| src/app/kscopeactions.h/.cpp       | Menu and toolbar `QAction`s in the XMLGUI action collection                 |
| src/app/kscopepixmaps.h/.cpp       | Embedded pictures (`kscope.qrc`, SVG) and theme icons                       |
| src/app/apptheme.h/.cpp            | Colours of all windows from the editor theme: palette, KDE colour scheme    |
| src/query/querywidget.h/.cpp       | Query window: query pages on tabs, page menu, lock and close                |
| src/query/queryfilter.h            | One filter of a query view                                                  |
| src/query/filterbutton.h/.cpp      | Filter button on the tabs of the query and Make windows                     |
| src/query/searchresultsdlg.h/.cpp  | Filter dialogue of the query views                                          |
| src/make/makedlg.h/.cpp            | Make window: output with a find bar, errors with a filter                   |
| src/make/findbar.h/.cpp            | Finds text in the output of make                                            |
| src/frontends/frontend.h/.cpp      | `QProcess`-based base class of the tool front-ends                          |
| src/frontends/basetool.h/.cpp      | Base of cscope, ctags, dot: checks of the programs, availability            |
| src/frontends/cscopetool.h/.cpp    | Cscope process control, queries and output parsing                          |
| src/frontends/classindex.h/.cpp    | Builds the class data `cscope.tags` with Universal Ctags                    |
| src/frontends/classquery.h/.cpp    | Finds members, owners, parents and children of classes, on a `QThread`      |
| src/frontends/datafiles.h/.cpp     | Finds the handbook                                                          |
| src/frontends/sessionfile.h/.cpp   | Names, reading, writing, deleting of saved pages and call trees             |
| src/project/projectmanager.h/.cpp  | Project create/open/close                                                   |
| src/project/project.h/.cpp         | Reads and writes `cscope.proj`                                              |
| src/project/dirscanner.h/.cpp      | Source tree scanning on a `QThread`, progress via signals                   |
| src/project/updatedirdlg.h/.cpp    | Shows new and missing files of a directory (Update Directory)               |
| src/project/missingfilesdlg.h/.cpp | Shows missing and new files of the project, when it opens and after a build |
| src/query/cscopemsgdlg.h/.cpp      | Shows all other messages of Cscope                                          |
| src/config/kscopeconfig.h/.cpp     | Global configuration (`Config()` accessor)                                  |
| src/config/configutil.h            | `syncConfig()`: writes a KConfig file, for all KConfig versions             |
| src/config/preferencesdlg.h/.cpp   | Preferences dialogue with three pages                                       |
| src/app/urlrequester.h/.cpp        | Path field with a file dialogue button                                      |
| src/app/pathcompleter.h/.cpp       | Completion list of the path fields                                          |
| src/app/historycombo.h/.cpp        | Combo box with a history                                                    |
| src/app/listprefs.h                | List colours/font (`ListPrefs`), sorting and column helpers                 |
| src/calltree/graphwidget.h/.cpp    | Call-graph view on `QGraphicsView`, layout by dot                           |
| src/calltree/classtreedlg.h/.cpp   | Window with the children and parents of a class                             |
| src/calltree/savedtreedlg.h/.cpp   | Base of the call tree and class hierarchy windows: their saved file         |
| src/editor/editortabs.h/.cpp       | Editor tab widget, Window menu, bookmarks                                   |
| src/editor/editorpage.h/.cpp       | One KTextEditor document + view with its tag list                           |
| src/editor/editortheme.h/.cpp      | Reads the colour theme of KTextEditor, tells when it changes                |
| src/editor/imagepage.h/.cpp        | One image, read only, in an editor tab                                      |
| src/editor/markdownpreview.h/.cpp  | Preview of a Markdown file beside its text                                  |
| src/app/handbookdlg.h/.cpp         | Handbook viewer for Help > KScope2 Handbook                                 |
| src/app/imageviewerdlg.h/.cpp      | Asks which program should open images                                       |
| src/app/loaderrordlg.h/.cpp        | Lists saved pages that cannot be loaded and deletes their files             |
| src/project/imagefile.h/.cpp       | Tells whether a file is an image, is text or can be shown                   |
| src/CMakeLists.txt                 | Module source lists, `kscope_core`, `kscope2`, install rules                |
| packaging/*/kscope2.spec           | rpm packages for Fedora, openSUSE Leap and ROSA                             |
| packaging/debian/                  | deb packages for Debian and Ubuntu                                          |
| tools/ci/build.sh                  | Builds a package from `packaging/`, runs its tests and the linter           |
| tools/ci/run-local.sh              | Runs the CI in Docker                                                       |
| tools/release/release.py           | Makes a release; checks its version, prints its notes, finds its CI run     |
| tests/CMakeLists.txt               | Registration of all tests                                                   |

## Documentation

| Document                   | Path                  | Description                                     |
|----------------------------|-----------------------|-------------------------------------------------|
| README                     | README.md             | What KScope2 is, screenshots, build, homepage   |
| INSTALL                    | INSTALL               | Configure, build, test and install commands     |
| Index                      | docs/README.md        | Index of the developer documentation            |
| Building and testing       | docs/building.md      | Build, options, dependencies, tests             |
| File formats and tools     | docs/formats.md       | Files, tool command lines and output            |
| Tool front-ends            | docs/front-ends.md    | Checking, running and parsing the tools         |
| Projects and scanning      | docs/project.md       | Project classes, source tree scanner            |
| Forms and dialogs          | docs/forms.md         | Designer forms, dialog pattern, fields          |
| Lists and query pages      | docs/item-views.md    | Query views, file and tag lists                 |
| Call trees and graphs      | docs/call-graph.md    | Graph view, saved call trees                    |
| Editor                     | docs/editor.md        | KTextEditor, tabs, completion, bookmarks        |
| Configuration              | docs/configuration.md | Settings, their flow, preferences               |
| Main window                | docs/main-window.md   | Window, actions, saved state, start-up          |
| Translations and packaging | docs/packaging.md     | Catalogues, installed files, packages, CI       |
| Translations               | docs/translations.md  | Adding and updating languages                   |
| Releases                   | docs/releasing.md     | Release notes, making a release with release.py |
| ChangeLog                  | ChangeLog             | Release notes                                   |
| TODO                       | TODO                  | Planned features list                           |
| Handbook                   | doc/en/index.md       | Markdown user manual                            |

## AI Context Files

| File                        | Purpose                                    |
|-----------------------------|--------------------------------------------|
| AGENTS.md                   | This file: project structure map           |
| .ai-factory/DESCRIPTION.md  | Project specification and stack            |
| .ai-factory/ARCHITECTURE.md | Module directories, dependency rules       |
| .ai-factory/rules/base.md   | Detected coding conventions                |
| .ai-factory/config.yaml     | AI Factory settings (language, paths, git) |

## Agent Rules

- Never combine shell commands with `&&`, `||`, or `;`; run each command separately.
  - Wrong: `git checkout master && git pull`
  - Right: first `git checkout master`, then `git pull origin master`
- Use the installed `qt-cpp-review` skill for reviews of the C++ code.
