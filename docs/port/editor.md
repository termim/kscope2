# Editor integration → Qt 6

How the "Editor integration" milestone moved the editor of 1.6.2 from Kate 2 /
KTextEditor 2 (KDE 3) to KTextEditor 6. Documents and views come from
`KTextEditor::Editor::instance()`, KParts is no longer used, and the editor settings no
longer come from `Config()`: the application passes them in.

## Scope

| What                                                 | Files                         | State after this milestone                                                      |
|------------------------------------------------------|-------------------------------|---------------------------------------------------------------------------------|
| `TabWidget` (tab widget with a list button)          | `src/tabwidget.h/.cpp`        | Ported to `QTabWidget`; compiled                                                |
| `EditorManager` (creates and deletes documents)      | `src/editormanager.h/.cpp`    | Ported to a plain `QObject`; compiled                                           |
| `SymbolCompletion` (cscope symbol completion)        | `src/symbolcompletion.h/.cpp` | Ported to `KTextEditor::CodeCompletionModel`; compiled                          |
| `EditorPage` (one document + view with its tag list) | `src/editorpage.h/.cpp`       | Ported to KTextEditor 6; compiled                                               |
| `EditorTabs` (editor tabs, Window menu, bookmarks)   | `src/editortabs.h/.cpp`       | Ported on the new `TabWidget`; compiled                                         |
| `KScope` (`kscope.cpp`)                              | `src/kscope.cpp`              | Settings, signals and icons wired (below); compiled since Main window & actions |
| `QueryWidget` (`querywidget.cpp`)                    | `src/querywidget.cpp`         | Uses the `QTabWidget` API of `TabWidget`; compiled since Main window & actions  |

