# The Query System

The most important task of KScope2 is to execute Cscope queries and display their results. Queries are always performed on the cross-reference database of the active project.

KScope2 currently supports the following query types:

- Find all references to a symbol
- Find a symbol's global definition
- Find all functions called by a given function
- Find all functions calling a given function
- Find a text string
- Find an EGrep pattern (regular expression)
- Find a file's path by its name
- Find all files including a given file
- Display a call-tree for a given function
- Find the members, parents and children of a class, and the class of a member (see
  [Classes](#classes))

A symbol, as referred to in the above list, may be a function, a global variable, a structure, a union or a type definition.

The cross-reference database may become obsolete when source files are modified, resulting in inaccurate (or simply wrong) query results. KScope2 has two ways for refreshing the database, manual and automatic. Manual database rebuilds are available through the **Cscope → Rebuild Database** menu command. Selecting this command will instruct Cscope to immediately rebuild the cross-reference database.

Automatic database rebuilds are enabled per-project, an option controlled by the **Project Properties** dialogue. Since a database rebuild may be a time and resource-consuming operation, KScope2 does not invoke this procedure after every change to the source code. Instead, changes to the code initiate a timer (whose value is determined by the user in the **Project Properties** dialogue). Once this timer elapses, KScope2 instructs Cscope to rebuild the database. Code modifications that occur while the timer is running reset its value.

A project's database is also updated whenever that project is opened.

## Running a Query

A query can be started in one of three ways:

1. The main menu
2. Keyboard shortcuts
3. The editor's context-menu

To start a query from the main menu, select the desired query type from the **Cscope** menu. This will display a dialogue box prompting you for the query's text. The text to enter depends upon the query's type.

![The query dialogue](query_dlg.png)

- **Type**

  The type of query to perform. This value defaults to the requested type, by can be changed by selecting a different entry in the list.

- **Symbol**

  Enter the symbol to query in this box. The default value is the symbol currently under the editor's cursor (if any).

- **Search for a Sub-String**

  Mark this check-box to treat the entered text as part of a symbol (will query all symbols containing the entered text as a sub-string).

- **OK**

  Runs the query.

- **Hint**

  Provides a list of possible matches to the entered symbol.

- **Cancel**

  Closes the dialogue without running the query.

- **Suggested Symbols**

  A list of known symbols matching the text in the symbol box.

- **Hint Options**

  These buttons affect the way text in the symbol box is matched to fill the suggested symbols list.

- **Symbols Beginning With...**

  Choose this option to match symbols starting with the given text.

- **Symbols Containing...**

  Choose this option to match symbols containing the given text.

Any text selected in the editor when a query is requested will be automatically copied to the query dialogue. If no text is selected, KScope2 attempts to guess the requested symbol from the current location of the cursor.

Each menu item is associated with a keyboard shortcut. These shortcuts follow the convention of using the Ctrl key, together with the numeric query index used by Cscope (this should allow experienced Cscope users to get quickly acquainted with KScope2). For example, use Ctrl+1 to look-up a symbol's definition. The call-tree is an exception to this convention (as it is not a native Cscope query). See the [Command Reference](index.md#command-reference) for a complete listing of all menu and shortcut options.

> **Note:** The EGrep query is invoked using Ctrl+5, as Ctrl+6 is already used by Kate.

The third way of starting a query is by right-clicking inside an editor window. This invokes the context-menu, that displays the same options as in the **Cscope** section of the main menu. Using a context-menu is easy when combined with a symbol selection in the editor: position the text cursor inside a symbol, and then right click to display the context-menu.

A query may take some time to complete, depending on its type and the size of the project. KScope2 displays a progress indicator during long queries. If Cscope's `-v` command line option is used, this progress indication is accurate, and displays the percentage of files already searched in. In case this option was omitted (e.g., if working with a version of Cscope prior to 15.5), KScope2 will present a dummy progress bar, used simply to indicate that a query is running, and that KScope2 has not frozen. Please refer to the section [Configuring KScope2](index.md#configuring-kscope2) for more information.

## The Query Results Window

When a query has terminated, its output is displayed in the query window, at the bottom of KScope2's main window. This window can manage several result pages simultaneously, with each page holding the results of a different query. Each page is associated with a tab that displays a summary of the query that generated these results. This tab is used to bring the results page forward, and is also associated with several page operations through a close button and a context menu.

By default, query results are displayed in the currently active page, overriding any prior contents. To keep a results page unchanged, the page needs to be "locked". Locked query pages are never overridden. The contents of these pages are also saved when the project is closed, and are restored when the project is reopened. If KScope2 ends unexpectedly, the pages come back as they were when the project was last closed. To lock a project, either click the **Lock/Unlock Query** toggle button to the right of the query window, or use the context menu (available by right-clicking the page's tab.) The same methods can also be used to unlock a query.

To run a query on a new page, use either the **New Query** button to the right of the
query window, or the context menu available by right-clicking the tab area of the query
window. The new page appears when the query starts. If you cancel the dialogue, the pages
stay as they are.

Each entry in a query results page represents a symbol or text string that complies to the search criteria. The entry is composed of four sections:

- The path of the file in which the symbol or string were found, relative to the project's
  source root if the file is under it (hold the mouse over the path to see the full one)
- The name of the function containing the symbol or text string
- The line number in this file
- The text of this line

By default, results are sorted according to the file name. This can be changed by clicking the column headers of the results list.

The entries in a query results page can be used as shortcuts to editing the line in which the symbol or text string were found (or lines in that vicinity.) This is done by either double-clicking a result entry, or by selecting this entry and hitting the Enter key. As a result, KScope2 will open an editor window displaying the file referred to in the selected entry, and set the cursor to the beginning of the appropriate line.

If a query results in a single entry, this entry is automatically selected for display.

The results of a query can be refreshed by clicking the **Refresh Query** button to the right of the query window, or by using the context menu. This command is useful to rerun queries after the database has changed (such as after a **Rebuild Database** command had been issued).

Query results pages can be closed by either clicking the icon on their tab, by clicking on the **Close Query** button to the right of the query window, by using the context menu (available by right-clicking the page's tab), or by selecting the **Cscope → Close Query** main-menu command.

If the query window is not visible when a query is executed, it is temporarily displayed, and then re-hidden when the user selects an entry for viewing.

## Query Results Options

Right-clicking a query result in either a query window or a call-tree dialogue displays a context menu. This menu includes several actions that can be used to either extract information or fine tune these results.

- **Copy File**

  Copies the full path of the file in a result record to the clipboard (the copy commands
  are available depending on the position of the mouse cursor).

- **Copy Function**

  Copies the function name part of a result record to the clipboard. In the results of
  queries about classes, this entry is called **Copy Class** or **Copy Member**.

- **Copy Line**

  Copies the line number part of a result record.

- **Copy Text**

  Copies the function name part of a result record to the clipboard.

- **Filter...**

  Displays the Filter Query Results dialogue. See the section
  [Filtering Query Results](#filtering-query-results) for a detailed description of this
  option.

- **Show All**

  Displays all query results. This option reverts the effects of any filters previously
  applied.

- **Remove Item**

  Permanently removes a record from a query results window. This action can only be undone by rerunning the query.

## Filtering Query Results

It is often the case that a query results in an abundance of information. KScope2 allows
the user to filter query results in order to show only those results that the user finds
interesting, an action referred to as "Filtering". Filtering is done by matching patterns
on any of the query record fields (file name, function, line number and line text). File
names are matched as they are shown: for files under the source root, the pattern is
compared to the path relative to it.

The Filter Query Results dialogue can be opened in several ways:

- Click the button with the funnel on the tab of a query page.
- Choose **Filter...** in the context menu of the tab.
- Press Ctrl+Shift+F. This filters the current query page, also from an editor. If the
  query window is hidden, it becomes visible.
- Choose **Filter...** in the context menu of the results (see
  [Query Results Options](#query-results-options)).

The results change while you type, so you see at once what the filter does.

![The Filter Query Results dialogue](query_filter.png)

- **Search For**

  Enter the pattern to match in the query result records. This pattern is interpreted
  based on the Search Type selection. The list offers the patterns that you have used
  since the project was opened, the newest first. The button at the end of the field
  clears it.

- **Search In Columns**

  The record field in which to look for the search pattern. **All** looks in every column
  that is shown. If the dialogue was opened from the context menu of the results, the
  field under the mouse is selected, otherwise **All**.

- **Search Type**

  Defines the way in which the pattern should be interpreted.

- **Plain Text**

  Choose this option to treat the pattern as a simple text string to search for.

- **RegExp**

  Choose this option to treat the pattern as a regular expression.

- **Simplified RegExp**

  Choose this option to treat the pattern as a simplified regular expression (a-la file expressions in a Unix shell).

- **Case Sensitive**

  Check for a case sensitive search, uncheck for a case insensitive one.

- **Negate Search**

  Check to hide the results that match the pattern, and to show all others.

- **OK**

  Keeps the filter. If **Search For** is empty, no filter is added.

- **Cancel**

  Closes the dialogue and shows the results as they were before.

If a regular expression is not valid, the field shows an error sign and **OK** is
disabled. Hold the mouse over the sign to see what is wrong.

While a filter is on, the funnel on the tab has a red cross. Click it to show all results
again, or choose **Show All** in the context menu of the tab or of the results.

A second filter works on the results that the first one has left. To add one, use the
context menus or Ctrl+Shift+F, as the button on the tab now removes the filters.
**Show All** removes all of them. **Refresh** keeps the filters and applies them to the
new results; a new query removes them.

## Classes

Cscope does not know classes. For queries about them, KScope2 uses a second index, which
**Universal Ctags** builds from the files of the project. The commands are in the menu
**Cscope → Classes** and in the context menu of the editor:

- **Members...** lists the members of a class.
- **Class of Member...** finds the classes that have a member with the given name.
- **Parents...** finds the classes that a class inherits from directly.
- **Children...** finds the classes that inherit from a class directly.
- **Class Hierarchy...** opens a window with the [hierarchy](#the-class-hierarchy) of a
  class.

The queries use the same dialogue and the same query window as those of Cscope. The hints
and the search for a sub-string are not available for them. The first column of the
results shows the class or the member.

### Entering Names

| Text       | Finds                                                          |
|------------|----------------------------------------------------------------|
| `Dog`      | Every class with this name, such as `zoo::Dog` and `farm::Dog` |
| `zoo::Dog` | The class `Dog` in `zoo`                                       |
| `::Dog`    | Only the class `Dog` outside of any other class or namespace   |

For **Class of Member...**, you can put a class before the member: `Dog::bark` leaves out
other classes with a member `bark`.

A dot works like `::`, as in `zoo.Dog`. The name of a typedef stands for its class. For
**Parents...** and **Children...**, the parent can also be a class that is not part of the
project: **Children...** of `QDialog` finds your dialogues.

### The Class Hierarchy

The window shows the **Children** of the class or its **Parents** as a tree, depending on
the button at its top. Click the arrow beside a class to see the next level, and
double-click the class to go to its definition. Windows that are open when the project is
closed come back with the project.

### Languages

"Class" means every type that has members, such as structures, unions, interfaces and
enumerations. What is found depends on Ctags:

| Languages                                                | Members | Parents and children  |
|----------------------------------------------------------|---------|-----------------------|
| C++, Java, C#, TypeScript, PHP, JavaScript, Python, Ruby | Yes     | Yes                   |
| C                                                        | Yes     | The language has none |
| Go, Rust, Kotlin                                         | Yes     | Not reported by Ctags |

Only the files of the project are read. Add the types of other languages, such as `*.java`
or `*.py`, in the [project properties](projects.md#changing-project-properties) by typing
them, and then add the files.

### Limits

- The queries need Universal Ctags. With Exuberant Ctags, a message says so; all other
  parts of KScope2 work as before. See
  [The Programmes Page](config_dlg.md#the-programmes-page).
- Names are compared, and not resolved as a compiler does. If several classes fit the name
  of a parent, all of them are shown.
- Inherited members are not listed with a class. Look at its parents.
- Calls and references still come from Cscope, which is made for C: in other languages,
  they are incomplete.
- The index is built together with the Cscope database. After a change in the sources, the
  results are up to date when the next build has ended. Projects that were opened from a
  `cscope.out` file have no index.

## Displaying Call-Trees and Graphs

Tracing a sequence of calls in the code base is a common task in code analysis. To facilitate this task, KScope2 offers two mechanisms for visualising the relationships between different functions in a project: the Call-Tree and the Call-Graph. Both of these mechanisms are provided through the **Call Graph Dialogue** which can be invoked on a function name in a similar way to a regular Cscope query.

### Call Trees

The Call-Tree has two modes, "Called Functions" and "Calling Functions". In the first case, the call chain starts with a root function, and goes on to display all the functions it references. The second mode shows all functions calling the root function. In both modes each function in the second level can be further expanded to show functions calling it (or functions it calls). This process can be further applied to functions in the third level, an so on.

Both modes use a standard tree widget to display the call chain. Expanding a function to the next level is performed by clicking the plus sign to the left of the function's name. Double-clicking a function (or selecting it and then hitting Enter) points the editor to the call's actual text. Right-clicking an entry provides a popup-menu with further options, similar to the query results menu (see [Query Result Options](#query-results-options)).

![A Call-Tree in "Called Functions" mode](call_tree.png)

### Call Graphs

A Call-Tree often misses the true nature of a call sequence, since many such sequences contain loops, that is, functions calling back functions that precede them in the sequence. (Recursive calls provide a natural example for such a state of affairs.) A Call-Graph provides a more accurate description of the relationships between functions by depicting calls using a directed graph. Each node in the graph represents a function and each edge a function call. An edge is directed from the caller to the callee.

![A Call-Graph](call_graph.png)

When a Call-Graph is created, it only displays a single function. Right-clicking on this function opens a popup menu that allows the user to display or hide either the functions called by or calling to this one. This menu consists of the following entries:

- **Called Functions → Show**

  Shows all functions called by this one.

- **Called Functions → List/Filter...**

  Displays a detailed list of called functions. This list can also be used to select which calling functions to show.

- **Called Functions → Hide**

  Removes any functions called by this one. This will also remove any unconnected graph components resulting from the removal of the corresponding nodes.

- **Calling Functions → Show**

  Shows all functions calling this one.

- **Calling Functions → List/Filter...**

  Displays a detailed list of calling functions. This list can also be used to select which calling functions to show.

- **Calling Functions → Hide**

  Removes any functions calling this one. This will also remove any unconnected graph components resulting from the removal of the corresponding nodes.

- **This Function → Find Definition**

  Queries the database for the definition of the selected function.

- **This Function → Remove**

  Deletes the selected node from the graph.

Another popup menu is displayed when an arrow head is right-clicked:

- **Open Call**

  Opens an editor page at the location of the call represented by this edge.
