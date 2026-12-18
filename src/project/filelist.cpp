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

#include <QAbstractFileIconProvider>
#include <QFileInfo>
#include <QIcon>
#include <QLineEdit>
#include <QStyle>
#include <KLocalizedString>
#include "project/filelist.h"

Q_LOGGING_CATEGORY(lcFileList, "kscope.project.filelist", QtInfoMsg)

/** Column showing the icon of the file type. */
#define TYPE_COL 0

/** Item data of the type column: the extension of the file name. */
#define TYPE_ROLE Qt::UserRole

/** Column showing the file path. */
#define PATH_COL 2

/** Item data of the path column: the path as listed in the project. */
#define PATH_ROLE Qt::UserRole

/**
 * An entry of the file list.
 * The icon is looked up when the view asks for it, and then kept: this may read
 * the file, which takes too long to do for all files of a large project.
 */
class FileList::FileItem : public QTreeWidgetItem
{
public:
	/**
	 * Class constructor.
	 * @param	pFileList	The list that the item will be added to
	 * @param	slTexts		The texts of the columns
	 */
	FileItem(const FileList* pFileList, const QStringList& slTexts) :
		QTreeWidgetItem(slTexts),
		m_pFileList(pFileList)
	{
	}

	/**
	 * @param	nCol	The column
	 * @param	nRole	The kind of data
	 * @return	The icon of the file or its size for the type column, or the
	 *			stored data
	 */
	QVariant data(int nCol, int nRole) const override
	{
		// Without a size, fitting the columns would look up the icons of many
		// rows that are not visible
		if (nCol == TYPE_COL && nRole == Qt::SizeHintRole)
			return iconSize();

		if (nCol != TYPE_COL || nRole != Qt::DecorationRole)
			return QTreeWidgetItem::data(nCol, nRole);

		if (!m_bIconKnown) {
			m_icon = findIcon();
			m_bIconKnown = true;
		}

		return m_icon;
	}

	/**
	 * Compares extensions if the list is sorted by the type column, and texts
	 * otherwise.
	 * @param	other	The item to compare with
	 * @return	true if this item comes first in ascending order
	 */
	bool operator<(const QTreeWidgetItem& other) const override
	{
		if (!treeWidget() || treeWidget()->sortColumn() != TYPE_COL)
			return QTreeWidgetItem::operator<(other);

		return data(TYPE_COL, TYPE_ROLE).toString().localeAwareCompare(
			other.data(TYPE_COL, TYPE_ROLE).toString()) < 0;
	}

	/**
	 * Looks up the icon again when it is needed next.
	 */
	void forgetIcon() { m_bIconKnown = false; }

private:
	/** The list that contains the item. */
	const FileList* m_pFileList;

	/** The icon of the file, null if there is none. */
	mutable QIcon m_icon;

	/** Whether the icon was looked up. */
	mutable bool m_bIconKnown = false;

	/**
	 * @return	The size of an icon with the margins of the style
	 */
	QSize iconSize() const
	{
		const QTreeWidget* pList = m_pFileList->m_pList;
		const QStyle* pStyle = pList->style();
		const int nIcon = pStyle->pixelMetric(QStyle::PM_SmallIconSize,
			nullptr, pList);
		const int nMargin = pStyle->pixelMetric(QStyle::PM_FocusFrameHMargin,
			nullptr, pList) + 1;

		return QSize(nIcon + 2 * nMargin, nIcon);
	}

	/**
	 * @return	The icon of the file, null if there is none
	 */
	QIcon findIcon() const
	{
		if (!m_pFileList->m_pIconProvider)
			return QIcon();

		return m_pFileList->m_pIconProvider->icon(QFileInfo(
			ProjectBase::absolutePath(data(PATH_COL, PATH_ROLE).toString(),
			m_pFileList->m_sRoot)));
	}
};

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
 * its path relative to the root, and is added to the list. Its icon is looked up
 * later, see FileItem.
 * @param	sFilePath	The full path of a source file
 */
