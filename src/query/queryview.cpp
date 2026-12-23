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

#include <QApplication>
#include <QClipboard>
#include <QElapsedTimer>
#include <QHeaderView>
#include <QStyledItemDelegate>
#include <KLocalizedString>
#include "query/queryview.h"
#include "app/listprefs.h"
#include "frontends/classquery.h"
#include "frontends/cscopetool.h"
#include "project/projectbase.h"
#include "query/queryresultsmenu.h"
#include "query/queryviewdlg.h"
#include "query/searchresultsdlg.h"

Q_LOGGING_CATEGORY(lcQueryView, "kscope.query.view", QtInfoMsg)

/** Column holding the function names. */
#define FUNC_COL 0

/** Column holding the file paths. */
#define FILE_COL 1

/** Column holding the line numbers. */
#define LINE_COL 2

/** Column holding the texts of the lines. */
#define TEXT_COL 3

/** Data of the "No results" item, which no filter hides. */
#define NO_RESULTS_ROLE (Qt::UserRole + 1)

namespace {

/**
 * Shows file paths relative to the source root.
 */
class FileDelegate : public QStyledItemDelegate
{
public:
	using QStyledItemDelegate::QStyledItemDelegate;

	/**
	 * @param	value	The path stored in the item
	 * @return	The text to show
	 */
	QString displayText(const QVariant& value, const QLocale&) const override
	{
		return ProjectBase::relativePath(value.toString(),
			QueryView::getSourceRoot());
	}
};

} // namespace

/**
 * Class constructor.
 * @param	slTexts		The column texts (Function, File, Line, Text)
 * @param	nLineCol	The index of the line column
 * @param	nIndex		The insertion index of the item
 */
QueryViewItem::QueryViewItem(const QStringList& slTexts, int nLineCol,
	quint64 nIndex) : QTreeWidgetItem(slTexts),
	m_nLineCol(nLineCol),
	m_nIndex(nIndex)
{
}

/**
 * Compares two items.
 * If the sort column holds line numbers, than the items are compared by their
 * numeric values. Otherwise, a locale-aware text comparison is performed.
 * Equal items are ordered by insertion.
 * @param	other	The item to compare to
 * @return	true if this item sorts before the other one
 */
bool QueryViewItem::operator<(const QTreeWidgetItem& other) const
{
	const QueryViewItem* pOther;
	int nCol, nResult;

	nCol = treeWidget() ? treeWidget()->sortColumn() : 0;
	if (nCol == m_nLineCol) {
		uint nLineCur = text(nCol).toUInt();
		uint nLineOther = other.text(nCol).toUInt();
		nResult = (nLineCur < nLineOther) ? -1 :
			((nLineCur > nLineOther) ? 1 : 0);
	}
	else {
		nResult = QString::localeAwareCompare(text(nCol), other.text(nCol));
	}

	if (nResult != 0)
		return nResult < 0;

	// Keep the insertion order of equal items
	pOther = dynamic_cast<const QueryViewItem*>(&other);
	return pOther ? (m_nIndex < pOther->m_nIndex) : false;
}

/**
 * Adds a tool-tip to the file column: the absolute path of the file.
 * @param	nCol	The column
 * @param	nRole	The requested kind of data
 * @return	The data
 */
