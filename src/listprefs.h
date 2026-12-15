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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AS IS'' AND ANY EXPRESS OR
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

#ifndef LISTPREFS_H
#define LISTPREFS_H

#include <QAbstractItemView>
#include <QColor>
#include <QFont>
#include <QHeaderView>
#include <QPalette>
#include <QTimer>
#include <QTreeWidget>

/**
 * Colours and font of a list view.
 * KScope 1.6.2 list views read these from Config() themselves; the ported views
 * receive them from KScope instead (see KScope::applyViewSettings()).
 */
struct ListPrefs
{
	/** Text colour (KScopeConfig default for every list: black). */
	QColor clrFore = Qt::black;

	/** Background colour (KScopeConfig default for every list: white). */
	QColor clrBack = Qt::white;

	/** List font; default-constructed means the application font. */
	QFont font;
};

/**
 * Applies list preferences to a view: the background colour becomes the
 * palette's Base role, the text colour its Text role, and the font the view's
 * font.
 * @param	pView	The view to change
 * @param	prefs	The colours and font to apply
 */
inline void applyListPrefs(QAbstractItemView* pView, const ListPrefs& prefs)
{
	QPalette pal = pView->palette();

	pal.setColor(QPalette::Base, prefs.clrBack);
	pal.setColor(QPalette::Text, prefs.clrFore);
	pView->setPalette(pal);
	pView->setFont(prefs.font);
}

/**
 * Lets an unsorted list be sorted by a click on a column header, as a Qt 3
 * QListView with an out-of-range sort column was. The first click sorts
 * ascending by the clicked column; after that QTreeWidget handles header clicks
 * itself (the order toggles).
 * @param	pList	The list to change
 */
inline void enableSortOnHeaderClick(QTreeWidget* pList)
{
	pList->header()->setSectionsClickable(true);
	QObject::connect(pList->header(), &QHeaderView::sectionClicked, pList,
		[pList](int nCol) {
			if (pList->isSortingEnabled())
				return;

			pList->setSortingEnabled(true);
			pList->sortByColumn(nCol, Qt::AscendingOrder);
		});
}

/**
 * Makes the columns of a list as wide as their contents, as a Qt 3 QListView
 * did: they start with the width of their titles and grow when items are added
 * or changed, but never shrink by themselves. If they do not fit the list, it
 * scrolls. Call this after the columns were created.
 * @param	pList	The list to change
 */
inline void fitColumnsToContents(QTreeWidget* pList)
{
	QTimer* pTimer = new QTimer(pList);

	pList->header()->setStretchLastSection(false);
	for (int i = 0; i < pList->columnCount(); i++)
		pList->resizeColumnToContents(i);

	// Adjust the columns once for all items added in one go
	pTimer->setSingleShot(true);
	pTimer->setInterval(0);
	QObject::connect(pTimer, &QTimer::timeout, pList, [pList]() {
		for (int i = 0; i < pList->columnCount(); i++) {
			if (pList->isColumnHidden(i))
				continue;

			const int nWidth = pList->columnWidth(i);
			pList->resizeColumnToContents(i);
			if (pList->columnWidth(i) < nWidth)
				pList->setColumnWidth(i, nWidth);
		}
	});

	const auto adjust = [pTimer]() {
		if (!pTimer->isActive())
			pTimer->start();
	};
	QObject::connect(pList->model(), &QAbstractItemModel::rowsInserted, pTimer,
		adjust);
	QObject::connect(pList->model(), &QAbstractItemModel::dataChanged, pTimer,
		adjust);
	QObject::connect(pList, &QTreeWidget::itemExpanded, pTimer, adjust);

	// The sort arrow needs room in the title; it may be shown after this call
	QObject::connect(pList->header(), &QHeaderView::sortIndicatorChanged,
		pTimer, adjust);
	adjust();
}

#endif
