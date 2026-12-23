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

#ifndef FINDBAR_H
#define FINDBAR_H

#include <QTimer>
#include <QWidget>
#include "ui_findbarlayout.h"

class QShortcut;
class QTextBrowser;

/**
 * A bar that finds text in the output of make.
 * The current match is the selection of the output. The other matches are highlighted,
 * but only in the visible lines, as the output can be very long. The highlights follow
 * scrolling, new output and the colours of the palette.
 * The bar is hidden until openBar() is called.
 * @author Mikhail Terekhov
 */
class FindBar : public QWidget, public Ui::FindBarLayout
{
	Q_OBJECT

public:
	explicit FindBar(QWidget* pParent = nullptr);

	void setOutput(QTextBrowser* pOutput);
	void openBar();
	void closeBar();

protected:
	bool eventFilter(QObject* pObj, QEvent* pEvent) override;
	void changeEvent(QEvent* pEvent) override;

private:
	/** The searched text browser. */
	QTextBrowser* m_pOutput = nullptr;

	/** Closes the bar with the Escape key, enabled only while the bar is open. */
	QShortcut* m_pEscape = nullptr;

	/** Delays the search and the highlights while the user types. */
	QTimer m_typeTimer;

	/** Joins the changes of the output in one pass of the event loop. */
	QTimer m_updateTimer;

	/** The length of the output at the last search, or 0 if another run of make has
		emptied it since. While "No matches" is shown, this part has no match. */
	int m_nSearched = 0;

	void search();
	void goTo(bool bBackward);
	void find(bool bBackward, bool bFromCurrent = false);
	void showFound(bool bFound);
	void checkNewOutput();
	void highlight();
	void slotTextChanged();
	void slotOutputChanged();
};

#endif
