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

#include <KLocalizedString>
#include <QLayout>
#include <QLoggingCategory>
#include <QStyle>
#include "app/loaderrordlg.h"
#include "frontends/sessionfile.h"

Q_LOGGING_CATEGORY(lcLoadError, "kscope.app.loaderror", QtInfoMsg)

namespace
{
/** The item data that holds the file name, without an addition. */
const int NAME_ROLE = Qt::UserRole;
}

/**
 * Class constructor.
 * The details are hidden and no file is checked at first.
 * @param	sProjPath	The project directory
 * @param	slFiles		The names of the files that could not be loaded
 * @param	pParent		The parent widget
 */
LoadErrorDlg::LoadErrorDlg(const QString& sProjPath, const QStringList& slFiles,
	QWidget* pParent) :
	QDialog(pParent),
	m_sProjPath(sProjPath)
{
	const int nIconSize = style()->pixelMetric(QStyle::PM_MessageBoxIconSize,
		nullptr, this);

	setupUi(this);
	m_pIconLabel->setPixmap(style()->standardIcon(QStyle::SP_MessageBoxWarning,
		nullptr, this).pixmap(nIconSize));
	m_pDeleteButton->setIcon(QIcon::fromTheme(QStringLiteral("edit-delete")));
	m_pTextLabel->setText(i18np("%1 saved query page or call tree could not be "
		"restored. It was saved by an older version of KScope, is damaged, or "
		"cannot be read.",
		"%1 saved query pages or call trees could not be restored. They were "
		"saved by an older version of KScope, are damaged, or cannot be read.",
		slFiles.size()));

	for (const QString& sName : slFiles)
		addFile(sName);

	connect(m_pDetailsButton, &QPushButton::clicked, this, [this]() {
		showDetails(m_pFileList->isHidden());
	});
	connect(m_pDeleteButton, &QPushButton::clicked, this,
		&LoadErrorDlg::deleteSelected);
	connect(m_pFileList, &QListWidget::itemChanged, this,
		&LoadErrorDlg::updateDeleteButton);

	m_pCloseButton->setFocus();
	adjustSize();
}

/**
 * Adds a file to the list, with a checkbox if it can be deleted.
 * @param	sName	The name of the file
 */
void LoadErrorDlg::addFile(const QString& sName)
{
	QListWidgetItem* pItem = new QListWidgetItem(sName, m_pFileList);

	pItem->setData(NAME_ROLE, sName);
	if (SessionFile::deleteState(m_sProjPath, sName) ==
		SessionFile::DeleteState::Allowed) {
		pItem->setCheckState(Qt::Unchecked);
		qCDebug(lcLoadError) << "file can be deleted:" << sName;
		return;
	}

	blockRow(pItem);
}

/**
 * Removes the checkbox of a file that cannot be deleted and shows the reason.
 * @param	pItem	The row of the file
 * @param	sError	The error of the system, empty to show what forbids deleting
 *					the file
 */
void LoadErrorDlg::blockRow(QListWidgetItem* pItem, const QString& sError)
{
	const QString sName = pItem->data(NAME_ROLE).toString();

	pItem->setFlags(pItem->flags() & ~Qt::ItemIsUserCheckable);
	pItem->setData(Qt::CheckStateRole, QVariant());

	if (!sError.isEmpty())
		pItem->setText(i18nc("file name (error)", "%1 (%2)", sName, sError));
	else if (SessionFile::deleteState(m_sProjPath, sName) ==
		SessionFile::DeleteState::InUse)
		pItem->setText(i18n("%1 (used by the project)", sName));
	else
		pItem->setText(i18n("%1 (permissions problem)", sName));

	qCDebug(lcLoadError) << "file cannot be deleted:" << pItem->text();
}

/**
 * Shows or hides the list of files and the button that deletes them. The
 * dialogue gets the size that fits.
 * @param	bShow	true to show the details, false to hide them
 */
void LoadErrorDlg::showDetails(bool bShow)
{
	m_pFileList->setVisible(bShow);
	m_pDeleteButton->setVisible(bShow);
	m_pDetailsButton->setText(bShow ? i18n("Hide Details...") :
		i18n("Show Details..."));

	// The row of the buttons would keep its old height until the next event
	layout()->activate();
	adjustSize();
	qCDebug(lcLoadError) << "details shown:" << bShow << "size" << size();
}

/**
 * Deletes the checked files and removes them from the list. A file that cannot
 * be deleted stays there with the reason.
 */
void LoadErrorDlg::deleteSelected()
{
	int nDeleted = 0, nFailed = 0;

	for (int i = m_pFileList->count() - 1; i >= 0; i--) {
		QListWidgetItem* pItem = m_pFileList->item(i);
		QString sError;

		if (pItem->checkState() != Qt::Checked)
			continue;

		if (SessionFile::remove(m_sProjPath, pItem->data(NAME_ROLE).toString(),
			&sError)) {
			delete m_pFileList->takeItem(i);
			nDeleted++;
		}
		else {
			blockRow(pItem, sError);
			nFailed++;
		}
	}

	qCDebug(lcLoadError) << "files deleted:" << nDeleted << "failed:" << nFailed;

	// The list does not tell about removed rows
	updateDeleteButton();
}

/**
 * Enables the button that deletes files if some are checked.
 */
void LoadErrorDlg::updateDeleteButton()
{
	bool bChecked = false;

	for (int i = 0; i < m_pFileList->count() && !bChecked; i++)
		bChecked = m_pFileList->item(i)->checkState() == Qt::Checked;

	m_pDeleteButton->setEnabled(bChecked);
}
