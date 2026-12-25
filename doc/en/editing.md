# Editing Source Files

## The Editor

KScope2 does not provide its own editor. Instead, it embeds the KTextEditor component of
KDE Frameworks 6, the editor that Kate and KWrite also use. The editor's own settings,
such as fonts and indentation, belong to the editor and are not controlled by KScope2.

In any matter related to operating or configuring the editor, please refer to the manual of the editor itself.

## The Colour Theme

All windows of KScope2 have the colours of the editor's colour theme: the menus, the
lists, the query results, the call graphs, the dialogues and this handbook. To choose a
theme, use **Settings → Configure Editor...**, open the **Color Themes** page and select
the theme on its **Default Theme** tab. The windows change when you click **OK** or
**Apply**. KScope2 remembers the theme.

- With automatic selection, the first entry of the list, KScope2 keeps the colours of the
  desktop, and the editor uses a theme that fits them. This is the default.
- **View → Editor Color Theme** changes the colours of the current editor only, until its
  file is closed. The other editors and windows keep theirs.
- Icons get the colours of a theme only if Qt uses the settings of the KDE desktop, as it
  does in a Plasma session. On other desktops the icons keep the colours of the icon
  theme, and dark icons are hard to see on a dark theme. Choose a theme that is as light
  or as dark as your desktop there.
- The arrow at the end of a toolbar that is too long for the window always keeps the
  colour of the desktop.

## Opening Files for Editing

Files are usually opened for editing as part of a project. However, KScope2 enables the user to edit an occasional file that is not related to the project, through the **File → Open...** menu command. Note, however, that query results on files outside a project are meaningless.

Once a project has been opened, the list of all project files appears in the file list, to
the right of the editing area. Each file entry in the list shows an icon for the file's
type, as in the file tree, its name, and its path. Click the header above the icons to
sort the files by the extension of their names. Paths of files under the project's source
root are shown relative to it; hold the mouse over an entry to see the full path. Files
are opened by either double-clicking their entry in the list, or by selecting the entry,
and hitting the Enter key. The edit-box above the list can be used to quickly search for a
file. Typing in this box selects the first list entry whose file name begins with the
entered text.

Files can also be opened through the file tree, which shares its location with the
project's file list (using a tabbed-window.) The file tree displays all files in the
system, starting with a specific root directory. Directories are listed before files by
default, hidden files are left out, and entries show the icons of the desktop's icon
theme. A root directory for the file tree is set on a per-project basis by using the
**Set Root...** button. The file tree also sports a **Find File...** button for launching
the file search Cscope query.

Click a file in the tree with the right mouse button to open a menu with commands for it:

