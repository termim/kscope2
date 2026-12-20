# Editor

KScope2 embeds KTextEditor, the editor component of Kate.

| Class              | Task                                                                            |
|--------------------|---------------------------------------------------------------------------------|
| `EditorTabs`       | The tabs with the open files, the Window menu, bookmarks of all files           |
| `EditorPage`       | One file: a KTextEditor document and view with the tag list beside it           |
| `EditorManager`    | Creates and deletes the documents                                               |
| `EditorTheme`      | Reads the colour theme of the editor, for all windows                           |
| `ImagePage`        | One image, read only, on a tab of its own                                       |
| `SymbolCompletion` | Completes symbols with a cscope query                                           |
| `TabWidget`        | A `QTabWidget` with a button that lists the tabs; also used by the query window |

Documents come from `KTextEditor::Editor::instance()`. If there is no editor component,
KScope2 shows one message per window and opens nothing.

## Behaviour

- **Positions.** KScope2 counts lines and columns from 1, KTextEditor from 0. The columns
  of KScope2 are those on the screen: a tab counts up to the next tab stop.
  `EditorPage::getCursorPos()` and `setCursorPos()` convert with the tab width of the
  document.
- **Bookmarks** are marks of the document. A line can have other marks, too, so compare
  the bookmark bit (`Document::markType01`), not the whole value. `Document::marks()` has
  no order; KScope2 returns bookmarks in the order of their lines. KTextEditor fills its
  bookmark menu only when the menu opens, so `EditorPage::getBookmarkActions()` emits
  `aboutToShow()` and returns the entries for the Bookmarks menu of the main window. The
  page takes the same menu out of the Go menu of the view, but not out of the context
  menu.
- **Shortcuts.** Some default shortcuts of the editor, such as Ctrl+Space, are also used
  by KScope2. Qt runs neither of two actions with the same shortcut, so
  `KScope::dropEditorShortcuts()` removes them from the actions of the editor. The actions
  stay in the menus.
- **Files changed on disk.** KTextEditor watches the files and shows a message in the
  view. `EditorManager` switches this on or off for each document; Close All switches it
  off first.
- **Moving tabs.** `QTabBar` moves the tabs. The event filter of `TabWidget` takes only
  drags with Ctrl, which drag the file. The tab bar takes the keyboard focus when the
  current tab is moved; `EditorTabs::slotTabMoved()` gives it back to the editor.
  `QTabBar` does not scroll to a tab that the menu has moved, and has no function for it,
  so `TabWidget::scrollToTab()` clicks the scroll buttons of the bar.
- **Icons.** The icons of the tab menu come from the icon theme. `EditorTabs::setIcons()`
  sets only those of the tabs.
- **Closing.** Several pages are closed after one question about unsaved changes
  (`EditorTabs::prepareClose()`), and none of them if a file could not be saved.
  `EditorTabs::removeAllPages()` returns `false` if a page cannot be closed, and the
  project then stays open.
- **Saving.** A save emits `fileOpened()` and `cursorPosChanged()`, also for a page that is
  not the current one, so `KScope` checks the page before it changes the title and the
  cursor position. After Save As, `EditorTabs` forgets the old path of the page.
- **Images.** `EditorTabs::showImage()` opens a tab with an `ImagePage`, which is no
  `EditorPage` and has no document. So `getCurrentPage()` and `pageAt()` can be null also
  while a tab is open, and code for editors must check this. `count()` includes images,
  `getOpenFiles()` does not. Selecting an image emits `editorChanged()` with a null page
  if an editor was current before, and then `imageShown()`. Closing one emits no
  `editorRemoved()`. `ImagePage` reads the file with `QImageReader`; if this fails,
  `showImage()` returns `false` and opens no tab.
- **New files.** `Document::save()` fails without a message if a file has no name, so
  `EditorPage::save()` calls `documentSave()` for it, which asks for the name.
- **Drops on the text** use the private signal `dropEventPass(QDropEvent*)` of
  KTextEditor. `EditorPage` connects it only if it exists. Without it, only drops on the
  tabs work.

The editor shows its own status bar, line numbers and mini-map, as KTextEditor does by
default. The cursor position is therefore also shown in the status bar of the window.

## Symbol completion

`SymbolCompletion` is a `KTextEditor::CodeCompletionModel`. It is not registered with the
view: `EditorPage` starts it with `View::startCompletion()` when the cscope query has
finished.

