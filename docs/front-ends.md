# Tool front-ends

KScope runs cscope, ctags, dot and make as separate processes. Each has a front-end class
that builds the command line, runs the process and parses its output. The command lines
and output formats are described in [File formats and tools](formats.md#6-external-tools).

| Class          | Tool   | Result                                  |
|----------------|--------|-----------------------------------------|
| `CscopeTool`   | cscope | Query records, build progress           |
| `CtagsTool`    | ctags  | Tag records of one file                 |
| `DotTool`      | dot    | Sizes and positions of a graph          |
| `MakeFrontend` | make   | Output lines, errors with file and line |

`CscopeTool`, `CtagsTool` and `DotTool` derive from `BaseTool`
(`src/frontends/basetool.h`), which derives from `Frontend`. `BaseTool` also checks that
a program is the right tool (see [Checks of the tools](#checks-of-the-tools)).

## Process model

`Frontend` (`src/frontends/frontend.h`) is a `QProcess`. `run(name, args, workDir, block)`
takes the program as the first element of `args` and returns `false` if the process does
not start; `getRunError()` then holds the message. A front-end runs one process at a time.

In shell mode (`setUseShell(true)`) the arguments are joined with spaces, **without
quoting**, and run with `/bin/sh -c`. Only `MakeFrontend` uses it, so that the user's make
command keeps its shell syntax.

| Signal                      | Meaning                                         |
|-----------------------------|-------------------------------------------------|
| `dataReady(FrontendToken*)` | A record is complete                            |
| `progress(int, int)`        | Work done, and total                            |
| `error(const QString&)`     | Text from standard error, or a failure to start |
| `finished(uint)`            | The process ended; the number of records        |
| `aborted()`                 | The process was killed                          |

`CscopeTool` splits the standard error of cscope into lines. Each line
`cscope: cannot find file <path>` gives the signal `fileNotFound(path)`, and all others
together give one `error()`. `KScope` shows them in
[two windows](main-window.md#results-of-a-cscope-run).

The destructor kills a process that is still running and waits up to one second for it. It
first disconnects its own slots, because `~QProcess` would otherwise report the end of the
process to an object that no longer exists.

## Checks of the tools

`BaseTool::verify()` checks that a program is the tool. It tries the path given with
`setPath()` first. If that path is empty, or it fails and `setSearchCandidates(true)` was
called, it looks up the names of `candidates()` in `PATH`, in this order:

| Class        | Candidates                                               | Check (`checkProgram()`)                                                    |
|--------------|----------------------------------------------------------|-----------------------------------------------------------------------------|
| `CscopeTool` | `cscope`                                                 | `-V` prints `version N.M`; `-h` tells whether `-v` and `-D` are supported   |
| `CtagsTool`  | `exctags`, `ctags-exuberant`, `exuberant-ctags`, `ctags` | `--help` lists `--excmd=number`                                             |
| `DotTool`    | `dot`                                                    | A small graph on standard input with `-Tplain` exits with 0, a line `graph` |

- A candidate that is the given path, which has failed already, is not tried again.
- The first program that passes becomes `path()`, and `status()` is `Verified`.
  Otherwise `status()` is `NotFound` (no executable file) or `NotVerified` (a program
  was found, but it failed). `verifyError()` tells why, in the user's language.
- `report()` has a line for each step: the program run, its exit code and output, and the
  result. Guess in the preferences shows it.
- Each step runs a local process without a shell and waits at most 2 seconds
  (`kStepTimeout`). A program that does not end is killed and reported as a time-out.
- The exit status of `cscope -V`, `cscope -h` and `ctags --help` is not checked: cscope
  15.9 ends `-h` with 1. dot must exit with 0.
- `CscopeTool` keeps the version and the supported options (`version()`, `hasVerbose()`,
  `hasSlowPath()`, `supArgs()`).

`verify()` changes only its own object; `result()` gives its outcome as a
`BaseTool::Result`. The program path, the cscope options and the availability that all
objects use are set by `KScope::applyBackendSettings()` from these results; so Guess
followed by Cancel changes nothing.

### Availability

`BaseTool::setAvailable()` and `isAvailable()` hold, for each tool, whether it passed its
check. A tool that is not available is not run:

- `BaseTool::run()` overrides `Frontend::run()`. It refuses to start the process, sets the
  run error and calls the handler. It emits no `aborted()`: `GraphWidget` and `KScope`
  read that signal as "too many results" and a failed build. The tool classes call
  `BaseTool::run(...)`, never `Frontend::run(...)`, which would skip the check.
- `ensureAvailable(kind)` returns `true` for an available tool. Otherwise it logs, calls
  the handler and returns `false`. Code that would change what the user sees before a run
  calls it first: `QueryViewDriver::query()` (the view keeps its records, a call tree node
  gets no child), `QueryPage::refresh()` (the old results stay), and the entries of the
  call graph and the query results that open a call list.
- A refused `CscopeTool::query()` sends `finished(0)` later from the event loop, without
  `progress()`, so that its user returns to idle as after a query.
- `setUnavailableHandler()` sets the function that is called for each refusal. `KScope`
  shows a message ([main window](main-window.md#checks-of-the-tools)); tests count the
  calls.

## Data files

`DataFiles` (`src/frontends/datafiles.h`) finds the handbook, which is installed with
KScope. It searches these directories in this order:

1. `share` next to the executable. Only the build creates it, so `build/src/kscope` uses
   the handbook of its own source tree.
2. `XDG_DATA_HOME`
3. `XDG_DATA_DIRS`

## Session files

`SessionFile` (`src/frontends/sessionfile.h`) makes the names of saved query pages and
call trees, and checks the names in a project file ([File names](formats.md#file-names)).
`read()` and `write()` handle the JSON files: they check or add the format and the
version, and a file is replaced only after everything was written. `isUnreadable()` tells
whether a file that could not be loaded exists. `deleteState()` decides whether the user
may delete such a file, and `remove()` deletes it
([rules](formats.md#files-that-cannot-be-loaded)). The code is in this module because both
the query pages and the call trees use it, and it needs no user interface.

## Tokens

`Frontend` splits standard output into tokens and passes each to `parseStdout()`, which
the subclass implements as a state machine. It can change the delimiters in `m_delim`
between tokens. Its return value decides what happens to the token:

| Value          | Effect                                                   |
|----------------|----------------------------------------------------------|
| `DiscardToken` | The token is dropped                                     |
| `AcceptToken`  | The token is added to the current record                 |
| `RecordReady`  | The token completes the record; `dataReady()` is emitted |
| `Abort`        | The process is killed and the rest of its output ignored |

- Space, tab and newline are white space. White space before a token is skipped. Inside a
  token it is kept, unless it is a current delimiter. Empty fields and blank lines are
  therefore invisible to the parsers.
- `MakeFrontend` sets `m_bKeepIndent`, so that white space at the start of a line belongs
  to the token. Compilers mark a position with a caret in the line below the source line.
  It drops lines with nothing but white space itself.
- The tokens of `MakeFrontend` are HTML: the text is escaped, and references to source
  lines are links. `MakeDlg` shows them with `white-space: pre-wrap`, which keeps spaces.
  The signal `error()` has plain text.
- `DotTool::joinQuoted()` joins the tokens of a quoted name. Until the closing quote,
  it sets `m_bKeepEmpty`, so that every white space ends a token and none is lost.
- The tokenizer works on bytes and decodes a token only when it is complete, with the
  encoding of the locale. A character that is split between two reads is decoded
  correctly.
- Output after the last delimiter does not become a token.

## Independence from the user interface

The front-ends neither read the configuration nor show dialogues.

- `setProgramPath()` of `CscopeTool`, `CtagsTool` and `DotTool` sets the program. The
  defaults are `cscope`, `ctags` and `dot`. `KScope::applyBackendSettings()` calls the
  setters with the results of a check, at start-up and after the preferences change.
- `BaseTool::verify()` returns `false` with a message; the caller shows it. A refused run
  only calls the handler that the application has set.
- `DotTool` reports the layout with the signals `graphSize()`, `nodeReady()` and
  `edgeReady()`, and gets the resolution of the screen as an argument of `run()`.
- `CscopeProgress` (`src/query/cscopeprogress.h`) shows the progress of a query. It
  belongs to the query window, not to the front-ends.

`CtagsTool::splitShellArgs()` splits the extra ctags arguments of a project with the
quoting rules of the shell. `QProcess::splitCommand()` cannot do this: it does not treat a
backslash as an escape and splits the default arguments (`DEF_CTAGS_COMMAND`) wrongly.

## Logging

| Category                  | Messages                                                                                                                     |
|---------------------------|------------------------------------------------------------------------------------------------------------------------------|
| `kscope.frontend`         | Start and end of processes, arguments, program paths, parser decisions, each step of a check, refused runs                   |
| `kscope.frontend.records` | The running number of each record                                                                                            |
| `kscope.session`          | Names of session files that were changed or refused, files that cannot be read or written, files deleted for the user or not |

## Tests

`tests/tst_frontends.cpp` feeds recorded tool output to the real parsers, in pieces of one
byte, of seven bytes and as a whole. It also checks the arguments of each tool and the
error messages of cscope, and runs the real cscope and make on a copy of the sample
project. The recorded output is in `tests/tooldata/fixtures/`; `tests/fixtures/old-tools/`
has that of GNU make 3.81 and Exuberant Ctags 5.7, which differs from today's.

`tests/tst_tools.cpp` checks `BaseTool::verify()` with fake programs (path, candidates,
time-out, report), parses the recorded output of the checks
(`tests/tooldata/fixtures/probe/`), and checks availability and refused runs.

`tests/tst_sessionfile.cpp` checks the names of session files, reading and writing.

## See also

- [File formats and tools](formats.md): the command lines and output that the parsers
  expect
- [Call trees and call graphs](call-graph.md): the user of `DotTool`
- [Building and testing](building.md): all tests
