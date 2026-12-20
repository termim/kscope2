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


#include <QDialogButtonBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QLoggingCategory>
#include <QScrollBar>
#include <QTextBrowser>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <KLocalizedString>
#include "app/handbookdlg.h"
#include "frontends/datafiles.h"

Q_LOGGING_CATEGORY(lcHandbook, "kscope.app.handbook", QtInfoMsg)

/**
 * Creates a navigation button for the handbook tool row.
 * @param	sIcon	The icon theme name
 * @param	sText	The button text
 * @param	pParent	The parent widget
 * @return	The new button
 */
static QToolButton* newNavButton(const char* sIcon, const QString& sText,
	QWidget* pParent)
{
	QToolButton* pButton = new QToolButton(pParent);
	pButton->setIcon(QIcon::fromTheme(QLatin1String(sIcon)));
	pButton->setText(sText);
	pButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	return pButton;
}

/**
 * Class constructor.
 * Builds the window (Back, Forward and Contents buttons above the browser, a
 * Close button below it) and shows the given contents page.
 * @param	sIndexPath	The path of the handbook's index.md
 * @param	pParent		The parent widget
 */
HandbookDlg::HandbookDlg(const QString& sIndexPath, QWidget* pParent) :
	QDialog(pParent)
{
	setObjectName(QStringLiteral("HandbookDlg"));
	setWindowTitle(i18n("KScope2 Handbook"));
	setAttribute(Qt::WA_DeleteOnClose);
	resize(800, 600);

	QToolButton* pBack = newNavButton("go-previous", i18n("Back"), this);
	QToolButton* pForward = newNavButton("go-next", i18n("Forward"), this);
	QToolButton* pHome = newNavButton("go-home", i18n("Contents"), this);
	pBack->setEnabled(false);
	pForward->setEnabled(false);

	QHBoxLayout* pNavLayout = new QHBoxLayout;
	pNavLayout->addWidget(pBack);
	pNavLayout->addWidget(pForward);
	pNavLayout->addWidget(pHome);
	pNavLayout->addStretch();

	m_pBrowser = new QTextBrowser(this);
	m_pBrowser->setObjectName(QStringLiteral("HandbookBrowser"));
	m_pBrowser->setOpenExternalLinks(true);

	QDialogButtonBox* pButtons = new QDialogButtonBox(QDialogButtonBox::Close, this);

	QVBoxLayout* pLayout = new QVBoxLayout(this);
	pLayout->addLayout(pNavLayout);
	pLayout->addWidget(m_pBrowser);
	pLayout->addWidget(pButtons);

	connect(pBack, &QToolButton::clicked, m_pBrowser, &QTextBrowser::backward);
	connect(pForward, &QToolButton::clicked, m_pBrowser, &QTextBrowser::forward);
	connect(pHome, &QToolButton::clicked, m_pBrowser, &QTextBrowser::home);
	connect(m_pBrowser, &QTextBrowser::backwardAvailable, pBack,
		&QToolButton::setEnabled);
	connect(m_pBrowser, &QTextBrowser::forwardAvailable, pForward,
		&QToolButton::setEnabled);
	connect(m_pBrowser, &QTextBrowser::sourceChanged, this, [](const QUrl& url) {
		qCDebug(lcHandbook) << "showing" << url;
	});
	connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	m_pBrowser->setSource(QUrl::fromLocalFile(sIndexPath));
}

/**
 * Shows a page of the handbook.
 * @param	sPage	The file name of the page, with an optional "#section"
 */
void HandbookDlg::showPage(const QString& sPage)
{
	// All pages are in one directory
	m_pBrowser->setSource(m_pBrowser->source().resolved(QUrl(sPage)));
}

/**
 * Loads the page again when the palette has changed, for example with another
 * theme: the browser gives the links their colour when it loads a page. The page
 * stays where it was scrolled to.
 * @param	pEvent	The event
 */
void HandbookDlg::changeEvent(QEvent* pEvent)
{
	QDialog::changeEvent(pEvent);

	// Also called before the constructor has finished
	if (pEvent->type() != QEvent::PaletteChange || m_pBrowser == nullptr ||
		m_pBrowser->source().isEmpty()) {
		return;
	}

	const int nPos = m_pBrowser->verticalScrollBar()->value();
	m_pBrowser->reload();
	m_pBrowser->verticalScrollBar()->setValue(nPos);
}

/**
 * Finds the handbook.
 * Searches the data directories (see DataFiles::directories()) for
 * doc/kscope2/handbook/index.md.
 * @return	The path of index.md, or an empty string if it is not found
 */
QString HandbookDlg::locateIndex()
{
	QString sPath = DataFiles::locate(
		QStringLiteral("doc/kscope2/handbook/index.md"));

	if (sPath.isEmpty()) {
		qCWarning(lcHandbook) << "handbook not found in"
			<< DataFiles::directories();
	}
	else {
		qCDebug(lcHandbook) << "handbook:" << sPath;
	}

	return sPath;
}
