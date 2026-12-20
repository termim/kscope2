# Call trees and call graphs

A call tree window shows the functions called by a function, the functions that call it,
and a graph of both. Graphviz `dot` computes the layout of the graph. A
[class hierarchy](#class-hierarchies) window shows the children and parents of a class.

| Class                    | Task                                                                 |
|--------------------------|----------------------------------------------------------------------|
| `CallTreeManager`        | Keeps the open windows, saves and loads them with the project        |
| `CallTreeDlg`            | The window with its three views and the toolbar                      |
| `ClassTreeDlg`           | The window with the hierarchy of a class                             |
| `SavedTreeDlg`           | Base of both windows: their file, closing                            |
| `GraphWidget`            | The graph, a `QGraphicsView` that owns its scene                     |
| `GraphNode`, `GraphEdge` | Items of the graph: a function, and a call                           |
| `TreeWidget`             | A tree of functions (called, calling) or classes (parents, children) |
| `GraphPrefDlg`           | The graph preferences dialogue                                       |
| `ProgressDlg`            | Progress of queries and of the layout                                |

## Drawing

1. `GraphWidget::draw()` writes the graph to a temporary file in the dot language.
2. `DotTool` runs `dot -Tplain` on it and reports the size of the graph, the rectangle
   of each node and the curve of each edge.
3. The items get their positions, and the view is updated.

- The widget owns the nodes and a node owns the edges that leave it. The nodes are deleted
  before the scene.
- `GraphWidget::write()` writes nodes and edges in the order of their names. The layout
  depends on this order and the order of a `QHash` is different in every process, so the
  same graph would otherwise look different after each start.
- A call of `draw()` while dot is running is repeated when dot has finished.
- If dot does not start, the view stays usable and a warning is logged. If dot has not
  passed its check, it is not started; `KScope` tells the user once per run.
- While cscope is not available, the queries of the graph are refused without "too many
  results", and the entries that open a call list show a message and no list
  ([availability](front-ends.md#availability)).
- dot gets the resolution of the widget. Zoom is the transformation of the view.
- An edge is hit within 6 pixels of its curve, or on its arrow head.
- A function with more calls than the maximal node degree gets one multi-call node instead
  of the separate calls.

The menus and their actions have object names, which the tests use:

| Menu                 | Actions                                                                                                        |
|----------------------|----------------------------------------------------------------------------------------------------------------|
| `graphNodeMenu`      | `showCalled`, `listCalled`, `hideCalled`, `showCalling`, `listCalling`, `hideCalling`, `findDef`, `removeNode` |
| `graphMultiCallMenu` | `multiCallList`, `multiCallRemove`                                                                             |
| `graphEdgeMenu`      | `openCall`                                                                                                     |

## Settings

These classes do not read the configuration. `KScope::applyViewSettings()` passes the
settings to static setters ([Settings flow](configuration.md#settings-flow)). The colours
are those of the [theme](main-window.md#colour-theme); `AppTheme::graphPrefs()` selects
them.

- `GraphWidget::applyPrefs()` gives an open graph the new colours without a new layout,
  so it neither starts dot nor moves anything. `CallTreeManager::applyPrefs()` calls it
  for all windows when the theme changes.
- The font applies to open graphs at their next draw, as it changes the size of the nodes.

| Setter                                     | Default                                                                                 |
|--------------------------------------------|-----------------------------------------------------------------------------------------|
| `GraphWidget::setDefaultPrefs(GraphPrefs)` | Background `#c0c0c0`, nodes `#c0ff80`, text and lines black, multi-call nodes `#ff8000` |
| `GraphWidget::setOrientation(QString)`     | `TB` (top to bottom); also `LR`, `BT` and `RL`                                          |
| `GraphWidget::setMaxNodeDegree(int)`       | 10                                                                                      |
| `CallTreeDlg::setDefaultView(int)`         | 0: graph; 1: called functions; 2: calling functions                                     |
| `CallTreeDlg::setIcons(CallTreeIcons)`     | No icons                                                                                |

Changes that the user makes in a window are reported by signals. `CallTreeManager`
forwards them and `KScope` stores the new values:

| Signal                        | Stored with                             |
|-------------------------------|-----------------------------------------|
| `defaultViewChanged(int)`     | `Config().setDefGraphView()`            |
| `maxNodeDegreeChanged(int)`   | `Config().setGraphMaxNodeDegree()`      |
| `orientationChanged(QString)` | `Config().setGraphOrientation()`        |
| `fontsRequested()`            | Opens the preferences on the Fonts page |

## Saved call trees

Open windows are saved with the project as JSON
([format](formats.md#5-saved-call-trees-and-call-graphs)). `SavedTreeDlg::load()` and
`store()` use `SessionFile` for all kinds of windows; `TreeWidget` and `GraphWidget`
convert their contents with `toJson()` and `fromJson()`.

- `SavedTreeDlg::store()` writes the file. A new window gets a name from
  `SessionFile::freeName()`, and a restored one uses its file again. If writing fails, a
  restored window stays in the session with its previous file.
- `fromJson()` checks everything before it changes the widget, and returns `false` for bad
  contents.
- A tree is a flat list of items with their levels. `TreeWidget` reads and writes it with
  a list of open items instead of recursion, so that the depth of a tree is not limited.
- An item is queried when it is opened for the first time, also after loading.
  `TreeWidget::isQueried()` decides whether its calls are known.
- Files that are missing, damaged or of an older version are logged and dropped from the
  session. The files themselves stay. `CallTreeManager::loadOpenDialogs()` and
  `loadClassDialogs()` return the names of those that exist, and `KScope` shows them in a
  dialogue, where the user can [delete them](formats.md#files-that-cannot-be-loaded).
- `GraphWidget::addNode()` knows multi-call nodes by the form of their names, so that they
  work again after loading.
- The file is deleted when the user closes the window.

Save As writes the graph as a dot file, which KScope2 does not read again.
`Encoder::quoteName()` puts names that are not C identifiers in quotes for dot.

## Class hierarchies

`ClassTreeDlg` shows the children of a class, or its parents, in two `TreeWidget`s. It has
no graph. The classes come from the [class data](front-ends.md#class-data), so the window
needs neither cscope nor dot.

- `SavedTreeDlg` is the base of `CallTreeDlg` and `ClassTreeDlg`: it loads and stores the
  file, deletes it when the user closes the window, and has the signals `lineRequested()`
  and `closed()`. A subclass reads and writes the contents.
- `TreeWidget::setMode()` selects the query: called or calling functions, parents or
  children.
- The root is queried with the text of the user, so it can stand for several classes with
  the same last name, and ignores the case if the user chose that. The classes below have
  their full names and are queried with a leading `::`, which keeps such classes apart
  (`TreeWidget::queryText()`).
- A level is queried when it is opened. Classes that inherit from each other in a circle,
  as in damaged code, are therefore no problem.
- A restored window shows what was saved and runs no query while the project opens, as the
  class data may not exist yet.
- `CallTreeManager` keeps the windows of both kinds in one list, but saves and loads them
  separately (`saveClassDialogs()`, `loadClassDialogs()`).

## Logging

| Category                    | Messages                                                                               |
|-----------------------------|----------------------------------------------------------------------------------------|
| `kscope.calltree.graph`     | Nodes, drawing, zoom, rotation, queries, graphs loaded; failures of dot and of exports |
| `kscope.calltree.dlg`       | Load, store, export, view; files with bad contents                                     |
| `kscope.calltree.classtree` | Class hierarchies: root, view, loading; files with bad contents                        |
| `kscope.calltree.manager`   | Number of windows, windows saved, files kept, dropped or unreadable                    |
| `kscope.app.progress`       | Progress dialogue                                                                      |

## Tests

| Test        | Source                    | Checks                                                                                                                                        |
|-------------|---------------------------|-----------------------------------------------------------------------------------------------------------------------------------------------|
| `callgraph` | `tests/tst_callgraph.cpp` | Items, layout from recorded and real dot output, menus, tooltips, zoom, rotation, export, saved graphs, colours, new colours without a layout |
| `calltree`  | `tests/tst_calltree.cpp`  | Saving and loading any name and text, old and bad files, opening restored trees, views, windows, preferences, progress                        |
| `classtree` | `tests/tst_classtree.cpp` | Children and parents on recorded class data, equal last names, circles, missing data, saving and loading, bad files, the two kinds of windows |

`tests/fixtures/fake-dot.sh` stands in for dot and prints the file named by
`KSCOPE_FAKE_DOT_OUT`. `tests/fixtures/calltree/main1.json` is the example of the format
description.

The test `callgraph` can fail under `ctest -j`, when another test creates temporary dot
files at the same time. It passes when it runs alone.

## See also

- [Tool front-ends](front-ends.md): `DotTool` and `CscopeTool`
- [Lists and query pages](item-views.md): the trees and result lists
- [File formats and tools](formats.md): saved files and the output of dot
