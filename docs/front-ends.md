# Tool front-ends

KScope2 runs cscope, ctags, dot and make as separate processes. Each has a front-end class
that builds the command line, runs the process and parses its output. The command lines
and output formats are described in [File formats and tools](formats.md#6-external-tools).

| Class          | Tool   | Result                                  |
|----------------|--------|-----------------------------------------|
| `CscopeTool`   | cscope | Query records, build progress           |
| `CtagsTool`    | ctags  | Tag records of one file                 |
| `ClassIndex`   | ctags  | The class data of a project             |
| `DotTool`      | dot    | Sizes and positions of a graph          |
| `MakeFrontend` | make   | Output lines, errors with file and line |

`CscopeTool`, `CtagsTool` and `DotTool` derive from `BaseTool`
(`src/frontends/basetool.h`), which derives from `Frontend`. `BaseTool` also checks that
a program is the right tool (see [Checks of the tools](#checks-of-the-tools)).
`ClassIndex` derives from `CtagsTool`, and `ClassQuery` reads what it builds
([Class data](#class-data)).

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

| Class        | Candidates                                                                  | Check (`checkProgram()`)                                                    |
|--------------|-----------------------------------------------------------------------------|-----------------------------------------------------------------------------|
| `CscopeTool` | `cscope`                                                                    | `-V` prints `version N.M`; `-h` tells whether `-v` and `-D` are supported   |
| `CtagsTool`  | `ctags-universal`, `ctags`, `exctags`, `ctags-exuberant`, `exuberant-ctags` | `--help` lists `--excmd=number`                                             |
| `DotTool`    | `dot`                                                                       | A small graph on standard input with `-Tplain` exits with 0, a line `graph` |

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
- `CtagsTool` also finds out whether the program is Universal Ctags, which names itself in
  the output of `--help`. `BaseTool::Result::bClassData` passes this on, and
  `KScope::applyBackendSettings()` sets `CtagsTool::setClassData()`. Any other Ctags
  passes the check, too, but gives no class data. The names that are usual for Universal
  Ctags come first in the candidates.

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

## Class data

Cscope knows nothing about classes. `ClassIndex` therefore lets Universal Ctags write the
tags of the whole project to the file `cscope.tags`
([format](formats.md#63-ctags-for-the-class-data)), and `ClassQuery` answers the
[queries about classes](formats.md#contents) from it. The calls and references still come
from cscope only.

### ClassIndex

`build(dir, files)` runs ctags in the background, with the file list on its standard
input.

- Ctags writes `cscope.tags.new`, which replaces `cscope.tags` in one step when it is
  complete. Queries can run during a build, and a build that fails or is cancelled keeps
  the old data.
- A build during a build waits for the first one, and takes the last list that was given.
  `finished()` is emitted after the last build. So automatic rebuilds that come faster
  than ctags is done still give new data.
- Without Universal Ctags, `build()` does nothing and returns `false`.
- `cancel()` and the destructor stop a build and delete the unfinished file.
- Of the arguments in `CtagsCommand`, only those for the languages and files are used:
  `--langmap=`, `--map-`, `--langdef=` and `--exclude=`. Others, such as `-x`, could
  change the output.
- A path that starts with `-` gets `./` before it, as ctags would take it for an option.

`setProject()` tells which project is open, and `status()` whether queries can run:

| Status      | Meaning                                         |
|-------------|-------------------------------------------------|
| `Ready`     | There is data; it may be older than the sources |
| `NoCtags`   | Ctags has not passed its check                  |
| `OldCtags`  | Ctags is not Universal Ctags                    |
| `NoData`    | The data was not built yet                      |
| `Building`  | The first data is being built                   |
| `Temporary` | The project is a `cscope.out` file              |

`ensureReady()` works like `BaseTool::ensureAvailable()`: if the status is not `Ready`, it
calls the function set with `setNotReadyHandler()` and returns `false`.

### ClassQuery

`ClassQuery` is a `QThread`. `start()` cancels a running query, begins a new one and
returns its number. `done(number)` is emitted from the thread; compare the number, as the
signal of a cancelled query may still wait in the event loop. `records()` and `failed()`
are valid after it.

A query reads the whole file, twice for members and owners. There is no index in memory or
on disk. With 319 MB of class data, for 27,726 files of the Linux kernel and Boost, a
query took 1.8 to 3.3 seconds in an optimised build. The window stays usable in the
meantime.

Classes are all types that have members: also structures, unions, interfaces,
enumerations, traits, modules and the like. The code uses the full names of the kinds, as
the letters differ between languages. It has no list of languages, except for the
separator in names such as `Outer.Inner` if the data does not show it
(`defaultSeparator()`).

### Rules of names

Names are compared, not resolved as a compiler does:

- A name is split at `::`, `.` and `\`. Text in angle brackets is ignored.
- The text of a query matches the last parts of a full name: `Dog` finds `zoo::Dog` and
  `farm::Dog`, `zoo::Dog` only the first. A `::` at the start asks for exactly this name.
- The text for the class of a member can have the class before it: `Dog::bark` finds only
  the classes that `Dog` finds.
- A parent is looked up from the scope of the child outwards, then by its last parts. If
  several classes fit, all are used.
- A parent that is not in the project is shown as it is written, at the line of the child.
- A typedef or alias of a class stands for the class.
- Members of an unnamed structure or union belong to the class around it, unless something
  is declared with the unnamed type.
- A method that is declared in a class and defined outside of it is listed once, at its
  declaration.
- Inherited members are not listed.
- Classes with the same name in several languages are not told apart.

## Data files

`DataFiles` (`src/frontends/datafiles.h`) finds the handbook, which is installed with
KScope2. It searches these directories in this order:

1. `share` next to the executable. Only the build creates it, so `build/src/kscope2` uses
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

| Category                     | Messages                                                                                                                     |
|------------------------------|------------------------------------------------------------------------------------------------------------------------------|
| `kscope.frontend`            | Start and end of processes, arguments, program paths, parser decisions, each step of a check, refused runs                   |
| `kscope.frontend.records`    | The running number of each record                                                                                            |
| `kscope.frontend.classindex` | Builds of the class data: command, time, size, failures, messages of ctags; refused queries                                  |
| `kscope.frontend.classquery` | Queries of the class data: text, numbers of lines and records, time, damaged lines                                           |
| `kscope.session`             | Names of session files that were changed or refused, files that cannot be read or written, files deleted for the user or not |

## Tests

`tests/tst_frontends.cpp` feeds recorded tool output to the real parsers, in pieces of one
byte, of seven bytes and as a whole. It also checks the arguments of each tool and the
error messages of cscope, and runs the real cscope and make on a copy of the sample
project. The recorded output is in `tests/tooldata/fixtures/`; `tests/fixtures/old-tools/`
has that of GNU make 3.81 and Exuberant Ctags 5.7, which differs from today's.

`tests/tst_tools.cpp` checks `BaseTool::verify()` with fake programs (path, candidates,
time-out, report), parses the recorded output of the checks
(`tests/tooldata/fixtures/probe/`), and checks availability and refused runs.

`tests/tst_classquery.cpp` checks the class data: the rules of names, the lines of the
file, the queries on recorded output for each language
(`tests/tooldata/fixtures/classes/`), and the builds, also of the sources of KScope2
itself. Builds with the real ctags are skipped without Universal Ctags.

`tests/tst_sessionfile.cpp` checks the names of session files, reading and writing.

## See also

- [File formats and tools](formats.md): the command lines and output that the parsers
  expect
- [Call trees and call graphs](call-graph.md): the user of `DotTool`
- [Building and testing](building.md): all tests
