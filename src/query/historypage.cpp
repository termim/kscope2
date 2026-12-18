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

#include <KLocalizedString>
#include "query/historypage.h"
#include "frontends/sessionfile.h"
#include "query/historyview.h"

int HistoryPage::s_nMaxPageID = 0;

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
HistoryPage::HistoryPage(QWidget* pParent) :
	QueryPageBase(pParent),
	m_nPageID(++s_nMaxPageID)
{
	// Create the view (also sets colours and font)
	setView(new HistoryView(this));

	connect(m_pView, &QueryView::lineRequested, this,
		&QueryPageBase::lineRequested);
}

/**
 * Class destructor.
 */
HistoryPage::~HistoryPage()
{
	if (s_nMaxPageID == m_nPageID)
		s_nMaxPageID--;
}

/**
 * Creates a new position history record at the top of the list.
 * @param	sFile	The file name associated with the record
 * @param	nLine	The line number
 * @param	sText	The text of the file at the given line
 */
void HistoryPage::addRecord(const QString& sFile, uint nLine,
	const QString& sText)
{
	QTreeWidgetItem* pItem;
	int i, nIndex;

	pItem = m_pView->currentItem();
	if (pItem != nullptr) {
		// Do not add duplicate items
		if ((pItem->text(1) == sFile) && (pItem->text(2).toUInt() == nLine)) {
			qCDebug(lcQueryPage) << "history record skipped as duplicate:"
				<< sFile << nLine;
			return;
		}

		// Remove all items above the current one, so the new item is added to
		// the top of the list
		nIndex = m_pView->indexOfTopLevelItem(pItem);
		for (i = nIndex - 1; i >= 0; i--)
			delete m_pView->takeTopLevelItem(i);

		if (nIndex > 0)
			qCDebug(lcQueryPage) << "history records truncated:" << nIndex;
	}

	// Create the new item at the top of the list
	m_pView->addRecord("", sFile, QString::number(nLine), sText, nullptr);
}

/**
 * @return	The format of the files that hold history pages
 */
QString HistoryPage::getFormat() const
{
	return QStringLiteral("kscope-history");
}

/**
 * Adds the records of a stored page.
 * The view inserts each record at the top, so the oldest one, which is the last
 * in the file, comes first.
 * @param	arrRecords	The records, newest first
 */
void HistoryPage::addRecords(const QJsonArray& arrRecords)
{
	for (int i = arrRecords.size() - 1; i >= 0; i--)
		m_pView->addJsonRecord(arrRecords.at(i).toObject());
}

/**
 * Creates a tab caption for this page, based on the unique page ID.
 * @param	bBrief	true to use brief caption names, false otherwise
 */
QString HistoryPage::getCaption(bool bBrief) const
{
	return (bBrief ? QString(i18n("HIS ")) : QString(i18n("History "))) +
		QString::number(m_nPageID);
}

/**
 * Creates a unique file name for saving the contents of the history page.
 * The name has the number of the page, if no other file uses it.
 * @param	sProjPath	The full path of the project directory
 * @return	The unique file name to use
 */
QString HistoryPage::getFileName(const QString& sProjPath) const
{
	return SessionFile::freeName(sProjPath, QStringLiteral("History_"),
		m_nPageID);
}

