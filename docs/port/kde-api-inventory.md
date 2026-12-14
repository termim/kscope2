# KDE 3 API inventory

Every KDE 3 API that KScope 1.6.2 uses, with its Qt 6 and KDE Frameworks 6 replacements.
Input for [ADR-0001](adr-0001-target-stack.md). Counts are from this source tree
(`src/`, 1.6.2).

## How this was produced

```sh
cd src
# Headers and the files that include them
grep -ho '#include <\(k[a-z]*\|kparts/[a-z]*\|kate/[a-z]*\|ktexteditor/[a-z]*\)\.h>' \
    *.cpp *.h *.ypp *.lpp | sort | uniq -c | sort -rn
# Whole-word uses of a class or function, e.g.
grep -ow 'KMessageBox' *.cpp *.h *.ypp *.lpp | wc -l
# KDE widgets embedded in Designer forms
grep -ho '<widget class="K[A-Za-z]*"' *.ui | sort | uniq -c
```

The run found 50 distinct KDE headers. Qt 3 classes such as `QCanvas` and `QListView`
are out of scope here; the per-milestone port plans cover them.

## Frameworks that KTextEditor already requires

Keeping the Kate editor (`KF6::TextEditor`) is a fixed requirement. Following the
`find_dependency()` calls in the installed CMake config files
(`/usr/lib64/cmake/KF6*/`, KF 6.33.0) from `KF6TextEditor`, these 25 frameworks are
pulled in by CMake:

```
Archive Bookmarks Codecs ColorScheme Completion Config ConfigWidgets CoreAddons Crash
DBusAddons GlobalAccel GuiAddons I18n IconThemes ItemViews JobWidgets KIO Parts
Service Solid SyntaxHighlighting TextEditor WidgetsAddons WindowSystem XmlGui
```

Direct requirements: `TextEditor` → `Parts`, `SyntaxHighlighting`;
`Parts` → `KIO`, `Service`, `XmlGui`. The rest come in through those. Which of them are
actually linked into the binary is measured by the stack probe
([`tools/stack-probe/RESULTS.md`](../../tools/stack-probe/RESULTS.md)).

In the table below, **Forced** means the KF6 replacement lives in this set, so using it
adds no new package dependency. It may still add a direct link dependency.

## Inventory

