# KScope2's Main Menu

This section describes the menu entries declared by KScope2 only. Additional entries may be added to the main menu by the embedded editor (e.g., **Edit**, **View** or **Tools**.) Please refer to the editor's manual for a description of the commands under these sub-menus.

Each command has a tooltip that says what it does. It appears when the mouse rests on a toolbar button or on a menu entry, together with the shortcut of the command. The tooltip of the Lock/Unlock button of the query window says whether a click locks or unlocks the current query page.

## The File Menu

- **File → New** (Ctrl+N)

  Opens an empty editor window.

- **File → Open...** (Ctrl+O)

  Opens a file for editing. An image is shown in a tab, read only, if possible.

- **File → Close** (Ctrl+W)

  Closes the active editor window

- **File → Quit** (Ctrl+Q)

  Quits KScope2

Other file operations such as **Save** and **Print** are not integral KScope2 actions, but are rather defined by the type of editor used.

## The Edit Menu

- **Edit → Edit in External Editor** (Ctrl+E)

  Launches an editor application for the current file and line number

- **Edit → Go To Tag** (Ctrl+Shift+T)

  Moves the cursor to the tag list, used for browsing through the file's tags

- **Edit → Complete Symbol** (Ctrl+Space)

  Generates a list of possible symbol completions for the text to the left of the cursor. Note that this option is available even if automatic completion is disabled.

## The View Menu

- **View → Toggle File List** (Ctrl+/)

  Shows or hides the project's file list window.

- **View → Toggle Query Window** (Ctrl+.)

  Shows or hides the query window.

