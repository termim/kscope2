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

#ifndef PREFERENCESDLG_H
#define PREFERENCESDLG_H

#include <QDialog>
#include <QLoggingCategory>
#include "frontends/basetool.h"

class QDialogButtonBox;
class QListWidget;
class QStackedWidget;
class PrefFrontend;
class PrefColor;
class PrefFont;
class PrefOpt;

Q_DECLARE_LOGGING_CATEGORY(lcPrefs)

/**
 * The main configuration dialog for KScope.
 * This dialog displays a set of configuration pages, each dedicated to a
 * different subject (frontend programme paths, colours, etc.): a list of
 * pages on the left, the selected page on the right, and the Defaults, OK,
 * Apply and Cancel buttons below.
 * The pages write to Config(); the dialogue never stores the configuration
 * file (KScope does so on exit).
 * @author Elad Lahav
 */
class PreferencesDlg : public QDialog
{
	Q_OBJECT

public:
	/** Available pages. */
	enum Page { Frontend = 0, Colors, Fonts, Options };

	explicit PreferencesDlg(Page nPage = Frontend, QWidget* pParent = nullptr);
	~PreferencesDlg() override;

	Page currentPage() const;
	void showToolFailures(const QList<BaseTool::Result>& listResults);
	const QList<BaseTool::Result>& toolResults() const;

signals:
	/**
	 * Emitted when the global configuration changes as a result of using
	 * this dialogue. toolResults() holds the check of the programmes that
	 * preceded it.
	 */
	void applyPref();

public slots:
	void accept() override;

protected slots:
	void slotApply();
	void slotDefault();
	
private:
	/** The list of page names and icons. */
	QListWidget* m_pPageList;
	
	/** Holds the pages, one shown at a time. */
	QStackedWidget* m_pPages;
	
	/** The Defaults, OK, Apply and Cancel buttons. */
	QDialogButtonBox* m_pButtons;
	
	/** The front-end programmes page. */
	PrefFrontend* m_pPrefFrontend;
	
	/** The colours preference page. */
	PrefColor* m_pPrefColor;
	
	/** The fonts preference page. */
	PrefFont* m_pPrefFont;
	
	/** The additional options page. */
	PrefOpt* m_pPrefOpt;
	
	void addPage(QWidget* pPage, const QString& sName, const QString& sHeader,
		const QString& sIcon);
	void loadConfig();
	bool updateConfig();
	bool verifyPaths();

private slots:
	void slotModified();
};

#endif
