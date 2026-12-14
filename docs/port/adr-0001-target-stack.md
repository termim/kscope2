# ADR-0001: Target stack for the Qt 6 port

| Field     | Value                                                                                                |
|-----------|------------------------------------------------------------------------------------------------------|
| Status    | Accepted                                                                                             |
| Date      | 2026-12-12                                                                                           |
| Milestone | "Target stack decision" (`.ai-factory/ROADMAP.md`)                                                   |
| Evidence  | [KDE API inventory](kde-api-inventory.md), [stack probe results](../../tools/stack-probe/RESULTS.md) |

## Context

KScope 1.6.2 is a Qt 3.3 / KDE 3 application. Its KDE 3 API usage is catalogued in the
[inventory](kde-api-inventory.md). The port needs one target stack that every later
roadmap milestone builds on: CMake, backends, forms, views, editor, main window,
configuration, i18n and packaging.

### Constraints (as given)

1. "Keep the Kate editor" — The embedded KTextEditor (Kate) editing experience must be
   kept; this effectively requires KF6.
2. "Minimize KDE deps" — Prefer plain Qt 6 where practical, for easier non-KDE and
   non-Linux packaging.
3. "Non-Linux builds" — The port should also build on macOS/Windows.

Constraints 1 and 2 pull in opposite directions. KTextEditor only exists as part of KDE
Frameworks, so constraint 2 is read as: **no direct KF6 dependency beyond what
KTextEditor already brings in, and each direct one must be justified**.

### Evidence

- **KTextEditor brings in most of KF6 anyway.** Its CMake dependency closure is 25
  frameworks (inventory). A probe that links only `Qt6::Widgets`, `KF6::TextEditor` and
  `KF6::ConfigCore` loads **32 KF6 and 13 Qt 6 shared libraries** at run time,
  including Config, XmlGui, I18n, KIO, WidgetsAddons, Completion and IconThemes
  (RESULTS.md, "Libraries"). Using one of these directly therefore adds no package or
  runtime dependency.
- **The editor works.** The probe opens a baseline sample file in a KTextEditor 6.33 view,
  moves the cursor and sets a bookmark through `Document::addMark()` (RESULTS.md,
  "Self-test"). KDE 3's separate `MarkInterface`, `SelectionInterface` and similar now
  live in `Document`/`View`.
- **QSettings cannot read 1.6.2 project files correctly.** On a 1.6.2-format
  `cscope.proj`, QSettings turned the KConfig list entry `a\,b.c` into `ab.c`; KF6
  KConfig read every value correctly (RESULTS.md, "KConfig vs QSettings").
- **Translations are gettext.** `po/kscope.pot` and `po/zh_CN.po` exist, and 28 source
  files use `i18n`/`I18N_NOOP` (165 uses). KI18n reads `.po` directly; Qt's `tr()` uses
  `.ts`/`.qm` and would need conversion.
- **Three APIs have no plain-Qt equivalent:** XMLGUI (`kscopeui.rc`), the shortcuts
  editor (`KKeyDialog` → `KShortcutsDialog`) and gettext i18n. All three are in the set
  KTextEditor already loads.
- **Build system:** `find_package(KF6 ... COMPONENTS)` needs ECM's find modules, and ECM's
  `KDECompilerSettings` defines `QT_NO_KEYWORDS`, which breaks KScope's bare
  `signals`/`slots`/`emit` (RESULTS.md, "Build-system findings").

## Options

### A: Qt 6 + KF6, idiomatic

Replace every KDE 3 API with its KF6 successor wherever one exists (`KProcess`,
`KMessageBox`, `KUrlRequester`, `KPageDialog`, `KColorButton`, ...).

- Closest to the 1.6.2 code, so mechanical porting is simplest.
- Many direct KF6 dependencies (KIO widgets, WidgetsAddons, ConfigWidgets, ...) for
  things Qt does equally well. Conflicts with constraint 2.

### B: Qt 6 + minimal KF6 (chosen)

KTextEditor is mandatory. Use a KF6 framework directly only when it is already in
KTextEditor's closure **and** it either preserves 1.6.2 compatibility or replaces
something Qt does not offer. Use plain Qt everywhere else.

- Satisfies constraints 1 and 2 together: no new package dependencies, and a small
  allow-list of direct ones.
- Keeps `cscope.proj`/`kscoperc` and the `po/` catalogs readable.
- Somewhat more porting work than A, because simple KDE widgets are replaced by Qt
  widgets rather than their KF6 successors.

