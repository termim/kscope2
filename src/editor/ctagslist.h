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

#ifndef CTAGSLIST_H
#define CTAGSLIST_H

#include <QIcon>
#include <QList>
#include <QLoggingCategory>
#include "app/listprefs.h"
#include "app/searchlist.h"
#include "frontends/frontend.h"

class CtagsListItem;

Q_DECLARE_LOGGING_CATEGORY(lcCtagsList)

/**
 * Displays a list of tags for a source file.
 * The list is embedded inside an editor page. Whenever a new document is
 * opened in that editor, or the current document is changed and saved, the
 * source file is re-scanned for tags, and the results are displayed in this
 * list.
 * Colours, font, the initial sort order and the type icons are set by KScope
 * through the static setters.
 * @author Elad Lahav
 */
class CtagsList : public SearchList
{
   Q_OBJECT

public:
	/**
	 * Indices into the type icon list (see setTypeIcons()), in the order of
	 * KScopePixmaps::SymFunc..SymUnknown.
	 */
	enum TypeIcon { Function, Variable, Struct, Macro, Member, Enum,
		Enumerator, Typedef, Label, Include, Unknown };

	explicit CtagsList(QWidget* pParent = nullptr);
	~CtagsList();

	static void setDefaultPrefs(const ListPrefs& prefs);
	static void setDefaultSortOrder(int nColumn, Qt::SortOrder order);
	static void setTypeIcons(const QList<QIcon>& icons);

	void applyPrefs();
	void gotoLine(uint);
	void clear();

	bool getTip(QTreeWidgetItem*, QString&) override;

public slots:
	void slotDataReady(FrontendToken*);
	void slotCtagsFinished(uint);

signals:
	/**
	 * Emitted when the size of the list is changed (usually as the result
	 * of moving the separator between the list and the editor.)
	 */
	void resized();

	/**
	 * Emitted when the user selects a tag item from the list.
	 * @param	nLine	The line number associated with the selected tag
	 */
	void lineRequested(uint nLine);

	/**
	 * Emitted when the user changes the sort order of the list.
	 * @param	nColumn	The sort column (0 name, 1 line, 2 type)
	 * @param	order	The sort order
	 */
	void sortOrderChanged(int nColumn, Qt::SortOrder order);

protected:
	void resizeEvent(QResizeEvent*) override;
	void processItemSelected(QTreeWidgetItem*) override;

private:
	/** An array of pointers to the tag list items, sorted by the line
		number. */
	QList<CtagsListItem*> m_arrLines;

	/** The number of items in the tag list. */
	uint m_nItems;

	/** The last item selected by gotoLine(). */
	uint m_nCurItem;

	/** This value is set to 'false' while the Ctags process is running. */
	bool m_bReady;

	/** The current line number. */
	uint m_nCurLine;

	/** Stores the requested line number during Ctags operation. */
	uint m_nPendLine;

	static ListPrefs& defaultPrefs();
	static int& defaultSortColumn();
	static Qt::SortOrder& defaultSortOrder();
	static QList<QIcon>& typeIcons();

private slots:
	void slotSortChanged(int, Qt::SortOrder);
};

#endif
