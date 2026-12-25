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

#ifndef FILTERBUTTON_H
#define FILTERBUTTON_H

#include <QIcon>
#include <QPointer>
#include <QTabBar>
#include <QToolButton>

class QTabWidget;
class QueryView;

/**
 * A small button for the tab of a page with a QueryView.
 * It opens the filter dialogue of the view, or removes the filters if there are any.
 * The picture shows which of the two a click does. It follows the view, as filters are
 * also set and removed by menus and new queries.
 * The icons are passed in through setIcons(); the button reads no global configuration.
 * @author Mikhail Terekhov
 */
class FilterButton : public QToolButton
{
	Q_OBJECT

public:
	explicit FilterButton(QueryView* pView, QWidget* pParent = nullptr);

	static void setIcons(const QIcon& iconFilter, const QIcon& iconClear);
	static QTabBar::ButtonPosition tabSide(const QTabWidget* pTabs);
	static void addToTab(QTabWidget* pTabs, int nIndex, QToolButton* pButton,
		QWidget* pBefore = nullptr);
	static void setHelp(QToolButton* pButton, const QString& sText);

signals:
	/**
	 * Emitted after a click, before the button opens the dialogue or removes the filters.
	 * The owner selects the tab now: a click on the button does not, and while the mouse
	 * button is held, a tab that scrolls into view would move away from the pointer.
	 */
	void aboutToAct();

private:
	/** The view to filter. */
	QPointer<QueryView> m_pView;

	void showState(bool bFiltered);
	void slotClicked();
};

#endif
