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

#include <QAction>
#include <QFile>
#include <QList>
#include <QLoggingCategory>
#include <QMenu>
#include <QMessageBox>
#include <QTabBar>
#include <KLocalizedString>
#include "query/filterbutton.h"
#include "query/querywidget.h"
#include "frontends/sessionfile.h"

Q_LOGGING_CATEGORY(lcQueryWidget, "kscope.query.widget", QtInfoMsg)

namespace
{
/**
 * Settings shared by all query widgets, passed in by the application.
 */
struct QueryTabSettings
{
	/** Tab icon of an unlocked page. */
	QIcon iconUnlocked;
	
	/** Tab icon of a locked page. */
	QIcon iconLocked;
	
	/** true to show brief captions on the tabs. */
	bool bBrief = false;
};

/**
 * @return	The shared query tab settings
 */
QueryTabSettings& settings()
{
	static QueryTabSettings s;
	return s;
}
}

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
QueryWidget::QueryWidget(QWidget* pParent) : QWidget(pParent)
{
	setupUi(this);

	// Pages can be closed by clicking their tabs
	m_pQueryTabs->setTabsClosable(true);
	
	// Change the lock action state according to the current page
	connect(m_pQueryTabs, &QTabWidget::currentChanged, this,
		&QueryWidget::slotCurrentChanged);
	
	// Close a query when its tab button is clicked
	connect(m_pQueryTabs, &QTabWidget::tabCloseRequested, this,
		&QueryWidget::slotClosePage);

	// Show the page menu when requested over the tab bar
	m_pQueryTabs->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_pQueryTabs->tabBar(), &QWidget::customContextMenuRequested, this,
		&QueryWidget::slotTabBarMenu);
}

/**
 * Class destructor.
 */
QueryWidget::~QueryWidget()
{
}

/**
 * Runs a query in a query page.
 * A query page is first selected, with a new one created if required. The
 * method then creates a Cscope process and runs the query.
 * @param	nType	The query's numeric type code
 * @param	sText	The query's text, as entered by the user
 * @param	bCase		true for case-sensitive queries, false otherwise
 */
void QueryWidget::initQuery(uint nType, const QString& sText, bool bCase)
{
	QueryPage* pPage;
	
	// Make sure we have a query page
	findQueryPage();
	pPage = qobject_cast<QueryPage*>(currentPage());
			
	// Use the current page, or a new page if the current one is locked
	if (pPage == nullptr || pPage->isLocked()) {
		addQueryPage();
		pPage = qobject_cast<QueryPage*>(currentPage());
	}
	
	if (pPage == nullptr) {
		qCWarning(lcQueryWidget) << "no query page for a query of type" << nType;
		return;
	}

	// Reset the page's results list
	pPage->clear();
	pPage->query(nType, sText, bCase);
	
	// Set the page's tab text according to the new query
	setPageCaption(pPage);
}

/**
 * Applies the user's colour and font preferences to all pages.
 */
void QueryWidget::applyPrefs()
{
	QueryPageBase* pPage;
	int nPages, i;

	// Iterate query pages
	nPages = m_pQueryTabs->count();
	for (i = 0; i < nPages; i++) {
		pPage = qobject_cast<QueryPageBase*>(m_pQueryTabs->widget(i));
		if (pPage == nullptr) {
			qCWarning(lcQueryWidget) << "unexpected page type at" << i;
			continue;
		}
		
		pPage->applyPrefs();
		setPageCaption(pPage);
	}
	
	qCDebug(lcQueryWidget) << "preferences applied to" << nPages << "pages";
}

/**
 * Loads all pages saved when the project was closed.
 * The files stay until savePages() is called, so that the pages are not lost if
 * the program ends without it.
 * @param	sProjPath		The full path of the project directory
 * @param	slFiles	The list of query file names to load
 * @return	The names of files that exist but are damaged or of an older version.
 *			These files stay on disk
 */
