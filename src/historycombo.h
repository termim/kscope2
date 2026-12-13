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

#ifndef HISTORYCOMBO_H
#define HISTORYCOMBO_H

#include <QComboBox>
#include <QLoggingCategory>
#include <QStringList>

Q_DECLARE_LOGGING_CATEGORY(lcHistoryCombo)

/**
 * An editable combo box that keeps a history of entered texts, newest first.
 * Replaces the KDE 3 KHistoryCombo in the Designer forms, with the subset of its
 * API that KScope uses and the same history rules: new items go on top, at most
 * maxCount() (50) items are kept, and with duplicates disabled an existing equal
 * item is removed before the new one is added.
 * @author Mikhail Terekhov
 */
class HistoryCombo : public QComboBox
{
	Q_OBJECT

public:
	explicit HistoryCombo(QWidget* pParent = nullptr);

	void addToHistory(const QString& sItem);
	QStringList historyItems() const;
	void setHistoryItems(const QStringList& slItems);

	/** @return true if equal items may appear more than once */
	bool duplicatesEnabled() const { return m_bDuplicates; }

	/**
	 * @param	bEnable	true to allow equal items more than once, false to
	 *					keep only the newest one
	 */
	void setDuplicatesEnabled(bool bEnable) { m_bDuplicates = bEnable; }

signals:
	/** Emitted when Return is pressed in the line edit. */
	void returnPressed();

private:
	/** true if equal items may appear more than once. */
	bool m_bDuplicates;
};

#endif
