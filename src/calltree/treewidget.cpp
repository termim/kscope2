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

#include <utility>
#include "calltree/treewidget.h"
#include "frontends/classquery.h"
#include "query/queryviewdriver.h"

Q_LOGGING_CATEGORY(lcTreeWidget, "kscope.calltree.tree", QtInfoMsg)

namespace
{
/** The key of an item's level in a saved tree. */
const QLatin1String LEVEL_KEY("level");

/** The key that tells whether an item of a saved tree was queried. */
const QLatin1String QUERIED_KEY("queried");
}

/**
 * Class constructor.
 * @param	pParent	Parent widget
 */
TreeWidget::TreeWidget(QWidget* pParent) :
	QueryView(pParent),
	m_nQueryType(CscopeTool::Called)
{
	setRootIsDecorated(true);

	// Create a driver object
	m_pDriver = new QueryViewDriver(this, this);

	// Query a tree item when it is expanded for the first time
	connect(this, &QTreeWidget::itemExpanded, this,
		&TreeWidget::slotQueryItem);
}

/**
 * Class destructor.
 */
TreeWidget::~TreeWidget()
{
}

/**
 * Determines the mode of the tree.
 * @param	mode	The new mode (@see Mode)
 */
void TreeWidget::setMode(Mode mode)
{
	switch (mode) {
	case Called:
		m_nQueryType = CscopeTool::Called;
		break;
	case Calling:
		m_nQueryType = CscopeTool::Calling;
		break;
	case Parents:
		m_nQueryType = ClassQuery::Parents;
		break;
	case Children:
		m_nQueryType = ClassQuery::Children;
		break;
	}

	// A loaded tree may never be queried
	setNameKind(nameKind(m_nQueryType));
	qCDebug(lcTreeWidget) << "mode" << mode << "query type" << m_nQueryType;
}

/**
 * Sets a new root item for the tree.
 * @param	sFunc	The name of the function or class to serve as root
 */
void TreeWidget::setRoot(const QString& sFunc)
{
	QTreeWidgetItem* pRoot;

	// Remove the current root, if any
	delete topLevelItem(0);

	// The filters were meant for the old root
	clearFilters();

	// Create a new root item
	pRoot = QueryView::addRecord(sFunc, "", "", "", nullptr);
	pRoot->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
	qCDebug(lcTreeWidget) << "root set:" << sFunc;
}

/**
 * Runs a query on the root item.
 */
void TreeWidget::queryRoot()
{
	QTreeWidgetItem* pRoot;

	if ((pRoot = topLevelItem(0)) != nullptr)
		slotQueryItem(pRoot);
}

/**
 * Converts the tree to a list of items.
 * Every item follows its parent, and has its level in the tree: 0 for the root,
 * 1 for its children.
 * @return	The items, an empty list for a tree without a root
 */
QJsonArray TreeWidget::toJson() const
{
	QJsonArray arrItems;
	QList<std::pair<const QTreeWidgetItem*, int>> listOpen;

	// The tree may be empty
	if (topLevelItem(0) != nullptr)
		listOpen.append({topLevelItem(0), 0});

	// A list of the items to visit instead of recursion: trees can be deep
	while (!listOpen.isEmpty()) {
		const auto [pItem, nLevel] = listOpen.takeLast();
		QJsonObject obj = toJsonRecord(pItem);

		obj[LEVEL_KEY] = nLevel;
		obj[QUERIED_KEY] = isQueried(pItem);
		arrItems.append(obj);

		for (int i = pItem->childCount() - 1; i >= 0; i--)
			listOpen.append({pItem->child(i), nLevel + 1});
	}

	qCDebug(lcTreeWidget) << "saved tree of"
		<< (topLevelItem(0) ? topLevelItem(0)->text(0) : QString())
		<< "items:" << arrItems.size();
	return arrItems;
}

/**
 * Replaces the tree by a list of items.
 * The tree does not change if the list is not good. No queries are started.
 * @param	arrItems	The items (see toJson()); an empty list for an empty tree
 * @return	true if successful, false if an entry is not an object or if the
 *			levels do not describe a tree with one root
 */