QStringList QueryWidget::loadPages(const QString& sProjPath,
	const QStringList& slFiles)
{
	QStringList::ConstIterator itr;
	QueryPageBase* pPage;
	QStringList slUnreadable;
	
	m_slLoadedFiles.clear();
	
	// Iterate through query files
	for (itr = slFiles.begin(); itr != slFiles.end(); ++itr) {
		// Two pages cannot share a file
		if (m_slLoadedFiles.contains(*itr)) {
			qCWarning(lcQueryWidget) << "page listed twice:" << *itr;
			continue;
		}
		
		// Set the target page, based on the file type (query or history)
		if ((*itr).startsWith("History")) {
			findHistoryPage();
			pPage = m_pHistPage;
		}
		else {
			findQueryPage();
			pPage = currentPage();
		}
		
		if (pPage == nullptr) {
			qCWarning(lcQueryWidget) << "no page to load" << *itr;
			continue;
		}

		// Load a query file to this page, and lock the page
		if (pPage->load(sProjPath, *itr)) {
			setPageCaption(pPage);
			setPageLocked(pPage, true);
			m_slLoadedFiles.append(*itr);
		}
		else if (SessionFile::isUnreadable(sProjPath, *itr)) {
			slUnreadable.append(*itr);
		}
	}
	
	qCDebug(lcQueryWidget) << "pages loaded:" << m_slLoadedFiles.size() << "of"
		<< slFiles.size() << "unreadable:" << slUnreadable.size();
	return slUnreadable;
}

/**
 * Stores all pages marked for saving into files in the project directory.
 * Files of loaded pages that were closed, unlocked or used for another query
 * are deleted. No other files are.
 * @param	sProjPath		The full path of the project directory
 * @param	slFiles			Holds a list of query file names, upon return
 */
void QueryWidget::savePages(const QString& sProjPath, QStringList& slFiles)
{
	int nPageCount, i;
	QueryPageBase* pPage;
	QString sFileName;
	
	// Iterate pages
	nPageCount = m_pQueryTabs->count();
	for (i = 0; i < nPageCount; i++) {
		pPage = qobject_cast<QueryPageBase*>(m_pQueryTabs->widget(i));
		if (pPage == nullptr) {
			qCWarning(lcQueryWidget) << "unexpected page type at" << i;
			continue;
		}
		
		if (pPage->shouldSave()) {
			// Store this query page
			if (pPage->save(sProjPath, sFileName)) {
				slFiles.append(sFileName);
			}
			else if (!pPage->fileName().isEmpty()) {
				// The page as it was loaded is better than none
				qCDebug(lcQueryWidget) << "previous file kept:"
					<< pPage->fileName();
				slFiles.append(pPage->fileName());
			}
		}
	}
	
	// Delete the outdated files
	for (const QString& sLoaded : std::as_const(m_slLoadedFiles)) {
		if (slFiles.contains(sLoaded))
			continue;
		
		if (QFile::remove(sProjPath + "/" + sLoaded))
			qCDebug(lcQueryWidget) << "outdated file removed:" << sLoaded;
		else
			qCWarning(lcQueryWidget) << "cannot remove" << sLoaded;
	}
	m_slLoadedFiles.clear();
}

/**
 * Adds a new position record to the active history page.
 * @param	sFile	The file path
 * @param	nLine	The line number
 * @param	sText	The contents of the line pointed to by the file path and
 * 					line number
 */
void QueryWidget::addHistoryRecord(const QString& sFile, uint nLine, 
	const QString& sText)
{
	// Validate file name and line number
	if (sFile.isEmpty() || nLine == 0)
		return;
	
	// Do nothing if history logging is disabled
	if (!m_bHistEnabled)
		return;

	// Make sure there is an active history page	
	findHistoryPage();
			
	// Add the position entry to the active page
	m_pHistPage->addRecord(sFile, nLine, sText);
}

/**
 * Sets the tab caption and tool-tip for the given page.
 * @param	pPage	The page whose tab needs to be changed
 */