- **View → Toggle Tag List** (Ctrl+')

  Shows or hides the tag lists attached to the editor windows. Dragging the divider
  between a tag list and its editor changes their widths, but does not hide them.

- **View → Toggle Markdown Preview** (Ctrl+,)

  Shows or hides the preview beside the text of
  [Markdown files](editing.md#markdown-files). The eye on the tab of a Markdown file does
  the same.

While an editor is open, this menu also has the commands of the editor. One of them is
**View → Editor Color Theme**, which changes the colours of the current editor only.

## The Project Menu

- **Project → New...**

  Displays the New Project dialogue box.Use this dialogue to create a new project.

- **Project → Open...**

  Displays the Open Project dialogue box, which lets you search for an existing project to open.

- **Project → Open Cscope.out...**

  Prompts for an existing Cscope.out, which can be opened as a temporary project.

- **Project → Add/Remove Files...**

  Displays the Project Files dialogue box, which allows you to add source files to the current project, or remove files from it.

- **Project → Properties...**

  Displays the Project Properties dialogue box.

- **Project → Make Project...** (Ctrl+M)

  Displays the Build dialogue.

- **Project → Remake Project** (Ctrl+Shift+M)

  Displays the Build dialogue and executes the last build command.

- **Project → Close**

  Closes the active project, along with all open editor windows.

## The Cscope Menu

- **Cscope → Rebuild Database**

  Updates the cross-reference database for the current project, and the index of its
  [classes](query_system.md#classes)

- **Cscope → References...** (Ctrl+0)

  Finds all references to a given symbol

- **Cscope → Definition...** (Ctrl+1)

  Finds the global definition of a symbol

- **Cscope → Called Functions...** (Ctrl+2)

  Finds all functions called by a given function

- **Cscope → Calling Functions...** (Ctrl+3)

  Finds all functions calling a given function

- **Cscope → Find Text...** (Ctrl+4)

  Finds all occurrences of a text string

- **Cscope → Find EGrep Pattern...** (Ctrl+5)

  Finds all text strings matching a regular expression

- **Cscope → Find Including Files...** (Ctrl+8)

  Finds all files #including a given file

- **Cscope → Quick Definition** (Ctrl+\])

  Finds the global definition of the symbol currently under the cursor. The symbol dialogue appears only if a symbol cannot be determined automatically.

- **Cscope → Call Graph...** (Ctrl+\\)

  Displays a call-graph and/or a call-tree for a given function

- **Cscope → Classes → Members...**

  Finds the members of a class

- **Cscope → Classes → Class of Member...**

  Finds the classes that have a given member

- **Cscope → Classes → Parents...**

  Finds the classes that a class inherits from

- **Cscope → Classes → Children...**

  Finds the classes that inherit from a class

- **Cscope → Classes → Class Hierarchy...**

  Displays the children and parents of a class as a tree

The commands for classes need Universal Ctags, see
[Classes](query_system.md#classes). They have no keyboard shortcuts at first; set them
with **Settings → Configure Keyboard Shortcuts...**.

## The Go Menu

- **Go → Previous Result** (Alt+Up Arrow)

  Selects the previous result in the current query window.

- **Go → Next Result** (Alt+Down Arrow)

  Selects the next result in the current query window.

- **Go → Previous Position** (Alt+Left Arrow)

  Jumps to the previous stored position in the active history list.

- **Go → Next Position** (Alt+Right Arrow)

  Jumps to the next stored position in the active history list.

- **Go → Position History...** (Ctrl+H)

  Selects the active position history page in the query window. If the query window is hidden, it becomes visible.

## The Bookmarks Menu

While no file is open, this menu shows only **Global Bookmarks**. See
[Bookmarks](bookmarks.md).

- **Bookmarks → Toggle Bookmark** (Ctrl+B)

  Sets a bookmark in the current line, or removes it.

- **Bookmarks → Clear All Bookmarks**

  Removes all bookmarks from the current file.

- **Bookmarks → Next** (Alt+PgDown)

  Goes to the next bookmark in the current file. This entry appears only if there is a
  bookmark below the cursor.

- **Bookmarks → Previous** (Alt+PgUp)

  Goes to the previous bookmark in the current file. This entry appears only if there is a
  bookmark above the cursor.

- **The bookmarks of the current file**

  Each bookmark is shown with its line number and text. Choose one to go to its line.

- **Bookmarks → Global Bookmarks** (Ctrl+Shift+G)

  Displays the Bookmarks dialogue, with the bookmarks of all open files.

## The Window Menu

- **Window → Close All**

  Closes all open editor windows. If files have unsaved changes, KScope2 asks once whether
  to save them. If a file cannot be saved, all files stay open.

- **Window → Go Left** (Alt+Shift+Left Arrow)

  Selects the editor window to the left of the current one.

- **Window → Go Right** (Alt+Shift+Right Arrow)

  Selects the editor window to the right of the current one.

This menu displays the full path of each file edited in an open window. Clicking a file name will make its editor window active.

## The Settings Menu

- **Settings → Toolbars Shown**

  Shows or hides each of the toolbars. To show only icons, or icons and text, see
  [the Options page](config_dlg.md#the-options-page).

- **Settings → Configure Keyboard Shortcuts...**

  Opens the KDE Frameworks shortcut dialogue, which assigns different shortcuts to KScope2
  commands.

- **Settings → Configure KScope2...**

  Displays the KScope2 configuration dialogue

- **Settings → Configure Editor...**

  Displays the settings of the embedded editor. Its **Color Themes** page also sets the
  [colours of all windows](editing.md#the-colour-theme) of KScope2.

## The Help Menu

- **Help → KScope2 Handbook** (F1)

  Opens this handbook in a viewer window.

- **Help → What's This?** (Shift+F1)

  Changes the mouse cursor; clicking a control then shows a short description of it.

- **Help → Find Action...**

  Opens a search field that lists the menu commands matching the typed text, and runs the
  selected command.

- **Help → Show Welcome Message...**

  Shows the welcome message that KScope2 displays when it is run for the first time.

- **Help → Report Bug...**

  Opens the bug report dialogue.

- **Help → About KScope2**

  Shows the version, authors and licence of KScope2.

- **Help → About KDE**

  Shows information about KDE.
