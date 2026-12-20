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

#ifndef QUERYRESULTSMENU_H
#define QUERYRESULTSMENU_H

#include <QMenu>

class QAction;
class QTreeWidgetItem;

// The signals with a QTreeWidgetItem* need the complete type in the moc code, or
// QTreeWidgetItem* is an unknown meta type there (QSignalSpy, queued connections).
Q_MOC_INCLUDE(<QTreeWidgetItem>)

/**
 * Provides a popup-menu for list views containing query results.
 * The popup menu contains commands for copying field text out of items and
 * for removing items.
 * This class assumes a certain ordering of the list columns (Function, File,
 * Line, Text). Views whose first column shows other names set the text of its
 * "Copy" entry.
 * @author Elad Lahav
 */
class QueryResultsMenu : public QMenu
{
	Q_OBJECT

public:
	explicit QueryResultsMenu(QWidget* pParent = nullptr);
	~QueryResultsMenu();

	/**
	 * @param	sText	The text of the "Copy" entry for the first column
	 */
	void setCopyNameText(const QString& sText) { m_sCopyName = sText; }

public slots:
	void slotShow(QTreeWidgetItem*, const QPoint&, int nCol);

signals:
	/**
	 * Indicates that the "View Source" menu item was selected.
	 * @param	pItem	The item for which the menu was displayed
	 */
	void viewSource(QTreeWidgetItem* pItem);

	/**
	 * Indicates that the "Find Definition" menu item was selected.
	 * @param	sFunc	The function to look for
	 */
	void findDef(const QString& sFunc);

	/**
	 * Indicates that the "Copy [Column]" menu item was selected.
	 * @param	pItem	The item for which the menu was displayed
	 * @param	nCol	The requested column
	 */
	void copy(QTreeWidgetItem* pItem, int nCol);

	/**
	 * Indicates that the "Filter..." menu item was selected.
	 * @param	nCol	The column in which to search
	 */
	void filter(int nCol);

	/**
	 * Indicates that the "Show All" menu item was selected.
	 */
	void showAll();

	/**
	 * Indicates that the "Remove Item" menu item was selected.
	 * @param	pItem	The item for which the menu was displayed
	 */
	void remove(QTreeWidgetItem* pItem);

private:
	/** "View Source" action. */
	QAction* m_pViewSource;

	/** "Find Definition" action. */
	QAction* m_pFindDef;

	/** "Copy [Column]" action. */
	QAction* m_pCopy;

	/** The text of the "Copy" entry for the first column. */
	QString m_sCopyName;

	/** "Filter..." action. */
	QAction* m_pFilter;

	/** "Show All" action. */
	QAction* m_pShowAll;

	/** "Remove Item" action. */
	QAction* m_pRemove;

	/** The item for which the popup menu is provided (may be nullptr). */
	QTreeWidgetItem* m_pItem;

	/** The list column for which the query was invoked. */
	int m_nCol;

private slots:
	void slotViewSource();
	void slotFindDef();
	void slotCopy();
	void slotFilter();
	void slotRemove();
};

#endif