void QueryWidget::setPageCaption(QueryPageBase* pPage)
{
	int nIndex = m_pQueryTabs->indexOf(pPage);
	
	if (nIndex < 0)
		return;
	
	m_pQueryTabs->setTabText(nIndex, pPage->getCaption(settings().bBrief));
	m_pQueryTabs->setTabToolTip(nIndex, pPage->getCaption());
}

/**
 * Puts a filter button on the tab of a page.
 * @param	pPage	The page
 */
void QueryWidget::addFilterButton(QueryPageBase* pPage)
{
	FilterButton* pButton = pPage->createFilterButton();

	// Unlike a click on the tab, one on the button does not select the page
	connect(pButton, &FilterButton::aboutToAct, pPage,
		[this, pPage]() { setCurrentPage(pPage); });
	FilterButton::addToTab(m_pQueryTabs, m_pQueryTabs->indexOf(pPage), pButton);
}

/**
 * Sets the tab icons of unlocked and locked pages.
 * Called by the application before any query widget is created.
 * @param	iconUnlocked	The icon of an unlocked page
 * @param	iconLocked		The icon of a locked page
 */
void QueryWidget::setTabIcons(const QIcon& iconUnlocked, const QIcon& iconLocked)
{
	settings().iconUnlocked = iconUnlocked;
	settings().iconLocked = iconLocked;
	qCDebug(lcQueryWidget) << "tab icons set; null:" << iconUnlocked.isNull()
		<< iconLocked.isNull();
}

/**
 * Selects brief or full captions for the page tabs.
 * The full caption is always shown as the tab's tool tip. Takes effect for
 * existing pages on the next applyPrefs().
 * @param	bBrief	true for brief captions, false for full ones
 */
void QueryWidget::setBriefCaptions(bool bBrief)
{
	settings().bBrief = bBrief;
	qCDebug(lcQueryWidget) << "brief captions:" << bBrief;
}

/**
 * Creates a new query page, and adds it to the tab widget.
 * The new page is set as the current one.
 */
void QueryWidget::addQueryPage()
{
	QueryPage* pPage;
	QString sTitle;

	// Create the page
	pPage = new QueryPage(this);

	// Add the page, and set it as the current one
	m_pQueryTabs->insertTab(m_nQueryPages++, pPage, settings().iconUnlocked,
		"Query");
	addFilterButton(pPage);
	setCurrentPage(pPage);
	
	// Emit the lineRequested() signal when a query record is selected on 
	// this page
	connect(pPage, &QueryPageBase::lineRequested, this,
		&QueryWidget::slotRequestLine);
	
	qCDebug(lcQueryWidget) << "query page added; query pages:" << m_nQueryPages
		<< "tabs:" << m_pQueryTabs->count();
}

/**
 * Asks for a query on a new page. The page is not created here, as the user may still
 * cancel the query.
 */
void QueryWidget::slotNewQueryPage()
{
	qCDebug(lcQueryWidget) << "query on a new page requested";
	emit newQuery();
}

/**
 * Locks or unlocks a query.
 * This slot is connected to the toggled() signal of the lock query button.
 * @param	bOn	true if the new state of the button is "on", false if it is
 *				"off"
 */
void QueryWidget::slotLockCurrent(bool bOn)
{
	QueryPageBase* pPage;
	
	pPage = currentPage();
	
	if (pPage != nullptr)
		setPageLocked(pPage, bOn);
}

/**
 * Locks or unlocks a query, by toggling the current state.
 */
void QueryWidget::slotLockCurrent()
{
	QueryPageBase* pPage;
	
	pPage = currentPage();
	if (pPage != nullptr)
		setPageLocked(pPage, !pPage->isLocked());
}

/**
 * Reruns the query whose results are displayed in the current page.
 */
void QueryWidget::slotRefreshCurrent()
{
	QueryPage* pPage;
	
	// Make sure the current page is a valid, non-empty one
	pPage = qobject_cast<QueryPage*>(currentPage());
	if (pPage == nullptr)
		return;
	
	// Clear the current page contents
	pPage->refresh();
}

/**
 * Opens the filter dialogue for the current page. Nothing happens without a page.
 */