- **Open in External Editor** starts the editor that is set on the
  [Options page](config_dlg.md#the-options-page) of the preferences.
- **Show Image** shows an [image](#images) in a tab.
- **Edit Image Source** opens an image that is a text file, such as SVG or XPM, in the
  editor.
- **Open in External Program** opens an image in another program. The first time, KScope2
  asks for the program and remembers it. You can change it later under **Image Program**
  on the Options page.
- **Open Containing Folder** shows the folder of the file in the file browser.

The first command is there for all files but images, the next three for images only.

Click a directory with the right mouse button and choose **Update Directory** to compare
the project with this directory and its subdirectories:

- A dialogue shows the source files that are not in the project, and the files of the
  project that do not exist any more. Click **OK** to change the project, or **Cancel** to
  leave it as it is. Missing files are kept unless you check their group.
- If there is nothing to change, KScope2 says **No new or missing files**.

New files are found by the file types of the project. Files in hidden subdirectories are
not found, unless you update the hidden directory itself. The command is not available for
temporary projects.

The menu also has two options. They apply to all projects, and KScope2 remembers them:

- **List Folders First** lists directories before files. Without the check mark, they are
  mixed and sorted by name.
- **Show Hidden Files** also shows files and directories whose names start with a dot.

If the tree cannot show the root directory, a message above it tells the reason, for
example that the directory does not exist or that you have no permission to read it.

> **Note:** To decrease the loading time of projects, files and directories are only added to the tree when their parent directory is expanded. Therefore directories will not be marked as expandable by default, even if they are not empty.

For each file opened, KScope2 creates a separate editor window, inside the editing area.
Each editor is associated with a tab, displaying the name of the edited file and a close
button. Thus KScope2 provides a convenient multi-editor environment. You can switch
between open files by selecting their respective tabs, or by using the **Window** menu.

Drag a tab to move it to another place. The order of the tabs is kept with the project. To
take a file to another program, such as a file manager, hold the Ctrl key while you drag
its tab.

Click a tab with the right mouse button to open a menu. Its commands work on the clicked
tab, which does not have to be the current one:

- **Move Left**, **Move Right**, **Move First** and **Move Last** change the place of the
  tab. The moved tab stays visible, also if there are more tabs than fit in the window.
- **Close** closes the file, and **Close Others** closes all files but this one. **Close
  Left** and **Close Right** close all files to the left or to the right of the tab, and
  **Close All** closes all files.
- **Save** saves the file, and **Save As...** saves it under another name. **Save All**
  saves all files with unsaved changes.
- **Copy Path** copies the full path of the file to the clipboard.

If several files are closed and some of them have unsaved changes, KScope2 asks once
whether to save them. If a file cannot be saved, all files stay open.

### Images

An image that you open in the file tree, or with **File → Open...**, is shown in a tab
beside the editors, if its format is supported:

- The image is read-only. A large image is made smaller to fit in the window; a small one
  keeps its size. Only the first picture of an animation is shown.
- Image tabs can be moved and closed like the tabs of editors. They are not opened again
  with the project.
- If an image cannot be shown, because its format is not supported or the file is
  damaged, it opens in the editor.

The file list, query results and files dropped on the window always use the editor.

### Markdown Files

KScope2 can show a Markdown file (`.md`) as a formatted page beside its text. To switch
the preview on or off, click the eye on the tab of the file, press `Ctrl+,` or choose
**View → Toggle Markdown Preview**:

![A Markdown file with its preview](markdown_preview.png)

- The eye is between the icon and the name of the file. A click on it shows the preview.
  While the preview is shown, the eye has a red cross, and a click hides the preview. A
  click on the eye of another tab also selects this tab.
- The setting applies to all Markdown files, and KScope2 remembers it. Other files never
  have a preview or an eye, nor does a new file until it is saved as a Markdown file.
- The preview follows your changes after a short pause, also before you save the file. The
  pause is longer for very large files.
- The preview uses the font of the editor. If you change this font in the settings of the
  editor, or zoom the text, the preview changes, too. Headings stay larger than the text.
- Drag the divider between the text and the preview to change their widths. KScope2 uses
  the same widths for all Markdown files.
- A click on a link to a section goes to its heading. Links to HTML anchors, such as
  `<a name="build">`, do nothing. A link to a file opens the file in KScope2, and a link
  to a folder shows the folder in the file browser. Web links open in the browser.
- Wide images are made smaller to fit in the preview. In lists and quotations, which are
  indented, they can still be a little too wide. A width or height in an `<img>` tag must
  be a plain number; others, such as `50%`, are ignored.

The preview does not show images from the network. HTML in the text is supported only in
part: if an end tag such as `</p>` or `</div>` is missing, the text after it is not shown.
The preview does not scroll together with the text.

### New Files

To work on a new file, the user first needs to create it using the **File → New...** menu command. This opens an empty editor, that is not associated with a file name or path. Upon saving the work in this new editor, KScope2 will prompt the user for a file name and directory. Note that this does not add the file to the project. The user still needs to invoke the **Project Files** dialogue and add the new file to an open project.

## File Tags

In addition to being a front-end to Cscope, KScope2 also uses Ctags to display a list of symbols defined in the current file. Each editor window is added a list of these symbols to its left. This list displays the name of a symbol, its type (as a graphic shape), and the line where it is defined. Double-clicking a symbol, or selecting it and hitting the Enter key, sets the cursor to the beginning of this symbol's definition line. The list of symbols is refreshed whenever a file is saved.

The edit-box above the list of symbols can be used for quick symbol look-ups. Entering text in this box selects the first symbol whose name begins with this text.

By default, tags are sorted by to their name in ascending order. Click on a column header to sort the tags according to that column. A triangle to the side of a column name indicates this is the sorting column, and shows the sorting order (ascending or descending.) Once a sorting order is chosen, it becomes the default, and is used for all newly created lists (though not for currently open, unmodified, editor windows.)

## Other File Options

KScope2's **File** menu includes further options, such as saving, printing and closing files. In addition, specific editors can offer extended features under the **Tools** menu (e.g., syntax highlighting, indentation, etc.)

## Symbol Completion

Symbol completion is a convenient feature that enables the user to enter previously
declared symbols with fewer key strokes. Since the cross-reference database keeps record
of all globally declared symbols, it can be queried for a complete symbol name based on a
given prefix. There are two types of symbol completion: manual and automatic. Manual
symbol completion is always available, and can be invoked by the **Edit → Complete
Symbol** menu command (or, more conveniently, by pressing Ctrl+Space). Once a completion
request has been issued, KScope2 uses the characters immediately preceding the current
cursor position as a prefix, and queries the database for possible completions. These
completions are displayed in the editor's completion list, which narrows as more
characters are typed; the source line of each completion is shown next to its symbol. The
list can be browsed using the arrow keys. Pressing Enter replaces the prefix with the
selected symbol. The Esc key hides the list without completing the symbol.

### Automatic Symbol Completion

In addition to manual symbol completion, KScope2 can also provide automatic completion based on changes made by the user to the edited source code. Specifically, KScope2 tracks changes to the edited file, and if certain criteria are met, initiates a symbol completion query to the cross-reference database. Once a completion list is displayed, symbol completion behaves in the same way as in the manual case.

Automatic symbol completion is configured on a per-project basis. This feature is enabled or disabled via the **Use Symbol Auto-Completion** check-box in the **New Project** dialogue (this option can also be changed after a project has been created by invoking the **Project Properties** dialogue).

> **Note:** For performance reasons, it is highly recommended that automatic symbol completion will be used in conjunction with the inverted-index option.

As mentioned above, KScope2 uses several parameters to decide whether automatic symbol completion should be initiated. These parameters can be configured by clicking on the **Options...** button in the **New Project** dialogue (or, later, in the **Project Properties** dialogue). Clicking this button invokes the **Auto-Completion Properties** dialogue.

![The auto-completion properties dialogue](autocomp_dlg.png)

- **Minimum Characters**

  The minimal length of a symbol for which completion is provided.

- **Delay (ms)**

  Specifies a time interval that should elapse after the last change to the edited text and before the symbol completion query is executed.

- **Maximum Entries**

  The symbol completion list will display at most this number of possible completions. If the number of matched symbols in the database is greater, a message will be displayed (and no symbols will be available).

The main purpose of these parameters is to reduce the load on the system caused by frequent queries to the database. The default values have been tested in various scenarios, and are usually adequate.
