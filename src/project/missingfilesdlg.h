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

#ifndef MISSINGFILESDLG_H
#define MISSINGFILESDLG_H

#include <QDialog>
#include <QStringList>
#include "ui_missingfileslayout.h"

/**
 * Shows files of the project that do not exist, and new files that are not in the
 * project. The buttons only emit signals: the application changes the project, and
 * then calls setFiles() with the files that are left.
 */
class MissingFilesDlg : public QDialog, public Ui::MissingFilesLayout
{
	Q_OBJECT

public:
	/**
	 * Where the files come from.
	 */
	enum Kind {
		/** The comparison of the file list with the disk */
		ProjectCheck,
		/** Messages of cscope, which does not look for new files */
		CscopeRun
	};

	explicit MissingFilesDlg(Kind kind, QWidget* pParent = nullptr);

	void setFiles(const QString& sProject, const QString& sRoot,
		const QStringList& slMissing, const QStringList& slNew = QStringList());

signals:
	/** The user wants to remove the missing files from the project. */
	void removeMissingRequested();

	/** The user wants to add the new files to the project. */
	void addNewRequested();

private:
	/** Where the files come from. */
	const Kind m_kind;
};

#endif
