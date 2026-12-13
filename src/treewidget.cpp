/***************************************************************************
 *
 * Copyright (C) 2005 Elad Lahav (elad_lahav@users.sourceforge.net)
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

#include <QTextStream>
#include "treewidget.h"
#include "queryviewdriver.h"

Q_LOGGING_CATEGORY(lcTreeWidget, "kscope.calltree.tree", QtInfoMsg)

/**
 * Class constructor.
 * @param	pParent	Parent widget
 */
TreeWidget::TreeWidget(QWidget* pParent) :
	QueryView(pParent),
	m_nQueryType(CscopeFrontend::Called)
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
	m_nQueryType = (mode == Called) ? CscopeFrontend::Called :
		CscopeFrontend::Calling;
	qCDebug(lcTreeWidget) << "mode" << (mode == Called ? "called" : "calling");
}

/**
 * Sets a new root item for the tree.
 * @param	sFunc	The name of the function to serve as root
 */
void TreeWidget::setRoot(const QString& sFunc)
{
	QTreeWidgetItem* pRoot;

	// Remove the current root, if any
	delete topLevelItem(0);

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
 * Stores the tree contents in the given file.
 * @param	pFile	An open file to write to
 */
void TreeWidget::save(FILE* pFile)
{
	QTextStream str(pFile, QIODevice::WriteOnly);
	QTreeWidgetItem* pRoot;
	Encoder enc;
	int i;

	// 1.6.2 dereferenced a missing root
	pRoot = topLevelItem(0);
	if (pRoot == nullptr) {
		qCWarning(lcTreeWidget) << "save: the tree has no root, nothing written";
		return;
	}

	if (m_nQueryType == CscopeFrontend::Called)
		str << "calltree {" << Qt::endl;
	else
		str << "callingtree {" << Qt::endl;

	// Write the tree to the file
	str << pRoot->text(0) << Qt::endl;
	str << '{' << Qt::endl;
	for (i = 0; i < pRoot->childCount(); i++)
		saveItems(pRoot->child(i), str, enc);
	str << '}' << Qt::endl;
	str << '}' << Qt::endl;

	qCDebug(lcTreeWidget) << "saved tree of" << pRoot->text(0) << "children:"
		<< pRoot->childCount();
}

/**
 * Recursively writes a tree item and its descendants to a file.
 * @param	pItem	The item to write
 * @param	str		An initialised text stream to use for writing
 * @param	enc		An encoder for free-text strings
 */
void TreeWidget::saveItems(QTreeWidgetItem* pItem, QTextStream& str,
	Encoder& enc)
{
	int i;

	// Write function parameters
	str << pItem->text(0) << " [ "
		<< "kscope_file=\"" << pItem->text(1) << "\", "
		<< "kscope_line=" << pItem->text(2) << ", "
		<< "kscope_text=\"" << enc.encode(pItem->text(3)) << "\""
		<< "]" << Qt::endl;

	// Write child items
	str << "{" << Qt::endl;
	for (i = 0; i < pItem->childCount(); i++)
		saveItems(pItem->child(i), str, enc);
	str << "}" << Qt::endl;
}

/**
 * Creates a new tree item showing a query result record.
 * The item shows an expand marker until it is queried.
 * @param	sFunc	The name of the function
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
	// An item has been queried if it has children or has no expand marker
	if (pItem == nullptr || pItem->childCount() > 0 ||
		pItem->childIndicatorPolicy() != QTreeWidgetItem::ShowIndicator)
		return;

	// Run the query
	qCDebug(lcTreeWidget) << "node queried:" << pItem->text(0);
	m_pDriver->query(m_nQueryType, pItem->text(0), true, pItem);
}
