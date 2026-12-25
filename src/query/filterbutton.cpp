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

#include <QHBoxLayout>
#include <QLoggingCategory>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <KLocalizedString>
#include "query/filterbutton.h"
#include "query/queryview.h"

Q_LOGGING_CATEGORY(lcFilterButton, "kscope.query.filterbutton", QtInfoMsg)

namespace
{
/** The space between the picture and the border of a button, in pixels. */
const int BUTTON_MARGIN = 2;

/**
 * Icons shared by all filter buttons, passed in by the application.
 */
struct FilterIcons
{
	/** Opens the filter dialogue. */
	QIcon iconFilter;

	/** Removes the filters. */
	QIcon iconClear;
};

/**
 * @return	The shared icons
 */
FilterIcons& icons()
{
	static FilterIcons s;
	return s;
}
}

/**
 * Class constructor.
 * @param	pView	The view to filter
 * @param	pParent	The parent widget
 */
FilterButton::FilterButton(QueryView* pView, QWidget* pParent) :
	QToolButton(pParent),
	m_pView(pView)
{
	connect(this, &QToolButton::clicked, this, &FilterButton::slotClicked);
	connect(pView, &QueryView::filterChanged, this, &FilterButton::showState);
	showState(pView->isFiltered());
}

/**
 * Sets the icons of all filter buttons.
 * Called by the application before any button is created.
 * @param	iconFilter	The icon of a view without a filter
 * @param	iconClear	The icon of a view with a filter
 */
void FilterButton::setIcons(const QIcon& iconFilter, const QIcon& iconClear)
{
	// Both are null when the application releases its icons
	if (iconFilter.isNull() != iconClear.isNull()) {
		qCWarning(lcFilterButton) << "icon missing: filter" << iconFilter.isNull()
			<< "clear" << iconClear.isNull();
	}

	icons().iconFilter = iconFilter;
	icons().iconClear = iconClear;
}

/**
 * @param	pTabs	The tab widget
 * @return	The side of the tabs without the close button, which depends on the style
 */
QTabBar::ButtonPosition FilterButton::tabSide(const QTabWidget* pTabs)
{
	const QTabBar* pTabBar = pTabs->tabBar();
	const int nCloseSide = pTabBar->style()->styleHint(
		QStyle::SH_TabBar_CloseButtonPosition, nullptr, pTabBar);

	return nCloseSide == QTabBar::LeftSide ? QTabBar::RightSide : QTabBar::LeftSide;
}

/**
 * Puts a button on a tab, at the side without the close button.
 * The button is made flat and small, and never takes the focus. The tab bar owns it, and
 * deletes it with the tab.
 * @param	pTabs	The tab widget
 * @param	nIndex	The index of the tab
 * @param	pButton	The button
 * @param	pBefore	A widget of a fixed size to show before the button, nullptr if there
 *					is none
 */
void FilterButton::addToTab(QTabWidget* pTabs, int nIndex, QToolButton* pButton,
	QWidget* pBefore)
{
	const auto side = tabSide(pTabs);
	const int nIconSize = pButton->style()->pixelMetric(QStyle::PM_SmallIconSize,
		nullptr, pButton);

	pButton->setAutoRaise(true);
	pButton->setFocusPolicy(Qt::NoFocus);
	pButton->setIconSize(QSize(nIconSize, nIconSize));
	pButton->setFixedSize(nIconSize + 2 * BUTTON_MARGIN,
		nIconSize + 2 * BUTTON_MARGIN);

	// The Breeze style paints a background behind a tool button that is a direct child
	// of a tab bar, as it does for the scroll buttons
	QWidget* pHolder = new QWidget();
	QHBoxLayout* pLayout = new QHBoxLayout(pHolder);
	pLayout->setContentsMargins(0, 0, 0, 0);
	pLayout->setSpacing(BUTTON_MARGIN);
	if (pBefore != nullptr)
		pLayout->addWidget(pBefore);
	pLayout->addWidget(pButton);
	pHolder->setFixedSize(pLayout->sizeHint());
	pTabs->tabBar()->setTabButton(nIndex, side, pHolder);
	qCDebug(lcFilterButton) << "button on tab" << nIndex << "side" << side;
}

/**
 * Tells what a button without a text does. A screen reader reads a tool tip only as the
 * description of a button, so the text is also set as its name.
 * @param	pButton	The button
 * @param	sText	The text
 */
void FilterButton::setHelp(QToolButton* pButton, const QString& sText)
{
	pButton->setToolTip(sText);
	pButton->setAccessibleName(sText);
}

/**
 * Shows what a click does.
 * @param	bFiltered	true if the view has a filter, false otherwise
 */
void FilterButton::showState(bool bFiltered)
{
	qCDebug(lcFilterButton) << "filtered:" << bFiltered;
	setIcon(bFiltered ? icons().iconClear : icons().iconFilter);
	setHelp(this, bFiltered ? i18n("Remove the filter") : i18n("Filter the results"));
}

/**
 * Opens the filter dialogue, or removes the filters if there are any.
 */
void FilterButton::slotClicked()
{
	if (m_pView == nullptr)
		return;

	emit aboutToAct();
	const bool bFiltered = m_pView->isFiltered();
	qCDebug(lcFilterButton) << "clicked, filtered:" << bFiltered;
	if (bFiltered)
		m_pView->slotShowAll();
	else
		m_pView->slotFilter(QueryView::AllColumns);
}
