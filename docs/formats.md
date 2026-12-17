# File formats and tools

This page describes the files that KScope reads and writes, and the command lines and
output of the tools that it runs. Files written by KScope 1.6 have the same formats and
must stay readable.

"Project directory" means the directory with `cscope.proj`, which is not always the
directory with the sources.

## 1. `cscope.proj`: the project file

`cscope.proj` is a KConfig file. KScope opens the project *directory*. Opening fails if
`Version` is not 2 or if the key `Name` is missing.

`ProjectManager::repair()` makes such a file usable again. It saves the old file as
`cscope.proj.bak`, or as `cscope.proj.bak2` and so on if that exists.

`Version` is in the group without a name and therefore comes before the first `[group]`.

| Group            | Key               | Type                      | If missing | Meaning                                                          |
|------------------|-------------------|---------------------------|------------|------------------------------------------------------------------|
| (none)           | `Version`         | unsigned                  | Error      | Must be 2                                                        |
| `Project`        | `Name`            | string                    | Error      | Name of the project                                              |
| `Project`        | `RootPath`        | path                      | `/`        | Root of the sources; also the first directory for Make           |
| `Project`        | `FileTypes`       | list, separated by spaces | empty      | Patterns such as `*.c *.h`                                       |
| `Project`        | `Kernel`          | bool                      | `false`    | Pass `-k` to cscope                                              |
| `Project`        | `InvIndex`        | bool                      | `true`     | Pass `-q` to cscope                                              |
| `Project`        | `NoCompress`      | bool                      | `false`    | Pass `-c` to cscope                                              |
| `Project`        | `SlowPathDef`     | bool                      | `false`    | Pass `-D` to cscope, if it has this option                       |
| `Project`        | `AutoRebuildTime` | int                       | 0          | Seconds from saving a file to rebuilding the database; -1 is off |
| `Project`        | `TabWidth`        | unsigned                  | 0          | Tab width of the editor; 0 is the editor's own setting           |
| `Project`        | `CtagsCommand`    | string                    | see below  | Extra arguments of ctags                                         |
| `AutoCompletion` | `Enabled`         | bool                      | `false`    | Complete symbols automatically                                   |
| `AutoCompletion` | `MinChars`        | unsigned                  | 3          | Characters typed before a completion starts                      |
| `AutoCompletion` | `Delay`           | unsigned                  | 500        | Milliseconds before a completion starts                          |
| `AutoCompletion` | `MaxEntries`      | unsigned                  | 100        | Maximal number of entries                                        |
| `Session`        | `OpenFiles`       | list                      | empty      | Open files, as `path:line:column`                                |
| `Session`        | `LastOpenFile`    | path                      | empty      | The current file                                                 |
| `Session`        | `QueryFiles`      | list                      | empty      | Names of [saved query pages](#4-saved-query-pages)               |
| `Session`        | `CallTreeFiles`   | list                      | empty      | Names of [saved call trees](#5-saved-call-trees-and-call-graphs) |
| `Session`        | `Bookmarks`       | list                      | empty      | Bookmarks, as `path:line:column`                                 |
| `Session`        | `MakeCommand`     | string                    | `make`     | Last make command; written only if not empty                     |
| `Session`        | `MakeRoot`        | path                      | `RootPath` | Last make directory; written only if not empty                   |

- The table has the values used when a key is missing. The defaults of a *new* project are
  in `ProjectBase::getDefOptions()` and partly depend on the system profile: Fast gives
  `AutoRebuildTime=10` and `Enabled=true`, Slow gives `-1` and `false`. The dialogue for a
  new project replaces `RootPath` with the home directory.
- If `CtagsCommand` is missing, `DEF_CTAGS_COMMAND` in `src/projectbase.h` is used, which
  adds labels and include files to the tag list. A new project has an empty
  `CtagsCommand=`, which means no extra arguments.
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

KF6 KConfig reads and writes some values differently from KDE 3, which KScope 1.6 used.
`Kde3Config` (`src/kde3config.h`) therefore applies the rules of KDE 3 to the raw strings,
in `cscope.proj` and in `kscoperc`:

| Value in the file                     | Result                                                                                                                                                                                                |
|---------------------------------------|-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| Key present but empty                 | An empty value, not the default                                                                                                                                                                       |
| List `a,b`                            | Items are separated by `,`. Inside an item, `,` and `\` are escaped with `\`, which KConfig writes as `\\`                                                                                            |
| List `,a` / `q1,` / `c1,,c2`          | `["", a]` / `[q1]` / `[c1, "", c2]`                                                                                                                                                                   |
| Bool                                  | `true`, `on`, `yes` or a number other than 0 is true, anything else false. The words must be in lower case                                                                                            |
| Int                                   | `true`, `on` and `yes` give 1; other text gives the default                                                                                                                                           |
| Unsigned                              | A negative number or any text gives the default                                                                                                                                                       |
| Int list `150,650`                    | An item that is not a number gives 0                                                                                                                                                                  |
| `$HOME/x`                             | Not expanded                                                                                                                                                                                          |
| Colour `16,32,48` or `#102030`        | Written as `R,G,B`. A value without two commas gives the default, a number out of range an invalid colour                                                                                             |
| Font `Sans Serif,9,-1,5,75,0,0,0,0,0` | The ten fields of Qt 3: family, point size, pixel size, style hint, weight (50 normal, 75 bold), italic, underline, strike-out, fixed pitch, raw mode. Other values are read by `QFont::fromString()` |

Font weights are converted to the scale of Qt 3 when they are written. Groups and keys of
`cscope.proj` are sorted.

### Temporary projects

KScope can open a `cscope.out` file without a project. Its first line must start with
`cscope`, a number and more text. The directory of the file becomes the project directory
and the root of the sources; options have their defaults, and no option is passed to
cscope. No `cscope.proj` is read or written.

## 2. `cscope.files`: the file list

A text file in the project directory with one absolute path per line.

- A line that starts with `-` is an option of cscope and is skipped.
- `Project::storeFileList()` writes the whole file again when the user closes the Project
  Files dialogue. Option lines that were added by hand are lost.
- `Project::addFile()` appends the path of a new file.
- `Project::updateFileList()` removes and adds single entries. It keeps the option lines
  and all bytes of the other entries, also if they are not UTF-8.
- KScope does not quote or escape the paths that it writes.

cscope reads the file by itself, as it runs in the project directory. It resolves a
relative path against the project directory, and accepts a path in double quotes, which it
needs if the path has a space. `DirScanner::check()` accepts both forms when it looks for
missing files, and also tries a relative path in the source root, as KScope's lists do.

## 3. `kscoperc`: the global settings

The file is `~/.config/kscoperc`; [Configuration](configuration.md#file-location)
describes how the settings of KScope 1.6 are taken over. Values follow the
[value rules](#value-rules).

| Group           | Key                                         | Type     | Default             | Meaning                                                                                 |
|-----------------|---------------------------------------------|----------|---------------------|-----------------------------------------------------------------------------------------|
| `Programs`      | `CScope`, `CTags`, `Dot`                    | path     | empty               | The tools. Defaults in the preferences sets them to `/usr/bin/...`                      |
| `Geometry`      | `ShowTagList`                               | bool     | `true`              | Show the tag list beside the editor                                                     |
| `Geometry`      | `Editor`                                    | int list | `200,800`           | Widths of the tag list and the editor                                                   |
| `Projects`      | `Recent`                                    | list     | empty               | Recent project directories and `cscope.out` files, newest first                         |
| `Colors`        | see below                                   | colour   | see below           | Colours of lists and graphs                                                             |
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
| `Options`       | `EditorPopup`                               | enum     | 0                   | Context menu: 0 that of the editor, 1 only KScope's                                     |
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

Colours are black on white, except for graphs:

| Key                                            | Default   |
|------------------------------------------------|-----------|
| `FileListFore`, `TagListFore`, `QueryListFore` | black     |
| `FileListBack`, `TagListBack`, `QueryListBack` | white     |
| `GraphBack`                                    | `#c0c0c0` |
| `GraphNode`                                    | `#c0ff80` |
| `GraphText`                                    | black     |
| `GraphMultiCall`                               | `#ff8000` |

## 4. Saved query pages

When a project is closed, every locked query page is saved to a file in the project
directory and its name is added to `Session/QueryFiles`. The pages are loaded when the
project is opened. A name that starts with `History` belongs to a history page.

The files stay while the project is open. If KScope ends without closing the project, the
pages of the last time are therefore still there. When the project is closed, a loaded
page is saved under its old name, and the files of loaded pages that are no longer needed
are deleted. KScope deletes no other files, and replaces a file only after the new one was
written completely.

### File names

`SessionFile` (`src/sessionfile.h`) makes the names of new files, also for
[call trees](#5-saved-call-trees-and-call-graphs):

- The name starts with the caption of a query page, `History_` for a history page, or the
  name of the function of a call tree.
- Every character other than an ASCII letter, a digit, `_`, `-` and `.` becomes `_`, and
  so does a `.` at the start. At most 100 characters are used.
- The first free number follows, for example `Definition_of_main1`. A history page starts
  at its own number.

The name does not have to show the whole text, which is stored inside the file. KScope 1.6
kept other characters in the names; such files are loaded, too. A name with `/` in
`cscope.proj` is refused, and a name that is listed twice is loaded once.

### Contents

| Type | Query             | Caption                | Short caption |
|------|-------------------|------------------------|---------------|
| 0    | References        | `References to `       | `REF `        |
| 1    | Definition        | `Definition of `       | `DEF `        |
| 2    | Called functions  | `Functions called by ` | `<-- `        |
| 3    | Calling functions | `Functions calling `   | `-->`         |
| 4    | Text              | `Search for `          | `TXT `        |
| 6    | Pattern           | `EGrep Search for `    | `GRP `        |
| 7    | File name         | `Files named `         | `FIL `        |
| 8    | Including files   | `Files #including `    | `INC `        |

The types are those of cscope. A file has these lines:

1. `VERSION=2`. A file with another version is not loaded.
2. Only for query pages, three lines: the caption, the type and the searched text
3. Four lines per record: function, file, line number and text. The function of a history
   record is empty.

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

## 5. Saved call trees and call graphs

When a project is closed, each open call tree window is saved to a file in the project
directory and its name is added to `Session/CallTreeFiles`. The name is that of the
function and a number, for example `main1` (see [File names](#file-names)). A restored
window keeps its file, which is deleted when the user closes the window.

The file has a header, the tree of called functions, the tree of calling functions and the
graph, in this order:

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

- `VERSION` must be 5. `View` is the visible view: 0 graph, 1 called functions, 2 calling
  functions. Another value is ignored.
- A tree item is followed by its children in braces. Only functions that were opened in
  the tree have children.
- `kscope_text` is the text of the line in UTF-8, as two hexadecimal digits for each byte.
  Bytes that are not valid UTF-8 are read as Latin-1. KScope 1.6 wrote the characters `(`
  to `/` for the first digit of bytes from 80 (8 to F); they are still understood.
- A function name that is not a C identifier is in double quotes, such as `"<global>"` or
  `"Foo::bar"`. So are the keywords `graph`, `digraph`, `subgraph`, `node`, `edge`,
  `strict`, `calltree` and `callingtree`, in upper or lower case.
- In quotes, `\` stands before `"` and `\`. This applies to `kscope_file`, too. Before
  another character, `\` has no meaning and is kept.
- The node of several calls that are not shown has a name such as `"00a1"`: 0 and three
  hexadecimal digits. The line of its edges is 0.
- `kscope_zoom` has no exponent, which dot does not understand.
- The functions for texts and names are in `src/encoder.h`.
- KScope writes the nodes of the graph in the order of their names, each followed by the
  edges that leave it. The order has no meaning when a file is read.
- KScope reads only the attributes that start with `kscope_`. Colours, font and
  orientation come from the settings.

The grammar, from `src/dotparse.ypp`:

```text
file              : call_tree calling_tree graph
call_tree         : "calltree" '{' root_node '}'
calling_tree      : "callingtree" '{' root_node '}'
root_node         : func '{' child_list '}'
child_list        : /* empty */ | child_list child_node
child_node        : func attributes '{' child_list '}'
func              : NAME | STRING
graph             : ("graph" | "digraph") NAME '{' graph_desc_list '}'
graph_desc_list   : /* empty */ | graph_desc_list graph_desc_entry
graph_desc_entry  : "node" attributes ';'
                  | "graph" attributes ';'
                  | func attributes ';'
                  | func ("->" | "--") func attributes ';'
attributes        : /* empty */ | '[' attr_list ']'
attr_list         : /* empty */ | attr | attr ',' attr_list
attr              : NAME '=' (NAME | STRING | NUMBER)
```

`STRING` is in double quotes, and `NUMBER` can have a sign, a fraction and an exponent.
`NAME` is a C identifier. Earlier versions wrote all names without quotes, so these are
read as a `NAME`, too: names in `<` and `>`, names with `::`, and names of multi-call
nodes.

Known limits:

- A file of an earlier version cannot be read if it has a function named like a keyword,
  such as `node`, or another name without quotes, such as `operator+`.
- KScope 1.6 reads files of this version only if all functions have C identifiers as
  names. It shows wrong characters for source lines that are not ASCII.

Save As writes the `digraph` part alone, without the information about the calls. KScope
does not read such files.

## 6. External tools

KScope runs the tools with the [front-ends](front-ends.md). All output is decoded with the
encoding of the locale.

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
  [kscope_config](#65-kscope_config) finds that cscope has them.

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
  missing and the number is the line; KScope then shows `<global>`. A file path with a
  space is not read correctly.

Output of a rebuild: `Building cross-reference...`, then
`> Building symbol database <n> of <total>` for the progress, and
`Building inverted index...`. Text on standard error is shown to the user.

### 6.2 ctags

```text
ctags --excmd=n -u -f - <extra arguments> <file>
```

The extra arguments are the `CtagsCommand` of the project, split by the quoting rules of
the shell. Each line of the output is a tag:

```text
<name>\t<file>\t<line>;"\t<kind>[\t<extension fields...>]
```

KScope uses the name, the line and the first letter of the kind. Lines that start with
`ctags:` are skipped.

| Kind | Shown as | Kind | Shown as   |
|------|----------|------|------------|
| `f`  | Function | `g`  | Enum       |
| `v`  | Variable | `e`  | Enumerator |
| `s`  | Struct   | `t`  | Typedef    |
| `d`  | Macro    | `l`  | Label      |
| `m`  | Member   | `i`  | Include    |

Other letters are shown as Unknown. `l` and `i` come from `DEF_CTAGS_COMMAND`. The name of
the program must contain `ctags`.

### 6.3 dot

```text
dot -Tplain <temporary file>
```

The input is an undirected graph with the attributes shown in
[section 5](#5-saved-call-trees-and-call-graphs), and quotes names in the same way. dot
also quotes names in its output. It breaks a name of more than 128 characters into lines,
with `\` at the end of each. KScope reads these lines of the output:

| Line                                                 | Used fields                                         |
|------------------------------------------------------|-----------------------------------------------------|
| `graph <scale> <width> <height>`                     | Width and height                                    |
| `node <name> <x> <y> <width> <height> ...`           | Name, centre and size                               |
| `edge <tail> <head> <n> <x1> <y1> ... <xn> <yn> ...` | Caller, called function and the points of the curve |
| `stop`                                               | End                                                 |

Dimensions are in inches and are multiplied by the resolution of the screen; 5 pixels are
added as a margin. The program must be named `dot`.

### 6.4 make

```text
/bin/sh -c "<command> 2>&1"
```

The working directory is the one chosen in the Make dialogue. KScope looks for these texts
in each line:

| Text                                                           | Effect                                                                        |
|----------------------------------------------------------------|-------------------------------------------------------------------------------|
| `<file>:<line>[:<column>]: <message>`                          | An error or warning; shown as a link and in the list of errors                |
| ``Entering directory `<dir>'`` or `Entering directory '<dir>'` | Relative file names are now in this directory. make 4 uses the straight quote |
| `Leaving directory`                                            | Back to the directory before                                                  |

A file or directory name can only contain letters, digits, `_`, `.`, `-` and `/`.

All other text is shown as it was printed, with its indentation. Empty lines are left out.

### 6.5 `kscope_config`

The script finds the tools and their options. It is installed in `share/kscope/` and
looked up in the [data directories](front-ends.md#data-files).

```text
sh <path>/kscope_config [-co]
```

The variables `CSCOPE_PATH`, `CTAGS_PATH` and `DOT_PATH` name the tools; if one is empty,
the script searches for it. With `-co`, only cscope is checked. The script prints one
value per line:

| Line | Value                               | After `ERROR`         |
|------|-------------------------------------|-----------------------|
| 1    | Path of cscope                      | Continues with line 5 |
| 2    | Version of cscope                   | Continues with line 5 |
| 3    | `Yes` if cscope has `-v`, else `No` |                       |
| 4    | `Yes` if cscope has `-D`, else `No` |                       |
| 5    | Path of ctags                       | Ends                  |
| 6    | `Yes` if ctags has `--excmd=number` | Ends                  |
| 7    | Path of dot                         | Ends                  |
| 8    | `Yes` if dot has `-Tplain`          | Ends                  |

## See also

- [Tool front-ends](front-ends.md): how the tools are run and parsed
- [Projects and scanning](project.md): the project classes
- [Configuration](configuration.md): settings in the program
