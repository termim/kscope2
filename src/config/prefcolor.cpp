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

#include <QColorDialog>
#include <QTreeWidget>
#include "config/prefcolor.h"
#include "config/kscopeconfig.h"

/**
 * A list view item that shows the name of a GUI element and the colour
 * associated with it.
 * The colour fills the item's second column.
 * @author	Elad Lahav
 */
class ColorListItem : public QTreeWidgetItem
{
public:
	/**
	 * Class constructor.
	 * @param	pList	The owner list view
	 * @param	ce		The GUI element shown by this item
	 */
	ColorListItem(QTreeWidget* pList, KScopeConfig::ColorElement ce) :
		QTreeWidgetItem(pList, QStringList() << Config().getColorName(ce)
			<< ""),
		m_ce(ce) {
		setColor(Config().getColor(ce));
	}

	/**
	 * @return	The GUI element shown by this item
	 */
	KScopeConfig::ColorElement getElement() { return m_ce; }

	/**
	 * Changes the colour associated with this item.
	 * The colour fills the second column of the item.
	 * The colour set by this function is returned by getColor().
	 * @param	clr		The colour to set
	 */
	void setColor(const QColor& clr) {
		// Remember the colour
		m_clr = clr;
		setBackground(1, clr);
	}

	/**
	 * @return	The colour associated with this item
	 */
	QColor getColor() { return m_clr; }

private:
	/** The GUI element shown by this item. */
	KScopeConfig::ColorElement m_ce;

	/** The colour associated with this item. */
	QColor m_clr;
};

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
PrefColor::PrefColor(QWidget* pParent) : QWidget(pParent)
{
	setupUi(this);
	m_pList->setRootIsDecorated(false);

	// Edit an element when it is double-clicked or Enter is pressed
	connect(m_pList, &QTreeWidget::itemActivated, this,
		&PrefColor::slotItemSelected);

	// Set initial values
	load();
}

/**
 * Class destructor.
 */
PrefColor::~PrefColor()
{
}

/**
 * Reads the current settings from the configuration object, and applies them
 * the the page's widget.
 */
void PrefColor::load()
{
	uint i;

	// Create a list item for every GUI element (replacing any old ones, so
	// that reloading after Defaults does not add a second set of rows)
	m_pList->clear();
	for (i = 0; i <= KScopeConfig::LAST_COLOR; i++)
		new ColorListItem(m_pList, (KScopeConfig::ColorElement)i);

	// Sorted by name
	m_pList->sortItems(0, Qt::AscendingOrder);
	m_pList->resizeColumnToContents(0);
}

/**
 * Commits settings changes to the configuration object.
 */
void PrefColor::apply()
{
	ColorListItem* pItem;
	int i;

	// Store the colour of every GUI element
	for (i = 0; i < m_pList->topLevelItemCount(); i++) {
		pItem = static_cast<ColorListItem*>(m_pList->topLevelItem(i));
		Config().setColor(pItem->getElement(), pItem->getColor());
	}
}

/**
 * Displays a colour selection dialogue when an item is selected.
 * If the user chooses a new colour, it is set to the selected item.
 * This slot is connected to the itemActivated() signal of the list view
 * (double click or Enter).
 * @param	pItem	The selected item
 */
void PrefColor::slotItemSelected(QTreeWidgetItem* pItem)
{
	ColorListItem* pClrItem;
	QColor clr;

	pClrItem = static_cast<ColorListItem*>(pItem);
	clr = QColorDialog::getColor(pClrItem->getColor(), this);
	if (clr.isValid()) {
		pClrItem->setColor(clr);
		emit modified();
	}
}
