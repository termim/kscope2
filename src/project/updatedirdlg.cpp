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
#include "project/updatedirdlg.h"
#include "project/projectbase.h"

/**
 * Class constructor.
 * Only the group of new files is checked at first: a missing file may be on a disk
 * that is not mounted.
 * @param	sDir		The path of the directory
 * @param	sRoot		The source root, the files are shown relative to it
 * @param	slNew		The files that are not in the project
 * @param	slMissing	The files of the project that do not exist
 * @param	pParent		The parent widget
 */
UpdateDirDlg::UpdateDirDlg(const QString& sDir, const QString& sRoot,
	const QStringList& slNew, const QStringList& slMissing, QWidget* pParent) :
	QDialog(pParent)
{
	setupUi(this);
	m_pDirLabel->setText(i18n("New and missing files in %1:", sDir));

	m_pNewGroup->setTitle(i18np("Add one new file to the project",
		"Add %1 new files to the project", slNew.count()));
	m_pMissingGroup->setTitle(i18np("Remove one missing file from the project",
		"Remove %1 missing files from the project", slMissing.count()));
	initGroup(m_pNewGroup, m_pNewList, slNew, sRoot, true);
	initGroup(m_pMissingGroup, m_pMissingList, slMissing, sRoot, false);

	updateOKButton();
	connect(m_pOKButton, &QPushButton::clicked, this, &QDialog::accept);
}

/**
 * @return	true if the new files should be added to the project, false otherwise
 */
bool UpdateDirDlg::addNew() const
{
	return m_pNewList->count() > 0 && m_pNewGroup->isChecked();
}

/**
 * @return	true if the missing files should be removed from the project, false
 *			otherwise
 */
bool UpdateDirDlg::removeMissing() const
{
	return m_pMissingList->count() > 0 && m_pMissingGroup->isChecked();
}

/**
 * Keeps the lists enabled: when an unchecked group is shown, QGroupBox disables
 * its children again.
 * @param	pEvent	The event
 */
void UpdateDirDlg::showEvent(QShowEvent* pEvent)
{
	QDialog::showEvent(pEvent);
	m_pNewList->setEnabled(true);
	m_pMissingList->setEnabled(true);
}

/**
 * Fills the list of a group. A group without files is hidden.
 * @param	pGroup		The group
 * @param	pList		The list in the group
 * @param	slFiles		The files to show
 * @param	sRoot		The source root
 * @param	bChecked	true to check the group, false otherwise
 */
void UpdateDirDlg::initGroup(QGroupBox* pGroup, QListWidget* pList,
	const QStringList& slFiles, const QString& sRoot, bool bChecked)
{
	for (const QString& sFile : slFiles)
		pList->addItem(ProjectBase::relativePath(sFile, sRoot));

	// An unchecked group disables its children, but the user should be able to
	// scroll the list before deciding
	connect(pGroup, &QGroupBox::toggled, this, [this, pList]() {
		pList->setEnabled(true);
		updateOKButton();
	});
	pGroup->setChecked(bChecked);
	pGroup->setVisible(!slFiles.isEmpty());
}

/**
 * Enables the OK button if there is something to do.
 */
void UpdateDirDlg::updateOKButton()
{
	m_pOKButton->setEnabled(addNew() || removeMissing());
}
