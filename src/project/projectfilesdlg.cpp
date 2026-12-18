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

#include <QFileDialog>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTreeWidget>
#include <KLocalizedString>
#include "project/projectfilesdlg.h"
#include "app/listprefs.h"
#include "project/dirscanner.h"
#include "project/filelist.h"
#include "project/filequestiondlg.h"
#include "project/scanprogressdlg.h"

/**
 * Class constructor.
 * @param	pProj	The project whose files are edited
 * @param	pParent	The parent widget
 */
ProjectFilesDlg::ProjectFilesDlg(Project* pProj, QWidget* pParent) :
	QDialog(pParent),
	m_pProj(pProj),
	m_pScanDlg(nullptr),
	m_nItrIndex(0)
{
	setupUi(this);

	// Create the scanner object
	m_pScanner = new DirScanner(this);

	// The scanner emits from its worker thread: queue the notifications to
	// the GUI thread
	connect(m_pScanner, &DirScanner::progress, this,
		&ProjectFilesDlg::slotScanProgress, Qt::QueuedConnection);
	connect(m_pScanner, &DirScanner::scanDone, this,
		&ProjectFilesDlg::slotScanDone, Qt::QueuedConnection);

	// Initialise the list view
	m_pFileList->setColumnCount(1);
	m_pFileList->setHeaderLabels(QStringList() << i18n("File Path"));
	fitColumnsToContents(m_pFileList);
	m_pFileList->setRootIsDecorated(false);
	m_pFileList->setSelectionMode(QAbstractItemView::ExtendedSelection);

	// Sort only when asked to by the user
	if (FileList::autoSortFiles()) {
		m_pFileList->setSortingEnabled(true);
		m_pFileList->sortByColumn(0, Qt::AscendingOrder);
	}
	else {
		enableSortOnHeaderClick(m_pFileList);
	}

	// Add file/directory/tree when the appropriate button is clicked
	connect(m_pAddFilesButton, &QPushButton::clicked, this,
		&ProjectFilesDlg::slotAddFiles);
	connect(m_pAddDirButton, &QPushButton::clicked, this,
		&ProjectFilesDlg::slotAddDir);
	connect(m_pAddTreeButton, &QPushButton::clicked, this,
		&ProjectFilesDlg::slotAddTree);

	// Remove selected files/directory/tree when the appropriate button is
	// clicked
	connect(m_pRemSelButton, &QPushButton::clicked, this,
		&ProjectFilesDlg::slotRemSel);
	connect(m_pRemDirButton, &QPushButton::clicked, this,
		&ProjectFilesDlg::slotRemDir);
	connect(m_pRemTreeButton, &QPushButton::clicked, this,
		&ProjectFilesDlg::slotRemTree);

	// Compare the list with the disk
	connect(m_pUpdateButton, &QPushButton::clicked, this,
		&ProjectFilesDlg::slotUpdate);

	// Hide/show files according to filter
	connect(m_pFilterButton, &QPushButton::clicked, this,
		&ProjectFilesDlg::slotFilter);
	connect(m_pShowAllButton, &QPushButton::clicked, this,
		&ProjectFilesDlg::slotShowAll);

	// Close the dialog when OK/Cancel are clicked
	connect(m_pOKButton, &QPushButton::clicked, this, &QDialog::accept);
	connect(m_pCancelButton, &QPushButton::clicked, this, &QDialog::reject);

	// Fill the list with the project's files
	m_pFileList->setUpdatesEnabled(false);
	m_pProj->loadFileList(this);
	m_pFileList->setUpdatesEnabled(true);
	qCDebug(lcProject) << "project files dialog loaded"
		<< m_pFileList->topLevelItemCount() << "files";
}

/**
 * Class destructor.
 */
ProjectFilesDlg::~ProjectFilesDlg()
{
	// Stops and waits for a running scan before the list is destroyed
	delete m_pScanner;
}