- The symbol is in the `Name` column and the line of the first record in `Postfix`.
- Messages such as "No matching completion found..." are rows that insert nothing.
- The list is filtered while the user types.
- Automatic completion is skipped silently while cscope is not available
  (`BaseTool::isAvailable()`); Complete Symbol shows a message
  ([main window](main-window.md#checks-of-the-tools)).
- `EditorPage` must create the model **after** the view. The model is then deleted last;
  otherwise the view disconnects from an object that no longer exists and crashes.

## Colour theme

`EditorTheme` (`src/editor/editortheme.h`) is the only class that asks KTextEditor for the
theme. `colors()` returns the `ThemeColors` that were read last. `AppTheme` makes the
[colours of the windows](main-window.md#colour-theme) from them.

- KTextEditor stores the theme and restores it at start-up. KScope2 stores nothing.
- `changed()` is emitted if any colour, the name or the automatic selection has changed.
  `Editor::configChanged()`, to which the class listens, is emitted for other settings,
  too, twice for a new theme, and with a delay.
- `refresh()` reads the theme again without a signal. With automatic selection
  KTextEditor selects a theme for each new palette, but tells so only later.
- The class looks up the key `Auto Color Theme Selection` in the settings of KTextEditor,
  as there is no public function for it. If the key is missing, the selection is
  automatic.
- Colours with transparency are mixed with the background. If the theme leaves a colour
  out, another colour of the theme replaces it.
- The theme that is chosen for one view (View > Editor Color Theme) is not read. It
  applies to this editor only.
- `showConfigDialog()` opens the settings of the editor while no editor is open
  ([menu entry](main-window.md#actions)).

## Settings

These classes do not read the configuration. `KScope::applyViewSettings()` passes the
settings to static setters ([Settings flow](configuration.md#settings-flow)).

| Setter                                           | Default                                                  |
|--------------------------------------------------|----------------------------------------------------------|
| `EditorPage::setDefaultPrefs(EditorPrefs)`       | Not read-only; the tag at the cursor is highlighted      |
| `EditorPage::setDefaultLayout(bool, QList<int>)` | Tag list shown, no sizes                                 |
| `EditorManager::setWarnModifiedOnDisk(bool)`     | `true`                                                   |
| `EditorTabs::setIcons(EditorTabIcons)`           | No icons                                                 |
| `TabWidget::setListIcon(QIcon)`                  | No icon; call it before the first `TabWidget` is created |

`EditorPage::applyPrefs()` makes the document read-only or writable only if that setting
has changed. Otherwise a file that the user has locked in the editor stays locked.

Changes that the user makes are reported by signals, and `KScope` stores them:

| Signal                                    | Emitted by   | Setting           |
|-------------------------------------------|--------------|-------------------|
| `tagSortOrderChanged(int, Qt::SortOrder)` | `EditorPage` | `CtagSortOrder`   |
| `layoutSizesChanged(const QList<int>&)`   | `EditorPage` | `Geometry/Editor` |
| `tagListShownChanged(bool)`               | `EditorTabs` | `ShowTagList`     |

## Logging

| Category                   | Messages                                                       |
|----------------------------|----------------------------------------------------------------|
| `kscope.editor.manager`    | Documents created and removed; no editor component             |
| `kscope.editor.page`       | Open, save and close, bookmarks, layout, cursor, tab width     |
| `kscope.editor.tabs`       | Pages, paths, tab menu, moves, closing, bookmarks, menus       |
| `kscope.editor.completion` | Queries, filtering, insertion, automatic completion            |
| `kscope.editor.image`      | Images loaded, files that cannot be read                       |
| `kscope.editor.theme`      | Theme at start-up, new themes, skipped changes of the settings |
| `kscope.app.tabwidget`     | List button, drags with Ctrl, scrolling to a moved tab         |

The text of documents is never logged.

## Tests

| Test         | Source                     | Checks                                                                                                                                           |
|--------------|----------------------------|--------------------------------------------------------------------------------------------------------------------------------------------------|
| `editor`     | `tests/tst_editor.cpp`     | Documents, positions, bookmarks, read-only mode, saving, tag list, context menu, completion, drops                                               |
| `editortabs` | `tests/tst_editortabs.cpp` | Tab list, dragging, tab menu and its icons, scrolling to a moved tab, captions and icons, Window menu, closing, saving, bookmarks, drops, images |

Both use real KTextEditor documents. The theme has a test of its own, `theme`
([main window](main-window.md#tests)). `tests/fixtures/fake-ctags.sh` stands in for ctags
and prints the file named by `KSCOPE_FAKE_CTAGS_OUT`. Completion queries run
`fake-cscope.sh` on the files in `tests/fixtures/editor/`. The fakes also answer the
[checks of the tools](front-ends.md#checks-of-the-tools). The tests make the tools
available themselves, as `KScope` does after the checks.

## See also

- [Main window](main-window.md): the window around the tabs
- [Lists and query pages](item-views.md): the tag list
- [Tool front-ends](front-ends.md): `CtagsTool` and `CscopeTool`
