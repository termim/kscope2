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
#include <QApplication>
#include <QClipboard>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QIcon>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QTabBar>
#include <QToolButton>
#include <QUrl>
#include <KLocalizedString>
#include <KTextEditor/Document>
#include "editor/editortabs.h"
#include "editor/ctagslist.h"
#include "editor/imagepage.h"
#include "query/filterbutton.h"
#include "query/queryview.h"

Q_LOGGING_CATEGORY(lcEditorTabs, "kscope.editor.tabs", QtInfoMsg)

namespace
{
/** The object name of the button that shows or hides the preview. */
const QLatin1String PREVIEW_BUTTON("preview_button");
}

/**
 * The icon of the file on a tab with a button for the preview.
 * QTabBar always draws its own icon after the button, so the icon is shown by this widget
 * instead, before the button. Mouse events go to the tab.
 */
class TabIcon : public QWidget
{
public:
	TabIcon(const QIcon& icon, const QSize& size) : m_icon(icon)
	{
		setObjectName(QStringLiteral("file_icon"));
		setAttribute(Qt::WA_TransparentForMouseEvents);
		setFixedSize(size);
	}

	const QIcon& icon() const { return m_icon; }

	void setIcon(const QIcon& icon)
	{
		m_icon = icon;
		update();
	}

protected:
	void paintEvent(QPaintEvent*) override
	{
		// Not kept as a pixmap, as the theme and the scale of the screen may change
		QPainter painter(this);
		m_icon.paint(&painter, rect());
	}

private:
	/** The icon to draw. */
	QIcon m_icon;
};

/**
 * Class constructor.
 * @param	pParent		The parent widget
 */
EditorTabs::EditorTabs(QWidget* pParent) : TabWidget(pParent),
	m_pCurPage(nullptr),
	m_nNewFiles(0)
{
	// Display close buttons
	setTabsClosable(true);

	// Drag tabs into another order
	setMovable(true);

	// Accept file drops
	setAcceptDrops(true);

	// Close an editor page when its close button is clicked
	connect(this, &QTabWidget::tabCloseRequested, this,
		&EditorTabs::slotCloseRequested);

	// Keep track of the current page, when its tab is selected
	connect(this, &QTabWidget::currentChanged, this,
		&EditorTabs::slotCurrentChanged);

	// Start dragging a file from a tab (with Ctrl)
	connect(this, &TabWidget::initiateDrag, this,
		&EditorTabs::slotInitiateDrag);

	// Show a menu when a tab is clicked with the right button
	createTabMenu();
	tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(tabBar(), &QWidget::customContextMenuRequested, this,
		&EditorTabs::slotTabBarMenu);

	// Keep the focus in the editor when its tab is moved
	connect(tabBar(), &QTabBar::tabMoved, this, &EditorTabs::slotTabMoved);
}

/**
 * Class destructor.
 */
EditorTabs::~EditorTabs()
{
}

/**
 * Keeps room for an editor when no file is open, so that the docked windows
 * cannot cover the whole main window. With open files, the pages may need more.
 * @return	The smallest size of the widget
 */
QSize EditorTabs::minimumSizeHint() const
{
	return TabWidget::minimumSizeHint().expandedTo(
		EditorPage::minimumEditorSize(this));
}

/**
 * Sets the tab icons for all editor tab widgets.
 * Must be called before the first page is opened.
 * @param	icons	The icons to use
 */
void EditorTabs::setIcons(const EditorTabIcons& icons)
{
	EditorTabs::icons() = icons;
	qCDebug(lcEditorTabs) << "icons set: rw" << !icons.rw.isNull()
		<< "ro" << !icons.ro.isNull() << "save" << !icons.save.isNull()
		<< "preview" << !icons.previewShow.isNull() << !icons.previewHide.isNull();
}

/**
 * Provides storage for the tab icons.
 * @return	A reference to the shared icons
 */
EditorTabIcons& EditorTabs::icons()
{
	static EditorTabIcons icons;
	return icons;
}

/**
 * Returns the editor page of the given tab.
 * @param	i	The tab index
 * @return	The page, or nullptr if there is none
 */
EditorPage* EditorTabs::pageAt(int i) const
{
	return qobject_cast<EditorPage*>(widget(i));
}

/**
 * Returns the editor pages of a range of tabs.
 * @param	nFirst	The index of the first tab
 * @param	nEnd	The index after the last tab
 * @return	The pages, in the order of their tabs
 */
QList<EditorPage*> EditorTabs::pages(int nFirst, int nEnd) const
{
	QList<EditorPage*> listPages;

	for (int i = nFirst; i < nEnd; i++) {
		if (EditorPage* pPage = pageAt(i))
			listPages << pPage;
	}

	return listPages;
}

/**
 * Returns the pages of a range of tabs, editors and images.
 * @param	nFirst	The index of the first tab
 * @param	nEnd	The index after the last tab
 * @return	The pages, in the order of their tabs
 */
QList<QWidget*> EditorTabs::tabs(int nFirst, int nEnd) const
{
	QList<QWidget*> listTabs;

	for (int i = nFirst; i < nEnd; i++)
		listTabs << widget(i);

	return listTabs;
}