/**
 * Adds a single entry to the file list.
 * Implements the addItem() virtual method of the FileListTarget base
 * class. When a ProjectFilesDlg object is given as a parameter to
 * ProjectManager::fillList(), this method is called for each file included
 * in the project. A new list item is created, containing the file's path,
 * and is added to the list.
 * @param	sFilePath	The full path of a source file
 */
void ProjectFilesDlg::addItem(const QString& sFilePath)
{
	QTreeWidgetItem* pItem;

	pItem = new QTreeWidgetItem(QStringList() << sFilePath);
	m_pFileList->addTopLevelItem(pItem);

	// NOTE: QHash::insert() replaces an entry with the same path. Callers skip existing paths, except when
	// the project's file list itself contains a path twice.
	m_dicFiles.insert(sFilePath, pItem);
}

/**
 * Retrieves the first file path in the list.
 * Imlpements the firstItem() virtual method of the FileListSource base
 * class.
 * @param	sFilePath	Contains the file path, upon successful return
 * @return	bool		true if successful, false if the list is empty
 */
bool ProjectFilesDlg::firstItem(QString& sFilePath)
{
	m_nItrIndex = 0;
	return nextItem(sFilePath);
}

/**
 * Retrieves the next file path in the list, in display order.
 * Imlpements the nextItem() virtual method of the FileListSource base
 * class. The function requires that firstItem() will be called to begin an
 * iteration through the file paths.
 * @param	sFilePath	Contains the file path, upon successful return
 * @return	bool		true if successful, false if no more items are
 *						available
 */
bool ProjectFilesDlg::nextItem(QString& sFilePath)
{
	QTreeWidgetItem* pItem;

	pItem = m_pFileList->topLevelItem(m_nItrIndex);
	if (pItem == nullptr)
		return false;

	sFilePath = pItem->text(0);
	m_nItrIndex++;
	return true;
}

/**
 * Notifies the user on the progress of a directory scan (when adding a new
 * directory).
 * @param	nFiles	The number of files found in the last scanned directory
 */
void ProjectFilesDlg::slotScanProgress(int nFiles)
{
	// Create the scan progress dialog, if required
	if (m_pScanDlg == nullptr) {
		m_pScanDlg = new ScanProgressDlg(this);
		connect(m_pScanDlg, &ScanProgressDlg::cancelled, this,
			&ProjectFilesDlg::slotCancelDirScan);
		m_pScanDlg->show();
	}

	// Set progress indication
	m_pScanDlg->addFiles(nFiles);
}

/**
 * Called when a directory scan ends: allows the user to add the files found
 * to the project (see updateDone() for the end of an update).
 * @param	nFiles	The total number of files found
 */
void ProjectFilesDlg::slotScanDone(int nFiles)
{
	QString sMsg;

	// Destroy the scan progress dialog
	delete m_pScanDlg;
	m_pScanDlg = nullptr;

	// The signal is the last action of the thread: wait for it to exit
	m_pScanner->wait();

	const bool bUpdating = m_bUpdating;
	m_bUpdating = false;

	// Do nothing if the operation was cancelled
	if (m_pScanner->wasCancelled())
		return;

	if (bUpdating) {
		updateDone();
		return;
	}

	// Abort if no files were found
	if (nFiles == 0) {
		qCWarning(lcProject) << "directory scan found no files";
		QMessageBox::warning(this, i18n("Sorry"), i18n("No files were found"));
		return;
	}

	// Prompt the user for the files to add
	sMsg = QString::asprintf(
		qUtf8Printable(i18n("Would you like to add %d files to your project?")),
		nFiles);
	if (QMessageBox::question(this, i18n("Question"), sMsg,
		QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) ==
		QMessageBox::No) {
		return;
	}

	// Add the files to the list
	const QStringList& slFiles = m_pScanner->getFiles();
	QStringList::const_iterator itr;

	for (itr = slFiles.begin(); itr != slFiles.end(); ++itr)
		addItem(*itr);

	qCDebug(lcProject) << "files added from scan:" << slFiles.count();
}

