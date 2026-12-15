# Item views → Qt 6

How the "Item views port" milestone moved the `QListView`-based views of 1.6.2 to Qt 6
item views. Sorting and filtering keep the 1.6.2 behaviour, and so do the saved
query-page and call-tree formats. List colours, fonts and icons no longer come from
`Config()`; the application passes them in.

## Scope

| What                                                                                                                                                                            | State after this milestone                                                             |
|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|----------------------------------------------------------------------------------------|
| `SearchList`, `QueryView`, `QueryResultsMenu`, `QueryViewDriver`, `QueryPageBase`, `QueryPage`, `HistoryView`, `HistoryPage`, `TreeWidget`, `FileList`, `FileView`, `CtagsList` | Ported; compiled in `kscope_ported`                                                    |
| `BookmarksDlg`, `QueryViewDlg`, `MakeDlg`, `ProjectFilesDlg`, `SymbolDlg` (dialogs on these views)                                                                              | Ported; compiled in `kscope_ported`                                                    |
| `src/listprefs.h` (new)                                                                                                                                                         | `ListPrefs`, `applyListPrefs()`, `enableSortOnHeaderClick()`, `fitColumnsToContents()` |
| `PrefColor`, `PrefFont`                                                                                                                                                         | Item code ported, not compiled: `kscopeconfig.h` (`KDockWidget`)                       |
| `dotparse.ypp`                                                                                                                                                                  | Compiled by the [Call graph port](call-graph.md#saved-call-tree-files)                 |
| `KScope`, `EditorPage`, `KScopeConfig`                                                                                                                                          | Settings and icon calls added (below), not compiled yet                                |

The milestone adds 17 sources to `KSCOPE_PORTED_SRCS`: 36 of 60 sources are now
ported (19 before). No compile unit of the `kscope` target stops at a Qt 3 widget
class any more; see [building.md](building.md#why-the-kscope-target-fails-today).

`calltreedlg.h` no longer includes `<qlistview.h>`: the
[Call graph port](call-graph.md) ported and compiled `CallTreeDlg`.

## Class mapping

| 1.6.2 class / base                                                                   | Qt 6 class / base                                             |
|--------------------------------------------------------------------------------------|---------------------------------------------------------------|
| `QListView` (all lists)                                                              | `QTreeWidget`                                                 |
| `QListViewItem` subclasses (`QueryViewItem`, `CtagsListItem`, colour and font items) | `QTreeWidgetItem` subclasses with `operator<`                 |
| `HistoryItem`                                                                        | removed; history rows are plain `QueryViewItem`s              |
| `KFileTreeView` + `KFileTreeBranch`                                                  | the form's `QTreeView` + `QFileSystemModel` + `FileTreeProxy` |
| `QVBox` (`SearchList`), `QHBox` (`QueryPageBase`)                                    | `QWidget` with `QVBoxLayout` / `QHBoxLayout`, margins 0       |
| `QPopupMenu` (`QueryResultsMenu`)                                                    | `QMenu` with `QAction` members, same entries and order        |
| `ListToolTip` (`QToolTip` subclass)                                                  | viewport event filter calling `QToolTip::showText()`          |
| `KMessageBox`, `KFileDialog`, `KColorDialog`, `KFontDialog`                          | `QMessageBox`, `QFileDialog`, `QColorDialog`, `QFontDialog`   |

`FileTreeProxy` (in `fileview.h`) is a `QSortFilterProxyModel`. Among the entries of
the root's parent directory it accepts only the root directory, so the tree shows the
root as its single top node, as `KFileTreeView` did. `FileView::setRoot()` sets the
model's root path to that parent and expands the root node. `QFileSystemModel` reads
directories lazily, when a shown view lays them out.

## API mapping for item code

| Qt 3                                                           | Qt 6                                                                       |
|----------------------------------------------------------------|----------------------------------------------------------------------------|
| `firstChild()`, `nextSibling()`                                | `topLevelItem(i)`, `child(i)`, `childCount()`                              |
| `QListViewItemIterator`                                        | `QTreeWidgetItemIterator`                                                  |
| `setOpen(b)`                                                   | `setExpanded(b)`                                                           |
| `setExpandable(b)`                                             | `setChildIndicatorPolicy(ShowIndicator / DontShowIndicator)`               |
| `setSortColumn(-1)`                                            | `setSortingEnabled(false)`                                                 |
| `setSortColumn(columns() + 1)` (unsorted until a header click) | `enableSortOnHeaderClick()` in `listprefs.h`                               |
| `compare()`                                                    | `operator<()`                                                              |
| `findItem(s, col, flags)`                                      | `findItems(s, flags, col)`; `SearchList::findItem()` keeps the 1.6.2 order |
| `setColumnWidthMode(col, Manual)` + `setColumnWidth(col, 0)`   | `setColumnHidden(col, true)`                                               |
| column width mode `Maximum` (the default)                      | `fitColumnsToContents()` in `listprefs.h`                                  |
| `setPaletteBackgroundColor`, `setPaletteForegroundColor`       | `QPalette::Base` / `QPalette::Text` (`applyListPrefs()`)                   |

`SearchList::findItem()` searches case-insensitively, starting at the current item and
wrapping: an exact match wins over a prefix match, and a prefix match over a substring
match. Up and Down in the edit box move between rows that start with the typed text.

`fitColumnsToContents()` gives query results, call trees, the file list, the tag list and
the Project Files list the column widths of 1.6.2: a column is as wide as its title and
its longest entry, grows when longer entries arrive, and never shrinks by itself. A list
that is too narrow for its columns scrolls sideways.

## Settings without `Config()`

The ported views never read `Config()` (feature modules do not; see
[configuration.md](configuration.md#settings-flow)), so they read their settings from
static defaults. `applyPrefs()` keeps its zero
arguments, so callers that are not ported yet stay unchanged.

| Setter                                               | Sets                                             |
|------------------------------------------------------|--------------------------------------------------|
| `QueryPageBase::setDefaultPrefs(ListPrefs)`          | Query and history page colours and font          |
| `FileList::setDefaultPrefs(ListPrefs)`               | File list colours and font                       |
| `FileList::setAutoSortFiles(bool)`                   | Sort by File (on) or `cscope.files` order (off)  |
| `CtagsList::setDefaultPrefs(ListPrefs)`              | Tag list colours and font                        |
| `CtagsList::setDefaultSortOrder(int, Qt::SortOrder)` | Initial sort column and order of new tag lists   |
| `CtagsList::setTypeIcons(QList<QIcon>)`              | Tag type icons, indexed by `CtagsList::TypeIcon` |
| `FileView::setTabIcons(QIcon, QIcon)`                | Icons of the File List and File Tree tabs        |
| `SymbolDlg::setFastProfile(bool)`                    | Fast or normal system profile for the hint list  |

The callers, which compile with the milestones that port them:

- `KScope::applyViewSettings()` fills the setters from `Config()`. The constructor calls
  it after `applyBackendSettings()`, and `slotApplyPref()` calls it after preferences
  change.
- After `Pixmaps().init()`, the `KScope` constructor passes the tag type icons and the
  file view tab icons. Icons are passed in because `KScopePixmaps` belongs to the
  "i18n, docs & packaging" milestone.
- A click on a tag list header emits `CtagsList::sortOrderChanged(int, Qt::SortOrder)`.
  `KScope` stores it with `Config().setCtagSortOrder()`; `EditorPage` forwards it as
  `tagSortOrderChanged` ([details](editor.md#settings-without-config)).
- `KScopeConfig::ctagSortToColumn()` and `columnToCtagSort()` convert between the stored
  `CtagSort` value and a column and order.

## Behaviour changes

| Change                                                                                                                                                    | Reason                                                |
|-----------------------------------------------------------------------------------------------------------------------------------------------------------|-------------------------------------------------------|
| Null-pointer crashes of 1.6.2 are guarded: hint list cleared while a row is current, call-tree save without a root, PageUp/PageDown at the ends of a list | 1.6.2 dereferenced a null item in these cases         |
| The Copy entries of the results menu are translatable                                                                                                     | 1.6.2 set them as untranslated string literals        |
| The file tree shows platform icons and lists directories first                                                                                            | `QFileSystemModel` replaces `KFileTreeView`           |
| Rows of a loaded (locked) query page sort Line numerically, like live results                                                                             | 1.6.2 compared loaded rows as text                    |
| Message boxes use `QMessageBox` with Qt's standard button texts                                                                                           | `KMessageBox` is not in the KF6 allow-list (ADR-0001) |

## Logging

| Category                   | Class                                       | Logs                                                                                          |
|----------------------------|---------------------------------------------|-----------------------------------------------------------------------------------------------|
| `kscope.app.searchlist`    | `SearchList`                                | Searches, key navigation, item selection and activation                                       |
| `kscope.query.view`        | `QueryView`                                 | Records added, sorting suspended and resumed, filter, Show All, Find Definition, removed rows |
| `kscope.query.resultsmenu` | `QueryResultsMenu`                          | Menu shown for a column, the chosen action                                                    |
| `kscope.query.driver`      | `QueryViewDriver`                           | Query start and finish, signals that arrive after the view is destroyed (warning)             |
| `kscope.query.viewdlg`     | `QueryViewDlg`                              | Query start, dialog shown, line requested                                                     |
| `kscope.query.page`        | `QueryPageBase`, `QueryPage`, `HistoryPage` | Page created, save and load, bad files (warning), history duplicates and truncation           |
| `kscope.query.symbol`      | `SymbolDlg`                                 | Hint queries, hints added, duplicates skipped                                                 |
| `kscope.calltree.tree`     | `TreeWidget`                                | Mode, root, node queried and finished, save, save without a root (warning)                    |
| `kscope.make`              | `MakeDlg`                                   | Make start, error records, failure to run (warning), close prompt answer                      |
| `kscope.editor.bookmarks`  | `BookmarksDlg`                              | Bookmark selected                                                                             |
| `kscope.editor.ctags`      | `CtagsList`                                 | Default settings, tags loaded, sort order changed, line lookup                                |
| `kscope.project.filelist`  | `FileList`, `FileView`                      | Default settings, auto-sort, root, file requested, tree root, directory activation ignored    |
| `kscope.project`           | `ProjectFilesDlg`                           | Dialog loaded, files added and scanned, filter, files removed, empty scan (warning)           |

All categories log `QtInfoMsg` and above by default. To see the debug messages:

```sh
QT_LOGGING_RULES="kscope.query.*=true;kscope.project.*=true" kscope
```

## Tests

| CTest name   | Label  | Source                          | Checks                                                                                                                                                                                                                                                                                               |
|--------------|--------|---------------------------------|------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `queryviews` | `port` | `tests/port/tst_queryviews.cpp` | Query results from a cscope fixture, numeric Line sort, unsorted while running, filter and Show All, 0 and 1 results, next/previous, copy, saved page bytes and load, colours and font, history order, truncation, duplicates and no sorting, lazy call tree, call-tree save format, make error list |
| `lists`      | `port` | `tests/port/tst_lists.cpp`      | Search order and keys, file list root and both sort modes, file tree on `tests/baseline/sample`, project files Remove Directory / Remove Tree and filter, tag list from a ctags fixture with icons and `gotoLine()`, remembered tag sort, symbol hints                                               |

Both run on the `offscreen` platform. The query driver tests feed the recorded output
to an injected front-end. Widgets that start their own cscope run
`tests/port/fixtures/fake-cscope.sh`, which prints the file named by
`KSCOPE_FAKE_CSCOPE_OUT` and logs each call to `KSCOPE_FAKE_CSCOPE_LOG`.

Real fixtures used:

- `tests/baseline/fixtures/cscope/query-L0-log_msg.out` (8 records)
- `tests/baseline/fixtures/cscope/query-L2-run_app.out` (9 records)
- `tests/baseline/fixtures/ctags/src_main.c.out` (7 tags)

```sh
ctest --test-dir build -R "queryviews|lists" --output-on-failure
```

## See also

- [Designer forms → Qt 6](designer-forms.md): the forms these views are placed on
- [Building the Qt 6 port](building.md): the ported library, the `kscope` blockers
- [Qt 3 core types → Qt 6](qt3-core-types.md): the core-type rules the code follows
- [Configuration & preferences → Qt 6](configuration.md): where the settings come from