/**
 * @param	pPage	An editor page or a page with an image
 * @return	The full path of its file, empty for a new file or another widget
 */
QString EditorTabs::filePath(const QWidget* pPage)
{
	if (auto* pEditPage = qobject_cast<const EditorPage*>(pPage))
		return pEditPage->getFilePath();

	if (auto* pImagePage = qobject_cast<const ImagePage*>(pPage))
		return pImagePage->getFilePath();

	return QString();
}

/**
 * @param	listPages	The pages to check
 * @return	true if at least one page has unsaved changes, false otherwise
 */
bool EditorTabs::anyModified(const QList<EditorPage*>& listPages)
{
	return std::any_of(listPages.begin(), listPages.end(),
		[](EditorPage* pPage) { return pPage->isModified(); });
}

/**
 * @param	pWindowMenu	Pointer to the main window's "Window" menu (used to
 * 						add an activation menu item for each editor page)
 */
void EditorTabs::setWindowMenu(QMenu* pWindowMenu)
{
	m_pWindowMenu = pWindowMenu;
	if (!pWindowMenu)
		return;

	connect(pWindowMenu, &QMenu::aboutToShow, this,
		&EditorTabs::slotFillWindowMenu);
	connect(pWindowMenu, &QMenu::triggered, this,
		&EditorTabs::slotWindowMenuTriggered);
}

/**
 * Adds a new editor page to the tab widget.
 * @param	pNewPage	The page to add
 */
void EditorTabs::addEditorPage(EditorPage* pNewPage)
{
	// Create a new tab and set is as the current one
	addTab(pNewPage, QString());
	setCurrentWidget(pNewPage);

	// Add the file edited by this page to the map, and display its name,
	// once the file is opened
	connect(pNewPage, &EditorPage::fileOpened, this,
		&EditorTabs::slotAttachFile);

	// Handle new unnamed files
	connect(pNewPage, &EditorPage::newFile, this, &EditorTabs::slotNewFile);

	// Change tab icon when a file is modified
	connect(pNewPage, &EditorPage::modified, this,
		&EditorTabs::slotFileModified);

	qCDebug(lcEditorTabs) << "page added; tabs:" << count();

	// If this is the first page, the current page will not be set by the
	// signal handler, so we need to do it manually
	if (count() == 1)
		slotCurrentChanged(0);
}

/**
 * Shows an image, read only, in a tab of its own.
 * If there is already a tab for this image, it is selected, and the file is
 * read again. Nothing changes if the image cannot be read.
 * @param	sPath	The full, clean path of the image
 * @return	true if successful, false otherwise
 */
bool EditorTabs::showImage(const QString& sPath)
{
	for (QWidget* pTab : tabs(0, count())) {
		auto* pOpen = qobject_cast<ImagePage*>(pTab);
		if (!pOpen || pOpen->getFilePath() != sPath)
			continue;

		if (!pOpen->load(sPath))
			return false;

		setCurrentWidget(pOpen);
		qCDebug(lcEditorTabs) << "image shown again:" << sPath;
		return true;
	}

	auto* pPage = new ImagePage(this);
	if (!pPage->load(sPath)) {
		delete pPage;
		return false;
	}

	const int nTab = addTab(pPage,
		QIcon::fromTheme(QStringLiteral("image-x-generic")),
		QFileInfo(sPath).fileName());
	setTabToolTip(nTab, sPath);
	setCurrentWidget(pPage);
	qCDebug(lcEditorTabs) << "image shown:" << sPath << "tabs:" << count();
	return true;
}

/**
 * Finds and displays a page editing the given file.
 * NOTE: The bForceChange parameters is used as a fix for the GUI merge
 * problem arising when the found page is the current one.
 * @param	sFileName		The name of the file to search
 * @param	bForceChange	If set to true, the method will emit the signal
 *							editorChanged() even if the found page is the
 *							current one
 * @return	The editor page object, if found, nullptr otherwise
 */
EditorPage* EditorTabs::findEditorPage(const QString& sFileName,
	bool bForceChange)
{
	EditorMap::iterator itr;
	EditorPage* pPage;
	bool bEmit;

	// Find the page according to the associated file name
	itr = m_mapEdit.find(sFileName);
	if (itr == m_mapEdit.end())
		return nullptr;

	// Set the page as the current one
	pPage = *itr;
	bEmit = (bForceChange && (pPage == m_pCurPage));
	setCurrentWidget(pPage);

	// Emit the editorChanged() signal, if required
	if (bEmit)
		emit editorChanged(nullptr, m_pCurPage);

	return pPage;
}

/**
 * Returns the page associated with the selected tab.
 * @return	The current editor page
 */
EditorPage* EditorTabs::getCurrentPage()
{
	return qobject_cast<EditorPage*>(currentWidget());
}

/**
 * Deletes the currently active page.
 * Finds the current page, closes its editor window and deletes the page.
 * If other editors are open, another page becomes active.
 */
