/***************************************************************************
 *
 * Copyright (C) 2005 Elad Lahav (elad_lahav@users.sourceforge.net)
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 ***************************************************************************/

#include <algorithm>
#include <QAction>
#include <QCoreApplication>
#include <QDomDocument>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFont>
#include <QHBoxLayout>
#include <QMenu>
#include <QMetaMethod>
#include <QSplitter>
#include <QTabWidget>
#include <QUrl>
#include <KActionCollection>
#include <KTextEditor/Document>
#include <KTextEditor/View>
#include "editor/editorpage.h"
#include "editor/markdownpreview.h"

Q_LOGGING_CATEGORY(lcEditorPage, "kscope.editor.page", QtInfoMsg)

namespace
{

/** Smallest width of the tag list, in average characters. */
const int MIN_TAG_LIST_CHARS = 15;

/** Smallest width of the editor, in average characters. */
const int MIN_EDITOR_CHARS = 40;

/** Smallest height of the editor with its status bar, in lines. */
const int MIN_EDITOR_LINES = 8;

/** Smallest width of the preview, in average characters. It is less than that of
	the editor, so that the tag list keeps its width in more windows. */
const int MIN_PREVIEW_CHARS = 20;

/** The name of the font in the configuration of a KTextEditor view. */
const QLatin1String VIEW_FONT("font");

/** Shortest time between the last change of the text and its preview, in ms. */
const int PREVIEW_DELAY = 300;

/** Longest time between the last change of the text and its preview, in ms. */
const int MAX_PREVIEW_DELAY = 5000;

/** The delay as a multiple of the time that the last rendering took. */
const int PREVIEW_DELAY_FACTOR = 4;

/**
 * Converts a display column (tabs expanded to tab stops) into a character
 * column of the given line.
 * @param	sLine		The text of the line
 * @param	nDisplayCol	The 0-based display column
 * @param	nTabWidth	The tab width, in columns
 * @return	The 0-based character column
 */
int realColumn(const QString& sLine, int nDisplayCol, int nTabWidth)
{
	int nCol = 0, i = 0;

	for (; i < sLine.length() && nCol < nDisplayCol; i++) {
		if (sLine.at(i) == QLatin1Char('\t'))
			nCol = (nCol / nTabWidth + 1) * nTabWidth;
		else
			nCol++;
	}

	return i;
}

}

/**
 * Class constructor.
 * @param	pDoc	The document object associated with this page
 * @param	pMenu	A Cscope queries popup menu to use with the editor, or
 *					nullptr to keep the editor's own menu
 * @param	pParent	The parent widget
 */
