# File formats and tools

This page describes the files that KScope2 reads and writes, and the command lines and
output of the tools that it runs. The project files and settings of KScope 1.6 have the
same formats and must stay readable. Its [saved query pages](#4-saved-query-pages) and
[call trees](#5-saved-call-trees-and-call-graphs) have another format and are not loaded.

"Project directory" means the directory with `cscope.proj`, which is not always the
directory with the sources.

## 1. `cscope.proj`: the project file

`cscope.proj` is a KConfig file. KScope2 opens the project *directory*. Opening fails if
`Version` is not 2 or if the key `Name` is missing.

`ProjectManager::repair()` makes such a file usable again. It saves the old file as
`cscope.proj.bak`, or as `cscope.proj.bak2` and so on if that exists.

`Version` is in the group without a name and therefore comes before the first `[group]`.

| Group            | Key               | Type                      | If missing | Meaning                                                                                 |
|------------------|-------------------|---------------------------|------------|-----------------------------------------------------------------------------------------|
| (none)           | `Version`         | unsigned                  | Error      | Must be 2                                                                               |
| `Project`        | `Name`            | string                    | Error      | Name of the project                                                                     |
| `Project`        | `RootPath`        | path                      | `/`        | Root of the sources; also the first directory for Make                                  |
| `Project`        | `FileTypes`       | list, separated by spaces | empty      | Patterns such as `*.c *.h`                                                              |
| `Project`        | `Kernel`          | bool                      | `false`    | Pass `-k` to cscope                                                                     |
| `Project`        | `InvIndex`        | bool                      | `true`     | Pass `-q` to cscope                                                                     |
| `Project`        | `NoCompress`      | bool                      | `false`    | Pass `-c` to cscope                                                                     |
| `Project`        | `SlowPathDef`     | bool                      | `false`    | Pass `-D` to cscope, if it has this option                                              |
| `Project`        | `AutoRebuildTime` | int                       | 0          | Seconds from saving a file to rebuilding the database; -1 is off                        |
| `Project`        | `TabWidth`        | unsigned                  | 0          | Tab width of the editor; 0 is the editor's own setting                                  |
| `Project`        | `CtagsCommand`    | string                    | see below  | Extra arguments of ctags                                                                |
| `AutoCompletion` | `Enabled`         | bool                      | `false`    | Complete symbols automatically                                                          |
| `AutoCompletion` | `MinChars`        | unsigned                  | 3          | Characters typed before a completion starts                                             |
| `AutoCompletion` | `Delay`           | unsigned                  | 500        | Milliseconds before a completion starts                                                 |
| `AutoCompletion` | `MaxEntries`      | unsigned                  | 100        | Maximal number of entries                                                               |
| `Session`        | `OpenFiles`       | list                      | empty      | Open files, as `path:line:column`                                                       |
| `Session`        | `LastOpenFile`    | path                      | empty      | The current file                                                                        |
| `Session`        | `QueryFiles`      | list                      | empty      | Names of [saved query pages](#4-saved-query-pages)                                      |
| `Session`        | `CallTreeFiles`   | list                      | empty      | Names of [saved call trees](#5-saved-call-trees-and-call-graphs)                        |
| `Session`        | `ClassTreeFiles`  | list                      | empty      | Names of [saved class hierarchies](#saved-class-hierarchies); written only if not empty |
| `Session`        | `Bookmarks`       | list                      | empty      | Bookmarks, as `path:line:column`                                                        |
| `Session`        | `MakeCommand`     | string                    | `make`     | Last make command; written only if not empty                                            |
| `Session`        | `MakeRoot`        | path                      | `RootPath` | Last make directory; written only if not empty                                          |

- The table has the values used when a key is missing. The defaults of a *new* project are
  in `ProjectBase::getDefOptions()` and partly depend on the system profile: Fast gives
  `AutoRebuildTime=10` and `Enabled=true`, Slow gives `-1` and `false`. The dialogue for a
  new project replaces `RootPath` with the home directory.
- If `CtagsCommand` is missing, `DEF_CTAGS_COMMAND` in `src/project/projectbase.h` is
  used, which adds labels and include files to the tag list. A new project has an empty
  `CtagsCommand=`, which means no extra arguments.
- The default of KScope 1.6 (`OLD_DEF_CTAGS_COMMAND`) gave labels the kind letter `l`,
  which Universal Ctags rejects because it is the letter of local variables in C. A
  project that stores exactly this command reads it as `DEF_CTAGS_COMMAND`, which uses
  `b`; other commands are kept.
- Lines and columns in `OpenFiles` start at 1. The line of a bookmark starts at 0 and its
  column is always 0.
- A path that contains `:` is not restored correctly.
- The session is stored when the project is closed. The history of searched symbols is not
  stored.

Example of a new project:

```ini
Version=2

[AutoCompletion]
Delay=500
Enabled=true
MaxEntries=100
MinChars=3

[Project]
AutoRebuildTime=10
CtagsCommand=
FileTypes=*.c *.h
InvIndex=true
Kernel=false
Name=myproj
NoCompress=false
RootPath=/home/user/src/myproj
SlowPathDef=false
TabWidth=0
```

### Value rules

`cscope.proj` and `kscope2rc` are read and written with the typed functions of KF6
KConfig, which also understand the files of KScope 1.6. These are the results, also for
values that only an editor can write:

| Value in the file                     | Result                                                                                                                                                 |
|---------------------------------------|--------------------------------------------------------------------------------------------------------------------------------------------------------|
| String or list, key present but empty | An empty value, not the default                                                                                                                        |
| List `a,b`                            | Items are separated by `,`. Inside an item, `,` and `\` are escaped with `\`, which KConfig writes as `\\`                                             |
| Bool                                  | `false`, `no`, `off` and `0` are false, in upper or lower case. Anything else is true, also an empty value                                             |
| Int, unsigned                         | Text gives the default, and so does a negative number for an unsigned value                                                                            |
| Int list `150,650`                    | An item that is not a number gives 0                                                                                                                   |
| `$HOME/x`                             | Not expanded                                                                                                                                           |
| Font `Sans Serif,9,-1,5,75,0,0,0,0,0` | The form of `QFont::toString()`. Files of KScope 1.6 have the ten fields of Qt 3, with other numbers for the weight (75 is bold), which Qt understands |

KScope2 adds these rules:

- `FileTypes` is not a KConfig list: its items are separated by spaces. It is read as a
  string and split; empty parts are dropped.
- Empty entries are dropped from the lists of the session (`,/a.c:1:2`, `q1,`) and from
  `Recent`.
- A damaged font has no check of its own: Qt uses what it understands, or the font of the
  application.

Groups and keys of `cscope.proj` are sorted.

### Temporary projects

KScope2 can open a `cscope.out` file without a project. Its first line must start with
`cscope`, a number and more text. The directory of the file becomes the project directory
and the root of the sources; options have their defaults, and no option is passed to
cscope. No `cscope.proj` is read or written.

## 2. `cscope.files`: the file list

A text file in the project directory with one absolute path per line. It is the input of
cscope, and of ctags for the [class data](#63-ctags-for-the-class-data).

- A line that starts with `-` is an option of cscope and is skipped.
- `Project::storeFileList()` writes the whole file again when the user closes the Project
  Files dialogue. Option lines that were added by hand are lost.
- `Project::addFile()` appends the path of a new file.
- `Project::updateFileList()` removes and adds single entries. It keeps the option lines
  and all bytes of the other entries, also if they are not UTF-8.
- KScope2 does not quote or escape the paths that it writes.

cscope reads the file by itself, as it runs in the project directory. It resolves a
relative path against the project directory, and accepts a path in double quotes, which it
needs if the path has a space. `DirScanner::check()` accepts both forms when it looks for
missing files, and also tries a relative path in the source root, as KScope2's lists do.

## 3. `kscope2rc`: the global settings

The file is `~/.config/kscope2rc`; [Configuration](configuration.md#file-location)
describes how earlier settings are taken over, also those of KScope 1.6. Values follow the
[value rules](#value-rules).

| Group           | Key                                         | Type     | Default             | Meaning                                                                                 |
|-----------------|---------------------------------------------|----------|---------------------|-----------------------------------------------------------------------------------------|
| `Programs`      | `CScope`, `CTags`, `Dot`                    | path     | empty               | The tools. Defaults in the preferences sets them to `/usr/bin/...`                      |
| `Geometry`      | `ShowTagList`                               | bool     | `true`              | Show the tag list beside the editor                                                     |
| `Geometry`      | `Editor`                                    | int list | `200,800`           | Widths of the tag list and the editor                                                   |
| `Geometry`      | `ShowMarkdownPreview`                       | bool     | `false`             | Show the preview beside the text of Markdown files                                      |
| `Geometry`      | `MarkdownPreview`                           | int list | empty               | Widths of the text and the preview; empty for equal widths                              |
| `Projects`      | `Recent`                                    | list     | empty               | Recent project directories and `cscope.out` files, newest first                         |
| `Colors`        |                                             |          |                     | Colours of KScope 1.6; not used and kept as they are                                    |
| `Fonts`         | `FileList`, `TagList`, `QueryList`, `Graph` | font     | System font         | Written only if a font was changed                                                      |
| `Options`       | `CtagSortOrder`                             | enum     | 0                   | Sorting of the tag list: 0 and 1 by name, 2 and 3 by line, 4 and 5 by type, up and down |
| `Options`       | `ReadOnlyMode`                              | bool     | `false`             | Open files read-only                                                                    |
| `Options`       | `LoadLastProj`                              | bool     | `true`              | Open the last project at start-up                                                       |
| `Options`       | `AutoTagHl`                                 | bool     | `true`              | Highlight the tag at the cursor                                                         |
| `Options`       | `BriefQueryCaptions`                        | bool     | `false`             | Short captions of query pages                                                           |
| `Options`       | `WarnModifiedOnDisk`                        | bool     | `true`              | Warn if an open file changes on disk                                                    |
| `Options`       | `AutoSortFiles`                             | bool     | `true`              | Sort the file list                                                                      |
| `Options`       | `ExternalEditor`                            | string   | `kate --line %L %F` | Command; `%F` is the file, `%L` the line                                                |
| `Options`       | `SystemProfile`                             | enum     | 0                   | 0 fast, 1 slow                                                                          |
| `Options`       | `EditorPopup`                               | enum     | 0                   | Context menu: 0 that of the editor, 1 only KScope2's                                    |
| `Options`       | `GraphOrientation`                          | string   | `TB`                | `TB`, `LR`, `BT` or `RL`                                                                |
| `Options`       | `GraphMaxNodeDegree`                        | int      | 10                  | Maximal number of calls per graph node                                                  |
| `Options`       | `DefGraphView`                              | int      | 0                   | 0 graph, 1 called functions, 2 calling functions                                        |
| `Options`       | `ToolBarStyle`                              | enum     | 0                   | Toolbar buttons: 0 as the desktop, 1 icons only, 2 icons and text                       |
| `Options`       | `TreeDirsFirst`                             | bool     | true                | List directories before files in the file tree                                          |
| `Options`       | `TreeShowHidden`                            | bool     | false               | Show hidden files in the file tree                                                      |
| `Options`       | `ImageViewer`                               | string   | empty               | Program that opens images: a path or a name, not a command line                         |
| `General`       | `FirstTime`                                 | bool     | `true`              | The next start is the first one                                                         |
| `General`       | `ShowWelcomeDlg`                            | bool     | `true`              | Show the Welcome message                                                                |
| `Workspace`     | `Qt6State`                                  | base64   | empty               | Layout of the docks                                                                     |
| `Qt6MainWindow` |                                             |          |                     | Written by KDE Frameworks: toolbar, menu bar, status bar                                |

KTextEditor keeps its settings in the same file, in groups that start with `KTextEditor`.
The [colours of all windows](main-window.md#colour-theme) come from the theme in
`KTextEditor Renderer`. KScope2 only reads the key `Auto Color Theme Selection` of it.

## 4. Saved query pages

When a project is closed, every locked query page is saved to a file in the project
directory and its name is added to `Session/QueryFiles`. The pages are loaded when the
project is opened. A name that starts with `History` belongs to a history page.

The files stay while the project is open. If KScope2 ends without closing the project, the
pages of the last time are therefore still there. When the project is closed, a loaded
page is saved under its old name, and the files of loaded pages that are no longer needed
are deleted. KScope2 deletes other files only if the user asks for it
([Files that cannot be loaded](#files-that-cannot-be-loaded)), and replaces a file only
after the new one was written completely.

### File names

`SessionFile` (`src/frontends/sessionfile.h`) makes the names of new files, also for
[call trees and class hierarchies](#5-saved-call-trees-and-call-graphs):

- The name starts with the caption of a query page, `History_` for a history page, or the
  name of the function or class of a call tree or class hierarchy. It uses the English
  captions in every language: a name that starts with `History` would be loaded as a
  history page.
- Every character other than an ASCII letter, a digit, `_`, `-` and `.` becomes `_`, and
  so does a `.` at the start. At most 100 characters are used.
- The first free number follows, for example `Definition_of_main1`. A history page starts
  at its own number.

The name does not have to show the whole text, which is stored inside the file. A name
with `/` in `cscope.proj` is refused, and a name that is listed twice is loaded once.

### Common rules

Saved query pages, call trees and class hierarchies are JSON files in UTF-8, read and
written by `SessionFile::read()` and `write()`. Each file is one object:

- `format` is `kscope-query`, `kscope-history`, `kscope-calltree` or `kscope-classtree`,
  and `version` is 1. A file with other values is not loaded.
- Empty values are left out, and a key that is missing reads as an empty value. Unknown
  keys are ignored.
- A record has the keys `function`, `file`, `line` (a number) and `text`. The item "No
  results" of a query has only `function`.

### Files that cannot be loaded

Files that exist but cannot be loaded, because they are damaged, were written by an older
version or cannot be read, stay in the project directory unless the user deletes them.
When the project is opened, one dialogue gives their names and can delete them. The next
session does not list them, so the dialogue appears once. A file that is missing gives no
message, and neither does a file that is in several of the lists (pages, call trees, class
hierarchies) if it could be loaded from one of them.

`SessionFile::deleteState()` decides which files can be deleted:

| File                                              | Can be deleted            |
|---------------------------------------------------|---------------------------|
| Damaged, of another version, also if read-only    | Yes                       |
| Not readable, or in a directory that is read-only | No, "permissions problem" |
| Name starts with `cscope.` (files of the project) | No, "used by the project" |

`SessionFile::remove()` checks this again. The files are deleted for good.

### Contents

| Type | Query               | Caption                | Short caption |
|------|---------------------|------------------------|---------------|
| 0    | References          | `References to `       | `REF `        |
| 1    | Definition          | `Definition of `       | `DEF `        |
| 2    | Called functions    | `Functions called by ` | `<-- `        |
| 3    | Calling functions   | `Functions calling `   | `-->`         |
| 4    | Text                | `Search for `          | `TXT `        |
| 6    | Pattern             | `EGrep Search for `    | `GRP `        |
| 7    | File name           | `Files named `         | `FIL `        |
| 8    | Including files     | `Files #including `    | `INC `        |
| 20   | Members of a class  | `Members of `          | `MEM `        |
| 21   | Class of a member   | `Class of `            | `CLS `        |
| 22   | Parents of a class  | `Parents of `          | `PAR `        |
| 23   | Children of a class | `Children of `         | `CHD `        |

The types up to 8 are those of cscope. Types 20 to 23 are queries of the [class
data](front-ends.md#class-data); their captions are translated. An older version cannot
load pages with these types, and reports them. Example of a query page, formatted for
reading:

```json
{
  "format": "kscope-query",
  "version": 1,
  "type": 1,
  "text": "main",
  "caseSensitive": true,
  "records": [
    {"function": "main", "file": "/src/main.c", "line": 42, "text": "int main()"}
  ]
}
```

- `type` must be one of the table, and `text`, the searched text, must not be empty.
  Otherwise the page is not loaded. The caption is made from both.
- `caseSensitive` is `true` if it is missing. Refresh runs the query with it again.
- The records are in the order of the list. A restored query page is sorted by function.

A history page has only records, which have no function. The newest one is the first, and
the page keeps their order:

```json
{
  "format": "kscope-history",
  "version": 1,
  "records": [{"file": "/src/main.c", "line": 42, "text": "init();"}]
}
```

## 5. Saved call trees and call graphs

When a project is closed, each open call tree window is saved to a file in the project
directory and its name is added to `Session/CallTreeFiles`. The name is that of the
function and a number, for example `main1` (see [File names](#file-names)). A restored
window keeps its file, which is deleted when the user closes the window.

The file follows the [common rules](#common-rules). It has the tree of called functions,
the tree of calling functions and the graph:

```json
{
  "format": "kscope-calltree",
  "version": 1,
  "view": 0,
  "called": [
    {"level": 0, "function": "main", "queried": true},
    {"level": 1, "function": "init", "file": "/src/main.c", "line": 12,
     "text": "\tinit();", "queried": false}
  ],
  "calling": [{"level": 0, "function": "main", "queried": false}],
  "graph": {
    "zoom": 1,
    "nodes": ["init", "main"],
    "calls": [
      {"caller": "main", "callee": "init", "file": "/src/main.c", "line": 12,
       "text": "\tinit();"}
    ]
  }
}
```

- `view` is the visible view: 0 graph, 1 called functions, 2 calling functions. Another
  value is ignored.
- A tree is a flat list, in which every item follows its parent. The first item is the
  root and the only one with `level` 0. The level of another item is at most one more than
  that of the item before; otherwise the file is not loaded. An empty list is a tree
  without a root. The list is flat because the JSON parser of Qt limits the depth of
  nested values.
- `queried` is `true` if the calls of the item are known. An item without children is
  then shown without an expand marker. Other items are queried when they are opened.
- `zoom` is 1 if it is not a positive number.
- KScope2 writes nodes and calls in the order of their names. The order has no meaning
  when a file is read.
- The node of several calls that are not shown has a name such as `00a1`: 0 and three
  hexadecimal digits. Its calls have neither file, line nor text.
- Colours come from the theme of the editor, font and orientation from the settings.

Save As writes the graph for [dot](#64-dot), without the information about the calls.
KScope2 does not read such files.

### Saved class hierarchies

Open windows with class hierarchies are saved in the same way, with their names in
`Session/ClassTreeFiles`:

```json
{
  "format": "kscope-classtree",
  "version": 1,
  "view": 0,
  "caseSensitive": true,
  "children": [
    {"level": 0, "function": "zoo::Dog", "queried": true},
    {"level": 1, "function": "zoo::Puppy", "file": "/src/zoo.h", "line": 80,
     "text": "class Puppy : public Dog", "queried": false}
  ],
  "parents": [{"level": 0, "function": "zoo::Dog", "queried": false}]
}
```

- `view` is the visible view: 0 children, 1 parents. Another value is read as 0.
- `caseSensitive` tells whether the case of the root matters. It is `true` if it is
  missing.
- Both trees follow the rules of call trees; `function` is the name of the class. Neither
  may be empty.

## 6. External tools

KScope2 runs the tools with the [front-ends](front-ends.md). All output is decoded with
the encoding of the locale.

### 6.1 cscope

```text
Query:   cscope -L<type> <text> -d [-C] [-v] [-k] [-q] [-c] [-D]
Rebuild: cscope -b [-v] [-k] [-q] [-c] [-D]
```

- The working directory is the project directory, where cscope finds `cscope.files` and
  its database.
- `<type>` is a number from the table in [section 4](#4-saved-query-pages). `-C` ignores
  the case.
- `-k`, `-q`, `-c` and `-D` come from the project options. `-v` and `-D` are only used if
  [the check of cscope](#66-checks-of-the-tools) finds that cscope has them.

Output of a query with `-v`:

```text
> Search 1 of 12
cscope: 2 lines
/path/to/file.c main 42 int main(int argc, char** argv)
/path/to/other.c <global> 7 extern int main(int, char**);
```

- The progress lines are `Search`, `Possible references retrieved` or `Symbols matched`,
  each with `<n> of <total>`. They and the line with the number of results are only
  printed with `-v`.
- The call graph gives a maximal number of records. If cscope reports more, the query is
  aborted.
- A record is `file function line text`. If the second word is a number, the function is
  missing and the number is the line; KScope2 then shows `<global>`. A file path with a
  space is not read correctly.

Output of a rebuild: `Building cross-reference...`, then
`> Building symbol database <n> of <total>` for the progress, and
`Building inverted index...`. Text on standard error is shown to the user.

For each file that cscope cannot open, it writes this line to standard error, in every
build:

```text
cscope: cannot find file <path>
```

- The message is the same for a file that does not exist and one that cannot be read.
- The path can differ from the entry in `cscope.files`, as cscope cleans it:
  `sub/../dot.c` becomes `dot.c`, and `./here.c` becomes `here.c`. A path that starts with
  `../` stays relative to the project directory.
- A path with a space that is not in double quotes is split at the space, and each part is
  reported as a file of its own.

### 6.2 ctags

```text
ctags --excmd=n -u -f - <extra arguments> <file>
```

The extra arguments are the `CtagsCommand` of the project, split by the quoting rules of
the shell. Each line of the output is a tag:

```text
<name>\t<file>\t<line>;"\t<kind>[\t<extension fields...>]
```

KScope2 uses the name, the line and the first letter of the kind. Lines that start with
`ctags:` are skipped.

| Kind | Shown as  | Kind     | Shown as   |
|------|-----------|----------|------------|
| `f`  | Function  | `g`      | Enum       |
| `v`  | Variable  | `e`      | Enumerator |
| `s`  | Struct    | `t`      | Typedef    |
| `c`  | Class     | `u`      | Union      |
| `n`  | Namespace | `b`, `l` | Label      |
| `d`  | Macro     | `i`      | Include    |
| `m`  | Member    |          |            |

Other letters are shown as Unknown. `b` and `i` come from `DEF_CTAGS_COMMAND`, `l` from the
label regex of KScope 1.6 with Exuberant Ctags. The letters are the same for all languages,
so a kind of another language with one of these letters gets its name. The name of the
program must contain `ctags`.

### 6.3 ctags for the class data

```text
ctags --quiet=yes --options=NONE <language arguments> --sort=no --output-format=u-ctags
      --excmd=pattern --pattern-length-limit=250 --fields=+KnSsiaelzZ --kinds-C++=+p
      -L - -f cscope.tags.new
```

- It needs Universal Ctags and runs in the project directory. The entries of
  `cscope.files` go to standard input, without the options of cscope and without quotes.
- The language arguments are those arguments of `CtagsCommand` that start with
  `--langmap=`, `--map-`, `--langdef=` or `--exclude=`.
- `--options=NONE` ignores the settings of the user. `--quiet=yes` comes first, as ctags
  would otherwise print a notice about it.
- The length of the patterns is limited, because ctags repeats the whole line for each
  tag: one line of generated JavaScript with 3,000 classes gave 581 MB without the limit.

The result is renamed to `cscope.tags` in the project directory. It is not needed to open
the project, and can be deleted: a rebuild of the database creates it again. Each line is
a tag, without order:

```text
<name>\t<file>\t/<pattern>/;"\tkind:<kind>\tline:<n>\tlanguage:<language>[\t<field>:<value>...]
```

| Field      | Meaning                                                                |
|------------|------------------------------------------------------------------------|
| `scope`    | Kind and full name of the class around it: `scope:class:zoo::Dog`      |
| `inherits` | Parents as written in the source, separated by commas                  |
| `mixin`    | Modules in a Ruby class: `mixin:include:M`                             |
| `typeref`  | Type of the tag; used for typedefs and unnamed types                   |
| `access`   | Present for members in the class itself, missing for functions outside |

- Fields can come in any order, and unknown ones are ignored. A damaged line is skipped
  and counted in the log.
- Backslashes in names and fields are doubled. In a pattern, `/`, `\` and a `$` at the end
  have a backslash before them. The text in the results comes from the pattern.
- Signals and slots of Qt come twice, as `C++` and as `QtMoc`. Equal records are shown
  once.
- Unnamed types have made-up names that start with `__anon`.

### 6.4 dot

```text
dot -Tplain <temporary file>
```

The input is an undirected graph:

```text
graph G {
	graph [rankdir=TB];
	node [shape=box, height="0.01", style=filled, fillcolor="#c0ff80", fontcolor="#000000", fontname="Sans", fontsize=10];
	init;
	main;
	main--init;
}
```

- A function name that is not a C identifier is in double quotes, such as `"<global>"` or
  `"Foo::bar"`. So are the keywords `graph`, `digraph`, `subgraph`, `node`, `edge` and
  `strict`, in upper or lower case. The functions for this are in
  `src/frontends/encoder.h`.
- In quotes, `\` stands before `"` and `\`. Before another character, `\` has no meaning.
- Save As writes a directed graph: `digraph` and `->` instead of `graph` and `--`.

dot also quotes names in its output. It breaks a name of more than 128 characters into
lines, with `\` at the end of each. KScope2 reads these lines of the output:

| Line                                                 | Used fields                                         |
|------------------------------------------------------|-----------------------------------------------------|
| `graph <scale> <width> <height>`                     | Width and height                                    |
| `node <name> <x> <y> <width> <height> ...`           | Name, centre and size                               |
| `edge <tail> <head> <n> <x1> <y1> ... <xn> <yn> ...` | Caller, called function and the points of the curve |
| `stop`                                               | End                                                 |

Dimensions are in inches and are multiplied by the resolution of the screen; 5 pixels are
added as a margin. The program must be named `dot`.

### 6.5 make

```text
/bin/sh -c "<command> 2>&1"
```

The working directory is the one chosen in the Make dialogue. KScope2 looks for these
texts in each line:

| Text                                                           | Effect                                                                        |
|----------------------------------------------------------------|-------------------------------------------------------------------------------|
| `<file>:<line>[:<column>]: <message>`                          | An error or warning; shown as a link and in the list of errors                |
| ``Entering directory `<dir>'`` or `Entering directory '<dir>'` | Relative file names are now in this directory. make 4 uses the straight quote |
| `Leaving directory`                                            | Back to the directory before                                                  |

A file or directory name can only contain letters, digits, `_`, `.`, `-` and `/`.

All other text is shown as it was printed, with its indentation. Empty lines are left out.

### 6.6 Checks of the tools

KScope2 checks each tool at start-up and when the preferences are applied
([BaseTool](front-ends.md#checks-of-the-tools)). Each program runs without a shell, in the
current directory, and must end within 2 seconds.

| Tool   | Command line                                    | Passes if                                                       |
|--------|-------------------------------------------------|-----------------------------------------------------------------|
| cscope | `cscope -V`                                     | The output has `version N.M` (`15.9`, `15.10`)                  |
| cscope | `cscope -h`                                     | Always; a line starting with `-v` or `-D` enables that option   |
| ctags  | `ctags --help`                                  | The output has `--excmd=number`                                 |
| dot    | `dot -Tplain`, input `digraph G {Hello->World}` | The exit code is 0 and a line of the output starts with `graph` |

- Standard output and standard error are read together. cscope 15.9 prints its version
  and help on standard error, and ends `-h` with the exit code 1.
- The output of `ctags --help` also tells whether it is Universal Ctags, which the class
  data needs. This is no condition of the check.
- Of the exit codes, only that of dot is checked. Warnings of dot may come before the
  graph, so the line `graph` need not be the first one.
- `tests/tooldata/capture-fixtures.sh` records the output of these commands in
  `tests/tooldata/fixtures/probe/`.

## See also

- [Tool front-ends](front-ends.md): how the tools are run and parsed
- [Projects and scanning](project.md): the project classes
- [Configuration](configuration.md): settings in the program