bool TreeWidget::fromJson(const QJsonArray& arrItems)
{
	QList<QTreeWidgetItem*> listParents, listExpand;
	int nPrev = -1;

	// The first item is the root, and the only one at its level. Others are at
	// most one level below the item before
	for (int i = 0; i < arrItems.size(); i++) {
		const int nLevel = arrItems.at(i).toObject().value(LEVEL_KEY).toInt(-1);
		if (nLevel < (i == 0 ? 0 : 1) || nLevel > nPrev + 1) {
			qCWarning(lcTreeWidget) << "load: bad item" << i << "level" << nLevel;
			return false;
		}

		nPrev = nLevel;
	}

	clear();
	clearFilters();
	for (const QJsonValue& val : arrItems) {
		const QJsonObject obj = val.toObject();

		// The last item of every level above is the list of parents
		listParents.resize(obj[LEVEL_KEY].toInt());
		QTreeWidgetItem* pParent =
			listParents.isEmpty() ? nullptr : listParents.constLast();
		QTreeWidgetItem* pItem = addJsonRecord(obj, pParent);

		// Items have an expand marker, unless a query found nothing
		if (obj[QUERIED_KEY].toBool())
			pItem->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicator);
		if (pParent != nullptr && pParent->childCount() == 1) {
			pParent->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
			listExpand.append(pParent);
		}

		listParents.append(pItem);
	}

	// Items with children are not queried when they are expanded
	for (QTreeWidgetItem* pItem : std::as_const(listExpand))
		pItem->setExpanded(true);

	qCDebug(lcTreeWidget) << "loaded tree of"
		<< (topLevelItem(0) ? topLevelItem(0)->text(0) : QString())
		<< "items:" << arrItems.size();
	return true;
}

/**
 * Determines whether the children of an item are known.
 * @param	pItem	The item to check
 * @return	true if the item has children, or if it has lost its expand marker
 *			after a query without results
 */
bool TreeWidget::isQueried(const QTreeWidgetItem* pItem)
{
	return pItem->childCount() > 0 ||
		pItem->childIndicatorPolicy() != QTreeWidgetItem::ShowIndicator;
}

/**
 * Determines what to ask for an item.
 * The root of a class tree asks with the text of the user. The classes below it
 * have their full names, and a leading "::" keeps classes with the same last name
 * apart.
 * @param	pItem	The item to query
 * @return	The text of the query
 */
QString TreeWidget::queryText(const QTreeWidgetItem* pItem) const
{
	const QLatin1String SEP("::");
	const QString sName = pItem->text(0);

	if (!ClassQuery::isClassType(m_nQueryType) || pItem->parent() == nullptr ||
		sName.startsWith(SEP)) {
		return sName;
	}

	return SEP + sName;
}

/**
 * Creates a new tree item showing a query result record.
 * The item shows an expand marker until it is queried.
 * @param	sFunc	The name of the function or class
 * @param	sFile	The file path
 * @param	sLine	The line number in the above file
 * @param	sText	The line's text
 * @param	pParent	The parent for the new item
 * @return	The new item
 */
QTreeWidgetItem* TreeWidget::addRecord(const QString& sFunc,
	const QString& sFile, const QString& sLine, const QString& sText,
	QTreeWidgetItem* pParent)
{
	QTreeWidgetItem* pItem;

	pItem = QueryView::addRecord(sFunc, sFile, sLine, sText, pParent);
	pItem->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);

	return pItem;
}

/**
 * Called when a query running on the tree terminates.
 * If there were no results, the item loses its expand marker.
 * NOTE: On top of its current behaviour, this function is required in order to
 * override the default behaviour, as specified by QueryView.
 * @param	nResults	Number of results
 * @param	pParent		The item for which the query was executed
 */
void TreeWidget::queryFinished(uint nResults, QTreeWidgetItem* pParent)
{
	if (pParent == nullptr)
		return;

	qCDebug(lcTreeWidget) << "node finished:" << pParent->text(0)
		<< "records:" << nResults;
	if (nResults == 0)
		pParent->setChildIndicatorPolicy(
			QTreeWidgetItem::DontShowIndicator);
	else
		pParent->setExpanded(true);
}

/**
 * Runs a query on the given item, unless it was queried before.
 * This slot is connected to the itemExpanded() signal of the tree.
 * @param	pItem	The item to query
 */
void TreeWidget::slotQueryItem(QTreeWidgetItem* pItem)
{
	// Do nothing if the item was already queried
	if (pItem == nullptr || isQueried(pItem))
		return;

	// Run the query
	const QString sText = queryText(pItem);
	const bool bCase = m_bRootCase || pItem->parent() != nullptr;
	qCDebug(lcTreeWidget) << "node queried:" << sText << "case" << bCase;
	m_pDriver->query(m_nQueryType, sText, bCase, pItem);
}
