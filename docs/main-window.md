# Main window

| Class or file             | Task                                                         |
|---------------------------|--------------------------------------------------------------|
| `KScope`                  | The main window, a `KXmlGuiWindow`; connects all other parts |
| `KScopeActions`           | The actions of the menus and the toolbar                     |
| `KScopePixmaps`           | KScope's own pictures, and icons of the icon theme           |
| `QueryWidget`, `FileView` | The contents of the two docks                                |
| `OpenProjectDlg`          | Opens a project or removes it from the recent projects       |
| `src/kscopeui.rc`         | The structure of the menus and the toolbar                   |
| `src/main.cpp`            | Program data, command line, start                            |

## Window structure

The central widget is `EditorTabs`. Two `QDockWidget`s surround it:

| Dock         | Object name    | Area   | Toggle action               | Shortcut |
|--------------|----------------|--------|-----------------------------|----------|
| Query Window | `QueryDock`    | bottom | `view_toggle_query_dock`    | `Ctrl+.` |
| File List    | `FileViewDock` | right  | `view_toggle_filelist_dock` | `Ctrl+/` |

The saved layout refers to the object names, so do not change them.

`createGUI()` builds the menus and the toolbar from `kscopeui.rc`, which is embedded in
the program. KXmlGui compares the `version` in this file with the user's copy, which holds
changed shortcuts. **Raise the version whenever you change the menus or the toolbar.**

The menus `window`, `bookmarks_menu`, `query_popup` and those of the editor are looked up
by name. If one is missing, a warning is logged and the feature is left out.

The Bookmarks menu contains only Global Bookmarks. Each time it opens,
`KScope::slotFillBookmarksMenu()` puts the entries of the current editor above it (see
[Editor](editor.md)):

- It is named `bookmarks_menu`, because KDE places a menu with the standard name
  `bookmarks` after Window.
- The entries belong to the editor. `clearBookmarksMenu()` takes them out without deleting
  them, before the menu is filled again and when the current editor changes. So the menu
  never holds entries of another editor.

## Actions

`KScopeActions` creates the actions with `KActionCollection::setDefaultShortcut()`, so
that the user can change the shortcuts with Settings > Configure Keyboard Shortcuts.

| Group            | Enabled                            | Actions                                                                                                                  |
|------------------|------------------------------------|--------------------------------------------------------------------------------------------------------------------------|
| `Group::Project` | While a project is open            | `project_*` (except new and open), `cscope_*`, `query_*`, `go_prev_result`, `go_next_result`, `file_open_file_from_list` |
| `Group::File`    | While an editor is the current tab | `edit_external_editor`, `edit_goto_tag`, `edit_comp_symbol`                                                              |
| `Group::None`    | Always                             | All others                                                                                                               |

Standard actions, such as New and Quit, come from `KStandardAction`.

- `view_toggle_tag_list` reacts to `triggered`, not to `toggled`: its state is set from
  the configuration at start-up, which must not toggle the tag list again.
- The query page menu also opens where there is no page. It then disables all actions
  except `query_new` while it is open.

## Saved state

| What                                      | Where                                                 |
|-------------------------------------------|-------------------------------------------------------|
| Size, position and state of the window    | `$XDG_STATE_HOME/kscopestaterc`, group `[MainWindow]` |
| Toolbar, menu bar and status bar settings | `~/.config/kscoperc`, group `[Qt6MainWindow]`         |
| Layout of the docks                       | `~/.config/kscoperc`, key `Workspace/Qt6State`        |
| Changed shortcuts                         | `~/.local/share/kxmlgui5/kscope/kscopeui.rc`          |

KDE Frameworks write all except the layout of the docks, which `KScope::queryClose()`
saves. At start-up it is restored last, so it decides. Without a saved layout, the query
window is 220 pixels high and the file list 260 pixels wide.

KDE Frameworks also save the look of the buttons of each toolbar, which the user can
change with a right-click. So `KScope::applyToolBarStyle()` changes the toolbars only when
the setting `Options/ToolBarStyle` has changed:

- It stores KScope's settings at once. KDE Frameworks save the toolbars before the window
  closes, but KScope stores its settings only in `queryClose()`. After a crash, the
  setting and the toolbars would differ, and the setting could not reset them.
- For the desktop default it tries the styles until `KToolBar::saveSettings()` writes no
  style, which means that it is the default. `KToolBar::applySettings()` cannot restore
  the default once a style was set.

The groups `[MainWindow*]` and `[Shortcuts]`, the toolbar groups and the dock keys in
`Workspace` of a file from KScope 1.6 are ignored and kept.

## Start-up and command line

```sh
kscope [path...]     # a project directory, a cscope.proj, a cscope.out or source files
kscope --version
kscope --help
```

`main()` sets up the translations and `KAboutData`, parses the command line and shows the
window. It then opens the given paths or, if there are none and the option is set, the
last project. At last, `verifyCscope()` checks the cscope program; the automatic build of
the database waits for the end of the check. Relative paths on the command line are made
absolute. A path that does not exist is logged and ignored.

On the very first start, the window is maximised and the Welcome message and the
preferences are shown. To see this again without losing your settings:

```sh
XDG_CONFIG_HOME=$(mktemp -d) KDEHOME=$(mktemp -d) build/src/kscope
```

## Check of the file list