/**
 * Called when the comparison of the list with the disk ends: offers to remove
 * the missing files from the list, and to add the new ones.
 */
void ProjectFilesDlg::updateDone()
{
	// Copies, since the message boxes run an event loop
	const QStringList slMissing = m_pScanner->getMissing();
	const QStringList slNew = m_pScanner->getFiles();
	int i, nRemoved = 0, nAdded = 0;

	qCDebug(lcProject) << "update found missing files:" << slMissing.count()
		<< "new files:" << slNew.count();

	if (slMissing.isEmpty() && slNew.isEmpty()) {
		QMessageBox::information(this, i18n("Information"),
			i18n("The file list is up to date."));
		return;
	}

	if (!slMissing.isEmpty() && askFiles(i18np("%1 file of the project does "
		"not exist any more. Would you like to remove it from the project?",
		"%1 files of the project do not exist any more. Would you like to "
		"remove them from the project?", slMissing.count()), slMissing,
		QMessageBox::No)) {
		// Go through the list, as it may hold a path twice
		const QSet<QString> setMissing(slMissing.begin(), slMissing.end());
		for (i = m_pFileList->topLevelItemCount() - 1; i >= 0; i--) {
			QTreeWidgetItem* pItem = m_pFileList->topLevelItem(i);
			if (setMissing.contains(pItem->text(0))) {
				removeItem(pItem);
				nRemoved++;
			}
		}
	}

	if (!slNew.isEmpty() && askFiles(i18np("One new source file was found. "
		"Would you like to add it to the project?",
		"%1 new source files were found. Would you like to add them to the "
		"project?", slNew.count()), slNew, QMessageBox::Yes)) {
		// The user may have added files during the search
		for (const QString& sPath : slNew) {
			if (!m_dicFiles.contains(sPath)) {
				addItem(sPath);
				nAdded++;
			}
		}
	}

	qCDebug(lcProject) << "update removed" << nRemoved << "added" << nAdded;
}

/**
 * Asks a question about a list of files, which are shown as its details.
 * @param	sText		The question
 * @param	slFiles		The files
 * @param	defButton	The default button, Yes or No
 * @return	true if the user has answered Yes
 */
bool ProjectFilesDlg::askFiles(const QString& sText,
	const QStringList& slFiles, QMessageBox::StandardButton defButton)
{
	// A message box cannot be resized, and a long list could not be read
	FileQuestionDlg dlg(sText, slFiles, defButton == QMessageBox::Yes, this);
	const bool bYes = dlg.exec() == QDialog::Accepted;

	qCDebug(lcProject) << "question about" << slFiles.count() << "files"
		<< "answered:" << (bYes ? "yes" : "no");
	return bYes;
}

/**
 * Removes a single item from the file list.
 * @param	pItem	The item to remove
 */
void ProjectFilesDlg::removeItem(QTreeWidgetItem* pItem)
{
	m_dicFiles.remove(pItem->text(0));
	delete pItem;
}

/**
 * Adds a list of files to the project.
 * Prompts the user for source files, and adds the selected files to the
 * current project.
 */
void ProjectFilesDlg::slotAddFiles()
{
	QStringList slFiles;
	QStringList::const_iterator itr;
	int nAdded;

	// Prompt the user
	slFiles = QFileDialog::getOpenFileNames(this, QString(),
		m_pProj->getSourceRoot(), m_pProj->getFileTypes());

	// Add the selected files, skipping existing entries
	nAdded = 0;
	for (itr = slFiles.begin(); itr != slFiles.end(); ++itr) {
		if (m_dicFiles.value(*itr) == nullptr) {
			addItem(*itr);
			nAdded++;
		}
	}

	qCDebug(lcProject) << "files added:" << nAdded << "duplicates skipped:"
		<< (slFiles.count() - nAdded);
}