EditorPage::EditorPage(KTextEditor::Document* pDoc, QMenu* pMenu,
	QTabWidget* pParent) : QWidget(pParent),
	m_pDoc(pDoc),
	m_bOpen(false),
	m_bNewFile(false),
	m_sName(""),
	m_bWritable(true), /* new documents are writable by default */
	m_bReadOnlyMode(defaultPrefs().bReadOnlyMode),
	m_bModified(false),
	m_nLine(0)
{
	QHBoxLayout* pLayout;

	pLayout = new QHBoxLayout(this);
	pLayout->setContentsMargins(0, 0, 0, 0);
	pLayout->setSpacing(0);

	// Set read-only mode, if required
	if (m_bReadOnlyMode)
		m_pDoc->setReadWrite(false);

	// Create the child widgets
	m_pSplit = new QSplitter(this);
	pLayout->addWidget(m_pSplit);
	m_pCtagsList = new CtagsList(m_pSplit);
	m_pViewSplit = new QSplitter(m_pSplit);
	m_pView = m_pDoc->createView(m_pViewSplit);

	// Create code-completion objects (will be deleted by QObject destructor).
	// The view keeps a pointer to the model once a list was shown, so the
	// model is created after the view: children are deleted in creation
	// order, and the view must go first
	m_pCompletion = new SymbolCompletion(this, this);

	// Neither child may collapse when the divider is dragged, or because of
	// stored sizes: only View > Toggle Tag List hides the tag list
	m_pSplit->setChildrenCollapsible(false);
	m_pViewSplit->setChildrenCollapsible(false);
	m_pCtagsList->setMinimumWidth(fontMetrics().averageCharWidth() *
		MIN_TAG_LIST_CHARS);
	m_pView->setMinimumSize(minimumEditorSize(this));
	qCDebug(lcEditorPage) << "minimum sizes: tag list width"
		<< m_pCtagsList->minimumWidth() << "editor" << m_pView->minimumSize();

	// The tag list keeps its size when the page is resized
	m_pSplit->setStretchFactor(0, 0);
	m_pSplit->setStretchFactor(1, 1);

	// Report the sizes chosen by the user: changes by the program, or by a new size
	// of the window, do not emit these signals
	connect(m_pSplit, &QSplitter::splitterMoved, this,
		&EditorPage::slotTagListMoved);
	connect(m_pViewSplit, &QSplitter::splitterMoved, this,
		&EditorPage::slotPreviewMoved);
	m_timerPreview.setSingleShot(true);
	m_timerPreview.setInterval(PREVIEW_DELAY);
	connect(&m_timerPreview, &QTimer::timeout, this,
		&EditorPage::renderPreview);

	// Report the tag list sort order chosen by the user
	connect(m_pCtagsList, &CtagsList::sortOrderChanged, this,
		&EditorPage::tagSortOrderChanged);

	// Perform tasks only when the document has been loaded completely
	connect(m_pDoc, &KTextEditor::Document::completed, this,
		&EditorPage::slotFileOpened);
	connect(m_pDoc, &KTextEditor::Document::canceled, this,
		&EditorPage::slotCanceled);
	connect(m_pDoc, &KTextEditor::Document::aboutToSave, this,
		&EditorPage::slotAboutToSave);

	// Be notified when the text in the editor changes
	connect(m_pDoc, &KTextEditor::Document::textChanged, this,
		&EditorPage::slotTextChanged);
	connect(m_pDoc, &KTextEditor::Document::modifiedChanged, this,
		&EditorPage::slotModifiedChanged);

	// Go to a symbol's line if it is selected in the tag list
	connect(m_pCtagsList, &CtagsList::lineRequested, this,
		&EditorPage::slotGotoLine);

	// Add Ctag records to the tag list
	connect(&m_ctags, &Frontend::dataReady, m_pCtagsList,
		&CtagsList::slotDataReady);

	// Monitor Ctags' operation
	connect(&m_ctags, &Frontend::finished, m_pCtagsList,
		&CtagsList::slotCtagsFinished);

	// Keep the font of the preview equal to that of the text
	connect(m_pView, &KTextEditor::View::configChanged, this,
		&EditorPage::slotViewConfigChanged);

	// Emit a signal whenever the cursor's position changes
	connect(m_pView, &KTextEditor::View::cursorPositionChanged, this,
		&EditorPage::slotCursorPosChange);

	// The main window has its own Bookmarks menu
	removeGoBookmarks();

	// Set the context menu
	if (pMenu)
		m_pView->setContextMenu(pMenu);

	// Report URL drops on the view. KTextEditor has no public signal for
	// them; its view implementation emits dropEventPass()
	const int nSig = m_pView->metaObject()->indexOfSignal(
		QMetaObject::normalizedSignature("dropEventPass(QDropEvent*)"));
	if (nSig >= 0) {
		connect(m_pView, m_pView->metaObject()->method(nSig), this,
			metaObject()->method(metaObject()->indexOfSignal(
			"filesDropped(QDropEvent*)")));
	}
	else {
		qCDebug(lcEditorPage) << "editor view has no dropEventPass signal";
	}
}

/**
 * Class destructor.
 */
EditorPage::~EditorPage()
{
}

/**
 * @param	pWidget	The widget whose font is used
 * @return	The smallest size of an editor, in pixels
 */
QSize EditorPage::minimumEditorSize(const QWidget* pWidget)
{
	const QFontMetrics fm = pWidget->fontMetrics();
	return QSize(fm.averageCharWidth() * MIN_EDITOR_CHARS,
		fm.lineSpacing() * MIN_EDITOR_LINES);
}

/**
 * Sets the editor settings for all pages.
 * Existing pages pick them up in applyPrefs().
 * @param	prefs	The new settings
 */
void EditorPage::setDefaultPrefs(const EditorPrefs& prefs)
{
	defaultPrefs() = prefs;
	qCDebug(lcEditorPage) << "prefs: read-only mode" << prefs.bReadOnlyMode
		<< "auto tag highlighting" << prefs.bAutoTagHl;
}

/**
 * Sets the layout used by applyDefaultLayout().
 * @param	bShowTagList	true to show the tag list, false otherwise
 * @param	listSizes		The sizes of the tag list and the editor
 */
void EditorPage::setDefaultLayout(bool bShowTagList,
	const QList<int>& listSizes)
{
	defaultShowTagList() = bShowTagList;
	defaultSizes() = listSizes;
	qCDebug(lcEditorPage) << "default layout: tag list" << bShowTagList
		<< "sizes" << listSizes;
}

/**
 * Sets whether new and re-laid-out pages show their tag list.
 * @param	bShow	true to show the tag list, false otherwise
 */
