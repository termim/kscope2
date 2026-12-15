# Tool backends → Qt 6

How the "Tool backends port" milestone moved the external-tool front-ends (`Frontend`
and its cscope, ctags, dot, make and kscope_config subclasses) from KDE 3 `KProcess` to
Qt 6 `QProcess`, and the rules later milestones must follow when they use them. The
parsers are unchanged; the port changed how processes start, how output is decoded and
how the back-ends talk to the rest of KScope.

The front-ends are compiled in the default build as part of `kscope_ported`
([building](building.md)) and are covered by `tests/port/tst_frontends.cpp`.

## Process model

`Frontend` (`src/frontend.h/.cpp`) is now a `QProcess` subclass.

| 1.6.2 (`KProcess`)                        | Qt 6 port                                                              |
|-------------------------------------------|------------------------------------------------------------------------|
| `*this << args`, first element is argv[0] | `slArgs.first()` → `setProgram()`, `slArgs.mid(1)` → `setArguments()`  |
| `setUseShell(true)`                       | `/bin/sh -c "<args joined with spaces>"`; arguments are **not** quoted |
| `start(NotifyOnExit, All)`                | `start()` + `waitForStarted()`; a failure sets `getRunError()`         |
| `start(Block)`                            | `waitForFinished(-1)` when `run(..., bBlock = true)`                   |
| `receivedStdout(KProcess*, char*, int)`   | `readyReadStandardOutput` → `feedStdout(QByteArray)`                   |
| `receivedStderr`                          | `readyReadStandardError` → `feedStderr(QByteArray)` → `parseStderr()`  |
| `processExited(KProcess*)`                | `finished(int, QProcess::ExitStatus)` → `slotProcessExit()`            |
| `isRunning()`                             | `isRunning()`: `state() != QProcess::NotRunning`                       |

The public signals (`dataReady`, `finished(uint)`, `aborted`, `progress`, `error`) and
the `ParseResult` protocol of `parseStdout()` (`DiscardToken`, `AcceptToken`,
`RecordReady`, `Abort`) are unchanged.

