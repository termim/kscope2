# Designer forms → Qt 6

How the "Designer forms port" milestone converted the 20 Qt 3 Designer forms of 1.6.2 to
the Qt 6 `.ui` format and moved every class built on a form to the `Ui::` pattern. The
conversion is reproducible from the `v1.6.2` tag, the KDE 3 widgets in the forms are
replaced by small Qt-only widgets with the measured KDE 3 behaviour, and the form
strings stay in the gettext catalogue.

## Scope

| What                                                                                         | State after this milestone                                        |
|----------------------------------------------------------------------------------------------|-------------------------------------------------------------------|
| `src/*.ui` (20 forms)                                                                        | Qt 6 format, no Qt 3 or KDE class; generated in the default build |
| `src/welcomedlg.ui`                                                                          | Renamed `src/welcomelayout.ui` (class `WelcomeLayout`)            |
| `UrlRequester`, `HistoryCombo`                                                               | New, compiled in `kscope_ported`                                  |
| `CscopeMsgDlg`, `NewProjectDlg` + `AutoCompletionDlg`, `ScanProgressDlg`, `SearchResultsDlg` | Ported; compiled in `kscope_ported`                               |
| `WelcomeDlg` (new thin class)                                                                | Compiled in `kscope_ported`; `kscope.cpp` unchanged               |
| 14 other form classes                                                                        | On `Ui::` classes, but still blocked by unported code (below)     |

The 14 converted but uncompiled classes and what still blocks them (first blockers
from the recount in [building.md](building.md); later errors are not counted):

| Class             | Remaining blockers                                        | Milestone                                    |
|-------------------|-----------------------------------------------------------|----------------------------------------------|
| `BookmarksDlg`    | `QueryView` (`QListView`)                                 | Item views port                              |
| `CallTreeDlg`     | `klocale.h`, `KFileDialog`, `GraphWidget`, `TreeWidget`   | Call graph port, Item views port             |
| `FileView`        | `KFileDialog`, `KFileTreeBranch` code on the `QTreeView`  | Item views port                              |
| `GraphPrefDlg`    | `PreferencesDlg` (`KDialogBase`), `Config()`              | Configuration & preferences                  |
| `MakeDlg`         | `klocale.h`, `QueryView` error list                       | Item views port, i18n                        |
| `OpenProjectDlg`  | `kscopeconfig.h` (`KDockWidget`)                          | Configuration & preferences                  |
| `PrefColor`       | `KColorDialog`, `QListViewItem` items                     | Configuration & preferences, Item views port |
| `PrefFont`        | `KFontDialog`, `QListViewItem` items                      | Configuration & preferences, Item views port |
| `PrefFrontend`    | `KStandardDirs`                                           | Configuration & preferences                  |
| `PrefOpt`         | `kscopeconfig.h` (`KDockWidget`)                          | Configuration & preferences                  |
| `ProjectFilesDlg` | `klocale.h`, `KFileDialog`, `QListView` items of the list | Item views port                              |
| `QueryViewDlg`    | `QueryView` (`QListView`)                                 | Item views port                              |
| `QueryWidget`     | `klocale.h`, `KAction`, `QPopupMenu`, `TabWidget`         | Main window & actions, Item views port       |
| `SymbolDlg`       | `klocale.h`, `QListViewItem` items of the hint list       | Item views port                              |

## Conversion

The committed forms are exactly what the converter produces:

```sh
tools/forms/convert-qt3-forms.sh src            # rewrite src/*.ui in place
tools/forms/convert-qt3-forms.sh /tmp/forms     # or convert elsewhere and compare:
for f in src/*.ui; do cmp "$f" "/tmp/forms/$(basename "$f")"; done
```

`convert-qt3-forms.sh <out-dir>`:

1. extracts `src/*.ui` from the `v1.6.2` tag (`git archive`);
2. runs Qt 4 `uic3 -convert` on every form in the `kscope-reference:1.6.2` image
   (built by `tools/reference/run.sh --build`); `qt4-dev-tools` is installed from
   `archive.debian.org` on each run, so the converter needs network access;
