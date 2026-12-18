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

#include <QLoggingCategory>
#include "app/progressdlg.h"

Q_LOGGING_CATEGORY(lcProgressDlg, "kscope.app.progress", QtInfoMsg)

/**
 * Class constructor.
 * The dialogue is window-modal and has no cancel button.
 * @param	sCaption	The dialogue's title
 * @param	sText		The text to display
 * @param	pParent		The parent widget
 */
ProgressDlg::ProgressDlg(const QString& sCaption, const QString& sText,
	QWidget* pParent) :
	QProgressDialog(sText, QString(), 0, 100, pParent)
{
	setWindowTitle(sCaption);
	setWindowModality(Qt::WindowModal);
	setAutoClose(false);
	setAutoReset(false);
}

/**
 * Class destructor.
 */
ProgressDlg::~ProgressDlg()
{
}

/**
 * Sets a new value to the progress bar.
 * If the new value is non-zero, the progress bar shows the percentage.
 * Otherwise, the progress bar shows a busy indicator.
 * Note that this method hides QProgressDialog::setValue(); callers use a
 * ProgressDlg pointer.
 * @param	nValue	The new value to set.
 */
void ProgressDlg::setValue(int nValue)
{
	// A zero value shows the busy indicator
	if (nValue == 0) {
		if (maximum() != 0)
			qCDebug(lcProgressDlg) << "busy";

		setRange(0, 0);
		QProgressDialog::setValue(0);
		return;
	}

	// Do nothing if the value hasn't changed
	if (maximum() != 0 && nValue == value())
		return;

	// Handle first non-zero value
	if (maximum() == 0) {
		qCDebug(lcProgressDlg) << "percentage from" << nValue;
		setRange(0, 100);
	}

	// Set the new value
	QProgressDialog::setValue(nValue);
}

/**
 * Shows the busy indicator.
 */
void ProgressDlg::setIdle()
{
	setValue(0);
}
