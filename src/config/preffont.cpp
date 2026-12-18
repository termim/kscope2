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

#include <QFontDialog>
#include <QTreeWidget>
#include <KLocalizedString>
#include "config/preffont.h"
#include "config/kscopeconfig.h"

/**
 * A list view item that shows the name of a GUI element and the font
 * associated with it.
 * The font is presented in the form of a sample text drawn using this font.
 * @author	Elad Lahav
 */
class FontListItem : public QTreeWidgetItem
{
public:
	/**
	 * Class constructor.
	 * @param	pList	The owner list view
	 * @param	fe		The GUI element shown by this item
	 */
	FontListItem(QTreeWidget* pList, KScopeConfig::FontElement fe) :
		QTreeWidgetItem(pList, QStringList() << Config().getFontName(fe)
			<< i18n("Sample")),
		m_fe(fe) {
		setItemFont(Config().getFont(fe));
	}

	/**
	 * @return	The GUI element shown by this item
	 */
	KScopeConfig::FontElement getElement() { return m_fe; }

	/**
	 * Changes the font associated with this item.
	 * The sample text in the second column is shown in this font.
	 * The font set by this function is returned by getFont().
	 * @param	font	The font to set
	 */
	void setItemFont(const QFont& font) {
		// Remember the font
		m_font = font;
		QTreeWidgetItem::setFont(1, font);
	}

	/**
	 * @return	The font associated with this item
	 */
	QFont getFont() { return m_font; }

private:
	/** The GUI element shown by this item. */
	KScopeConfig::FontElement m_fe;

	/** The font associated with this item. */
	QFont m_font;
};

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
PrefFont::PrefFont(QWidget* pParent) : QWidget(pParent)
{
	setupUi(this);
	m_pList->setRootIsDecorated(false);

	// Edit an element when it is double-clicked or Enter is pressed
	connect(m_pList, &QTreeWidget::itemActivated, this,
		&PrefFont::slotItemSelected);

	// Set initial values
	load();
}

/**
 * Class destructor.
 */
PrefFont::~PrefFont()
{
}

/**
 * Reads the current settings from the configuration object, and applies them
 * the the page's widget.
 */
void PrefFont::load()
{
	uint i;

	// Create a list item for every GUI element (replacing any old ones, so
	// that reloading after Defaults does not add a second set of rows)
	m_pList->clear();
	for (i = 0; i <= KScopeConfig::LAST_FONT; i++)
		new FontListItem(m_pList, (KScopeConfig::FontElement)i);

	// Sorted by name
	m_pList->sortItems(0, Qt::AscendingOrder);
	m_pList->resizeColumnToContents(0);
}

/**
 * Commits settings changes to the configuration object.
 */
void PrefFont::apply()
{
	FontListItem* pItem;
	int i;

	// Store the font of every GUI element
	for (i = 0; i < m_pList->topLevelItemCount(); i++) {
		pItem = static_cast<FontListItem*>(m_pList->topLevelItem(i));
		Config().setFont(pItem->getElement(), pItem->getFont());
	}
}

/**
 * Displays a font selection dialogue when an item is selected.
 * If the user chooses a new font, it is set to the selected item.
 * This slot is connected to the itemActivated() signal of the list view
 * (double click or Enter).
 * @param	pItem	The selected item
 */
void PrefFont::slotItemSelected(QTreeWidgetItem* pItem)
{
	FontListItem* pFontItem;
	QFont font;
	bool bOk;

	pFontItem = static_cast<FontListItem*>(pItem);
	font = QFontDialog::getFont(&bOk, pFontItem->getFont(), this);
	if (bOk) {
		pFontItem->setItemFont(font);
		emit modified();
	}
}