Shell mode is used only by `MakeFrontend` (the user's make command plus `2>&1`) and
`ConfigFrontend` (`sh <script> [-co]`). Because the arguments are joined without
quoting, as in 1.6.2, the make command line keeps its shell syntax.

## Tokens and encoding

- The tokenizer works on raw bytes (`QByteArray`) and decodes a token only when it is
  complete, with `QString::fromLocal8Bit()` (UTF-8 on current systems). A multi-byte
  character split between two reads is therefore decoded correctly.
- 1.6.2 decoded every read chunk as Latin-1, so non-ASCII text in tool output was
  garbled (checklist BL-063). The locale decoding is a deliberate behavior fix.
- Leading whitespace is skipped; whitespace inside a token is kept unless it is the
  current delimiter. Output after the last delimiter is not turned into a token.

## Program paths are injected

The front-ends no longer read the configuration (`kscopeconfig.h` / `Config()`). Each
one has a static setter; the program name is the default until it is called:

| Front-end        | Setter                                 | Default  |
|------------------|----------------------------------------|----------|
| `CscopeFrontend` | `CscopeFrontend::setProgramPath(path)` | `cscope` |
| `CtagsFrontend`  | `CtagsFrontend::setProgramPath(path)`  | `ctags`  |
| `DotFrontend`    | `DotFrontend::setProgramPath(path)`    | `dot`    |

`KScope::applyBackendSettings()` (`src/kscope.cpp`) calls the three setters from
`Config()` when the main window is created and again in `slotApplyPref()` after the
preferences change. `CscopeVerifier::verify(path)` takes the cscope path as an argument,
and `ConfigFrontend::run()` already received all three paths.

## Back-ends are UI-free

- **No dialogs.** `CtagsFrontend::verify(path, &error)` and `DotFrontend::verify(path,
  &error)` return `false` and fill the optional message instead of showing a
  `KMessageBox`. `PreferencesDlg::verifyPaths()` shows the message. A front-end that
  fails to start emits `error(getRunError())`.
- **Dot reports through signals.** `DotFrontend` has no `GraphWidget` pointer:
  `run(file, dpiX, dpiY)` takes the widget's logical DPI, and the layout arrives as
  `graphSize(int, int)`, `nodeReady(QString, QRect)` and
  `edgeReady(QString, QString, QPolygon)`. `GraphWidget` connects them to `resize()`,
  `drawNode()` and `drawEdge()`. The parser's carried values, `static` locals in 1.6.2,
  are now members, so two dot runs no longer share state.
- **Progress display moved out.** `CscopeProgress` (progress bar and "please wait"
  label) moved from `cscopefrontend.*` to `src/cscopeprogress.h/.cpp` in the `query`
  module. Its highlight colours come from `QApplication::palette()` (`Highlight`,
  `HighlightedText`) instead of `KGlobalSettings`.
- **KF6 use.** Only KI18n (`KLocalizedString`, for error messages), as the
  ARCHITECTURE.md rules for `frontends` require.

## Behavior changes

| Area                 | 1.6.2                                                                                                             | Qt 6 port                                                                                                                                                 |
|----------------------|-------------------------------------------------------------------------------------------------------------------|-----------------------------------------------------------------------------------------------------------------------------------------------------------|
| Output decoding      | Latin-1 per read chunk                                                                                            | Locale (UTF-8) per complete token                                                                                                                         |
| make directories     | Only `` `dir' `` (make 3.81) matched "Entering directory"                                                         | `` `dir' `` and `'dir'` (make 4.x) both match                                                                                                             |
| make path stack      | `last()` on an empty stack after unbalanced "Leaving"                                                             | Guarded: the stack is not popped when empty; the file name stays relative                                                                                 |
| make after Stop      | The output ended with a green "Success"                                                                           | It ends with a red "Error", as after any build that did not succeed                                                                                       |
| ctags extra args     | `KShell::splitArgs()`                                                                                             | `CtagsFrontend::splitShellArgs()` (POSIX quoting, same result for the default)                                                                            |
| kscope_config        | `KStandardDirs::findResource("data", ...)`                                                                        | `QStandardPaths::locate(GenericDataLocation, "kscope/kscope_config")`                                                                                     |
| kscope_config output | Debug prefixes before the cscope and ctags values (`DEBUG=0` with `[ $DEBUG ]`), so `-v` and `-D` were never used | Bare values: `-v` and `-D` are used if cscope supports them, which gives real percentages and the number of records of a query                            |
| Environment          | `KProcess::setEnvironment()`                                                                                      | `QProcessEnvironment` with `CSCOPE_PATH`, `CTAGS_PATH`, `DOT_PATH`                                                                                        |
| `CscopeVerifier`     | `delete this` after `done()`                                                                                      | `deleteLater()` after `done()`                                                                                                                            |
| Destruction          | `~Frontend` only freed pending tokens; `~KProcess` handled the child                                              | `~Frontend` disconnects its own slots, then kills a running process and waits up to 1 s (added by the [Call graph port](call-graph.md#behaviour-changes)) |

`splitShellArgs()` exists because `QProcess::splitCommand()` does not treat backslashes
as escapes: it splits the default per-project ctags command (`DEF_CTAGS_COMMAND` in
`src/projectbase.h`) differently. The test `ctagsSplitDefaultCommand` checks both
facts.

## Logging

| Category                  | Default level | Content                                                        |
|---------------------------|---------------|----------------------------------------------------------------|
| `kscope.frontend`         | info          | Process start/exit, arguments, program paths, parser decisions |
| `kscope.frontend.records` | info          | The running number of each completed record                    |

Enable debug output with `QT_LOGGING_RULES`; when stderr is not a terminal, Qt may
log to the journal instead, so also set `QT_FORCE_STDERR_LOGGING=1`:

```sh
QT_LOGGING_RULES="kscope.frontend*.debug=true" QT_FORCE_STDERR_LOGGING=1 \
    build/tests/tst_frontends
```

## Tests

`tests/port/tst_frontends.cpp` (CTest `frontends`, label `port`) feeds the recorded
tool output of **both** fixture sets, `tests/baseline/fixtures` (current tools) and
`tests/baseline/fixtures-2008` (the tools 1.6.2 was written against), through the
real parsers in 1-byte, 7-byte and whole chunks. The program is set to `/bin/true`, so
the test can also check `program()` and `arguments()`.

| Test function           | Checks                                                                 |
|-------------------------|------------------------------------------------------------------------|
| `cscopeQuery`           | 17 query fixtures per set → `file func line text` records              |
| `cscopeBuildProgress`   | Build progress from `tests/port/fixtures/cscope-progress.out`          |
| `ctags`                 | 8 ctags fixtures per set → `name line kind` records                    |
| `dot`                   | Graph size, node rectangles and edge splines from `-Tplain` output     |
| `make`                  | Error links resolve against the entered directory (both quote styles)  |
| `config`                | Every kscope_config line → `result(type, text)` in order               |
| `utf8SplitAcrossChunks` | Multi-byte characters split between reads                              |
| `*Arguments`            | argv mapping, shell mode and ctags extra arguments                     |
| `cscopeEndToEnd`        | Real cscope query on a copy of `tests/baseline/sample` (skips if none) |
| `makeEndToEnd`          | Real `make broken` in a copy of the sample (skips without make/cc)     |

Reverting the make quoting fix makes the three make 4.x cases fail, while the 2008
cases still pass.

## See also

- [Building the Qt 6 port](building.md): the `kscope_ported` library and the tests
- [Formats](../baseline/formats.md): the tool-output contracts the parsers implement
- [Qt 3 core types → Qt 6](qt3-core-types.md): the core-type rules these files follow
