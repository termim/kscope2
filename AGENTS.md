# AGENTS.md

> Structural map of the project for AI agents and new developers. Keep it factual and
> update it when the project layout changes significantly.

## Project Overview

KScope is a source-browsing and editing environment built on Cscope, Ctags and Graphviz.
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
kscope/
├── src/                  # All application sources (flat): *.cpp/*.h, Designer *.ui,
│                         #   kscopeui.rc (XMLGUI), kscope.qrc, icons, desktop entry,
│                         #   metainfo, kscope_config
├── doc/en/               # Markdown user handbook with screenshots
├── docs/                 # Developer documentation (one page per part)
├── tests/                # Qt Tests (tst_*.cpp) and check scripts (check-*)
│   ├── fixtures/         # Project and settings files, saved pages, fake tools
│   └── tooldata/         # Sample C project and recorded tool output
├── tools/i18n/           # Message extraction (messages.sh, extract_ui_rc.py)
├── po/                   # gettext catalogues (kscope.pot, zh_CN/kscope.po)
├── templates/            # File header templates (cpp, h) for new sources
├── libgraph/             # Empty placeholder directory
├── CMakeLists.txt        # Top-level CMake + ECM build
├── config.h.cmake        # Template for the generated config.h (VERSION)
├── README, INSTALL, NEWS # Overview, build commands, release summary
├── Doxyfile              # Doxygen configuration
├── ChangeLog, TODO       # Release history and open feature ideas
└── .ai-factory/          # AI Factory context (config, description, rules, architecture)
```

## Key Entry Points

| File                       | Purpose                                                                     |
|----------------------------|-----------------------------------------------------------------------------|
| src/main.cpp               | Application entry: KAboutData, QCommandLineParser, KScope                   |
| src/kscope.h/.cpp          | Main window (`KXmlGuiWindow`, `QDockWidget`s), connects all parts           |
| src/kscopeactions.h/.cpp   | Menu and toolbar `QAction`s in the XMLGUI action collection                 |
| src/kscopepixmaps.h/.cpp   | Embedded pictures (`kscope.qrc`) and theme icons                            |
| src/querywidget.h/.cpp     | Query window: query pages on tabs, page menu, lock and close                |
| src/frontend.h/.cpp        | `QProcess`-based base class of the tool front-ends                          |
| src/cscopefrontend.h/.cpp  | Cscope process control, queries and output parsing                          |
| src/datafiles.h/.cpp       | Finds the `kscope_config` script and the handbook                           |
| src/sessionfile.h/.cpp     | Names, reading, writing, deleting of saved pages and call trees             |
| src/projectmanager.h/.cpp  | Project create/open/close                                                   |
| src/project.h/.cpp         | Reads and writes `cscope.proj`                                              |
| src/dirscanner.h/.cpp      | Source tree scanning on a `QThread`, progress via signals                   |
| src/updatedirdlg.h/.cpp    | Shows new and missing files of a directory (Update Directory)               |
| src/missingfilesdlg.h/.cpp | Shows missing and new files of the project, when it opens and after a build |
| src/cscopemsgdlg.h/.cpp    | Shows all other messages of Cscope                                          |
| src/kscopeconfig.h/.cpp    | Global configuration (`Config()` accessor)                                  |
| src/configutil.h           | `syncConfig()`: writes a KConfig file, for all KConfig versions             |
| src/preferencesdlg.h/.cpp  | Preferences dialogue with four pages                                        |
| src/urlrequester.h/.cpp    | Path field with a file dialogue button                                      |
| src/pathcompleter.h/.cpp   | Completion list of the path fields                                          |
| src/historycombo.h/.cpp    | Combo box with a history                                                    |
| src/listprefs.h            | List colours/font (`ListPrefs`), sorting and column helpers                 |
| src/graphwidget.h/.cpp     | Call-graph view on `QGraphicsView`, layout by dot                           |
| src/editortabs.h/.cpp      | Editor tab widget, Window menu, bookmarks                                   |
| src/editorpage.h/.cpp      | One KTextEditor document + view with its tag list                           |
| src/imagepage.h/.cpp       | One image, read only, in an editor tab                                      |
| src/handbookdlg.h/.cpp     | Handbook viewer for Help > KScope Handbook                                  |
| src/imageviewerdlg.h/.cpp  | Asks which program should open images                                       |
| src/loaderrordlg.h/.cpp    | Lists saved pages that cannot be loaded and deletes their files             |
| src/imagefile.h/.cpp       | Tells whether a file is an image, is text or can be shown                   |
| src/CMakeLists.txt         | Module source lists, `kscope_core`, `kscope`, install rules                 |
| tests/CMakeLists.txt       | Registration of all tests                                                   |

## Documentation

| Document                   | Path                  | Description                                   |
|----------------------------|-----------------------|-----------------------------------------------|
| README                     | README                | What KScope is, requirements, build, homepage |
| INSTALL                    | INSTALL               | Configure, build, test and install commands   |
| Index                      | docs/README.md        | Index of the developer documentation          |
| Building and testing       | docs/building.md      | Build, options, dependencies, tests           |
| File formats and tools     | docs/formats.md       | Files, tool command lines and output          |
| Tool front-ends            | docs/front-ends.md    | Running and parsing the tools                 |
| Projects and scanning      | docs/project.md       | Project classes, source tree scanner          |
| Forms and dialogs          | docs/forms.md         | Designer forms, dialog pattern, fields        |
| Lists and query pages      | docs/item-views.md    | Query views, file and tag lists               |
| Call trees and graphs      | docs/call-graph.md    | Graph view, saved call trees                  |
| Editor                     | docs/editor.md        | KTextEditor, tabs, completion, bookmarks      |
| Configuration              | docs/configuration.md | Settings, their flow, preferences             |
| Main window                | docs/main-window.md   | Window, actions, saved state, start-up        |
| Translations and packaging | docs/packaging.md     | Catalogues, handbook, installed files         |
| ChangeLog                  | ChangeLog             | Release notes                                 |
| TODO                       | TODO                  | Planned features list                         |
| Handbook                   | doc/en/index.md       | Markdown user manual                          |

## AI Context Files

| File                        | Purpose                                    |
|-----------------------------|--------------------------------------------|
| AGENTS.md                   | This file: project structure map           |
| .ai-factory/DESCRIPTION.md  | Project specification and stack            |
| .ai-factory/ARCHITECTURE.md | Logical modules, dependency rules          |
| .ai-factory/rules/base.md   | Detected coding conventions                |
| .ai-factory/config.yaml     | AI Factory settings (language, paths, git) |

## Agent Rules

- Never combine shell commands with `&&`, `||`, or `;`; run each command separately.
  - Wrong: `git checkout master && git pull`
  - Right: first `git checkout master`, then `git pull origin master`
- Use the installed `qt-cpp-review` skill for reviews of the C++ code.