The milestone adds 5 sources to `KSCOPE_PORTED_SRCS`: 48 of 60 sources are now ported
(43 before). No compile unit of the `kscope` target stops at an editor header any more;
see [building.md](building.md#why-the-kscope-target-fails-today). The `kscope.cpp`
wiring is compiled since the [Main window & actions port](main-window.md).

## Class mapping

| 1.6.2 class or API                           | Qt 6 / KTextEditor 6                                                          |
|----------------------------------------------|-------------------------------------------------------------------------------|
| `KParts::PartManager` (`EditorManager` base) | `QObject`; no active-part tracking (B8)                                       |
| `KTextEditor::EditorChooser`, `KLibLoader`   | `KTextEditor::Editor::instance()->createDocument()`                           |
| `KTabWidget` (`TabWidget` base)              | `QTabWidget` with a corner list button (`QMenu` rebuilt per click)            |
| `QHBox` (`EditorPage` base)                  | `QWidget` with a layout and a `QSplitter`                                     |
| `KTextEditor::CompletionEntry` list          | `KTextEditor::CodeCompletionModel` + `CodeCompletionModelControllerInterface` |
| `QPopupMenu` (context menu, Window menu)     | `QMenu`                                                                       |
| `KURLDrag`, `KURL`                           | `QMimeData::urls()`, `QUrl`                                                   |
| `KMessageBox::warningYesNoCancel`            | `QMessageBox` (B11)                                                           |
| `Kate::Document`, `Kate::View`               | `KTextEditor::Document`, `KTextEditor::View`                                  |

The KDE 3 interfaces (`EditInterface`, `ViewCursorInterface`, `MarkInterface`,
`SelectionInterface`, `PopupMenuInterface`, `CodeCompletionInterface`) are merged into
`Document` and `View` in KTextEditor 6. The calls map as follows:

| KTextEditor 2 / Kate call                 | KTextEditor 6 call                                  |
|-------------------------------------------|-----------------------------------------------------|
| `cursorPosition()` (display column)       | `View::cursorPositionVirtual()`                     |
| `cursorPositionReal()` (character column) | `View::cursorPosition()`                            |
| `textLine(n)`                             | `Document::line(n)`                                 |
| `numLines()`                              | `Document::lines()`                                 |
| `installPopup(menu)`                      | `View::setContextMenu(menu)`                        |
| `MarkInterface::markType01`               | `Document::markType01` (bookmark bit)               |
| Kate command `set-tab-width`              | `Document::setConfigValue("tab-width", n)` (B6)     |
| `setFileChangedDialogsActivated()`        | `Document::setModifiedOnDiskWarning()` per document |
| `showCompletionBox(entries)`              | `View::startCompletion(range, model)`               |
| `undoChanged()` (to detect undo to clean) | `Document::modifiedChanged()`                       |

`SymbolCompletion` is not registered with the view. `EditorPage` starts it with
`View::startCompletion()` once the cscope query has finished. The symbol is the `Name`
column and the cscope line is the `Postfix` column. Messages ("No matching completion
found...", "Too many options...") are rows that insert nothing. The interface method
that gives the model its view is now `getCompletionView()`.

## `TabWidget` API for `QueryWidget`

The tab widget of `QueryWidget` is a `TabWidget`. The [Main window & actions
port](main-window.md) replaced its `KTabWidget` calls as follows:

| `KTabWidget` / Qt 3 call    | `QTabWidget` call               |
|-----------------------------|---------------------------------|
| `currentPage()`             | `currentWidget()`               |
| `page(i)`                   | `widget(i)`                     |
| `label(i)`                  | `tabText(i)`                    |
| `currentPageIndex()`        | `currentIndex()`                |
| `setCurrentPage(i)`         | `setCurrentIndex(i)`            |
| `showPage(w)`               | `setCurrentWidget(w)`           |
| `changeTab(w, s)`           | `setTabText(indexOf(w), s)`     |
| `setTabIconSet(w, i)`       | `setTabIcon(indexOf(w), i)`     |
| `setTabToolTip(w, s)`       | `setTabToolTip(indexOf(w), s)`  |
| `insertTab(w, s)`           | `addTab(w, s)`                  |
| `removePage(w)`             | `removeTab(indexOf(w))`         |
| `setHoverCloseButton(true)` | `setTabsClosable(true)` (B1)    |
| `closeRequest(QWidget*)`    | `tabCloseRequested(int)`        |
| `initiateDrag(QWidget*)`    | `initiateDrag(QWidget*)` (kept) |

`TabWidget::setListIcon()` must be called before the first `TabWidget` is created.

## Settings without `Config()`

The editor classes never read `Config()` (feature modules do not; see
[configuration.md](configuration.md#settings-flow)), so they read static defaults.
`KScope::applyViewSettings()` fills them from `Config()` at start-up and after
preferences change, as in the [Item views port](item-views.md#settings-without-config).

| Setter                                           | `KScopeConfig` source (key)                                            | Default                  |
|--------------------------------------------------|------------------------------------------------------------------------|--------------------------|
| `EditorPage::setDefaultPrefs(EditorPrefs)`       | `getReadOnlyMode()` (`ReadOnlyMode`), `getAutoTagHl()` (`AutoTagHl`)   | `{false, true}`          |
| `EditorPage::setDefaultLayout(bool, QList<int>)` | `getShowTagList()` (`ShowTagList`), `getEditorSizes()` (`EditorSizes`) | tag list shown, no sizes |
| `EditorManager::setWarnModifiedOnDisk(bool)`     | `getWarnModifiedOnDisk()` (`WarnModifiedOnDisk`)                       | `true`                   |

`EditorPrefs` holds `bReadOnlyMode` and `bAutoTagHl`, in that order.

Changes made in the editor go out as signals, and `KScope` stores them:

| Signal                                    | Emitted by   | `KScope` calls                                                       |
|-------------------------------------------|--------------|----------------------------------------------------------------------|
| `tagSortOrderChanged(int, Qt::SortOrder)` | `EditorPage` | `Config().setCtagSortOrder(columnToCtagSort(...))` (`CtagSortOrder`) |
| `layoutSizesChanged(const QList<int>&)`   | `EditorPage` | `Config().setEditorSizes()` (`EditorSizes`)                          |
| `tagListShownChanged(bool)`               | `EditorTabs` | `Config().setShowTagList()` (`ShowTagList`)                          |
| `filesDropped(QDropEvent*)`               | `EditorPage` | `KScope::slotDropEvent()`                                            |

Icons are passed in because `KScopePixmaps` belongs to the "i18n, docs & packaging"
milestone. `KScope` calls `Pixmaps().init()` before it creates the widgets, then
`TabWidget::setListIcon(TabList)` and `EditorTabs::setIcons({TabRW, TabRO, TabSave})`
(`EditorTabIcons` fields `rw`, `ro`, `save`).

## Behaviour changes

| Id  | Change                                                                                                                           | Reason                                                     |
|-----|----------------------------------------------------------------------------------------------------------------------------------|------------------------------------------------------------|
| B1  | Tabs always show close buttons. KDE 3 showed them on hover.                                                                      | `QTabWidget::setTabsClosable` has no hover mode            |
| B2  | The modified-on-disk check is KTextEditor 6's own (message in the view, file watching). 1.6.2 also checked on the first edit.    | KTextEditor 6 watches files itself                         |
| B3  | `setCursorPos` converts display columns with exact tab stops anywhere in the line. 1.6.2 corrected only leading tabs.            | Uses the document's `tab-width`; correct for inner tabs    |
| B4  | Bookmarks match the bookmark bit of a mark (a line can carry other marks) and are returned in ascending line order.              | `Document::marks()` is a hash; marks are bit sets          |
| B5  | The completion list filters as the user types and shows the cscope line in the `Postfix` column, not as the entry comment.       | It is KTextEditor 6's completion widget                    |
| B6  | The tab width is set as document configuration (`tab-width`) instead of the Kate `set-tab-width` command.                        | Kate commands are not part of the KTextEditor 6 API        |
| B7  | Close All switches the modified-on-disk warning off per document before closing; nothing is restored, the documents are deleted. | KTextEditor 6 has no global switch                         |
| B8  | There is no active-part tracking; only `KXMLGUIFactory` client switching.                                                        | KParts is not on the ADR-0001 allow-list and is not needed |
| B9  | Window menu file entries are `QAction`s rebuilt each time the menu opens.                                                        | `QMenu` has no item ids                                    |
| B10 | Dragging the tab of an unsaved (untitled) page starts no drag.                                                                   | An untitled page has no URL to drag                        |
| B11 | The unsaved-changes prompt is a `QMessageBox` titled "Question" with Yes / No / Cancel (default Yes).                            | `KMessageBox` is not on the allow-list                     |
| B12 | Editor actions lose a default shortcut that KScope uses, such as Ctrl+Space or Ctrl+8. They stay in the menus.                   | Two actions with one shortcut are ambiguous: neither runs  |
| B13 | Each editor shows its own status bar, line numbers and a mini-map. The cursor position is therefore shown twice.                 | Defaults of KTextEditor 6                                  |

Three source fixes came out of the tests and the verification:

- `EditorPage` creates its `SymbolCompletion` model after the view. Deleting a page
  crashed before, because the view's completion code disconnected from a model that was
  already deleted.
- `SymbolCompletion` sorts with `std::stable_sort`, so the kept duplicate keeps the line
  text of the first cscope record.
- `EditorTabs::removeAllPages()` returns `false` when a page cannot be closed. It
  stopped there but reported success, so closing the project went on with pages still
  open (1.6.2 retried the same page forever).

## Hand-off to "Main window & actions"

- **Shared shortcuts. Closed:** KTextEditor 6 gives some of its actions the same shortcuts
  as KScope, such as Ctrl+Space ("Invoke Code Completion"), Ctrl+8 and Ctrl+Shift+O.
  `KScope::dropEditorShortcuts()` removes them from the editor's actions when the view GUI
  is merged (B12).
- **`dropEventPass`.** Drops on the view rely on the private KTextEditor signal
  `dropEventPass(QDropEvent*)`. `EditorPage` connects it by meta-method when it exists
  and re-emits it as `filesDropped`; without it, drops on the view are ignored (drops on
  the tabs still work). **Closed:** `KScope::slotDropEvent()` decodes with
  `QMimeData::urls()` and opens local files only
  ([behaviour changes](main-window.md#behaviour-changes)).
- **Editor popup. Closed:** the XMLGUI container named by
  `Config().getEditorPopupName()` and the `window` container are found with
  `qobject_cast<QMenu*>`; a missing container logs a warning
  ([window structure](main-window.md#window-structure)).
- **`QueryWidget`. Closed:** it uses the `QTabWidget` API of `TabWidget` (table above).

## Logging

| Category                   | Class              | Logs                                                                                                                                                      |
|----------------------------|--------------------|-----------------------------------------------------------------------------------------------------------------------------------------------------------|
| `kscope.editor.manager`    | `EditorManager`    | Documents created and removed, modified-on-disk flag; no KTextEditor or failed document creation (warnings)                                               |
| `kscope.editor.page`       | `EditorPage`       | Open, save, close aborted, bookmarks, layout and tag list, cursor, tab width, missing `dropEventPass`; open failure and cancelled load or save (warnings) |
| `kscope.editor.tabs`       | `EditorTabs`       | Icons, pages added and closed, current page, Close All, bookmarks applied, Window menu, drags                                                             |
| `kscope.editor.completion` | `SymbolCompletion` | Queries, local filtering, list shown, insertion, auto-completion started, skipped or cancelled; no view (warning)                                         |
| `kscope.app.tabwidget`     | `TabWidget`        | List icon, list menu, drag start                                                                                                                          |

Document text is never logged. All categories log `QtInfoMsg` and above by default. To
see the debug messages:

```sh
QT_LOGGING_RULES="kscope.editor.*.debug=true" QT_FORCE_STDERR_LOGGING=1 \
    build/tests/tst_editor
```

## Tests

| CTest name   | Label  | Source                          | Checks                                                                                             |
|--------------|--------|---------------------------------|----------------------------------------------------------------------------------------------------|
| `editor`     | `port` | `tests/port/tst_editor.cpp`     | Editor manager, editor pages and symbol completion on a real KTextEditor 6 document (27 functions) |
| `editortabs` | `port` | `tests/port/tst_editortabs.cpp` | Tab widget and editor tabs (17 functions)                                                          |

`tst_editor` functions:

| Function                                                            | Baseline               |
|---------------------------------------------------------------------|------------------------|
| `managerAddRemove`, `managerWarnFlag`                               |                        |
| `openFile`                                                          | BL-100                 |
| `cursorRoundTrip`, `cursorTabColumns`, `cursorBeyondEnd`            | BL-124, BL-125, BL-162 |
| `wordAndSelection`                                                  | BL-046                 |
| `bookmarks`                                                         | BL-111, BL-163         |
| `readOnly`                                                          | BL-116, BL-117         |
| `modifiedAndUndo`                                                   | BL-118                 |
| `saveEmitsFileSaved`                                                | BL-022, BL-104         |
| `newFileSave`, `tabWidth`, `gotoLine`                               |                        |
| `layoutSignals`, `tagSortSignal`                                    | BL-105, BL-107         |
| `tagHighlight`                                                      | BL-106                 |
| `contextMenu`                                                       | BL-149                 |
| `completionModelData`, `completionInsert`, `completionPrefixFilter` | BL-108                 |
| `completionMessages`                                                | BL-109                 |
| `autoCompletion`, `cursorMoveAborts`                                | BL-110                 |
| `dropSignal`                                                        | BL-123                 |

`tst_editortabs` functions:

| Function                                                             | Baseline               |
|----------------------------------------------------------------------|------------------------|
| `tabListMenu`, `tabDragSignal`                                       |                        |
| `captionsAndIcons`                                                   | BL-100, BL-117         |
| `newFileCaption`                                                     |                        |
| `modifiedIcon`                                                       | BL-118                 |
| `windowMenu`, `goLeftRight`                                          | BL-122                 |
| `editorChangedSignals`, `closeRequested`, `closePageDeletesDocument` |                        |
| `bookmarksAndSession`                                                | BL-111, BL-162, BL-163 |
| `closeAllPrompt`, `closeAllStopsOnFailure`                           | BL-119                 |
| `toggleTagList`                                                      | BL-107                 |
| `dropUrls`                                                           | BL-123                 |

Both tests run on the `offscreen` platform with `QStandardPaths` test mode, so
KTextEditor reads no user configuration. They open temporary copies of
`tests/baseline/sample/src/main.c` and `shapes.c`. Message boxes are answered by the
test. `tests/port/fixtures/fake-ctags.sh` stands in for ctags: it prints the file named
by `KSCOPE_FAKE_CTAGS_OUT` (`tests/baseline/fixtures/ctags/src_main.c.out`). Completion
queries run `fake-cscope.sh` on `tests/port/fixtures/editor/complete-log.out` (two
`log_` symbols plus a duplicate) and `complete-none.out` (`cscope: 0 lines`).
`dropSignal` is skipped when the installed KTextEditor has no `dropEventPass` signal;
with KTextEditor 6.33 it passes.

```sh
ctest --test-dir build -R "^editor" --output-on-failure
```

## See also

- [Call graph → Qt 6](call-graph.md): the previous milestone, same settings pattern
- [Item views → Qt 6](item-views.md): the tag list (`CtagsList`) and `QueryView`
- [Tool backends → Qt 6](backends.md): `CtagsFrontend` and `CscopeFrontend`
- [Building the Qt 6 port](building.md): tests and the `kscope` target state
- [KDE 3 API inventory](kde-api-inventory.md): the resolved KDE 3 editor APIs
- [Configuration & preferences → Qt 6](configuration.md): the next milestone; where the
  settings come from
- [Main window & actions → Qt 6](main-window.md): the window around the editor tabs