QVariant QueryViewItem::data(int nCol, int nRole) const
{
	if (nCol == FILE_COL && nRole == Qt::ToolTipRole) {
		return ProjectBase::absolutePath(text(FILE_COL),
			QueryView::getSourceRoot());
	}

	return QTreeWidgetItem::data(nCol, nRole);
}

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
QueryView::QueryView(QWidget* pParent) :
	QTreeWidget(pParent),
	m_nNextIndex(0),
	m_bSortable(true),
	m_nameKind(Function),
	m_bFilterDlg(false)
{
	// Create the popup-menu
	m_pQueryMenu = new QueryResultsMenu(this);

	// Initialise the list's columns
	setColumnCount(4);
	setHeaderLabels(QStringList() << i18n("Function") << i18n("File")
		<< i18n("Line") << i18n("Text"));
	headerItem()->setTextAlignment(LINE_COL, Qt::AlignRight | Qt::AlignVCenter);
	setItemDelegateForColumn(FILE_COL, new FileDelegate(this));
	fitColumnsToContents(this);
	setRootIsDecorated(false);
	setAllColumnsShowFocus(true);
	setUniformRowHeights(true);
	setSelectionMode(QAbstractItemView::SingleSelection);

	// Activation must not expand tree items (call trees)
	setExpandsOnDoubleClick(false);
	setContextMenuPolicy(Qt::CustomContextMenu);

	// Sorted by the first column
	setSortingEnabled(true);
	sortByColumn(0, Qt::AscendingOrder);

	// A record is selected if it is either double-clicked, or the ENTER
	// key is pressed while the record is highlighted
	connect(this, &QTreeWidget::itemActivated, this,
		[this](QTreeWidgetItem* pItem, int) { slotRecordSelected(pItem); });

	// Show the popup-menu when requested
	connect(this, &QWidget::customContextMenuRequested, this,
		&QueryView::slotContextMenu);

	// A header click re-enables sorting after a query (see suspendSorting())
	connect(header(), &QHeaderView::sectionClicked, this,
		&QueryView::slotHeaderClicked);

	// Handle popup-menu commands
	connect(m_pQueryMenu, &QueryResultsMenu::viewSource, this,
		&QueryView::slotRecordSelected);
	connect(m_pQueryMenu, &QueryResultsMenu::findDef, this,
		&QueryView::slotFindDef);
	connect(m_pQueryMenu, &QueryResultsMenu::copy, this, &QueryView::slotCopy);
	connect(m_pQueryMenu, &QueryResultsMenu::filter, this,
		&QueryView::slotFilter);
	connect(m_pQueryMenu, &QueryResultsMenu::showAll, this,
		&QueryView::slotShowAll);
	connect(m_pQueryMenu, &QueryResultsMenu::remove, this,
		&QueryView::slotRemoveItem);
}

/**
 * Class destructor.
 */
QueryView::~QueryView()
{
}

/**
 * @param	nType	The type of a query (@see CscopeTool, ClassQuery)
 * @return	What the first column of its results shows
 */
QueryView::NameKind QueryView::nameKind(uint nType)
{
	if (!ClassQuery::isClassType(nType))
		return Function;

	return nType == ClassQuery::Members ? Member : Class;
}

/**
 * Sets what the first column shows: its title, and the text of its entry in the
 * popup menu.
 * @param	kind	The new contents
 */
void QueryView::setNameKind(NameKind kind)
{
	if (kind == m_nameKind)
		return;

	qCDebug(lcQueryView) << "first column shows" << kind;
	m_nameKind = kind;
	switch (kind) {
	case Function:
		headerItem()->setText(FUNC_COL, i18n("Function"));
		m_pQueryMenu->setCopyNameText(i18n("&Copy Function"));
		break;

	case Class:
		headerItem()->setText(FUNC_COL, i18n("Class"));
		m_pQueryMenu->setCopyNameText(i18n("&Copy Class"));
		break;

	case Member:
		headerItem()->setText(FUNC_COL, i18n("Member"));
		m_pQueryMenu->setCopyNameText(i18n("&Copy Member"));
		break;
	}
}

/**
 * Provides storage for the source root of all views.
 * @return	A reference to the shared path
 */
QString& QueryView::sourceRoot()
{
	static QString sRoot;

	return sRoot;
}

/**
 * Sets the directory to which the file paths in all views are relative, and
 * updates the open views.
 * @param	sRoot	The source root of the project, or an empty string to show
 *					paths as they are stored
 */
void QueryView::setSourceRoot(const QString& sRoot)
{
	int nViews = 0;

	sourceRoot() = sRoot;

	for (QWidget* pWidget : QApplication::allWidgets()) {
		QueryView* pView = qobject_cast<QueryView*>(pWidget);
		if (pView == nullptr)
			continue;

		// The shown paths may have become longer
		const int nWidth = pView->sizeHintForColumn(FILE_COL);
		if (!pView->isColumnHidden(FILE_COL) &&
			nWidth > pView->columnWidth(FILE_COL)) {
			pView->setColumnWidth(FILE_COL, nWidth);
		}

		// Filters match the shown paths
		if (pView->isFiltered() || pView->m_preview)
			pView->applyFilters();

		pView->viewport()->update();
		nViews++;
	}

	qCDebug(lcQueryView) << "source root set:" << sRoot << "views updated:"
		<< nViews;
}

