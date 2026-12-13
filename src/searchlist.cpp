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

#include <QHelpEvent>
#include <QKeyEvent>
#include <QToolTip>
#include <QVBoxLayout>
#include "searchlist.h"

Q_LOGGING_CATEGORY(lcSearchList, "kscope.app.searchlist", QtInfoMsg)

/**
 * Intercepting additional key events of QLineEdit to browse the list
 * @param	pKey	The pressed key event
 */
void SearchLineEdit::keyPressEvent(QKeyEvent* pKey)
{
	switch(pKey->key()) {
	case Qt::Key_Up:
	case Qt::Key_Down:
	case Qt::Key_PageUp:
	case Qt::Key_PageDown:
		emit keyPressed(pKey);
		pKey->accept();
		break;

	default:
		QLineEdit::keyPressEvent(pKey);
		break;
	}
}

/**
 * Class constructor.
 * Creates the search edit box above the list, as the Qt 3 QVBox did.
 * @param	nSearchCol	The list column on which to perform string look-ups
 * @param	pParent		The parent widget
 */
SearchList::SearchList(int nSearchCol, QWidget* pParent) :
	QWidget(pParent),
	m_nSearchCol(nSearchCol)
{
	QVBoxLayout* pLayout;

	// Create the child widgets (a QVBox had no margins or spacing)
	pLayout = new QVBoxLayout(this);
	pLayout->setContentsMargins(0, 0, 0, 0);
	pLayout->setSpacing(0);
	m_pEdit = new SearchLineEdit(this);
	m_pList = new QTreeWidget(this);
	pLayout->addWidget(m_pEdit);
	pLayout->addWidget(m_pList);

	// Set up the list (sub-classes decide on sorting)
	m_pList->setRootIsDecorated(false);
	m_pList->setAllColumnsShowFocus(true);
	m_pList->setUniformRowHeights(true);
	m_pList->setSelectionMode(QAbstractItemView::SingleSelection);
	m_pList->setSortingEnabled(false);

	// Tool-tips are provided by sub-classes through getTip()
	m_pList->viewport()->installEventFilter(this);

	connect(m_pEdit, &QLineEdit::textChanged, this,
		&SearchList::slotFindItem);
	connect(m_pEdit, &QLineEdit::returnPressed, this,
		&SearchList::slotItemSelected);
	connect(m_pEdit, &SearchLineEdit::keyPressed, this,
		&SearchList::slotKeyPressed);
	connect(m_pList, &QTreeWidget::itemActivated, this,
		&SearchList::slotItemActivated);
}

/**
 * Class destructor.
 */
SearchList::~SearchList()
{
}

/**
 * Sets the keyboad focus to the search box.
 */
void SearchList::slotSetFocus()
{
	m_pEdit->setFocus();
}

/**
 * Finds the item that best matches the given text in the search column.
 * As in KScope 1.6.2 (Qt 3 QListView::findItem() with ExactMatch | BeginsWith |
 * Contains), an exact match wins over a prefix match, which wins over a
 * substring match; comparisons ignore case. The search starts at the current
 * item and wraps round once. Hidden items are skipped.
 * @param	sText	The text to look for
 * @return	The matching item, or nullptr if none was found
 */
QTreeWidgetItem* SearchList::findItem(const QString& sText) const
{
	QTreeWidgetItem* pCurrent, * pItem, * pPrefix, * pContains;
	QString sItem;
	int nCount, nStart, i;

	nCount = m_pList->topLevelItemCount();
	pCurrent = m_pList->currentItem();
	nStart = pCurrent ? m_pList->indexOfTopLevelItem(pCurrent) : 0;
	if (nStart < 0)
		nStart = 0;

	pPrefix = nullptr;
	pContains = nullptr;
	for (i = 0; i < nCount; i++) {
		pItem = m_pList->topLevelItem((nStart + i) % nCount);
		if (pItem->isHidden())
			continue;

		sItem = pItem->text(m_nSearchCol);
		if (sItem.compare(sText, Qt::CaseInsensitive) == 0)
			return pItem;

		if (!pPrefix && sItem.startsWith(sText, Qt::CaseInsensitive))
			pPrefix = pItem;
		else if (!pContains && sItem.contains(sText, Qt::CaseInsensitive))
			pContains = pItem;
	}

	return pPrefix ? pPrefix : pContains;
}

/**
 * Selects a list item whose string matches the text entered in the edit
 * widget (see findItem()).
 * This slot is connected to the textChanged() signal of the line edit widget.
 * @param	sText	The new text in the edit widget
 */
void SearchList::slotFindItem(const QString& sText)
{
	QTreeWidgetItem* pItem;

	if (sText.isEmpty())
		return;

	pItem = findItem(sText);
	qCDebug(lcSearchList) << "find" << sText << "row"
		<< (pItem ? m_pList->indexOfTopLevelItem(pItem) : -1);
	if (pItem == nullptr)
		return;

	// Select this item
	m_pList->setCurrentItem(pItem);
	m_pList->scrollToItem(pItem);
}

