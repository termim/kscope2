/***************************************************************************
 *
 * Copyright (C) 2005 Elad Lahav (elad_lahav@users.sourceforge.net)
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

#include <QFileInfo>
#include <QLineEdit>
#include <QListWidget>
#include <QLoggingCategory>
#include <QPushButton>
#include "urlrequester.h"
#include "openprojectdlg.h"

Q_LOGGING_CATEGORY(lcOpenProject, "kscope.project.open", QtInfoMsg)

/**
 * Class constructor.
 * @param	slRecent	The recently opened projects, most recent first
 * @param	pParent		The parent widget
 */
OpenProjectDlg::OpenProjectDlg(const QStringList& slRecent, QWidget* pParent) :
	QDialog(pParent)
{
	setupUi(this);

	connect(m_pRemoveButton, &QPushButton::clicked, this,
		&OpenProjectDlg::slotRemoveRecent);
	connect(m_pRecentList, &QListWidget::currentItemChanged, this,
		&OpenProjectDlg::slotSelectRecent);
	connect(m_pRecentList, &QListWidget::itemActivated, this,
		&OpenProjectDlg::slotOpenRecent);
	connect(m_pProjPathRequester, &UrlRequester::urlSelected, this,
		&OpenProjectDlg::slotProjectSelected);

	loadRecent(slRecent);
	m_pProjPathRequester->setFilter("cscope.proj");
}

/**
 * Class destructor.
 */
OpenProjectDlg::~OpenProjectDlg()
{
}

/**
 * @return	The selected project path
 */
QString OpenProjectDlg::getPath() const
{
	return m_pProjPathRequester->url();
}

/**
 * Sets the requester to reflect the selected project's directory, instead of
 * the cscope.proj file.
 * @param	sProjPath	The full path of the selected cscope.proj file
 */
void OpenProjectDlg::slotProjectSelected(const QString& sProjPath)
{
	QFileInfo fi(sProjPath);
	m_pProjPathRequester->setUrl(fi.absolutePath());
}

/**
 * Removes a project from the recent projects list.
 * This slot is connected to the clicked() signal of the "Remove" button.
 */
void OpenProjectDlg::slotRemoveRecent()
{
	QListWidgetItem* pItem;

	// Remove the selected item, if any
	pItem = m_pRecentList->currentItem();
	if (pItem != nullptr) {
		const QString sPath = pItem->text();
		
		delete m_pRecentList->takeItem(m_pRecentList->currentRow());
		qCDebug(lcOpenProject) << "recent project removed:" << sPath;
		emit recentProjectRemoved(sPath);
	}
}

/**
 * Selects a project for opening when an item is highlighted in the recent
 * projects list.
 * This slot is connected to the currentItemChanged() signal of the recent
 * projects list.
 * @param	pItem	The selected project item
 */
void OpenProjectDlg::slotSelectRecent(QListWidgetItem* pItem)
{
	if (pItem != nullptr)
		m_pProjPathRequester->setUrl(pItem->text());
}

/**
 * Selects a project for opening and closes the dialogue when an item in the
 * recent projects list is double-clicked. 
 * This slot is connected to the itemActivated() signal of the recent
 * projects list (double click or Enter).
 * @param	pItem	The selected project item
 */
void OpenProjectDlg::slotOpenRecent(QListWidgetItem* pItem)
{
	if (pItem != nullptr) {
		m_pProjPathRequester->setUrl(pItem->text());
		accept();
	}
}

/**
 * Fills the recent projects list box with the given project paths.
 * @param	slRecent	The recently opened projects
 */
void OpenProjectDlg::loadRecent(const QStringList& slRecent)
{
	// Create a list item for each project in the list
	m_pRecentList->addItems(slRecent);
	qCDebug(lcOpenProject) << "recent projects listed:" << slRecent.size();
}
