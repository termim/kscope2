# AGENTS.md

> Structural map of the project for AI agents and new developers. Keep it factual and
> update it when the project layout changes significantly.

## Project Overview

KScope is a source-browsing and editing environment built on Cscope, Ctags and Graphviz.
Version 2.0.0 is the port of KScope 1.6.2 from Qt 3 / KDE 3 / autotools to Qt 6 and a few
KDE Frameworks 6 libraries. See `.ai-factory/DESCRIPTION.md` for details.

## Tech Stack

- **Programming language:** C++17 (older parts in C++98 style)
- **Framework:** Qt 6 + KF6 (TextEditor, Config, I18n, XmlGui, CoreAddons)
- **Build system:** CMake + ECM (autotools removed; original build in tag `v1.6.2`);
  flex/bison; moc. The `kscope` target builds and starts (see `docs/port/building.md`)
- **Database:** none
- **External tools at runtime:** cscope, ctags, dot (Graphviz), make

## Project Structure

```
kscope-1.6.2/
├── src/                 # All application sources (flat): *.cpp/*.h, Designer *.ui,
│                        #   flex/bison parser for saved call-tree files (dotscan.lpp,
│                        #   dotparse.ypp), icons,
│                        #   kscopeui.rc (XMLGUI), kscope.qrc (embedded rc file and
│                        #   pictures), net.sourceforge.kscope.desktop and
│                        #   .metainfo.xml, kscope_config
├── doc/en/              # Markdown user handbook with screenshots (converted from
│                        #   DocBook; shown by Help > KScope Handbook)
├── docs/baseline/       # 1.6.2 behavior baseline: checklist, formats, reference build
├── docs/port/           # Qt 6 port decisions: ADR-0001 target stack, KDE API inventory
├── tests/port/          # Qt 3 core-API scanner (check-qt3-core.sh), form checks
│                        #   (check-forms.sh), Qt Tests of ported code (encoder,
│                        #   front-ends, project, scanner, form widgets, dialogs,
│                        #   query views, lists, call graph, call tree dialog,
│                        #   editor pages and tabs, configuration, preferences,
│                        #   query widget, main window, translations; tst_parity:
│                        #   checklist items with the real tools),
│                        #   packaging/handbook/install/parity checks,
│                        #   fixtures/ (incl. fake-cscope.sh, fake-dot.sh,
│                        #   fake-ctags.sh, fixtures/editor/: completion output,
│                        #   fixtures/project/: KDE 3 cscope.proj cases and dumps,
│                        #   fixtures/kscoperc/: KDE 3 kscoperc cases and dumps,
│                        #   fixtures/calltree/: saved call-tree example),
│                        #   kde3/ (KDE 3 KConfig helper scripts)
├── tests/baseline/      # Sample C project, tool-output fixtures (current + 2008 tools),
│                        #   capture-fixtures.sh / check-fixtures.sh
├── tools/i18n/          # Message extraction (messages.sh, extract_ui_rc.py)
├── tools/handbook/      # One-shot DocBook → Markdown converter (docbook2md.py)
├── tools/forms/         # Qt 3 → Qt 6 Designer form conversion (uic3 in the
│                        #   reference image + fixup-forms.py)
├── tools/reference/     # Debian lenny container that builds and runs original 1.6.2
├── tools/stack-probe/   # Throwaway Qt 6 + KTextEditor probe (evidence for ADR-0001)
├── po/                  # gettext catalogues (kscope.pot, zh_CN/kscope.po)
├── templates/           # File header templates (cpp, h) for new sources
├── libgraph/            # Empty placeholder directory
├── CMakeLists.txt       # Top-level CMake + ECM build (Qt 6, KF6 allow-list, CTest)
├── config.h.cmake       # Template for the generated config.h (VERSION)
├── README, INSTALL, NEWS # Overview, build commands, release summary
├── Doxyfile             # Doxygen configuration
├── ChangeLog, TODO      # Release history and open feature ideas
└── .ai-factory/         # AI Factory context (config, description, rules, architecture)
```

## Key Entry Points

