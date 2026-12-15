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

#ifndef WELCOMEDLG_H
#define WELCOMEDLG_H

#include <QDialog>
#include <QUrl>
#include "ui_welcomelayout.h"

/**
 * The welcome message shown the first time KScope runs (and from the Help menu).
 * A thin dialog over the WelcomeLayout form: in 1.6.2 the form class itself was
 * the dialog, which the Qt 6 Ui:: classes are not.
 * @author Mikhail Terekhov
 */
class WelcomeDlg : public QDialog, public Ui::WelcomeLayout
{
	Q_OBJECT

public:
	explicit WelcomeDlg(QWidget* pParent = nullptr);

	static QString handbookPage(const QUrl& url);

signals:
	/**
	 * Emitted when a link to the handbook is clicked.
	 * @param	sPage	The page to show, relative to the handbook's directory,
	 *					with an optional "#section"
	 */
	void handbookRequested(const QString& sPage);

private slots:
	void slotLinkClicked(const QUrl& url);
};

#endif