void EditorPage::setTagListShown(bool bShow)
{
	defaultShowTagList() = bShow;
	qCDebug(lcEditorPage) << "tag list shown:" << bShow;
}

/**
 * @return	true if pages show their tag list, false otherwise
 */
bool EditorPage::isTagListShown()
{
	return defaultShowTagList();
}

/**
 * Sets the preview of Markdown files used by applyDefaultLayout().
 * @param	bShow		true to show the preview, false otherwise
 * @param	listSizes	The sizes of the text and the preview, empty for equal
 *						ones
 */
void EditorPage::setDefaultPreview(bool bShow, const QList<int>& listSizes)
{
	defaultShowPreview() = bShow;
	defaultPreviewSizes() = listSizes;
	qCDebug(lcEditorPage) << "default preview:" << bShow << "sizes"
		<< listSizes;
}

/**
 * Sets whether pages with Markdown files show their preview.
 * @param	bShow	true to show the preview, false otherwise
 */
void EditorPage::setPreviewShown(bool bShow)
{
	defaultShowPreview() = bShow;
	qCDebug(lcEditorPage) << "preview shown:" << bShow;
}

/**
 * @return	true if pages with Markdown files show their preview, false otherwise
 */
bool EditorPage::isPreviewShown()
{
	return defaultShowPreview();
}

/**
 * Provides storage for the editor settings.
 * @return	A reference to the shared settings
 */
EditorPrefs& EditorPage::defaultPrefs()
{
	static EditorPrefs prefs;
	return prefs;
}

/**
 * Provides storage for the tag list visibility.
 * @return	A reference to the shared flag (default true)
 */
bool& EditorPage::defaultShowTagList()
{
	static bool bShow = true;
	return bShow;
}

/**
 * Provides storage for the tag list and editor sizes.
 * @return	A reference to the shared sizes (default empty)
 */
QList<int>& EditorPage::defaultSizes()
{
	static QList<int> listSizes;
	return listSizes;
}

/**
 * Provides storage for the visibility of the preview.
 * @return	A reference to the shared flag (default false)
 */
bool& EditorPage::defaultShowPreview()
{
	static bool bShow = false;
	return bShow;
}

/**
 * Provides storage for the sizes of the text and the preview.
 * @return	A reference to the shared sizes (default empty)
 */
QList<int>& EditorPage::defaultPreviewSizes()
{
	static QList<int> listSizes;
	return listSizes;
}

/**
 * Returns a pointer to the editor document object embedded in this page.
 * @returns	the document pointer
 */
KTextEditor::Document* EditorPage::getDocument()
{
	return m_pDoc;
}

/**
 * Returns a pointer to the editor view object embedded in this page.
 * @returns	the view pointer
 */
KTextEditor::View* EditorPage::getView()
{
	return m_pView;
}

/**
 * Returns the full path of the file being edited.
 * @return	The path of the file associated with the Document object, empty
 *			string if no file is currently open
 */
QString EditorPage::getFilePath() const
{
	return m_pDoc->url().toLocalFile();
}

/**
 * Returns the name of the file being edited.
 * @return	The name of the file associated with the Document object, empty
 *			string if no file is currently open
 */
QString EditorPage::getFileName()
{
	return m_sName;
}

/**
 * Determines whether this file can be modified, according to the file-system
 * permissions, and KScope's global settings.
 * @return	true if this document can be changed, false otherwise
 */
bool EditorPage::isWritable()
{
	// Check global settings first
	if (defaultPrefs().bReadOnlyMode)
		return false;

	// Return FS write permissions
	return m_bWritable;
}

/**
 * Determines if the file edited in this page was modified, and the changes
 * were not yet saved.
 * @return	true if the file was modified, false otherwise
 */
bool EditorPage::isModified()
{
	return m_pDoc->isModified();
}

/**
 * Opens a file for editing.
 * @param	sFileName	The full path name of the file to edit.
 */
void EditorPage::open(const QString& sFileName)
{
	// Open the given file
	m_bOpen = false;
	m_bSaving = false;
	qCDebug(lcEditorPage) << "opening" << sFileName;
	if (!m_pDoc->openUrl(QUrl::fromLocalFile(sFileName)))
		qCWarning(lcEditorPage) << "failed to open" << sFileName;
}

/**
 * Marks the page as containing a new unnamed file.
 */
void EditorPage::setNewFile()
{
	m_bNewFile = true;
	emit newFile(this);
}

/**
 * Saves the edited file, if it was modified.
 * The user is asked for the name of a new file. The file is still modified
 * afterwards if it could not be saved, or if the user cancels.
 */