/**
 * @return	The directory to which the shown file paths are relative
 */
const QString& QueryView::getSourceRoot()
{
	return sourceRoot();
}

/**
 * Creates a list item for a record, without inserting it into the view.
 * @param	sFunc	The name of the function
 * @param	sFile	The file path
 * @param	sLine	The line number in the above file
 * @param	sText	The line's text
 * @return	The new item
 */
QueryViewItem* QueryView::newItem(const QString& sFunc, const QString& sFile,
	const QString& sLine, const QString& sText)
{
	QueryViewItem* pItem;

	pItem = new QueryViewItem(QStringList() << sFunc << sFile << sLine << sText,
		LINE_COL, m_nNextIndex++);
	pItem->setTextAlignment(LINE_COL, Qt::AlignRight | Qt::AlignVCenter);

	if ((m_nNextIndex % 100) == 0)
		qCDebug(lcQueryView) << "records added:" << m_nNextIndex;

	return pItem;
}

/**
 * Creates a new list item showing a query result record, at the end of the
 * list (or of the parent's children).
 * @param	sFunc	The name of the function
 * @param	sFile	The file path
 * @param	sLine	The line number in the above file
 * @param	sText	The line's text
 * @param	pParent	The parent item, or nullptr for a top-level item
 * @return	The new item
 */
QTreeWidgetItem* QueryView::addRecord(const QString& sFunc,
	const QString& sFile, const QString& sLine, const QString& sText,
	QTreeWidgetItem* pParent)
{
	QueryViewItem* pItem;

	pItem = newItem(sFunc, sFile, sLine, sText);
	if (pParent) {
		pParent->addChild(pItem);
	}
	else {
		addTopLevelItem(pItem);
		filterNewItem(pItem);
	}

	return pItem;
}

/**
 * Creates a new list item from a record of a saved page or call tree.
 * @param	obj		The record (see toJsonRecord()); a missing value is empty
 * @param	pParent	The parent item, or nullptr for a top-level item
 * @return	The new item
 */
QTreeWidgetItem* QueryView::addJsonRecord(const QJsonObject& obj,
	QTreeWidgetItem* pParent)
{
	const QJsonValue valLine = obj[QLatin1String("line")];

	return addRecord(obj[QLatin1String("function")].toString(),
		obj[QLatin1String("file")].toString(),
		valLine.isDouble() ? QString::number(valLine.toInt()) : QString(),
		obj[QLatin1String("text")].toString(), pParent);
}

/**
 * Converts an item to a record of a saved page or call tree.
 * Empty columns, such as those of the "No results" item, are left out.
 * @param	pItem	The item
 * @return	The record
 */
QJsonObject QueryView::toJsonRecord(const QTreeWidgetItem* pItem)
{
	QJsonObject obj;

	if (!pItem->text(FUNC_COL).isEmpty())
		obj[QLatin1String("function")] = pItem->text(FUNC_COL);
	if (!pItem->text(FILE_COL).isEmpty())
		obj[QLatin1String("file")] = pItem->text(FILE_COL);
	if (!pItem->text(LINE_COL).isEmpty())
		obj[QLatin1String("line")] = pItem->text(LINE_COL).toInt();
	if (!pItem->text(TEXT_COL).isEmpty())
		obj[QLatin1String("text")] = pItem->text(TEXT_COL);

	return obj;
}

/**
 * Selects an item.
 * When an item is selected, it is highlighted and made visible. By
 * definition, the lineRequested() signal is also emitted.
 * This method is used for selecting records programmatically (@see
 * selectNext() for example). It has nothing to do with user selection.
 * @param	pItem	The list item to select
 */