### C: Plain Qt 6 with a non-Kate editor

For example QScintilla or a custom `QPlainTextEdit` editor.

- Violates constraint 1 ("Keep the Kate editor"); rejected.
- It would also need a new reader for KConfig files, a new menu/shortcut system and a
  `.po` → `.ts` conversion, and would lose Kate's highlighting and editing features.

## Decision

**Option B: Qt 6 + a minimal, explicit set of KF6 frameworks.**

### Direct KF6 dependencies (allow-list)

| Framework                                                  | Used for                                                                | Justification                              |
|------------------------------------------------------------|-------------------------------------------------------------------------|--------------------------------------------|
| `KF6::TextEditor`                                          | Embedded editor: documents, views, marks, completion                    | Constraint 1                               |
| `KF6::ConfigCore` (+ `ConfigGui` if colours/fonts need it) | `cscope.proj`, `kscoperc`                                               | Only correct reader of 1.6.2 files (probe) |
| `KF6::I18n`                                                | `i18n()`, `kli18n()`, existing `po/` catalogs                           | Keeps gettext catalogs; no conversion      |
| `KF6::XmlGui`                                              | `KXmlGuiWindow`, `kscopeui.rc`, `KShortcutsDialog`, `KActionCollection` | No Qt equivalent; `kscopeui.rc` reused     |
| `KF6::CoreAddons`                                          | `KAboutData` (required by XmlGui's help menu)                           | Required by XmlGui integration             |

Any other direct KF6 dependency needs a new ADR or an amendment to this one.

### Per-API choices

| Area                          | KDE 3 today                                  | Target                                                                               | Why                                         |
|-------------------------------|----------------------------------------------|--------------------------------------------------------------------------------------|---------------------------------------------|
| Editor                        | Kate 2 / KTextEditor 2                       | KTextEditor 6                                                                        | Constraint 1                                |
| Project and global settings   | `KConfig`                                    | KF6 `KConfig`/`KConfigGroup`                                                         | QSettings misreads `\,` in lists (probe)    |
| i18n                          | `i18n`, `I18N_NOOP`, gettext `po/`           | KI18n (`i18n`, `kli18n`), `ki18n_install(po)`                                        | Keeps `po/`; already loaded                 |
| Menus, toolbars, shortcuts    | `KAction*`, XMLGUI, `KKeyDialog`             | KXmlGui: `KXmlGuiWindow`, `KActionCollection`, `KStandardAction`, `KShortcutsDialog` | No Qt equivalent                            |
| Main window and docking       | `KParts::DockMainWindow`, `KDockWidget`      | `KXmlGuiWindow` + `QDockWidget`                                                      | KDE 3 dock widgets have no KF6 successor    |
| Tabs                          | `KTabWidget`                                 | `QTabWidget`                                                                         | Removed from KF                             |
| External processes            | KDE 3 `KProcess`                             | `QProcess`                                                                           | KF6 `KProcess` adds little over `QProcess`  |
| Argument splitting            | `KShell::splitArgs`                          | `QProcess::splitCommand()`                                                           | Qt; check quoting against fixtures          |
| Message boxes                 | `KMessageBox`                                | `QMessageBox` (UI layer only)                                                        | Qt suffices; backends must not show dialogs |
| File dialogs, URL fields      | `KFileDialog`, `KURLRequester`               | `QFileDialog`, small `QLineEdit` + button widget                                     | Avoid a direct KIO dependency               |
| Line edits, combos, history   | `KLineEdit`, `KComboBox`, `KHistoryCombo`    | `QLineEdit`, `QComboBox` (+ `QCompleter`)                                            | Qt suffices                                 |
| Preferences dialog            | `KDialogBase`                                | `QDialog` with a page list, or `KPageDialog` only if it gets ConfigWidgets for free  | Prefer Qt                                   |
| Font and colour pickers       | `KFontDialog`, `KColorButton`, ...           | `QFontDialog`, `QColorDialog` + `QPushButton`                                        | Qt suffices                                 |
| Progress, text browser, input | `KProgress*`, `KTextBrowser`, `KInputDialog` | `QProgressBar`/`QProgressDialog`, `QTextBrowser`, `QInputDialog`                     | Removed from KF                             |
| Icons                         | `KIconLoader`, `src/*.png`                   | Qt resources + `QIcon::fromTheme()`                                                  | Avoid a direct IconThemes dependency        |
| Paths                         | `KStandardDirs`                              | `QStandardPaths`                                                                     | Removed from KF                             |
| Command line, about data      | `KCmdLineArgs`, `KAboutData`                 | `QCommandLineParser` + KF6 `KAboutData`                                              | `KAboutData` needed by XmlGui               |
| Drag and drop, URLs           | `KURLDrag`, `KURL`                           | `QMimeData::urls()`, `QUrl`                                                          | Removed from KF                             |
| Call graph canvas             | `QCanvas` (Qt 3)                             | `QGraphicsView`                                                                      | Qt only (unchanged by this ADR)             |

## Consequences per roadmap milestone

| Milestone                   | Consequence                                                                                                                                                                                                                                                                                                                                         |
|-----------------------------|-----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| CMake build                 | Use ECM: `find_package(ECM)`, `list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})`, `find_package(KF6 COMPONENTS TextEditor Config I18n XmlGui CoreAddons)`. Do **not** include `KDECompilerSettings` at first: it defines `QT_NO_KEYWORDS`. Renaming `signals`/`slots`/`emit` to `Q_SIGNALS`/`Q_SLOTS`/`Q_EMIT` can come later as a separate change |
| Qt core types port          | Plain Qt 6; not affected                                                                                                                                                                                                                                                                                                                            |
| Tool backends port          | `QProcess`; backends emit errors instead of calling `QMessageBox`; check `QProcess::splitCommand()` against the ctags command fixtures                                                                                                                                                                                                              |
| Project & scanning          | `cscope.proj` read and written with KF6 `KConfig`; verify against a real 1.6.2 file once the reference build has saved one                                                                                                                                                                                                                          |
| Designer forms port         | Replace KDE widgets in the 20 `.ui` files (`KURLRequester` ×7, `KHistoryCombo` ×2, `KTextBrowser` ×2, `KFileTreeView`) with Qt widgets                                                                                                                                                                                                              |
| Editor integration          | KTextEditor 6 API; marks, selection and cursor are on `Document`/`View`                                                                                                                                                                                                                                                                             |
| Main window & actions       | `KXmlGuiWindow` + `QDockWidget`; keep `kscopeui.rc` (bump its version)                                                                                                                                                                                                                                                                              |
| Configuration & preferences | KF6 `KConfig`; migrate `kscoperc` from the KDE 3 location (`~/.kde/share/config/`) to `~/.config/`                                                                                                                                                                                                                                                  |
| i18n, docs & packaging      | `ki18n_install(po)`. The DocBook handbook needs KDocTools, which is **not** in the loaded set: decide there between adding KDocTools and converting the handbook to another format. Decided: the handbook is converted to Markdown and shown by a built-in viewer; KDocTools is not added (see i18n-packaging.md)                                   |

## Non-Linux builds

What is known (external sources; **none of it was verified on the development host**):

- Kate, which uses KTextEditor, is distributed for Windows through the Microsoft Store
  and as nightly installers for macOS on ARM and Intel
  ([kate-editor.org/get-it](https://kate-editor.org/get-it/)).
- KDE's Craft tool builds KDE software, including Kate, on Windows and macOS
  ([develop.kde.org: Craft](https://develop.kde.org/docs/getting-started/building/craft/),
  [Kate on all platforms, 2024](https://planet.kde.org/christoph-cullmann-2024-04-14-kate-on-all-platforms-2024)).
- A KDE forum thread reports a period when Windows/macOS binaries were missing after an
  infrastructure migration
  ([discuss.kde.org](https://discuss.kde.org/t/kate-official-website-github-are-broken/11537)),
  so availability has not always been continuous.

Not verified: building KScope's chosen KF6 set with Craft on Windows or macOS, the
size of the resulting bundle, and the behaviour of the `sh`-based helpers
(`kscope_config`, `sh -c` for make) on Windows. The CMake build milestone should add a
Craft-based (or CI) build on at least one non-Linux platform to confirm this, and the
tool backends milestone must not depend on `/bin/sh` on Windows.

## Revisit triggers

Reopen this decision if:

- KTextEditor's dependency closure grows to require a service KScope cannot ship on
  macOS/Windows (for example a mandatory D-Bus daemon), or a non-Linux Craft build of
  the allow-list fails.
- A non-Kate editor component becomes acceptable (constraint 1 is relaxed).
- A real 1.6.2 `cscope.proj` shows KDE 3 list escaping that KF6 KConfig does not read
  correctly.
- Qt gains an XMLGUI-like facility or a gettext loader that would let I18n or XmlGui be
  dropped.