void EditorTabs::removeCurrentPage()
{
	QWidget* pPage;

	// Get the active page, if any
	pPage = currentWidget();
	if (pPage == nullptr)
		return;

	// Close the editor window
	removePage(pPage, false);
}

/**
 * Prepares the closing of several pages.
 * If any of them has unsaved changes, the user is asked once for all of them.
 * @param	listPages	The pages to close
 * @return	true if the pages can be closed without further questions, false if
 *			the user aborts the operation or a file could not be saved
 */
bool EditorTabs::prepareClose(const QList<EditorPage*>& listPages)
{
	// Check if there are any modified files
	if (anyModified(listPages)) {
		// Prompt the user to save these files
		switch (QMessageBox::question(this, i18n("Question"),
			i18n("Some files contain unsaved changes.\nWould you like to "
			"save these files?"),
			QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
			QMessageBox::Yes)) {
		case QMessageBox::Yes:
			// Save files
			for (EditorPage* pPage : listPages)
				pPage->save();

			// Closing a file that was not saved would lose the changes
			if (anyModified(listPages)) {
				qCDebug(lcEditorTabs)
					<< "close cancelled: a file was not saved";
				return false;
			}
			break;

		case QMessageBox::No:
			// Close files, ignoring changes
			break;

		default:
			// Abort
			qCDebug(lcEditorTabs) << "close cancelled";
			return false;
		}
	}

	// Closing must not raise modified-on-disk warnings (a setting of
	// each document). The documents are deleted with their pages, so nothing needs
	// to be restored
	for (EditorPage* pPage : listPages)
		pPage->getDocument()->setModifiedOnDiskWarning(false);

	return true;
}

/**
 * Removes all editor pages.
 * @return	true if successful, false if the user aborts the operation, a file
 *			could not be saved or a page cannot be closed
 */
bool EditorTabs::removeAllPages()
{
	QWidget* pPage;
	int nPages = 0;

	if (!prepareClose(pages(0, count())))
		return false;

	// Iterate pages until none is left
	while ((pPage = currentWidget()) != nullptr) {
		// Stop if a page cannot be closed, instead of retrying it forever
		if (!removePage(pPage, true)) {
			qCWarning(lcEditorTabs) << "close all stopped after" << nPages
				<< "pages:" << count() << "pages could not be closed";
			return false;
		}

		nPages++;
	}

	qCDebug(lcEditorTabs) << "close all:" << nPages << "pages closed";

	// All pages were successfully removed
	return true;
}

/**
 * Keeps track of the currently active page, and notifies on a change.
 * This slot is connected to the currentChanged() signal of the QTabWidget
 * object.
 * @param	nIndex	The index of the new active page, or -1 if there is none
 */
void EditorTabs::slotCurrentChanged(int nIndex)
{
	EditorPage* pNewPage = (nIndex >= 0) ? pageAt(nIndex) : nullptr;

	// TODO:
	// For some reason, this slot is being called twice for every external
	// tab activation (e.g., through the Window menu).
	// We avoid it, but this really needs to be fixed properly.
	if (pNewPage != m_pCurPage)
		changeCurrentPage(pNewPage);

	// There is no current editor while an image is shown
	if (auto* pImage = qobject_cast<ImagePage*>(widget(nIndex))) {
		pImage->setFocus();
		emit imageShown(pImage->getFilePath());
	}
}

/**
 * Makes another editor the current one.
 * @param	pNewPage	The new current editor, or nullptr if there is none
 */
void EditorTabs::changeCurrentPage(EditorPage* pNewPage)
{
	// Set the new active page
	EditorPage* pOldPage = m_pCurPage;
	m_pCurPage = pNewPage;

	qCDebug(lcEditorTabs) << "current page changed from"
		<< (pOldPage ? pOldPage->getFilePath() : QString())
		<< "to" << (m_pCurPage ? m_pCurPage->getFilePath() : QString());

	if (m_pCurPage) {
		// Set the keyboard focus to the editor part of the page
		m_pCurPage->setEditorFocus();

		// Adjust the splitter sizes
		m_pCurPage->applyDefaultLayout();
	}

	/* Notify the main window */
	emit editorChanged(pOldPage, m_pCurPage);
}

/**
 * Closes the page whose close button was clicked.
 * This slot is connected to the tabCloseRequested() signal.
 * @param	nIndex	The index of the tab
 */
void EditorTabs::slotCloseRequested(int nIndex)
{
	if (QWidget* pPage = widget(nIndex))
		removePage(pPage, false);
}

/**
 * Updates the tab of an editor page to reflect the newly opened file.
 * This slot is attached to the fileOpened() signal of an EditorPage object.
 * @param	pEditPage	Pointer to the calling object
 * @param	sFilePath	The full path of the file edited in this page
 */
