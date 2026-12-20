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


#ifndef HANDBOOKDLG_H
#define HANDBOOKDLG_H

#include <QDialog>
#include <QString>

class QTextBrowser;

/**
 * Shows the KScope handbook (Markdown pages and screenshots) in a browser window.
 * Replaces KF6's help:/kscope, which needs a DocTools handbook. The pages are
 * installed under share/doc/kscope2/handbook and found with locateIndex().
 * @author Mikhail Terekhov
 */
class HandbookDlg : public QDialog
{
	Q_OBJECT

public:
	explicit HandbookDlg(const QString& sIndexPath, QWidget* pParent = nullptr);

	static QString locateIndex();

	void showPage(const QString& sPage);

	/**
	 * @return	The browser that shows the pages
	 */
	QTextBrowser* browser() const { return m_pBrowser; }

protected:
	void changeEvent(QEvent*) override;

private:
	/** Shows the current page and keeps the navigation history. */
	QTextBrowser* m_pBrowser = nullptr;
};

#endif
