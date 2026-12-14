# Project & scanning → Qt 6

How the "Project & scanning" milestone moved the project module (`ProjectBase`,
`Project`, `ProjectManager`) and the source-tree scanner (`DirScanner`) from KDE 3 to
Qt 6 and KF6 `KConfig`. The `cscope.proj` file format of 1.6.2 is kept exactly, and
this is checked against KDE 3 itself.

## Scope

| Source                        | State after this milestone                                       |
|-------------------------------|------------------------------------------------------------------|
| `src/projectbase.h/.cpp`      | Ported; compiled in `kscope_ported`                              |
| `src/project.h/.cpp`          | Ported to KF6 `KConfig`/`KConfigGroup`; compiled                 |
| `src/projectmanager.h/.cpp`   | Ported; no dialogs, no `Config()`; compiled                      |
| `src/dirscanner.h/.cpp`       | Rewritten as a `QThread` with signals; compiled                  |
| `src/projectfilesdlg.h/.cpp`  | Uses the new scanner signals, but is not compiled (Qt 3 widgets) |
| `src/kscope.h/.cpp`           | Shows project errors, keeps recent projects; not compiled        |
| `FileList`, project dialogues | Not ported (Item views port, Designer forms port)                |

The module reads no global configuration and shows no dialogs. It returns errors to
its caller, and `KScope` decides how to present them.

## The `cscope.proj` contract

