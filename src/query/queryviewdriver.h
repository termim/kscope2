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

#ifndef QUERYVIEWDRIVER_H
#define QUERYVIEWDRIVER_H

#include <QObject>
#include <QPointer>
#include "frontends/cscopetool.h"
#include "query/cscopeprogress.h"

class ClassQuery;
class QTreeWidgetItem;
class QueryView;

/**
 * Executes a query and displays the results in a QueryView widget.
 * Queries about classes (ClassQuery::Type) read the class data of the project, all
 * others run Cscope.
 * This class is used in conjunction with QueryView to create a query
 * display object. The driver uses the view widget to display result records
 * of an executed query. It also uses the view as a parent widget for the
 * query progress bar.
 * @author Elad Lahav
 */
class QueryViewDriver : public QObject
{
	Q_OBJECT

public:
	QueryViewDriver(QueryView*, QObject* pParent = nullptr,
		CscopeTool* pCscope = nullptr);
	~QueryViewDriver();

	void query(uint, const QString&, bool bCase,
		QTreeWidgetItem* pItem = nullptr);
	static bool ensureSource(uint nType);

	/**
	 * @return	true if a query is currently running, false otherwise
	 */
	bool isRunning() { return m_bRunning; }

private:
	/** Cscope object for running queries (owned by the driver). */
	CscopeTool* m_pCscope;

	/** Runs the queries about classes. */
	ClassQuery* m_pClassQuery;

	/** The number of the running class query (ClassQuery::start()), 0 if the
		current query runs Cscope or was cancelled. */
	uint m_nClassQuery;

	/** true while the end of a Cscope process that was killed for a class query
		has no meaning. */
	bool m_bDropFinished = false;

	/** The view to which this object adds result records; reset when the
		view is destroyed. */
	QPointer<QueryView> m_pView;

	/** QueryView item passed to addRecord(). */
	QTreeWidgetItem* m_pItem;

	/** Displays query progress information. */
	CscopeProgress m_progress;

	/** This flag is set to true when a query is executed, and back to false
		when the query has finished. */
	bool m_bRunning;

	void queryEnded();
	void stopCscope();

private slots:
	void slotDataReady(FrontendToken*);
	void slotFinished(uint);
	void slotClassDone(uint);
	void slotProgress(int, int);
	void slotViewClosed();
};

#endif
