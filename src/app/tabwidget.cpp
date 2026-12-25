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
#include <QApplication>
#include <QMenu>
#include <QMouseEvent>
#include <QTabBar>
#include <QToolButton>
#include <KLocalizedString>
#include "app/tabwidget.h"

Q_LOGGING_CATEGORY(lcTabWidget, "kscope.app.tabwidget", QtInfoMsg)

/**
 * Class constructor.
 * @param	pParent	A pointer to the parent widget
 */
TabWidget::TabWidget(QWidget* pParent) : QTabWidget(pParent)
{
	// Create a popup menu
	m_pMenu = new QMenu(this);
	m_pMenu->setObjectName("tab_list_menu");

	// Set the current tab based on the menu selection
	connect(m_pMenu, &QMenu::triggered, this, [this](QAction* pAction) {
		setCurrentIndex(pAction->data().toInt());
	});

	// Create a button at the top-right corner of the tab widget
	m_pButton = new QToolButton(this);
	m_pButton->setObjectName("tab_list_button");
	m_pButton->setIcon(listIcon());
	m_pButton->setToolTip(i18n("Shows a list of all open tabs"));
	// Without a text, a screen reader has no other name for the button
	m_pButton->setAccessibleName(m_pButton->toolTip());
	m_pButton->adjustSize();
	setCornerWidget(m_pButton, Qt::TopRightCorner);

	// Show the popup-menu when the button is clicked
	connect(m_pButton, &QToolButton::clicked, this,
		&TabWidget::slotShowTabList);

	// Watch the tab bar for drags that start on a tab
	tabBar()->installEventFilter(this);
}

/**
 * Class destructor.
 */
TabWidget::~TabWidget()
{
}

/**
 * Sets the icon of the tab list button.
 * Must be called before any TabWidget object is created.
 * @param	icon	The icon to use
 */
void TabWidget::setListIcon(const QIcon& icon)
{
	listIcon() = icon;
	qCDebug(lcTabWidget) << "list icon set" << !icon.isNull();
}

/**
 * Provides storage for the icon of the tab list button.
 * @return	A reference to the shared icon
 */
QIcon& TabWidget::listIcon()
{
	static QIcon icon;
	return icon;
}

/**
 * Creates and displays a popup-menu containing all tab labels.
 * This slot is connected to the clicked() signal emitted by the list button.
 */
void TabWidget::slotShowTabList()
{
	int i;

	// Delete the previous menu
	m_pMenu->clear();

	// Create and populate the menu
	for (i = 0; i < count(); i++) {
		QAction* pAction = m_pMenu->addAction(tabText(i));
		pAction->setData(i);
	}

	// Show the menu
	qCDebug(lcTabWidget) << "tab list shown:" << count() << "tabs";
	m_pMenu->popup(mapToGlobal(m_pButton->pos()));
}

/**
 * Scrolls the tab bar until the given tab is visible. The current tab does not
 * change, and may be scrolled out of view.
 * QTabBar has no function for this, and does not scroll to a tab that was
 * moved. Its scroll buttons are used instead, which are known only by their
 * object names. Without them nothing is scrolled.
 * @param	nIndex	The index of the tab
 */
void TabWidget::scrollToTab(int nIndex)
{
	QTabBar* pBar = tabBar();

	if (nIndex < 0 || nIndex >= count())
		return;

	// The buttons are hidden if all tabs fit
	auto* pLeft = pBar->findChild<QToolButton*>("ScrollLeftButton");
	auto* pRight = pBar->findChild<QToolButton*>("ScrollRightButton");
	if (!pLeft || !pRight || !pLeft->isVisible() || !pRight->isVisible())
		return;

	// Find the part of the bar that shows tabs. The style decides on which
	// side each button is
	QRect rcVisible = pBar->rect();
	for (const QToolButton* pButton : {pLeft, pRight}) {
		const QRect rcButton = pButton->geometry();
		if (rcButton.center().x() < pBar->rect().center().x())
			rcVisible.setLeft(qMax(rcVisible.left(), rcButton.right() + 1));
		else
			rcVisible.setRight(qMin(rcVisible.right(), rcButton.left() - 1));
	}

	// Choose the side once, as a tab may be wider than the visible part
	const bool bToLeft = pBar->tabRect(nIndex).left() < rcVisible.left();
	const auto isOutside = [&]() {
		const QRect rcTab = pBar->tabRect(nIndex);
		return bToLeft ? rcTab.left() < rcVisible.left() :
			rcTab.right() > rcVisible.right();
	};

	// The buttons follow the order of the tabs, not the sides of the screen:
	// from right to left, the "left" button scrolls towards the right end
	QToolButton* pButton = (bToLeft != pBar->isRightToLeft()) ? pLeft : pRight;
	int nClicks = 0;
	while (isOutside() && pButton->isEnabled() && nClicks < count()) {
		const QRect rcOld = pBar->tabRect(nIndex);
		pButton->click();
		nClicks++;
		if (pBar->tabRect(nIndex) == rcOld)
			break;
	}

	if (nClicks > 0) {
		qCDebug(lcTabWidget) << "scrolled to tab" << nIndex << "with"
			<< nClicks << "clicks";
	}
}

/**
 * Detects drags that start on a tab of the tab bar.
 * A drag starts when the left button, pressed over a tab, moves at least the
 * application's drag distance. If the Ctrl key is held at that moment, the
 * initiateDrag() signal is emitted for the page of that tab, and the tab bar
 * gets no more moves until the button is released. Otherwise the tab bar
 * handles the drag. The choice is made once for each drag.
 * @param	pObj	The watched object
 * @param	pEvent	The event to filter
 * @return	true if the event was consumed, false otherwise
 */
bool TabWidget::eventFilter(QObject* pObj, QEvent* pEvent)
{
	if (pObj != tabBar())
		return QTabWidget::eventFilter(pObj, pEvent);

	switch (pEvent->type()) {
	case QEvent::MouseButtonPress: {
		QMouseEvent* pMouse = static_cast<QMouseEvent*>(pEvent);
		if (pMouse->button() == Qt::LeftButton) {
			m_ptDragStart = pMouse->position().toPoint();
			m_nDragTab = tabBar()->tabAt(m_ptDragStart);
			m_bPageDrag = false;
		}
		return false;
	}

	case QEvent::MouseMove: {
		QMouseEvent* pMouse = static_cast<QMouseEvent*>(pEvent);
		if (!(pMouse->buttons() & Qt::LeftButton))
			return false;

		// The tab bar must not move the tab of a dragged page
		if (m_bPageDrag)
			return true;

		if (m_nDragTab < 0)
			return false;

		if ((pMouse->position().toPoint() - m_ptDragStart).manhattanLength() <
			QApplication::startDragDistance()) {
			return false;
		}

		QWidget* pPage = widget(m_nDragTab);
		m_nDragTab = -1;
		if (!(pMouse->modifiers() & Qt::ControlModifier))
			return false;

		m_bPageDrag = true;
		qCDebug(lcTabWidget) << "drag started from tab" << indexOf(pPage);
		emit initiateDrag(pPage);
		return true;
	}

	case QEvent::MouseButtonRelease:
		m_nDragTab = -1;
		m_bPageDrag = false;
		return false;

	default:
		break;
	}

	return QTabWidget::eventFilter(pObj, pEvent);
}
