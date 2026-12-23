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

#include "query/historyview.h"
#include "query/querypagebase.h"

/**
 * Class constructor.
 * The list keeps its insertion order (newest on top) and does not show the
 * "Function" column.
 * @param	pParent	The parent widget
 */
HistoryView::HistoryView(QWidget* pParent) :
	QueryView(pParent)
{
	// Disable sorting
	setSortable(false);

	// Don't show the "Function" column
	setColumnHidden(0, true);
}

/**
 * Class destructor.
 */
HistoryView::~HistoryView()
{
}

/**
 * Creates a new list item showing a history record, at the top of the list,
 * and makes it the current item.
 * @param	sFunc	The name of the function (ignored)
 * @param	sFile	The file path
 * @param	sLine	The line number in the above file
 * @param	sText	The line's text
 * @param	pParent	Ignored
 * @return	The new item
 */
QTreeWidgetItem* HistoryView::addRecord(const QString& /* sFunc */,
	const QString& sFile, const QString& sLine, const QString& sText,
	QTreeWidgetItem* /* pParent */)
{
	QTreeWidgetItem* pItem;

	pItem = newItem("", sFile, sLine, sText);
	insertTopLevelItem(0, pItem);
	setCurrentItem(pItem);
	filterNewItem(pItem);
	qCDebug(lcQueryPage) << "history record added:" << sFile << sLine;

	return pItem;
}

/**
 * Moves to the previous item in the history, selecting it for display.
 * Note that this function move to the item which chronologically precedes
 * the current one, which, in list view terms, is the next item.
 */
void HistoryView::selectPrev()
{
	QTreeWidgetItem* pItem;
	int nIndex;

	// Get the current item
	pItem = currentItem();
	if (pItem == nullptr)
		return;

	// Select the next item in the list
	nIndex = indexOfTopLevelItem(pItem);
	if (nIndex + 1 < topLevelItemCount())
		select(topLevelItem(nIndex + 1));
}

/**
 * Moves to the next item in the history, selecting it for display.
 * Note that this function move to the item which chronologically succedes
 * the current one, which, in list view terms, is the previous item.
 */
void HistoryView::selectNext()
{
	QTreeWidgetItem* pItem;
	int nIndex;

	// Get the current item
	pItem = currentItem();
	if (pItem == nullptr)
		return;

	// Select the previous item in the list
	nIndex = indexOfTopLevelItem(pItem);
	if (nIndex - 1 >= 0)
		select(topLevelItem(nIndex - 1));
}

/**
 * Deletes the item on which a popup-menu has been invoked.
 * This slot is connected to the remove() signal of the QueryResultsMenu
 * object.
 * @param	pItem	The item to remove
 */
void HistoryView::slotRemoveItem(QTreeWidgetItem* pItem)
{
	delete pItem;
}
