# Call trees and call graphs

A call tree window shows the functions called by a function, the functions that call it,
and a graph of both. Graphviz `dot` computes the layout of the graph.

| Class                    | Task                                                          |
|--------------------------|---------------------------------------------------------------|
| `CallTreeManager`        | Keeps the open windows, saves and loads them with the project |
| `CallTreeDlg`            | The window with its three views and the toolbar               |
| `GraphWidget`            | The graph, a `QGraphicsView` that owns its scene              |
| `GraphNode`, `GraphEdge` | Items of the graph: a function, and a call                    |
| `TreeWidget`             | A tree of called or calling functions                         |
| `GraphPrefDlg`           | The graph preferences dialogue                                |
| `ProgressDlg`            | Progress of queries and of the layout                         |

## Drawing

1. `GraphWidget::draw()` writes the graph to a temporary file in the dot language.
2. `DotFrontend` runs `dot -Tplain` on it and reports the size of the graph, the rectangle
   of each node and the curve of each edge.
3. The items get their positions, and the view is updated.

- The widget owns the nodes and a node owns the edges that leave it. The nodes are deleted
  before the scene.
- `GraphWidget::write()` writes nodes and edges in the order of their names. The layout
  depends on this order and the order of a `QHash` is different in every process, so the
  same graph would otherwise look different after each start.
- A call of `draw()` while dot is running is repeated when dot has finished.
- If dot does not start, the view stays usable and a warning is logged.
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
settings to static setters ([Settings flow](configuration.md#settings-flow)). Colours and
fonts apply to open graphs at their next draw.

| Setter                                     | Default                                                                       |
|--------------------------------------------|-------------------------------------------------------------------------------|
| `GraphWidget::setDefaultPrefs(GraphPrefs)` | Background `#c0c0c0`, nodes `#c0ff80`, text black, multi-call nodes `#ff8000` |
| `GraphWidget::setOrientation(QString)`     | `TB` (top to bottom); also `LR`, `BT` and `RL`                                |
| `GraphWidget::setMaxNodeDegree(int)`       | 10                                                                            |
| `CallTreeDlg::setDefaultView(int)`         | 0: graph; 1: called functions; 2: calling functions                           |
| `CallTreeDlg::setIcons(CallTreeIcons)`     | No icons                                                                      |

Changes that the user makes in a window are reported by signals. `CallTreeManager`
forwards them and `KScope` stores the new values:

| Signal                                     | Stored with                                        |
|--------------------------------------------|----------------------------------------------------|
| `defaultViewChanged(int)`                  | `Config().setDefGraphView()`                       |
| `maxNodeDegreeChanged(int)`                | `Config().setGraphMaxNodeDegree()`                 |
| `orientationChanged(QString)`              | `Config().setGraphOrientation()`                   |
| `preferencesRequested(GraphPrefDlg::Page)` | Opens the preferences on the Colours or Fonts page |

## Saved call trees

Open windows are saved with the project
([format](formats.md#5-saved-call-trees-and-call-graphs)). `CallTreeDlg::load()` reads
them with a bison and flex parser, `src/dotparse.ypp` and `src/dotscan.lpp`.

- `CallTreeDlg::store()` writes the file. A new window gets a name from
  `SessionFile::freeName()`, and a restored one uses its file again. `QSaveFile` replaces
  the file only after everything was written. If this fails, a restored window stays in
  the session with its previous file.
- `Encoder::quoteName()` puts names that are not C identifiers in quotes, in the saved
  files and in the input of dot.
- `yyinit()` resets the state of the parser and the scanner, so that a bad file does not
  break the next one.
- Files that are missing, have another version or cannot be parsed are logged and dropped
  from the session. The files themselves stay.
- `GraphWidget::addNode()` knows multi-call nodes by the form of their names, so that they
  work again after loading.
- The lists in the grammar are left recursive. With right recursion, the stack of the
  parser limits the number of calls to about 10000.
- The file is deleted when the user closes the window.

Save As writes the graph as a dot file, which KScope does not read again.

## Logging

| Category                  | Messages                                                                |
|---------------------------|-------------------------------------------------------------------------|
| `kscope.calltree.graph`   | Nodes, drawing, zoom, rotation, queries; failures of dot and of exports |
| `kscope.calltree.dlg`     | Load, store, export, view; files that cannot be read or written         |
| `kscope.calltree.manager` | Number of windows, windows saved, files kept or dropped                 |
| `kscope.app.progress`     | Progress dialogue                                                       |

## Tests

| Test        | Source                    | Checks                                                                                            |
|-------------|---------------------------|---------------------------------------------------------------------------------------------------|
| `callgraph` | `tests/tst_callgraph.cpp` | Items, layout from recorded and real dot output, menus, tooltips, zoom, rotation, export, colours |
| `calltree`  | `tests/tst_calltree.cpp`  | Saving and loading any name and text, old and bad files, views, windows, preferences, progress    |

`tests/fixtures/fake-dot.sh` stands in for dot and prints the file named by
`KSCOPE_FAKE_DOT_OUT`. `tests/fixtures/calltree/main1` is the example of the format
description.

The test `callgraph` can fail under `ctest -j`, when another test creates temporary dot
files at the same time. It passes when it runs alone.

## See also

- [Tool front-ends](front-ends.md): `DotFrontend` and `CscopeFrontend`
- [Lists and query pages](item-views.md): the trees and result lists
- [File formats and tools](formats.md): saved files and the output of dot
