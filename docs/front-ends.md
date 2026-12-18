# Tool front-ends

KScope runs cscope, ctags, dot, make and the `kscope_config` script as separate processes.
Each has a front-end class that builds the command line, runs the process and parses its
output. The command lines and output formats are described in
[File formats and tools](formats.md#6-external-tools).

| Class            | Tool                | Result                                            |
|------------------|---------------------|---------------------------------------------------|
| `CscopeFrontend` | cscope              | Query records, build progress                     |
| `CscopeVerifier` | `kscope_config -co` | Whether cscope works, and the options it supports |
| `CtagsFrontend`  | ctags               | Tag records of one file                           |
| `DotFrontend`    | dot                 | Sizes and positions of a graph                    |
| `MakeFrontend`   | make                | Output lines, errors with file and line           |
| `ConfigFrontend` | `kscope_config`     | Paths and options of the tools                    |

## Process model

`Frontend` (`src/frontends/frontend.h`) is a `QProcess`. `run(name, args, workDir, block)`
takes the program as the first element of `args` and returns `false` if the process does
not start; `getRunError()` then holds the message. A front-end runs one process at a time.

In shell mode (`setUseShell(true)`) the arguments are joined with spaces, **without
quoting**, and run with `/bin/sh -c`. Only two classes use it:

- `MakeFrontend`, so that the user's make command keeps its shell syntax
- `ConfigFrontend`, for `sh <script> [-co]`

| Signal                      | Meaning                                         |
|-----------------------------|-------------------------------------------------|
| `dataReady(FrontendToken*)` | A record is complete                            |
| `progress(int, int)`        | Work done, and total                            |
| `error(const QString&)`     | Text from standard error, or a failure to start |
| `finished(uint)`            | The process ended; the number of records        |
| `aborted()`                 | The process was killed                          |

`CscopeFrontend` splits the standard error of cscope into lines. Each line
`cscope: cannot find file <path>` gives the signal `fileNotFound(path)`, and all others
together give one `error()`. `KScope` shows them in
[two windows](main-window.md#results-of-a-cscope-run).

The destructor kills a process that is still running and waits up to one second for it. It
first disconnects its own slots, because `~QProcess` would otherwise report the end of the
process to an object that no longer exists.

## Data files

`DataFiles` (`src/frontends/datafiles.h`) finds the files that are installed with KScope:
the `kscope_config` script and the handbook. It searches these directories in this order:

1. `share` next to the executable. Only the build creates it, so `build/src/kscope` uses
   the files of its own source tree.
2. `XDG_DATA_HOME`
3. `XDG_DATA_DIRS`

If the script cannot be run, `CscopeVerifier` emits `notRun()` instead of `done()`.
`KScope` then shows a message with the directories and uses cscope without the check; a
database build that was waiting for the check starts.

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
- `DotFrontend::joinQuoted()` joins the tokens of a quoted name. Until the closing quote,
  it sets `m_bKeepEmpty`, so that every white space ends a token and none is lost.
- The tokenizer works on bytes and decodes a token only when it is complete, with the
  encoding of the locale. A character that is split between two reads is decoded
  correctly.
- Output after the last delimiter does not become a token.

## Independence from the user interface

The front-ends neither read the configuration nor show dialogues.

- `setProgramPath()` of `CscopeFrontend`, `CtagsFrontend` and `DotFrontend` sets the
  program. The defaults are `cscope`, `ctags` and `dot`. `KScope::applyBackendSettings()`
  calls the setters at start-up and after the preferences change.
- `CtagsFrontend::verify()` and `DotFrontend::verify()` return `false` with a message; the
  caller shows it.
- `DotFrontend` reports the layout with the signals `graphSize()`, `nodeReady()` and
  `edgeReady()`, and gets the resolution of the screen as an argument of `run()`.
- `CscopeProgress` (`src/query/cscopeprogress.h`) shows the progress of a query. It
  belongs to the query window, not to the front-ends.

`CtagsFrontend::splitShellArgs()` splits the extra ctags arguments of a project with the
quoting rules of the shell. `QProcess::splitCommand()` cannot do this: it does not treat a
backslash as an escape and splits the default arguments (`DEF_CTAGS_COMMAND`) wrongly.

## Logging

| Category                  | Messages                                                                                                                     |
|---------------------------|------------------------------------------------------------------------------------------------------------------------------|
| `kscope.frontend`         | Start and end of processes, arguments, program paths, parser decisions                                                       |
| `kscope.frontend.records` | The running number of each record                                                                                            |
| `kscope.session`          | Names of session files that were changed or refused, files that cannot be read or written, files deleted for the user or not |

## Tests

`tests/tst_frontends.cpp` feeds recorded tool output to the real parsers, in pieces of one
byte, of seven bytes and as a whole. It also checks the arguments of each tool and the
error messages of cscope, and runs the real cscope and make on a copy of the sample
project. The recorded output is in `tests/tooldata/fixtures/`; `tests/fixtures/old-tools/`
has that of GNU make 3.81 and Exuberant Ctags 5.7, which differs from today's.

`tests/tst_sessionfile.cpp` checks the names of session files, reading and writing.

## See also

- [File formats and tools](formats.md): the command lines and output that the parsers
  expect
- [Call trees and call graphs](call-graph.md): the user of `DotFrontend`
- [Building and testing](building.md): all tests
