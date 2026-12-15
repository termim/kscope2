# Call graph → Qt 6

How the "Call graph port" milestone moved the call graph of 1.6.2 from `QCanvas` to
`QGraphicsView`. Layout still comes from Graphviz `dot`, the saved call-tree format is
unchanged, and the graph settings no longer come from `Config()`: the application
passes them in.

## Scope

| What                                                                   | State after this milestone                              |
|------------------------------------------------------------------------|---------------------------------------------------------|
| `GraphNode`, `GraphEdge`, `GraphWidget`                                | Ported to `QGraphicsItem` / `QGraphicsView`; compiled   |
| `ProgressDlg`                                                          | Ported to `QProgressDialog`; compiled                   |
| `CallTreeDlg`, `CallTreeManager`, `GraphPrefDlg`                       | Ported; compiled in `kscope_ported`                     |
| `dotparse.ypp`, `dotscan.lpp` (saved call-tree parser, bison and flex) | Generated sources compiled in `kscope_ported`           |
| `KScope` (`kscope.cpp`)                                                | Settings, signals and icons wired (below); not compiled |

The milestone adds 7 sources to `KSCOPE_PORTED_SRCS`: 43 of 60 sources are now ported
(36 before). No compile unit of the `kscope` target stops at `qcanvas.h` any more; see
[building.md](building.md#why-the-kscope-target-fails-today).

Printing is out of scope. 1.6.2 had no print code, and the roadmap's
"printing/export" is covered by Save As, which exports the graph as a dot file. On
2026-12-13 the decision was to keep parity.

## Class mapping

| 1.6.2 class            | Qt 6 class                                                 |
|------------------------|------------------------------------------------------------|
| `QCanvasView`          | `QGraphicsView` (`GraphWidget`)                            |
| `QCanvas`              | `QGraphicsScene`, owned by `GraphWidget`                   |
| `QCanvasPolygon`       | `QAbstractGraphicsShapeItem` (`GraphNode`, `UserType + 1`) |
| `QCanvasPolygonalItem` | `QAbstractGraphicsShapeItem` (`GraphEdge`, `UserType + 2`) |
| `QPopupMenu`           | `QMenu` with sections; menus and actions have object names |
| `QToolTip` subclass    | `GraphWidget::viewportEvent` (`QEvent::ToolTip`)           |
| `KProgressDialog`      | `QProgressDialog` (`ProgressDlg`)                          |
| `KFileDialog`          | `QFileDialog::getSaveFileName`                             |
| `KMessageBox`          | `QMessageBox`                                              |
| `QPointArray`          | `QPolygon`                                                 |
| `rtti()`               | `type()` and `qgraphicsitem_cast`                          |

Ownership is unchanged: the widget owns the nodes and a node owns its out-edges. The
nodes are deleted in `~GraphWidget`, before the scene. Zoom is the view transform; dot
lays the graph out at the widget's logical DPI, as in 1.6.2. The dot input is a
`QTemporaryFile` named `kscope_dot.XXXXXX` in `QDir::tempPath()`, removed when dot
finishes or fails to start.

Menu object names:

| Menu                 | Actions                                                                                                        |
|----------------------|----------------------------------------------------------------------------------------------------------------|
| `graphNodeMenu`      | `showCalled`, `listCalled`, `hideCalled`, `showCalling`, `listCalling`, `hideCalling`, `findDef`, `removeNode` |
| `graphMultiCallMenu` | `multiCallList`, `multiCallRemove`                                                                             |
| `graphEdgeMenu`      | `openCall`                                                                                                     |

## Settings without `Config()`

The graph classes never read `Config()` (feature modules do not; see
[configuration.md](configuration.md#settings-flow)), so they read static defaults.
`KScope::applyViewSettings()` fills them from `Config()` at start-up and after
preferences change, as in the [Item views port](item-views.md#settings-without-config).

| Setter                                     | `KScopeConfig` source                                                         | Default                                                    |
|--------------------------------------------|-------------------------------------------------------------------------------|------------------------------------------------------------|
| `GraphWidget::setDefaultPrefs(GraphPrefs)` | `getColor(GraphBack, GraphNode, GraphText, GraphMultiCall)`, `getFont(Graph)` | `#c0c0c0`, `#c0ff80`, black, `#ff8000`, `QFont()`          |
| `GraphWidget::setOrientation(QString)`     | `getGraphOrientation()`                                                       | `TB`                                                       |
| `GraphWidget::setMaxNodeDegree(int)`       | `getGraphMaxNodeDegree()`                                                     | 10                                                         |
| `CallTreeDlg::setDefaultView(int)`         | `getDefGraphView()`                                                           | 0 (graph); values outside 0-2 are warned about and ignored |
| `CallTreeDlg::setIcons(CallTreeIcons)`     | `GET_PIXMAP` (`KScopePixmaps` is not ported)                                  | empty icons                                                |

Changes made in a dialog go out as signals. `CallTreeManager` forwards them, and
`KScope` stores them:

| Signal                                     | Emitted by                           | `KScope` calls                                                      |
|--------------------------------------------|--------------------------------------|---------------------------------------------------------------------|
| `defaultViewChanged(int)`                  | `CallTreeDlg`                        | `Config().setDefGraphView()`                                        |
| `maxNodeDegreeChanged(int)`                | `CallTreeDlg` (after `GraphPrefDlg`) | `Config().setGraphMaxNodeDegree()`                                  |
| `orientationChanged(QString)`              | `GraphWidget`, `CallTreeDlg`         | `Config().setGraphOrientation()`                                    |
| `preferencesRequested(GraphPrefDlg::Page)` | `GraphPrefDlg`, `CallTreeDlg`        | `PreferencesDlg` on the Colors or Fonts page, `applyPref` connected |

`GraphPrefDlg` no longer opens `PreferencesDlg` itself, and `GraphWidget::write()`
writes the graph defaults from `defaultPrefs()` and `orientation()`.

## Saved call-tree files

The file format is unchanged; see
[formats.md](../baseline/formats.md#5-saved-call-tree-and-call-graph-files). The
bison/flex parser (`dotparse.ypp`, `dotscan.lpp`) is now compiled into `kscope_ported`
with an unchanged grammar:

- `yyinit()` resets the parser state and calls `yyrestart()` on the new file, so a
  failed load does not break the next one (B5).
- `yyerror()` logs to `kscope.calltree.dlg` instead of printing to stderr.
- `CallTreeDlg::load()` logs and rejects a missing file, a version other than 5 and a
  parse error; `CallTreeManager::loadOpenDialogs()` drops such files.
- `CallTreeDlg::store()` writes the default view when the dialog was never shown, so a
  stored file never contains `View=-1`.
- The 1.6.2 parse limits still apply ([formats.md open question
  6](../baseline/formats.md#7-open-questions)).

## Behaviour changes

| Id  | Change                                                                                                                                                                                  |
|-----|-----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| B1  | An edge is hit within a 6 px stroke around its curve, or on its arrowhead. 1.6.2 used the convex hull of curve and head.                                                                |
| B2  | Node text uses the `GraphText` colour; 1.6.2 always drew it black. The default is black, so nothing changes by default.                                                                 |
| B3  | Colour and font changes, the background included, apply to open graphs at their next draw. 1.6.2 fixed the background when the dialog was created.                                      |
| B4  | Closing a call tree dialog no longer deletes it twice.                                                                                                                                  |
| B5  | Each load restarts the scanner, so a failed load does not break the next one. Parse errors are logged instead of printed to stderr.                                                     |
| B6  | If dot cannot start or the input file cannot be written, the graph stays responsive and a warning is logged. 1.6.2 left the view frozen. As before, no dialog is shown.                 |
| B7  | The progress dialog's busy state is Qt's native busy indicator instead of a timer-driven bar.                                                                                           |
| B8  | Colours/Fonts opened from the graph preferences apply immediately to all views (`applyPref` is connected).                                                                              |
| B9  | Menu section titles are `QMenu` sections (style-dependent look), not bold labels.                                                                                                       |
| B10 | Message boxes are `QMessageBox`.                                                                                                                                                        |
| B11 | Save As uses `QFileDialog` without KDE's remembered `:kscope` directory.                                                                                                                |
| B12 | A draw requested while dot is still laying out the graph runs when dot finishes. 1.6.2 dropped it, so after an aborted query the multi-call node could stay hidden until the next draw. |

One fix outside the graph classes came out of the tests. `Frontend::~Frontend` now
disconnects its own slots and kills and waits for a process that is still running.
Before, closing a call tree dialog while its tree view ran a cscope query crashed:
`~QProcess` reported the end of the process to a `Frontend` that no longer existed.

The parity checks brought another fix. `GraphWidget::write()` writes nodes and edges in
the order of their names. The order of `QHash` is different in every process and dot's
layout depends on it, so the same graph looked different after each start.

## Logging

| Category                  | Class                                | Logs                                                                                                                                                                                                                                      |
|---------------------------|--------------------------------------|-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `kscope.calltree.graph`   | `GraphWidget`, `GraphEdge`           | Nodes added and removed, draw and deferred draw, dot finished, zoom, rotation, queries, list counts, multi-call node (info), dot errors, failure to write the dot input or start dot, export errors, edges with too few points (warnings) |
| `kscope.calltree.dlg`     | `CallTreeDlg`, the saved-file parser | Load, store, export, view, max node degree, file removed on close; invalid default view, unreadable, bad version and parse errors (warnings)                                                                                              |
| `kscope.calltree.manager` | `CallTreeManager`                    | Dialog count, dialogs saved; dropped files (warning)                                                                                                                                                                                      |
| `kscope.app.progress`     | `ProgressDlg`                        | Busy state, switch to percentages                                                                                                                                                                                                         |

`GraphPrefDlg` and `GraphNode` do not log. All categories log `QtInfoMsg` and above by
default. To see the debug messages:

```sh
QT_LOGGING_RULES="kscope.calltree.*.debug=true" QT_FORCE_STDERR_LOGGING=1 \
    build/tests/tst_callgraph
```

## Tests

| CTest name  | Label  | Source                         | Checks                                                                                                                                 |
|-------------|--------|--------------------------------|----------------------------------------------------------------------------------------------------------------------------------------|
| `callgraph` | `port` | `tests/port/tst_callgraph.cpp` | Graph items, layout from recorded and real dot output, menus, tooltip, zoom, rotation, export and session format, colours              |
| `calltree`  | `port` | `tests/port/tst_calltree.cpp`  | Saved-file round trip and formats.md example, bad files, views, dialog lifetime, manager save/load, graph preferences, progress dialog |

`tst_callgraph` functions:

| Function                    | Baseline       | Fixture                                                              |
|-----------------------------|----------------|----------------------------------------------------------------------|
| `edgeGeometry`, `nodeRect`  |                | —                                                                    |
| `layoutFromDot`             |                | `tests/baseline/graph/callgraph.dot`, `fixtures/dot/callgraph.out`   |
| `realDot`                   |                | `callgraph.dot` with the installed `dot`; skipped when none is found |
| `showCalledOneEdgePerPair`  | BL-081, BL-082 | `query-L2-run_app.out`                                               |
| `selfLoopAndCycle`          | BL-083, BL-084 | `query-L3-factorial.out`                                             |
| `showCallingEdges`          | BL-085         | `query-L3-log_msg.out`                                               |
| `hideRemovesDisconnected`   | BL-086         | `query-L2-run_app.out`                                               |
| `removeNode`                | BL-088         | `query-L2-run_app.out`                                               |
| `multiCallNode`             | BL-089         | `query-L2-run_app.out` with a max node degree of 2                   |
| `openCallAndTooltip`        | BL-082         | `query-L2-run_app.out`                                               |
| `zoomAndRotate`             | BL-091         | —                                                                    |
| `saveExport`, `saveSession` | BL-092         | formats.md node-defaults and edge lines                              |
| `prefsApplied`              | BL-080         | —                                                                    |

`tst_calltree` functions:

| Function                    | Baseline       | Fixture                               |
|-----------------------------|----------------|---------------------------------------|
| `storeLoadRoundTrip`        | BL-078         | written by the test                   |
| `loadDocExample`            | BL-078         | `tests/port/fixtures/calltree/main1`  |
| `loadBadVersion`            |                | `VERSION=4` file                      |
| `loadAfterParseError`       |                | a truncated file, then `main1`        |
| `viewSwitch`                | BL-070, BL-077 | —                                     |
| `closeDeletesFileAndDialog` | BL-078         | —                                     |
| `managerSaveLoad`           |                | two stored dialogs and a missing file |
| `prefDialog`                | BL-090         | —                                     |
| `progressDlg`               |                | —                                     |

BL-087 (List of called or calling functions) opens the modal `QueryViewDlg`, which is
covered in `tst_queryviews`.

Both tests run on the `offscreen` platform; the tooltip check works there, so no
fallback is needed. `tests/port/fixtures/fake-dot.sh` stands in for dot: it prints the
file named by `KSCOPE_FAKE_DOT_OUT`. The tests write small `-Tplain` layouts for the
functions in use. Queries run `fake-cscope.sh` on the recorded cscope output.
`tests/port/fixtures/calltree/main1` is the formats.md example, byte for byte.

```sh
ctest --test-dir build -R "callgraph|calltree" --output-on-failure
```

## See also

- [Item views → Qt 6](item-views.md): the call trees and the `QueryViewDlg` lists
- [Designer forms → Qt 6](designer-forms.md): the call tree and preferences forms
- [Tool backends → Qt 6](backends.md): `DotFrontend` and `CscopeFrontend`
- [Formats](../baseline/formats.md): the saved call-tree format and the dot contract
- [Editor integration → Qt 6](editor.md): the next milestone, same settings pattern
- [Configuration & preferences → Qt 6](configuration.md): where the settings come from