void QueryView::select(QTreeWidgetItem* pItem)
{
	if (pItem == nullptr)
		return;

	scrollToItem(pItem);
	setCurrentItem(pItem);
	slotRecordSelected(pItem);
}

/**
 * Selects the next record in the list (if one exists).
 * The function selects the next item as follows:
 * - The first visible item in the list, if there is no current item
 * - The next visible item, if a filter hides the current item
 * - The current item, if it is not selected
 * - The item immediately below the current item, otherwise
 */
void QueryView::selectNext()
{
	QTreeWidgetItem* pItem;

	// Do nothing if the list is empty
	if (topLevelItemCount() == 0)
		return;

	// Find the next record
	pItem = currentItem();
	if (pItem == nullptr) {
		pItem = visibleItem(0, 1);
	}
	else if (pItem->isHidden()) {
		pItem = visibleItem(indexOfTopLevelItem(pItem), 1);
	}
	else if (pItem->isSelected()) {
		pItem = itemBelow(pItem);
		if (pItem == nullptr)
			return;
	}

	// Select the new item
	select(pItem);
}

/**
 * Selects the previous record in the list (if one exists).
 * The function selects the previous item as follows:
 * - The first visible item in the list, if there is no current item
 * - The previous visible item, if a filter hides the current item
 * - The current item, if it is not selected
 * - The item immediately above the current item, otherwise
 */
void QueryView::selectPrev()
{
	QTreeWidgetItem* pItem;

	// Do nothing if the list is empty
	if (topLevelItemCount() == 0)
		return;

	// Find the item immediately above this one
	pItem = currentItem();
	if (pItem == nullptr) {
		pItem = visibleItem(0, 1);
	}
	else if (pItem->isHidden()) {
		pItem = visibleItem(indexOfTopLevelItem(pItem), -1);
	}
	else if (pItem->isSelected()) {
		pItem = itemAbove(pItem);
		if (pItem == nullptr)
			return;
	}

	// Select the new item
	select(pItem);
}

/**
 * Finds a top-level item that no filter hides.
 * @param	nIndex	The index to start from
 * @param	nStep	1 to look downwards, -1 to look upwards
 * @return	The first visible item, or nullptr if there is none
 */
QTreeWidgetItem* QueryView::visibleItem(int nIndex, int nStep) const
{
	for (; nIndex >= 0 && nIndex < topLevelItemCount(); nIndex += nStep) {
		if (!topLevelItem(nIndex)->isHidden())
			return topLevelItem(nIndex);
	}

	return nullptr;
}

/**
 * Informs the view that query progress information has been received.
 * The view emits the needToShow() signal telling its parent that the widget
 * should become visible (if not already so).
 */
void QueryView::queryProgress()
{
	if (!isVisible())
		emit needToShow();
}

/**
 * Called when a query using this view terminates.
 * @param	nRecords	Number of records generated by the query
 * @param	pParent		The item the records were added under, if any
 */
void QueryView::queryFinished(uint nRecords, QTreeWidgetItem* pParent)
{
	// Auto-select a single record (no need to emit the show() signal in
	// that case)
	if (nRecords == 1) {
		QTreeWidgetItem* pItem = pParent ? pParent->child(0) : topLevelItem(0);

		// Do not open a record that the user has filtered out, or while the
		// user is choosing what to see
		if (pItem != nullptr && (pItem->isHidden() || m_bFilterDlg)) {
			qCDebug(lcQueryView) << "single record not opened, hidden"
				<< pItem->isHidden() << "filter dialogue" << m_bFilterDlg;
			emit needToShow();
			return;
		}

		select(pItem);
		return;
	}

	// Report a query that has returned an empty record set
	if (nRecords == 0)
		markNoResults(addRecord(i18n("No results"), "", "", "", pParent));

	// Data is available, instruct the owner object to show the view
	emit needToShow();
}

/**
 * Marks the item that tells about an empty result, so that filters never hide it.
 * @param	pItem	The item, already in the view
 */
void QueryView::markNoResults(QTreeWidgetItem* pItem)
{
	pItem->setData(FUNC_COL, NO_RESULTS_ROLE, true);
	pItem->setHidden(false);
}

