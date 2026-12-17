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

#ifndef UPDATEDIRDLG_H
#define UPDATEDIRDLG_H

#include <QDialog>
#include <QStringList>
#include "ui_updatedirlayout.h"

/**
 * Shows the new and the missing files of a directory, and asks which of the two
 * groups should change the file list of the project.
 */
class UpdateDirDlg : public QDialog, public Ui::UpdateDirLayout
{
	Q_OBJECT

public:
	UpdateDirDlg(const QString& sDir, const QString& sRoot,
		const QStringList& slNew, const QStringList& slMissing,
		QWidget* pParent = nullptr);

	bool addNew() const;
	bool removeMissing() const;

protected:
	void showEvent(QShowEvent* pEvent) override;

private:
	void initGroup(QGroupBox* pGroup, QListWidget* pList,
		const QStringList& slFiles, const QString& sRoot, bool bChecked);
	void updateOKButton();
};

#endif
