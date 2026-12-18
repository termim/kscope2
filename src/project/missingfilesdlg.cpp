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

#include <KLocalizedString>
#include <QLoggingCategory>
#include "project/missingfilesdlg.h"
#include "project/projectbase.h"

Q_LOGGING_CATEGORY(lcMissingFiles, "kscope.project.missingfiles", QtInfoMsg)

/**
 * Class constructor.
 * @param	kind	Where the files come from, which determines the title
 * @param	pParent	The parent widget
 */
MissingFilesDlg::MissingFilesDlg(Kind kind, QWidget* pParent) :
	QDialog(pParent),
	m_kind(kind)
{
	setupUi(this);
	setWindowTitle(kind == ProjectCheck ? i18n("New or Missing Files Found") :
		i18n("Missing Files Found"));
	m_pRemoveButton->hide();
	m_pAddButton->hide();

	// The application removes and adds the files
	connect(m_pRemoveButton, &QPushButton::clicked, this,
		&MissingFilesDlg::removeMissingRequested);
	connect(m_pAddButton, &QPushButton::clicked, this,
		&MissingFilesDlg::addNewRequested);
}

/**
 * Replaces the files. The headings name the source root, and the paths are
 * relative to it.
 * Closes the dialogue if there are no files, but never shows it.
 * @param	sProject	The name of the project
 * @param	sRoot		The source root of the project
 * @param	slMissing	The files of the project that do not exist
 * @param	slNew		The files that are not in the project (ignored for messages
 *						of cscope)
 */
void MissingFilesDlg::setFiles(const QString& sProject, const QString& sRoot,
	const QStringList& slMissing, const QStringList& slNew)
{
	const bool bNew = m_kind == ProjectCheck && !slNew.isEmpty();
	QStringList slText;

	// Lists the files below a heading (those outside the root stay absolute)
	const auto addFiles = [&slText, &sRoot](const QString& sHeading,
		const QStringList& slFiles) {
		QString sText = sHeading;
		for (const QString& sFile : slFiles)
			sText += '\n' + ProjectBase::relativePath(sFile, sRoot);
		slText << sText;
	};

	qCDebug(lcMissingFiles) << (m_kind == ProjectCheck ? "project check:" :
		"cscope run:") << "missing" << slMissing.count() << "new"
		<< slNew.count();

	if (!slMissing.isEmpty()) {
		addFiles(i18np("One file of the project \"%2\" does not exist in %3:",
			"%1 files of the project \"%2\" do not exist in %3:",
			slMissing.count(), sProject, sRoot), slMissing);
	}
	if (bNew) {
		addFiles(i18np("One new source file in %3 is not in the project \"%2\":",
			"%1 new source files in %3 are not in the project \"%2\":",
			slNew.count(), sProject, sRoot), slNew);
	}

	m_pFilesText->setPlainText(slText.join(QLatin1String("\n\n")));
	m_pRemoveButton->setVisible(!slMissing.isEmpty());
	m_pAddButton->setVisible(bNew);

	if (slText.isEmpty() && isVisible())
		reject();
}
