/***************************************************************************
 *
 * Copyright (C) 2007 Elad Lahav (elad_lahav@users.sourceforge.net)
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

#include <QLoggingCategory>
#include "editor/bookmarksdlg.h"
#include "query/queryview.h"

Q_LOGGING_CATEGORY(lcBookmarks, "kscope.editor.bookmarks", QtInfoMsg)

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
BookmarksDlg::BookmarksDlg(QWidget* pParent) : QDialog(pParent)
{
	setupUi(this);
	setModal(true);

	// Do not show the "Function" column
	m_pView->setColumnHidden(0, true);

	// Handle requests for source locations
	connect(m_pView, &QueryView::lineRequested, this,
		&BookmarksDlg::slotLineRequested);
}

/**
 * Class destructor.
 */
BookmarksDlg::~BookmarksDlg()
{
}

/**
 * Returns the location of the bookmark the user selected.
 * @param	sPath	Holds the file path of the bookmark, upon return
 * @param	nLine	Holds the line number of the bookmark, upon return
 */
void BookmarksDlg::getBookmark(QString& sPath, uint& nLine)
{
	sPath = m_sPath;
	nLine = m_nLine;
}

/**
 * Stores the selected location and closes the dialogue.
 * This slot is connected to the lineRequested() signal of the bookmark view.
 * @param	sPath	The file path of the selected bookmark
 * @param	nLine	The line number of the selected bookmark
 */
void BookmarksDlg::slotLineRequested(const QString& sPath, uint nLine)
{
	qCDebug(lcBookmarks) << "bookmark selected" << sPath << nLine;
	m_sPath = sPath;
	m_nLine = nLine;
	accept();
}


