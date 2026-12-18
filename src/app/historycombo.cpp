/***************************************************************************
 *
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AS IS'' AND ANY EXPRESS OR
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

#include <QLineEdit>
#include "app/historycombo.h"

Q_LOGGING_CATEGORY(lcHistoryCombo, "kscope.app.historycombo", QtInfoMsg)

/**
 * Class constructor.
 * Creates an editable combo box that keeps at most 50 items and does not insert
 * typed text by itself: items are added through addToHistory() only. Typed text
 * is never changed to match an item: QComboBox's own completer would complete it
 * in place and ignore the case, which matters for symbols.
 * @param	pParent	The parent widget
 */
HistoryCombo::HistoryCombo(QWidget* pParent) : QComboBox(pParent),
	m_bDuplicates(true)
{
	setEditable(true);
	setMaxCount(50);
	setInsertPolicy(QComboBox::NoInsert);
	setCompleter(nullptr);

	connect(lineEdit(), &QLineEdit::returnPressed, this,
		&HistoryCombo::returnPressed);
}

/**
 * Adds an item to the top of the history and makes it the current text.
 * Empty items are ignored. With duplicates disabled, the first existing item
 * equal to the new one is removed first. The oldest items are dropped from the
 * bottom when there are more than maxCount().
 * @param	sItem	The item to add
 */
void HistoryCombo::addToHistory(const QString& sItem)
{
	if (sItem.isEmpty())
		return;

	if (!m_bDuplicates) {
		int nIndex = findText(sItem, Qt::MatchExactly | Qt::MatchCaseSensitive);
		if (nIndex >= 0)
			removeItem(nIndex);
	}

	insertItem(0, sItem);
	setCurrentIndex(0);

	while (count() > maxCount())
		removeItem(count() - 1);

	qCDebug(lcHistoryCombo) << "added" << sItem << "count" << count();
}

/**
 * @return	The texts of all items, newest first
 */
QStringList HistoryCombo::historyItems() const
{
	QStringList slItems;
	for (int i = 0; i < count(); i++)
		slItems.append(itemText(i));

	return slItems;
}

/**
 * Replaces the history. Only the last maxCount() items of the list are kept, in
 * order; the current text becomes empty.
 * @param	slItems	The new items, newest first
 */
void HistoryCombo::setHistoryItems(const QStringList& slItems)
{
	QStringList slKept = slItems.mid(qMax(0, slItems.size() - maxCount()));

	clear();
	addItems(slKept);
	setCurrentIndex(-1);
	clearEditText();

	qCDebug(lcHistoryCombo) << "history set," << slItems.size() << "items,"
		<< slKept.size() << "kept";
}