| File                      | Purpose                                                               |
|---------------------------|-----------------------------------------------------------------------|
| src/main.cpp              | Application entry: KAboutData, QCommandLineParser, KScope             |
| src/kscope.h/.cpp         | Main window (`KXmlGuiWindow`, `QDockWidget`s), wires managers/widgets |
| src/kscopeactions.h/.cpp  | Menu and toolbar `QAction`s in the XMLGUI action collection           |
| src/kscopepixmaps.h/.cpp  | Embedded pictures (`kscope.qrc`) and theme icons                      |
| src/querywidget.h/.cpp    | Query window: query pages on tabs, page menu, lock and close          |
| src/frontend.h/.cpp       | `QProcess`-based base class for external-tool front-ends              |
| src/cscopefrontend.h/.cpp | Cscope process control, queries and output parsing                    |
| src/cscopeprogress.h/.cpp | Query progress bar and "please wait" label (UI side)                  |
| src/projectmanager.h/.cpp | Project create/open/close                                             |
| src/project.h/.cpp        | `cscope.proj` read/write with KF6 KConfig (KDE 3 value rules)         |
| src/dirscanner.h/.cpp     | Source tree scanning on a `QThread`, progress via signals             |
| src/kscopeconfig.h/.cpp   | Global configuration on KF6 KConfig (`Config()` accessor)             |
| src/kde3config.h/.cpp     | KDE 3 KConfig value rules for `cscope.proj` and `kscoperc`            |
| src/preferencesdlg.h/.cpp | Preferences dialogue (`QDialog`) with four pages                      |
| src/urlrequester.h/.cpp   | Qt-only replacement for KURLRequester in the forms                    |
| src/historycombo.h/.cpp   | Qt-only replacement for KHistoryCombo in the forms                    |
| src/listprefs.h           | List colours/font (`ListPrefs`), sort-on-header-click helper          |
| src/graphwidget.h/.cpp    | Call-graph view on `QGraphicsView`, layout by dot                     |
| src/editortabs.h/.cpp     | Editor tab widget, Window menu, bookmarks                             |
| src/editorpage.h/.cpp     | One KTextEditor document + view with its tag list                     |
| src/handbookdlg.h/.cpp    | Handbook viewer for Help > KScope Handbook (Markdown pages)           |
| CMakeLists.txt            | Top-level build: ECM, Qt 6/KF6 packages, options, CTest               |
| src/CMakeLists.txt        | Module source lists, flex/bison, moc, `kscope` target, install        |
| tests/CMakeLists.txt      | CTest tests: baseline fixtures, stack probe, port tests               |
| tests/port/               | Qt 3 core-API scanner and Qt Tests of ported code                     |
| tests/port/kde3/          | KDE 3 project/kscoperc helpers, fixture generators, round trips       |

## Documentation

| Document           | Path                               | Description                                        |
|--------------------|------------------------------------|----------------------------------------------------|
| README             | README                             | What KScope is, requirements, build, homepage      |
| Baseline index     | docs/baseline/README.md            | Index of the 1.6.2 behavior baseline               |
| Behavior checklist | docs/baseline/checklist.md         | 134 BL-NNN behavior checks for parity              |
| Formats            | docs/baseline/formats.md           | File formats and external-tool contracts           |
| Reference build    | docs/baseline/reference-build.md   | Running original 1.6.2 in a container              |
| Port index         | docs/port/README.md                | Index of Qt 6 port decisions                       |
| ADR-0001           | docs/port/adr-0001-target-stack.md | Target stack: Qt 6 + minimal KF6                   |
| KDE API inventory  | docs/port/kde-api-inventory.md     | KDE 3 APIs and Qt 6/KF6 replacements               |
| Stack probe        | tools/stack-probe/README.md        | Probe usage; results in RESULTS.md                 |
| Building           | docs/port/building.md              | CMake build, tests, current port state             |
| Qt 3 core types    | docs/port/qt3-core-types.md        | Qt 3 → Qt 6 core-type mapping and rules            |
| Tool backends      | docs/port/backends.md              | QProcess front-ends, injection, behavior changes   |
| Project & scanning | docs/port/project-scanning.md      | Project files vs KDE 3, scanner signals            |
| Designer forms     | docs/port/designer-forms.md        | Form conversion, widgets, Ui:: dialogs             |
| Item views         | docs/port/item-views.md            | Qt 6 item views, settings, behaviour changes       |
| Call graph         | docs/port/call-graph.md            | QGraphicsView call graph, settings, changes        |
| Editor             | docs/port/editor.md                | KTextEditor 6 editor, tabs, completion             |
| Configuration      | docs/port/configuration.md         | kscoperc on KF6 KConfig, preferences dialogue      |
| Main window        | docs/port/main-window.md           | KXmlGuiWindow, actions, window state, start-up     |
| i18n & packaging   | docs/port/i18n-packaging.md        | Catalogues, Markdown handbook, desktop, AppStream  |
| Parity results     | docs/port/parity-results.md        | How each checklist item was verified, with results |
| INSTALL            | INSTALL                            | Configure, build, test and install commands        |
| ChangeLog          | ChangeLog                          | Release notes up to 2.0.0                          |
| TODO               | TODO                               | Planned features list                              |
| Handbook           | doc/en/index.md                    | Markdown user manual                               |

## AI Context Files

| File                        | Purpose                                             |
|-----------------------------|-----------------------------------------------------|
| AGENTS.md                   | This file: project structure map                    |
| .ai-factory/DESCRIPTION.md  | Project specification, stack and porting hotspots   |
| .ai-factory/ARCHITECTURE.md | Logical modules, dependency rules, porting guidance |
| .ai-factory/rules/base.md   | Detected coding conventions                         |
| .ai-factory/config.yaml     | AI Factory settings (language, paths, git)          |

## Agent Rules

- Never combine shell commands with `&&`, `||`, or `;`; run each command separately.
  - Wrong: `git checkout master && git pull`
  - Right: first `git checkout master`, then `git pull origin master`
- The installed `qt-cpp-review` skill targets Qt 6 idioms: apply it to ported code, and
  treat its findings on unported Qt 3 code as porting guidance, not as bugs.
