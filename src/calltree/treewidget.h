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

#ifndef TREEWIDGET_H
#define TREEWIDGET_H

#include <QJsonArray>
#include "query/queryview.h"

class QueryViewDriver;

Q_DECLARE_LOGGING_CATEGORY(lcTreeWidget)

/**
 * A tree-like widget displaying a hierarchical list of functions or classes.
 * Depending on its mode, child items represent functions called by or calling
 * their parent item, or the parents or children of a class.
 * @author Elad Lahav
 */
class TreeWidget : public QueryView
{
	Q_OBJECT
	
public:
	explicit TreeWidget(QWidget* pParent = nullptr);
	~TreeWidget();
	
	/**
	 * The type of tree to display.
	 */
	enum Mode { Called, Calling, Parents, Children };
	
	void setMode(Mode);
	void setRoot(const QString&);
	void queryRoot();

	/**
	 * @param	bCase	true if the case matters in the query of the root
	 */
	void setRootCase(bool bCase) { m_bRootCase = bCase; }

	QJsonArray toJson() const;
	bool fromJson(const QJsonArray&);
	
	QTreeWidgetItem* addRecord(const QString&, const QString&, const QString&,
		const QString&, QTreeWidgetItem* pParent = nullptr) override;
	void queryFinished(uint, QTreeWidgetItem* pParent = nullptr) override;
	
private:
	/** The query type to use (CscopeTool, ClassQuery), based on the mode. */
	uint m_nQueryType;
	
	/** true if the case matters in the query of the root, which has the text of the
		user. The other items have names that were found. */
	bool m_bRootCase = true;

	/** Runs queries and outputs the results as tree items. */
	QueryViewDriver* m_pDriver;
	
	static bool isQueried(const QTreeWidgetItem*);
	QString queryText(const QTreeWidgetItem*) const;

private slots:
	void slotQueryItem(QTreeWidgetItem*);
};

#endif
