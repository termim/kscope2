# Main window

| Class or file             | Task                                                         |
|---------------------------|--------------------------------------------------------------|
| `KScope`                  | The main window, a `KXmlGuiWindow`; connects all other parts |
| `KScopeActions`           | The actions of the menus and the toolbar                     |
| `KScopePixmaps`           | KScope2's own pictures, and icons of the icon theme          |
| `AppTheme`                | Gives all windows the colours of the editor theme            |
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

| Group            | Enabled                            | Actions                                                                                                                             |
|------------------|------------------------------------|-------------------------------------------------------------------------------------------------------------------------------------|
| `Group::Project` | While a project is open            | `project_*` (except new and open), `cscope_*`, `query_*`, `class_*`, `go_prev_result`, `go_next_result`, `file_open_file_from_list` |
| `Group::File`    | While an editor is the current tab | `edit_external_editor`, `edit_goto_tag`, `edit_comp_symbol`                                                                         |
| `Group::None`    | Always                             | All others                                                                                                                          |

Standard actions, such as New and Quit, come from `KStandardAction`.

Every action that `KScopeActions` creates gets a tooltip that says what it does, as the
second argument of `addAction()` (third of `addDockToggle()`). Write it without the
shortcut and without a final full stop: `KToolTipHelper`, which `KMainWindow` installs,
adds the shortcut, and shows the tooltip in the menus too, because it differs from the
text. The standard actions keep the tooltips of KDE Frameworks. An action without a
tooltip is logged as a warning.

- `query_toggle_locked` changes its tooltip on `toggled`: "Lock the current query page"
  while unchecked, "Unlock the current query page" while checked. `QueryWidget` sets the
  checked state when the current page changes, so the tooltip follows it.
- `view_toggle_tag_list` and `view_toggle_markdown_preview` react to `triggered`, not to
  `toggled`: `KScopeActions::initLayoutActions()` sets their state from the configuration
  at start-up and after the preferences were applied, as Defaults resets both. This must
  not toggle the tag list or the preview again.
- `view_toggle_markdown_preview` (Ctrl+,) also follows the button on the editor tabs:
  `KScope` calls `KScopeActions::setPreviewShown()` on
  `EditorTabs::previewShownChanged()`. Its icon is the eye of this button, a picture of
  KScope2 and not of the icon theme.
- `options_configure_editor` (Settings > Configure Editor) is shown only while the menus
  of no editor are merged, as each editor brings the same entry.
  `KScope::updateConfigureEditor()` decides it when the current editor changes. Both
  entries open the same dialogue. The entry of the editor also gets the shortcut that the
  user has set for the one of KScope2, as hidden actions do not react to shortcuts.
- `query_filter` (Ctrl+Shift+F) and `query_show_all` belong to the menu of the query
  pages. The shortcut works in the whole window: `KScope::slotQueryFilter()` shows the
  query window first if it is hidden. The Make window has a shortcut of its own with the
  same keys.
- The query page menu also opens where there is no page. It then disables all actions
  except `query_new` while it is open.

## Colour theme