/**
 * Adds all source files in a given directory to the project.
 * Prompts the user for a directory, and adds all files matching the
 * project's pattern to the current project.
 * Note that only source files in the selected directory are added, i.e., the
 * search does not descend to sub-directories.
 */
void ProjectFilesDlg::slotAddDir()
{
	QString sDir;

	// Prompt the user for a directory
	sDir = QFileDialog::getExistingDirectory(this, QString(),
		m_pProj->getSourceRoot());
	if (sDir.isEmpty())
		return;

	// Search for source files in this directory
	qCDebug(lcProject) << "scan started:" << sDir << "recursive: false";
	m_pScanner->start(sDir, m_pProj->getFileTypes(), false,
		QSet<QString>(m_dicFiles.keyBegin(), m_dicFiles.keyEnd()));
}

/**
 * Adds all source files in a given file system tree to the project.
 * Prompts the user for a directory, and adds all files matching the
 * project's pattern to the current project.
 * Note that source files are searched for in the given directory, as well as
 * in any of its sub-directories.
 */
void ProjectFilesDlg::slotAddTree()
{
	QString sDir;

	// Prompt the user for a directory
	sDir = QFileDialog::getExistingDirectory(this, QString(),
		m_pProj->getSourceRoot());
	if (sDir.isEmpty())
		return;

	// Search for source files in this directory
	qCDebug(lcProject) << "scan started:" << sDir << "recursive: true";
	m_pScanner->start(sDir, m_pProj->getFileTypes(), true,
		QSet<QString>(m_dicFiles.keyBegin(), m_dicFiles.keyEnd()));
}

/**
 * Removes the selected files from the project.
 */
void ProjectFilesDlg::slotRemSel()
{
	QTreeWidgetItem* pItem;
	int i, nRemoved;

	// Prompt the user before removing the files
	if (QMessageBox::question(this, i18n("Question"),
		i18n("Are you sure you want to remove the selected files from the "
		"project?"), QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) ==
		QMessageBox::No) {
		return;
	}

	// Remove the selected files
	nRemoved = 0;
	for (i = m_pFileList->topLevelItemCount() - 1; i >= 0; i--) {
		pItem = m_pFileList->topLevelItem(i);
		if (pItem->isSelected()) {
			removeItem(pItem);
			nRemoved++;
		}
	}

	qCDebug(lcProject) << "items removed: mode selected, count" << nRemoved;
}

/**
 * Removes the files in a directory from the list.
 * @param	sDir	The directory (a trailing '/' is added when missing)
 * @param	bTree	true to remove files in sub-directories too, false to
 *					remove only the files directly in the directory
 */
void ProjectFilesDlg::removeFilesIn(const QString& sDir, bool bTree)
{
	QTreeWidgetItem* pItem;
	QString sPrefix, sFilePath;
	int i, nRemoved;

	// QFileDialog returns the directory without a trailing '/'
	sPrefix = sDir;
	if (!sPrefix.endsWith('/'))
		sPrefix += '/';

	// Remove the files under the selected directory
	nRemoved = 0;
	for (i = m_pFileList->topLevelItemCount() - 1; i >= 0; i--) {
		pItem = m_pFileList->topLevelItem(i);
		sFilePath = pItem->text(0);
		if (bTree ? sFilePath.startsWith(sPrefix) :
			(sFilePath.left(sFilePath.lastIndexOf('/') + 1) == sPrefix)) {
			removeItem(pItem);
			nRemoved++;
		}
	}

	qCDebug(lcProject) << "items removed: mode" << (bTree ? "tree" : "dir")
		<< sPrefix << "count" << nRemoved;
}

/**
 * Removes all source files in a directory from the project.
 */
