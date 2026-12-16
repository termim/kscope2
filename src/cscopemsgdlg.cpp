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

#include <QLoggingCategory>
#include "cscopemsgdlg.h"

Q_LOGGING_CATEGORY(lcCscopeMsg, "kscope.query.cscopemsg", QtInfoMsg)

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
CscopeMsgDlg::CscopeMsgDlg(QWidget* pParent) : QDialog(pParent)
{
	setupUi(this);

	// Hide the dialog when the "Hide" button is clicked
	connect(m_pHideButton, &QPushButton::clicked, this, &QWidget::hide);
	
	// Clear all messages when the "Clear" button is clicked
	connect(m_pClearButton, &QPushButton::clicked, m_pMsgText,
		&QPlainTextEdit::clear);

	// The application removes and adds the files
	connect(m_pRemoveButton, &QPushButton::clicked, this,
		&CscopeMsgDlg::removeMissingRequested);
	connect(m_pAddButton, &QPushButton::clicked, this,
		&CscopeMsgDlg::addNewRequested);
	setFileActions(false, false);
}

/**
 * Class destructor.
 */
CscopeMsgDlg::~CscopeMsgDlg()
{
}

/**
 * Appends a given message to the text box.
 * After a new messsage is added, the dialog becomes visible.
 * @param	sText	The text of the message to add
 */
void CscopeMsgDlg::addText(const QString& sText)
{
	qCDebug(lcCscopeMsg) << "message" << sText.size() << "chars";
	m_pMsgText->appendPlainText(sText);
	show();
}

/**
 * Shows or hides the buttons for the files of the project.
 * Does not show the dialogue itself.
 * @param	bMissing	true to show the button that removes missing files
 * @param	bNew		true to show the button that adds new files
 */
void CscopeMsgDlg::setFileActions(bool bMissing, bool bNew)
{
	qCDebug(lcCscopeMsg) << "file actions: missing" << bMissing << "new" << bNew;
	m_pRemoveButton->setVisible(bMissing);
	m_pAddButton->setVisible(bNew);
}