void QueryWidget::slotFilterCurrent()
{
	QueryPageBase* pPage = currentPage();
	
	qCDebug(lcQueryWidget) << "filter page" << m_pQueryTabs->currentIndex();
	if (pPage != nullptr)
		pPage->filter();
}

/**
 * Removes the filters of the current page. Nothing happens without a page.
 */
void QueryWidget::slotShowAllCurrent()
{
	QueryPageBase* pPage = currentPage();
	
	qCDebug(lcQueryWidget) << "show all of page" << m_pQueryTabs->currentIndex();
	if (pPage != nullptr)
		pPage->showAll();
}

/**
 * Selects the next query result record in the current query page.
 */
void QueryWidget::slotNextResult()
{
	QueryPage* pPage;

	// Select the next record in the current page
	pPage = qobject_cast<QueryPage*>(currentPage());
	if (pPage != nullptr)
		pPage->selectNext();
}

/**
 * Selects the next query result record in the current query page.
 */
void QueryWidget::slotPrevResult()
{
	QueryPage* pPage;

	// Select the next record in the current page
	pPage = qobject_cast<QueryPage*>(currentPage());
	if (pPage != nullptr)
		pPage->selectPrev();
}

/**
 * Closes the current query page.
 */
void QueryWidget::slotCloseCurrent()
{
	// Close the current page
	closePage(currentPage());
}

/**
 * Closes all query pages.
 */
void QueryWidget::slotCloseAll()
{
	int nPageCount, i;
	QWidget* pPage;
	
	// Close all pages
	nPageCount = m_pQueryTabs->count();
	for (i = 0; i < nPageCount; i++) {
		pPage = m_pQueryTabs->widget(0);
		m_pQueryTabs->removeTab(0);
		delete pPage;
	}
	
	// No pages left: new query pages are inserted from the first position
	m_pHistPage = nullptr;
	m_nQueryPages = 0;
	qCDebug(lcQueryWidget) << "all pages closed:" << nPageCount;
}

/**
 * Handles the "Go->Back" menu command.
 * Moves to the previous position in the position history.
 */
void QueryWidget::slotHistoryPrev()
{
	if (m_pHistPage != nullptr) {
		m_bHistEnabled = false;
		m_pHistPage->selectPrev();
		m_bHistEnabled = true;
	}
}

/**
 * Handles the "Go->Forward" menu command.
 * Moves to the next position in the position history.
 */
void QueryWidget::slotHistoryNext()
{
	if (m_pHistPage != nullptr) {
		m_bHistEnabled = false;
		m_pHistPage->selectNext();
		m_bHistEnabled = true;
	}
}

/**
 * Sets the active history page, if any, as the current page.
 */
void QueryWidget::selectActiveHistory()
{
	if (m_pHistPage)
		setCurrentPage(m_pHistPage);
}

/**
 * Attaches the page operations menu to this widget.
 * The page menu is a popup menu that handles such operations as opening a
 * new page, closing a page, locking a page, etc.
 * @param	pMenu		Pointer to the popup menu
 * @param	pLockAction	Pointer to the "Lock/Unlock" toggle action
 */
void QueryWidget::setPageMenu(QMenu* pMenu, QAction* pLockAction)
{ 
	m_pPageMenu = pMenu;
	m_pLockAction = pLockAction;
	qCDebug(lcQueryWidget) << "page menu set:" << (pMenu != nullptr)
		<< "lock action set:" << (pLockAction != nullptr);
}

/**
 * Emits a signal indicating a certain source file and line number are
 * requested.
 * This slot is connected to the recordSelected() signal emitted by any of
 * the query pages. The signal emitted by this slot is used to display an
 * editor page at the requested line.
 * @param	sFileName	The file's path
 * @param	nLine		The requested line in the file
 */
void QueryWidget::slotRequestLine(const QString& sFileName, uint nLine)
{
	// Disable history if the request came from the active history page
	if (currentPage() == m_pHistPage)
		m_bHistEnabled = false;
		
	// Emit the signal
	emit lineRequested(sFileName, nLine);
	
	// Re-enable history
	if (currentPage() == m_pHistPage)
		m_bHistEnabled = true;
}