/**
 * Lets inheriting classes process an item activated in the list widget
 * (double-click or ENTER in the list).
 * This slot is connected to the itemActivated() signal of the list widget.
 * @param	pItem	The activated item
 */
void SearchList::slotItemActivated(QTreeWidgetItem* pItem, int)
{
	qCDebug(lcSearchList) << "item activated"
		<< (pItem ? pItem->text(m_nSearchCol) : QString());
	if (pItem)
		processItemSelected(pItem);

	m_pEdit->clear();
}

/**
 * Lets inheriting classes process an item selection made through the edit
 * widget.
 * This slot is connected to the returnPressed() signal of the edit widget.
 */
void SearchList::slotItemSelected()
{
	QTreeWidgetItem* pItem;

	pItem = m_pList->selectedItems().value(0);
	if (pItem != nullptr) {
		qCDebug(lcSearchList) << "item selected" << pItem->text(m_nSearchCol);
		m_pEdit->setText(pItem->text(m_nSearchCol));
		processItemSelected(pItem);
	}

	m_pEdit->clear();
}

/**
 * Checks whether an item's search-column text starts with the text in the
 * edit box (case-sensitive, the 1.6.2 SEARCH_MATCH rule).
 * @param	pItem	The item to check
 * @return	true if the item matches
 */
bool SearchList::isSearchMatch(QTreeWidgetItem* pItem) const
{
	return pItem->text(m_nSearchCol).startsWith(m_pEdit->text());
}

/**
 * Sets a new current item based on key events in the edit box.
 * Up/Down move to the previous/next item that matches the edit text;
 * PageUp/PageDown move by one page.
 * This slot is connected to the keyPressed() signal of the edit widget.
 * @param	pKey	The key evant passed by the edit box
 */
void SearchList::slotKeyPressed(QKeyEvent* pKey)
{
	QTreeWidgetItem* pItem, * pNewItem, * pFrom;
	int nPageSize, nRowHeight, nPos;

	pItem = m_pList->currentItem();
	pFrom = pItem;

	// Set a new current item based on the pressed key
	switch (pKey->key()) {
	case Qt::Key_Up:
		if (pItem) {
			for (pNewItem = m_pList->itemAbove(pItem);
				pNewItem && !isSearchMatch(pNewItem);
				pNewItem = m_pList->itemAbove(pNewItem));

			if (pNewItem)
				pItem = pNewItem;
		}
		break;

	case Qt::Key_Down:
		if (pItem) {
			for (pNewItem = m_pList->itemBelow(pItem);
				pNewItem && !isSearchMatch(pNewItem);
				pNewItem = m_pList->itemBelow(pNewItem));

			if (pNewItem)
				pItem = pNewItem;
		}
		break;

	case Qt::Key_PageUp:
	case Qt::Key_PageDown:
		// 1.6.2 dereferenced a null current item here: start from the first
		if (pItem == nullptr)
			pItem = m_pList->topLevelItem(0);
		if (pItem == nullptr)
			return;

		nRowHeight = m_pList->visualItemRect(pItem).height();
		if (nRowHeight <= 0)
			nRowHeight = m_pList->fontMetrics().height();
		nPageSize = qMax(1, m_pList->viewport()->height() / nRowHeight);

		for (nPos = 0; nPos < nPageSize; nPos++) {
			pNewItem = (pKey->key() == Qt::Key_PageUp) ?
				m_pList->itemAbove(pItem) : m_pList->itemBelow(pItem);
			if (pNewItem == nullptr)
				break;
			pItem = pNewItem;
		}
		break;

	default:
		pKey->ignore();
		return;
	}

	// Select the first item if no other item was selected
	if (pItem == nullptr)
		pItem = m_pList->topLevelItem(0);
	if (pItem == nullptr)
		return;

	qCDebug(lcSearchList) << "key" << pKey->key() << "from row"
		<< (pFrom ? m_pList->indexOfTopLevelItem(pFrom) : -1) << "to row"
		<< m_pList->indexOfTopLevelItem(pItem);

	// Select the new item
	m_pList->setCurrentItem(pItem);
	m_pList->scrollToItem(pItem);
}

/**
 * Shows the tool-tip of the list item under the mouse pointer.
 * Replaces the 1.6.2 ListToolTip class.
 * @param	pObj	The object that received the event
 * @param	pEvent	The event
 * @return	true if the event was handled
 */
bool SearchList::eventFilter(QObject* pObj, QEvent* pEvent)
{
	QHelpEvent* pHelp;
	QTreeWidgetItem* pItem;
	QString sTip;

	if (pObj != m_pList->viewport() || pEvent->type() != QEvent::ToolTip)
		return QWidget::eventFilter(pObj, pEvent);

	pHelp = static_cast<QHelpEvent*>(pEvent);
	pItem = m_pList->itemAt(pHelp->pos());
	if (pItem == nullptr || !getTip(pItem, sTip) || sTip.isEmpty()) {
		QToolTip::hideText();
		pEvent->ignore();
		return true;
	}

	QToolTip::showText(pHelp->globalPos(), sTip, m_pList->viewport(),
		m_pList->visualItemRect(pItem));
	return true;
}
