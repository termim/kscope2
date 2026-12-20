# Position History

## Introduction

In its capacity as a source code browser, KScope2 allows the user to quickly browse through different lines in the code base. We refer to a combination of a source file and a line number as a "position" in the project. While browsing the code, it is often required to go back to a position visited in the past, e.g., to return to the caller after visiting the callee. To achieve this task, KScope2 provides a sophisticated position history mechanism, which not only allows the user to go back and forth between visited locations, but also to save and restore snapshots of "tours" through the code, as well as other manipulations of the position history. For the sake of both consistency and ease of use, recorded position history is viewed and handled in a way similar to the query results system.

> **Note:** In the context of this section, a "jump" is defined as the action taken by KScope2 after a query result record is selected for viewing (either by the user from a query page or a call-tree window, or automatically).

Position history records appear in pages incorporated into the Query Results window. These pages can be immediately distinguished from query results by their tab labels, which always read "History X" (where X is a unique number that identifies the page). Other than that the two types of pages look very much the same: a history page is composed of a list of records, each comprised of the following fields:

- File
- Line
- Text

Note that the "Function" field is not provided for position history records.

A history page behaves like a stack: entries are always added at the top of the list, and represent the most recently visited positions. The user can then go backwards in time, by moving the lower records, or forward, by moving to upper records. If the current record in the list is not the top one, all records above it are removed before new records are added at the top (the future history is thus "forgotten").

At any given moment, at most one history page is considered as "active". This is the page to which history position records are added as the user browses through the code, and to which position navigation commands apply. See [Using Multiple Histories](#using-multiple-histories) for a detailed description of the active page concept.

A newly created project contains no position history pages. An initial page is created and set as active automatically when the first jump is made to a location in the code.

Each jump may add up to two entries to the active history list:

1. The current position of the cursor (before the cursor jumps to the requested position), and
2. The new position of the cursor.

Duplicates never occur in the list. If the location of the cursor is the same as the location that appears at the top of the history list, only the new position of the cursor will be added.

## Navigation

The key feature of the position history mechanism is the ability to navigate through the recorded locations in the source code. There are two ways to navigate through a history list: moving back and forth through the list, and jumping directly to a specific position.

To go back to the last position visited, select the **Go → Previous Position** menu item. This command selects the item immediately below the current one in the active history list (and moves the cursor to that position). Similarly, the menu command **Go → Next Position** selects the position record immediately above the current one in the active history page, and moves the editing cursor to the appropriate location.

In addition to these commands, any position recorded in a history list can be accessed directly, by selecting the relevant item in the list (either by double-clicking the item, or by highlighting it and pressing the Enter key. This action can be applied to any history list, and not just to the active one.

> **Note:** Selecting a history record from a non-active list will add the selected item to the top of the active list, similar to a jump from a query result page.

## Using Multiple Histories

The position history is a dynamic object, which changes as the user navigates through the code. In some cases, however, it is convenient to create a snapshot of a tour through the code, and keep it for later reference. KScope2 provides this feature through the availability of multiple history pages.

As mentioned earlier, a history page is created automatically for a project when the first jump through the code is made. This page is considered as the active history page, which means that locations are added to this page, and that all navigational commands apply to the list contained in it.

The user can decide to freeze the contents of the history recorded by the current page. This is done by locking the page, in a way similar to locking query results (see [The Query Window](query_system.md#the-query-results-window)). Once the page is locked, its contents remain the same, even if jumps are made to other locations in the code. To record any successive jumps, KScope2 creates a new history page, which becomes the active one. A locked history page can also be activated by unlocking it. However, there can only be one unlocked history page at any given time (the active one), which means that unlocking one history page locks the previously unlocked one.

Navigational commands (**Go → Next Position** and **Go → Previous Position**) always apply to the active history page. This is usually the unlocked history page, but may also be a locked one. This happens after the active page is locked, and before a new page is created due to a jump in the code. Other locked pages can still be used by manually selecting location records from these pages. Such a selection will move the editing cursor to the appropriate location, and hence add an entry in the active history page.

As with query pages, locked history pages are saved when a project is closed, and restored when it is opened. They also come back after KScope2 has ended unexpectedly, as they were when the project was last closed.