The groups, keys and defaults are listed in
[formats.md section 1](../baseline/formats.md#1-cscopeproj-project-configuration). The
port opens the file with `KConfig(path, KConfig::SimpleConfig)` (no cascading, no
global defaults) and writes `Version` into the group without a name.

KF6 `KConfig` reads some values differently from KDE 3 (for example lists, booleans and
numbers). `src/project.cpp` therefore reads raw strings and applies the KDE 3 rules
through the `Kde3Config` helpers in `src/kde3config.h` (`readList()`, `readBool()`,
`readInt()`, `readUInt()`; shared with `kscoperc` since the
[Configuration port](configuration.md)). These are the rules, all confirmed by the KDE 3
fixtures:

| Input (file)                                 | KDE 3 read result (and the port's)                             |
|----------------------------------------------|----------------------------------------------------------------|
| `CtagsCommand=` (present, empty)             | `""`, not the default ctags command                            |
| `Name=` (present, empty)                     | Opens; only a missing `Name` key fails                         |
| `FileTypes=*.c  *.h` (split on spaces)       | 3 items: `*.c`, `""`, `*.h`                                    |
| list `,a` / `q1,` / `c1,,c2` / `a\,b`        | `["", a]` / `[q1]` / `[c1, "", c2]` / `[a,b]`                  |
| list item `""` in `OpenFiles` or `Bookmarks` | Location `:0:0`                                                |
| bool `true`, `yes`, `on`, `1`                | true                                                           |
| bool `TRUE`, `garbage`, `""`                 | false (the words are case-sensitive)                           |
| int (`AutoRebuildTime`) `on`, `true`, `yes`  | 1                                                              |
| unsigned (`TabWidth`, `MinChars`, ...) `on`  | The default; true words are not read as 1                      |
| number `+20` / `abc` / `""`                  | 20 / the default / the default                                 |
| unsigned `-1` / `0x10`                       | The default                                                    |
| `$HOME/x` (no `[$e]` marker)                 | `$HOME/x`, not expanded                                        |
| written `a<TAB>b<LF>c d\e `, ` lead`         | `a\tb\nc d\\e \s`, `\slead`                                    |
| written list item containing `,` or `\`      | `\\,` and `\\\\` in the file (`/a\\,b/x.c:1:2,...`)            |
| written `Version`                            | `Version=2` before the first `[group]`; groups and keys sorted |

## KDE 3 verification

The port is compared with KDE 3 `KConfig` (kdelibs 3.5), run in the reference image
from `tools/reference/` ([details](../baseline/reference-build.md)).

| Piece                                          | Role                                                                 |
|------------------------------------------------|----------------------------------------------------------------------|
| `tests/port/fixtures/project/cases/*.in`       | 10 cases: what to write (name, options, session, raw entries)        |
| `tests/port/kde3/kde3projtool.cpp`             | KDE 3 helper: the 1.6.2 project code, copied, in `write`/`read` mode |
| `tests/port/kde3/kde3projtool.sh`              | Builds and runs the helper in the image (exit 2 without Docker)      |
| `tests/port/kde3/generate-project-fixtures.sh` | Regenerates the committed KDE 3 fixtures                             |
| `tests/port/fixtures/project/kde3/<case>/`     | `cscope.proj` written by KDE 3                                       |
| `tests/port/fixtures/project/kde3/<case>.out`  | Dump of that file as read by KDE 3                                   |
| `tests/port/projcase.h/.cpp`, `projtool.cpp`   | The same case/dump format for the port                               |
| `tests/port/kde3/check-project-roundtrip.sh`   | KDE 3 reads files written by the port (CTest `project-kde3`)         |

A **case** file has one `key=value` per line: `version`, `name`, `options=yes`,
`opt.<field>`, `session=yes`, `sess.<field>` and `raw.<Group>/<Key>`. Values escape
`\\`, `\n`, `\t` and `\s` (space). A **dump** is `open=error`, or `open=ok` followed by
the name, the raw `FileTypes` string, every option and every session value; lists are
written as `<name>.count=N` plus N `<name>[]=` lines. `tests/port/projcase.h` has the
full description.

The cases are `new-fast`, `new-slow-ctags`, `session`, `special-values`,
`missing-keys`, `raw-values`, `raw-numbers`, `empty-name`, `bad-version` and
`no-name`. Results:

- The port reads every KDE 3 file into the same dump as KDE 3 (`readKde3Fixture`).
- The port writes byte-identical `cscope.proj` files for all 10 cases
  (`portRoundTrip`).
- KDE 3 reads the port's files into the same dumps (`project-kde3`).

No differences are known. To regenerate the fixtures after adding a case (needs the
`kscope-reference:1.6.2` image):

```sh
tests/port/kde3/generate-project-fixtures.sh
```

## Behaviour changes

| Area                      | 1.6.2                                                    | Port                                                                       |
|---------------------------|----------------------------------------------------------|----------------------------------------------------------------------------|
| Errors                    | `KMessageBox::error()` inside `Project`/`ProjectManager` | Returned through `QString* pError`; `KScope` shows `KMessageBox::error()`  |
| Missing parent directory  | "The requested parent directory () does not exist"       | The message names the directory                                            |
| Temporary `cscope.out`    | `m_nArgs` uninitialised: undefined cscope flags          | `m_nArgs = 0`                                                              |
| `cscope.out` header check | `sscanf("cscope %d %s")` into a `PATH_MAX` buffer        | Regular expression with the same acceptance, no buffer                     |
| `Project::close()`        | Deleted the `KConfig` without resetting the pointer      | Syncs, deletes and resets it; a second call does nothing                   |
| Recent projects           | Added by `ProjectManager::open()`/`openCscopeOut()`      | Added by `KScope::openProject()`/`openCscopeOut()` after a successful open |
| System profile defaults   | `ProjectBase::getDefOptions()` read `Config()`           | `KScope::applyBackendSettings()` calls `setFastProfileDefaults()`          |

The `KScope` helper that passes the program paths to the back-ends (see
[Tool backends → Qt 6](backends.md)) is now `KScope::applyBackendSettings()`, because it
also passes the system profile. The header check accepts what `sscanf` accepted:
`cscope 15 /p`, `cscope 15  /p` and `cscope15 /p`, but not `cscope x /p` or
`cscope 15` without a path.

## DirScanner

`DirScanner` is a `QThread`. 1.6.2 posted custom events to the files dialogue and read
the dialogue's file list from the worker thread. The port reports through signals and
receives the existing files as a copy.

| API                                              | Meaning                                                              |
|--------------------------------------------------|----------------------------------------------------------------------|
| `start(dir, nameFilter, recursive, setExisting)` | Starts a scan; `setExisting` is a snapshot of absolute paths to skip |
| `progress(int nFiles)`                           | Emitted after each directory, with the files added from it           |
| `scanDone(int nFiles)`                           | Last action of the thread: total files, or -1 / partial if cancelled |
| `getFiles()`                                     | Absolute paths found, in scan order (valid after `scanDone`)         |
| `cancel()`, `wasCancelled()`                     | Stop at the next directory; may be called from any thread            |

- Both signals are emitted on the worker thread, so connections to GUI objects are
  queued. `ProjectFilesDlg` connects them with `Qt::QueuedConnection`.
- The name filter is split with `QDir::nameFiltersFromString()`, so spaces and
  semicolons separate patterns; empty patterns are dropped.
- Files of a directory are sorted by name, ignoring case, before its sub-directories
  (same order). Directories already visited through a symbolic link are skipped.
- The destructor cancels the scan and waits for the thread.

**Open point:** an empty filter (empty `FileTypes`) leaves no pattern, so
`entryList()` matches every file. What Qt 3 did with an empty filter string was not
checked. The new-project dialogue defaults to `*.c *.h`.

## Logging

| Category              | Level          | Content                                                      |
|-----------------------|----------------|--------------------------------------------------------------|
| `kscope.project`      | debug, warning | Open/close/create, option and session counts, write failures |
| `kscope.project.scan` | debug, warning | Each directory, the scan result, a start while running       |

Both categories default to `QtInfoMsg`, so only warnings show. For debug output:

```sh
QT_LOGGING_RULES="kscope.project*.debug=true" kscope
```

## Tests

| Test (CTest)   | Label       | Source                                       | Covers                                                                |
|----------------|-------------|----------------------------------------------|-----------------------------------------------------------------------|
| `project`      | `port`      | `tests/port/tst_project.cpp`                 | KDE 3 fixtures both ways, error messages, `ProjectManager::create()`  |
|                |             |                                              | cases, `setOptions()`, `cscope.files`, profiles, temporary projects,  |
|                |             |                                              | the baseline sample scanned and stored end to end                     |
| `dirscanner`   | `port`      | `tests/port/tst_dirscanner.cpp`              | Flat, recursive, snapshot, `;` filters, symlink loop, cancel, destroy |
| `project-kde3` | `reference` | `tests/port/kde3/check-project-roundtrip.sh` | KDE 3 reads the port's files (`projtool`); skipped without Docker     |

## See also

- [Formats](../baseline/formats.md): the `cscope.proj` and `cscope.files` contracts
- [Building the Qt 6 port](building.md): the `kscope_ported` library and all tests
- [Tool backends → Qt 6](backends.md): the same injection pattern for program paths
