/***************************************************************************
 *
 * Copyright (C) 2005 Elad Lahav (elad_lahav@users.sourceforge.net)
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

#ifndef PREFFRONTENDDLG_H
#define PREFFRONTENDDLG_H

#include <memory>
#include <QStringList>
#include <QWidget>
#include "frontends/basetool.h"
#include "ui_preffrontendlayout.h"

/**
 * A widget for setting the paths to various programmes to which KScope
 * provides a front-end.
 * Guess and the check on OK verify the programmes (BaseTool::verify()); a tool
 * that fails gets a red cross with a tooltip on its label, and its error in red
 * in the text area.
 * @author Elad Lahav
 */

class PrefFrontend : public QWidget, public Ui::PrefFrontendLayout
{
   Q_OBJECT

public: 
	explicit PrefFrontend(QWidget* pParent = nullptr);
	~PrefFrontend();

	void load();
	void apply();
	bool verifyTools();
	void showResults(const QList<BaseTool::Result>& listResults);

	/**
	 * @return	The outcome of the last verifyTools(), one per tool in the order
	 *			of BaseTool::Kind; empty before it
	 */
	const QList<BaseTool::Result>& results() const { return m_listResults; }
	
signals:
	/**
	 * Emitted whenever the user makes a change to the dialogue's input 
	 * widgets.
	 */
	void modified();
	
private:
	/** The texts of the labels of the three fields, without a mark, in the
		order of BaseTool::Kind. */
	QStringList m_slLabelTexts;

	/** The outcome of the last verifyTools(). */
	QList<BaseTool::Result> m_listResults;

	static std::unique_ptr<BaseTool> newTool(BaseTool::Kind kind);
	QLabel* toolLabel(BaseTool::Kind kind) const;
	UrlRequester* toolField(BaseTool::Kind kind) const;
	void markTool(BaseTool::Kind kind, BaseTool::Status status);
	void clearMark(BaseTool::Kind kind);
	void showFailure(const BaseTool::Result& res);
	void removeFailure(BaseTool::Kind kind);
	void addLine(const QString& sLine, int nFailedKind = -1);

private slots:
	void slotGuessPaths();
};

#endif