3. runs `tools/forms/fixup-forms.py` on each result (Python 3, standard library only;
   the same input always gives byte-identical output);
4. writes `welcomedlg.ui` as `welcomelayout.ui`, and reports the connections moved out of
   the forms on stdout (or in `<out-dir>/moved-connections.txt` when `<out-dir>` is not
   `src/`).

Exit status: 0 success, 1 usage, 2 Docker or the image is missing, other values a
failed step. `uic3` prints two expected notices (`WordBreak`, `paletteBackgroundColor`);
the fixup rules below handle both.

### Fixup rules

Applied in this order:

| Rule                | Change                                                                                                                                            |
|---------------------|---------------------------------------------------------------------------------------------------------------------------------------------------|
| 1. Widget classes   | See the class table below                                                                                                                         |
| 2. Properties       | Removed where the new class has none (table below)                                                                                                |
| 3. `WordBreak`      | Removed from `alignment` sets; the widget gets `wordWrap = true`                                                                                  |
| 4. Duplicate names  | Unnamed pages get unique names (table below)                                                                                                      |
| 5. Welcome form     | Class and top widget `WelcomeDlg` → `WelcomeLayout` (also in its connections)                                                                     |
| 6. Custom widgets   | Entries of replaced classes removed; `<pixmap>`, `<sizehint>`, `<sizepolicy>` dropped; `HistoryCombo` and `UrlRequester` entries added where used |
| 7. Removed sections | `<includes>`, `<images>` (Designer palette icons only), `<pixmapfunction>`, `<slots>`                                                             |
| 8. Connections      | Only the simple dialog connections stay (see [Connections](#connections)); the others are reported                                                |

| Qt 3 / KDE class (`uic3` output) | Qt 6 class                                                         |
|----------------------------------|--------------------------------------------------------------------|
| `Q3ListView`                     | `QTreeWidget` (columns kept; `clickable`, `resizable` dropped)     |
| `Q3ListBox`                      | `QListWidget`                                                      |
| `Q3GroupBox`                     | `QGroupBox`                                                        |
| `Q3ButtonGroup`                  | `QGroupBox`, `flat` when the frame shape was `NoFrame`             |
| `Q3WidgetStack`                  | `QStackedWidget`                                                   |
| `Q3TextEdit`                     | `QPlainTextEdit` if `textFormat` was `PlainText`, else `QTextEdit` |
| `KTextBrowser`                   | `QTextBrowser`                                                     |
| `KFileTreeView`                  | `QTreeView` (model set in code by the Item views port)             |
| `KHistoryCombo`                  | `HistoryCombo`                                                     |
| `KURLRequester`                  | `UrlRequester`                                                     |

| Resulting class               | Properties removed                                                            |
|-------------------------------|-------------------------------------------------------------------------------|
| `QGroupBox`                   | `frameShape`, `frameShadow`, `lineWidth`, `exclusive`, `radioButtonExclusive` |
| `QTreeWidget`                 | `resizeMode`                                                                  |
| `QPlainTextEdit`, `QTextEdit` | `textFormat`, `autoFormatting`                                                |
| `QTextBrowser`                | `paletteBackgroundColor` (restored in `WelcomeDlg`), `textFormat`             |
| `HistoryCombo`                | `insertionPolicy`                                                             |

| Form                  | Old name     | New names, in document order                      |
|-----------------------|--------------|---------------------------------------------------|
| `calltreelayout.ui`   | `WStackPage` | `m_pGraphPage`, `m_pCalledPage`, `m_pCallingPage` |
| `fileviewlayout.ui`   | `tab`        | `m_pFileListPage`, `m_pFileTreePage`              |
| `makelayout.ui`       | `tab`        | `m_pOutputPage`, `m_pErrorsPage`                  |
| `newprojectlayout.ui` | `tab`        | `m_pDetailsPage`, `m_pFileTypesPage`              |
| `newprojectlayout.ui` | `TabPage`    | `m_pOptionsPage`, `m_pAdvancedPage`               |

All other object names are unchanged, so code that uses form members keeps its names.

## Connections

Connections kept in the forms (signal → slot of a Qt class):

| Form          | Kept connections                                                         |
|---------------|--------------------------------------------------------------------------|
| `bookmarks`   | close button `clicked()` → `reject()`                                    |
| `graphpref`   | OK `clicked()` → `accept()`, Cancel `clicked()` → `reject()`             |
| `make`        | close button `clicked()` → `close()`                                     |
| `newproject`  | 5 check boxes `toggled(bool)` → `setEnabled(bool)` / `setDisabled(bool)` |
| `openproject` | Open `clicked()` → `accept()`, Cancel `clicked()` → `reject()`           |
| `queryview`   | OK `clicked()` → `accept()`, Cancel `clicked()` → `reject()`             |
| `welcome`     | close button `clicked()` → `accept()`                                    |

The 24 connections moved to the constructors, as pointer-to-member `connect()` calls
with Qt 6 signals:

| Form          | Qt 3 connection (form)                                                       | Qt 6 connection (constructor)                                                     |
|---------------|------------------------------------------------------------------------------|-----------------------------------------------------------------------------------|
| `calltree`    | `m_pSaveButton.clicked()` → `slotSaveClicked()`                              | `QToolButton::clicked` → `CallTreeDlg::slotSaveClicked`                           |
| `calltree`    | `m_pZoomInButton.clicked()` → `slotZoomInClicked()`                          | `QToolButton::clicked` → `CallTreeDlg::slotZoomInClicked`                         |
| `calltree`    | `m_pZoomOutButton.clicked()` → `slotZoomOutClicked()`                        | `QToolButton::clicked` → `CallTreeDlg::slotZoomOutClicked`                        |
| `calltree`    | `m_pRotateButton.clicked()` → `slotRotateClicked()`                          | `QToolButton::clicked` → `CallTreeDlg::slotRotateClicked`                         |
| `calltree`    | `m_pPrefButton.clicked()` → `slotPrefClicked()`                              | `QToolButton::clicked` → `CallTreeDlg::slotPrefClicked`                           |
| `calltree`    | `m_pViewGroup.clicked(int)` → `slotViewChanged(int)`                         | `QButtonGroup::idClicked` (new `m_pViewButtons`) → `CallTreeDlg::slotViewChanged` |
| `calltree`    | `m_pViewGroup.clicked(int)` → `m_pStack.raiseWidget(int)`                    | `QButtonGroup::idClicked` → `QStackedWidget::setCurrentIndex`                     |
| `graphpref`   | `m_pColorButton.clicked()` → `slotColorClicked()`                            | `QPushButton::clicked` → `GraphPrefDlg::slotColorClicked`                         |
| `graphpref`   | `m_pFontButton.clicked()` → `slotFontClicked()`                              | `QPushButton::clicked` → `GraphPrefDlg::slotFontClicked`                          |
| `make`        | `m_pMakeButton.clicked()` → `slotMake()`                                     | `QPushButton::clicked` → `MakeDlg::slotMake`                                      |
| `make`        | `m_pStopButton.clicked()` → `slotStop()`                                     | `QPushButton::clicked` → `MakeDlg::slotStop`                                      |
| `make`        | `m_pCommandHistory.returnPressed()` → `slotMake()`                           | `HistoryCombo::returnPressed` → `MakeDlg::slotMake`                               |
| `newproject`  | `m_pAddButton.clicked()` → `slotAddType()`                                   | `QPushButton::clicked` → `NewProjectDlg::slotAddType`                             |
| `newproject`  | `m_pRemoveButton.clicked()` → `slotRemoveType()`                             | `QPushButton::clicked` → `NewProjectDlg::slotRemoveType`                          |
| `newproject`  | `m_pAvailTypesList.highlighted(QString)` → `slotAvailTypesChanged(QString)`  | `QListWidget::currentTextChanged` → `NewProjectDlg::slotAvailTypesChanged`        |
| `openproject` | `m_pRemoveButton.clicked()` → `slotRemoveRecent()`                           | `QPushButton::clicked` → `OpenProjectDlg::slotRemoveRecent`                       |
| `openproject` | `m_pRecentList.highlighted(item)` → `slotSelectRecent(item)`                 | `QListWidget::currentItemChanged` → `OpenProjectDlg::slotSelectRecent`            |
| `openproject` | `m_pRecentList.doubleClicked(item)` → `slotOpenRecent(item)`                 | `QListWidget::itemActivated` → `OpenProjectDlg::slotOpenRecent` (one connection)  |
| `openproject` | `m_pRecentList.returnPressed(item)` → `slotOpenRecent(item)`                 | (same `itemActivated` connection)                                                 |
| `openproject` | `m_pProjPathRequester.urlSelected(QString)` → `slotProjectSelected(QString)` | `UrlRequester::urlSelected` → `OpenProjectDlg::slotProjectSelected`               |
| `prefcolor`   | `m_pList.doubleClicked(item)` → `slotItemSelected(item)`                     | `QTreeWidget::itemActivated` → `PrefColor::slotItemSelected` (one connection)     |
| `prefcolor`   | `m_pList.returnPressed(item)` → `slotItemSelected(item)`                     | (same `itemActivated` connection)                                                 |
| `preffont`    | `m_pList.doubleClicked(item)` → `slotItemSelected(item)`                     | `QTreeWidget::itemActivated` → `PrefFont::slotItemSelected` (one connection)      |
| `preffont`    | `m_pList.returnPressed(item)` → `slotItemSelected(item)`                     | (same `itemActivated` connection)                                                 |

The `calltree` view buttons (ids 0, 1, 2 = graph, called tree, calling tree, the page
order of `m_pStack`) are grouped by a `QButtonGroup` built in code, because a
`QGroupBox` has no button ids.

## Replacement widgets

Both live in the app module (`src/urlrequester.h/.cpp`, `src/historycombo.h/.cpp`),
use only Qt and `KLocalizedString`, and keep the KDE 3 API names KScope uses, except
`setURL()` → `setUrl()` and `setMode(KFile::Directory…)` →
`setMode(UrlRequester::Directory)`.

### UrlRequester (for KURLRequester)

A `QLineEdit` with a `QToolButton` that opens a Qt file dialog.

| API                                 | Behaviour                                                               |
|-------------------------------------|-------------------------------------------------------------------------|
| `setUrl(s)`                         | Sets the line edit text as given                                        |
| `url()`                             | `expandPath(text)`                                                      |
| `mode()`, `setMode(File/Directory)` | Default `File`; selects `getOpenFileName` or `getExistingDirectory`     |
| `filter()`, `setFilter(s)`          | Qt name filter of the file dialog (`"cscope.proj"` in Open Project)     |
| `lineEdit()`, `button()`            | The two child widgets                                                   |
| `selectUrl(s)` (slot)               | Sets the text and emits `urlSelected(s)`, as the dialog does on success |
| `textChanged(s)` (signal)           | Raw line-edit text, not expanded                                        |
| `urlSelected(s)` (signal)           | A path was chosen in the dialog (not emitted on cancel)                 |

The dialog starts in the current path if it is a directory, else in its parent
directory if that exists and the text is not empty, else in the home directory. KDE 3's
`ExistingOnly | LocalOnly` flags are implicit: Qt file dialogs return existing local
paths only.

`expandPath()` reproduces `KURLRequester::url()` of KDE 3.5, measured in the reference
image with `HOME=/root`:

| `KURLRequester` call                       | Result                                        |
|--------------------------------------------|-----------------------------------------------|
| default `mode()`                           | `25` = File \| ExistingOnly \| LocalOnly      |
| `setURL("~/x")`; `url()`                   | `/root/x`                                     |
| `setURL("~")`; `url()`                     | `/root`                                       |
| `setURL("~root/x")`; `url()`               | `/root/x` (home of user `root`)               |
| `setURL("$HOME/y")`; `url()`               | `/root/y`                                     |
| `setURL("$HOME")`; `url()`                 | `/root`                                       |
| `setURL("${HOME}/z")`; `url()`             | `${HOME}/z` (unchanged)                       |
| `setURL("$NOPE/x")` (unset); `url()`       | `$NOPE/x` (unchanged)                         |
| `setURL("a/$HOME/b")`; `url()`             | `a/$HOME/b` (only a leading variable expands) |
| `setURL("/x/~/y")`; `url()`                | `/x/~/y` (only a leading `~` expands)         |
| `setURL("file:/etc/d")`, `"file:///etc/e"` | `/etc/d`, `/etc/e`                            |
| `"/a//b/"`, `"rel/c"`, `"  sp "`           | unchanged (no cleaning, no trimming)          |

An unknown `~user` is also left unchanged.

### HistoryCombo (for KHistoryCombo)

An editable `QComboBox` with `maxCount() = 50` and insert policy `NoInsert`: items are
added only by `addToHistory()`.

| API                                             | Behaviour                                                                                                                                                |
|-------------------------------------------------|----------------------------------------------------------------------------------------------------------------------------------------------------------|
| `addToHistory(s)`                               | Empty ignored; with duplicates off the first equal item is removed; `s` goes on top and becomes the current text; the oldest items beyond 50 are dropped |
| `historyItems()`                                | Item texts, newest first                                                                                                                                 |
| `setHistoryItems(list)`                         | Keeps the last 50 entries in order; current text becomes empty                                                                                           |
| `duplicatesEnabled()`, `setDuplicatesEnabled()` | Default `true`                                                                                                                                           |
| `returnPressed()` (signal)                      | Return pressed in the line edit                                                                                                                          |
| `setCurrentText()`, `currentText()`             | From `QComboBox`; items unchanged                                                                                                                        |

KDE 3.5 `KHistoryCombo`, measured in the reference image:

| `KHistoryCombo` call sequence                            | Items (top first) / state                                                 |
|----------------------------------------------------------|---------------------------------------------------------------------------|
| defaults                                                 | `maxCount 50`, editable, duplicates enabled, insertion policy NoInsertion |
| `addToHistory` a, b, a, `""`                             | `a b a`; current text `a`; empty string ignored                           |
| then `setDuplicatesEnabled(false)`, `addToHistory("b")`  | `b a a` (existing `b` removed, new one on top)                            |
| `setHistoryItems(a b a c)`, dup off, `addToHistory("a")` | `a b a c` (first `a` removed, `a` on top)                                 |
| 55 × `addToHistory("nI")`                                | 50 items, top `n54`, bottom `n5` (oldest dropped)                         |
| `setHistoryItems(x y x z)`                               | `x y x z`; current text empty                                             |
| `setHistoryItems(s0 … s59)`                              | 50 items, bottom `s59` (first 10 dropped)                                 |
| `setCurrentText("typed")`                                | items unchanged; current text `typed`                                     |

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

- The base is the form's top widget class: `QDialog` (12 forms) or `QWidget` (8 forms:
  `calltree`, `fileview`, `make`, `prefcolor`, `preffont`, `preffrontend`, `prefopt`,
  `querywidget`). The `Ui::` class is inherited publicly, so other classes keep using
  form members (for example `PreferencesDlg` reads `m_pPrefFrontend->m_pCtagsURL`).
- The Qt 3 `const char* szName` parameter (and `FileView`'s `WFlags`) is gone; no
  caller passed it.
- Dialogs that 1.6.2 created modal call `setModal(true)`: `BookmarksDlg`,
  `GraphPrefDlg`, `SearchResultsDlg`, `SymbolDlg` (`QueryViewDlg` already did).
- `SymbolDlg` calls `setupUi()` in its member initialiser list, because
  `CscopeProgress m_progress` stores the hint list pointer when it is constructed. In
  1.6.2 the base form class had created the widgets before that point.
- Form slots lose their Qt 3 `virtual`; overridden `QDialog` slots get `override`.
- Ported files drop their trailing `#include "<name>.moc"` (AUTOMOC handles the
  headers); unported files keep it until their milestone compiles them.

Qt 3 window flags:

| Qt 3                                                      | Qt 6                                                                                                           |
|-----------------------------------------------------------|----------------------------------------------------------------------------------------------------------------|
| `WStyle_Customize \| WStyle_NormalBorder \| WStyle_Title` | `Qt::Window \| Qt::CustomizeWindowHint \| Qt::WindowTitleHint` (title bar, no minimise/maximise/close buttons) |
| `WDestructiveClose`                                       | `setAttribute(Qt::WA_DeleteOnClose)`                                                                           |

API mapping for form widgets whose class changed:

| Form widget (old → new)             | Qt 3 call / signal                                 | Qt 6 replacement                                                                          |
|-------------------------------------|----------------------------------------------------|-------------------------------------------------------------------------------------------|
| any dialog                          | `setCaption(s)`                                    | `setWindowTitle(s)`                                                                       |
| `QListBox` → `QListWidget`          | `insertItem(s)`                                    | `addItem(s)`                                                                              |
|                                     | `text(i)`                                          | `item(i)->text()`                                                                         |
|                                     | `currentItem()` (index)                            | `currentRow()`                                                                            |
|                                     | `currentText()`                                    | `currentItem()->text()` (after a `-1` check)                                              |
|                                     | `selectedItem()`                                   | `currentItem()` (single selection)                                                        |
|                                     | `removeItem(i)`                                    | `delete takeItem(i);`                                                                     |
|                                     | `findItem(s, CaseSensitive \| ExactMatch) != NULL` | `!findItems(s, Qt::MatchExactly \| Qt::MatchCaseSensitive).isEmpty()`                     |
|                                     | `highlighted(const QString&)`                      | `currentTextChanged(const QString&)`                                                      |
|                                     | `highlighted(QListBoxItem*)`                       | `currentItemChanged(QListWidgetItem*, QListWidgetItem*)`                                  |
|                                     | `doubleClicked(item)` + `returnPressed(item)`      | `itemActivated(QListWidgetItem*)`                                                         |
| `QListView` → `QTreeWidget`         | `doubleClicked(item)` + `returnPressed(item)`      | `itemActivated(QTreeWidgetItem*, int)`                                                    |
|                                     | `selectionChanged(QListViewItem*)`                 | `currentItemChanged(QTreeWidgetItem*, QTreeWidgetItem*)`                                  |
|                                     | `doubleClicked(item)` alone                        | `itemDoubleClicked(QTreeWidgetItem*, int)`                                                |
| `QButtonGroup` (call tree views)    | `setButton(n)`, `selectedId()`, `clicked(int)`     | code-built `QButtonGroup`: `button(n)->setChecked(true)`, `checkedId()`, `idClicked(int)` |
| `QWidgetStack` → `QStackedWidget`   | `raiseWidget(n)`                                   | `setCurrentIndex(n)`                                                                      |
| `QTextEdit` → `QPlainTextEdit`      | `append(s)`, `setText(s)`, `text()`                | `appendPlainText(s)`, `setPlainText(s)`, `toPlainText()`                                  |
| `QTextEdit` (rich, `m_pScriptText`) | `insert(s)`                                        | `insertPlainText(s)`                                                                      |
| `KTextBrowser` → `QTextBrowser`     | `setNotifyClick(true)`, `urlClick(const QString&)` | `setOpenLinks(false)`, `anchorClicked(const QUrl&)` → slot gets `url.toString()`          |
| `KURLRequester` → `UrlRequester`    | `setURL(s)`, `setMode(KFile::Directory…)`          | `setUrl(s)`, `setMode(UrlRequester::Directory)`                                           |
| `KHistoryCombo` → `HistoryCombo`    | `returnPressed()`                                  | `HistoryCombo::returnPressed`                                                             |
| `QComboBox`                         | `setCurrentItem(n)`, `currentItem()`               | `setCurrentIndex(n)`, `currentIndex()`                                                    |
| `QButtonGroup` → `QGroupBox`        | `((QWidget*)m_pHintGroup)->hide()`                 | `m_pHintGroup->hide()`                                                                    |

Item-class code (`QListViewItem` subclasses, `firstChild()`, column modes) is left for
the Item views port. See also the core-type rules in
[qt3-core-types.md](qt3-core-types.md).

## i18n

`src/CMakeLists.txt` generates the forms with `ki18n_wrap_ui` (KF6 I18n), so every
form string in the generated `ui_*.h` goes through `tr2i18n()` and the gettext domain,
not `QCoreApplication::translate`. The strings are those of 1.6.2, so they still match
`po/kscope.pot`. `forms-format` fails if a generated header lacks `tr2i18n`.

## Behaviour changes

- **File dialogs** are Qt's (`QFileDialog`), not KDE 3's (ADR-0001 avoids KIO). The
  selected path and cancel behave as before.
- **Activation:** lists that reacted to double click and Enter now use
  `itemActivated`; on platforms configured for single-click activation one click
  activates an item.
- **History combos** never insert typed text on Enter (`NoInsert`). The 1.6.2 symbol
  combo had `insertionPolicy AtTop`, but `SymbolDlg` already adds the symbol with
  `addToHistory()`.
- **Message boxes** in the ported dialogs are `QMessageBox::critical()` with the
  dialog as parent and the title "Error" (1.6.2: `KMessageBox::error(0, …)`); the
  texts are unchanged.
- **Welcome page** text is forced black on white, so it stays readable with dark
  themes (1.6.2 set only the white background).

## Logging

| Category                     | Where                              | What                                                                               |
|------------------------------|------------------------------------|------------------------------------------------------------------------------------|
| `kscope.app.urlrequester`    | `UrlRequester`                     | Mode/filter, dialog start/result/cancel, expansion fallbacks                       |
| `kscope.app.historycombo`    | `HistoryCombo`                     | Items added (new count), history set (kept count)                                  |
| `kscope.app.welcome`         | `WelcomeDlg`                       | Construction                                                                       |
| `kscope.query.cscopemsg`     | `CscopeMsgDlg`                     | Size of each message                                                               |
| `kscope.query.searchresults` | `SearchResultsDlg`                 | Accepted settings                                                                  |
| `kscope.project`             | `NewProjectDlg`, `ScanProgressDlg` | Dialog mode, types added/removed, rejected input, accept, scan progress and cancel |

All default to `QtInfoMsg`, so the `qCDebug` traces are off. To see them:

```sh
QT_LOGGING_RULES="kscope.app.*=true;kscope.project=true" kscope
```

## Tests

| Test           | Label  | File                             | What it checks                                                                                                                                                                                                                             |
|----------------|--------|----------------------------------|--------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `forms-format` | `port` | `tests/port/check-forms.sh`      | 20 forms, `welcomelayout.ui`, no Qt 3 / KDE classes or images, unique widget names, `uic` without messages, 20 generated headers with `tr2i18n`                                                                                            |
| `formwidgets`  | `port` | `tests/port/tst_formwidgets.cpp` | `expandPath` rows and the history rules from the KDE 3 tables above                                                                                                                                                                        |
| `forms`        | `port` | `tests/port/tst_forms.cpp`       | 14 forms set up through `Ui::` (key widgets, no Qt 3 / KDE classes), kept connections, `NewProjectDlg` round trip, types, properties and accept, `SearchResultsDlg` persistence, `ScanProgressDlg` threshold, `CscopeMsgDlg`, `WelcomeDlg` |

The two Qt Tests run on the `offscreen` platform and need no display.

```sh
ctest --test-dir build -R "forms|formwidgets" --output-on-failure
```

## See also

- [Building the Qt 6 port](building.md): `ki18n_wrap_ui`, the ported library, all tests
- [KDE 3 API inventory](kde-api-inventory.md): the form widgets and their replacements
- [ADR-0001: Target stack](adr-0001-target-stack.md): the widget replacement decisions
