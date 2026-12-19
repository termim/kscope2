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

#include <QHeaderView>
#include <KLocalizedString>
#include "editor/ctagslist.h"

Q_LOGGING_CATEGORY(lcCtagsList, "kscope.editor.ctags", QtInfoMsg)

/**
 * Defines a special list item for the tag list.
 * This special definition allows the tag list to be sorted according to
 * symbol line numbers. By default, all items are treated as text, hence the
 * comparison of line numbers such as "123" and "24" sets "24" to be the
 * larger item. By overriding the comparison function, this class allows for
 * correct sorting.
 * @author Elad Lahav
 */
class CtagsListItem : public QTreeWidgetItem
{
public:
	/**
	 * Class constructor.
	 * @param	slTexts	The name, line and type of the tag
	 * @param	nLine	The line in which the tag is defined
	 */
	CtagsListItem(const QStringList& slTexts, uint nLine) :
		QTreeWidgetItem(slTexts), m_nLine(nLine) {}

	/**
	 * Compares two tag list items, and determines their order.
	 * The line column is compared numerically, other columns as text.
	 * @param	other	The item to compare against the local object
	 * @return	true if the local item sorts before the other one
	 */
	bool operator<(const QTreeWidgetItem& other) const override {
		int nCol;

		nCol = treeWidget() ? treeWidget()->sortColumn() : 0;
		if (nCol == 1)
			return text(1).toUInt() < other.text(1).toUInt();

		return QString::localeAwareCompare(text(nCol), other.text(nCol)) < 0;
	}

	/**
	 * @return	The line number associated with this item
	 */
	inline uint getLine() const { return m_nLine; }

private:
	/** The numeric value of the line number column of this item. */
	uint m_nLine;
};

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
CtagsList::CtagsList(QWidget* pParent) :
	SearchList(0, pParent),
	m_arrLines(16, nullptr),
	m_nItems(0),
	m_nCurItem(0),
	m_bReady(false),
	m_nCurLine(0),
	m_nPendLine(0)
{
	// Add the list columns
	m_pList->setColumnCount(3);
	m_pList->setHeaderLabels(QStringList() << i18n("Name") << i18n("Line")
		<< i18n("Type"));
	m_pList->headerItem()->setTextAlignment(1, Qt::AlignRight |
		Qt::AlignVCenter);
	fitColumnsToContents(m_pList);

	// Sort by the last order chosen by the user
	m_pList->header()->setSortIndicatorShown(true);
	m_pList->setSortingEnabled(true);
	m_pList->sortByColumn(defaultSortColumn(), defaultSortOrder());
	connect(m_pList->header(), &QHeaderView::sortIndicatorChanged, this,
		&CtagsList::slotSortChanged);

	// Set colours and font
	applyPrefs();
}

/**
 * Class destructor.
 */
CtagsList::~CtagsList()
{
}

/**
 * @return	The colours and font of tag lists (set by KScope)
 */
ListPrefs& CtagsList::defaultPrefs()
{
	static ListPrefs prefs;

	return prefs;
}

/**
 * @return	The sort column of new tag lists (default: name)
 */
int& CtagsList::defaultSortColumn()
{
	static int nColumn = 0;

	return nColumn;
}

/**
 * @return	The sort order of new tag lists (default: ascending)
 */
Qt::SortOrder& CtagsList::defaultSortOrder()
{
	static Qt::SortOrder order = Qt::AscendingOrder;

	return order;
}

/**
 * @return	The tag type icons, indexed by TypeIcon
 */
QList<QIcon>& CtagsList::typeIcons()
{
	static QList<QIcon> icons;

	return icons;
}

/**
 * Sets the colours and font of tag lists.
 * @param	prefs	The tag list colours and font
 */
void CtagsList::setDefaultPrefs(const ListPrefs& prefs)
{
	qCDebug(lcCtagsList) << "default prefs set: fore" << prefs.clrFore.name()
		<< "back" << prefs.clrBack.name() << "font" << prefs.font.toString();
	defaultPrefs() = prefs;
}