/**
 * Update the lock button when the current query page changes.
 * This slot is connected to the currentChanged() signal of the tab widget.
 * @param	nIndex	The index of the new current page (-1 if none)
 */
void QueryWidget::slotCurrentChanged(int nIndex)
{
	QueryPageBase* pPage;
	
	if (nIndex < 0 || m_pLockAction == nullptr)
		return;
	
	pPage = qobject_cast<QueryPageBase*>(m_pQueryTabs->widget(nIndex));
	if (pPage != nullptr)
		m_pLockAction->setChecked(pPage->isLocked());
}

/**
 * Closes the page whose close button was clicked.
 * This slot is connected to the tabCloseRequested() signal of the tab widget.
 * @param	nIndex	The index of the page to close
 */
void QueryWidget::slotClosePage(int nIndex)
{
	closePage(m_pQueryTabs->widget(nIndex));
}

/**
 * Removes the given page from the tab widget and deletes it.
 * The user is asked to confirm closing a locked page.
 * @param	pPage	The page to close (nothing happens if null)
 */
void QueryWidget::closePage(QWidget* pPage)
{
	QueryPageBase* pBase;
	
	if (pPage == nullptr)
		return;
	
	// Prompt the user before closing a locked query
	pBase = qobject_cast<QueryPageBase*>(pPage);
	if (pBase != nullptr && pBase->isLocked()) {
		if (QMessageBox::question(this, i18n("Close Query"),
			i18n("You about about to close a locked page.\nAre you sure?")) !=
			QMessageBox::Yes) {
			qCDebug(lcQueryWidget) << "closing a locked page cancelled";
			return;
		}
	}

	// Check if the closed page is the active history page
	if (pPage == m_pHistPage)
		m_pHistPage = nullptr;
	// Update the number of open query pages
	else if (!isHistoryPage(pPage))
		m_nQueryPages--;
	
	// Remove the page and delete the object
	m_pQueryTabs->removeTab(m_pQueryTabs->indexOf(pPage));
	delete pPage;
	
	qCDebug(lcQueryWidget) << "page closed; query pages:" << m_nQueryPages
		<< "tabs:" << m_pQueryTabs->count();
}

/**
 * Shows the page menu for a right click on the tab bar.
 * This slot is connected to the customContextMenuRequested() signal of the
 * tab bar.
 * @param	ptLocal	The clicked point, in tab bar coordinates
 */
void QueryWidget::slotTabBarMenu(const QPoint& ptLocal)
{
	int nIndex = m_pQueryTabs->tabBar()->tabAt(ptLocal);
	
	showPageMenu(nIndex < 0 ? nullptr : m_pQueryTabs->widget(nIndex),
		m_pQueryTabs->tabBar()->mapToGlobal(ptLocal));
}

/**
 * Displays the context menu for page operations.
 * Without a page under the mouse, only the "New" action (query_new) is
 * enabled while the menu is shown; the actions are shared with the toolbar,
 * so their previous states are restored afterwards.
 * @param	pPage		The page under the mouse, or nullptr
 * @param	ptGlobal	The point at which to show the menu
 */
void QueryWidget::showPageMenu(QWidget* pPage, const QPoint& ptGlobal)
{
	QList<QAction*> listActions;
	QList<bool> listEnabled;
	int i;
	
	if (m_pPageMenu == nullptr) {
		qCWarning(lcQueryWidget) << "no page menu set";
		return;
	}
	
	// Operations are on the current page, so we must ensure the clicked
	// tab becomes the current one
	if (pPage != nullptr) {
		setCurrentPage(pPage);
		qCDebug(lcQueryWidget) << "page menu for page"
			<< m_pQueryTabs->indexOf(pPage);
		m_pPageMenu->exec(ptGlobal);
		return;
	}
	
	// Clicked outside any page: disable everything but "New"
	for (QAction* pAction : m_pPageMenu->actions()) {
		if (pAction->isSeparator() ||
			pAction->objectName() == QLatin1String("query_new")) {
			continue;
		}
		
		listActions.append(pAction);
		listEnabled.append(pAction->isEnabled());
		pAction->setEnabled(false);
	}
	
	qCDebug(lcQueryWidget) << "page menu without a page; disabled:"
		<< listActions.size();
	m_pPageMenu->exec(ptGlobal);
	
	// Restore the actions' states
	for (i = 0; i < listActions.size(); i++)
		listActions[i]->setEnabled(listEnabled[i]);
}

