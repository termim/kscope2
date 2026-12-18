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

#include <QLineEdit>
#include <QPushButton>
#include "app/imageviewerdlg.h"

/**
 * Class constructor.
 * @param	sProgram	The program to show at first, empty for none
 * @param	pParent		The parent widget
 */
ImageViewerDlg::ImageViewerDlg(const QString& sProgram, QWidget* pParent) :
	QDialog(pParent)
{
	setupUi(this);
	connect(m_pOKButton, &QPushButton::clicked, this, &QDialog::accept);

	// A program is needed
	connect(m_pProgramURL, &UrlRequester::textChanged, this, [this]() {
		m_pOKButton->setEnabled(!getProgram().isEmpty());
	});
	m_pProgramURL->setUrl(sProgram);
	m_pOKButton->setEnabled(!getProgram().isEmpty());
	m_pProgramURL->setFocus();
}

/**
 * @return	The path or name of the program, without spaces around it and with the
 *			home directory expanded
 */
QString ImageViewerDlg::getProgram() const
{
	return UrlRequester::expandPath(m_pProgramURL->lineEdit()->text().trimmed());
}
