# Working with Projects

Before any significant work can be done with KScope2, the user needs to define a project. A KScope2 project is a set of source files, which Cscope uses to create its cross-reference database. Unlike many other project-based environments, KScope2 is not intrusive: it only uses three files to define the project (with additional two files if the inverted index option is used, and one for the index of classes). These files reside on a user-specified folder that does not have to be related to the location of the source files. Thus, KScope2 does not require any source files to be moved, and does not affect the structure of the source tree.

The files used by a KScope2 project are:

- **`cscope.proj`**

  The project's configuration file

- **`cscope.files`**

  A list of all source files included in the project

- **`cscope.out`**

  Cscope's cross-reference database

- **`cscope.in.out`**

  An inverted index file (optional)

- **`cscope.po.out`**

  An inverted index file (optional)

- **`cscope.tags`**

  The index of [classes](query_system.md#classes), built by Universal Ctags (optional)

The only limitation imposed by KScope2 is that these files have to reside in the same directory, referred to as the project's directory. The project's directory has the same name as the project (which means that project names should conform to the file-system conventions), and can be placed by the user under any directory. Normally, a user will create a `projects` sub-directory under his or her home directory, and create all projects there. However, this is only a convention, and, as explained above, the user can choose any other method he or she prefers. Furthermore, the project's directory can later be moved to another parent directory, without any risk of data loss.

## Creating a New Project

The first step in working with projects is to create a new one. This is done by choosing the **Projects → New...** command from the main menu. Issuing this command opens the **New Project** dialogue. The dialogue consists of three pages: **Details**, **File Types** and **Options**.

Note that this dialogue is intended for creating an empty project only, and has nothing to do with the actual source files of the project. This task is left to the **Project Files** dialogue.

### Details

![The Project Details page](project_details.png)

- **Name**

  The name of the project. Note that this name will be given to the project's directory, and should therefore comply with the file-system convention for directory names (e.g., no spaces).

- **Path**

  The full path of the directory under which the new project will be created. KScope2 will create a new directory under this one, and name it after the project. Thus this path does not need to point directly to the project's directory, but rather to the project's parent directory. For example, if a user wants to create a project called "my\_project" under his local `projects` directory, the project's name should be set to "my\_project" and the path to `/home/my_username/projects`. This will set the project's directory to `/home/my_username/projects/my_project`.

- **Source Root (Optional)**

  The top-level directory that contains the source files to be included in the project.
  This path only serves as a hint to KScope2, as files may later be added from different
  directories as well. By default, this value is set to your home directory, which is also
  used if the given directory does not exist. KScope2 shows the paths of files under the
  source root relative to it, unless it is the root directory of the file system.

#### Completing Paths

While you type a path in a field with a browse button, a list offers the matching entries
of the directory. Choose one with the arrow keys and Enter or with the mouse, and type `/`
to see the entries of the next directory. Hidden entries appear after a typed dot. Paths
can begin with `/`, `~`, `~user` or an environment variable such as `$HOME`. Escape closes
the list.

### File Types

![The File Types page](project_types.png)

- **This Project**

  A list of file name patterns that are used to define the type of source files to be included in the project. By default, C source files (`.c`) and C header files (`.h`) are included, but other types (including Lex's `.l` files and Yacc's `.y` files) can be added.

- **Available Types**

  A list of standard file types that can be included in a project. To add a type, highlight its entry in the list, and click the **Add** button. Custom types can also be added, by typing in shell-style patterns in the edit-box at the top of the list.

- **Add**

  Adds the currently selected file type to the project.

- **Remove**

  Removes the currently selected file types from the project. The file type is added to the list of available types.

### Options

![The Project Options page](project_opts.png)

- **Kernel project**

  Mark this check-box if the project is designated to be a kernel-style project. For kernel projects, Cscope ignores the system's include files when building the cross-reference database (i.e., `printf` will not be found in `/usr/include/stdio.h`).

- **Build inverted index**

  Cscope can build an inverted index for the project to speed up queries (though at the expense of more time spent on building and refreshing the database).

- **Do not compress the database**

  Builds cross-reference database without compression. This will create a larger, but human-readable database.

- **Slower, but more accurate, function definition detection**

  Applies a huristic that can overcome Cscope's inability to detect function declarations with function pointers as parameters. Requires a patch to Cscope.

- **Refresh database automatically**

  KScope2 can rebuild the cross-reference database automatically, a process which is triggered when a source file is saved. If this option is selected, the user needs to specify the time (in seconds) that should elapse after each file save operation and before the database is rebuilt.

- **Use symbol auto-completion**

  Enables automatic "as-you-type" symbol completion. Note that manual symbol completion is always available, regardless of whether this option is selected.

  > **Note:** If you choose to enable this option, it is recommended that you also select the inverted index option.

- **Options...**

  Displays the symbol auto-completion configuration dialogue. This button is only enabled if the symbol auto-completion is selected (see [Automatic Symbol Completion](editing.md#automatic-symbol-completion) for a description of this dialogue).

- **Override default tab width (Kate only)**

  Use a per-project tab-width (overriding the editor's settings). Helps when browsing code bases that use different styles than the user's preferred one.

### Common Buttons

- **OK**

  Accepts the values entered in the dialogue, and creates a new project. If any mandatory values were omitted, or not entered correctly, the user is prompted.

  If the chosen directory already contains a project, KScope2 asks whether to open that
  project instead. Answer **No** to return to the dialogue and choose another
  directory.

  If the `cscope.proj` file of that project is damaged, or not compatible with this version
  of KScope2, KScope2 offers these choices:

  - **Repair** keeps the settings found in the file, and takes only missing ones from the
    dialogue.
  - **Re-create** takes all settings from the dialogue.
  - **Cancel** returns to the dialogue.

  **Repair** and **Re-create** keep the list of source files. The old file is saved as
  `cscope.proj.bak` in the same directory (or `cscope.proj.bak2` and so on, if there is
  one already).

  If the directory of the new project exists but does not contain a project, KScope2
  creates the project in it. Files in this directory are kept. A file list for Cscope
  (`cscope.files`) that is already there becomes the list of source files of the project.

  If the project cannot be created, KScope2 shows the reason and then returns to the
  dialogue, which keeps the entered values.

- **Cancel**

  Closes the dialogue without creating a new project.

## Adding and Removing Project Files

The project's list of source files is maintained by the **Project Files** dialogue. This dialogue allows the user to add source files to a project, or remove files currently included in it. The dialogue is invoked automatically after a new project has been created, or manually by selecting the **Project → Add/Remove Files...** command from the main menu.

![The Project Files dialogue](project_files.png)

- **File Path**

  Displays a list of all source files included in the project. Note that when adding and removing files, the project itself is not modified until the **OK** button is clicked.

- **Filter**

  Hides all files whose path names do not include the text entered in the edit-box to the left of the button. This can simplify the task of finding files in the project. The filter text can be any simplified regular expression (as given to file commands in a shell).

- **Show All**

  Reveals any files formerly hidden with the **Filter** button.

- **Add**

  All buttons in this group add files to the current project.

  - **Files...**

    Adds user-selected files to the current project.

  - **Directory...**

    Adds all source files in a directory to the current project. Source files are scanned according to the file-types associated with the project. Note that sub-directories are not scanned for files.

  - **Tree...**

    Adds all source files in a selected directory and its sub-directories to the current project. Source files are scanned according to the file-types associated with the project.

- **Remove**

  All buttons in this group remove files from the current project.

  - **Selected**

    Removes all selected files from the current project. Files can be selected for removal by clicking their path name in the file list. The Ctrl key can be used to select multiple files, and the Shift key can be used to select ranges of files.

  - **Directory...**

    Removes all source files in a directory from the current project. Note that sub-directories are not included.

  - **Tree...**

    Removes all source files in a directory and any of its sub-directories from the current project.

- **Update**

  Compares the list with the files on the disk. KScope2 looks for listed files that do not
  exist any more, and for files in the source root and its sub-directories that are not
  listed. It then asks whether to remove the missing files, and whether to add the new
  ones; **Show Details...** lists them, and the window can be made larger to read a long
  list. New files must have one of the file types of the project, where `*.c` and `*.C`
  are different types. Hidden directories are left out. As with the other buttons, the
  project is only modified when **OK** is clicked.

  To compare only one directory, use **Update Directory** in the menu of the
  [file tree](editing.md).

- **OK**

  Accepts the new list of source files, and updates the project.

- **Cancel**

  Closes the dialogue without modifying the list of project files.

Once the list of project files changes (either when files are first added to the project, or upon any subsequent modification), KScope2 informs Cscope to rebuild the cross-reference database.

## Opening an Existing Project

Existing projects can be opened using the **Project → Open...** menu command. Choosing this command invokes the **Open Project** dialogue, which allows the user to select the project to open.

![The Open Project dialogue](project_open.png)

- **Project Path**

  The full path of the project directory. Use the browser button to locate a project by its
  configuration file (`cscope.proj`), or type a path, which is
  [completed](#completing-paths). You can also give the path of the `cscope.proj` file, or
  of a `cscope.out` file to open a [temporary project](#temporary-projects).

- **Recent Projects**

  Displays a list of recently-opened projects. Clicking a list item copies its path to the Project Path edit-box, while double-clicking an item opens the project.

- **Remove**

  Removes an entry from the list of recently-opened projects.

- **Open**

  Opens the project whose directory is set in the Project Path edit-box.

- **Cancel**

  Closes the dialogue without opening a project.

When a project is closed, it saves session information, such as source files being edited and the contents of locked queries. The session is restored when that project is opened again. If KScope2 ends unexpectedly, the session from the last time the project was closed is restored. Windows with call trees and class hierarchies are restored, too. Locked queries, history pages and call trees that were saved by an older version of KScope cannot be restored, and neither can damaged files. A message tells how many there are. Click "Show Details..." to see the names of their files. To delete files that you no longer need, check them and click "Delete Selected". They are deleted permanently. All other files stay in the project directory. Files that cannot be deleted have no check-box: they are marked "(permissions problem)" or "(used by the project)".

KScope2 opens a project in three steps. Each step starts when the one before has ended:

1. KScope2 compares the list of files with the disk. If this takes longer, a window shows
   that KScope2 is looking for missing and new files. Click **Cancel** to skip the
   comparison. If files are missing or new, the window described
   [below](#missing-and-new-files) opens.
2. KScope2 restores the session. If saved pages cannot be loaded, the message described
   above opens.
3. KScope2 invokes Cscope, which checks whether any files have been modified since the
   last time, and rebuilds the cross-reference database if so. This step is left out if
   automatic rebuilding is turned off for the project. Universal Ctags builds the index of
   [classes](query_system.md#classes) at the same time, also if there is none yet and
   automatic rebuilding is turned off.

### Missing and New Files

If files of the project do not exist any more, or if there are source files in the source
root and its sub-directories that are not in the project, the **New or Missing Files
Found** window lists them when the project opens. The headings show the source root, and
the paths of the files are relative to it; files outside the source root are shown with
their full paths. The same rules apply as for **Update** in the
[Project Files](#adding-and-removing-project-files) dialogue. The project waits until you
close the window, which has these buttons:

- **Remove Missing Files**

  Removes the missing files from the project, after a question. Only the list of the
  project changes; no files are deleted. If none of the files of the project was found,
  check first that the disk with the files is available.

- **Add New Files**

  Adds the listed new files to the project.

- **Close**

  Closes the window and opens the project. Files that are still listed are not changed.

Only the buttons that have something to do are shown, and the window closes by itself when
no files are left.

New files are not searched if the source root is `/`, your home directory or a directory
above it, because this could take very long. Use **Update** in the **Project Files**
dialogue in this case.

Files that you have left out of the project on purpose are reported each time the project
opens. To avoid this, choose a narrower source root or fewer file types in the
[project properties](#changing-project-properties).

### Messages of Cscope

Cscope reads all files of the project when it builds the database. Two windows show what
it reports. They do not block KScope2, and always belong to the last build: the next build
replaces their contents, and closing the project closes them.

- **Missing Files Found** lists files of the project that do not exist. It opens after
  each build until the files exist again or are removed from the project, which
  **Remove Missing Files** does after a question.
- **Cscope Error Messages** shows all other messages. "Cannot find file" in this window
  means that the file is there, but that Cscope cannot read it: check its permissions.
  Cscope also cannot read files that have a space in their path, unless the path is in
  double quotes in `cscope.files`.

## Changing Project Properties

The properties of an open project can be changed by choosing the **Project → Properties...** menu command. This command invokes the **Project Properties** dialogue, which is similar to the **New Project** dialogue, except that the name and path of the project cannot be changed.

See the [New Project dialogue](#creating-a-new-project) for a description of the available project options.

## Temporary Projects

Temporary projects are created when a user opens a cscope.out file directly. This option is useful for working on projects created by some other Cscope front-end (Cscope's ncurses interface, Vi, >Emacs, etc.), or simply using Cscope's `-b` command-line parameter.

To open a database file, use the **Project → Open Cscope.out...** menu command. If the file is a valid Cscope cross-reference database, KScope2 will invoke Cscope using this file, and will be ready to accept queries on the database. Cscope.out files can also be opened through the command line, which means that you can simply drag a Cscope.out file, and drop it over KScope2's programme icon.

Note, however, that most project management options provided by KScope2 will not be available for temporary projects: the file list for the project will be empty, users will not be able to add or remove files, and the project properties dialogue will not be available. You will also need to rebuild the database manually when making any changes. KScope2's rebuild command assumes the database has been updated, and only re-runs Cscope.

## Building Projects

While KScope2 was not designed as an IDE with a complete write-build-debug cycle, it does provide a simple GUI for building projects. The command **Project → Make Project** displays a dialogue, which can be used to invoke any external tool on a given directory. By default, it runs `make` on the project's source root. The output of the command will be displayed in the dialogue's **Output** pane, with any errors or warnings marked-up, similar to links in a browser. Clicking on a link will jump to an editor page showing the source file and line responsible for the message. A list of all abnormal messages also appears in the dialogue's **Errors and Warnings** pane.

Both panes use the fixed-width font that is set in the desktop, so that the marks of a
compiler are right below the code they point to.

![The Make Project dialogue](project_make.png)

- **Root Directory**

  The directory in which to run the build command. A typed path is
  [completed](#completing-paths).

- **Command**

  The command to execute.

- **Make**

  Executes the build command.

- **Stop**

  Halts an executing build process.

- **Close**

  Closes the dialogue.

### Finding Text in the Output

Press Ctrl+F, click the button with the magnifier on the **Output** tab, or choose
**Find...** in the context menu of this tab. A find bar opens below the output. While you
type, the first match is selected and the other visible matches are highlighted.

- **Next**, or Enter, goes to the next match. After the last one, the search continues at
  the start.
- **Previous**, or Shift+Enter, goes to the previous match.
- **Case Sensitive** tells upper and lower case apart.
- The button at the end of the bar, or Escape, closes the bar.

If text is selected in one line of the output when the bar opens, it is used as the text
to find.

### Filtering Errors and Warnings

The button with the funnel on the **Errors and Warnings** tab filters the list, in the
same way as on the tabs of the query window (see
[Filtering Query Results](query_system.md#filtering-query-results)). **Filter...** and
**Show All** are also in the context menu of the tab and of the list. The filter stays on
when you run the command again.

Ctrl+Shift+F filters the list while **Errors and Warnings** is shown, and opens the find
bar while **Output** is shown.
