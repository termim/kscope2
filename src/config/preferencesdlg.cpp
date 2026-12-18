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

#include <QBoxLayout>
#include <QDialogButtonBox>
#include <QFont>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <KLocalizedString>
#include "config/preferencesdlg.h"
#include "app/urlrequester.h"
#include "config/kscopeconfig.h"
#include "config/prefcolor.h"
#include "config/preffont.h"
#include "config/preffrontend.h"
#include "config/prefopt.h"

Q_LOGGING_CATEGORY(lcPrefs, "kscope.config.prefs", QtInfoMsg)

/**
 * Class constructor.
 * @param	nPage	The initial page to show
 * @param	pParent	The parent widget
 */
PreferencesDlg::PreferencesDlg(Page nPage, QWidget* pParent) :
	QDialog(pParent)
{
	QVBoxLayout* pLayout;
	QHBoxLayout* pPagesLayout;
	QPushButton* pApply;
	
	setWindowTitle(i18n("Preferences"));
	setModal(true);
	
	// The page list on the left, the pages on the right, the buttons below
	m_pPageList = new QListWidget(this);
	m_pPageList->setViewMode(QListView::ListMode);
	m_pPageList->setIconSize(QSize(32, 32));
	m_pPages = new QStackedWidget(this);
	m_pButtons = new QDialogButtonBox(QDialogButtonBox::RestoreDefaults |
		QDialogButtonBox::Ok | QDialogButtonBox::Apply |
		QDialogButtonBox::Cancel, this);
	
	pPagesLayout = new QHBoxLayout();
	pPagesLayout->addWidget(m_pPageList);
	pPagesLayout->addWidget(m_pPages, 1);
	pLayout = new QVBoxLayout(this);
	pLayout->addLayout(pPagesLayout, 1);
	pLayout->addWidget(m_pButtons);
	
	// Create the pages, in the order of the Page enumeration
	m_pPrefFrontend = new PrefFrontend();
	addPage(m_pPrefFrontend, i18n("Programmes"),
		i18n("Paths to back-end programmes"), QStringLiteral("system-run"));
	m_pPrefColor = new PrefColor();
	addPage(m_pPrefColor, i18n("Colours"), i18n("Window colours"),
		QStringLiteral("preferences-desktop-color"));
	m_pPrefFont = new PrefFont();
	addPage(m_pPrefFont, i18n("Fonts"), i18n("Window fonts"),
		QStringLiteral("preferences-desktop-font"));
	m_pPrefOpt = new PrefOpt();
	addPage(m_pPrefOpt, i18n("Options"), i18n("Misc. Options"),
		QStringLiteral("configure"));
	
	// The list is as wide as its longest entry
	m_pPageList->setFixedWidth(m_pPageList->sizeHintForColumn(0) +
		2 * m_pPageList->frameWidth() + 8);
	connect(m_pPageList, &QListWidget::currentRowChanged, m_pPages,
		&QStackedWidget::setCurrentIndex);
	
	// Buttons; "Apply" is enabled when a parameter changes its value
	connect(m_pButtons, &QDialogButtonBox::accepted, this,
		&PreferencesDlg::accept);
	connect(m_pButtons, &QDialogButtonBox::rejected, this,
		&PreferencesDlg::reject);
	pApply = m_pButtons->button(QDialogButtonBox::Apply);
	connect(pApply, &QPushButton::clicked, this, &PreferencesDlg::slotApply);
	connect(m_pButtons->button(QDialogButtonBox::RestoreDefaults),
		&QPushButton::clicked, this, &PreferencesDlg::slotDefault);
	m_pButtons->button(QDialogButtonBox::Ok)->setDefault(true);
	pApply->setEnabled(false);
	
	connect(m_pPrefFrontend, &PrefFrontend::modified, this,
		&PreferencesDlg::slotModified);
	connect(m_pPrefColor, &PrefColor::modified, this,
		&PreferencesDlg::slotModified);
	connect(m_pPrefFont, &PrefFont::modified, this,
		&PreferencesDlg::slotModified);
	connect(m_pPrefOpt, &PrefOpt::modified, this,
		&PreferencesDlg::slotModified);
	
	// Set the active page
	if (nPage < Frontend || nPage > Options) {
		qCWarning(lcPrefs) << "invalid preferences page" << int(nPage)
			<< "showing the programmes page";
		nPage = Frontend;
	}
	m_pPageList->setCurrentRow(nPage);
	qCDebug(lcPrefs) << "preferences dialogue opened on page" << int(nPage);
}

/**
 * Class destructor.
 */
PreferencesDlg::~PreferencesDlg()
{
}

/**
 * @return	The page currently shown
 */
PreferencesDlg::Page PreferencesDlg::currentPage() const
{
	return Page(m_pPages->currentIndex());
}

/**
 * Adds a page: an entry in the page list, and the page with a bold header
 * above it in the page stack.
 * @param	pPage	The page widget (reparented to the dialogue)
 * @param	sName	The name in the page list
 * @param	sHeader	The title shown above the page
 * @param	sIcon	A freedesktop icon name; an icon missing from the theme
 *					leaves the entry without an icon
 */
