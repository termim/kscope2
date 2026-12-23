/***************************************************************************
 *
 * Copyright (C) 2006 Elad Lahav (elad_lahav@users.sourceforge.net)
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

#ifndef MAKEDLG_H
#define MAKEDLG_H

#include <QIcon>
#include <QPoint>
#include <QWidget>
#include "ui_makelayout.h"

class MakeFrontend;
class FrontendToken;

/**
 * A window that displays the output of make-like commands.
 * The window contains a text browser showing errors as links to source
 * locations.
 * The make process is determined by a user-specified command, and is run in
 * a user-specified directory. Controls are provided for modifying these values.
 * The list of errors can be filtered, and the output has a find bar. Both have a button
 * and a menu on their tabs.
 * @author Elad Lahav
 */
class MakeDlg : public QWidget, public Ui::MakeLayout
{
	Q_OBJECT
	
public:
	explicit MakeDlg(QWidget* pParent = nullptr);
	virtual ~MakeDlg();
	
	QString getCommand() const;
	void setCommand(const QString&);
	QString getDir() const;
	void setDir(const QString&);
	
	static void setFindIcon(const QIcon& icon);
	
public slots:
	void slotMake();
	
signals:
	void fileRequested(const QString&, uint);
	
protected:
	virtual void closeEvent(QCloseEvent*);
	void changeEvent(QEvent*) override;
	
protected slots:
	void slotStop();
	void slotShowOutput(FrontendToken*);
	void slotFinished(uint);
	void slotBrowserClicked(const QString&);
	void slotAddError(const QString&, const QString&, const QString&);
	
private:
	/** Marks the line with the result in the output (the user state of its
		text block). */
	enum ResultState : int { SuccessState = 1, ErrorState };

	/** Handles the make process. */
	MakeFrontend* m_pMake = nullptr;

	QColor resultColor(int nState) const;
	void recolorOutput();
	void appendOutput(const QString& sHtml);
	void addTabButtons();
	void filterErrors();
	void openFindBar();
	void slotTabMenu(const QPoint& ptLocal);
	void slotFilterOrFind();
};

#endif
