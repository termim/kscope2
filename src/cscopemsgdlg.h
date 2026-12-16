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

#ifndef CSCOPEMSGDLG_H
#define CSCOPEMSGDLG_H

#include <QDialog>
#include "ui_cscopemsglayout.h"

/**
 * Displays messages sent by Cscope to its standard error stream.
 * Also shows missing and new files of the project: the application adds the
 * text, and shows the buttons to remove or add these files. The buttons only
 * emit signals.
 * @author	Elad Lahav
 */
class CscopeMsgDlg : public QDialog, public Ui::CscopeMsgLayout
{
	Q_OBJECT

public:
	explicit CscopeMsgDlg(QWidget* pParent = nullptr);
	~CscopeMsgDlg();
	
	void addText(const QString&);
	void setFileActions(bool bMissing, bool bNew);

signals:
	/** The user wants to remove the missing files from the project. */
	void removeMissingRequested();

	/** The user wants to add the new files to the project. */
	void addNewRequested();
};

#endif