void EditorPage::save()
{
	qCDebug(lcEditorPage) << "save requested for" << getFilePath()
		<< "modified" << m_pDoc->isModified();
	if (!m_pDoc->isModified())
		return;

	// Document::save() fails without a message if there is no file name
	if (getFilePath().isEmpty())
		m_pDoc->documentSave();
	else
		m_pDoc->save();
}

/**
 * Saves the edited file under a new name, for which the user is asked.
 * @return	true if the file was saved, false if the user cancels or saving
 *			fails
 */
bool EditorPage::saveAs()
{
	qCDebug(lcEditorPage) << "save as requested for" << getFilePath();
	const bool bSaved = m_pDoc->documentSaveAs();
	qCDebug(lcEditorPage) << "save as:" << bSaved << "path" << getFilePath();
	return bSaved;
}

/**
 * Closes an edited file.
 * @param	bForce	true to close the file regardless of any modifications,
 *					false to prompt the user in case of unsaved chnages
 * @return	true if the file has been closed, false if the user has aborted
 */
bool EditorPage::close(bool bForce)
{
	QString sPath;

	// To override the prompt-on-close behaviour, we need to mark the file
	// as unmodified
	if (bForce)
		m_pDoc->setModified(false);

	// Close the file, unless the user aborts the action
	sPath = getFilePath();
	if (!m_pDoc->closeUrl()) {
		qCDebug(lcEditorPage) << "close aborted for" << sPath;
		return false;
	}

	emit fileClosed(sPath);
	return true;
}

/**
 * Applies any changes to the user preferences concerning an editor window.
 * The document only changes if the read-only preference has: the user may have
 * locked it with the command of the editor.
 */
void EditorPage::applyPrefs()
{
	// Determine whether the editor should work in a read-only mode
	if (m_bReadOnlyMode != defaultPrefs().bReadOnlyMode) {
		m_bReadOnlyMode = defaultPrefs().bReadOnlyMode;
		if (m_bWritable)
			m_pDoc->setReadWrite(!m_bReadOnlyMode);
		qCDebug(lcEditorPage) << "read-only mode" << m_bReadOnlyMode
			<< "applied to" << getFilePath();
	}

	// Apply preferences to the tag list of this window
	m_pCtagsList->applyPrefs();
}

/**
 * Applies the layout set by setDefaultLayout() and setTagListShown().
 */
void EditorPage::applyDefaultLayout()
{
	// The widths first, so that the text is rendered only once
	setLayout(defaultShowTagList(), defaultSizes());
	applyPreviewSizes();
	updatePreview();
}

/**
 * @return	true if the document is a Markdown file, false for other files and for a
 *			new file without a name
 */
bool EditorPage::isMarkdown() const
{
	return !m_pDoc->url().isEmpty() &&
		m_pDoc->mimeType() == QLatin1String("text/markdown");
}

/**
 * @return	true if this page should show a preview: the user wants it, and the
 *			document is a Markdown file
 */
bool EditorPage::wantsPreview() const
{
	return defaultShowPreview() && isMarkdown();
}

/**
 * Creates the preview, still hidden, on the right of the text.
 */
void EditorPage::createPreview()
{
	// A visible splitter shows each new child at once, unless it was hidden
	// before
	m_pPreview = new MarkdownPreview;
	m_pPreview->hide();
	m_pPreview->setTextFont(m_pView->configValue(VIEW_FONT).value<QFont>());
	m_pViewSplit->addWidget(m_pPreview);
	m_pPreview->setMinimumWidth(fontMetrics().averageCharWidth() *
		MIN_PREVIEW_CHARS);
	m_pViewSplit->setStretchFactor(0, 1);
	m_pViewSplit->setStretchFactor(1, 1);
	connect(m_pPreview, &MarkdownPreview::fileRequested, this,
		&EditorPage::linkRequested);
	qCDebug(lcEditorPage) << "preview created for" << getFilePath();
}

/**
 * Shows or hides the preview, depending on the setting and the type of the
 * file. The keyboard focus stays where it is, or goes from a hidden preview to the
 * text.
 */
void EditorPage::updatePreview()
{
	const bool bShow = wantsPreview();
	const bool bShown = m_pPreview != nullptr && !m_pPreview->isHidden();

	if (bShow != bShown) {
		if (m_pPreview == nullptr)
			createPreview();

		// A browser keeps the focus when it is hidden, if its text has links. Without
		// links, the focus would go to the tag list
		if (!bShow && m_pPreview->hasFocus())
			m_pView->setFocus();

		// Do the layout now, so that the text is rendered in the final width.
		// The inner splitter asks the outer one for a new layout. A hidden page
		// gets its layout later, when it is shown
		m_pPreview->setVisible(bShow);
		if (bShow)
			applyPreviewSizes();
		QCoreApplication::sendPostedEvents(m_pViewSplit, QEvent::LayoutRequest);
		QCoreApplication::sendPostedEvents(m_pSplit, QEvent::LayoutRequest);

		qCDebug(lcEditorPage) << "preview" << (bShow ? "shown" : "hidden")
			<< "for" << getFilePath() << "type" << m_pDoc->mimeType()
			<< "setting" << defaultShowPreview();
	}

	if (bShow && (m_bPreviewOutdated || m_pPreview->isOutdated()))
		renderPreview();
}

