# KScope 1.6.2 on-disk formats and external-tool contracts

This document is a reference for the file formats KScope 1.6.2 reads and writes, and for
the command lines and output grammars of the external programmes it drives. A Qt 6 port
should stay compatible with these, and parser tests can be written against them.

Everything here is taken from the source tree under `src/`. Citations use the form
`src/file.cpp:line`. Where the source is ambiguous, or where behaviour depends on KDE 3,
Qt 3 or the external tool rather than on KScope code, this is said explicitly and the
point is listed in [Open questions](#7-open-questions).

Conventions used below:

- "KConfig string list" means a value written with `KConfig::writeEntry(key, QStringList)`
  and read with `readListEntry(key)`. The default separator is `,`, and KDE 3 escapes
  separators inside items. The escaping rules come from kdelibs, not from KScope.
- "KConfig bool" values are written by `writeEntry(key, bool)` as `true` / `false`.
- A "line" in a KScope-written text file ends with `\n`.

## 1. `cscope.proj` (project configuration)

### Location and lifecycle

- A project is a directory. `ProjectManager::create()` makes a new directory `<name>`
  inside the chosen parent. If the chosen path's last component is `.cscope`, the project
  directory is `<parent>/.cscope` instead (`src/projectmanager.cpp:61-100`).
- `Project::create()` writes `<projdir>/cscope.proj` with `KConfig`, then calls `sync()`
  (`src/project.cpp:401-421`).
- `Project::open(sPath)` takes the project directory, not the file. It opens
  `sPath + "/cscope.proj"` (`src/project.cpp:90-133`). The open-project dialogue filters
  for files named `cscope.proj` (`src/openprojectdlg.cpp:44`). The recent-projects list
  stores the directory path (`src/projectmanager.cpp:128`).
- Opening fails if the version key is not 2, or if `Project/Name` is missing
  (`src/project.cpp:108-122`).

### Groups and keys

The version key is written to the KConfig default group (`setGroup("")`), so it appears
before the first `[group]` header in the file (`src/project.cpp:37`, `:109-110`,
`:408-409`).

| Group            | Key               | Type                    | Default when missing        | Meaning                                                                  | Read / written                         |
| ---------------- | ----------------- | ----------------------- | --------------------------- | ------------------------------------------------------------------------ | -------------------------------------- |
| (default)        | `Version`         | unsigned int            | 0, which is rejected        | Must equal `PROJECT_CONFIG_VER` = 2                                      | `src/project.cpp:110` / `:409`         |
| `Project`        | `Name`            | string                  | null, which is rejected     | Display name of the project                                              | `src/project.cpp:118` / `:413`         |
| `Project`        | `RootPath`        | string (path)           | `/`                         | Source root; default make directory; start dir for "add files"           | `src/project.cpp:165` / `:426`         |
| `Project`        | `FileTypes`       | string, space separated | empty                       | File patterns such as `*.c *.h`; also used raw as a KFileDialog filter   | `src/project.cpp:154`, `:166` / `:427` |
| `Project`        | `Kernel`          | bool                    | `false` (`DEF_IS_KERNEL`)   | Pass `-k` to cscope                                                      | `src/project.cpp:167` / `:428`         |
| `Project`        | `InvIndex`        | bool                    | `true` (`DEF_INV_INDEX`)    | Pass `-q` to cscope                                                      | `src/project.cpp:168` / `:429`         |
| `Project`        | `NoCompress`      | bool                    | `false` (`DEF_NO_COMPRESS`) | Pass `-c` to cscope                                                      | `src/project.cpp:169` / `:430`         |
| `Project`        | `SlowPathDef`     | bool                    | `false` (`DEF_SLOW_PATH`)   | Pass `-D` to cscope, if cscope supports it                               | `src/project.cpp:170` / `:431`         |
| `Project`        | `AutoRebuildTime` | int, seconds            | 0 (KConfig numeric default) | `-1` means off; `0` means rebuild at once on save; `n` means after `n` s | `src/project.cpp:171` / `:432`         |
| `Project`        | `TabWidth`        | unsigned int            | 0 (KConfig numeric default) | Per-project tab width; 0 means use the editor default                    | `src/project.cpp:172` / `:433`         |
| `Project`        | `CtagsCommand`    | string                  | `DEF_CTAGS_COMMAND`         | Extra ctags arguments, split with `KShell::splitArgs`                    | `src/project.cpp:173` / `:434`         |
| `AutoCompletion` | `Enabled`         | bool                    | `false` (KConfig default)   | Enable symbol auto-completion                                            | `src/project.cpp:177` / `:438`         |
| `AutoCompletion` | `MinChars`        | unsigned int            | 3 (`DEF_AC_MIN_CHARS`)      | Minimum symbol length before completing                                  | `src/project.cpp:178` / `:439`         |
| `AutoCompletion` | `Delay`           | unsigned int, ms        | 500 (`DEF_AC_DELAY`)        | Delay before completion starts                                           | `src/project.cpp:180` / `:440`         |
| `AutoCompletion` | `MaxEntries`      | unsigned int            | 100 (`DEF_AC_MAX_ENTRIES`)  | Maximum number of completion entries                                     | `src/project.cpp:181` / `:441`         |
| `Session`        | `OpenFiles`       | KConfig string list     | empty                       | Open editors, each item `path:line:col`                                  | `src/project.cpp:207` / `:242`         |
| `Session`        | `LastOpenFile`    | string (path)           | empty                       | Editor that was active on close                                          | `src/project.cpp:211` / `:245`         |
| `Session`        | `QueryFiles`      | KConfig string list     | empty                       | File names of saved query and history pages (section 4)                  | `src/project.cpp:214` / `:248`         |
| `Session`        | `CallTreeFiles`   | KConfig string list     | empty                       | File names of saved call-tree dialogues (section 5)                      | `src/project.cpp:215` / `:249`         |
| `Session`        | `Bookmarks`       | KConfig string list     | empty                       | Bookmarks, each item `path:line:col`                                     | `src/project.cpp:218` / `:253`         |
| `Session`        | `MakeCommand`     | string                  | `make`                      | Last make command line; written only if not empty                        | `src/project.cpp:222` / `:258-259`     |
| `Session`        | `MakeRoot`        | string (path)           | value of `RootPath`         | Last make working directory; written only if not empty                   | `src/project.cpp:223` / `:260-261`     |

`DEF_CTAGS_COMMAND` is defined at `src/projectbase.h:44-49`. As C source it is:

```c
"--regex-c=\"/^[ \\t]*([_a-zA-Z][_a-zA-Z0-9]*):/\\1/l,label/\" "
"--regex-c=\"/^[ \\t]*#[ \\t]*include[ \\t]*[\\\"<]"
"([_a-zA-Z0-9\\.\\/]*)[\\\">]/\\1/i,include/\" "
"--regex-c++=\"/^[ \\t]*#[ \\t]*include[ \\t]*[\\\"<]"
"([_a-zA-Z0-9\\.\\/]*)[\\\">]/\\1/i,include/\""
```

After C unescaping, the runtime string is:

```text
--regex-c="/^[ \t]*([_a-zA-Z][_a-zA-Z0-9]*):/\1/l,label/" --regex-c="/^[ \t]*#[ \t]*include[ \t]*[\"<]([_a-zA-Z0-9\.\/]*)[\">]/\1/i,include/" --regex-c++="/^[ \t]*#[ \t]*include[ \t]*[\"<]([_a-zA-Z0-9\.\/]*)[\">]/\1/i,include/"
```

Notes:

- Defaults for a new project come from `ProjectBase::getDefOptions()`
  (`src/projectbase.cpp:87-115`). They partly depend on the global `SystemProfile`:
  `Fast` gives `AutoRebuildTime=10` and `AutoCompletion/Enabled=true`; `Slow` gives `-1`
  and `false`. The defaults in the table above are the read-side fallbacks used by
  `Project::getOptions()` when a key is missing. They are not the same as the new-project
  defaults (for example `AutoRebuildTime` falls back to 0, not to 10 or -1).
- `getDefOptions()` sets `slFileTypes` to `*.c *.h` (`src/projectbase.cpp:93-94`). It
  does not set `sCtagsCmd`. The new-project dialogue calls `getDefOptions()`
  (`src/newprojectdlg.cpp:73`), shows `opt.sCtagsCmd` in the edit field
  (`src/newprojectdlg.cpp:138`), and stores the field's text
  (`src/newprojectdlg.cpp:194`). A new project therefore writes an empty
  `CtagsCommand=` unless the user types one. `DEF_CTAGS_COMMAND` is only the
  read-side fallback for a missing key (see the open questions).
- `OpenFiles` items: `line` and `col` are 1-based. `EditorPage::getCursorPos()` adds 1 to
  KTextEditor's 0-based values (`src/editorpage.cpp:517-520`). `setCursorPos()` subtracts
  1 and rejects line 0 (`src/editorpage.cpp:537-543`).
- `Bookmarks` items: `line` is the 0-based KTextEditor mark line, and `col` is always 0
  (`src/editorpage.cpp:297`). It is restored with `addBookmark(m_nLine)` with no
  adjustment (`src/editortabs.cpp:379`, `src/editorpage.cpp:276`).
- Location items are built as `path + ":" + line + ":" + col`
  (`src/project.cpp:68-69`). They are parsed with `section(':', 0, 0)`,
  `section(':', 1, 1)` and `section(':', 2, 2)` (`src/project.cpp:47-49`). A path that
  contains `:` therefore does not survive a round trip.
- The `Session` group is written only for persistent projects, not for temporary
  `cscope.out` projects (`src/kscope.cpp:1007`, `:1033`, `:1043`).
- The project's symbol history (`m_slSymHistory`) is not stored in `cscope.proj`. It lives
  only in memory (`src/project.cpp:374-386`).

Example of a newly created project (Fast profile, written by `create()` and
`writeOptions()`):

```ini
Version=2

[AutoCompletion]
Delay=500
Enabled=true
MaxEntries=100
MinChars=3

[Project]
AutoRebuildTime=10
CtagsCommand=--regex-c="/^[ \\t]*([_a-zA-Z][_a-zA-Z0-9]*):/\\1/l,label/" ...
FileTypes=*.c *.h
InvIndex=true
Kernel=false
Name=myproj
NoCompress=false
RootPath=/home/user/src/myproj
SlowPathDef=false
TabWidth=0
```

The key order in the file, and how KConfig escapes backslashes in `CtagsCommand`, are
decided by KDE 3 KConfig, not by KScope. See the open questions.

### Temporary projects (`cscope.out`)

`ProjectBase::open(path)` accepts any file whose first line matches the `sscanf` pattern
`"cscope %d %s"` (`src/projectbase.cpp:139-153`). The project directory is the directory
holding that file, the name is its absolute path, and the options are
`getDefOptions()` with `RootPath` set to that directory (`src/projectbase.cpp:40-60`).
For such a project no `cscope.proj` is read or written, and `isTemporary()` returns true
(`src/projectbase.h:226`). `dbExists()` checks for `<projdir>/cscope.out`
(`src/projectbase.cpp:66-69`).

## 2. `cscope.files`

- Location: `<projdir>/cscope.files` (`src/project.cpp:103`,
  `src/projectbase.cpp:169-173`).
- Format: plain text, one entry per line, written as `path + "\n"`
  (`src/project.cpp:313`, `:334`). It is written with `QTextStream` in the default
  (locale) encoding.
- Option lines: on reading, any line whose first character is `-` is skipped
  (`src/project.cpp:284`, `src/projectbase.cpp:181`, `src/project.cpp:360`). These are
  cscope option lines. KScope never writes them, but it keeps them out of the file list.
  It does not keep them either: `storeFileList()` truncates the file and writes only the
  dialogue's file entries (`src/project.cpp:305`), so option lines added by hand are
  lost when the file list is edited in KScope.
- Empty lines: `sFilePath.at(0)` on an empty `QString` returns a null `QChar`, which is
  not `-`, so an empty line would be passed on as an empty path. KScope never writes
  empty lines.
- Path style: absolute. Every path KScope writes comes from:
  - `KFileDialog::getOpenFileNames()` (`src/projectfilesdlg.cpp:233`), which returns
    absolute paths;
  - `DirScanner`, which builds `dir.absPath() + "/" + name`
    (`src/dirscanner.cpp:130`);
  - a newly saved editor file path (`src/kscope.cpp:1699`).
  Paths are not quoted or escaped, so a path containing a newline cannot be stored.
- Writers:
  - `Project::storeFileList()` rewrites the whole file from the project-files dialogue
    (`src/project.cpp:300-319`, called from `src/kscope.cpp:358`). It iterates
    `ProjectFilesDlg::firstItem()` / `nextItem()` (`src/projectfilesdlg.cpp:128-150`).
  - `Project::addFile()` appends one path (`src/project.cpp:326-338`). It is used when
    a new file is saved and the user agrees to add it (`src/kscope.cpp:1693-1711`).
- Readers:
  - `Project::loadFileList()` and `ProjectBase::loadFileList()` (the same logic, for
    temporary projects) (`src/project.cpp:272-293`, `src/projectbase.cpp:163-190`).
  - `Project::isEmpty()` (`src/project.cpp:348-368`).
  - cscope itself. `cscope -b` runs with the project directory as its working directory
    (section 6.2) and is not given `-i`, so it relies on cscope's default of reading
    `cscope.files` from the working directory. That default is cscope behaviour, not
    KScope code.

## 3. Global settings (`kapp->config()`)

The global configuration is the application `KConfig` (`kapp->config()`), read in
`KScopeConfig::load()` (`src/kscopeconfig.cpp:140-212`) and written in
`KScopeConfig::store()` (`src/kscopeconfig.cpp:238-291`). By KDE 3 convention this is the
file `kscoperc` in the user's KDE config directory (`$KDEHOME/share/config/kscoperc`,
`KDEHOME` defaulting to `~/.kde`). The file name is not in the KScope source. The Qt 6
port uses `~/.config/kscoperc` and copies the KDE 3 file there once
([configuration.md](../port/configuration.md#file-location-and-migration)).

Built-in defaults are in `KScopeConfig::s_cpDef` (`src/kscopeconfig.cpp:84-121`).
`load()` uses them as fallbacks for most keys, but not for the `Programs` group (see the
notes below). `loadDefault()` copies `s_cpDef` wholesale (`src/kscopeconfig.cpp:218-221`).

### Groups and keys

| Group           | Key                  | Type                        | Default on read                  | Meaning                                                                                        | Read / written                              |
| --------------- | -------------------- | --------------------------- | -------------------------------- | ---------------------------------------------------------------------------------------------- | ------------------------------------------- |
| `Programs`      | `CScope`             | string (path)               | empty (no fallback)              | cscope executable                                                                              | `src/kscopeconfig.cpp:155` / `:244`         |
| `Programs`      | `CTags`              | string (path)               | empty (no fallback)              | ctags executable                                                                               | `src/kscopeconfig.cpp:156` / `:245`         |
| `Programs`      | `Dot`                | string (path)               | empty (no fallback)              | Graphviz `dot` executable                                                                      | `src/kscopeconfig.cpp:157` / `:246`         |
| `Geometry`      | `ShowTagList`        | bool                        | `true`                           | Show the ctags list beside the editor                                                          | `src/kscopeconfig.cpp:161` / `:250`         |
| `Geometry`      | `Editor`             | int list                    | `200,800` if the list is empty   | Splitter sizes: tag list width, editor width                                                   | `src/kscopeconfig.cpp:163-165` / `:251`     |
| `Projects`      | `Recent`             | KConfig string list         | empty                            | Recent project dirs or `cscope.out` paths, newest first                                        | `src/kscopeconfig.cpp:169` / `:255`         |
| `Colors`        | (see colour table)   | colour                      | see colour table                 | GUI colours                                                                                    | `src/kscopeconfig.cpp:173-176` / `:258-260` |
| `Fonts`         | (see font table)     | font                        | `KGlobalSettings::generalFont()` | GUI fonts                                                                                      | `src/kscopeconfig.cpp:179-183` / `:263-269` |
| `Options`       | `CtagSortOrder`      | unsigned int, `CtagSort`    | 0 (`NameAsc`)                    | Sort column and direction of the tag list                                                      | `src/kscopeconfig.cpp:187-189` / `:273`     |
| `Options`       | `ReadOnlyMode`       | bool                        | `false`                          | Open files read-only                                                                           | `src/kscopeconfig.cpp:190` / `:274`         |
| `Options`       | `LoadLastProj`       | bool                        | `true`                           | Reopen the last project at start-up                                                            | `src/kscopeconfig.cpp:192` / `:275`         |
| `Options`       | `AutoTagHl`          | bool                        | `true`                           | Highlight the tag at the cursor position                                                       | `src/kscopeconfig.cpp:194` / `:276`         |
| `Options`       | `BriefQueryCaptions` | bool                        | `false`                          | Short query tab captions (`REF foo`)                                                           | `src/kscopeconfig.cpp:196` / `:277`         |
| `Options`       | `WarnModifiedOnDisk` | bool                        | `true`                           | Warn when an open file changes on disk                                                         | `src/kscopeconfig.cpp:198` / `:278`         |
| `Options`       | `AutoSortFiles`      | bool                        | `true`                           | Sort the file list when a project loads                                                        | `src/kscopeconfig.cpp:200` / `:279`         |
| `Options`       | `ExternalEditor`     | string                      | `kate --line %L %F`              | External editor command; `%F` is the file, `%L` the line                                       | `src/kscopeconfig.cpp:202` / `:280`         |
| `Options`       | `SystemProfile`      | unsigned int, `SysProfile`  | 0 (`Fast`)                       | Affects new-project defaults (section 1)                                                       | `src/kscopeconfig.cpp:203-204` / `:281`     |
| `Options`       | `EditorPopup`        | unsigned int, `EditorPopup` | 0 (`Embedded`)                   | Which context menu the embedded editor uses                                                    | `src/kscopeconfig.cpp:205-206` / `:282`     |
| `Options`       | `GraphOrientation`   | string                      | `TB`                             | DOT `rankdir`: `TB`, `LR`, `BT` or `RL`                                                        | `src/kscopeconfig.cpp:207-208` / `:283`     |
| `Options`       | `GraphMaxNodeDegree` | int                         | 10                               | Calls per graph node before a multi-call node is used                                          | `src/kscopeconfig.cpp:209-210` / `:284`     |
| `Options`       | `DefGraphView`       | int                         | 0                                | Call-tree dialogue view: 0 graph, 1 called, 2 calling                                          | `src/kscopeconfig.cpp:211-212` / `:285`     |
| `General`       | `FirstTime`          | bool                        | `true`                           | First run: maximise the window and open preferences                                            | `src/kscopeconfig.cpp:311-312` / `:289`     |
| `General`       | `ShowWelcomeDlg`     | bool                        | `true`                           | Show the welcome dialogue (`SHOW_WELCOME_ENTRY`)                                               | `src/kscopeconfig.cpp:326-327` / `:290`     |
| `Workspace`     | (KDE-managed)        | KDockMainWindow layout      | n/a                              | Dock layout, via `readDockConfig` / `writeDockConfig`                                          | `src/kscopeconfig.cpp:230` / `:299`         |
| `Workspace`     | `Qt6State`           | base64 string (port only)   | empty (default layout)           | Qt 6 port: `QMainWindow::saveState()`; 1.6.2 ignores it                                        | port `src/kscopeconfig.cpp`                 |
| `Qt6MainWindow` | (KF6-managed)        | KF6 `KMainWindow` keys      | none (1.6.2 defaults)            | Qt 6 port: toolbar, menu bar, status bar settings; window size and state go to `kscopestaterc` | port `src/kscope.cpp`                       |

### Enumerations (`src/kscopeconfig.h`)

| Enum              | Values                                                                                    | Source                                                  |
| ----------------- | ----------------------------------------------------------------------------------------- | ------------------------------------------------------- |
| `CtagSort`        | `NameAsc`=0, `NameDes`=1, `LineAsc`=2, `LineDes`=3, `TypeAsc`=4, `TypeDes`=5              | `src/kscopeconfig.h:61-62`                              |
| `SysProfile`      | `Fast`=0, `Slow`=1                                                                        | `src/kscopeconfig.h:70`                                 |
| `EditorPopup`     | `Embedded`=0 (popup `ktexteditor_popup`), `KScopeOnly`=1 (popup `kscope_popup`)           | `src/kscopeconfig.h:74`, `src/kscopeconfig.cpp:682-697` |
| Graph orientation | `TB`, `LR`, `BT`, `RL`; "rotate" moves to the next one, and an unknown value becomes `TB` | `src/graphwidget.cpp:43`, `:415-432`                    |

### Colour keys (group `Colors`)

The `ColorElement` index is the position in `eiColors[]` (`src/kscopeconfig.cpp:56-67`,
enum at `src/kscopeconfig.h:52-54`). The values are written with
`writeEntry(key, QColor)`. KDE 3 writes the `R,G,B` form (`16,32,48`). It reads
`#rrggbb` as a colour name too; an unreadable name or a part outside 0-255 gives an
invalid colour, while a value without two commas gives the default (KDE 3 fixtures,
[configuration.md](../port/configuration.md#value-rules)).

| Index | `ColorElement`    | Key              | Default   |
| ----- | ----------------- | ---------------- | --------- |
| 0     | `FileListFore`    | `FileListFore`   | black     |
| 1     | `FileListBack`    | `FileListBack`   | white     |
| 2     | `TagListFore`     | `TagListFore`    | black     |
| 3     | `TagListBack`     | `TagListBack`    | white     |
| 4     | `QueryWindowFore` | `QueryListFore`  | black     |
| 5     | `QueryWindowBack` | `QueryListBack`  | white     |
| 6     | `GraphBack`       | `GraphBack`      | `#c0c0c0` |
| 7     | `GraphNode`       | `GraphNode`      | `#c0ff80` |
| 8     | `GraphText`       | `GraphText`      | black     |
| 9     | `GraphMultiCall`  | `GraphMultiCall` | `#ff8000` |

Defaults are at `src/kscopeconfig.cpp:91-102`. The enum names of entries 4 and 5 are
taken from their use at `src/querypagebase.cpp:58-61`. The config keys are
`QueryListFore` and `QueryListBack`, not `QueryWindow*`.

### Font keys (group `Fonts`)

| Index | `FontElement` | Key         |
| ----- | ------------- | ----------- |
| 0     | `FileList`    | `FileList`  |
| 1     | `TagList`     | `TagList`   |
| 2     | `QueryWindow` | `QueryList` |
| 3     | `Graph`       | `Graph`     |

Keys are at `src/kscopeconfig.cpp:72-77`, and the enum at `src/kscopeconfig.h:57-58`. The
default for every font is `KGlobalSettings::generalFont()`
(`src/kscopeconfig.cpp:148-151`). Fonts are written only if one was changed in this
session (`m_bFontsChanged`) (`src/kscopeconfig.cpp:263-269`), using
`writeEntry(key, QFont)`. The serialised form is the Qt 3 `QFont::toString()` with 10
fields, for example `Sans Serif,9,-1,5,75,0,0,0,0,0` (family, point size, pixel size,
style hint, weight 50 normal / 75 bold, italic, underline, strike-out, fixed pitch, raw
mode), confirmed by the KDE 3 fixtures. Int lists (`Geometry/Editor`) are written as
`150,650`, an empty list as `Editor=`; a non-number item reads as 0.

### Notes

- `Programs/*` are read with no default (`src/kscopeconfig.cpp:155-157`), so a missing
  key gives an empty path. The `s_cpDef` paths `/usr/bin/cscope`, `/usr/bin/ctags` and
  `/usr/bin/dot` (`src/kscopeconfig.cpp:85-87`) apply only through `loadDefault()`. On
  the first run (`General/FirstTime` missing), the preferences dialogue opens
  (`src/kscope.cpp:172-173`).
- `store()` always writes `General/FirstTime=false` and `ShowWelcomeDlg=false`
  (`src/kscopeconfig.cpp:288-290`).
- `ExternalEditor` is expanded by plain string replacement of `%F` and `%L`, then run
  through a shell (`KProcess::setUseShell(true)`, `DontCare`)
  (`src/kscope.cpp:1075-1082`). The file path is not quoted.
- `KMainWindow::setAutoSaveSettings()` (`src/kscope.cpp:155`) makes KDE store more
  window, toolbar and statusbar settings in the same file, under KDE-chosen groups. They
  are not defined by KScope. The Qt 6 port ignores these KDE 3 groups and uses
  `[Qt6MainWindow]` plus `$XDG_STATE_HOME/kscopestaterc`
  ([main-window.md](../port/main-window.md#window-state)).

## 4. Saved query pages

### When they are written and read

- When a persistent project closes, `QueryWidget::savePages()` saves every page with
  `shouldSave()` true, which means it is locked (`src/querypagebase.h:83`). Each returned
  file name is appended to `Session/QueryFiles` (`src/querywidget.cpp:158-174`,
  `src/kscope.cpp:1034`).
- When a project opens, `QueryWidget::loadPages()` loads each name from
  `Session/QueryFiles` in order (`src/querywidget.cpp:126-150`, `src/kscope.cpp:862`).
  A name starting with `History` goes into the history page, and any other name into a
  new query page. Pages that load successfully are locked again.
- Files live in the project directory, at `<projdir>/<file name>`
  (`src/querypagebase.cpp:76`, `:155`).
- Load deletes the file: after a successful read, and also when the version line
  does not match (`src/querypagebase.cpp:90-93`, `:131`). If `readHeader()` fails, the
  function returns `false` without deleting the file (`src/querypagebase.cpp:96-97`).

### File naming

Query pages (`QueryPage::getFileName`, `src/querypage.cpp:147-164`):

- The base is `m_sName` with every space replaced by `_`. `m_sName` is the full (not
  brief) caption set when the query was run, `QUERY_TYPES[type][0] + text`
  (`src/querypage.cpp:81`, `:124-127`).
- A counter starting at 1 is appended. The first `<base><n>` that does not exist yet in
  the project directory is used.
- If `m_sName` is empty, the name is `""` and nothing is saved.

Caption prefixes (`QUERY_TYPES`, `src/querypage.cpp:34-45`), indexed by query type:

| Type | `CscopeFrontend::QueryType` | Full prefix (used in file names) | Brief prefix              |
| ---- | --------------------------- | -------------------------------- | ------------------------- |
| 0    | `Reference`                 | `References to `                 | `REF `                    |
| 1    | `Definition`                | `Definition of `                 | `DEF `                    |
| 2    | `Called`                    | `Functions called by `           | `<-- `                    |
| 3    | `Calling`                   | `Functions calling `             | `-->` (no trailing space) |
| 4    | `Text`                      | `Search for `                    | `TXT `                    |
| 5    | (unused)                    | (empty)                          | (empty)                   |
| 6    | `Pattern`                   | `EGrep Search for `              | `GRP `                    |
| 7    | `FileName`                  | `Files named `                   | `FIL `                    |
| 8    | `Including`                 | `Files #including `              | `INC `                    |
| 9    | `None`                      | `Query`                          | `Query`                   |

Examples: a Definition query for `main` is saved as `Definition_of_main1`. A Calling query
for `foo` is saved as `Functions_calling_foo1`.

The query text is not sanitised, apart from spaces. A text containing `/` produces a
path into a subdirectory, which normally does not exist, so opening the file for writing
fails and the page is not saved.

History pages (`HistoryPage::getFileName`, `src/historypage.cpp:119-122`) are named
`History_<pageID>`. `pageID` is a per-run counter (`src/historypage.cpp:32`, `:41`).
The name is not checked for uniqueness.

### Layout

Written by `QueryPageBase::save()` (`src/querypagebase.cpp:146-176`) with `QTextStream`
in the default encoding:

```text
VERSION=2                 <- FILE_VERSION (src/querypagebase.cpp:33), exact match on load
<header lines>            <- writeHeader(); depends on the page class
<record 1, line 1>
<record 1, line 2>
<record 1, line 3>
<record 1, line 4>
<record 2, line 1>
...
```

Query page header (`QueryPage::writeHeader` / `readHeader`,
`src/querypage.cpp:172-209`), three lines:

1. `m_sName`: the full caption, for example `Definition of main`. It must be non-empty.
2. `m_nType`: decimal query type. It must be non-empty and less than 9 (`None`). Type 5
   is accepted.
3. `m_sText`: the query text. It must be non-empty.

There is no case-sensitivity flag in the file. `m_bCase` is not stored.

History page header: none. `readHeader()` returns `true` and `writeHeader()` writes
nothing (`src/historypage.h:57`, `:62`).

Records: four lines per record, taken in order from the view columns 0 to 3 of every item
(`src/querypagebase.cpp:168-173`). The view columns are `Function`, `File`, `Line`, `Text`
(`src/queryview.cpp:51-54`), so each record on disk is:

| Line | Content                                     |
| ---- | ------------------------------------------- |
| 1    | Function name (history pages: empty string) |
| 2    | File path                                   |
| 3    | Line number (decimal text)                  |
| 4    | Line text (raw, not encoded)                |

On load, a 4-state machine collects the lines and calls `addRecord()` after the fourth
(`src/querypagebase.cpp:100-128`). The local variable names in the reader (`sFile`,
`sFunc`, `sLine`, `sText`) do not match the on-disk order. `QueryPage::addRecord()`
passes them positionally to `QListViewItem(view, c0, c1, c2, c3)`
(`src/querypage.cpp:136-140`), so the round trip is correct. `HistoryPage::addRecord()`
ignores line 1 (`src/historypage.cpp:98-102`). An incomplete final record is dropped
silently. Lines are not escaped, so a record field containing a newline would corrupt
the file.

Example (`Definition_of_main1`):

```text
VERSION=2
Definition of main
1
main
main
/home/user/src/myproj/main.c
42
int main(int argc, char** argv)
```

## 5. Saved call-tree and call-graph files

There are two separate outputs.

1. Session files: these hold the whole call-tree dialogue, meaning the called tree, the
   calling tree and the graph. They are written by `CallTreeDlg::store()` and read by
   `CallTreeDlg::load()` with the bison/flex parser.
2. "Save As" exports: plain DOT written by `GraphWidget::save(const QString&)` to a
   path the user chooses (`src/calltreedlg.cpp:238-249`, `src/graphwidget.cpp:370-380`).
   They have no header and no call information, and KScope never reads them back.

### Naming and lifecycle (session files)

- `CallTreeDlg::setRoot(sFunc)` sets the name to `sFunc` with spaces replaced by `_`,
  followed by `++s_nFileNameIndex` (`src/calltreedlg.cpp:96-104`). The counter is a
  per-run static that starts at 0 (`src/calltreedlg.cpp:52`). The existence of the file
  is not checked. Example: the first graph for `main` in a run is `main1`.
- When a persistent project closes, `CallTreeManager::saveOpenDialogs()` calls `store()`
  on every open dialogue and appends its file name to `Session/CallTreeFiles`
  (`src/calltreemanager.cpp`, `src/kscope.cpp:1035`). The file is
  `<projdir>/<file name>`, opened with `fopen(..., "w+")` (`src/calltreedlg.cpp:206-231`).
- On project open, `loadOpenDialogs()` calls `load()` for each name and shows each
  dialogue (`src/kscope.cpp:863`). After a successful load, the name kept is the loaded
  name (`src/calltreedlg.cpp:190-192`).
- The file is deleted when the user closes the dialogue (`closeEvent`,
  `src/calltreedlg.cpp:132-139`). A file is not deleted after loading; the comment at
  `src/calltreedlg.cpp:147` says it is, but the code does not do it. It is rewritten by
  the next `store()`.

### Header

Written with `fprintf` (`src/calltreedlg.cpp:221-222`):

```text
VERSION=5
View=<n>
```

- `VERSION` is read with `fscanf("VERSION=%d\n")` and must equal `FILE_VERSION` = 5
  (`src/calltreedlg.cpp:42`, `:167-171`).
- `View` is `m_pViewGroup->selectedId()`: 0 is the call graph, 1 the called-functions
  tree, 2 the calling-functions tree (`src/calltreedlg.cpp:298-330`). It is read with
  `fscanf("View=%d\n")`. Only values 0 to 2 are applied; a missing or out-of-range value
  keeps `Options/DefGraphView` (`src/calltreedlg.cpp:174-178`).

### Body (writer side)

Order: called tree, calling tree, graph (`src/calltreedlg.cpp:225-227`).

Trees (`TreeWidget::save` / `saveItems`, `src/treewidget.cpp:99-145`):

```text
calltree {            <- "callingtree {" for the calling tree
<root function name>
{
<child items>
}
}
```

Each child item is written recursively, siblings first, each followed by its own children:

```text
<func> [ kscope_file="<file>", kscope_line=<line>, kscope_text="<hex(text)>"]
{
<grandchild items>
}
```

- `<func>`, `<file>` and `<line>` are written raw from list-view columns 0, 1 and 2.
  `<text>` (column 3) is hex-encoded with `Encoder` (see below).
- Only items that exist are written. A tree branch that was never expanded has no
  children in the file.

Graph (`GraphWidget::save(FILE*)` calls `write(str, "digraph", "->", true)`,
`src/graphwidget.cpp:359-364`, `:656-711`):

```text
digraph G {
	graph [rankdir=<GraphOrientation>, kscope_zoom=<zoom>];
	node [shape=box, height="0.01", style=filled, fillcolor="<#rrggbb>", fontcolor="<#rrggbb>", fontname="<family>", fontsize=<pt>];
	<node>;
	<caller>-><callee> [kscope_file="<file>",kscope_line=<line>,kscope_text="<hex(text)>"];
	...
}
```

- `fillcolor` is `Colors/GraphNode`, `fontcolor` is `Colors/GraphText`, and the font is
  `Fonts/Graph`, all in `QColor::name()` form (`src/graphwidget.cpp:675-682`).
- `kscope_zoom` is `m_dZoom` printed by `QTextStream`. It starts at 1.0 and is multiplied
  or divided by 2 on zoom (`src/graphwidget.cpp:124`, `:386-399`).
- Nodes come from iterating a `QDict`, so their order is unspecified. Each node line is
  followed by the out-edges of that node (`src/graphwidget.cpp:685-707`).
- `kscope_line` is `GraphEdge::getLine()`, which is `m_sLine.toUInt()`
  (`src/graphedge.h:94`). It is therefore `0` for an edge without call information.
- Multi-call nodes, which stand for "more than `GraphMaxNodeDegree` calls", are named
  `0` followed by three lowercase hex digits (`sprintf("0%.3x")`, for example `0000`)
  (`src/graphwidget.cpp:277-281`). Their edges have no call information
  (`src/graphwidget.cpp:284-294`).

### Encoder (`src/encoder.cpp`)

`kscope_text` holds `Encoder::encode(text)` (`src/encoder.cpp:54-73`):

- The input is `QString::latin1()`. Characters outside Latin-1 are lost.
- Each byte becomes two uppercase hex digits, high nibble first, using
  `CHAR_TO_HEX(c) = c < 0xA ? '0'+c : 'A'-0xA+c` (`src/encoder.cpp:31`). There is no
  separator and no terminator.
- `szStr[i] >> 4` is applied to a plain `char`. On platforms where `char` is signed,
  bytes of 0x80 or more give a negative high nibble and the output is not valid hex.

`Encoder::decode()` (`src/encoder.cpp:80-100`) uses
`HEX_TO_CHAR(h) = h > 'A' ? h-('A'-0xA) : h-'0'` (`src/encoder.cpp:32`). Because the
test is `>` and not `>=`, the digit `A` decodes to 17 instead of 10. Every byte with a
nibble of 0xA therefore round-trips wrongly. Examples: `:` (0x3A) becomes `1` (0x31),
`*` (0x2A) becomes `!` (0x21), and `J`, `Z`, `j` and `z` are also corrupted. A Qt 6 port
that must read 1.6.2 files bit-for-bit has to decide whether to reproduce this; see the
open questions. Lowercase hex digits are never written, and they would also decode
wrongly.

### Reader: lexer (`src/dotscan.lpp`)

| Pattern                  | Token returned                                                      | Line                           |
| ------------------------ | ------------------------------------------------------------------- | ------------------------------ |
| `graph`                  | `GRAPH`                                                             | `src/dotscan.lpp:18`           |
| `digraph`                | `DIGRAPH`                                                           | `src/dotscan.lpp:19`           |
| `calltree`               | `CALL_TREE`                                                         | `src/dotscan.lpp:20`           |
| `callingtree`            | `CALLING_TREE`                                                      | `src/dotscan.lpp:21`           |
| `node`                   | `NODE`                                                              | `src/dotscan.lpp:22`           |
| `->`                     | `DIR_EDGE`                                                          | `src/dotscan.lpp:23`           |
| `--`                     | `UNDIR_EDGE`                                                        | `src/dotscan.lpp:24`           |
| `[a-zA-Z_][a-zA-Z0-9_]*` | `NAME` (text)                                                       | `src/dotscan.lpp:10`, `:25`    |
| `\"(\\.\|[^\"])*\"`      | `STRING` (text without the outer quotes; escapes are not processed) | `src/dotscan.lpp:11`, `:26-30` |
| `[1-9][0-9]*`            | `NUMBER` (text)                                                     | `src/dotscan.lpp:13`, `:31`    |
| `[0-9]*\.[0-9]+`         | `NUMBER` (text)                                                     | `src/dotscan.lpp:14`, `:32`    |
| `[ \t\n]+`               | skipped                                                             | `src/dotscan.lpp:12`, `:33`    |
| any other character      | the character itself (`{ } [ ] , = ;` and so on)                    | `src/dotscan.lpp:34`           |

Keywords take precedence over `NAME` for equal-length matches, because they are listed
first. The integer pattern does not accept `0` or numbers with a leading zero, and
neither pattern accepts a sign.

### Reader: grammar (`src/dotparse.ypp`)

```text
file              : call_tree calling_tree graph
call_tree         : CALL_TREE '{' root_node '}'          (sets target = called tree)
calling_tree      : CALLING_TREE '{' root_node '}'       (sets target = calling tree)
root_node         : NAME '{' child_list '}'              (creates a root item)
child_list        : /* empty */ | child_node child_list
child_node        : NAME attributes '{' child_list '}'   (creates an item; sets columns 1-3
                                                          from kscope_file, kscope_line,
                                                          decode(kscope_text))
graph             : (GRAPH | DIGRAPH) NAME '{' graph_desc_list '}'
graph_desc_list   : /* empty */ | graph_desc_entry graph_desc_list
graph_desc_entry  : NODE attributes ';'                  (ignored)
                  | GRAPH attributes ';'                 (kscope_zoom -> setZoom(toDouble))
                  | NAME attributes ';'                  (addNode(name))
                  | NAME (DIR_EDGE | UNDIR_EDGE) NAME attributes ';'
                                                         (addCall(caller, callee,
                                                          kscope_file, kscope_line,
                                                          decode(kscope_text)))
attributes        : /* empty */ | '[' attr_list ']'
attr_list         : /* empty */ | attr | attr ',' attr_list
attr              : NAME '=' (NAME | STRING | NUMBER)
```

These rules come from `src/dotparse.ypp:45-218`. Semantic notes:

- The three sections are mandatory and must appear in this order.
- Attributes are collected in the static map `s_pMapAttr`. The map is cleared only after
  `node_record` and `edge_record` (`src/dotparse.ypp:86`, `:104`). It is not cleared
  after the `graph` or `node` default-attribute statements, nor after tree items. A
  missing attribute on a tree item therefore inherits the previous value.
- Only `kscope_zoom`, `kscope_file`, `kscope_line` and `kscope_text` are interpreted.
  Every other attribute is parsed and ignored.
- The tree reader sets an item open if it has children (`src/dotparse.ypp:164-166`,
  `:191-193`).
- `yyerror` prints to stderr. A parse error makes `load()` return `false`
  (`src/calltreedlg.cpp:186-187`).
- After a successful parse, `m_pGraphWidget->draw()` re-lays out the graph with dot
  (`src/calltreedlg.cpp:195`).

Writer/reader mismatches that make saved files unreadable:

- `kscope_line=0` (edges without call information, such as multi-call edges) is not a
  `NUMBER`. The lexer returns the character `'0'`, which causes a syntax error.
- Multi-call node names (`0000` and so on) are not `NAME`s. They also cause a syntax
  error.
- Function names that are not C identifiers also fail to parse. Examples are a cscope
  `<global>` caller (also produced by `src/queryviewdriver.cpp:113-119`) and C++ names
  with `::`.
- Inside a `STRING`, escaped quotes are only skipped, not unescaped. A `kscope_file` path
  containing `"` is written unescaped and breaks the file.

### Example session file

This example is built from the writer code for a root `main` that calls `init` at
`/src/main.c:12`, line text `\tinit();`. Only the called tree has been expanded, and the
settings are the defaults. The hex text is `09 69 6E 69 74 28 29 3B`. Tabs in the graph
section are literal tab characters.

```text
VERSION=5
View=0
calltree {
main
{
init [ kscope_file="/src/main.c", kscope_line=12, kscope_text="09696E697428293B"]
{
}
}
}
callingtree {
main
{
}
}
digraph G {
	graph [rankdir=TB, kscope_zoom=1];
	node [shape=box, height="0.01", style=filled, fillcolor="#c0ff80", fontcolor="#000000", fontname="Sans", fontsize=10];
	main;
	main->init [kscope_file="/src/main.c",kscope_line=12,kscope_text="09696E697428293B"];
	init;
}
```

The relative order of the `main` and `init` blocks depends on `QDict` iteration. The font
family and size depend on the user's settings.

## 6. External tool contracts

### 6.1 Frontend base (`src/frontend.cpp`, `src/frontend.h`)

All tools are run through `Frontend`, a subclass of KDE 3 `KProcess`.

- Start (`Frontend::run`, `src/frontend.cpp:79-110`):
  - `argv` is the given `QStringList`; element 0 is the executable.
  - The working directory is set only if `sWorkDir` is non-empty.
  - The start mode is `KProcess::NotifyOnExit`, or `Block` if `bBlock`. Communication
    is `KProcess::All`, so stdin, stdout and stderr are all pipes. No KScope frontend
    writes to stdin.
  - The environment is inherited, except for `ConfigFrontend` (section 6.6).
  - `run()` fails if a process is already running.
- stdout: `slotReadStdout` (`src/frontend.cpp:282-343`) splits the incoming bytes into
  tokens with `tokenize()` (`src/frontend.cpp:185-246`) and passes each complete token
  to the subclass's `parseStdout(token, delim)`.
- stderr: `slotReadStderr` converts each chunk with `setLatin1()` and passes it to
  `parseStderr()`. By default that emits `error(text)` (`src/frontend.cpp:253-256`,
  `:353-363`). Chunks are not split into lines unless the subclass does it.
- On exit, `finalize()` runs, then `finished(m_nRecords)` is emitted
  (`src/frontend.cpp:261-272`).

`ParserDelim` (`src/frontend.h:129-130`) is a bit set, held in `m_delim`. The subclass
may change it between tokens.

| Name      | Value | Delimits on  |
| --------- | ----- | ------------ |
| `Newline` | 0x01  | `\n`         |
| `Space`   | 0x02  | space        |
| `Tab`     | 0x04  | `\t`         |
| `WSpace`  | 0x06  | space or tab |
| `All`     | 0x07  | all of these |

Tokenizer rules (`src/frontend.cpp:185-246`):

- Space, tab and `\n` are always "whitespace". They are delimiters only if they are in
  `m_delim`.
- A token starts at the first non-whitespace character, so leading whitespace of any
  kind is dropped. A token ends at the first character that is in `m_delim`.
  Whitespace that is not a delimiter stays inside the token. Runs of delimiters never
  produce empty tokens, so empty fields and blank lines are invisible to parsers.
- `delim` reports which character ended the token.
- `\r` is not special.
- A token cut off at the end of a read chunk is held in `m_pCurToken` and continued with
  the next chunk.
- Bytes become a `QString` through `QString(const char*)`. With the Qt 3 default codec
  for C strings that is Latin-1; the partial-token path uses `fromLatin1`.

`ParseResult` (`src/frontend.h:134-139`):

| Value          | Effect in `slotReadStdout`                                                                                                              |
| -------------- | --------------------------------------------------------------------------------------------------------------------------------------- |
| `DiscardToken` | The token is deleted                                                                                                                    |
| `AcceptToken`  | The token is appended to the token list                                                                                                 |
| `RecordReady`  | The token is appended, `m_nRecords` is incremented, `dataReady(head)` is emitted, then `m_nRecordSize` tokens are removed from the head |
| `Abort`        | `kill()` is called (emits `aborted()`), and the rest of the buffer is ignored                                                           |

Record sizes: cscope 4 (`CSCOPE_RECORD_SIZE`, `src/cscopefrontend.h:36`), ctags 3
(`CTAGS_RECORD_SIZE`, `src/ctagsfrontend.h:33`), and 1 for dot, make and config
(`src/dotfrontend.cpp:40`, `src/makefrontend.cpp:47`, `src/configfrontend.cpp:37`).

### 6.2 cscope (`src/cscopefrontend.cpp`)

Option bits (`src/cscopefrontend.h:71-72`):

| Bit             | Value | Flag | Source of the bit                                                        |
| --------------- | ----- | ---- | ------------------------------------------------------------------------ |
| `VerboseOut`    | 0x01  | `-v` | Supported-args, from `CscopeVerifier` (`src/cscopefrontend.cpp:503-506`) |
| `SlowPathDef`   | 0x02  | `-D` | Project (`SlowPathDef`) AND supported-args (`src/cscopefrontend.cpp:94`) |
| `Kernel`        | 0x04  | `-k` | Project (`Kernel`)                                                       |
| `InvIndex`      | 0x08  | `-q` | Project (`InvIndex`)                                                     |
| `NoCompression` | 0x10  | `-c` | Project (`NoCompress`)                                                   |

Project bits are computed in `ProjectBase::initOptions()` (`src/projectbase.cpp:117-132`)
and installed with `CscopeFrontend::init(projPath, args)` (`src/kscope.cpp:964`). The
supported bits are installed with `setSupArgs()` (`src/kscope.cpp:1145`).

argv (`CscopeFrontend::run`, `src/cscopefrontend.cpp:75-104`): the subcommand arguments
come first, then the option flags in a fixed order.

```text
Query:   <Programs/CScope> -L<type> <text> -d [-C] [-v] [-k] [-q] [-c] [-D]
Rebuild: <Programs/CScope> -b [-v] [-k] [-q] [-c] [-D]
```

- `query()` (`src/cscopefrontend.cpp:116-138`): `<type>` is the decimal
  `QueryType` (0-4, 6-8; see section 4). `<text>` is passed as a single argv element.
  `-C` (ignore case) is added only if `bCase` is false. `nMaxRecords`, if greater than 0,
  aborts the process when cscope reports more lines than that (used by the call graph
  with `GraphMaxNodeDegree`, `src/graphwidget.cpp:915-916`, `:1001`).
- `rebuild()` (`src/cscopefrontend.cpp:143-163`): if a process is running, it is killed
  and the rebuild restarts from `finalize()` (`src/cscopefrontend.cpp:367-377`).
- Working directory: `s_sProjPath`, the project directory, or the directory holding
  `cscope.out` for a temporary project (`src/cscopefrontend.cpp:98`). This is how cscope
  finds `cscope.files` and `cscope.out` (and `cscope.in.out`, `cscope.po.out` with
  `-q`), by cscope's own defaults.
- Environment: inherited.
- Stream parsed: stdout, by a state machine (`parseStdout`,
  `src/cscopefrontend.cpp:194-342`). stderr is accumulated until a chunk ends with
  `\n`, then emitted as one `error()` message (`src/cscopefrontend.cpp:348-360`).

Build (rebuild) states. The machine starts in `BuildStart` with `m_delim = Newline`.

| State         | Delim     | Token                                                                | Action / next state                                           |
| ------------- | --------- | -------------------------------------------------------------------- | ------------------------------------------------------------- |
| `BuildStart`  | `Newline` | `Building cross-reference...` (whole line, exact)                    | go to `BuildSymbol`, delim `WSpace`                           |
| `BuildStart`  | `Newline` | `Building inverted index...` (exact)                                 | emit `buildInvIndex()`, stay                                  |
| `BuildStart`  | `Newline` | anything else                                                        | discard, stay                                                 |
| `BuildSymbol` | `WSpace`  | `>`                                                                  | go to `Building`, delim `Newline`                             |
| `BuildSymbol` | `WSpace`  | anything else                                                        | discard, stay                                                 |
| `Building`    | `Newline` | `sscanf "Building symbol database %d of %d"` matches with n == total | emit `progress(n,total)`; go to `BuildStart`, delim `Newline` |
| `Building`    | `Newline` | other matching progress line                                         | emit `progress`; go to `BuildSymbol`, delim `WSpace`          |
| `Building`    | `Newline` | no match                                                             | go to `BuildSymbol`, delim `WSpace`                           |

The constants are at `src/cscopefrontend.cpp:38-42`. All tokens are discarded, so a
rebuild produces no records.

Query states. The machine starts in `SearchSymbol` with `m_delim = WSpace`.

| State          | Delim     | Token                                 | Action / next state                                                                                                                                            |
| -------------- | --------- | ------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `SearchSymbol` | `WSpace`  | `>`                                   | go to `Searching`, delim `Newline`                                                                                                                             |
| `SearchSymbol` | `WSpace`  | `cscope:`                             | go to `SearchEnd`, delim `Newline`                                                                                                                             |
| `SearchSymbol` | `WSpace`  | anything else                         | falls through to `File` (no `break`, `src/cscopefrontend.cpp:260-267`)                                                                                         |
| `Searching`    | `Newline` | rest of the line                      | if it matches `Search %d of %d`, `Possible references retrieved %d of %d` or `Symbols matched %d of %d`, emit `progress`; go to `SearchSymbol`, delim `WSpace` |
| `SearchEnd`    | `Newline` | rest of the line, `sscanf "%d lines"` | if `nMaxRecords > 0` and the count is greater, `Abort`; else go to `File`, delim `WSpace`                                                                      |
| `File`         | `WSpace`  | file path                             | accept; if the previous state was not `LineText`, emit `progress(1,1)`; go to `Func`                                                                           |
| `Func`         | `WSpace`  | function name or line number          | accept; if `toInt() != 0`, treat it as the line number and go to `LineText` (delim `Newline`), else go to `Line`                                               |
| `Line`         | `WSpace`  | line number                           | accept; go to `LineText`, delim `Newline`                                                                                                                      |
| `LineText`     | `Newline` | rest of the line                      | `RecordReady`; go to `File`, delim `WSpace`                                                                                                                    |

Expected stdout shape for `-L` with `-v`:

```text
> Search 1 of 12
...
cscope: 2 lines
/path/to/file.c main 42 int main(int argc, char** argv)
/path/to/other.c <global> 7 extern int main(int, char**);
```

The progress lines and the `cscope: N lines` line are only expected when `-v` is passed.
Without them, the first token falls straight into the `File` state.

Record tokens: `file func line text`. The first three are separated by spaces or tabs.
The text is the rest of the line with its leading whitespace removed. A file path or
function name containing a space breaks the record alignment.

The consumer `QueryViewDriver::slotDataReady` (`src/queryviewdriver.cpp:100-130`) has a
special case. If the third token is not a non-zero integer, it treats the second token as
the line number and uses `<global>` as the function name.

`CscopeVerifier` (`src/cscopefrontend.cpp:488-522`) runs `kscope_config -co` (section
6.6) and sets `VerboseOut` / `SlowPathDef` only when the corresponding result token
equals `Yes` exactly.

### 6.3 ctags (`src/ctagsfrontend.cpp`)

- argv (`src/ctagsfrontend.cpp:56-85`):

  ```text
  <Programs/CTags> --excmd=n -u -f - <extra args...> <file>
  ```

  `<extra args>` is `KShell::splitArgs(Project/CtagsCommand)`
  (`src/ctagsfrontend.cpp:112-115`, set at `src/kscope.cpp:406`, `:714`). `<file>` is
  the absolute local path of the editor document (`src/editorpage.cpp:633`). `-u` means
  unsorted, and `-f -` writes to stdout.
- Working directory: not set, so it is inherited. Environment: inherited.
- `verify()` accepts an existing executable file whose name contains `ctags`
  (case-insensitive) (`src/ctagsfrontend.cpp:93-105`).
- Stream parsed: stdout. stderr goes to the default `error()` signal. The expected line
  format is Exuberant ctags with `--excmd=number`:

  ```text
  <name>\t<file>\t<line>;"\t<kind>[\t<extension fields...>]\n
  ```

State machine (`src/ctagsfrontend.cpp:125-177`). It starts in `Name` with
`m_delim = Tab`.

| State   | Delim     | Action                                                                                                                      |
| ------- | --------- | --------------------------------------------------------------------------------------------------------------------------- |
| `Name`  | `Tab`     | If the token starts with `ctags:` (a warning), go to `Other`, delim `Newline`. Else accept as the name and go to `File`     |
| `File`  | `Tab`     | Discard; go to `Line`                                                                                                       |
| `Line`  | `Tab`     | Drop the last 2 characters (`;"`), accept; go to `Type`, delim `All`                                                        |
| `Type`  | `All`     | `RecordReady` (the kind). If the token ended at a newline, go to `Name` (delim `Tab`); else go to `Other` (delim `Newline`) |
| `Other` | `Newline` | Discard the rest of the line; go to `Name`, delim `Tab`                                                                     |

Each record holds 3 tokens: name, line, kind. `CtagsList::slotDataReady`
(`src/ctagslist.cpp:168-...`) uses only the first character of the kind:

| Kind letter | Displayed as |
| ----------- | ------------ |
| `f`         | Function     |
| `v`         | Variable     |
| `s`         | Struct       |
| `d`         | Macro        |
| `m`         | Member       |
| `g`         | Enum         |
| `e`         | Enumerator   |
| `t`         | Typedef      |
| `l`         | Label        |
| `i`         | Include      |

The case labels are at `src/ctagslist.cpp:188-241`. Any other letter is shown as
`Unknown` (the `default` branch). `l` and `i` come from the default `CtagsCommand`
regexes (section 1).

### 6.4 dot (`src/dotfrontend.cpp`)

- Input file: `GraphWidget::draw()` creates a temporary file with
  `mkstemp("/tmp/kscope_dot.XXXXXX")` (`src/graphwidget.cpp:45`, `:321-327`) and writes
  the graph with `write(str, "graph", "--", false)`, which is an undirected graph without
  call information (`src/graphwidget.cpp:330-333`). The file is removed when dot
  finishes (`src/graphwidget.cpp:798-801`).
- argv (`src/dotfrontend.cpp:58-85`):

  ```text
  <Programs/Dot> -Tplain <tmpfile>
  ```

- Working directory and environment: inherited.
- `verify()` requires an executable regular file named exactly `dot`
  (`src/dotfrontend.cpp:93-105`).
- Stream parsed: stdout, with `m_delim = All`, so every whitespace-separated word is a
  token. stderr goes to the default `error()` signal.

Example DOT input written for drawing (default settings, root `main` calling `init`):

```text
graph G {
	graph [rankdir=TB, kscope_zoom=1];
	node [shape=box, height="0.01", style=filled, fillcolor="#c0ff80", fontcolor="#000000", fontname="Sans", fontsize=10];
	main;
	main--init;
	init;
}
```

`-Tplain` lines that are read (`DotFrontend::parseStdout`,
`src/dotfrontend.cpp:117-295`). The state machine starts in `Graph`.

| Plain line                                           | Fields used                                                                                                                                              |
| ---------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `graph <scale> <width> <height>`                     | `scale` is checked to be numeric but not used. `width` and `height` (inches) become `w*dpiX + 10` and `h*dpiY + 10` px, then `GraphWidget::resize()`     |
| `node <name> <x> <y> <width> <height> ...`           | Centre `(x*dpiX + 5, y*dpiY + 5)`, size `(w*dpiX, h*dpiY)`, then `drawNode(name, rect)`. The rest of the line (label, style, shape, colours) is skipped  |
| `edge <tail> <head> <n> <x1> <y1> ... <xn> <yn> ...` | The `n` control points become `(x*dpiX + 5, y*dpiY + 5)`, then `drawEdge(first, second, points)`. The rest of the line (label, style, colour) is skipped |
| `stop`                                               | Returns to state `Graph`                                                                                                                                 |

- DPI is `QPaintDeviceMetrics::logicalDpiX/Y()` of the graph widget
  (`src/dotfrontend.cpp:62-66`). `PAD` is 5 (`src/dotfrontend.cpp:107`).
- Coordinates are used as dot reports them. The y axis is not flipped.
- A token that fails `toDouble` / `toInt` leaves the state unchanged, so the parser waits
  for the next numeric token.
- After a node or edge, tokens are discarded until one ends with a newline
  (`EndNodeEdge`, `src/dotfrontend.cpp:287-291`).
- Node names are compared as raw tokens. Quoted names in dot output would keep their
  quotes and would not match.
- The first name on an `edge` line (dot's tail, the caller) is passed as `sCaller`, and
  the second as `sCallee` (`src/graphwidget.cpp:526-534`).
- `parseStdout` always returns `DiscardToken`, so `dataReady` is never emitted and
  `finished(0)` signals completion.

### 6.5 make (`src/makefrontend.cpp`)

- Shell mode: `setUseShell(true)` (`src/makefrontend.cpp:50`).
- argv: `MakeDlg::slotMake()` passes `QStringList::split(" ", commandText)`
  (`src/makedlg.cpp:171-172`). `MakeFrontend::run()` appends `2>&1`
  (`src/makefrontend.cpp:81-82`). In KProcess shell mode the arguments are joined into a
  single shell command line, so the effective command is
  `<shell> -c "<command words> 2>&1"`.
- Working directory: the make-root URL of the dialogue (`src/makedlg.cpp:172`). It is
  also pushed as the first entry of the directory stack (`src/makefrontend.cpp:77`).
- Environment: inherited.
- Stream parsed: stdout, which includes stderr because of `2>&1`. With
  `m_delim = Newline`, each line is one token and one record
  (`src/makefrontend.cpp:53`, `:131`). Leading whitespace is stripped and blank lines are
  dropped by the tokenizer.

Regexes, as they appear in the source (`src/makefrontend.cpp:33-40`):

```c
#define PATH_ELEM "[a-zA-Z0-9_\\.\\-]+"

#define RE_FILE_LINE \
	"((?:\\/)?(?:"PATH_ELEM"\\/)*"PATH_ELEM"):([0-9]+)(:[0-9]+)?: (.*)"
#define RE_ENTER_DIR \
	"Entering directory " \
	"\\`((\\/)?("PATH_ELEM"\\/)*"PATH_ELEM")"
#define RE_EXIT_DIR "Leaving directory"
```

The same regexes as runtime `QRegExp` strings, after C unescaping and macro expansion:

```text
RE_FILE_LINE:  ((?:\/)?(?:[a-zA-Z0-9_\.\-]+\/)*[a-zA-Z0-9_\.\-]+):([0-9]+)(:[0-9]+)?: (.*)
RE_ENTER_DIR:  Entering directory \`((\/)?([a-zA-Z0-9_\.\-]+\/)*[a-zA-Z0-9_\.\-]+)
RE_EXIT_DIR:   Leaving directory
```

Meaning (`src/makefrontend.cpp:92-132`). The regexes are tried in this order, with an
unanchored `search`:

1. `RE_FILE_LINE` matches a compiler error or warning `file:line[:col]: message`.
   Capture 1 is the file, 2 the line, 3 the optional `:col`, and 4 the message.
   - If the character at the match position is `/`, the file is absolute. Otherwise it
     is prefixed with the top of the directory stack and `/`.
   - `error(file, line, message)` is emitted.
   - The matched part of the line is replaced with the HTML
     `<a href="<file>&\2">\1:\2</a>\3: \4`.
2. `RE_ENTER_DIR` matches GNU make's ``Entering directory `<dir>'``. The opening
   quote is a backtick. Capture 1 is pushed onto the directory stack, and the line
   becomes `<b>Entering directory</b> <dir>`.
3. `RE_EXIT_DIR` matches any line containing `Leaving directory`. The line becomes
   `<b>Leaving directory</b> <top>`, and the stack is popped.

Every line is returned as `RecordReady`, possibly rewritten, for display in the output
browser.

### 6.6 kscope_config (`src/configfrontend.cpp`, `src/kscope_config`)

- Script location: installed as `$(kde_datadir)/kscope/kscope_config`
  (`src/Makefile.am:59-60` in the `v1.6.2` tag). It is found with
  `KStandardDirs::findResource("data", "kscope/kscope_config")`
  (`src/configfrontend.cpp:71`). If the script is not found, `run()` returns `false`.
- argv: `sh <script> [-co]`, run in shell mode (`setUseShell(true)`)
  (`src/configfrontend.cpp:68-80`). `-co` is passed when `bCscopeOptsOnly` is set. The
  script also accepts `-d` (debug, `src/kscope_config:68`), but KScope never passes it.
- Environment: `CSCOPE_PATH`, `CTAGS_PATH` and `DOT_PATH` are set
  (`src/configfrontend.cpp:83-85`), possibly to empty strings. The script treats an empty
  value as "search with `which`" (`src/kscope_config:80-83`, `:107-117`, `:142-145`).
  - From Preferences, "Guess" passes the three URLs currently in the dialogue
    (`src/preffrontend.cpp:124-125`).
  - From `CscopeVerifier`, it passes `Programs/CScope`, `""`, `""` and `-co`
    (`src/cscopefrontend.cpp:497`).
- Working directory: inherited.
- Stream parsed: stdout, one token per line (`m_delim = Newline`). stderr goes to the
  default `error()` signal and is not shown by either caller.

Expected stdout, one value per line, in this order (`src/kscope_config:85-165`):

| #   | Test (`ConfigFrontend` enum) | Value printed                                                                           | If `ERROR`, next test     |
| --- | ---------------------------- | --------------------------------------------------------------------------------------- | ------------------------- |
| 1   | `CscopePath`                 | cscope path, or `ERROR`                                                                 | `CtagsPath`               |
| 2   | `CscopeVersion`              | `<major>.<minor>` from `cscope -V`, or `ERROR`                                          | `CtagsPath`               |
| 3   | `CscopeVerbose`              | `Yes` if `cscope -h` mentions `-v`, else `No`                                           | (always `CscopeSlowPath`) |
| 4   | `CscopeSlowPath`             | `Yes` if `cscope -h` mentions `-D`, else `No`                                           | (always `CtagsPath`)      |
| 5   | `CtagsPath`                  | ctags path (tries `exctags`, `ctags-exuberant`, `exuberant-ctags`, `ctags`), or `ERROR` | `END`                     |
| 6   | `CtagsExub`                  | `Yes` if `ctags --help` mentions `--excmd=number`, else `ERROR`                         | `END`                     |
| 7   | `DotPath`                    | dot path, or `ERROR`                                                                    | `END`                     |
| 8   | `DotPlain`                   | `Yes` if `dot -Tplain` exits 0, else `ERROR`                                            | (always `END`)            |

The enum is at `src/configfrontend.h:52-53` and the transitions at
`src/configfrontend.cpp:104-170`. With `-co` the script exits after line 4
(`src/kscope_config:97-100`). Each line is emitted as `result(type, token)`, followed by
`test(nextType)`. Tokens after `END` are discarded.

How results are used:

- `PrefFrontend::slotAutoConfigResult` copies the path tokens into the URL fields, and
  clears a field on `ERROR` (`src/preffrontend.cpp:178-238`).
- `CscopeVerifier` checks for `Yes` exactly, and reports success once it has seen the
  `CscopeSlowPath` result (`src/cscopefrontend.cpp:500-516`).

Observed behaviour that differs from the intended contract. This was checked by running
the shipped script with `sh` on the build host.

- The script sets `DEBUG=0` (`src/kscope_config:58`) and tests `if [ $DEBUG ]`. `[ 0 ]`
  is true, so the `echo -n` debug prefixes are always printed in the cscope part. The
  actual cscope lines are:

  ```text
  Looking for cscope.../usr/bin/cscope
  Checking cscope version...15.9
  Cscope support for line mode verbose output...Yes
  Cscope support slow path definitions...No
  ```

  As a result, the `CscopePath` token is not a bare path, and the `CscopeVerbose` and
  `CscopeSlowPath` tokens never equal `Yes`. In practice, `VerboseOut` and `SlowPathDef`
  are never enabled through `CscopeVerifier`, and "Guess" puts the prefixed string into
  the cscope path field. A failure is reported as `...ERROR`, which does not equal
  `ERROR`.
- In the full run, the line `Looking for Ctags...` is also printed with `echo -n`, so the
  ctags path token gets the same prefix. The dot section's debug echoes are commented
  out.
- `grep "\-v"` makes some greps print a warning ("stray \ before -") on stderr.

## 7. Open questions

1. KConfig serialisation details come from KDE 3 kdelibs, not from KScope: the list
   separator and escaping, how `QColor`, `QFont` and int lists are written, key order,
   the `$`-expansion and `[$e]` markers, and how backslashes in `CtagsCommand` are
   escaped. A compatibility test needs real `cscope.proj` and `kscoperc` files produced
   by KDE 3.
   **Answered for `cscope.proj`** by KDE 3 fixtures and value rules
   ([project-scanning.md](../port/project-scanning.md#the-cscopeproj-contract)).
   **Answered for `kscoperc`** the same way
   ([configuration.md](../port/configuration.md#value-rules)).
2. The global config file name `kscoperc` and its directory are KDE conventions
   (`kapp->config()`); they are not named in the source. **Answered for the file:**
   KDE 3 uses `~/.kde/share/config/kscoperc` (`$KDEHOME`), the port
   `~/.config/kscoperc` ([configuration.md](../port/configuration.md#file-location-and-migration)).
   The groups written by `setAutoSaveSettings()` and `writeDockConfig(...,
   "Workspace")` are KDE-defined, and their keys are not listed here. **Answered for
   the port:** it neither reads nor removes them; it uses `[Qt6MainWindow]`,
   `Workspace/Qt6State` and the KF6 state file `kscopestaterc` instead
   ([main-window.md](../port/main-window.md#window-state)).
3. For temporary `cscope.out` projects, `ProjectBase::open()` never calls
   `initOptions()` (`src/projectbase.cpp:40-60`), and the constructor does not
   initialise `m_nArgs` (`src/projectbase.cpp:32-34`). `getArgs()` therefore returns an
   uninitialised value, so the cscope flags used for such projects are undefined.
   **Answered:** the port sets `m_nArgs = 0`
   ([project-scanning.md](../port/project-scanning.md#behaviour-changes)).
4. New projects store an empty `CtagsCommand=` (section 1). Whether KDE 3
   `readEntry("CtagsCommand", DEF_CTAGS_COMMAND)` returns the default or `""` for a key
   that is present but empty depends on KConfig's null-versus-empty handling. That
   decides whether the label and include regexes are active for new projects.
   **Answered:** KDE 3 reads an empty `CtagsCommand=` as `""`, so new projects pass no
   extra ctags arguments
   ([project-scanning.md](../port/project-scanning.md#the-cscopeproj-contract)).
5. `Encoder::decode` maps the hex digit `A` to 17 (`>` instead of `>=`), and `encode`
   mishandles bytes of 0x80 and above when `char` is signed. Should a Qt 6 port
   reproduce this bug when reading old files, or fix it (`>=`, unsigned)? Fixing it
   changes how existing 1.6.2 session files containing such bytes decode.
6. Saved call-tree files containing `kscope_line=0`, multi-call nodes (`0xxx`), or
   non-identifier function names (`<global>`, C++ `::`) cannot be parsed back (section
   5). Should the port's reader be more lenient than 1.6.2, and should its writer quote
   node IDs?
7. `kscope_config` always prints its debug prefixes (`DEBUG=0` with `[ $DEBUG ]`), which
   breaks the exact-match contract in `ConfigFrontend`, `PrefFrontend` and
   `CscopeVerifier`. It is not known whether distributions patched this. The intended
   contract is probably "bare value per line".
   **Answered:** the port's script prints bare values
   ([backends.md](../port/backends.md#behavior-changes)); the fixtures in `fixtures-2008/`
   keep the output of 1.6.2.
8. Which shell KDE 3 `KProcess::setUseShell(true)` uses when no shell is given
   (`/bin/sh` or `$SHELL`), and whether it quotes arguments when it joins them. This
   affects the make command line, the external editor command and the `sh <script>`
   invocation.
9. `Frontend::tokenize()` (`src/frontend.cpp:238-240`): when a token is cut off at the
   end of a chunk, it uses `fromLatin1(*ppBuf, *pBufSize)`, where `*ppBuf` is the token
   start but `*pBufSize` is still the size from the original position. This may read
   past the buffer when a partial token starts in the middle of a chunk. The intended
   length is probably the remaining byte count.
10. cscope output streams: KScope parses progress lines (`> Search ...`,
    `> Building symbol database ...`) and the `cscope: N lines` line from stdout. That
    cscope emits these on stdout and not on stderr under `-v`/`-L`/`-b` is cscope
    behaviour and is not checked here. Newer cscope versions may differ.
11. GNU make 4.3 and later prints ``Entering directory '<dir>'`` with a straight
    quote, not a backtick. `RE_ENTER_DIR` requires a backtick, so relative error paths
    from recursive makes would be resolved against the wrong directory. Should the port
    accept both?
12. Query file names are not sanitised apart from spaces (`/` and other characters are
    kept), and call-tree file names (`<func><n>` with a per-run counter) are not checked
    for collisions. A port may want to sanitise or make names unique, but must still read
    the names already listed in `Session/QueryFiles` and `Session/CallTreeFiles`.
13. dot `-Tplain` can quote node names. KScope compares raw tokens, which works only
    because its node names are plain identifiers. dot `-Tplain` y-coordinates have their
    origin at the bottom left, and KScope does not flip them (`src/dotfrontend.cpp:196`,
    `:265`). It is not checked here whether this causes a visible inversion, or whether
    the canvas transform makes up for it.
14. `View=` is written from `QButtonGroup::selectedId()`, which can be `-1` if no button
    is selected. On load, such a value is ignored. It is not checked here whether that
    case can happen.
