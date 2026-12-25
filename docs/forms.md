# Forms and dialogs

KScope2 has 26 Qt Designer forms, `src/<module>/*.ui`, each in the directory of the class
that uses it. That class inherits the generated `Ui::` class. The generated `ui_*.h` are
all in the build directory of `src/`, so they are included without a directory. In a
form, the header of a custom widget names the module, too:
`<header location="local">app/urlrequester.h</header>`.

## Dialog pattern

```cpp
// xdlg.h
#include <QDialog>
#include "ui_xlayout.h"

class XDlg : public QDialog, public Ui::XLayout
{
	Q_OBJECT

public:
	explicit XDlg(QWidget* pParent = nullptr);
};

// xdlg.cpp
XDlg::XDlg(QWidget* pParent) : QDialog(pParent)
{
	setupUi(this);
	connect(m_pOKButton, &QPushButton::clicked, this, &QDialog::accept);
}
```

- The base class is that of the form: `QDialog` (17 forms) or `QWidget` (9 forms:
  `calltree`, `classtree`, `fileview`, `findbar`, `make`, `preffont`, `preffrontend`,
  `prefopt` and `querywidget`).
- The `Ui::` class is inherited publicly, because other classes use some widgets of a
  form. For example, `PreferencesDlg` reads `m_pPrefFrontend->m_pCtagsURL`.
- A form contains only connections between Qt classes, such as a Cancel button to
  `reject()`. Connections to KScope2's own slots are made in the constructor, where the
  compiler checks them.
- Forms contain only Qt classes, `HistoryCombo` and `UrlRequester`. Every widget has a
  unique name. The test `forms-format` checks both.
- A button that shows only an icon or "..." has an `accessibleName`, usually the text of
  its tooltip. Without it, a screen reader reads the hidden text or nothing. The test
  `forms` checks these buttons.
- `SymbolDlg` calls `setupUi()` in its member initialiser list, because its
  `CscopeProgress` member needs a widget of the form when it is constructed.
- The view buttons of the call tree and class hierarchy windows belong to a
  `QButtonGroup` that is created in code; their ids are the page numbers of the stack.
- The order of the types in the list of `SymbolDlg` is that of its enumeration. Change
  both together.
