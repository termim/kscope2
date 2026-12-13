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

#include <QDir>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QTabWidget>
#include "fileview.h"
#include "filelist.h"

/**
 * Class constructor.
 * @param	pParent	The parent object
 */
FileTreeProxy::FileTreeProxy(QObject* pParent) : QSortFilterProxyModel(pParent)
{
}

/**
 * Sets the directory whose tree is shown.
 * @param	sRoot	The full path of the root directory, empty for no tree
 */
void FileTreeProxy::setRoot(const QString& sRoot)
{
	// Qt 6.13 deprecates invalidateFilter(); its replacement needs Qt 6.10
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
	beginFilterChange();
#endif
	m_sRoot = sRoot.isEmpty() ? QString() : QDir::cleanPath(sRoot);
	if (m_sRoot.isEmpty() || m_sRoot == "/")
		m_sParent = QString();
	else
		m_sParent = QFileInfo(m_sRoot).path();

#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
	endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
	invalidateFilter();
#endif
}

/**
 * Accepts the root directory among its siblings, and everything else.
 * @param	nRow		The row in the source model
 * @param	srcParent	The parent index in the source model
 * @return	true to show the row, false to hide it
 */
bool FileTreeProxy::filterAcceptsRow(int nRow, const QModelIndex& srcParent)
	const
{
	QFileSystemModel* pModel;
	QString sParent;

	if (m_sRoot.isEmpty())
		return false;

	pModel = static_cast<QFileSystemModel*>(sourceModel());
	sParent = srcParent.isValid() ? pModel->filePath(srcParent) : QString();
	if (sParent == m_sParent)
		return pModel->filePath(pModel->index(nRow, 0, srcParent)) == m_sRoot;

	return true;
}

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
FileView::FileView(QWidget* pParent) : QWidget(pParent),
	m_sRoot("")
{
	setupUi(this);

	// Show the file system below the root (no hidden files)
	m_pModel = new QFileSystemModel(this);
	m_pModel->setReadOnly(true);
	m_pModel->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot |
		QDir::AllDirs);
	m_pProxy = new FileTreeProxy(this);
	m_pProxy->setSourceModel(m_pModel);
	m_pFileTree->setModel(m_pProxy);

	// A single column for the file tree, directories first
	m_pFileTree->setColumnHidden(1, true);
	m_pFileTree->setColumnHidden(2, true);
	m_pFileTree->setColumnHidden(3, true);
	m_pFileTree->setHeaderHidden(true);
	m_pFileTree->setSortingEnabled(true);
	m_pFileTree->sortByColumn(0, Qt::AscendingOrder);

	// Send the fileRequested() signal whenever a file is selected in either
	// the list or the tree
	connect(m_pFileList, &FileList::fileRequested, this,
		&FileView::fileRequested);
	connect(m_pFileTree, &QAbstractItemView::activated, this,
		&FileView::slotTreeItemSelected);
}

/**
 * Class destructor.
 */
FileView::~FileView()
{
}

/**
 * Sets the icons of the "File List" and "File Tree" tabs.
 * @param	iconList	The icon of the file list tab
 * @param	iconTree	The icon of the file tree tab
 */
void FileView::setTabIcons(const QIcon& iconList, const QIcon& iconTree)
{
	m_pTabWidget->setTabIcon(m_pTabWidget->indexOf(m_pFileListPage), iconList);
	m_pTabWidget->setTabIcon(m_pTabWidget->indexOf(m_pFileTreePage), iconTree);
}

/**
 * Sets a new common root path to both the file list and the tree.
 * @param	sRoot	The full path of the new root
 */
void FileView::setRoot(const QString& sRoot)
{
	QString sClean, sParent;
	QModelIndex srcParent;

	// Nothing to do if the given root is the same as the old one
	if (sRoot == m_sRoot)
		return;

	m_sRoot = sRoot;

	// Update the file list
	m_pFileList->setRoot(sRoot);
	m_pProxy->setRoot(sRoot);

	// Nothing more to do for an empty root directory
	if (sRoot.isEmpty()) {
		m_pFileTree->setRootIndex(QModelIndex());
		qCDebug(lcFileList) << "tree root cleared";
		return;
	}

	// Show the root directory as the single top-level node, open
	sClean = QDir::cleanPath(sRoot);
	sParent = (sClean == "/") ? QString("/") : QFileInfo(sClean).path();
	m_pModel->setRootPath(sParent);
	srcParent = (sClean == "/") ? QModelIndex() : m_pModel->index(sParent);
	m_pFileTree->setRootIndex(m_pProxy->mapFromSource(srcParent));
	m_pFileTree->setExpanded(m_pProxy->mapFromSource(m_pModel->index(sClean)),
		true);
	qCDebug(lcFileList) << "tree root set:" << sClean << "parent" << sParent;
}

/**
 * Clears the contents of the file view and file tree.
 */
void FileView::clear()
{
	m_pFileList->clear();
	setRoot("");
}

/**
 * Emits the fileRequested() signal when a file name is selected in the file
 * tree. An item is selected by either double-clicking it or by hitting
 * "ENTER" when it is highlighted.
 * This slot is connected to the activated() signal of the tree view.
 * @param	idx	The selected index (proxy model)
 */
void FileView::slotTreeItemSelected(const QModelIndex& idx)
{
	QModelIndex src;

	src = m_pProxy->mapToSource(idx);
	if (!src.isValid())
		return;

	if (m_pModel->isDir(src)) {
		qCDebug(lcFileList) << "tree activation of a directory ignored:"
			<< m_pModel->filePath(src);
		return;
	}

	emit fileRequested(m_pModel->filePath(src), 0);
}