| KDE 3 API                                                                   | Uses | Files (main)                                                                   | Qt 6 replacement                                  | KF6 replacement                                                 | Forced | Owner milestone                   | Compatibility note                                                                                                                     |
|-----------------------------------------------------------------------------|------|--------------------------------------------------------------------------------|---------------------------------------------------|-----------------------------------------------------------------|--------|-----------------------------------|----------------------------------------------------------------------------------------------------------------------------------------|
| `i18n()`, `I18N_NOOP` (`klocale.h`)                                         | 165  | 30 files (`klocale.h`); 28 `.cpp` call `i18n`/`I18N_NOOP`                      | `tr()` + `.ts`/`.qm`                              | KI18n `i18n()`, `I18N_NOOP` → `kli18n`                          | yes    | i18n, docs & packaging            | `po/kscope.pot`, `po/zh_CN.po` are gettext; KI18n reads `.po` directly                                                                 |
| KTextEditor 2 interfaces (`ktexteditor/*`)                                  | 54   | `editorpage`, `editormanager`, `symbolcompletion`                              | none (Kate cannot be replaced)                    | KTextEditor 6 (`Document`, `View`, `CodeCompletionModel`)       | yes    | Editor integration                | Ported (Editor integration): `MarkInterface`, `SelectionInterface`, etc. merged into `Document`/`View`; see [editor.md](editor.md)     |
| Kate 2 (`kate/document.h`, `kate/view.h`)                                   | 16   | `editorpage`, `editormanager`, `editortabs`                                    | none                                              | KTextEditor 6                                                   | yes    | Editor integration                | Ported (Editor integration): kate-specific API is gone; only KTextEditor remains                                                       |
| `KMessageBox`                                                               | 42   | 13 files incl. `cscopefrontend`, `ctagsfrontend`, `project`                    | `QMessageBox`                                     | KWidgetsAddons `KMessageBox`                                    | yes    | Tool backends / dialogs           | Backends must stop calling it; item views and `graphwidget` use `QMessageBox`                                                          |
| `KProcess` (`kprocess.h`)                                                   | 20   | `frontend.h` (+ subclasses)                                                    | `QProcess`                                        | KCoreAddons `KProcess` (QProcess subclass)                      | yes    | Tool backends port                | KDE 3 `KProcess` signals/`Block` mode differ from both                                                                                 |
| `KToggleAction`, `KAction`, `KStdAction`, `KActionCollection` (`kaction.h`) | 25   | `kscopeactions`, `querywidget`                                                 | `QAction`                                         | KXmlGui `KToggleAction`, `KStandardAction`, `KActionCollection` | yes    | Main window & actions             | `kscopeui.rc` is an XMLGUI file                                                                                                        |
| `KXMLGUIFactory` (`kxmlguifactory.h`)                                       | 1    | `kscope`                                                                       | hand-built menus/toolbars                         | KXmlGui                                                         | yes    | Main window & actions             | `kscopeui.rc` needs a version bump for KF6                                                                                             |
| `KParts::DockMainWindow`, `KParts::Part`, `KParts::PartManager`             | 5    | `kscope.h`, `editormanager.h`                                                  | `QMainWindow`                                     | KXmlGui `KXmlGuiWindow`, KParts                                 | yes    | Main window & actions             | KDE 3 `DockMainWindow` has no KF6 equivalent; `KParts::PartManager` dropped, see [editor.md](editor.md)                                |
| `KDockWidget` (`kdockwidget.h`)                                             | 7    | `kscopeconfig.h`, `kscope.cpp`                                                 | `QDockWidget`                                     | none (Qt)                                                       | n/a    | Main window & actions             | Saved dock layout in `kscoperc` not portable; only `kscope.cpp` left (Configuration: `kscopeconfig.h` no longer includes it)           |
| `KConfig` (`kconfig.h`)                                                     | 9    | `kscopeconfig`, `project`, `projectbase.h`, `cscopefrontend`                   | `QSettings`                                       | KConfig `KConfig`/`KConfigGroup`                                | yes    | Configuration; Project & scanning | `cscope.proj` and `kscoperc` are KConfig files (formats.md §1, §3); both ported to KF6 KConfig with KDE 3 value rules (`kde3config.h`) |
| `KGlobalSettings`                                                           | 6    | `cscopefrontend`, `kscopeconfig`                                               | `QFontDatabase`, `QApplication::palette()`        | none (removed in KF5)                                           | n/a    | Configuration & preferences       | Default fonts/colours; `kscopeconfig` done (Configuration: `QFontDatabase::systemFont()`)                                              |
| `KFileDialog`                                                               | 8    | `calltreedlg`, `fileview`, `kscope`, `projectfilesdlg`                         | `QFileDialog`                                     | KIO `KFileWidget` (rarely needed)                               | yes    | Designer forms / dialogs          | Ported: `projectfilesdlg` (Item views), `calltreedlg` (`QFileDialog::getSaveFileName`, Call graph); `fileview` include dropped         |
| `KURLRequester` (5 includes + 7 in `.ui`)                                   | 7    | `makedlg`, `newprojectdlg`, `openprojectdlg`, `preferencesdlg`, `preffrontend` | `QLineEdit` + `QToolButton`                       | KIO `KUrlRequester`                                             | yes    | Designer forms port               | Replaced in forms by `UrlRequester` (Designer forms port)                                                                              |
| `KLineEdit`, `KComboBox`, `KHistoryCombo` (2 in `.ui`)                      | 2    | `kscope`, `newprojectdlg`, `makedlg`, `symboldlg`, ...                         | `QLineEdit`, `QComboBox`                          | KCompletion                                                     | yes    | Designer forms port               | Replaced in forms by `HistoryCombo` (Designer forms port)                                                                              |
| `KFileTreeView` (`fileview.h`, 1 in `.ui`)                                  | 2    | `fileview`                                                                     | `QTreeView` + `QFileSystemModel`                  | none (removed)                                                  | n/a    | Item views port                   | Done: `QFileSystemModel` + `FileTreeProxy` (Item views port)                                                                           |
| `KTabWidget`                                                                | 2    | `tabwidget.h`                                                                  | `QTabWidget`                                      | none (removed)                                                  | n/a    | Editor integration                | `TabWidget` on `QTabWidget`; `QueryWidget` adapts with Main window & actions                                                           |
| `KTextBrowser` (2 in `.ui`)                                                 | 2    | `makedlg`                                                                      | `QTextBrowser`                                    | none (removed)                                                  | n/a    | Designer forms port               | Replaced in forms by `QTextBrowser` (Designer forms port)                                                                              |
| `KDialogBase`                                                               | 3    | `preferencesdlg`                                                               | `QDialog` + `QDialogButtonBox`                    | KConfigWidgets `KPageDialog`                                    | yes    | Configuration & preferences       | Done (Configuration): `QDialog` + `QListWidget` + `QStackedWidget` + `QDialogButtonBox`                                                |
| `KProgress`, `KProgressDialog`                                              | 3    | `progressdlg.h`, `scanprogressdlg`                                             | `QProgressBar`, `QProgressDialog`                 | none                                                            | n/a    | Designer forms port               | Call graph port: `progressdlg` uses `QProgressDialog`                                                                                  |
| `KFontRequester`, `KFontDialog`                                             | 1    | `preferencesdlg`, `preffont`                                                   | `QFontDialog`                                     | KWidgetsAddons `KFontRequester`                                 | yes    | Configuration & preferences       | Done: `preffont` uses `QFontDialog` (Item views port), compiled since Configuration                                                    |
| `KColorButton`, `KColorDialog`                                              | 1    | `preferencesdlg`, `prefcolor`                                                  | `QColorDialog` + `QPushButton`                    | KWidgetsAddons `KColorButton`                                   | yes    | Configuration & preferences       | Done: `prefcolor` uses `QColorDialog` (Item views port), compiled since Configuration                                                  |
| `KKeyDialog`                                                                | 1    | `kscope`                                                                       | none built in                                     | KXmlGui `KShortcutsDialog`                                      | yes    | Main window & actions             | Shortcut configuration                                                                                                                 |
| `KInputDialog`                                                              | 0    | `kscope`                                                                       | `QInputDialog`                                    | none (removed)                                                  | n/a    | Main window & actions             |                                                                                                                                        |
| `KStatusBar`, `KMenuBar`                                                    | 2    | `kscope`                                                                       | `QStatusBar`, `QMenuBar`                          | none                                                            | n/a    | Main window & actions             |                                                                                                                                        |
| `KIconLoader`, `KGlobal`                                                    | 7    | `kscopepixmaps`, `preferencesdlg`                                              | `QIcon::fromTheme()`, Qt resources                | KIconThemes `KIconLoader`                                       | yes    | i18n, docs & packaging            | Icons in `src/*.png`; `preferencesdlg` uses `QIcon::fromTheme()` (Configuration); `kscopepixmaps` left                                 |
| `KStandardDirs`                                                             | 1    | `configfrontend`, `preffrontend`                                               | `QStandardPaths`                                  | none (removed)                                                  | n/a    | Tool backends port                | Locates `kscope_config`; `preffrontend` include removed (Configuration)                                                                |
| `KShell::splitArgs`                                                         | 1    | `ctagsfrontend`                                                                | `QProcess::splitCommand()`                        | KCoreAddons `KShell::splitArgs`                                 | yes    | Tool backends port                | Quoting rules of the per-project ctags command                                                                                         |
| `KURLDrag`                                                                  | 4    | `editortabs`, `kscope`                                                         | `QMimeData::urls()`                               | none (removed)                                                  | n/a    | Main window & actions             | Drag and drop of files; `editortabs` ported (Editor integration), `kscope` remains                                                     |
| `KLibLoader`                                                                | 0    | `editormanager.h`                                                              | `QPluginLoader`                                   | KPluginFactory                                                  | yes    | Editor integration                | Editor part loading; ported (Editor integration): `KTextEditor::Editor::instance()`                                                    |
| `KApplication`, `kapp`                                                      | 8    | `kscope.h`, `kscopeconfig`, ...                                                | `QApplication`, `qApp`                            | none (removed)                                                  | n/a    | Main window & actions             |                                                                                                                                        |
| `KCmdLineArgs`, `KAboutData`                                                | 8    | `main.cpp`, `kscope.h`                                                         | `QCommandLineParser`, `QCoreApplication` metadata | KCoreAddons `KAboutData`                                        | yes    | Main window & actions             |                                                                                                                                        |
| `KURL`                                                                      | 6    | `editormanager`, `editortabs`, `kscope`                                        | `QUrl`                                            | none                                                            | n/a    | Editor integration                | Ported in `editormanager`, `editortabs` (Editor integration); `kscope` remains                                                         |