/**
 * Turns sorting off while records are added, so that they appear in the
 * order Cscope reports them. A later click on a column header sorts the view
 * again (see slotHeaderClicked()).
 */
void QueryView::suspendSorting()
{
	qCDebug(lcQueryView) << "sorting suspended";
	setSortingEnabled(false);
	header()->setSortIndicatorShown(false);

	// QTreeView makes the sections unclickable when sorting is disabled
	header()->setSectionsClickable(m_bSortable);
}

/**
 * Allows or forbids sorting the view by clicking a column header.
 * @param	bSortable	true to allow sorting, false to keep the insertion
 *						order
 */
void QueryView::setSortable(bool bSortable)
{
	m_bSortable = bSortable;
	if (bSortable) {
		header()->setSectionsClickable(true);
		return;
	}

	setSortingEnabled(false);
	header()->setSortIndicatorShown(false);
	header()->setSectionsClickable(false);
}

/**
 * Sorts the view by the clicked column, if sorting was suspended.
 * The first click sorts ascending; once sorting is on, QTreeWidget handles
 * header clicks itself.
 * This slot is connected to the sectionClicked() signal of the header.
 * @param	nCol	The clicked column
 */
void QueryView::slotHeaderClicked(int nCol)
{
	if (!m_bSortable || isSortingEnabled())
		return;

	qCDebug(lcQueryView) << "sorting resumed, column" << nCol;
	header()->setSortIndicatorShown(true);
	sortByColumn(nCol, Qt::AscendingOrder);
	setSortingEnabled(true);
}

/**
 * Creates an iterator and initialises it to point to the first _visible_
 * item in the list.
 * @return	A new iterator initialised to the beginning of the list
 */
QueryView::Iterator QueryView::getIterator()
{
	int nIndex;

	for (nIndex = 0; nIndex < topLevelItemCount() &&
		topLevelItem(nIndex)->isHidden(); nIndex++);

	return Iterator(this, nIndex);
}

/**
 * Shows the popup menu for the item under the mouse pointer.
 * This slot is connected to the customContextMenuRequested() signal.
 * @param	ptPos	The position, in viewport coordinates
 */
void QueryView::slotContextMenu(const QPoint& ptPos)
{
	m_pQueryMenu->slotShow(itemAt(ptPos), viewport()->mapToGlobal(ptPos),
		columnAt(ptPos.x()));
}

/**
 * Emits the lineRequested() signal when a list item is selected.
 * This slot is connected to the itemActivated() signal of the list view.
 * @param	pItem	The selected item
 */
void QueryView::slotRecordSelected(QTreeWidgetItem* pItem)
{
	QString sFileName, sLine;

	if (pItem == nullptr)
		return;

	// Get the file name and line number
	sFileName = pItem->text(1);
	sLine = pItem->text(LINE_COL);

	// Do not process the "No results" item
	if (!sLine.isEmpty())
		emit lineRequested(sFileName, sLine.toUInt());
}

/**
 * Looks up the definition of a given function or class.
 * Results are displayed in a popup window.
 * This slot is connected to the findDef() signal emitted by the results menu.
 * @param	sFunc	The function or class to look for. Cscope does not know full
 *					names of classes, so only the last part of one is used
 */
void QueryView::slotFindDef(const QString& sFunc)
{
	QueryViewDlg* pDlg;

	qCDebug(lcQueryView) << "find definition of" << sFunc;

	// No list without Cscope (the user is told through the handler of BaseTool)
	if (!BaseTool::ensureAvailable(BaseTool::Cscope))
		return;

	// Create a query view dialogue
	pDlg = new QueryViewDlg(QueryViewDlg::DestroyOnSelect, this);

	// Display a line when it is selected in the dialogue
	connect(pDlg, &QueryViewDlg::lineRequested, this,
		&QueryView::lineRequested);

	// Start the query
	pDlg->query(CscopeTool::Definition,
		m_nameKind == Class ? ClassQuery::lastPart(sFunc) : sFunc);
}

/**
 * Copies the text of the requested field (item+column) to the clipboard.
 * A file is copied with its absolute path.
 * This slot is connected to the copy() signal of the QueryResultsMenu object.
 * @param	pItem	The item from which to copy
 * @param	nCol	The index of the item field to copy
 */