void FileList::addItem(const QString& sFilePath)
{
	QTreeWidgetItem* pItem;
	QString sFileType, sFileName;
	int nTypePos;

	// Extract the file name
	sFileName = sFilePath.mid(sFilePath.lastIndexOf('/') + 1);

	// Get the file's extension (empty string for file names without an
	// extension)
	nTypePos = sFileName.lastIndexOf('.');
	if (nTypePos > -1)
		sFileType = sFileName.mid(nTypePos + 1);

	// Create the list item. Keep the extension for sorting, and the original
	// path for opening the file
	pItem = new FileItem(this, QStringList() << QString() << sFileName
		<< ProjectBase::relativePath(sFilePath, m_sRoot));
	pItem->setData(TYPE_COL, TYPE_ROLE, sFileType);
	pItem->setData(PATH_COL, PATH_ROLE, sFilePath);
	m_pList->addTopLevelItem(pItem);
}

/**
 * Searches the list for the given file path.
 * @param	sPath	The full path of the file to find
 * @return	true if the file was found in the list, false otherwise
 */
bool FileList::findFile(const QString& sPath)
{
	const bool bFound = !m_pList->findItems(
		ProjectBase::relativePath(sPath, m_sRoot),
		Qt::MatchExactly | Qt::MatchCaseSensitive, PATH_COL).isEmpty();

	qCDebug(lcFileList) << "find file:" << sPath << "found:" << bFound;
	return bFound;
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

	// Get the file path, as listed in the project
	sPath = pItem->data(PATH_COL, PATH_ROLE).toString();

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
 * The paths of files under the root are shown relative to it.
 * @param	sRoot	The new root path
 */
void FileList::setRoot(const QString& sRoot)
{
	const bool bSorted = m_pList->isSortingEnabled();
	QTreeWidgetItem* pItem;
	int i;

	// A sorted list moves an item when its text changes, which would make the
	// loop skip others
	if (bSorted)
		m_pList->setSortingEnabled(false);

	// Update all items in the list
	for (i = 0; i < m_pList->topLevelItemCount(); i++) {
		pItem = m_pList->topLevelItem(i);
		pItem->setText(PATH_COL, ProjectBase::relativePath(
			pItem->data(PATH_COL, PATH_ROLE).toString(), sRoot));
	}

	// Sort again. A list in the order of the project stays so
	if (bSorted)
		m_pList->setSortingEnabled(true);

	// Store the new root
	qCDebug(lcFileList) << "root set:" << sRoot << "items:"
		<< m_pList->topLevelItemCount();
	m_sRoot = sRoot;

	// Relative paths now mean other files
	forgetIcons();
}

/**
 * Sets the object that finds the icons of the files.
 * @param	pProvider	The icon provider, which must exist as long as the list
 *						shows files; nullptr for no icons
 */
void FileList::setIconProvider(const QAbstractFileIconProvider* pProvider)
{
	qCDebug(lcFileList) << "icon provider set:" << (pProvider != nullptr);
	m_pIconProvider = pProvider;
	forgetIcons();
}

/**
 * Looks up the icons of all files again when they are needed next.
 */
void FileList::forgetIcons()
{
	// All items are created by addItem()
	for (int i = 0; i < m_pList->topLevelItemCount(); i++)
		static_cast<FileItem*>(m_pList->topLevelItem(i))->forgetIcon();

	// The view does not notice this by itself, since no item data was set
	m_pList->viewport()->update();
}

/**
 * Constructs a tool-tip for the given item: the absolute path of the file.
 * @param	pItem	The item for which a tip is required
 * @param	sTip	The constructed tip string (on return)
 * @return	Always true
 */
bool FileList::getTip(QTreeWidgetItem* pItem, QString& sTip)
{
	sTip = ProjectBase::absolutePath(
		pItem->data(PATH_COL, PATH_ROLE).toString(), m_sRoot);
	return true;
}
