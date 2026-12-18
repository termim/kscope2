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

#ifndef PROJECTFILESDLG_H
#define PROJECTFILESDLG_H

#include <QDialog>
#include "ui_projectfileslayout.h"
#include <QHash>
#include <QMessageBox>
#include "project/project.h"

class DirScanner;
class ScanProgressDlg;

/**
 * A dialog to manipulate the project's files.
 * The dialog allows the user to add source files to the current project, or
 * remove files from it. The main widget of the dialog is a list view, that
 * displays all files currently in the project. When files are added or
 * removed, this list view is updated. The project, however, is only modified
 * if the user closes the dialog using the "OK" button.
 * Since searches through a list view are very slow, the class also maintains
 * a QHash object, that connects file names with their respective list items.
 * This dictionary is used to ensure duplicated items are not added to the
 * list.
 * @author Elad Lahav
 */

class ProjectFilesDlg : public QDialog, public Ui::ProjectFilesLayout,
	public FileListTarget,
	public FileListSource
{
   Q_OBJECT

public: 
	explicit ProjectFilesDlg(Project*, QWidget* pParent = nullptr);
	~ProjectFilesDlg();

	void addItem(const QString&) override;
	bool firstItem(QString&) override;
	bool nextItem(QString&) override;

	void removeFilesIn(const QString& sDir, bool bTree);

private:
	/** The project to manipulate. */
	Project* m_pProj;

	/** Holds all file paths in a quickly searchable format (for duplicate
		entries lookup). */
	QHash<QString, QTreeWidgetItem*> m_dicFiles;
	
	/** A thread object to a-synchronously scan directories for source files
		to add to the project. */
	DirScanner* m_pScanner;

	/** Displays the progress of a directory scan operation. */
	ScanProgressDlg* m_pScanDlg;

	/** The index of the next item returned by nextItem(). */
	int m_nItrIndex;

	/** true while the scanner runs for slotUpdate(), false for other scans. */
	bool m_bUpdating = false;
	
	void removeItem(QTreeWidgetItem*);
	void updateDone();
	bool askFiles(const QString& sText, const QStringList& slFiles,
		QMessageBox::StandardButton defButton);
	
private slots:
	void slotAddFiles();
	void slotAddDir();
	void slotAddTree();
	void slotRemSel();
	void slotRemDir();
	void slotRemTree();
	void slotUpdate();
	void slotFilter();
	void slotShowAll();
	void slotCancelDirScan();
	void slotScanProgress(int nFiles);
	void slotScanDone(int nFiles);
};

#endif
