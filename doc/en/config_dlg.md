# The Configuration Dialogue

The configuration dialogue is the main tool for setting parameters required by KScope, or adjusting the user's preferences. The dialogue is displayed the first time KScope is run, and can be invoked later by using the **Settings → Configure KScope...** menu command.

The dialogue is composed of several pages, each of which handles a different set of parameters.

## The Programmes Page

KScope serves as a front-end to several console-based programmes: Cscope, Ctags and Dot (which is part of the Graphviz suite). Since KScope invokes these programmes directly, without using a shell, it cannot determine their paths. Therefore, it is required to inform KScope of the paths where the relevant executable files reside. Note that KScope needs the full path to each programme, along with the name of the executable.

Another parameter required by KScope is whether Cscope supports the `-v` command line option. This is a relatively new feature, added to Cscope in version 15.5. It allows KScope to display accurate progress information during time-consuming operations, such as building the cross-reference database, or running a long query. It is highly recommended that you upgrade Cscope to a version that supports the `-v` option, as the user experience of KScope is much improved with it. However, if you choose to use an older version of Cscope, make sure the check-box for using the `-v` option is cleared.

You can determine whether your version of Cscope supports this option by running `cscope -h`.

The easiest way to configure programme paths is by using the automated script provided
with KScope. This script can be activated by clicking the **Guess...** button. Once
invoked, the script looks for the required programmes (using the shell's `which` utility).
The script also makes sure that the found executables adhere to the standards required by
KScope (e.g., that Ctags is the one provided by Exuberant-Ctags and that Dot supports the
`-Tplain` command-line option). KScope uses the results of the script to adjust the values
in the dialogue's controls. If the script cannot be started, the page says so.

> **Note:** The script will not override paths already set by the user. Instead, it will only verify the validity of these paths. For the script to determine paths automatically, the relevant text fields in the dialogue need to be cleared.

The paths are completed while you type them, as described in
[Completing Paths](projects.md#completing-paths). Only paths are offered, not the names of
programmes that the shell would find.

![The Programmes page](pref_progs.png)

- **Cscope Path**

  The full path of the Cscope executable. The name of this executable must be `cscope`.

- **Use verbose mode (-v)**

  Instructs Cscope to produce verbose progress output, by appending `-v` to the command line.

- **Ctags Path**

  The full path of the Ctags executable. The name of this executable must contain the string `ctags`.

- **Dot Path**

  The full path of the Dot executable. The name of this executable must be `dot`.

- **Guess**

  Runs a script which attempts to determine the previous values automatically. This script should work in most cases, by may fail to correctly obtain some or all of the values.

If the file names on your system do not conform to the limitations described above, please create symbolic links to the executables.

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