All windows have the colours of the [editor theme](editor.md#colour-theme). `AppTheme`
(`src/app/apptheme.h`) applies them:

1. The constructor of `KScope` creates `EditorTheme` and `AppTheme` after the settings
   were loaded and before any widget with colours. KTextEditor may create `kscope2rc`,
   and earlier settings are copied only if that file does not exist.
2. `AppTheme::apply()` sets the palette of the application and a KDE colour scheme. With
   automatic selection it restores the colours of the desktop instead.
3. `KScope::applyViewSettings()` passes the colours to the lists and graphs, whose
   palettes do not follow the application.
4. `EditorTheme::changed()` calls `KScope::slotThemeChanged()`, which does steps 2 and 3
   again and updates the open views. It calls `EditorTheme::refresh()` between them: once
   the colours of the desktop are back, the automatic selection has another theme. The
   preferences are not applied, so the tools are not checked again. Of the editor pages
   only the tag lists change (`EditorTabs::applyTagListPrefs()`), and the Markdown
   previews, which follow the palette themselves.

- **Colour scheme.** The Breeze style draws menu bars and toolbars with the KDE colour
  scheme, not with the palette. `AppTheme` writes one to a temporary directory and names
  it in the property `KDE_COLOR_SCHEME_PATH` of the application. The property is set
  before the palette, because widgets read the scheme when the palette changes. Each
  theme gets a new file name, as KConfig keeps the contents of a file that it has read.
- **Contrast.** `AppTheme` corrects fill colours and selected text until the contrast with
  the text is at least 4.5 (WCAG 2, level AA), as far as the theme allows it.
- **Own colours.** A widget that sets colours itself must use its palette and follow
  `QEvent::PaletteChange`, as `HandbookDlg`, `MarkdownPreview` and `MakeDlg` do: a
  `QTextBrowser` gives links their colour when the text is added. `MakeDlg` has two greens
  and two reds for the result, for light and for dark backgrounds.
- **Progress bars** have the selection colour (`QPalette::Accent`), as editor themes have
  no colour for them.
- **Icons** are drawn in the colours of the theme only with the KDE platform theme of Qt.
  Other desktops show them as they are, so dark icons are hard to see on a dark theme.
- **Toolbar arrows.** Breeze and Fusion make the arrow at the end of a long toolbar once,
  in the colours of the desktop at the start of the program. So it is hard to see if the
  theme is dark and the desktop light, or the other way round.
- `AppTheme` must live as long as the windows. Its destructor restores the colours and
  deletes the scheme.

## Saved state

| What                                      | Where                                                  |
|-------------------------------------------|--------------------------------------------------------|
| Size, position and state of the window    | `$XDG_STATE_HOME/kscope2staterc`, group `[MainWindow]` |
| Toolbar, menu bar and status bar settings | `~/.config/kscope2rc`, group `[Qt6MainWindow]`         |
| Layout of the docks                       | `~/.config/kscope2rc`, key `Workspace/Qt6State`        |
| Changed shortcuts                         | `~/.local/share/kxmlgui5/kscope2/kscopeui.rc`          |

KDE Frameworks write all except the layout of the docks, which `KScope::queryClose()`
saves. At start-up it is restored last, so it decides. Without a saved layout, the query
window is 220 pixels high and the file list 260 pixels wide.

KDE Frameworks also save the look of the buttons of each toolbar, which the user can
change with a right-click. So `KScope::applyToolBarStyle()` changes the toolbars only when
the setting `Options/ToolBarStyle` has changed:

- It stores KScope2's settings at once. KDE Frameworks save the toolbars before the window
  closes, but KScope2 stores its settings only in `queryClose()`. After a crash, the
  setting and the toolbars would differ, and the setting could not reset them.
- For the desktop default it tries the styles until `KToolBar::saveSettings()` writes no
  style, which means that it is the default. `KToolBar::applySettings()` cannot restore
  the default once a style was set.

The groups `[MainWindow*]` and `[Shortcuts]`, the toolbar groups and the dock keys in
`Workspace` of a file from KScope 1.6 are ignored and kept.

## Start-up and command line

```sh
kscope2 [path...]    # a project directory, a cscope.proj, a cscope.out or source files
kscope2 --version
kscope2 --help
```

`main()` sets up the translations and `KAboutData`, parses the command line and shows the
window. It then opens the given paths or, if there are none and the option is set, the
last project. At last, `verifyCscope()` reports the [check of the
tools](#checks-of-the-tools); the automatic build of the database waits for it. Relative
paths on the command line are made absolute. A path that does not exist is logged and
ignored.

On the very first start, the window is maximised and the Welcome message and the
preferences are shown. To see this again without losing your settings:

```sh
XDG_CONFIG_HOME=$(mktemp -d) KDEHOME=$(mktemp -d) build/src/kscope2
```

## Check of the file list

`KScope::openProject()` works in three steps, each of which ends before the next starts:

1. `checkFileList()` compares the file list with the disk by `DirScanner::check()` (see
   [Projects and scanning](project.md#dirscanner)), and shows missing and new files in
   `MissingFilesDlg`.
2. The file list is filled, and `restoreSession()` opens the saved files and pages. It
   shows `LoadErrorDlg` if saved pages cannot be loaded.
3. `rebuildDB()` builds the database. If the check of the tools was not reported yet, or
   cscope failed it, the build waits (`m_bRebuildDB`).

The dialogues of steps 1 and 2 use `exec()`, so `openProject()` returns only after they
are closed. Two windows never ask for attention at once, and the session and the first
build already use the corrected file list.

- The check runs in a thread. `checkFileList()` waits 250 ms for it and opens
  `ScanProgressDlg` only if it takes longer, so that nothing flashes up for small
  projects. Cancel drops the results of the check, and step 2 follows.
- Temporary projects and projects without files are not checked. New files are not
  searched if `ProjectBase::containsHome()` is true for the source root.
- `removeMissing()` and `addNew()` change the list with `Project::updateFileList()` and do
  not build. Only the text has paths relative to the source root; the lists keep the
  entries as they are listed and found.
- `removeMissing()` tests the files again before it asks, because a disk may have been
  mounted since the check.
- The main window is blocked, but the end of a desktop session can still close it and the
  project. `openProject()` therefore stops if the project has changed after a step.
- `m_bSessionPending` is true from the start of step 1 until the session is restored.
  `slotCloseProject()` does not store the session then: the window is still empty, and the
  saved session would be lost.
- Closing a project also stops a build that was planned for it (`m_timerRebuild` and
  `m_bRebuildDB`).

## Results of a cscope run

Two windows that are not modal show what cscope has written to its standard error stream:

| Window                            | Contents                                                                |
|-----------------------------------|-------------------------------------------------------------------------|
| `m_pMissingDlg` (MissingFilesDlg) | Files of the project that do not exist, with a button that removes them |
| `m_pMsgDlg` (CscopeMsgDlg)        | All other messages                                                      |

- `CscopeTool::fileNotFound()` collects paths in `m_slNotFound`. At the end of the
  build, `showCscopeMissing()` finds their entries in the file list with
  `DirScanner::missingEntries()`. Paths without such an entry, for example of a file that
  cannot be read, go to `CscopeMsgDlg` in the words of cscope.
- The windows show the last build only: `buildDB()` empties the messages, and
  `showCscopeMissing()` replaces the files or closes the window. It opens after each build
  that misses files, also if the user has closed it before.
- A build that is started again kills the running one, whose `finished()` arrives when the
  new one already runs. `showCscopeMissing()` ignores it.
- Both windows have `Qt::WA_ShowWithoutActivating`. They can open after each saved file,
  and must not take the keyboard focus from the editor.
- `slotProjectFilesChanged()` drops files that are not listed any more.
- `clearCscopeResults()` empties and closes both windows when the project closes and when
  its source root changes.

## Checks of the tools

The constructor checks cscope, ctags and dot once, in `checkTools()`
([checks](front-ends.md#checks-of-the-tools)), with the paths of the configuration. A
saved path is used as it is; an empty one is looked up by the names of the tool. A path
found so is used, but not saved. `applyBackendSettings()` sets the program paths, the
cscope options and `BaseTool::setAvailable()` from the results (`BaseTool::Result`), and
keeps them for the preferences. OK and Apply in the preferences pass their own check to
it; no program is checked twice.

- `verifyCscope()` shows "Verifying Cscope installation..." in the status bar, and
  `slotCscopeVerified()` the end of it, from the event loop. If cscope passed, a build
  that waited for the check starts.
- If a tool failed, `slotCscopeVerified()` opens the preferences on the Programmes page,
  with the failed tools marked (`configure(true)`, which calls
  `PreferencesDlg::showToolFailures()`). There is no message box. After Cancel, KScope2
  runs without the features of the failed tools.
- On the first start, the preferences are opened by the constructor, already with the
  marks (`m_bStartupConfigShown`); the start-up check opens no second dialogue.
- The handler of `BaseTool` calls `slotToolUnavailable()` from the event loop for each
  refused run. It shows "Configure Cscope first: Settings > Configure KScope2 >
  Programmes." each time, and the same for Ctags and Dot once per run (their runs are not
  started by the user). Messages wait while the preferences are open and until the
  start-up check was reported (`m_nPendingTools`), so the preferences come first.
- Actions of the user check cscope first (`cscopeReady()`, `queryReady()`): a query asks
  for no symbol, Quick Definition and Complete Symbol do nothing but show the message, and
  Rebuild Database builds only the [class data](#class-data). Class queries need no
  cscope.
- Automatic runs are skipped silently and logged: the rebuild timer, the build after a
  saved file, after a changed file list and when a project opens (`rebuildDB()`, which
  sets `m_bRebuildDB`), and automatic completion. The check comes before the progress
  dialogue is created and before the messages of the last build are cleared.
- `slotRebuildDB()` is the menu action; `buildDB()` does the build for both.
- After OK or Apply with a passing cscope, a build that was skipped runs
  (`runPostponedRebuild()`).

## Class data

`KScope` has one `ClassIndex` (`m_pClassIndex`), which builds the
[class data](front-ends.md#class-data) beside the database of cscope. The two do not wait
for each other, and neither needs the other.

- `buildClassData()` is called with each build of the database: by Rebuild Database, after
  a saved file, after a changed file list and when a project opens. It also runs when a
  project without class data opens with automatic rebuilding off, and after the Ctags
  command has changed in the project properties.
- A build waits (`m_bClassBuild`) for the check of the tools at start-up, and for a
  Universal Ctags: without one, old data would stay in use unnoticed. `applyPref()` runs
  it after the preferences have brought the right program.
- The user did not ask for these builds, so there is no progress window, and a failure is
  shown in the status bar only.
- Closing the project cancels the build. Temporary projects have no class data.
- `queryReady()` checks the source of a query before the symbol dialogue opens. It is
  asked again after the dialogue, where the user can choose a type with another source.
- The handler of `ClassIndex` calls `slotClassDataNotReady()` from the event loop, which
  tells the user what is missing.

The actions are in the submenu Cscope > Classes, which is also in both context menus of
the editor. They have no default shortcuts. Class Hierarchy opens a `ClassTreeDlg`
([class hierarchies](call-graph.md#class-hierarchies)).

## Update Directory

`slotUpdateDirectory()` compares the file list with one directory of the file tree, also
by `DirScanner::check()`. `dirScanDone()` then shows `UpdateDirDlg`, or a message if there
is nothing to change, and calls `Project::updateFileList()` after OK.

- Each search has its own scanner and a number, `m_nDirScan`. A queued `scanDone()` of a
  search that was stopped meanwhile has an old number and is ignored; with a shared
  scanner it would read the results of the next search while that runs.
- `ScanProgressDlg` does not block the window, so the list can change or the project can
  close during the search. `dirScanDone()` compares the results with the current list.
- `stopDirScan()` deletes the scanner and the progress window. It is called when the
  project closes, and when the source root or the file types change in the project
  properties. It is also called before the Project Files dialogue opens: that has a copy
  of the list, and its OK would undo the changes of an update that ends meanwhile.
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
  path needs no quotes, and KScope2 notices that the program does not exist.
- **Current tab.** While an image is shown there is no current editor: the actions of
  `Group::File` are disabled, and the status bar shows no position. `m_sCurFilePath` and
  `m_nCurLine` still belong to the last editor. The session stores no images.
- **Icons** have freedesktop names and come from the icon theme, except for KScope2's own
  pictures. These are SVG files in `src/images/`, and `src/kscope.qrc` embeds them at
  `:/kscope/pics/` under their file names. `KScopePixmaps::getIcon()` returns a `QIcon`
  of the file, not a pixmap, so that the picture is sharp at every size and on screens
  with a scale of 2. A missing icon is logged. [Pictures](building.md#pictures) tells how
  to add one.
- **SVG plugin.** Qt draws SVG files with a plugin, which it loads at run time. Linking
  `Qt6::Svg` does not replace it. If it is missing, KScope2 runs without its own pictures:
  it logs one warning about the plugin, and "icon not found" for each icon. The packages
  require it.
- **Global Bookmarks** has KScope2's own star (`bookmark.svg`) in the menu and the
  toolbar, whatever the icon theme has for bookmarks.
- **Window icon.** The constructor of `KScope` sets the embedded `sc-apps-kscope2.svg` as
  the icon of the application, which all windows and dialogues use.
- **Drops.** Only local files are opened.
- **Saved pages.** If saved query pages, call trees or class hierarchies cannot be
  loaded, `restoreSession()` opens `LoadErrorDlg` with their names. The dialogue is modal,
  and the build of the database starts after it is closed
  ([details](#check-of-the-file-list)). A file that is in several lists and was loaded
  from one of them is left out, as deleting it would lose a good page.
- **Titles** of separate windows end with the name of the program, which Qt adds on X11.

## Logging

| Category              | Messages                                                                                                                                                                                                                                                                                                                                                                                                                                                            |
|-----------------------|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `kscope.app`          | Menus built, dock layout restored or default, session restored, saved pages that were not restored or not reported, files opened as image or in an editor, image program and folders opened, steps of opening a project, start and result of the check of the file list and of Update Directory, files that a cscope run did not find, results of the checks of the tools, refused actions, skipped automatic builds, builds of the class data and waiting messages |
| `kscope.app.actions`  | Actions created, state of the action groups                                                                                                                                                                                                                                                                                                                                                                                                                         |
| `kscope.app.theme`    | Themes applied, colours of the desktop restored, corrected colours, colour schemes written or not written                                                                                                                                                                                                                                                                                                                                                           |
| `kscope.app.pixmaps`  | Pictures and icons loaded, missing icons                                                                                                                                                                                                                                                                                                                                                                                                                            |
| `kscope.app.main`     | Command line, languages, last project                                                                                                                                                                                                                                                                                                                                                                                                                               |
| `kscope.project.open` | Recent projects listed and removed                                                                                                                                                                                                                                                                                                                                                                                                                                  |

## Tests

| Test          | Source                      | Checks                                                                                                                                                                                                                                                                                                                                                                                                         |
|---------------|-----------------------------|----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `mainwindow`  | `tests/tst_mainwindow.cpp`  | Menus, actions, shortcuts, tooltips, docks, saved layout, command line, drops, icons, external editor, handbook                                                                                                                                                                                                                                                                                                |
| `application` | `tests/tst_application.cpp` | The whole program on the sample project with the real cscope, ctags, dot and make: queries, class queries and hierarchies, builds of the class data, call graphs, editor, images, make, sessions, projects, the steps of opening a project, missing files reported by cscope, the menu of the file tree, start-up with failed tools, actions and automatic runs of unavailable tools, the theme in all windows |
| `theme`       | `tests/tst_theme.cpp`       | Reading the theme of the editor, the signal, palette, colour scheme and contrast for all installed themes                                                                                                                                                                                                                                                                                                      |

`mainwindow` and `application` start with an own `kscope2rc` and own `XDG_*` directories,
and delete the saved window state after each test. Otherwise a layout from an earlier test
would hide docks in the next one. `application` is skipped if cscope or ctags is missing.
Without dot, it uses `tests/fixtures/fake-dot.sh`, so that the start-up check passes, and
skips the tests that draw graphs.

## See also

- [Configuration](configuration.md): settings and their flow
- [Editor](editor.md): the tabs, the context menu, drops and the theme
- [Translations and packaging](packaging.md): the handbook and the desktop entry
