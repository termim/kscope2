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

#include <QDesktopServices>
#include <QHash>
#include <QLoggingCategory>
#include <QPalette>
#include "welcomedlg.h"

Q_LOGGING_CATEGORY(lcWelcome, "kscope.app.welcome", QtInfoMsg)

/**
 * Class constructor.
 * Builds the dialog from the form and gives the message browser the white
 * background of 1.6.2 (the Qt 3 form set it with paletteBackgroundColor); the
 * text is forced black so the message stays readable under dark themes.
 * @param	pParent	The parent widget
 */
WelcomeDlg::WelcomeDlg(QWidget* pParent) : QDialog(pParent)
{
	setupUi(this);

	QPalette pal = m_pBrowser->palette();
	pal.setColor(QPalette::Base, Qt::white);
	pal.setColor(QPalette::Text, Qt::black);
	m_pBrowser->setPalette(pal);

	// The browser cannot load the links itself: it would replace the message
	// with an empty page
	m_pBrowser->setOpenLinks(false);
	connect(m_pBrowser, &QTextBrowser::anchorClicked, this,
		&WelcomeDlg::slotLinkClicked);

	qCDebug(lcWelcome) << "welcome dialog created";
}

/**
 * Finds the page of the Markdown handbook for a link to the KDE 3 handbook.
 * The message (and its translations) still has the help:/kscope addresses of
 * 1.6.2.
 * @param	url	The address of the link
 * @return	The page, with an optional "#section"; the contents page if the
 *			address is not known
 */
QString WelcomeDlg::handbookPage(const QUrl& url)
{
	static const QHash<QString, QString> s_hashPages = {
		{QStringLiteral("configuration.html#config-progs"),
			QStringLiteral("config_dlg.md#the-programmes-page")},
		{QStringLiteral("projects.html#project-create"),
			QStringLiteral("projects.md#creating-a-new-project")},
		{QStringLiteral("projects.html#project-files"),
			QStringLiteral("projects.md#adding-and-removing-project-files")},
		{QStringLiteral("queries.html"), QStringLiteral("query_system.md")},
		{QStringLiteral("editing.html"), QStringLiteral("editing.md")}};

	return s_hashPages.value(url.toString().section(QLatin1Char('/'), 2),
		QStringLiteral("index.md"));
}

/**
 * Follows a link of the message: help:/ links ask for a handbook page, others
 * are opened by the desktop.
 * @param	url	The address of the link
 */
void WelcomeDlg::slotLinkClicked(const QUrl& url)
{
	qCDebug(lcWelcome) << "link clicked" << url;

	if (url.scheme() == QLatin1String("help")) {
		emit handbookRequested(handbookPage(url));
		return;
	}

	if (!QDesktopServices::openUrl(url))
		qCWarning(lcWelcome) << "cannot open" << url;
}