void EditorTabs::slotAttachFile(EditorPage* pEditPage,
	const QString& sFilePath)
{
	const int nIndex = indexOf(pEditPage);

	// Set the appropriate tab icon, according to the file permissions
	setFileIcon(nIndex, pEditPage->isWritable() ? icons().rw : icons().ro);

	// The type of the file may be another one, also under the same name
	updatePreviewButton(nIndex);

	// Do nothing if the file name has not changed
	if (m_mapEdit.value(sFilePath) == pEditPage)
		return;

	// Set the tab caption to the file name, and a tool-tip to the full path
	setTabText(nIndex, pEditPage->getFileName());
	setTabToolTip(nIndex, sFilePath);

	// Associate the EditorPage object with its file name. The old name must
	// not lead to this page any more (after Save As)
	detachFile(pEditPage);
	m_mapEdit[sFilePath] = pEditPage;
	qCDebug(lcEditorTabs) << "file attached:" << sFilePath;
}

/**
 * Removes the links from file names to the given page.
 * The path of the page may belong to another page that was saved under the
 * same name, so the page is looked up, not the path.
 * @param	pEditPage	The page
 */
void EditorTabs::detachFile(EditorPage* pEditPage)
{
	m_mapEdit.removeIf([pEditPage](const EditorMap::iterator& itr) {
		if (itr.value() != pEditPage)
			return false;

		qCDebug(lcEditorTabs) << "file detached:" << itr.key();
		return true;
	});
}

/**
 * Marks a page as containing a new unnamed file.
 * This slot is attached to the newFile() signal of an EditorPage object.
 * @param	pEditPage	Pointer to the calling object
 */
void EditorTabs::slotNewFile(EditorPage* pEditPage)
{
	QString sCaption;
	const int nIndex = indexOf(pEditPage);

	// Set the tab caption to mark a new file
	m_nNewFiles++;
	sCaption = i18n("Untitled ") + QString::number(m_nNewFiles);
	setFileIcon(nIndex, icons().rw);
	setTabText(nIndex, sCaption);
	setTabToolTip(nIndex, i18n("New unsaved file"));
	qCDebug(lcEditorTabs) << "new file tab:" << sCaption;
}

/**
 * Applies the user's colour and font preferences to all pages.
 */
void EditorTabs::applyPrefs()
{
	EditorPage* pPage;
	int i;

	// Iterate editor pages
	for (i = 0; i < count(); i++) {
		if ((pPage = pageAt(i)) == nullptr)
			continue;

		pPage->applyPrefs();
		if (!pPage->isModified())
			setFileIcon(i, pPage->isWritable() ? icons().rw : icons().ro);
	}

	// The preferences may have changed whether previews are shown
	updatePreviewButtons();
}

/**
 * Applies the shared colours and font of tag lists to all pages. Unlike
 * applyPrefs(), this does not touch the documents and the icons of the tabs.
 */
void EditorTabs::applyTagListPrefs()
{
	for (int i = 0; i < count(); i++) {
		if (EditorPage* pPage = pageAt(i))
			pPage->getTagList()->applyPrefs();
	}
	qCDebug(lcEditorTabs) << "tag list colours applied to" << count()
		<< "tabs";
}

/**
 * Fills a list with the paths and cursor positions of all files currently
 * open.
 * @param	list	The list to fill
 */
void EditorTabs::getOpenFiles(FileLocationList& list)
{
	int i;
	EditorPage* pPage;
	uint nLine, nCol;

	// Iterate over all editor pages
	for (i = 0; i < count(); i++) {
		if ((pPage = pageAt(i)) == nullptr)
			continue;

		// Obtain file and cursor position information
		if (!pPage->getCursorPos(nLine, nCol)) {
			nLine = 1;
			nCol = 1;
		}

		// Create a new list item
		list.append(new FileLocation(pPage->getFilePath(), nLine, nCol));
	}
}

/**
 * Constructs a list bookmarks set to open files.
 * Used to store all currently set bookmarks when a session is closed.
 * @param	fll	The list to fill
 */
void EditorTabs::getBookmarks(FileLocationList& fll)
{
	int i;
	EditorPage* pPage;

	// Iterate over all editor pages
	for (i = 0; i < count(); i++) {
		if ((pPage = pageAt(i)) != nullptr)
			pPage->getBookmarks(fll);
	}
}

/**
 * Assigns bookmarks to open files.
 * Called when a session is opened, to restore any bookmarks set to existing
 * editor pages.
 * @param	fll	A list of bookmark positions
 */
void EditorTabs::setBookmarks(FileLocationList& fll)
{
	EditorMap::iterator itr;
	int nApplied = 0;

	// Iterate over the list of bookmarks
	for (FileLocation* pLoc : std::as_const(fll)) {
		itr = m_mapEdit.find(pLoc->m_sPath);
		// Get the relevant page, if any
		if (itr != m_mapEdit.end()) {
			(*itr)->addBookmark(pLoc->m_nLine);
			nApplied++;
		}
	}

	qCDebug(lcEditorTabs) << "bookmarks applied:" << nApplied << "of"
		<< fll.count();
}

/**
 * Fills a QueryView object with the list of currently active bookmarks.
 * @param	pView	The widget to use for displaying bookmarks
 */