`KScope::openProject()` calls `startFileCheck()`, which compares the file list with the
disk by `DirScanner::check()` (see [Projects and scanning](project.md#dirscanner)). The
thread runs beside the build of the database, so opening a project does not wait for it.
`fileCheckDone()` shows missing and new files in `CscopeMsgDlg`, whose buttons call
`slotRemoveMissing()` and `slotAddNew()`. Both use `Project::updateFileList()`. Only the
text has paths relative to the source root, which the headings name; `m_slMissing` and
`m_slNew` keep the entries as they are listed and found.

- Temporary projects and projects without files are not checked. New files are not
  searched if `ProjectBase::containsHome()` is true for the source root.
- Each check has its own scanner and a number, `m_nFileCheck`. A queued `scanDone()` of a
  project that was closed meanwhile has an old number and is ignored; with a shared
  scanner it would read the results of the next check while that runs.
- The file list can change during the check and afterwards, through the Project Files
  dialogue or a saved new file. `updateFileCheck()` therefore compares the results with
  the current list, and hides a button that has nothing left to do.
- `stopFileCheck()` drops the results when the project closes, and when the source root or
  the file types change in the project properties.
- `slotRemoveMissing()` tests the files again before it asks, because a disk may have been
  mounted since the check.

## Update Directory

`slotUpdateDirectory()` compares the file list with one directory of the file tree, also
by `DirScanner::check()`. `dirScanDone()` then shows `UpdateDirDlg`, or a message if there
is nothing to change, and calls `Project::updateFileList()` after OK.

- It has its own scanner and its own number, `m_nDirScan`. With those of the check above,
  it would stop that check and drop the files that it found.
- `ScanProgressDlg` does not block the window, so the list can change or the project can
  close during the search. `dirScanDone()` compares the results with the current list.
- `stopDirScan()` deletes the scanner and the progress window. It is called in the same
  places as `stopFileCheck()`, but not by it, as `startFileCheck()` calls that, too. It is
  also called before the Project Files dialogue opens: that has a copy of the list, and
  its OK would undo the changes of an update that ends meanwhile.
- Closing the progress window cancels the search, as its Cancel button does.
- The number is compared again after the dialogue, and missing files are tested again, as
  they may be back.
- The menu entry is disabled without a project and for temporary projects.

## Other notes

- **External editor.** The command runs with `/bin/sh -c`. `%F` is replaced by the quoted
  path (`KScope::extEditorCommand()`), so that a file name cannot run commands. The user's
  command must not put its own quotes around `%F`.
- **Images.** `KScope::slotOpenFileOrImage()` shows a file from the file tree or File >
  Open as an image, if `ImageFile::canShow()` is true and the file can be read. Otherwise
  it calls `slotShowEditor()`, which all other ways of opening a file use directly: the
  file list, query results, make errors, drops, the command line and the session.
- **Image program.** `KScope::slotOpenImageProgram()` starts the program of the setting
  `Options/ImageViewer` with the path as its only argument. If there is none, or if it
  does not start, `ImageViewerDlg` asks for one; it is stored once it has started. Unlike
  the external editor, it is started by `QProcess::startDetached()` without a shell: the
  path needs no quotes, and KScope notices that the program does not exist.
- **Current tab.** While an image is shown there is no current editor: the actions of
  `Group::File` are disabled, and the status bar shows no position. `m_sCurFilePath` and
  `m_nCurLine` still belong to the last editor. The session stores no images.
- **Icons** have freedesktop names and come from the icon theme, except for KScope's own
  pictures, which are embedded at `:/kscope/pics/`. A missing icon is logged.
- **Window icon.** The constructor of `KScope` sets the embedded `16-apps-kscope.png` and
  `32-apps-kscope.png` as the icon of the application, which all windows and dialogues
  use.
- **Drops.** Only local files are opened.
- **Saved pages.** If saved query pages or call trees cannot be loaded,
  `restoreSession()` opens `LoadErrorDlg` with their names. The dialogue is not modal:
  `CscopeMsgDlg` may open on top of it with missing and new files or errors of Cscope,
  and must not be blocked. `slotCloseProject()` deletes the dialogue. A file that is
  listed as both and was loaded as one of them is left out, as deleting it would lose a
  good page.
- **Titles** of separate windows end with the name of the program, which Qt adds on X11.

## Logging

| Category              | Messages                                                                                                                                                                                                                                                            |
|-----------------------|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `kscope.app`          | Menus built, dock layout restored or default, session restored, saved pages that were not restored or not reported, files opened as image or in an editor, image program and folders opened, start and result of the check of the file list and of Update Directory |
| `kscope.app.actions`  | Actions created, state of the action groups                                                                                                                                                                                                                         |
| `kscope.app.pixmaps`  | Pictures and icons loaded, missing icons                                                                                                                                                                                                                            |
| `kscope.app.main`     | Command line, languages, last project                                                                                                                                                                                                                               |
| `kscope.project.open` | Recent projects listed and removed                                                                                                                                                                                                                                  |

## Tests

| Test          | Source                      | Checks                                                                                                                                                                                                   |
|---------------|-----------------------------|----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `mainwindow`  | `tests/tst_mainwindow.cpp`  | Menus, actions, shortcuts, docks, saved layout, command line, drops, icons, external editor, handbook                                                                                                    |
| `application` | `tests/tst_application.cpp` | The whole program on the sample project with the real cscope, ctags, dot and make: queries, call graphs, editor, images, make, sessions, projects, the check of the file list, the menu of the file tree |

Both start with an own `kscoperc` and own `XDG_*` directories, and delete the saved window
state after each test. Otherwise a layout from an earlier test would hide docks in the
next one. `application` is skipped if cscope or ctags is missing.

## See also

- [Configuration](configuration.md): settings and their flow
- [Editor](editor.md): the tabs, the context menu and drops
- [Translations and packaging](packaging.md): the handbook and the desktop entry
