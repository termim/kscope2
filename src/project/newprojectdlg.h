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

#ifndef NEWPROJECTDLG_H
#define NEWPROJECTDLG_H

#include <QDialog>
#include "ui_newprojectlayout.h"
#include "ui_autocompletionlayout.h"
#include "project/projectbase.h"
	
/**
 * A sub-dialogue of the New Project dialogue.
 * Allows the user to configure auto-completion parameters.
 * @author Elad Lahav
 */
class AutoCompletionDlg : public QDialog, public Ui::AutoCompletionLayout
{
	Q_OBJECT
	
public:
	explicit AutoCompletionDlg(QWidget* pParent);
	~AutoCompletionDlg();

public slots:
	int exec() override;

protected slots:
	void accept() override;

private:
	/** The minimum number of characters in a symbol required for automatic
		completion. */
	uint m_nMinChars;
	
	/** The time, in seconds, to wait before automatic completion is
		attempted. */
	uint m_nDelay;
	
	/** The maximal number of results. */
	uint m_nMaxEntries;

	friend class NewProjectDlg;
};

/**
 * A dialog for creating new projects.
 * Prompts the user for the project's name, the directory for Cscope's files,
 * the types of files included in the project and several options.
 * Can also be used to change some of the properties of a project after it
 * has been created.
 * @author Elad Lahav
 */

class NewProjectDlg : public QDialog, public Ui::NewProjectLayout
{
	Q_OBJECT
	
public: 
	explicit NewProjectDlg(bool, QWidget* pParent = nullptr);
	~NewProjectDlg();
	
	void setProperties(const QString&, const QString&, 
		const ProjectBase::Options&);

	QString getName();
	QString getPath();
	void getOptions(ProjectBase::Options&);
	
	/** What to do with an existing project in the chosen directory. */
	enum ExistingAction {
		/** Open it as it is */
		OpenExisting,
		/** Add what is missing in its project file, then open it */
		RepairExisting,
		/** Write a new project file, then open it */
		RecreateExisting
	};
	
	/**
	 * @return	The directory of an existing project that the user wants to use
	 *			instead of creating a new one, or an empty string
	 */
	const QString& getExistingProject() const { return m_sExistingProj; }
	
	/**
	 * @return	What to do with the project in getExistingProject()
	 */
	ExistingAction getExistingAction() const { return m_existingAction; }
	
protected slots:
	void accept() override;
	void slotAddType();
	void slotRemoveType();
	void slotAvailTypesChanged(const QString&);

private:
	/** The file MIME-types associated with the new project. */
	QStringList m_slTypes;
	
	/** The source root set by accept(). It differs from the text in the dialog if
		a new project has a missing directory there. */
	QString m_sSrcRoot;
	
	/** The existing project to open instead of creating a new one. */
	QString m_sExistingProj;
	
	/** What to do with the existing project. */
	ExistingAction m_existingAction = OpenExisting;
	
	QString getSrcRoot() const;
	bool askExisting();
	
	/** A sub-dialogue for configuring symbol auto-completion parameters. */
	AutoCompletionDlg* m_pAutoCompDlg;
	
	/** Whether the dialogue represents a new or existing project. */
	bool m_bNewProj;
};

#endif
