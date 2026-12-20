# Projects and scanning

A project is a directory with a `cscope.proj` file, the list of source files in
`cscope.files` and the cscope database. KScope2 can also open a `cscope.out` file as a
temporary project. The files are described in
[File formats and tools](formats.md#1-cscopeproj-the-project-file). The project directory
also holds the [class data](front-ends.md#class-data), which `KScope` builds and the
project classes do not know.

| Class             | Task                                                                                        |
|-------------------|---------------------------------------------------------------------------------------------|
| `ProjectBase`     | Options and their defaults, file list, database check; used as it is for temporary projects |
| `Project`         | Reads and writes `cscope.proj`: options and session                                         |
| `ProjectManager`  | Creates, opens and closes the current project                                               |
| `DirScanner`      | Finds source files in a directory tree                                                      |
| `FileQuestionDlg` | Asks whether to remove missing or add new files in the Project Files dialogue               |
| `ProjectFilesDlg` | The Project Files dialogue                                                                  |
| `UpdateDirDlg`    | Shows the new and missing files of a directory, and asks what to do                         |
| `MissingFilesDlg` | Shows missing and new files of the project when it opens and after a build                  |

## Errors and settings

These classes show no dialogues and do not read the configuration. Functions that can fail
take a `QString* pError`, and `KScope` shows the message. `KScope` also keeps the list of
recent projects, and passes the system profile (fast or slow) to
`ProjectBase::setFastProfileDefaults()`, on which the defaults of new projects depend.

`cscope.proj` is opened with `KConfig::SimpleConfig`, so system-wide and global KDE
settings do not mix in. Values are read and written with the typed functions of KConfig,
which understand the files of KScope 1.6; see [Value rules](formats.md#value-rules).

The key `ClassTreeFiles` of the session is written only if a class hierarchy is open, so
that the files of other projects stay as they were.

## DirScanner

`DirScanner` is a `QThread`, so that the window stays usable during a long scan.

| Function or signal                                            | Meaning                                                                                     |
|---------------------------------------------------------------|---------------------------------------------------------------------------------------------|
| `start(dir, nameFilter, recursive, setExisting)`              | Starts a scan; files in `setExisting` (absolute paths) are skipped                          |
| `progress(int nFiles)`                                        | After each directory: the number of files added from it                                     |
| `scanDone(int nFiles)`                                        | The last action of the thread: the number of files, or -1 or a partial count after a cancel |
| `getFiles()`                                                  | The absolute paths found, in scan order; valid after `scanDone()`                           |
| `check(projDir, root, nameFilter, listed, dir)`               | Compares a file list, or only its files in `dir`, with the disk; emits the same signals     |
| `getMissing()`                                                | Entries of the list whose files do not exist, in its order; empty after `start()`           |
| `isMissing(entry, projDir, root)`                             | Static: tests one entry                                                                     |
| `missingEntries(listed, reported, projDir, root, pUnmatched)` | Static: entries of the list for paths that cscope has reported as not found                 |
| `cancel()`, `wasCancelled()`                                  | Stop at the next file or directory; can be called from any thread                           |

- Both signals come from the worker thread. Connect them with `Qt::QueuedConnection` to
  objects of the user interface.
- Spaces and semicolons separate the patterns of the name filter. An empty filter finds
  every file.
- The files of a directory come before its sub-directories. Both are sorted by name,
  ignoring case.
- A directory that was already visited through a symbolic link is skipped.
- The destructor cancels the scan and waits for the thread.

`check()` uses the same thread for the Update button of the Project Files dialogue, for
the [check when a project opens](main-window.md#check-of-the-file-list) and for
[Update Directory](main-window.md#update-directory):

- `getFiles()` gives the files under the source root that are not listed. `scanDone()`
  gives their number, or always -1 after a cancel.
- The first `progress(0)` comes before the first file is tested, so that the user can
  cancel at any time.
- The case of the name filter matters, as `*.c` and `*.C` are two file types of a project.
  `start()` ignores it.
- An empty filter finds no new files, only missing ones. So does a source root that is
  empty or does not exist.
- A file that is listed under another name, for example through a symbolic link, is not
  new.
- With `dir`, only files in this directory and its sub-directories are reported, missing
  ones by the cleaned path of the entry. All entries are still tested, because a file in
  `dir` can be listed under another name. A hidden `dir` is scanned, but not its hidden
  sub-directories. If `dir` does not exist, all its listed files are missing.
- An entry is missing only if it exists neither relative to the project directory, as
  cscope reads it, nor relative to the source root, as KScope2 reads it. Entries that are
  not valid UTF-8 are never missing, because their real path is unknown.

`missingEntries()` serves the [results of a cscope
run](main-window.md#results-of-a-cscope-run). cscope changes the form of some paths (see
[cscope](formats.md#61-cscope)), so they cannot be looked up in the list as text. Paths
whose entry exists, or that have no entry, are returned in `pUnmatched`: cscope also
"cannot find" a file that it cannot read, and such a file must not be removed from the
project.

`ProjectBase::containsHome()` is true for `/`, the home directory and every directory
above it; symbolic links are resolved. The check when a project opens does not search such
a source root for new files, as this could take very long. Update does, because the user
asks for it and can cancel.

## Logging

| Category              | Messages                                                                                                                              |
|-----------------------|---------------------------------------------------------------------------------------------------------------------------------------|
| `kscope.project`      | Open, close and create, number of options and session entries, write failures                                                         |
| `kscope.project.scan` | The directory of a check, each directory scanned, the result of a scan, the missing files of a check, a start while a scan is running |

## Tests

| Test         | Source                     | Checks                                                                                                                                                                                                                                                                                     |
|--------------|----------------------------|--------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `project`    | `tests/tst_project.cpp`    | Reading and writing project files, errors, creating projects, options, file list, changing single entries, source roots that contain the home directory, temporary projects, the sample project from scan to saved list                                                                    |
| `dirscanner` | `tests/tst_dirscanner.cpp` | Flat and recursive scans, existing files, filters, symbolic link loops, cancel, destruction; comparing a file list with the disk: missing and new files, file types, hidden directories, links, entry forms, cancel, the check of one directory; entries for the paths that cscope reports |

`tests/fixtures/project/` holds ten cases that check the compatibility with KScope 1.6.
For each there is:

- `cases/<case>.in`: what to write, one `key=value` per line; `tests/projcase.h` describes
  the keys
- `kde3/<case>/cscope.proj`: the file that the KDE 3 code of KScope 1.6.2 wrote for it
- `kde3/<case>.out`: the values that the same code read back
- `native/<case>.out`: for a case with odd values, the values that KF6 KConfig reads. The
  test uses it instead of the file in `kde3/`

The test reads each file and compares the values, then writes the case and compares the
files byte by byte. The files in `kde3/` cannot be generated again without KScope 1.6.2,
so do not change them.

## See also

- [File formats and tools](formats.md): `cscope.proj`, `cscope.files` and the value rules
- [Configuration](configuration.md): the global settings
- [Forms and dialogs](forms.md): the New Project dialogue