/**
 * Divides the width between the text and the preview.
 */
void EditorPage::applyPreviewSizes()
{
	if (m_pPreview == nullptr || m_pPreview->isHidden())
		return;

	// Two large values give equal widths. With small ones, each part would
	// first get its minimum width, and these differ
	if (defaultPreviewSizes().isEmpty())
		m_pViewSplit->setSizes({10000, 10000});
	else
		m_pViewSplit->setSizes(defaultPreviewSizes());
}

/**
 * Renders the current text in the preview. If the preview cannot be seen, this is
 * left until it is shown.
 */
void EditorPage::renderPreview()
{
	m_timerPreview.stop();
	if (m_pPreview == nullptr || !m_pPreview->isVisible()) {
		m_bPreviewOutdated = true;
		qCDebug(lcEditorPage) << "preview not visible, update skipped for"
			<< getFilePath();
		return;
	}

	m_bPreviewOutdated = false;
	m_urlPreview = m_pDoc->url();

	QElapsedTimer timer;
	timer.start();
	m_pPreview->showMarkdown(m_pDoc->text(), m_urlPreview);

	// The user cannot type while a large text is rendered, so do it less often
	const int nDelay = int(qBound(qint64(PREVIEW_DELAY),
		timer.elapsed() * PREVIEW_DELAY_FACTOR, qint64(MAX_PREVIEW_DELAY)));
	if (nDelay != m_timerPreview.interval()) {
		qCDebug(lcEditorPage) << "preview delay" << nDelay << "ms for"
			<< getFilePath();
		m_timerPreview.setInterval(nDelay);
	}
}

/**
 * Renders the preview if the text, the font, the colours or the width have changed while
 * the page was not visible.
 * @param	pEvent	The event
 */
void EditorPage::showEvent(QShowEvent* pEvent)
{
	QWidget::showEvent(pEvent);

	// If the preview was switched off meanwhile, applyDefaultLayout() hides it next
	if (m_pPreview == nullptr || m_pPreview->isHidden() || !wantsPreview())
		return;

	if (m_bPreviewOutdated || m_pPreview->isOutdated()) {
		// The widths may have changed, too. applyDefaultLayout() would set them only
		// after the text was rendered
		qCDebug(lcEditorPage) << "outdated preview shown, sizes"
			<< defaultPreviewSizes() << "for" << getFilePath();
		setLayout(defaultShowTagList(), defaultSizes());
		applyPreviewSizes();
		renderPreview();
	}
}

/**
 * Sets the keyboard focus to the editor part of the page.
 * This method is called whenever the page is activated. It is more reasonable
 * to set the focus to the editor than to the tag list.
 */
void EditorPage::setEditorFocus()
{
	m_pView->setFocus();
	slotCursorPosChange();
}

/**
 * Sets the keyboard focus to the tag list.
 * This method is called when the "Go To Tag" menu command is invoked.
 */
void EditorPage::setTagListFocus()
{
	m_pCtagsList->slotSetFocus();
}

/**
 * Sets a bookmark at the given line.
 * @param	nLine	The line to mark (0-based)
 */
void EditorPage::addBookmark(uint nLine)
{
	if ((int)nLine >= m_pDoc->lines()) {
		qCDebug(lcEditorPage) << "bookmark beyond end of file:" << nLine;
		return;
	}

	m_pDoc->addMark((int)nLine, KTextEditor::Document::markType01);
	qCDebug(lcEditorPage) << "bookmark added at line" << nLine;
}

/**
 * Retrieves a list of all bookmarks in this page, in ascending line order.
 * @param	fll	The list to which the bookmarks (0-based lines) are appended
 */
void EditorPage::getBookmarks(FileLocationList& fll)
{
	QList<int> listLines;

	// Find all bookmarks (a line may carry other marks as well)
	const QHash<int, KTextEditor::Mark*>& marks = m_pDoc->marks();
	for (const KTextEditor::Mark* pMark : marks) {
		if (pMark->type & KTextEditor::Document::markType01)
			listLines.append(pMark->line);
	}

	std::sort(listLines.begin(), listLines.end());
	for (int nLine : std::as_const(listLines))
		fll.append(new FileLocation(getFilePath(), nLine, 0));

	qCDebug(lcEditorPage) << "bookmarks collected:" << listLines.count();
}

