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

#ifndef TABWIDGET_H
#define TABWIDGET_H

#include <QIcon>
#include <QLoggingCategory>
#include <QPoint>
#include <QTabWidget>

class QMenu;
class QToolButton;

Q_DECLARE_LOGGING_CATEGORY(lcTabWidget)

/**
 * An extension to the standard Qt tab widget that allows the user to select
 * a tab from a list displayed as a popup menu.
 * The widget also detects drags that start on a tab with the Ctrl key held, and
 * reports them through the initiateDrag() signal. Drags without Ctrl are left
 * to the tab bar, which moves the tabs if setMovable() is on.
 * @author Elad Lahav
 */
class TabWidget : public QTabWidget
{
	Q_OBJECT

public:
	explicit TabWidget(QWidget* pParent = nullptr);
	~TabWidget() override;

	static void setListIcon(const QIcon& icon);

signals:
	/**
	 * Emitted when the user drags a page out of the tab bar, with the Ctrl
	 * key held.
	 * @param	pPage	The page whose tab is dragged
	 */
	void initiateDrag(QWidget* pPage);

protected:
	bool eventFilter(QObject* pObj, QEvent* pEvent) override;
	void scrollToTab(int nIndex);

private:
	/** The list button. */
	QToolButton* m_pButton;

	/** A popup-menu containing all tab labels. */
	QMenu* m_pMenu;

	/** The position (in tab bar coordinates) where the last left-button
		press occurred. */
	QPoint m_ptDragStart;

	/** The index of the tab under the last left-button press, or -1 if no
		drag can start. */
	int m_nDragTab = -1;

	/** true from the start of a page drag until the button is released. */
	bool m_bPageDrag = false;

	static QIcon& listIcon();

private slots:
	void slotShowTabList();
};

#endif
