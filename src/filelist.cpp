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

#include <QLineEdit>
#include <KLocalizedString>
#include "filelist.h"

Q_LOGGING_CATEGORY(lcFileList, "kscope.project.filelist", QtInfoMsg)

/**
 * Class constructor.
 * With auto-sort on, the list is sorted by file name; otherwise it keeps the
 * order of the project's file list until a column header is clicked.
 * @param	pParent	The parent widget
 */
FileList::FileList(QWidget* pParent) :
	SearchList(1, pParent),
	m_sRoot("/")
{
	// Set the list's columns
	m_pList->setColumnCount(3);
	m_pList->setHeaderLabels(QStringList() << "" << i18n("File")
		<< i18n("Path"));
	fitColumnsToContents(m_pList);

	// Sort only when asked to by the user
	if (autoSortFiles()) {
		m_pList->setSortingEnabled(true);
		m_pList->sortByColumn(1, Qt::AscendingOrder);
	}
	else {
		enableSortOnHeaderClick(m_pList);
	}

	// Set colours and font
	applyPrefs();
}

/**
 * Class destructor.
 */
FileList::~FileList()
{
}

/**
 * @return	The colours and font of file lists (set by KScope)
 */
ListPrefs& FileList::defaultPrefs()
{
	static ListPrefs prefs;

	return prefs;
}

/**
 * @return	The auto-sort flag of file lists (default: on)
 */
bool& FileList::autoSortFlag()
{
	static bool bAutoSort = true;

	return bAutoSort;
}

/**
 * Sets the colours and font of file lists.
 * @param	prefs	The file list colours and font
 */
void FileList::setDefaultPrefs(const ListPrefs& prefs)
{
	qCDebug(lcFileList) << "default prefs set: fore" << prefs.clrFore.name()
		<< "back" << prefs.clrBack.name() << "font" << prefs.font.toString();
	defaultPrefs() = prefs;
}

/**
 * Determines whether file lists created afterwards are sorted by file name.
 * @param	bAutoSort	true to sort, false to keep the project file order
 */
void FileList::setAutoSortFiles(bool bAutoSort)
{
	qCDebug(lcFileList) << "auto-sort files:" << bAutoSort;
	autoSortFlag() = bAutoSort;
}

/**
 * @return	true if file lists are sorted by file name, false otherwise
 */
bool FileList::autoSortFiles()
{
	return autoSortFlag();
}

/**
 * Adds a single entry to the file list.
 * Implements the addItem() virtual method of the FileListTarget base
 * class. When a FileList object is given as a parameter to
 * ProjectManager::fillList(), this method is called for each file included
 * in the project. A new list item is created, containing the file's name and
 * path, and is added to the list.
 * @param	sFilePath	The full path of a source file
 */
void FileList::addItem(const QString& sFilePath)
{
	QString sFileType, sFileName, sPath;
	int nTypePos;

	// Extract the file name
	sFileName = sFilePath.mid(sFilePath.lastIndexOf('/') + 1);

	// Get the file's extension (empty string for file names without an
	// extension)
	nTypePos = sFileName.lastIndexOf('.');
	if (nTypePos > -1)
		sFileType = sFileName.mid(nTypePos + 1);

	// If a root path has been set, use a $ sign instead of that part of the
	// path
	sPath = sFilePath;
	if (m_sRoot != "/")
		sPath.replace(m_sRoot, "$");

	// Create the list item
	m_pList->addTopLevelItem(new QTreeWidgetItem(QStringList() << sFileType
		<< sFileName << sPath));
}

/**
 * Searches the list for the given file path.
 * @param	sPath	The full path of the file to find
 * @return	true if the file was found in the list, false otherwise
 */
bool FileList::findFile(const QString& sPath)
{
	QString sFindPath(sPath);

	if (m_sRoot != "/")
		sFindPath.replace(m_sRoot, "$");

	return !m_pList->findItems(sFindPath,
		Qt::MatchExactly | Qt::MatchCaseSensitive, 2).isEmpty();
}

/**
 * Removes all items from the file list.
 */
void FileList::clear()
{
	m_pList->clear();
	m_pEdit->clear();
}

/**
 * Opens a file for editing when its entry is clicked in the file list.
 * @param	pItem	The clicked list item
 */
void FileList::processItemSelected(QTreeWidgetItem* pItem)
{
	QString sPath;

	// Get the file path (replace the root symbol, if required)
	sPath = pItem->text(2);
	if (sPath.startsWith("$"))
		sPath.replace("$", m_sRoot);

	// Submit a request to open the file for editing
	qCDebug(lcFileList) << "file requested:" << sPath;
	emit fileRequested(sPath, 0);
}

/**
 * Sets the list's colours and font, according the user's preferences.
 */
void FileList::applyPrefs()
{
	applyListPrefs(m_pList, defaultPrefs());
}

/**
 * Associates a root directory with this list.
 * For each file in the list, the part of the path corresponding to the root
 * is replaced with a $ sign.
 * @param	sRoot	The new root path
 */
void FileList::setRoot(const QString& sRoot)
{
	QTreeWidgetItem* pItem;
	QString sPath;
	int i;

	// Update all items in the list
	for (i = 0; i < m_pList->topLevelItemCount(); i++) {
		pItem = m_pList->topLevelItem(i);
		sPath = pItem->text(2);

		// Restore the full path
		sPath.replace("$", m_sRoot);

		// Replace the root with a $ sign
		if (sRoot != "/")
			sPath.replace(sRoot, "$");

		pItem->setText(2, sPath);
	}

	// Store the new root
	qCDebug(lcFileList) << "root set:" << sRoot << "items:"
		<< m_pList->topLevelItemCount();
	m_sRoot = sRoot;
}

/**
 * Constructs a tool-tip for the given item.
 * @param	pItem	The item for which a tip is required
 * @param	sTip	The constructed tip string (on return)
 * @return	Always true
 */
bool FileList::getTip(QTreeWidgetItem* pItem, QString& sTip)
{
	sTip = pItem->text(2);
	return true;
}