void QueryView::slotCopy(QTreeWidgetItem* pItem, int nCol)
{
	QString sText;

	if (pItem == nullptr)
		return;

	sText = pItem->text(nCol);
	if (nCol == FILE_COL)
		sText = ProjectBase::absolutePath(sText, getSourceRoot());

	QApplication::clipboard()->setText(sText, QClipboard::Clipboard);
}

/**
 * Checks whether the text of an item matches the pattern of a filter.
 * File paths are matched as they are shown, relative to the source root.
 * @param	pItem	The item to check
 * @param	filter	The filter, whose bNegate is not used here
 * @return	true if the column of the filter matches, or, for AllColumns, if any
 *			column does that is not hidden
 */
bool QueryView::matches(const QTreeWidgetItem* pItem,
	const QueryFilter& filter) const
{
	const bool bAll = (filter.nCol == AllColumns);
	const int nFirst = bAll ? 0 : filter.nCol;
	const int nLast = bAll ? columnCount() - 1 : filter.nCol;

	for (int nCol = nFirst; nCol <= nLast; nCol++) {
		if (bAll && isColumnHidden(nCol))
			continue;

		QString sText = pItem->text(nCol);
		if (nCol == FILE_COL)
			sText = ProjectBase::relativePath(sText, getSourceRoot());

		if (filter.re.match(sText).hasMatch())
			return true;
	}

	return false;
}

/**
 * Determines whether an item should be visible.
 * @param	pItem	The item to check
 * @return	true if the item passes all filters and the preview, or if it is the
 *			"No results" item
 */
bool QueryView::passesFilters(const QTreeWidgetItem* pItem) const
{
	if (pItem->data(FUNC_COL, NO_RESULTS_ROLE).toBool())
		return true;

	for (const QueryFilter& filter : m_listFilters) {
		if (matches(pItem, filter) == filter.bNegate)
			return false;
	}

	return !m_preview || matches(pItem, *m_preview) != m_preview->bNegate;
}

/**
 * Hides a new top-level item that does not pass the filters.
 * @param	pItem	The item, already in the view: others cannot be hidden
 */
void QueryView::filterNewItem(QTreeWidgetItem* pItem)
{
	if ((isFiltered() || m_preview) && !passesFilters(pItem))
		pItem->setHidden(true);
}

/**
 * Shows the top-level items that pass the filters, and hides all others.
 */
void QueryView::applyFilters()
{
	// Updates may be off already, until a running query ends
	const bool bUpdates = updatesEnabled();
	const int nItems = topLevelItemCount();
	QElapsedTimer timer;
	int nHidden = 0;
	bool bChanged = false;

	timer.start();
	if (bUpdates)
		setUpdatesEnabled(false);

	for (int i = 0; i < nItems; i++) {
		QTreeWidgetItem* pItem = topLevelItem(i);
		const bool bHide = !passesFilters(pItem);

		nHidden += bHide ? 1 : 0;
		if (pItem->isHidden() != bHide) {
			pItem->setHidden(bHide);
			bChanged = true;
		}
	}

	// The current item may have moved out of sight
	if (bChanged && currentItem() != nullptr && !currentItem()->isHidden())
		scrollToItem(currentItem());

	if (bUpdates)
		setUpdatesEnabled(true);

	qCDebug(lcQueryView) << "filters applied:" << m_listFilters.size()
		<< "preview" << m_preview.has_value() << "hidden" << nHidden << "visible"
		<< nItems - nHidden << "ms" << timer.elapsed();
}

/**
 * Sets the filter that is being edited, on top of the others.
 * @param	preview	The filter, or nothing to show the rows as without it
 */
void QueryView::setPreview(const std::optional<QueryFilter>& preview)
{
	if (!preview && !m_preview)
		return;

	if (preview) {
		qCDebug(lcQueryView) << "preview set, column" << preview->nCol << "negate"
			<< preview->bNegate;
	}
	else {
		qCDebug(lcQueryView) << "preview removed";
	}

	m_preview = preview;
	applyFilters();
}

