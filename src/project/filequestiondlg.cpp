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
#include <QStyle>
#include "project/filequestiondlg.h"

/**
 * Class constructor.
 * The files are hidden at first.
 * @param	sText		The question
 * @param	slFiles		The files, one per line
 * @param	bDefaultYes	true if Enter answers Yes, false if it answers No
 * @param	pParent		The parent widget
 */
FileQuestionDlg::FileQuestionDlg(const QString& sText, const QStringList& slFiles,
	bool bDefaultYes, QWidget* pParent) :
	QDialog(pParent)
{
	const int nIconSize = style()->pixelMetric(QStyle::PM_MessageBoxIconSize,
		nullptr, this);

	setupUi(this);
	setSizeGripEnabled(true);
	m_pIconLabel->setPixmap(style()->standardIcon(
		QStyle::SP_MessageBoxQuestion, nullptr, this).pixmap(nIconSize));
	m_pTextLabel->setText(sText);
	m_pFilesText->setPlainText(slFiles.join('\n'));

	QPushButton* pDefault = bDefaultYes ? m_pYesButton : m_pNoButton;
	pDefault->setDefault(true);
	pDefault->setFocus();

	connect(m_pDetailsButton, &QPushButton::clicked, this, [this]() {
		showDetails(m_pFilesText->isHidden());
	});
	adjustSize();
}

/**
 * Shows or hides the files. The dialogue gets the size that fits; the user can
 * make it larger afterwards.
 * @param	bShow	true to show the files, false to hide them
 */
void FileQuestionDlg::showDetails(bool bShow)
{
	m_pFilesText->setVisible(bShow);
	m_pDetailsButton->setText(bShow ? i18n("Hide Details...") :
		i18n("Show Details..."));
	adjustSize();
}