/**
 * Takes the bookmark entry out of the editor's Go menu. The one in its context
 * menu stays.
 * This works only before the view is added to the GUI of the main window.
 */
void EditorPage::removeGoBookmarks()
{
	// The document is shared, so the view sees the change
	const QDomNodeList listActions = m_pView->domDocument().elementsByTagName(
		QStringLiteral("Action"));

	for (int i = 0; i < listActions.size(); i++) {
		const QDomElement elem = listActions.at(i).toElement();
		if (elem.attribute(QStringLiteral("name")) !=
			QLatin1String("bookmarks")) {
			continue;
		}

		QDomElement parent = elem.parentNode().toElement();
		if (parent.attribute(QStringLiteral("name")) == QLatin1String("go")) {
			parent.removeChild(elem);
			return;
		}
	}

	qCDebug(lcEditorPage) << "the editor has no bookmark entry in its Go menu";
}

/**
 * Returns the commands and bookmarks of the editor's own bookmark menu, for
 * the menu of the main window.
 * The actions belong to the editor. They are valid until the next call for the
 * same page, or until the page is deleted: the caller must remove them from its
 * menu before the next call.
 * @return	The current entries, including separators; empty if the editor has
 *			no such menu
 */
QList<QAction*> EditorPage::getBookmarkActions()
{
	const QAction* pAction = m_pView->actionCollection()->action(
		QStringLiteral("bookmarks"));
	QMenu* pMenu = pAction ? pAction->menu() : nullptr;
	if (pMenu == nullptr) {
		qCWarning(lcEditorPage) << "the editor has no bookmark menu";
		return {};
	}

	// The editor fills its menu only when it is about to be shown
	emit pMenu->aboutToShow();

	const QList<QAction*> listActions = pMenu->actions();
	qCDebug(lcEditorPage) << "bookmark entries:" << listActions.size();
	return listActions;
}

/**
 * Returns the currently selected text in an open file.
 * @return	The selected text, or a null string if no text is currently
 * 			selected
 */
QString EditorPage::getSelection()
{
	if (!m_pView->selection())
		return QString();

	return m_pView->selectionText();
}

/**
 * Returns a the complete word defined by the current cursor position.
 * Attempts to extract a valid C symbol from the location of the cursor, by
 * starting at the current line and column, and looking forward and backward
 * for non-symbol characters.
 * @param	pPosInWord	If not nullptr, set to the offset of the cursor in
 *						the word
 * @return	A C symbol under the cursor, if any, or QString() otherwise
 */
QString EditorPage::getWordUnderCursor(uint* pPosInWord)
{
	QString sLine;
	int nCol, nFrom, nTo, nLast;
	QChar ch;

	// Get the line on which the cursor is positioned
	const KTextEditor::Cursor cur = m_pView->cursorPosition();
	sLine = m_pDoc->line(cur.line());
	nCol = qMin(cur.column(), (int)sLine.length());

	// Find the beginning of the current word
	for (nFrom = nCol; nFrom > 0;) {
		ch = sLine.at(nFrom - 1);
		if (!ch.isLetter() && !ch.isDigit() && ch != QLatin1Char('_'))
			break;

		nFrom--;
	}

	// Find the end of the current word
	nLast = sLine.length();
	for (nTo = nCol; nTo < nLast;) {
		ch = sLine.at(nTo);
		if (!ch.isLetter() && !ch.isDigit() && ch != QLatin1Char('_'))
			break;

		nTo++;
	}

	// Mark empty words
	if (nTo == nFrom)
		return QString();

	// Return the in-word position, if required
	if (pPosInWord != nullptr)
		*pPosInWord = nCol - nFrom;

	// Extract the word under the cursor from the entire line
	return sLine.mid(nFrom, nTo - nFrom);
}

/**
 * Combines getSelection() and getWordUnderCursor() to return a suggested
 * text for queries.
 * The function first looks if any text is selected. If so, the selected text
 * is returned. Otherwise, the word under the cursor location is returned, if
 * one exists.
 * @return	Either the currently selected text, or the word under the cursor,
 *			or QString() if both options fail
 */
QString EditorPage::getSuggestedText()
{
	QString sText;

	sText = getSelection();
	if (sText.isNull())
		sText = getWordUnderCursor();

	return sText;
}

/**
 * Returns the contents of the requested line.
 * Truncates the leading and trailing white spaces.
 * @param	nLine	The line number (1-based)
 * @return	The text of the requested line, if successful, QString()
 *			otherwise
 */
