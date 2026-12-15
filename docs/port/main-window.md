# Main window & actions → Qt 6

How the "Main window & actions" milestone moved the KScope main window, its actions,
the query widget, the icon manager and the start-up code from KDE 3 (`KParts::
DockMainWindow`, `KAction`, `KCmdLineArgs`, `KIconLoader`) to KF6 XMLGUI and Qt 6. With
this milestone the `kscope` executable builds in the default target and starts.

## Scope

| File                                      | What it is                                                                |
|-------------------------------------------|---------------------------------------------------------------------------|
| `src/kscope.h`, `src/kscope.cpp`          | `KScope`: `KXmlGuiWindow` with `QDockWidget` docks, dialogs, session      |
| `src/kscopeactions.h`, `.cpp`             | `KScopeActions`: the `QAction`s in `KActionCollection`, action groups     |
| `src/kscopepixmaps.h`, `.cpp`             | `KScopePixmaps`: embedded pictures and theme icons (no `KIconLoader`)     |
| `src/querywidget.h`, `.cpp`               | `QueryWidget`: query pages on `QTabWidget`, page menu, lock and close     |
| `src/openprojectdlg.h`, `.cpp`            | `OpenProjectDlg`: recent projects passed in, removals reported by signal  |
| `src/main.cpp`                            | `QApplication`, `KAboutData`, `QCommandLineParser`                        |
| `src/kscopeui.rc`, `src/kscope.qrc` (new) | XMLGUI description and the resource file that embeds it with the pictures |