/**
 * Sets the sort order of tag lists created afterwards.
 * @param	nColumn	The sort column (0 name, 1 line, 2 type)
 * @param	order	The sort order
 */
void CtagsList::setDefaultSortOrder(int nColumn, Qt::SortOrder order)
{
	defaultSortColumn() = nColumn;
	defaultSortOrder() = order;
}

/**
 * Sets the icons shown next to tag names.
 * @param	icons	The icons, indexed by TypeIcon
 */
void CtagsList::setTypeIcons(const QList<QIcon>& icons)
{
	typeIcons() = icons;
}

/**
 * Adds a Ctags output entry to the list.
 * This slot is connected to the dataReady() signal of a CtagsTool object.
 * @param	pToken	The first token in the entry
 */
void CtagsList::slotDataReady(FrontendToken* pToken)
{
	QString sName, sType, sLine;
	CtagsListItem* pItem;
	TypeIcon icon;

	// Get the name of the symbol
	sName = pToken->getData();
	pToken = pToken->getNext();

	// Get the line number
	sLine = pToken->getData();
	pToken = pToken->getNext();

	// Get the type of the symbol
	sType = pToken->getData();

	// Set the appropriate pixmap
	switch (sType.isEmpty() ? '\0' : sType[0].toLatin1()) {
	case 'f':
		sType = i18n("Function");
		icon = Function;
		break;

	case 'v':
		sType = i18n("Variable");
		icon = Variable;
		break;

	case 's':
		sType = i18n("Struct");
		icon = Struct;
		break;

	case 'c':
		sType = i18n("Class");
		icon = Struct;
		break;

	case 'u':
		sType = i18n("Union");
		icon = Struct;
		break;

	case 'n':
		sType = i18n("Namespace");
		icon = Unknown;
		break;

	case 'd':
		sType = i18n("Macro");
		icon = Macro;
		break;

	case 'm':
		sType = i18n("Member");
		icon = Member;
		break;

	case 'g':
		sType = i18n("Enum");
		icon = Enum;
		break;

	case 'e':
		sType = i18n("Enumerator");
		icon = Enumerator;
		break;

	case 't':
		sType = i18n("Typedef");
		icon = Typedef;
		break;

	// "b" from the label regex of DEF_CTAGS_COMMAND, "l" from the one of
	// KScope 1.6 (Exuberant Ctags only)
	case 'b':
	case 'l':
		sType = i18n("Label");
		icon = Label;
		break;

	case 'i':
		sType = i18n("Include");
		icon = Include;
		break;

	default:
		qCDebug(lcCtagsList) << "unknown tag kind" << sType << "of" << sName;
		sType = i18n("Unknown");
		icon = Unknown;
	}

	// Add a new item to the list
	pItem = new CtagsListItem(QStringList() << sName << sLine << sType,
		sLine.toUInt());
	pItem->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
	pItem->setIcon(0, typeIcons().value(icon));
	m_pList->addTopLevelItem(pItem);
	m_nItems++;

	// Resize the line array, if required
	if ((uint)m_arrLines.size() < m_nItems)
		m_arrLines.resize(m_nItems);

	// Add the new item to the line array
	m_arrLines[m_nItems - 1] = pItem;
}

/**
 * Handles the "resize" event, which occurs when the size of the widget
 * changes.
 * @param	pEvent	The event data
 */
void CtagsList::resizeEvent(QResizeEvent* pEvent)
{
	SearchList::resizeEvent(pEvent);
	emit resized();
}

/**
 * Emits the lineRequested() signal when a list item is selected.
 * This function is called if either an item is double-clicked, or an item is
 * highlighted and the ENTER key is pressed.
 * @param	pItem	The selected list item
 */
void CtagsList::processItemSelected(QTreeWidgetItem* pItem)
{
	QString sLine;

	sLine = pItem->text(1);
	emit lineRequested(sLine.toUInt());
}

/**
 * Constructs a tool-tip for the given item.
 * @param	pItem	The item for which a tip is required
 * @param	sTip	The constructed tip string (on return)
 * @return	Always true
 */