void PreferencesDlg::addPage(QWidget* pPage, const QString& sName,
	const QString& sHeader, const QString& sIcon)
{
	QWidget* pFrame;
	QVBoxLayout* pLayout;
	QLabel* pHeader;
	QFont font;
	
	pFrame = new QWidget(m_pPages);
	pHeader = new QLabel(sHeader, pFrame);
	font = pHeader->font();
	font.setBold(true);
	pHeader->setFont(font);
	
	pLayout = new QVBoxLayout(pFrame);
	pLayout->setContentsMargins(0, 0, 0, 0);
	pLayout->addWidget(pHeader);
	pLayout->addWidget(pPage, 1);
	
	m_pPages->addWidget(pFrame);
	new QListWidgetItem(QIcon::fromTheme(sIcon), sName, m_pPageList);
}

/**
 * Updates the dialog's widgets with the current configuration parameters.
 */
void PreferencesDlg::loadConfig()
{
	m_pPrefFrontend->load();
	m_pPrefColor->load();
	m_pPrefFont->load();
	m_pPrefOpt->load();
}

/**
 * Sets the configured parameters to the global configuration object.
 * This method is called when either the "OK" or the "Apply" button are
 * clicked. Before the new settings are applied, their values are verified.
 * @return	true if the new parameters were applied successfully, false
 *			otherwise
 */
bool PreferencesDlg::updateConfig()
{
	// Verify configured paths lead to the executables
	if (!verifyPaths())
		return false;

	// Apply the changes
	m_pPrefFrontend->apply();
	qCDebug(lcPrefs) << "applied the programmes page";
	m_pPrefColor->apply();
	qCDebug(lcPrefs) << "applied the colours page";
	m_pPrefFont->apply();
	qCDebug(lcPrefs) << "applied the fonts page";
	m_pPrefOpt->apply();
	qCDebug(lcPrefs) << "applied the options page";
	
	emit applyPref();
	qCDebug(lcPrefs) << "preferences applied";
	return true;
}

/**
 * Checks the programmes of Cscope, Ctags and Dot, with the paths as they are
 * typed; an empty field is looked up in PATH (see PrefFrontend::verifyTools()).
 * @return	true if all three pass, false otherwise (the programmes page is shown
 *			with the failed tools marked)
 */
bool PreferencesDlg::verifyPaths()
{
	if (m_pPrefFrontend->verifyTools())
		return true;

	qCDebug(lcPrefs) << "OK/Apply refused: a programme failed its check";
	m_pPageList->setCurrentRow(Frontend);
	return false;
}

/**
 * Shows the programmes page with the tools that failed a check marked, as after
 * a refused OK. The programmes are not checked again: the outcome comes from the
 * check at start-up, of the saved paths, which the fields hold. Called before the
 * dialogue is shown.
 * @param	listResults	The outcome of that check, one per tool
 */
void PreferencesDlg::showToolFailures(const QList<BaseTool::Result>& listResults)
{
	m_pPrefFrontend->showResults(listResults);
	qCDebug(lcPrefs) << "failed tools shown";
	m_pPageList->setCurrentRow(Frontend);
}

/**
 * @return	The outcome of the check of the programmes on the last OK or Apply,
 *			one per tool in the order of BaseTool::Kind (see applyPref())
 */
const QList<BaseTool::Result>& PreferencesDlg::toolResults() const
{
	return m_pPrefFrontend->results();
}

/**
 * Updates the global configuration based on the values given in the 
 * preferences dialogue, and then closes the dialogue.
 * This function is called after the user clicks the dialogue's "OK" button.
 * The dialogue stays open if a path is wrong.
 */
void PreferencesDlg::accept()
{
	if (updateConfig())
		QDialog::accept();
}

/**
 * Updates the global configuration based on the values given in the 
 * preferences dialogue, leaving the dialogue open.
 * This function is called after the user clicks the dialogue's "Apply" 
 * button.
 */
void PreferencesDlg::slotApply()
{
	if (updateConfig())
		m_pButtons->button(QDialogButtonBox::Apply)->setEnabled(false);
}

/**
 * Resets all configuration parameters to their default values, and applies
 * them at once.
 * This slot is called when the user clicks the "Defaults" button.
 */
void PreferencesDlg::slotDefault()
{
	// Prompt the user before applying default values
	if (QMessageBox::question(this, i18n("Preferences"), i18n("This would "
		"reset all your configuration settings! Continue?")) !=
		QMessageBox::Yes)
		return;
	
	// Load the default values
	Config().loadDefault();
	loadConfig();
	qCDebug(lcPrefs) << "defaults restored";

	// Apply the default values
	slotApply();
}

/**
 * Enables the "Apply" button.
 */
void PreferencesDlg::slotModified()
{
	m_pButtons->button(QDialogButtonBox::Apply)->setEnabled(true);
}