/**
 * Removes all filters and shows the items they have hidden.
 */
void QueryView::clearFilters()
{
	const bool bFiltered = isFiltered();

	qCDebug(lcQueryView) << "filters removed:" << m_listFilters.size();
	m_listFilters.clear();
	applyFilters();

	if (bFiltered)
		emit filterChanged(false);
}

/**
 * Lets the user add a filter in a dialogue. The rows follow the dialogue while it
 * is open. OK keeps the filter, Cancel shows the rows as they were before.
 * A new filter works on the results of the previous ones.
 * This slot is connected to the filter() signal of the QueryResultsMenu
 * object.
 * @param	nCol	The column that the dialogue suggests. Any number that is not a
 *					column, such as -1 for a click beside the columns, stands
 *					for AllColumns
 */
void QueryView::slotFilter(int nCol)
{
	SearchResultsDlg dlg(this);
	QList<int> listHidden;

	// Prepare the dialogue
	for (int i = 0; i < columnCount(); i++) {
		if (isColumnHidden(i))
			listHidden.append(i);
	}
	dlg.setColumns(headerItem()->text(FUNC_COL), listHidden);
	dlg.setColumn(nCol);
	connect(&dlg, &SearchResultsDlg::edited, this,
		[this, &dlg]() { setPreview(dlg.filter()); });

	// Show the dialogue
	m_bFilterDlg = true;
	const bool bAccepted = (dlg.exec() == QDialog::Accepted);
	m_bFilterDlg = false;

	const std::optional<QueryFilter> filter = dlg.filter();
	qCDebug(lcQueryView) << "filter dialogue accepted" << bAccepted;
	if (!bAccepted || !filter) {
		setPreview(std::nullopt);
		return;
	}

	// The filter takes the place of its preview
	m_preview.reset();
	m_listFilters.append(*filter);
	applyFilters();
	if (m_listFilters.size() == 1)
		emit filterChanged(true);
}

/**
 * Makes all list items visible, and removes the filters.
 * This slot is connected to the showAll() signal of the QueryResultsMenu
 * object.
 */
void QueryView::slotShowAll()
{
	qCDebug(lcQueryView) << "show all";
	clearFilters();
}

/**
 * Deletes the item on which a popup-menu has been invoked.
 * This slot is connected to the remove() signal of the QueryResultsMenu
 * object.
 * @param	pItem	The item to remove
 */
void QueryView::slotRemoveItem(QTreeWidgetItem* pItem)
{
	qCDebug(lcQueryView) << "remove item"
		<< (pItem ? pItem->text(1) : QString());
	delete pItem;
}

/**
 * @return	The top-level item the iterator points to, or nullptr at the end
 */
QTreeWidgetItem* QueryView::Iterator::item() const
{
	if (m_pView == nullptr)
		return nullptr;

	return m_pView->topLevelItem(m_nIndex);
}

/**
 * Moves the iterator to the next _visible_ item in the list.
 */
void QueryView::Iterator::next()
{
	QTreeWidgetItem* pItem;

	if (item() == nullptr)
		return;

	do {
		m_nIndex++;
		pItem = item();
	} while (pItem != nullptr && pItem->isHidden());
}

/**
 * @return	The function associated with the list item the iterator points to
 */
QString QueryView::Iterator::getFunc()
{
	QTreeWidgetItem* pItem = item();

	return pItem ? pItem->text(0) : QString("");
}

/**
 * @return	The file associated with the list item the iterator points to
 */
QString QueryView::Iterator::getFile()
{
	QTreeWidgetItem* pItem = item();

	return pItem ? pItem->text(1) : QString("");
}

/**
 * @return	The line number associated with the list item the iterator points
 *			to
 */
QString QueryView::Iterator::getLine()
{
	QTreeWidgetItem* pItem = item();

	return pItem ? pItem->text(LINE_COL) : QString("");
}

/**
 * @return	The text associated with the list item the iterator points to
 */
QString QueryView::Iterator::getText()
{
	QTreeWidgetItem* pItem = item();

	return pItem ? pItem->text(3) : QString("");
}