void EditorTabs::showBookmarks(QueryView* pView)
{
	int i;
	EditorPage* pPage;
	// owns its items
	FileLocationList fll;

	// Iterate over all editor pages
	for (i = 0; i < count(); i++) {
		if ((pPage = pageAt(i)) == nullptr)
			continue;

		// Obtain file and cursor position information
		pPage->getBookmarks(fll);

		// Populate the view
		for (FileLocation* pLoc : std::as_const(fll)) {
			pView->addRecord("", pLoc->m_sPath,
				QString::number(pLoc->m_nLine + 1),
				pPage->getLineContents(pLoc->m_nLine + 1));
		}

		qDeleteAll(fll);
		fll.clear();
	}
}

/**
 * Removes an editor page.
 * If there are unsaved changes, the user is prompted, and the file is closed
 * according to the user's choice.
 * @param	pPage	The EditorPage object to remove
 */
void EditorTabs::slotRemovePage(QWidget* pPage)
{
	removePage(pPage, false);
}

/**
 * Handles the "View->Show/Hide Tag List" menu item.
 * Shows/hides the tag list for the current page, and sets the default values
 * for all pages.
 */
void EditorTabs::slotToggleTagList()
{
	// Change the default value
	const bool bShown = !EditorPage::isTagListShown();
	EditorPage::setTagListShown(bShown);
	emit tagListShownChanged(bShown);

	// Apply for the current page, if any
	if (EditorPage* pPage = getCurrentPage())
		pPage->applyDefaultLayout();
}

/**
 * Handles the "View->Toggle Markdown Preview" menu item.
 * Shows/hides the preview for the current page, if it is a Markdown file, and
 * sets the default value for all pages.
 */
void EditorTabs::slotTogglePreview()
{
	togglePreview(getCurrentPage());
}

/**
 * Shows or hides the previews of all Markdown files.
 * The other pages follow when they become the current one.
 * @param	pPage	The page to select, nullptr to change only the default value
 */
void EditorTabs::togglePreview(EditorPage* pPage)
{
	// Change the default value first. If the page was selected before, hiding could
	// render a preview only to hide it
	const bool bShown = !EditorPage::isPreviewShown();
	EditorPage::setPreviewShown(bShown);
	qCDebug(lcEditorTabs) << "preview toggled:" << bShown << "for"
		<< (pPage ? pPage->getFilePath() : QString());
	emit previewShownChanged(bShown);
	updatePreviewButtons();

	if (pPage == nullptr)
		return;

	// A page gets the new layout when it is selected
	if (pPage == getCurrentPage())
		pPage->applyDefaultLayout();
	else
		setCurrentWidget(pPage);
}

/**
 * Finds the button that shows or hides the preview.
 * @param	nIndex	The index of a tab
 * @return	The button, nullptr if the tab has none
 */
QToolButton* EditorTabs::previewButton(int nIndex) const
{
	// The style decides at which side the close button is
	for (const auto side : {QTabBar::LeftSide, QTabBar::RightSide}) {
		const QWidget* pHolder = tabBar()->tabButton(nIndex, side);
		if (pHolder == nullptr)
			continue;

		if (auto* pButton = pHolder->findChild<QToolButton*>(PREVIEW_BUTTON))
			return pButton;
	}

	return nullptr;
}

/**
 * Adds or removes the button for the preview, depending on the type of the file, and
 * shows what a click does.
 * @param	nIndex	The index of a tab
 */
void EditorTabs::updatePreviewButton(int nIndex)
{
	EditorPage* pPage = pageAt(nIndex);
	QToolButton* pButton = previewButton(nIndex);

	if (pPage == nullptr || !pPage->isMarkdown()) {
		if (pButton != nullptr)
			removePreviewButton(nIndex, pButton);
		return;
	}

	if (pButton == nullptr) {
		pButton = new QToolButton();
		pButton->setObjectName(PREVIEW_BUTTON);

		// Show the button between the icon of the file and its name. At the right side of
		// a tab, it comes after both anyway
		TabIcon* pIcon = nullptr;
		if (FilterButton::tabSide(this) == QTabBar::LeftSide)
			pIcon = new TabIcon(tabIcon(nIndex), iconSize());
		FilterButton::addToTab(this, nIndex, pButton, pIcon);
		if (pIcon != nullptr)
			setTabIcon(nIndex, QIcon());

		// The tab may be moved, so its index is not kept
		connect(pButton, &QToolButton::clicked, pPage,
			[this, pPage]() { togglePreview(pPage); });
		qCDebug(lcEditorTabs) << "preview button added to tab" << nIndex
			<< pPage->getFilePath();
	}

	const bool bShown = EditorPage::isPreviewShown();
	pButton->setIcon(bShown ? icons().previewHide : icons().previewShow);
	FilterButton::setHelp(pButton, bShown ? i18n("Hide the preview") :
		i18n("Show the preview"));
}

/**
 * Removes the button for the preview from a tab.
 * @param	nIndex	The index of the tab
 * @param	pButton	The button of this tab
 */
void EditorTabs::removePreviewButton(int nIndex, QToolButton* pButton)
{
	QWidget* pHolder = pButton->parentWidget();
	const TabIcon* pIcon = fileIcon(nIndex);
	const auto side = tabBar()->tabButton(nIndex, QTabBar::LeftSide) == pHolder ?
		QTabBar::LeftSide : QTabBar::RightSide;

	// The tab bar only hides a widget that is replaced
	tabBar()->setTabButton(nIndex, side, nullptr);
	if (pIcon != nullptr)
		setTabIcon(nIndex, pIcon->icon());
	pHolder->deleteLater();
	qCDebug(lcEditorTabs) << "preview button removed from tab" << nIndex
		<< tabToolTip(nIndex);
}

