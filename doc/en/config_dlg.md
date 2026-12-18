# The Configuration Dialogue

The configuration dialogue is the main tool for setting parameters required by KScope, or adjusting the user's preferences. The dialogue is displayed the first time KScope is run, and can be invoked later by using the **Settings → Configure KScope...** menu command.

The dialogue is composed of several pages, each of which handles a different set of parameters.

## The Programmes Page

KScope serves as a front-end to several console-based programmes: Cscope, Ctags and Dot
(which is part of the Graphviz suite). KScope runs these programmes directly, without a
shell. Enter the full path of each programme, or leave a field empty to let KScope look
for the programme in the directories of your `PATH`.

KScope checks each programme before it uses it:

| Programme | Names looked for                                         | Check                                                                               |
|-----------|----------------------------------------------------------|-------------------------------------------------------------------------------------|
| Cscope    | `cscope`                                                 | `cscope -V` prints a version; `cscope -h` tells whether `-v` and `-D` are supported |
| Ctags     | `exctags`, `ctags-exuberant`, `exuberant-ctags`, `ctags` | `ctags --help` lists `--excmd=number` (Exuberant or Universal Ctags)                |
| Dot       | `dot`                                                    | `dot -Tplain` lays out a small graph                                                |

If Cscope supports `-v`, KScope uses it to show the progress of long operations, such as
building the cross-reference database or running a long query. It was added in Cscope
15.5; a newer Cscope is recommended.

The paths are completed while you type them, as described in
[Completing Paths](projects.md#completing-paths). Only paths are offered, not the names of
programmes that the shell would find.

![The Programmes page](pref_progs.png)

- **Cscope Path**

  The full path of the Cscope executable.

- **Ctags Path**

  The full path of the Ctags executable.

- **Dot Path**

  The full path of the Dot executable.

- **Guess**

  Checks the three programmes: the path in each field first, then the names in the table
  above, in your `PATH`. A programme that passes the check replaces the text of its field.
  The text area below shows each step of the checks.

**OK** and **Apply** check the three programmes with the paths as you typed them. A path
that fails stays in its field, even if a working programme is in your `PATH`; Guess takes
that one. An empty field is looked up by the names above, and the programme found goes
into it. If a programme fails, nothing is applied and the dialogue stays open on this
page: the text area shows the error in red, and the label of the field shows a red cross.
Its tooltip says "Not found" or "Could not be verified". The cross and the error go away
when you edit the field. **Cancel** changes nothing, also after Guess.

When KScope starts, it checks the programmes with the saved paths. A saved path is used as
it is; an empty field is looked up by the names above. If a programme fails, this page
opens with the failed programmes marked. If you close it with **Cancel**, KScope works
without the features of those programmes: without Cscope there are no queries and no
database, without Ctags no tag lists, and without Dot no call graphs. An action that needs
such a programme tells you "Configure Cscope first: Settings > Configure KScope >
Programmes." (for Ctags and Dot only once).

## The Colours Page

![The Colours page](pref_clrs.png)

The Colours page allows you to configure KScope to look the way you want it to, by changing the foreground and background colours of some of KScope's GUI elements. The elements that can be modified are:

- The project's file list (to the right of the editing area)
- The editor's symbol (or tag) list (to the left of each editor window)
- The query results window
- The call graph's background and nodes

To change the colour of a GUI element, double-click over the element's entry in the list (or select this element and click Enter).

> **Note:** The editor's own colours are determined by the settings of the embedded editor, and are not controlled by KScope.

## The Fonts Page

![The Fonts page](pref_fonts.png)

The Fonts page allows you to determine the fonts used by any of KScope's windows (see [The Colours Page](#the-colours-page) section for a description of these windows.)

To change the colour of a GUI element, double-click over the element's entry in the list (or select this element and click Enter).

> **Note:** As with the colour scheme, the fonts used by the embedded editor are not
> determined by KScope. The Make dialogue shows its output in the fixed-width font of the
> desktop.

## The Options Page

This page allows the user to configure certain parameters that affect the behaviour of KScope.

![The Options page](pref_opts.png)

- **External Editor**

  Specifies a command line for invoking an external editor application. KScope will
  replace the escape sequence %F with the file path, quoted for the shell, and the
  sequence %L with the current line number.

- **Image Program**

  The program for **Open in External Program** in the menu of the
  [file tree](editing.md). Enter its path or its name, without options. If the program
  needs options, write a small script that starts it, and enter the path of the script. If
  the field is empty, KScope asks for a program when it needs one.

- **Read-Only Mode**

  If set, the embedded editor will be work in read-only mode, i.e., KScope will not allow any changes to the displayed source files (but you can still use the external editor).

- **Open Last Project on Start-Up**

  Determines whether KScope should automatically attempt to load the last active project when started.

- **Automatic Tag Highlighting**

  If set, KScope will highlight tags in the tag list based on the current position of the text cursor.

- **Brief Tab Captions for Query Pages**

  This option allows some space to be saved by using shortcuts for the page titles in the query window.

- **Warn When a File is Modified Outside KScope**

  If set, the editor shows a message in its view whenever a file that is open for editing
  in KScope is changed on the hard drive.

- **Automatically Sort Files in the File List**

  By default, KScope will sort the files in the project's file list whenever a project is loaded. However, such behaviour may not be suitable for large projects on older machines, causing KScope to hang for long periods when loading such projects. Uncheck this option to avoid automatic sorting.

- **System Profile**

  Allows the choice between a fast and a slow system configuration. The fast profile will take certain actions automatically which are not appropriate for a slower system (for example, automatic database rebuilds and auto-completion are enabled by default for fast systems and disabled for slow systems). Note that the terms "fast" and "slow" do not necessarily refer to the particular machine which runs KScope, but rather to the complete environment (e.g., a fast machine may still be using a relatively slow file server).

- **Editor Popup Menu**

  Provides two choices for the embedded editor's context menu:

  - Embedded: A menu with Cscope actions is included as a sub-menu of the editor's own context menu.
  - KScope Only: Only Cscope actions are available through the context menu.

  The second choice provides quicker access to Cscope commands, but the editor's menu is discarded.

- **Toolbar Buttons**

  Selects how the buttons of all toolbars in the main window look:

  - Desktop Default: As set for the desktop.
  - Icons Only: Only the icons are shown.
  - Icons and Text: The text is shown beside the icon.

  To change a single toolbar, right-click it. It keeps its look until this setting is
  changed. To give all toolbars the same look again, choose another value, press Apply, and
  change it back.
