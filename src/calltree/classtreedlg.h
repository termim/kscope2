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

#ifndef CLASSTREEDLG_H
#define CLASSTREEDLG_H

#include "calltree/savedtreedlg.h"
#include "ui_classtreelayout.h"

class QButtonGroup;

Q_DECLARE_LOGGING_CATEGORY(lcClassTree)

/**
 * A window with the hierarchy of a class.
 * It has two views: the classes that inherit from the class, and the ones that the
 * class inherits from. Each level is queried when the user opens it.
 * @author Mikhail Terekhov
 */
class ClassTreeDlg : public SavedTreeDlg, public Ui::ClassTreeLayout
{
	Q_OBJECT

public:
	/** The views; the numbers are the pages of m_pStack. */
	enum View { Children, Parents };

	explicit ClassTreeDlg(QWidget* pParent = nullptr);
	~ClassTreeDlg() override;

	void setRoot(const QString& sClass, bool bCase = true);
	void applyPrefs() override;

protected:
	QString fileFormat() const override;
	bool readContents(const QJsonObject&) override;
	QJsonObject contents() const override;
	void showEvent(QShowEvent*) override;

private:
	/** Makes the view buttons exclusive; their ids are the values of View. */
	QButtonGroup* m_pViewButtons;

	/** true once the first view has been prepared, on the first show. */
	bool m_bShown = false;

	/** true if the case of the root matters. */
	bool m_bCase = true;

	void setRootCase(bool bCase);
	void showTitle();

private slots:
	void slotViewChanged(int);
};

#endif