/**
 * Updates the buttons for the preview on all tabs.
 */
void EditorTabs::updatePreviewButtons()
{
	for (int i = 0; i < count(); i++)
		updatePreviewButton(i);
}

/**
 * @param	nIndex	The index of a tab
 * @return	The widget that shows the icon of the file, nullptr if the tab bar draws it
 */
TabIcon* EditorTabs::fileIcon(int nIndex) const
{
	const QToolButton* pButton = previewButton(nIndex);
	if (pButton == nullptr)
		return nullptr;

	for (QObject* pChild : pButton->parentWidget()->children()) {
		if (auto* pIcon = dynamic_cast<TabIcon*>(pChild))
			return pIcon;
	}

	return nullptr;
}

/**
 * Changes the icon of the file on a tab. Use this instead of setTabIcon().
 * @param	nIndex	The index of the tab
 * @param	icon	The new icon
 */
void EditorTabs::setFileIcon(int nIndex, const QIcon& icon)
{
	if (TabIcon* pIcon = fileIcon(nIndex))
		pIcon->setIcon(icon);
	else
		setTabIcon(nIndex, icon);
}

/**
 * Handles drags entering an empty tab widget, or the tab bar.
 * The event is accepted if the dragged object is a list of URLs.
 * @param	pEvent	The drag enter event object
 */
void EditorTabs::dragEnterEvent(QDragEnterEvent* pEvent)
{
	if (pEvent->mimeData()->hasUrls())
		pEvent->acceptProposedAction();
	else
		pEvent->ignore();
}

/**
 * Handles drag events over an empty tab widget, or over the tab bar.
 * The event is accepted if the dragged object is a list of URLs.
 * @param	pEvent	The drag move event object
 */
void EditorTabs::dragMoveEvent(QDragMoveEvent* pEvent)
{
	if (pEvent->mimeData()->hasUrls())
		pEvent->acceptProposedAction();
	else
		pEvent->ignore();
}

/**
 * Handles file drops over an empty tab widget, or over the tab bar.
 * @param	pEvent	The drop event object
 */
void EditorTabs::dropEvent(QDropEvent* pEvent)
{
	emit filesDropped(pEvent);
}

/**
 * Called when an editor tab is dragged with the Ctrl key held.
 * Initialises the drag operation with a URL that corresponds to the path of
 * the file being edited in the corresponding page. A page without a file
 * (a new, unsaved file) starts no drag.
 * This slot is connected to the initiateDrag() signal emitted by the tab
 * widget.
 * @param	pWidget	The page whose tab is being dragged
 */
void EditorTabs::slotInitiateDrag(QWidget* pWidget)
{
	const QString sPath = filePath(pWidget);
	if (sPath.isEmpty())
		return;

	// Create a URL list containing the appropriate file path
	QMimeData* pData = new QMimeData;
	pData->setUrls({QUrl::fromLocalFile(sPath)});

	// Start the drag
	QDrag* pDrag = new QDrag(this);
	pDrag->setMimeData(pData);
	qCDebug(lcEditorTabs) << "dragging" << sPath;
	pDrag->exec(Qt::CopyAction);
}

/**
 * Changes the tab icon of a modified file.
 * @param	pEditPage	The editor page whose file was modified
 * @param	bModified	true if the file has changed its status to modified,
 *						false otherwise (i.e., when undo operations restore it
 *						to its original contents.)
 */
void EditorTabs::slotFileModified(EditorPage* pEditPage, bool bModified)
{
	setFileIcon(indexOf(pEditPage), bModified ? icons().save : icons().rw);
}

/**
 * Saves all files open for editing.
 */
void EditorTabs::slotSaveAll()
{
	int i;
	EditorPage* pPage;

	// Iterate through pages
	for (i = 0; i < count(); i++) {
		if ((pPage = pageAt(i)) != nullptr)
			pPage->save();
	}
}

/**
 * Selects the page to the left of the current one.
 */
void EditorTabs::slotGoLeft()
{
	int nIndex;

	nIndex = currentIndex();
	if (nIndex > 0) {
		nIndex--;
		setCurrentIndex(nIndex);
	}
}

/**
 * Selects the page to the right of the current one.
 */
void EditorTabs::slotGoRight()
{
	int nIndex;

	nIndex = currentIndex();
	if (nIndex < count() - 1) {
		nIndex++;
		setCurrentIndex(nIndex);
	}
}

/**
 * Fills the main window's "Window" menu with the current list of file tabs.
 * This slot is attached to the aboutToShow() signal, emitted by the Window
 * popup menu.
 */