- `SearchResultsDlg` is the filter dialogue. It keeps the type and both check boxes for
  the next time, and the texts of earlier filters until the project is closed. `filter()`
  returns the filter as it is typed now, or nothing if it is empty or invalid. The order
  of the columns in its list is that of `QueryView`, with All at the end
  ([filters](item-views.md#behaviour)).
- `FindBar` is a widget on the form of `MakeDlg`. Both share the shortcut letters of one
  window, so check them together, also in the translations.
- `MissingFilesDlg` shows missing and new files of the project. It is used in two ways,
  with different titles: modal while a project opens (`ProjectCheck`), and not modal after
  a build (`CscopeRun`). `setFiles()` draws the text and shows only the buttons that have
  something to do. These only emit `removeMissingRequested()` and `addNewRequested()`;
  `KScope` changes the project and calls `setFiles()` again
  ([details](main-window.md#check-of-the-file-list)). Without files, `setFiles()` closes
  the window; it never opens it.
- `FileQuestionDlg` asks the questions of Update in the Project Files dialogue, with the
  files behind Show Details. It replaces a `QMessageBox`, which sets a fixed size for
  itself each time it is shown or its details are toggled, so that a long list could not
  be read. `exec()` returns `Accepted` for Yes.
- `CscopeMsgDlg` opens with each message of cscope. `clear()` empties and hides it before
  the next build.
- `ScanProgressDlg` does not show itself, so that `exec()` can make it modal. The caller
  decides between `exec()` and `show()`.
- A checkable `QGroupBox` disables its children while it is not checked, also when it is
  shown. `UpdateDirDlg` enables its lists again, so that the user can scroll them before
  deciding.
- `LoadErrorDlg` lists the saved pages that could not be loaded and deletes the checked
  files with `SessionFile::remove()`. A file that cannot be deleted has no check state, so
  that Qt draws no checkbox, and shows the reason. `autoDefault` is off for the button
  that deletes, so that Enter never does it. `adjustSize()` fits the dialogue when the
  details are shown or hidden; Qt would not make it smaller again.
- Lists react to `itemActivated`. This is Enter and a double click, or a single click if
  the desktop is configured so.

The strings of the forms are translated with gettext, as `ki18n_wrap_ui` generates calls
of `tr2i18n()`. `tools/i18n/messages.sh` extracts them
([details](packaging.md#translations)).

## UrlRequester

A line edit with a button that opens a file dialogue (`src/app/urlrequester.h`), and with
a [completion list](#completion-of-paths).

| Function or signal        | Behaviour                                                                               |
|---------------------------|-----------------------------------------------------------------------------------------|
| `setUrl(s)`               | Sets the text as given                                                                  |
| `url()`                   | The text, expanded by `expandPath()`                                                    |
| `setMode(File/Directory)` | Selects what the file dialogue and the list offer; the default is `File`                |
| `setFilter(s)`            | The name filter of the file dialogue; the list ignores it                               |
| `lineEdit()`, `button()`  | The two child widgets                                                                   |
| `selectUrl(s)`            | Sets the text and emits `urlSelected()`, as the file dialogue does                      |
| `textChanged(s)`          | The text was changed; it is not expanded                                                |
| `urlSelected(s)`          | A path was chosen in the file dialogue, or an entry of the kind of the mode in the list |

The file dialogue starts in the current path if that is a directory, else in its parent
directory, else in the home directory. The line edit is the focus proxy. The widget also
sets a focus policy: without one, `QWidget::setTabOrder()` ignores it.

`expandPath()` expands only the start of the path:

| Text                               | Result, with `HOME=/root`                                 |
|------------------------------------|-----------------------------------------------------------|
| `~`, `~/x`                         | `/root`, `/root/x`                                        |
| `~root/x`                          | `/root/x`; an unknown user name is left unchanged         |
| `$HOME`, `$HOME/y`                 | `/root`, `/root/y`; an unknown variable is left unchanged |
| `file:/etc/d`, `file:///etc/e`     | `/etc/d`, `/etc/e`                                        |
| `${HOME}/z`, `a/$HOME/b`, `/x/~/y` | Unchanged                                                 |
| `/a//b/`, `rel/c`, `"  sp "`       | Unchanged: paths are neither cleaned nor trimmed          |

### Completion of paths

`PathCompleter` (`src/app/pathcompleter.h`) is a `QCompleter` on a `QFileSystemModel`,
which reads directories in its own thread. It offers the entries of the directory while
the user types; a text set by the program opens no list.

| Typed text                                    | List                                                       |
|-----------------------------------------------|------------------------------------------------------------|
| `/usr/l`, `~/a`, `~user/a`, `$VAR/a`          | The matching entries; a choice keeps the typed start       |
| `file:/usr/l`, `/usr/../usr/l`, `/usr//l`     | The matching entries; a choice gives a plain, cleaned path |
| `~/.`                                         | Hidden entries. They are offered only after a typed dot    |
| `~`, `$VAR`, `rel/c`, unknown users and paths | None                                                       |

The mode `Directory` offers directories only, the mode `File` directories and all files.

- Down writes the highlighted path into the field at once. Enter or a click chooses it.
  Tab and Escape close the list and keep the text. They do not choose an entry, so
  `urlSelected()` is not emitted.
- `urlSelected()` is not emitted for a directory in the mode `File`, as that is only a
  step on the way to a file. The signal comes from a queued connection, because
  `QLineEdit` writes the chosen text after the slots that are connected directly.
- `PathCompleter` makes the typed directory the root path of the model and shows the list
  on `directoryLoaded()`, if the field has the focus and neither the text was replaced nor
  the list closed meanwhile.
- A proxy model leaves out hidden entries. The filter of `QFileSystemModel` does not work
  here: it keeps showing a hidden directory that was the root path, or above it.

`OpenProjectDlg` replaces a `cscope.proj` file by its directory: in the field on
`urlSelected()`, and in `getPath()` for a path that was typed or left with Tab. It returns
any other file unchanged, as KScope2 opens it as a `cscope.out` database.

## HistoryCombo

An editable combo box with a history of up to 50 entries (`src/app/historycombo.h`).

| Function or signal        | Behaviour                                                                                                                                                               |
|---------------------------|-------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `addToHistory(s)`         | Puts `s` on top and makes it the current text. An empty text is ignored. Without duplicates, the first equal entry is removed. The oldest entries beyond 50 are dropped |
| `historyItems()`          | The entries, newest first                                                                                                                                               |
| `setHistoryItems(list)`   | Keeps the last 50 entries in their order; the current text becomes empty                                                                                                |
| `setDuplicatesEnabled(b)` | The default is `true`                                                                                                                                                   |
| `returnPressed()`         | Return was pressed in the line edit                                                                                                                                     |

Only `addToHistory()` adds entries; pressing Return does not. The widget has no completer.
That of `QComboBox` ignores the case and completes in place, so that typing `count` after
a query for `count_items` would query `count_items` again. `MakeDlg` sets its own
completer for the Command field, which shows a list and changes the text only when an
entry is chosen.

## Logging

| Category                      | Messages                                                                    |
|-------------------------------|-----------------------------------------------------------------------------|
| `kscope.app.urlrequester`     | Mode and filter, file dialogue, completion                                  |
| `kscope.app.historycombo`     | Entries added, history set                                                  |
| `kscope.app.welcome`          | Clicked links of the Welcome message                                        |
| `kscope.app.loaderror`        | Saved pages that can be deleted or not, numbers of deleted and failed files |
| `kscope.query.cscopemsg`      | Size of each message, messages cleared                                      |
| `kscope.query.searchresults`  | Changes and accepted settings of the filter dialogue                        |
| `kscope.project`              | The New Project and Scan Progress dialogues                                 |
| `kscope.project.missingfiles` | Numbers of missing and new files shown                                      |
| `kscope.project.open`         | Recent projects, `cscope.proj` replaced by its directory                    |

## Tests

| Test           | Source                      | Checks                                                                                                                                                                                                                                                                                          |
|----------------|-----------------------------|-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `forms-format` | `tests/check-forms.sh`      | Allowed classes, unique names, no messages from `uic`, `tr2i18n()` in the headers                                                                                                                                                                                                               |
| `formwidgets`  | `tests/tst_formwidgets.cpp` | `expandPath()`, the completion and the history rules above                                                                                                                                                                                                                                      |
| `forms`        | `tests/tst_forms.cpp`       | The forms and their connections, `NewProjectDlg`, `SearchResultsDlg`, `ScanProgressDlg`, `CscopeMsgDlg`, `MissingFilesDlg`, `FileQuestionDlg`, `WelcomeDlg`, `ImageViewerDlg`, `UpdateDirDlg`, `LoadErrorDlg`, `FindBar`, the shortcut letters of the Make window, the path of `OpenProjectDlg` |

## See also

- [Building and testing](building.md): how the forms are built
- [Lists and query pages](item-views.md): the lists on the forms
- [Configuration](configuration.md): the preferences dialogue