QString EditorPage::getLineContents(uint nLine)
{
	// Cannot accept line 0
	if (nLine == 0)
		return QString();

	return m_pDoc->line((int)nLine - 1).trimmed();
}

/**
 * Moves the editing caret to the beginning of a given line.
 * @param	nLine	The line number to move to
 */
void EditorPage::slotGotoLine(uint nLine)
{
	// Ensure there is an open document
	if (!m_bOpen)
		return;

	// Set the cursor to the requested line
	if (!setCursorPos(nLine))
		return;

	// Update Ctags view
	m_pCtagsList->gotoLine(nLine);

	// Set the focus to the selected line
	m_pView->setFocus();
}

/**
 * Displays a list of possible completions for the symbol currently under the
 * cursor.
 */
void EditorPage::slotCompleteSymbol()
{
	m_pCompletion->slotComplete();
}

/**
 * Reports the sizes of the tag list and the editor after the user has moved the
 * divider between them. Other pages take them over in applyDefaultLayout().
 */
void EditorPage::slotTagListMoved()
{
	const QList<int> listSizes = m_pSplit->sizes();

	defaultSizes() = listSizes;
	qCDebug(lcEditorPage) << "layout sizes changed:" << listSizes;
	emit layoutSizesChanged(listSizes);
}

/**
 * Reports the sizes of the text and the preview after the user has moved the
 * divider between them. Other pages take them over in applyDefaultLayout().
 */
void EditorPage::slotPreviewMoved()
{
	const QList<int> listSizes = m_pViewSplit->sizes();

	defaultPreviewSizes() = listSizes;
	qCDebug(lcEditorPage) << "preview sizes changed:" << listSizes;
	emit previewSizesChanged(listSizes);
}

/**
 * Sets the visibility status and sizes of the child widgets.
 * @param	bShowTagList	true to show the tag list, false otherwise
 * @param	listSizes		The new sizes to use
 */
void EditorPage::setLayout(bool bShowTagList, const QList<int>& listSizes)
{
	m_pCtagsList->setVisible(bShowTagList);
	if (bShowTagList)
		m_pSplit->setSizes(listSizes);
}

/**
 * Returns the current position of the cursor.
 * The column is a display column: tabs are expanded to tab stops.
 * @param	nLine	Holds the line on which the cursor is currently located
 * @param	nCol	Holds the column on which the cursor is currently located
 * @return	true, always
 */
bool EditorPage::getCursorPos(uint& nLine, uint& nCol)
{
	// Get the cursor position (adjusted to 1-based counting)
	const KTextEditor::Cursor cur = m_pView->cursorPositionVirtual();
	nLine = cur.line() + 1;
	nCol = cur.column() + 1;

	return true;
}

/**
 * Moves the cursor to a given position.
 * A line beyond the end of the file moves the cursor to the start of the
 * last line.
 * @param	nLine	The cursor's new line number (1-based)
 * @param	nCol	The cursor's new display column (1-based)
 * @return	true if successful, false otherwise (line 0)
 */
bool EditorPage::setCursorPos(uint nLine, uint nCol)
{
	// Cannot accept line 0
	if (nLine == 0)
		return false;

	// Adjust to 0-based counting
	int nDocLine = (int)nLine - 1;
	const int nDisplayCol = (nCol > 0) ? (int)nCol - 1 : 0;
	int nRealCol = 0;

	if (nDocLine >= m_pDoc->lines()) {
		// Beyond the end of the file: move to the start of the last line
		nDocLine = qMax(m_pDoc->lines() - 1, 0);
	}
	else {
		// Convert the display column, based on the tab width
		int nTabWidth = m_pDoc->configValue(QStringLiteral("tab-width")).toInt();
		if (nTabWidth <= 0)
			nTabWidth = 8;

		nRealCol = realColumn(m_pDoc->line(nDocLine), nDisplayCol, nTabWidth);
	}

	m_pView->setCursorPosition(KTextEditor::Cursor(nDocLine, nRealCol));
	qCDebug(lcEditorPage) << "cursor set: line" << nDocLine + 1 << "column"
		<< nRealCol + 1;
	return true;
}

/**
 * Sets the tab width of the document.
 * @param	nTabWidth	The new tab width, in columns
 */
void EditorPage::setTabWidth(uint nTabWidth)
{
	m_pDoc->setConfigValue(QStringLiteral("tab-width"), (int)nTabWidth);
	qCDebug(lcEditorPage) << "tab width set to" << nTabWidth;
}

/**
 * Called when a document has completed loading.
 * Determines the file's properties and refreshes the tag list of the editor
 * window.
 * This slot is connected to the completed() signal of the document object.
 * The signal is emitted when a new file is opened, or when a modified file is
 * saved.
 */