void EditorTabs::slotFillWindowMenu()
{
	int i;

	// Delete old menu items
	qDeleteAll(m_listWindowActions);
	m_listWindowActions.clear();

	// Add new items
	for (i = 0; i < count(); i++) {
		const QString sLabel = (i < 10) ?
			QStringLiteral("&%1 %2").arg(QString::number(i), tabText(i)) :
			tabText(i);
		QAction* pAction = m_pWindowMenu->addAction(sLabel);
		pAction->setData(i);
		m_listWindowActions.append(pAction);
	}

	qCDebug(lcEditorTabs) << "window menu filled:" << count() << "entries";
}

/**
 * Sets the current page to the one selected in the "Window" menu.
 * This slot is attached to the triggered() signal, emitted by the "Window"
 * popup menu. Actions not added by slotFillWindowMenu() are ignored.
 * @param	pAction	The triggered action
 */
void EditorTabs::slotWindowMenuTriggered(QAction* pAction)
{
	int nIndex;

	if (!m_listWindowActions.contains(pAction))
		return;

	nIndex = pAction->data().toInt();
	if (nIndex >= 0 && nIndex < count())
		setCurrentIndex(nIndex);
}

/**
 * Closes an edited file or an image, and removes its page.
 * Once a file has been closed, its page is removed from the tab widget stack,
 * and all other references to it are removed.
 * Note that the operation may fail if the user chooses not to close the file
 * when prompted for unsaved changes.
 * @param	pPage	The EditorPage or ImagePage object to remove
 * @param	bForce	true to close the page even if there are unsaved changes,
 *					false otherwise
 * @return	true if the page was removed, false otherwise
 */
bool EditorTabs::removePage(QWidget* pPage, bool bForce)
{
	EditorPage* pEditPage;
	QString sFilePath;

	// An image has no document, so the main window has nothing to clean up
	if (qobject_cast<ImagePage*>(pPage)) {
		removeTab(indexOf(pPage));
		qCDebug(lcEditorTabs) << "image closed:" << filePath(pPage)
			<< "tabs left:" << count();
		pPage->deleteLater();
		if (currentWidget() == nullptr)
			slotCurrentChanged(-1);
		return true;
	}

	pEditPage = qobject_cast<EditorPage*>(pPage);
	if (!pEditPage)
		return false;

	// Store the file path for later
	sFilePath = pEditPage->getFilePath();

	// Close the edited file (may fail if the user aborts the action)
	if (!pEditPage->close(bForce)) {
		qCDebug(lcEditorTabs) << "close refused for" << sFilePath;
		return false;
	}

	// Remove the page and all references to it
	detachFile(pEditPage);
	removeTab(indexOf(pPage));
	qCDebug(lcEditorTabs) << "page closed:" << sFilePath << "tabs left:"
		<< count();

	// Update the new state if no other page exists (if another page has
	// become active, it will update the new state, so there is no need for
	// special handling)
	if (currentWidget() == nullptr)
		slotCurrentChanged(-1);

	// Notify the page has been removed
	emit editorRemoved(pEditPage);
	return true;
}

/**
 * Creates the context menu of the tabs.
 * The actions work on the page whose tab was clicked (m_pMenuPage), which is
 * not always the current one.
 */
void EditorTabs::createTabMenu()
{
	m_pTabMenu = new QMenu(this);
	m_pTabMenu->setObjectName("tab_menu");

	const auto add = [this](const QString& sText, const char* szName,
		const char* szIcon, auto slot) {
		QAction* pAction = m_pTabMenu->addAction(
			QIcon::fromTheme(QLatin1String(szIcon)), sText);
		pAction->setObjectName(QLatin1String(szName));
		connect(pAction, &QAction::triggered, this, slot);
		return pAction;
	};

	// Move the tab
	m_listLeftActions << add(i18n("&Move Left"), "tab_move_left",
		"go-previous", [this]() { moveMenuTab(indexOf(m_pMenuPage) - 1); });
	m_listRightActions << add(i18n("Move &Right"), "tab_move_right",
		"go-next", [this]() { moveMenuTab(indexOf(m_pMenuPage) + 1); });
	m_listLeftActions << add(i18n("Move &First"), "tab_move_first",
		"go-first", [this]() { moveMenuTab(0); });
	m_listRightActions << add(i18n("Move Las&t"), "tab_move_last",
		"go-last", [this]() { moveMenuTab(count() - 1); });

	// Close tabs
	m_pTabMenu->addSeparator();
	add(i18n("&Close"), "tab_close",
		"tab-close", [this]() { slotCloseRequested(indexOf(m_pMenuPage)); });
	m_pCloseOthersAction = add(i18n("Close &Others"), "tab_close_others",
		"tab-close-other", [this]() {
		const int nTab = indexOf(m_pMenuPage);
		closeTabs(tabs(0, nTab) + tabs(nTab + 1, count()));
	});
	m_listLeftActions << add(i18n("Close L&eft"), "tab_close_left",
		"view-left-close", [this]() {
		closeTabs(tabs(0, indexOf(m_pMenuPage)));
	});
	m_listRightActions << add(i18n("Close Ri&ght"), "tab_close_right",
		"view-right-close", [this]() {
		closeTabs(tabs(indexOf(m_pMenuPage) + 1, count()));
	});
	add(i18n("Close &All"), "tab_close_all",
		"window-close", [this]() { emit closeAllRequested(); });

	// Save files
	m_pTabMenu->addSeparator();
	m_pSaveAction = add(i18n("&Save"), "tab_save",
		"document-save", [this]() {
		if (auto* pPage = qobject_cast<EditorPage*>(m_pMenuPage))
			pPage->save();
	});
	m_pSaveAsAction = add(i18n("Sa&ve As..."), "tab_save_as",
		"document-save-as", [this]() {
		if (auto* pPage = qobject_cast<EditorPage*>(m_pMenuPage))
			pPage->saveAs();
	});
	m_pSaveAllAction = add(i18n("Save Al&l"), "tab_save_all",
		"document-save-all", &EditorTabs::slotSaveAll);

	// Copy the path
	m_pTabMenu->addSeparator();
	m_pCopyPathAction = add(i18n("Copy &Path"), "tab_copy_path",
		"edit-copy-path", &EditorTabs::slotCopyPath);
}

