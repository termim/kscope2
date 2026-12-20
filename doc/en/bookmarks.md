# Bookmarks

Bookmarks provide an easy way to navigate through a defined set of positions in the source code. Most editors support the concept of bookmarks as tags attached to lines in a source file. KScope2 can enhance the usablity of per-file markers by enabling users to access the bookmarks currently defined in all open files. KScope2 also saves and restores these bookmarks as part of its session-management services.

To set a bookmark in the current line, or to remove it, choose **Bookmarks → Toggle
Bookmark** or press Ctrl+B. The [Bookmarks menu](main_menu.md#the-bookmarks-menu) also
lists the bookmarks of the current file: choose one to go to its line.

The **Bookmarks** dialogue is invoked by the **Bookmarks → Global Bookmarks** menu
command. Once open, it displays the set bookmarks among all currently-open files. This
includes the file path (relative to the project's source root), the source line and the
line's text (similar to other source views available in KScope2).

![The Bookmarks dialogue](bookmarks.png)

Navigating to a defined bookmark can be done by either double-clicking an entry in the dialogue, or by choosing the **View Source** item from the context menu (available by right-clicking over a bookmark entry). Other choices presented by the context menu include **Copy \[FIELD\]** for copying the contents of the current field to the clipboard, **Filter...** for selecting entries based on some criteria, **Show All** for removing all filters and **Remove Item** for deleting the bookmark.