/**
 * Locks/unlocks the give page.
 * @param	pPage	The page to lock or unlock
 * @param	bLock	true to lock the page, false to unlock it
 */
void QueryWidget::setPageLocked(QueryPageBase* pPage, bool bLock)
{
	if (!pPage->canLock())
		return;
		
	// Set the locking state of the current page
	pPage->setLocked(bLock);
	m_pQueryTabs->setTabIcon(m_pQueryTabs->indexOf(pPage),
		bLock ? settings().iconLocked : settings().iconUnlocked);
	qCDebug(lcQueryWidget) << "page" << pPage->getCaption() << "locked:"
		<< bLock;
		
	// There can only be one unlocked history page. Check if a non-active
	// query page is being unlocked
	if (isHistoryPage(pPage) && (pPage != m_pHistPage)	&& !bLock) {
		// Lock the active history page (may be null)
		if (m_pHistPage != nullptr)
			setPageLocked(m_pHistPage, true);
		
		// Set the unlock page as the new active history page
		m_pHistPage = static_cast<HistoryPage*>(pPage);
	}
}

/**
 * Ensures the current page is a query page that is ready to accept new
 * queries.
 * The function first checks the current page. If it is an unlocked query
 * page, then nothing needs to be done. Otherwise, it checks for the first
 * unlocked query page by iterating over all pages in the tab widget. If this
 * fails as well, a new query page is created.
 */
void QueryWidget::findQueryPage()
{
	QueryPage* pPage;
	int nPages, i;
	
	// First check if the current page is an unlocked query page
	pPage = qobject_cast<QueryPage*>(currentPage());
	if (pPage != nullptr) {
		if (!pPage->isLocked() && !pPage->isRunning())
			return;
	}
	
	// Look for the first unlocked query page
	nPages = m_pQueryTabs->count();
	for (i = 0; i < nPages; i++) {
		pPage = qobject_cast<QueryPage*>(m_pQueryTabs->widget(i));
		if (pPage != nullptr) {
			if (!pPage->isLocked() && !pPage->isRunning()) {
				setCurrentPage(pPage);
				return;
			}
		}
	}

	// Couldn't find an unlocked query page, create a new one
	addQueryPage();
}

/**
 * Ensures an active history page exists.
 * The active history page is the only unlocked history page. If one does not
 * exist, it is created.
 */
void QueryWidget::findHistoryPage()
{
	HistoryPage* pPage;
	int nPages, i;
	QString sTitle;
	
	// First check if the active history page is unlocked
	if (m_pHistPage != nullptr && !m_pHistPage->isLocked())
		return;
	
	// Look for the first unlocked history page
	nPages = m_pQueryTabs->count();
	for (i = 0; i < nPages; i++) {
		pPage = qobject_cast<HistoryPage*>(m_pQueryTabs->widget(i));
		if (pPage != nullptr && !pPage->isLocked()) {
			m_pHistPage = pPage;
			return;
		}
	}

	// Couldn't find an unlocked query page, create a new one
	m_pHistPage = new HistoryPage(this);

	// Add the page, and set it as the current one
	m_pQueryTabs->addTab(m_pHistPage, settings().iconUnlocked, QString());
	addFilterButton(m_pHistPage);
	setPageCaption(m_pHistPage);

	// Emit the lineRequested() signal when a query record is selected on 
	// this page
	connect(m_pHistPage, &QueryPageBase::lineRequested, this,
		&QueryWidget::slotRequestLine);
	
	qCDebug(lcQueryWidget) << "history page added; tabs:"
		<< m_pQueryTabs->count();
}