void ProjectFilesDlg::slotRemDir()
{
	QString sDir;

	// Prompt the user for a directory
	sDir = QFileDialog::getExistingDirectory(this, QString(),
		m_pProj->getSourceRoot());
	if (sDir.isEmpty())
		return;

	// Confirm the directory removal
	if (QMessageBox::question(this, i18n("Question"),
		i18n("Are you sure you want to remove the selected directory from the "
		"project?"), QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) ==
		QMessageBox::No) {
		return;
	}

	removeFilesIn(sDir, false);
}

/**
 * Removes all source files in a directory or any of its sub-directories from
 * the project.
 */
void ProjectFilesDlg::slotRemTree()
{
	QString sDir;

	// Prompt the user for a directory
	sDir = QFileDialog::getExistingDirectory(this, QString(),
		m_pProj->getSourceRoot());
	if (sDir.isEmpty())
		return;

	// Confirm the directory removal
	if (QMessageBox::question(this, i18n("Question"),
		i18n("Are you sure you want to remove all files in the selected tree "
		"from the project?"), QMessageBox::Yes | QMessageBox::No,
		QMessageBox::Yes) == QMessageBox::No) {
		return;
	}

	removeFilesIn(sDir, true);
}

/**
 * Compares the list with the disk.
 * Searches for listed files that do not exist any more, and for source files in
 * the source root of the project and its sub-directories that are not listed.
 */
void ProjectFilesDlg::slotUpdate()
{
	// The progress window is deleted when the result of a scan has arrived
	if (m_pScanner->isRunning() || m_pScanDlg != nullptr)
		return;

	QStringList slListed = m_dicFiles.keys();
	slListed.sort();

	qCDebug(lcProject) << "update started:" << m_pProj->getSourceRoot()
		<< "listed" << slListed.count();
	m_bUpdating = true;
	m_pScanner->check(m_pProj->getPath(), m_pProj->getSourceRoot(),
		m_pProj->getFileTypes(), slListed);
}

/**
 * Filter files according to a pattern.
 * Hides all entries in the file list, except for those that match a given
 * pattern. Hidden entries cannot be selected.
 */
void ProjectFilesDlg::slotFilter()
{
	QString sFilter;
	QTreeWidgetItem* pItem;
	int i, nHidden;

	// Get the user's filter string
	sFilter = m_pFilterEdit->text().trimmed();
	if (sFilter.isEmpty())
		return;

	// Create the regular expression (case-sensitive wildcard, matched
	// anywhere in the path; '*' also matches '/')
	const QRegularExpression reFilter(
		QRegularExpression::wildcardToRegularExpression(sFilter,
			QRegularExpression::UnanchoredWildcardConversion |
			QRegularExpression::NonPathWildcardConversion));

	// Iterate over the list entries, and hide all items not matching the
	// filter string
	nHidden = 0;
	for (i = 0; i < m_pFileList->topLevelItemCount(); i++) {
		pItem = m_pFileList->topLevelItem(i);
		if (!reFilter.match(pItem->text(0)).hasMatch()) {
			pItem->setHidden(true);
			pItem->setSelected(false);
			pItem->setFlags(pItem->flags() & ~Qt::ItemIsSelectable);
			nHidden++;
		}
	}

	qCDebug(lcProject) << "filter applied:" << sFilter << "hidden" << nHidden;
}

/**
 * Shows all entries in the file list, after a filter has been applied.
 */
void ProjectFilesDlg::slotShowAll()
{
	QTreeWidgetItem* pItem;
	int i;

	// Iterate over the list entries, and make all items visible
	for (i = 0; i < m_pFileList->topLevelItemCount(); i++) {
		pItem = m_pFileList->topLevelItem(i);
		pItem->setHidden(false);
		pItem->setFlags(pItem->flags() | Qt::ItemIsSelectable);
	}
}

/**
 * Stops a directory scan process.
 * This slot is called when the user clicks on the "Cancel" button in the
 * scan progress dialog.
 */
void ProjectFilesDlg::slotCancelDirScan()
{
	m_pScanner->cancel();
}
