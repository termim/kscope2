# Lists and query pages

All lists of KScope2 are `QTreeWidget`s, except for the file tree, which is a `QTreeView`
on a `QFileSystemModel`.

| Class                      | What it shows                                                                            |
|----------------------------|------------------------------------------------------------------------------------------|
| `SearchList`               | A list with an edit field that searches it; base of `FileList` and `CtagsList`           |
| `FileList`                 | The files of the project                                                                 |
| `FileView`                 | The file list and the file tree on two tabs                                              |
| `CtagsList`                | The tags of the current file                                                             |
| `QueryView`                | Query results, with a filter; base of `HistoryView` and `TreeWidget`                     |
| `TreeWidget`               | A tree of functions or classes ([call trees](call-graph.md))                             |
| `QueryPage`, `HistoryPage` | A page of the query window; both can be saved ([format](formats.md#4-saved-query-pages)) |
| `QueryWidget`              | The query window: pages on tabs, page menu, lock and close                               |
| `QueryViewDriver`          | Runs a query of cscope or of the class data, and adds the records to a view              |
| `QueryResultsMenu`         | The context menu of query results                                                        |
| `SearchResultsDlg`         | The filter dialogue of a `QueryView`                                                     |
| `FilterButton`             | The button with the funnel on a tab: opens the filter dialogue or removes the filters    |
| `FindBar`                  | Finds text in the output of make                                                         |

Dialogues with such lists are `QueryViewDlg`, `SymbolDlg`, `BookmarksDlg`, `MakeDlg` and
`ProjectFilesDlg`.

## Behaviour

- **Sorting.** Items compare in `operator<()`, so that line numbers sort as numbers. Query
  results keep the order of cscope until the user clicks a header
  (`enableSortOnHeaderClick()`), and sorting is suspended while a query runs. History
  pages are never sorted.
- **Column widths.** `fitColumnsToContents()` makes a column as wide as its title and its
  longest entry. It grows when longer entries arrive and does not shrink by itself. A list
  that is too narrow scrolls sideways.
- **File paths.** The file list and all `QueryView`s (query results, history, call trees,
  make errors, Global Bookmarks) show paths under the source root relative to it, using
  `ProjectBase::relativePath()`. Other paths stay absolute. Only the shown text is
  shortened: `FileList` keeps the path as item data, and a `QueryView` shortens it in a
  delegate, so `text(1)`, saved files and requests to open a file have the stored path.
  Tool-tips and Copy File give the absolute path. The filter matches the path as shown.
- **Filters.** A `QueryView` keeps a list of `QueryFilter`s (`src/query/queryfilter.h`),
  and a top-level row must pass all of them. Rows that are added later are filtered, too.
  `clear()` keeps the filters, so that they survive Refresh and a new run of make.
  `clearFilters()` removes them: Show All, a new query on the page, and a new root of a
  tree. `AllColumns` searches every column that is not hidden. No filter hides the row "No
  results" (`markNoResults()`).
- **Preview.** While the filter dialogue is open, `SearchResultsDlg::edited()` reports
  each change 150 ms after the last key. `QueryView` then applies the edited filter on top
  of the others. OK adds it to the list, and Cancel drops it. An invalid pattern is not
  reported, so the rows stay. A single result does not open its file while the dialogue is
  open or if a filter hides it.
- **Filter button.** `FilterButton` follows `QueryView::filterChanged()`, as menus and new
  queries change the filters, too. `FilterButton::addToTab()` puts it on the side of the
  tab that has no close button, inside a plain widget: Breeze paints a background behind
  tool buttons that are direct children of a tab bar. A button on a tab does not select
  the tab, so its owner does that on `aboutToAct()`. It must not do so on `pressed()`: a
  tab that is cut off would scroll away from the pointer, and the click would be lost.
  The find button of the Make window and the
  [preview button](editor.md#markdown-preview) of the editor tabs use `addToTab()`, too.
  The editor tabs also pass a widget to show before the button. Set the tool tips of these
  buttons with `setHelp()`: it also sets the accessible name, as a screen reader finds no
  name for a button without a text.
- **Icons of the file list.** The first column shows the same icons as the file tree:
  `FileView` gives the list the icon provider of the tree's `QFileSystemModel`. The list
  does not take the icons from the tree itself, which reads only opened directories. An
  item looks up its icon when the view first asks for it, and keeps it. Finding the type
  may read the file, so doing this for all files would slow down opening a large project.
  An item also gives the size of its icon (`Qt::SizeHintRole`). Otherwise fitting the
  columns would look up about the first 1000 icons, and not only those of the visible
  rows. `setRoot()` forgets the icons, as relative paths then mean other files. Without an
  icon theme the column is empty. It is sorted by the extension, which is kept as item
  data.
- **Searching.** `SearchList::findItem()` ignores the case, starts at the current item and
  wraps around. An exact match wins over a match at the start, and that over a match
  inside the text. Up and Down in the edit field move between the rows that start with the
  text.
- **File tree.** `FileTreeProxy` hides everything beside the root directory, so that the
  root is the single top node. `QFileSystemModel` reads a directory only when it is shown.
  The model includes hidden files, and the proxy leaves them out. If the model did, it
  would drop a hidden root directory (such as `.cscope`) as soon as the directory changes.
  The proxy also sorts directories before files; the order of the model has no effect.
  The context menu `tree_menu` changes both: `setShowHidden()` filters again, and
  `setDirsFirst()` sorts again and keeps open nodes open.
  If the tree cannot show the root, `FileView::treeProblem()` finds the reason, which is
  shown above the tree and logged.
- **Menu of the file tree.** `FileView::slotTreeMenu()` shows the commands that fit to the
  clicked item, which can be a directory, an image or another file. Each command only
  emits a signal with the path; `KScope` does the work. The signals are
  `updateDirRequested()`, `imageRequested()`, `sourceRequested()`,
  `imageProgramRequested()`, `extEditorRequested()` and `folderRequested()`.
- **Opening files.** `FileView::fileRequested()` reports a file chosen in the list, and
  `treeFileRequested()` one chosen in the tree. `KScope` shows images only for the latter.
- **Images.** The functions of `ImageFile` (`src/project/imagefile.h`) find out by the
  MIME type whether a file is an image, and whether it is also text. SVG inherits
  `text/plain`, but the types of XPM and XBM do not, although these files are C source
  code, so they are named in the code. `canShow()` asks `QImageReader`, which knows the
  installed plugins.
- **Saved pages.** `QueryWidget::loadPages()` keeps the files of the pages, so that they
  are not lost in a crash, and remembers their names. `savePages()` saves a loaded page
  under its old name and deletes the files that are no longer needed. `QueryPage::clear()`
  forgets the name, as a new query has nothing to do with the old file. If a loaded page
  cannot be saved, its previous file stays in the session. `loadPages()` returns the names
  of files that exist but cannot be read; they are neither loaded nor deleted.
- **Records as JSON.** `QueryView::toJsonRecord()` and `addJsonRecord()` convert an item,
  for query pages and call trees. `QueryPageBase` reads and writes the files;
  `readProperties()` and `writeProperties()` of the page classes add what is not a record.
  `HistoryPage` adds the records from the last to the first, since `HistoryView` inserts
  each at the top.
- **Make errors.** `MakeDlg` sets the fixed font of the system for its output and its list
  of errors. The fonts of the preferences do not apply to them.
- **Find bar.** The current match of `FindBar` (`src/make/findbar.h`) is the selection of
  the output. The search starts 150 ms after the last key, or at once with Next, Previous
  and Enter. The other matches are extra selections, but only in the visible lines, as
  the output can be very long. They are renewed after scrolling, a new size, new output
  and a new palette, once per pass of the event loop. `MakeDlg::appendOutput()` keeps the
  selection and the scroll position, because `QTextBrowser::append()` makes a selection
  longer that ends at the end of the text. Escape closes the bar; its shortcut is enabled
  only while the bar is open.
- **Call trees** query a function when its node is opened for the first time.
- **Sources of a query.** `QueryViewDriver` runs `ClassQuery` for the types 20 to 23
  ([class data](front-ends.md#class-data)), and cscope for all others.
  `QueryViewDriver::ensureSource()` tells whether the source of a type is available, and
  otherwise lets the user know. Callers that change something visible ask it first.
  A new query replaces a running one: the driver waits for the end of a killed cscope
  process, and drops the results of old class queries by their number. If the class data
  cannot be read, the view stays as it is.
- **First column.** `QueryView::setNameKind()` sets its title and the name in Copy
  Function: Function, Class or Member, depending on the query.
- **Find Definition** in the results of a class query looks for the last part of the name,
  as cscope knows no full names.
- **Symbol dialogue.** `SymbolDlg` has its own numbers of types, in the order of its list.
  `SymbolDlg::getQueryType()` translates them; call graph and class hierarchy have no
  query type. Hints and the sub-string search are done by cscope, so they are disabled
  for classes.

The helpers are in `src/app/listprefs.h`.

## Settings

The lists do not read the configuration. `KScope::applyViewSettings()` passes the settings
to static setters at start-up and after the preferences change; see
[Settings flow](configuration.md#settings-flow). The setters of `FileView` are not static;
`KScope::applyTreeSettings()` passes the options of the tree.

| Setter                                               | Sets                                                                           |
|------------------------------------------------------|--------------------------------------------------------------------------------|
| `QueryPageBase::setDefaultPrefs(ListPrefs)`          | Colours and font of query and history pages                                    |
| `FileList::setDefaultPrefs(ListPrefs)`               | Colours and font of the file list                                              |
| `FileList::setAutoSortFiles(bool)`                   | Sort by File, or keep the order of `cscope.files`                              |
| `CtagsList::setDefaultPrefs(ListPrefs)`              | Colours and font of the tag list                                               |
| `CtagsList::setDefaultSortOrder(int, Qt::SortOrder)` | Sort column and order of new tag lists                                         |
| `CtagsList::setTypeIcons(QList<QIcon>)`              | Icons of the tag types, by `CtagsList::TypeIcon`                               |
| `FileView::setTabIcons(QIcon, QIcon)`                | Icons of the File List and File Tree tabs                                      |
| `FileView::setDirsFirst(bool)`                       | Directories before files in the file tree                                      |
| `FileView::setShowHidden(bool)`                      | Hidden files in the file tree                                                  |
| `FileView::setExtEditorEnabled(bool)`                | Whether the menu of the tree can open the external editor                      |
| `FileView::setUpdateEnabled(bool)`                   | Whether the menu of the tree can update the file list; false without a project |
| `QueryWidget::setTabIcons(QIcon, QIcon)`             | Icons of unlocked and locked query pages                                       |
| `FilterButton::setIcons(QIcon, QIcon)`               | Icons of the filter button without and with a filter                           |
| `MakeDlg::setFindIcon(QIcon)`                        | Icon of the find button of the Make window                                     |
| `QueryWidget::setBriefCaptions(bool)`                | Short captions of query pages                                                  |
| `SymbolDlg::setFastProfile(bool)`                    | Whether the hint list starts by itself                                         |

The source root is not a setting but belongs to the project. `KScope::setSourceRoot()`
passes it to `FileView::setRoot()` and the static `QueryView::setSourceRoot()` when a
project is opened, its properties change, or it is closed (then the root is empty).
The texts of earlier filters also belong to the project: `KScope` calls
`SearchResultsDlg::resetHistory()` when it is closed.

When the user clicks a header of the tag list, `CtagsList::sortOrderChanged()` reports the
new order. `EditorPage` forwards the signal and `KScope` stores the order. In the same
way, `FileView::dirsFirstChanged()` and `hiddenShownChanged()` report the options chosen
in the menu of the file tree.

## Logging

| Category                     | Messages                                                                         |
|------------------------------|----------------------------------------------------------------------------------|
| `kscope.app.searchlist`      | Searches, keys, selected items                                                   |
| `kscope.query.view`          | Records added, sorting, filter, source root, removed rows                        |
| `kscope.query.filterbutton`  | Clicks and state of the filter buttons                                           |
| `kscope.query.searchresults` | The filter dialogue: changes, accepted settings, history                         |
| `kscope.query.resultsmenu`   | Menu shown, chosen action                                                        |
| `kscope.query.driver`        | Start and end of queries                                                         |
| `kscope.query.viewdlg`       | Queries of the results dialogue                                                  |
| `kscope.query.page`          | Pages created, saved and loaded, names used again, bad files, history            |
| `kscope.query.widget`        | Pages added, closed and loaded, page menu, files kept or removed                 |
| `kscope.query.symbol`        | Hint queries                                                                     |
| `kscope.calltree.tree`       | Nodes queried, trees saved and loaded, items with a bad level                    |
| `kscope.make`                | Start of make, errors, failures to run, menu of the tabs                         |
| `kscope.make.findbar`        | Find bar opened and closed, searches, number of highlights                       |
| `kscope.editor.bookmarks`    | Selected bookmark                                                                |
| `kscope.editor.ctags`        | Tags loaded, sort order, search for the current line                             |
| `kscope.project.filelist`    | Settings, sorting, root directory, tree menu with path and kind of item, options |
| `kscope.project`             | The Project Files dialogue                                                       |

## Tests

| Test          | Source                      | Checks                                                                                                                                                     |
|---------------|-----------------------------|------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `queryviews`  | `tests/tst_queryviews.cpp`  | Results, sorting, filter, next and previous, copy, relative paths, saved pages, class queries, history, call trees, make errors and their filter, find bar |
| `querywidget` | `tests/tst_querywidget.cpp` | Pages, captions (also of class queries), lock, closing, page menu, filter buttons, saved pages and their files                                             |
| `lists`       | `tests/tst_lists.cpp`       | Search order and keys, file list and tree, kinds of images, relative paths, project files, tag list, symbol hints                                          |

Widgets that start cscope themselves run `tests/fixtures/fake-cscope.sh` in these tests.
It prints the file named by `KSCOPE_FAKE_CSCOPE_OUT` and writes each call to
`KSCOPE_FAKE_CSCOPE_LOG`.

## See also

- [Tool front-ends](front-ends.md): where the records come from
- [Forms and dialogs](forms.md): the forms with these lists
- [Main window](main-window.md): the docks with the query window and the file list