"Uses" counts whole-word matches of the class or function names in `src/*.cpp`,
`*.h`, `*.ypp` and `*.lpp`, plus `.ui` widget elements where noted. A count of 0 means
the header is included but the class name is not used directly (for example, the
widget is created by `uic` from a `.ui` file, or the include is stale).

## Port status: Main window & actions

The "Main window & actions" milestone ported the last KDE 3 uses in `src/`
([main-window.md](main-window.md)). What each API became there:

| KDE 3 API                                | Port                                                                      |
|------------------------------------------|---------------------------------------------------------------------------|
| `KParts::DockMainWindow`, `KDockWidget`  | `KXmlGuiWindow` with two `QDockWidget`s (`QueryDock`, `FileViewDock`)     |
| `KAction`, `KToggleAction`, `KStdAction` | `QAction` in `KActionCollection`; `KStandardAction` for standard ones     |
| `KKeyDialog`                             | `KShortcutsDialog` through `KXMLGUIFactory::showConfigureShortcutsDialog` |
| `KCmdLineArgs`                           | `QCommandLineParser`                                                      |
| `KAboutData`                             | KF6 `KAboutData` (`setupCommandLine()`, `processCommandLine()`)           |
| `KApplication`, `kapp`                   | `QApplication`, `qApp`                                                    |
| `KStatusBar`                             | `QStatusBar` (`statusBar()->showMessage()`, permanent `QLabel`)           |
| `KFileDialog`                            | `QFileDialog`                                                             |
| `KMessageBox`                            | `QMessageBox`                                                             |
| `KProcess` (external editor)             | `QProcess::startDetached("/bin/sh", {"-c", ...})`                         |
| `KURLDrag`                               | `QMimeData::urls()` (local files only)                                    |
| `KIconLoader`, `KGlobal`                 | Qt resources (`:/kscope/pics/`) and `QIcon::fromTheme()`                  |

The other rows of the inventory were ported by the earlier milestones; the Qt 3
core-API scanner (`tests/port/check-qt3-core.sh`) finds no Qt 3 core API in `src/`.

## Observations for the decision

- The editor accounts for most of the hard-to-replace usage: 70 KTextEditor/Kate
  references in 5 files, and no Qt-only alternative keeps the Kate editing experience.
- Every other KDE API has a plain Qt 6 replacement, except three that only KF6 provides
  out of the box: XMLGUI (menus and toolbars from `kscopeui.rc`), the shortcuts editor
  (`KKeyDialog` → `KShortcutsDialog`), and gettext catalogues (`i18n` with `po/`).
  All three are already in the forced set.
- Two on-disk formats depend on KConfig: `cscope.proj` and `kscoperc`. Whether
  `QSettings` reads them identically is tested by the stack probe. Both now use KF6
  KConfig with the KDE 3 value rules, checked against KDE 3 itself
  ([project-scanning.md](project-scanning.md), [configuration.md](configuration.md)).
- Nothing in `src/` uses `kdDebug`, so there is no logging API to port.
