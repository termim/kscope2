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
#include <QLoggingCategory>
#include <QTreeWidgetItem>
#include <KLocalizedString>
#include "query/queryresultsmenu.h"

Q_LOGGING_CATEGORY(lcQueryResultsMenu, "kscope.query.resultsmenu", QtInfoMsg)

/**
 * Class constructor.
 * Creates the menu actions.
 * @param	pParent	Parent widget
 */
QueryResultsMenu::QueryResultsMenu(QWidget* pParent) :
	QMenu(pParent),
	m_sCopyName(i18n("&Copy Function")),
	m_pItem(nullptr),
	m_nCol(0)
{
	// Create the menu
	m_pViewSource = addAction(i18n("&View Source"), this,
		&QueryResultsMenu::slotViewSource);
	m_pFindDef = addAction(i18n("Find &Definition"), this,
		&QueryResultsMenu::slotFindDef);
	addSeparator();
	m_pCopy = addAction(i18n("&Copy"), this, &QueryResultsMenu::slotCopy);
	addSeparator();
	m_pFilter = addAction(i18n("&Filter..."), this,
		&QueryResultsMenu::slotFilter);
	m_pShowAll = addAction(i18n("&Show All"), this,
		&QueryResultsMenu::showAll);
	addSeparator();
	m_pRemove = addAction(i18n("&Remove Item"), this,
		&QueryResultsMenu::slotRemove);
}

/**
 * Class destructor.
 */
QueryResultsMenu::~QueryResultsMenu()
{
}

/**
 * Displays the popup-menu at the requested coordinates.
 * @param	pItem	The item on which the menu was requested
 * @param	ptPos	The requested position for the menu
 * @param	nCol	The column over which the menu was requested, -1 if no
 *					column is associated with the request
 */
void QueryResultsMenu::slotShow(QTreeWidgetItem* pItem, const QPoint& ptPos,
	int nCol)
{
	// Save the requested item and column number to use in signals
	m_pItem = pItem;
	m_nCol = nCol;
	qCDebug(lcQueryResultsMenu) << "show menu column" << nCol << "has item"
		<< (pItem != nullptr);

	if (m_pItem == nullptr) {
		// No item selected, disable everything but the "Filter" and "Show All"
		// items
		m_pViewSource->setEnabled(false);
		m_pFindDef->setEnabled(false);
		m_pCopy->setEnabled(false);
		m_pRemove->setEnabled(false);
	}
	else {
		// Item selected, enable record-specific actions
		m_pViewSource->setEnabled(true);
		m_pCopy->setEnabled(true);
		m_pRemove->setEnabled(true);

		// The "Find Definition" item should only be enabled if the mouse
		// was clicked over a valid function name
		m_pFindDef->setEnabled((m_nCol == 0) &&
			(m_pItem->text(0) != "<global>"));

		// Set menu contents according to the column number
		switch (m_nCol) {
		case 0:
			m_pCopy->setText(m_sCopyName);
			break;

		case 1:
			m_pCopy->setText(i18n("&Copy File"));
			break;

		case 2:
			m_pCopy->setText(i18n("&Copy Line Number"));
			break;

		case 3:
			m_pCopy->setText(i18n("&Copy Text"));
			break;

		default:
			m_nCol = 0;
		}
	}

	// Show the menu
	popup(ptPos);
}

/**
 * Emits the viewSource() signal.
 * This slot is activated when the "View Source" item is selected.
 */
void QueryResultsMenu::slotViewSource()
{
	qCDebug(lcQueryResultsMenu) << "view source";
	if (m_pItem != nullptr)
		emit viewSource(m_pItem);
}

/**
 * Emits the findDef() signal.
 * This slot is activated when the "Find Definition" item is selected.
 */
void QueryResultsMenu::slotFindDef()
{
	qCDebug(lcQueryResultsMenu) << "find definition";
	if (m_pItem != nullptr)
		emit findDef(m_pItem->text(0));
}

/**
 * Emits the copy() signal.
 * This slot is activated when the "Copy [Column]" item is selected.
 */
void QueryResultsMenu::slotCopy()
{
	qCDebug(lcQueryResultsMenu) << "copy column" << m_nCol;
	if (m_pItem != nullptr)
		emit copy(m_pItem, m_nCol);
}

/**
 * Emits the filter() signal.
 * This slot is activated when the "Filter..." item is selected.
 */
void QueryResultsMenu::slotFilter()
{
	qCDebug(lcQueryResultsMenu) << "filter column" << m_nCol;
	emit filter(m_nCol);
}

/**
 * Emits the remove() signal.
 * This slot is activated when the "Remove" item is selected.
 */
void QueryResultsMenu::slotRemove()
{
	qCDebug(lcQueryResultsMenu) << "remove item";
	if (m_pItem != nullptr)
		emit remove(m_pItem);
}
