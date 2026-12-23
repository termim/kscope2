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

#ifndef QUERYWIDGET_H
#define QUERYWIDGET_H

#include <QIcon>
#include <QPoint>
#include <QStringList>
#include <QWidget>
#include "ui_querywidgetlayout.h"
#include "app/tabwidget.h"
#include "query/historypage.h"
#include "query/querypage.h"

class QMenu;
class QAction;

/**
 * A tabbed-window holding Cscope query results pages.
 * The tab icons and the brief-captions option are passed in through static
 * setters (setTabIcons(), setBriefCaptions()); the widget reads no global
 * configuration.
 * @author Elad Lahav
 */

class QueryWidget : public QWidget, public Ui::QueryWidgetLayout
{
   Q_OBJECT

public:
	explicit QueryWidget(QWidget* pParent = nullptr);
	~QueryWidget();

	void addQueryPage();
	void initQuery(uint, const QString&, bool);
	void applyPrefs();
	QStringList loadPages(const QString&, const QStringList&);
	void savePages(const QString&, QStringList&);
	void addHistoryRecord(const QString&, uint, const QString&);
	void selectActiveHistory();
	void setPageMenu(QMenu* pMenu, QAction* pLockAction);
	
	static void setTabIcons(const QIcon& iconUnlocked,
		const QIcon& iconLocked);
	static void setBriefCaptions(bool bBrief);
	
	/**
	 * Enables/disables new history items.
	 * @param	bEnabled	true to enable new history items, false to 
	 *						disable
	 */
	void setHistoryEnabled(bool bEnabled) { m_bHistEnabled = bEnabled; }

public slots:
	void slotNewQueryPage();
	void slotLockCurrent(bool);
	void slotLockCurrent();
	void slotRefreshCurrent();
	void slotFilterCurrent();
	void slotShowAllCurrent();
	void slotNextResult();
	void slotPrevResult();
	void slotCloseCurrent();
	void slotCloseAll();
	void slotHistoryPrev();
	void slotHistoryNext();
	
signals:
	/**
 	 * Emitted when the a lineRequested() signal is received from any of the
	 * currently open query pages. 
	 * @param	sPath	The full path of the requested source file
	 * @param	nLine	The requested line number
	 */
	void lineRequested(const QString& sPath, uint nLine);
	
	/**
	 * Emitted when the user requests a query on a new page. The receiver calls
	 * addQueryPage() when the query starts.
	 */
	void newQuery();
	
private:
	/** A popup menu with query page commands (new query, lock/unlock, close
		query, etc.). */
	QMenu* m_pPageMenu = nullptr;
	
	/** A toggle-like action for changing the locked state of a query. */
	QAction* m_pLockAction = nullptr;
	
	/** The active history page. */
	HistoryPage* m_pHistPage = nullptr;
	
	/** Determines whether history items should be added to the active
		history page. */
	bool m_bHistEnabled = true;
	
	/** The number of query pages currently open. */
	int m_nQueryPages = 0;
	
	/** The names of the files whose pages were loaded. savePages() deletes
		those that are outdated. */
	QStringList m_slLoadedFiles;
	
	void setPageCaption(QueryPageBase*);
	void addFilterButton(QueryPageBase* pPage);
	
	/**
	 * @return	The active page in the tab widget
	 */
	inline QueryPageBase* currentPage()	{ 
		return qobject_cast<QueryPageBase*>(m_pQueryTabs->currentWidget());
	}
	
	/**
	 * @param	pWidget	A query page to set as the current one
	 */
	inline void setCurrentPage(QWidget* pWidget) {
		if (pWidget)
			m_pQueryTabs->setCurrentWidget(pWidget);
	}
		
	/**
	 * Determines if a page is a history page.
	 * @param	pPage	The page to check
	 * @return	true if the given page is a history page
	 */
	inline bool isHistoryPage(QWidget* pPage) {
		return qobject_cast<HistoryPage*>(pPage) != nullptr;
	}
	
	void setPageLocked(QueryPageBase*, bool);
	void findQueryPage();
	void findHistoryPage();
	void closePage(QWidget*);
	void showPageMenu(QWidget*, const QPoint&);
		
private slots:
	void slotRequestLine(const QString&, uint);
	void slotCurrentChanged(int);
	void slotClosePage(int);
	void slotTabBarMenu(const QPoint&);
};

#endif