void EditorPage::slotFileOpened()
{
	const QString sPath = getFilePath();
	const QFileInfo fi(sPath);

	qCDebug(lcEditorPage) << "file opened:" << sPath << "writable"
		<< fi.isWritable() << "after save" << m_bModified;

	// Get file information
	m_bSaving = false;
	m_sName = fi.fileName();
	m_bWritable = fi.isWritable();

	// Set read/write or read-only mode
	m_bReadOnlyMode = defaultPrefs().bReadOnlyMode;
	m_pDoc->setReadWrite(!m_bReadOnlyMode && m_bWritable);

	// Refresh the tag list
	m_pCtagsList->clear();
	m_ctags.run(sPath);

	// Save As can change the type of the file, and the directory of relative
	// images and links, without a change of the text
	if (m_pDoc->url() != m_urlPreview)
		m_bPreviewOutdated = true;
	updatePreview();

	// Check if this is a modified file that has just been saved
	if (m_bModified)
		emit fileSaved(sPath, m_bNewFile);

	// Notify that the document has loaded
	m_bOpen = true;
	m_bModified = false;
	emit fileOpened(this, sPath);

	// Set initial position of the cursor
	m_nLine = 0;
	slotCursorPosChange();

	// This is no longer a new file
	m_bNewFile = false;
}

/**
 * Marks a file as modified when the contents of the editor change.
 * This slot is conncted to the textChanged() signal of the Document object.
 * In addition to marking the file, this method also emits the modified()
 * signal.
 */
void EditorPage::slotTextChanged()
{
	m_cursorAfterEdit = m_pView->cursorPosition();

	// Only perform tasks if the file is not already marked
	if (!m_bModified && m_pDoc->isModified()) {
		m_bModified = true;
		emit modified(this, m_bModified);
	}

	// Start/restart the auto-completion timer
	m_pCompletion->slotAutoComplete();

	// Update the preview after a pause; a hidden one when it is shown
	m_bPreviewOutdated = true;
	if (m_pPreview != nullptr && m_pPreview->isVisible())
		m_timerPreview.start();
}

/**
 * Gives the preview the font of the text, after a pause: each step of the mouse wheel
 * changes the size of the font. A hidden preview is rendered when it is shown.
 * This slot is connected to the configChanged() signal of the view, which the settings of
 * the editor and zooming emit.
 */
void EditorPage::slotViewConfigChanged()
{
	if (m_pPreview == nullptr)
		return;

	const QFont font = m_pView->configValue(VIEW_FONT).value<QFont>();
	if (m_pPreview->setTextFont(font) && m_pPreview->isVisible())
		m_timerPreview.start();
}

/**
 * Marks a file as not modified when its contents are back to the saved
 * state (e.g., all changes were undone).
 * This slot is conncted to the modifiedChanged() signal of the Document
 * object. A save also clears the modified flag; that case is handled by
 * slotFileOpened(), which emits fileSaved().
 */
void EditorPage::slotModifiedChanged()
{
	if (m_bSaving)
		return;

	// Check if the file contents have been fully restored
	if (m_bModified && !m_pDoc->isModified()) {
		m_bModified = false;
		emit modified(this, m_bModified);
	}
}

/**
 * Marks the start of a save.
 * This slot is connected to the aboutToSave() signal of the Document object.
 */
void EditorPage::slotAboutToSave()
{
	m_bSaving = true;
	qCDebug(lcEditorPage) << "saving" << getFilePath();
}

/**
 * Called when loading or saving the document fails.
 * @param	sError	The error message
 */
void EditorPage::slotCanceled(const QString& sError)
{
	m_bSaving = false;
	qCWarning(lcEditorPage) << "load or save cancelled:" << sError;
}

/**
 * Handles changes in the cursor position.
 * Emits a signal with the new line and column numbers.
 */
void EditorPage::slotCursorPosChange()
{
	uint nLine, nCol;

	// Find the new line and column number, and emit the signal
	if (!getCursorPos(nLine, nCol))
		return;

	emit cursorPosChanged(nLine, nCol);

	// Select the relevant symbol in the tag list
	if (defaultPrefs().bAutoTagHl && (m_nLine != nLine)) {
		m_pCtagsList->gotoLine(nLine);
		m_nLine = nLine;
	}

	// Abort code completion on cursor changes during the completion
	// process. KTextEditor emits the cursor signal before textChanged when
	// text is typed: abort() then stops the timer and slotTextChanged()
	// restarts it
	if (m_pView->cursorPosition() != m_cursorAfterEdit)
		m_pCompletion->abort();
}