The first five rows are in `kscope_ported`: 60 of the 61 `src/*.cpp` files are ported.
`main.cpp` is the only source outside the library; the `kscope` executable is
`main.cpp` linked with `kscope_ported`. `KSCOPE_BUILD_APP` now defaults to `ON`
([building.md](building.md#options)).

## Window structure

- `KScope` derives from `KXmlGuiWindow` (was `KParts::DockMainWindow`). The central
  widget is `EditorTabs`.
- Two `QDockWidget`s replace the `KDockWidget`s. Their object names identify them in
  `saveState()`:

  | Dock         | Object name    | Area   | Contents      | Toggle action               | Shortcut |
  |--------------|----------------|--------|---------------|-----------------------------|----------|
  | Query Window | `QueryDock`    | bottom | `QueryWidget` | `view_toggle_query_dock`    | `Ctrl+.` |
  | File List    | `FileViewDock` | right  | `FileView`    | `view_toggle_filelist_dock` | `Ctrl+/` |

  The toggles are the docks' own `toggleViewAction()`s, registered in the action
  collection under the 1.6.2 names by `KScopeActions::addDockToggle()`.
- `createGUI("kscopeui.rc")` builds the menus and toolbar. The rc file is embedded at
  `:/kxmlgui5/kscope/kscopeui.rc`, where KF6 looks first, and not installed (the
  install rule was removed, see [i18n-packaging.md](i18n-packaging.md#packaging)). It
  now uses `<!DOCTYPE gui>` and `<gui name="kscope" version="2"
  translationDomain="kscope">` (1.6.2 had `<kpartgui>` without a version). KXmlGui
  compares this version with the user's local copy, which holds changed shortcuts; a
  later change to the menus or toolbar must raise it.
- The XMLGUI containers `window` (Window menu) and `query_popup` (query page menu) are
  found with `qobject_cast<QMenu*>`; a missing container logs a warning and the
  feature is left out instead of crashing. The editor popup works the same way.
- The status bar holds a permanent `QLabel` for the cursor position; messages use
  `statusBar()->showMessage()`.

## Actions

`KScopeActions` creates plain `QAction`s and adds them to `KActionCollection` with
`setDefaultShortcut()`, so `Settings → Configure Shortcuts` (`KShortcutsDialog`) can
change them. The 39 KScope actions keep the 1.6.2 names, texts and default shortcuts:

| Group (enabled when …)     | Actions                                                                                                                                                                                                                                                                                                 |
|----------------------------|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `Group::Project` (project) | `file_open_file_from_list` (Ctrl+Shift+O), `project_add_rem_files`, `project_properties`, `project_make` (Ctrl+M), `project_remake` (Ctrl+Shift+M), `project_close`, `cscope_*` (Ctrl+0 … Ctrl+8, Ctrl+], Ctrl+\\, `cscope_rebuild`), `go_prev_result` (Alt+Up), `go_next_result` (Alt+Down), `query_*` |
| `Group::File` (an editor)  | `edit_external_editor` (Ctrl+E), `edit_goto_tag` (Ctrl+Shift+T), `edit_comp_symbol` (Ctrl+Space)                                                                                                                                                                                                        |
| `Group::None`              | `file_save_all` (Ctrl+L), `project_new`, `project_open`, `project_cscope_out`, `go_prev_pos` (Alt+Left), `go_next_pos` (Alt+Right), `go_history` (Ctrl+H), `go_bookmarks` (Ctrl+Shift+G), `view_toggle_tag_list` (Ctrl+'), `window_close_all`, `window_go_left`, `window_go_right`, `help_welcome`      |

The `cscope_*` shortcuts are `references` Ctrl+0, `definition` Ctrl+1, `called` Ctrl+2,
`calling` Ctrl+3, `text` Ctrl+4, `pattern` Ctrl+5, `file` Ctrl+7, `including` Ctrl+8,
`quick_def` Ctrl+], `call_tree` Ctrl+\\. The `query_*` actions (`query_new`,
`query_refresh`, `query_toggle_locked`, `query_close`) fill the query page menu.

The group signals connect to `QAction::setEnabled`, which replaces the KDE 3
`KActionCollection` group handling.

Standard actions come from `KStandardAction`: `openNew`, `open`, `close`, `quit`,
`preferences` and `keyBindings` (opens `KXMLGUIFactory::showConfigureShortcutsDialog`).
`KStandardAction` is part of KConfigWidgets, which KF6::XmlGui depends on publicly; no
new direct dependency is added ([ADR-0001](adr-0001-target-stack.md)).

Two connections differ from a plain port:

- `view_toggle_tag_list` reacts to `triggered`, not `toggled`. `initLayoutActions()`
  sets its check state from the configuration with `setChecked()`, which must not
  toggle the tag list a second time.
- The query page menu can open where there is no page. It then disables every action
  except `query_new` and restores their previous states after the menu closes.

## Window state

| What                                      | Where                                                   | Written by                   |
|-------------------------------------------|---------------------------------------------------------|------------------------------|
| Size, position, `State` (`saveState()`)   | `$XDG_STATE_HOME/kscopestaterc`, group `[MainWindow]`   | KF6 autosave (`KMainWindow`) |
| Toolbar, menu bar and status bar settings | `~/.config/kscoperc`, group `[Qt6MainWindow]`           | KF6 autosave, when changed   |
| Dock layout                               | `~/.config/kscoperc`, key `Workspace/Qt6State` (base64) | `KScope::queryClose()`       |
| Changed shortcuts                         | `~/.local/share/kxmlgui5/kscope/kscopeui.rc`            | KXmlGui (`KShortcutsDialog`) |

Start-up order: `createGUI()`, then `setAutoSaveSettings("Qt6MainWindow", true)`, which
applies the KF6 state at once, then `initMainWindow()`, which restores
`Workspace/Qt6State`. That key is restored last and decides the dock layout. Without
it, `initMainWindow()` uses the default layout: the query dock 220 pixels high and the
file view 260 pixels wide (`resizeDocks()`, logged as `default dock layout`).

`queryClose()` saves `Workspace/Qt6State` and calls `Config().store()`; the destructor
no longer saves anything. `KSharedConfig::openStateConfig()` is the KF6 state file;
`KXmlGuiWindow` uses the group name `MainWindow` in it, which cannot clash with the
KDE 3 groups in `kscoperc` because it is a separate file.

## Behaviour changes

- **KDE 3 window groups are ignored.** A migrated `kscoperc` keeps the KDE 3
  `[MainWindow*]`, toolbar, `[Shortcuts]` and `Workspace` dock keys. The port neither
  reads nor removes them, so 1.6.2 still finds them. On the first start of the port
  the 1.6.2 default layout and shortcuts apply.
- **Default dock sizes** (220 and 260 pixels) approximate the KDE 3 percentages; KDE 3
  docks were sized relative to the window.
- **Window titles** end with the application name, for example "Call Graph — KScope":
  Qt adds it on X11. 1.6.2 showed "Call Graph" only.
- **Relative paths on the command line** are made absolute. 1.6.2 opened an empty page
  for a relative source file. It also listed a relative `cscope.out` as typed, so the
  next start from another directory did not find it.
- **Unknown command-line options** make `QCommandLineParser` print an error and exit
  with code 1.
- **Icons** come from the icon theme under freedesktop names (`view-list-details`,
  `view-list-tree`, `document-save-as`, `zoom-in`, `zoom-out`, `object-rotate-right`,
  `configure`, …), except the 10 KScope pictures, which are embedded at
  `:/kscope/pics/<name>.png`. `KIconLoader` and `KGlobal` are gone. A missing icon logs
  a warning and gives an empty pixmap.
- **Dialogs**: `KMessageBox` → `QMessageBox` (title "KScope"), `KFileDialog` →
  `QFileDialog`. Closing a locked query page asks for confirmation as in 1.6.2.
- **External editor**: runs through `QProcess::startDetached("/bin/sh", {"-c", cmd})`,
  as 1.6.2 did, but `%F` is now replaced by the path quoted with `KShell::quoteArg()`
  (`KScope::extEditorCommand()`). 1.6.2 inserted the path unquoted
  ([formats.md §3 notes](../baseline/formats.md#notes)), so a path with a space broke
  the command and a file name with shell syntax (`;`, `$(...)`) ran commands. A
  template that put its own quotes around `%F` (for example `'%F'`) must drop them.
- **No editor component.** When KTextEditor cannot create a document, 1.6.2 crashed
  in `addEditor()` and in File → New. The port shows one message box per window,
  opens nothing and logs a warning.
- **Drops**: `QMimeData::urls()` replaces `KURLDrag`; only local files are opened.
- **Saved session without open files.** 1.6.2 called `last()` on the empty open-file
  list of such a session. `KScope::restoreSession()` now checks the list (and a
  failed `addEditor()`) first, so the session restores without a crash.
- **Help > KScope Handbook** opens `HandbookDlg`, the built-in Markdown viewer, instead
  of KF6's `help:/kscope` (details in [i18n-packaging.md](i18n-packaging.md#viewer)).

## Start-up and command line

`main()` creates `QApplication`, sets the gettext domain `kscope`, registers
`KAboutData` (licence `KAboutLicense::BSD_2_Clause`) and parses the command line with
`QCommandLineParser`:

```sh
kscope [path...]     # a cscope.out file, a cscope.proj file or a project directory
kscope --version     # kscope 1.6.2
kscope --help        # lists the "path" argument
```

It then shows a new `KScope` and either passes the positional arguments to
`parseCmdLine()` (BL-160, BL-161; a missing path logs `ignoring missing argument`) or,
when "load last project" is set, calls `openLastProject()`. Finally `verifyCscope()`
checks the cscope programme.

First run (BL-140): when `General/FirstTime` is missing, the window opens maximised,
then the Welcome dialogue and the preferences dialogue appear. This cannot be checked
offscreen; check it by hand:

```sh
XDG_CONFIG_HOME=$(mktemp -d) build/src/kscope   # maximised, Welcome, then Preferences
```

Checked offscreen in this milestone: `--version`, `--help`, an unknown option (exit 1)
and a normal start with isolated XDG directories (`GUI created; actions: 54`, `default
dock layout`).

## Logging

| Category              | Class / file     | Logs                                                                         |
|-----------------------|------------------|------------------------------------------------------------------------------|
| `kscope.app`          | `KScope`         | GUI created (action count), dock layout restored or default, session restore |
| `kscope.app.actions`  | `KScopeActions`  | Actions and dock toggles created, project and file group state               |
| `kscope.app.pixmaps`  | `KScopePixmaps`  | Embedded pictures created, theme icons loaded; icon not found (warning)      |
| `kscope.app.main`     | `main.cpp`       | Command-line arguments, "load last project" setting                          |
| `kscope.query.widget` | `QueryWidget`    | Pages added and closed, page menu, locked close cancelled; no page (warning) |
| `kscope.project.open` | `OpenProjectDlg` | Recent projects listed and removed                                           |

Enable them with `QT_LOGGING_RULES="kscope.*=true"`. Query texts are not logged.

## Tests

| Test          | File                             | Functions | What it checks                                                                                                                                                          |
|---------------|----------------------------------|-----------|-------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `querywidget` | `tests/port/tst_querywidget.cpp` | 8         | Pages, history, brief captions, lock icon, closing (locked asks), Close All, menu without a page                                                                        |
| `mainwindow`  | `tests/port/tst_mainwindow.cpp`  | 19        | GUI and rc actions, 47 action names, shortcuts, groups, docks, state round trip, command line, drops, icon release, external editor quoting, handbook and Welcome links |

Both run offscreen. `tst_mainwindow` points `XDG_CONFIG_HOME`, `XDG_DATA_HOME`,
`XDG_STATE_HOME`, `XDG_CACHE_HOME` and `KDEHOME` to temporary directories, writes a
`kscoperc` with the fake tools and `FirstTime=false`, and clears both the KScope and
the KF6 window state after every test. Without the state isolation a saved layout
from an earlier run, in which a dock was closed, hid that dock in the next run.

Known unrelated flake: `callgraph` (`layoutFromDot`) can fail under `ctest -j`, when
another test creates `dot` temporary files at the same time; it passes when run alone
or with `-j1`.

## See also

- [Configuration & preferences → Qt 6](configuration.md) — `Workspace/Qt6State` and the
  `kscoperc` migration
- [Editor integration → Qt 6](editor.md) — `EditorTabs`, the editor popup and drops
- [Building the Qt 6 port](building.md) — options, tests and the default build
- [KDE 3 API inventory](kde-api-inventory.md) — the replaced KDE 3 APIs