bool CtagsList::getTip(QTreeWidgetItem* pItem, QString& sTip)
{
	sTip = QString("Type: <b>%1</b><br>Name: <b>%2</b><br>Line: <b>%3</b>").
		arg(pItem->text(2), pItem->text(0), pItem->text(1));
	return true;
}

/**
 * Sets the list's colours and font, according the user's preferences.
 */
void CtagsList::applyPrefs()
{
	applyListPrefs(m_pList, defaultPrefs());
}

/**
 * Selects the symbol that dominates the given line in the source file.
 * @param	nLine	The requested line
 */
void CtagsList::gotoLine(uint nLine)
{
	CtagsListItem* pItem;
	int nFrom, nTo, nItem, nDiff;

	// Wait until Ctags finishes
	if (!m_bReady) {
		qCDebug(lcCtagsList) << "goto line" << nLine << "pending";
		m_nPendLine = nLine;
		return;
	}

	// Do nothing if no tags are available
	if (m_nItems == 0)
		return;

	// Calculate the difference from the current line
	nDiff = (int)(nLine - m_nCurLine);
	m_nCurLine = nLine;

	// In most cases, all the user does is move to the next or prevuious lines
	// Handle these simple cases first
	if (nDiff == 1) {
		if ((m_nCurItem < m_nItems - 1) &&
			(m_arrLines[m_nCurItem + 1]->getLine() == nLine)) {
			m_nCurItem++;
		}
		else {
			return; // New line corresponds to the same tag
		}
	}
	else if (nDiff == -1) {
		if ((m_nCurItem > 0) &&
			(m_arrLines[m_nCurItem]->getLine() > nLine)) {
			m_nCurItem--;
		}
		else {
			return; // New line corresponds to the same tag
		}
	}
	else {
		// Initialise binary search
		nFrom = 0;
		nTo = m_nItems - 1;
		m_nCurItem = 0; // use the first item if nothing else works

		// Perform a binary search
		// This algorithm finds the greatest line that is smaller or equal to
		// the requested line
		do {
			nItem = (nFrom + nTo) / 2;
			pItem = m_arrLines[nItem];

			if (pItem->getLine() == nLine) {
				m_nCurItem = nItem;
				break;
			}
			else if (nLine > pItem->getLine()) {
				m_nCurItem = nItem;
				nFrom = nItem + 1;
			}
			else {
				nTo = nItem - 1;
			}
		} while (nFrom <= nTo);
	}

	// Mark the selected item
	pItem = m_arrLines[m_nCurItem];
	qCDebug(lcCtagsList) << "goto line" << nLine << "tag row"
		<< m_pList->indexOfTopLevelItem(pItem);
	m_pList->setCurrentItem(pItem);
	m_pList->scrollToItem(pItem);

	m_nPendLine = 0;
}

/**
 * Deletes all items in the list.
 */
void CtagsList::clear()
{
	m_pList->clear();
	m_nItems = 0;
	m_nCurItem = 0;
	m_nCurLine = 0;
	m_nPendLine = 0;
	m_bReady = false;
}

/**
 * Indicates Ctags has finished processing the current file.
 * If a goto operation has been scheduled, it is processed.
 * @param	nRecords	The number of records generated by Ctags
 */
void CtagsList::slotCtagsFinished(uint nRecords)
{
	qCDebug(lcCtagsList) << "tags loaded:" << nRecords;
	if (nRecords) {
		m_bReady = true;
		if (m_nPendLine)
			gotoLine(m_nPendLine);
	}
}

/**
 * Remembers a new sort order chosen by the user.
 * Lists created afterwards use it, and the sortOrderChanged() signal lets
 * the owner store it in the configuration.
 * This slot is connected to the sortIndicatorChanged() signal of the tag
 * list's header.
 * @param	nSection	The new sort column
 * @param	order		The new sort order
 */
void CtagsList::slotSortChanged(int nSection, Qt::SortOrder order)
{
	qCDebug(lcCtagsList) << "sort order changed: column" << nSection
		<< (order == Qt::AscendingOrder ? "ascending" : "descending");
	setDefaultSortOrder(nSection, order);
	emit sortOrderChanged(nSection, order);
}
