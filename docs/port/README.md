# Qt 6 port documents

Decisions and evidence for porting KScope 1.6.2 from Qt 3 / KDE 3 to Qt 6. The
behavior the port must preserve is recorded separately in
[`docs/baseline/`](../baseline/README.md).

## Contents

| Document                                                  | What it is                                                                   |
|-----------------------------------------------------------|------------------------------------------------------------------------------|
| [ADR-0001: Target stack](adr-0001-target-stack.md)        | Decision: Qt 6 + a minimal KF6 allow-list; per-API choices                   |
| [KDE 3 API inventory](kde-api-inventory.md)               | Every KDE 3 API in `src/`, with Qt 6 / KF6 replacements                      |
| [Building the Qt 6 port](building.md)                     | CMake + ECM build, options, tests, installed files                           |
| [Qt 3 core types → Qt 6](qt3-core-types.md)               | Mapping, ownership and regex rules for the core-type port                    |
| [Tool backends → Qt 6](backends.md)                       | QProcess front-ends: process model, injection, behavior changes              |
| [Project & scanning → Qt 6](project-scanning.md)          | `cscope.proj` with KF6 KConfig checked against KDE 3; DirScanner             |
| [Designer forms → Qt 6](designer-forms.md)                | Form conversion, `UrlRequester`/`HistoryCombo`, `Ui::` dialogs               |
| [Item views → Qt 6](item-views.md)                        | `QTreeWidget` lists, file tree model, settings passed in                     |
| [Call graph → Qt 6](call-graph.md)                        | QGraphicsView call graph, settings, behaviour changes                        |
| [Editor integration → Qt 6](editor.md)                    | KTextEditor 6 documents and views, tabs, completion, settings passed in      |
| [Configuration & preferences → Qt 6](configuration.md)    | `kscoperc` on KF6 KConfig checked against KDE 3; `QDialog` preferences       |
| [Main window & actions → Qt 6](main-window.md)            | `KXmlGuiWindow`, docks, actions, window state, start-up                      |
| [Translations, handbook and packaging](i18n-packaging.md) | gettext catalogues, Markdown handbook viewer, desktop entry, AppStream       |
| [Parity results](parity-results.md)                       | How each of the 134 checklist items was verified on the port, and the result |
| `tools/stack-probe/README.md`                             | Throwaway Qt 6 + KTextEditor probe: purpose, usage                           |
| `tools/stack-probe/RESULTS.md`                            | Probe results: libraries loaded, KConfig vs QSettings                        |
| `tools/stack-probe/run-probe.sh`                          | Configure, build, self-test and measure the probe                            |

## Decision in short

- Qt 6 with five direct KF6 frameworks: TextEditor, ConfigCore, I18n, XmlGui and
  CoreAddons. Everything else uses plain Qt 6.
- KTextEditor alone already loads 32 KF6 libraries, so these five add no new runtime
  dependencies.
- KF6 KConfig is needed to read 1.6.2 `cscope.proj` files: QSettings turns the escaped
  list entry `a\,b.c` into `ab.c`.
- CMake must use ECM's find modules, but not `KDECompilerSettings`, which defines
  `QT_NO_KEYWORDS` and breaks KScope's bare `signals`/`slots`/`emit`.

```sh
tools/stack-probe/run-probe.sh    # exit 0: all probe checks pass
```

## Adding decisions

Number new records `adr-NNNN-<topic>.md` and add them to the table above. Any direct
KF6 dependency outside the ADR-0001 allow-list needs a new ADR or an amendment.