/**
 * Shows the context menu of a tab.
 * The clicked tab does not become the current one.
 * This slot is connected to the customContextMenuRequested() signal of the
 * tab bar.
 * @param	ptLocal	The clicked point, in coordinates of the tab bar
 */
void EditorTabs::slotTabBarMenu(const QPoint& ptLocal)
{
	const int nTab = tabBar()->tabAt(ptLocal);

	EditorPage* pEditPage = pageAt(nTab);
	m_pMenuPage = widget(nTab);
	if (!pEditPage && !qobject_cast<ImagePage*>(m_pMenuPage))
		return;

	for (QAction* pAction : std::as_const(m_listLeftActions))
		pAction->setEnabled(nTab > 0);
	for (QAction* pAction : std::as_const(m_listRightActions))
		pAction->setEnabled(nTab < count() - 1);
	m_pCloseOthersAction->setEnabled(count() > 1);
	m_pSaveAction->setEnabled(pEditPage && pEditPage->isModified());
	m_pSaveAsAction->setEnabled(pEditPage != nullptr);
	m_pSaveAllAction->setEnabled(anyModified(pages(0, count())));
	m_pCopyPathAction->setEnabled(!filePath(m_pMenuPage).isEmpty());

	qCDebug(lcEditorTabs) << "tab menu for tab" << nTab << "of" << count();
	m_pTabMenu->popup(tabBar()->mapToGlobal(ptLocal));
}

/**
 * Moves the tab for which the context menu was opened, and keeps it visible.
 * @param	nTo	The new index of the tab
 */
void EditorTabs::moveMenuTab(int nTo)
{
	const int nFrom = indexOf(m_pMenuPage);

	if (nFrom < 0 || nTo < 0 || nTo >= count())
		return;

	tabBar()->moveTab(nFrom, nTo);
	scrollToTab(nTo);
}

/**
 * Closes other tabs than the one for which the context menu was opened.
 * The user is asked once about unsaved changes. Nothing is closed if the page
 * of the menu does not exist any more, as the list was made from its position.
 * @param	listTabs	The pages to close, without the page of the menu
 */
void EditorTabs::closeTabs(const QList<QWidget*>& listTabs)
{
	QList<EditorPage*> listPages;

	if (!m_pMenuPage)
		return;

	for (QWidget* pPage : listTabs) {
		if (auto* pEditPage = qobject_cast<EditorPage*>(pPage))
			listPages << pEditPage;
	}
	if (!prepareClose(listPages))
		return;

	// Otherwise each closed page would activate the next one
	if (listTabs.contains(currentWidget()))
		setCurrentWidget(m_pMenuPage);

	for (QWidget* pPage : listTabs) {
		if (!removePage(pPage, true)) {
			qCWarning(lcEditorTabs) << "closing tabs stopped: a page could not"
				" be closed";
			return;
		}
	}

	qCDebug(lcEditorTabs) << "tabs closed:" << listTabs.size();
}

/**
 * Gives the keyboard focus back to the page after its tab was moved.
 * The tab bar takes the focus when the current tab is moved.
 * This slot is connected to the tabMoved() signal of the tab bar, which is
 * emitted for drags, too.
 * @param	nFrom	The old index of the tab
 * @param	nTo		The new index of the tab
 */
void EditorTabs::slotTabMoved(int nFrom, int nTo)
{
	qCDebug(lcEditorTabs) << "tab moved from" << nFrom << "to" << nTo;
	if (m_pCurPage && widget(nTo) == m_pCurPage)
		m_pCurPage->setEditorFocus();
	else if (auto* pImage = qobject_cast<ImagePage*>(currentWidget());
		pImage && widget(nTo) == pImage) {
		pImage->setFocus();
	}
}

/**
 * Copies the full path of the file for which the context menu was opened to
 * the clipboard.
 */
void EditorTabs::slotCopyPath()
{
	if (!m_pMenuPage)
		return;

	const QString sPath = filePath(m_pMenuPage);
	QApplication::clipboard()->setText(sPath, QClipboard::Clipboard);
	qCDebug(lcEditorTabs) << "path copied:" << sPath;
}
