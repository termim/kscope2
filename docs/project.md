# Projects and scanning

A project is a directory with a `cscope.proj` file, the list of source files in
`cscope.files` and the cscope database. KScope can also open a `cscope.out` file as a
temporary project. The files are described in
[File formats and tools](formats.md#1-cscopeproj-the-project-file).

| Class             | Task                                                                                        |
|-------------------|---------------------------------------------------------------------------------------------|
| `ProjectBase`     | Options and their defaults, file list, database check; used as it is for temporary projects |
| `Project`         | Reads and writes `cscope.proj`: options and session                                         |
| `ProjectManager`  | Creates, opens and closes the current project                                               |
| `DirScanner`      | Finds source files in a directory tree                                                      |
| `ProjectFilesDlg` | The Project Files dialogue                                                                  |

## Errors and settings

These classes show no dialogues and do not read the configuration. Functions that can fail
take a `QString* pError`, and `KScope` shows the message. `KScope` also keeps the list of
recent projects, and passes the system profile (fast or slow) to
`ProjectBase::setFastProfileDefaults()`, on which the defaults of new projects depend.

`cscope.proj` is opened with `KConfig::SimpleConfig`, so system-wide and global KDE
settings do not mix in. Values are read with the rules of KDE 3 through `Kde3Config`
(`src/kde3config.h`), because files written by KScope 1.6 must keep their meaning; see
[Value rules](formats.md#value-rules).

## DirScanner

`DirScanner` is a `QThread`, so that the window stays usable during a long scan.

| Function or signal                               | Meaning                                                                                     |
|--------------------------------------------------|---------------------------------------------------------------------------------------------|
| `start(dir, nameFilter, recursive, setExisting)` | Starts a scan; files in `setExisting` (absolute paths) are skipped                          |
| `progress(int nFiles)`                           | After each directory: the number of files added from it                                     |
| `scanDone(int nFiles)`                           | The last action of the thread: the number of files, or -1 or a partial count after a cancel |
| `getFiles()`                                     | The absolute paths found, in scan order; valid after `scanDone()`                           |
| `cancel()`, `wasCancelled()`                     | Stop at the next directory; can be called from any thread                                   |

- Both signals come from the worker thread. Connect them with `Qt::QueuedConnection` to
  objects of the user interface.
- Spaces and semicolons separate the patterns of the name filter. An empty filter finds
  every file.
- The files of a directory come before its sub-directories. Both are sorted by name,
  ignoring case.
- A directory that was already visited through a symbolic link is skipped.
- The destructor cancels the scan and waits for the thread.

## Logging

| Category              | Messages                                                                      |
|-----------------------|-------------------------------------------------------------------------------|
| `kscope.project`      | Open, close and create, number of options and session entries, write failures |
| `kscope.project.scan` | Each directory, the result of a scan, a start while a scan is running         |

## Tests

| Test         | Source                     | Checks                                                                                                                                           |
|--------------|----------------------------|--------------------------------------------------------------------------------------------------------------------------------------------------|
| `project`    | `tests/tst_project.cpp`    | Reading and writing project files, errors, creating projects, options, file list, temporary projects, the sample project from scan to saved list |
| `dirscanner` | `tests/tst_dirscanner.cpp` | Flat and recursive scans, existing files, filters, symbolic link loops, cancel, destruction                                                      |

`tests/fixtures/project/` holds ten cases that check the compatibility with KScope 1.6.
For each there is:

- `cases/<case>.in`: what to write, one `key=value` per line; `tests/projcase.h` describes
  the keys
- `kde3/<case>/cscope.proj`: the file that the KDE 3 code of KScope 1.6.2 wrote for it
- `kde3/<case>.out`: the values that the same code read back

The test reads each file and compares the values, then writes the case and compares the
files byte by byte. The files in `kde3/` cannot be generated again without KScope 1.6.2,
so do not change them.

## See also

- [File formats and tools](formats.md): `cscope.proj`, `cscope.files` and the value rules
- [Configuration](configuration.md): the global settings
- [Forms and dialogs](forms.md): the New Project dialogue
