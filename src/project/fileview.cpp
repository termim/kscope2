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

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QMenu>
#include <QTabWidget>
#include <KLocalizedString>
#include "project/fileview.h"
#include "project/filelist.h"
#include "project/imagefile.h"

/**
 * Class constructor.
 * @param	pParent	The parent object
 */
FileTreeProxy::FileTreeProxy(QObject* pParent) : QSortFilterProxyModel(pParent)
{
}

/**
 * Changes members that filterAcceptsRow() uses, and filters the rows again.
 * @param	fnChange	Changes the members
 */
template<class Function>
void FileTreeProxy::changeFilter(Function fnChange)
{
	// Qt 6.13 deprecates invalidateFilter(); its replacement needs Qt 6.10
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
	beginFilterChange();
	fnChange();
	endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
	fnChange();
	invalidateFilter();
#endif
}

/**
 * Sets the directory whose tree is shown.
 * @param	sRoot	The full path of the root directory, empty for no tree
 */
void FileTreeProxy::setRoot(const QString& sRoot)
{
	changeFilter([this, &sRoot]() {
		m_sRoot = sRoot.isEmpty() ? QString() : QDir::cleanPath(sRoot);
	});
}

/**
 * Changes the order of directories and files. Open directories stay open.
 * @param	bDirsFirst	true to list directories before files, false to mix
 *						them
 */
void FileTreeProxy::setDirsFirst(bool bDirsFirst)
{
	if (bDirsFirst == m_bDirsFirst)
		return;

	m_bDirsFirst = bDirsFirst;
	invalidate();
}

/**
 * Shows or hides hidden files below the root directory.
 * @param	bShow	true to show hidden files, false to hide them
 */
void FileTreeProxy::setShowHidden(bool bShow)
{
	if (bShow == m_bShowHidden)
		return;

	changeFilter([this, bShow]() { m_bShowHidden = bShow; });
}

/**
 * Accepts the root directory, the directories that lead to it, and everything
 * below it. Hidden files below the root are accepted only if they are shown.
 * @param	nRow		The row in the source model
 * @param	srcParent	The parent index in the source model
 * @return	true to show the row, false to hide it
 */
bool FileTreeProxy::filterAcceptsRow(int nRow, const QModelIndex& srcParent)
	const
{
	const QChar cSep = QLatin1Char('/');
	const auto* pModel = static_cast<QFileSystemModel*>(sourceModel());
	QString sParent, sPath;

	if (m_sRoot.isEmpty())
		return false;

	if (srcParent.isValid())
		sParent = pModel->filePath(srcParent);

	// Below the root
	const QModelIndex src = pModel->index(nRow, 0, srcParent);
	if (sParent == m_sRoot ||
		sParent.startsWith(m_sRoot.endsWith(cSep) ? m_sRoot : m_sRoot + cSep)) {
		return m_bShowHidden ||
			!pModel->fileName(src).startsWith(QLatin1Char('.'));
	}

	// The root, or a directory above it
	sPath = pModel->filePath(src);
	return sPath == m_sRoot ||
		m_sRoot.startsWith(sPath.endsWith(cSep) ? sPath : sPath + cSep);
}

/**
 * Sorts by name, with directories before files unless they are mixed.
 * The order of the source model has no effect, as a proxy sorts by itself.
 * @param	srcLeft		An index in the source model
 * @param	srcRight	The index to compare with
 * @return	true if the left item comes first
 */
bool FileTreeProxy::lessThan(const QModelIndex& srcLeft,
	const QModelIndex& srcRight) const
{
	const auto* pModel = static_cast<QFileSystemModel*>(sourceModel());
	const bool bLeftDir = pModel->isDir(srcLeft);

	if (m_bDirsFirst && bLeftDir != pModel->isDir(srcRight))
		return bLeftDir;

	return QSortFilterProxyModel::lessThan(srcLeft, srcRight);
}

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
FileView::FileView(QWidget* pParent) : QWidget(pParent),
	m_sRoot("")
{
	setupUi(this);

	// Show the file system below the root. The proxy handles hidden files:
	// with this filter, the model would also drop a hidden root directory as
	// soon as it changes.
	m_pModel = new QFileSystemModel(this);
	m_pModel->setReadOnly(true);
	m_pModel->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot |
		QDir::AllDirs | QDir::Hidden);
	m_pProxy = new FileTreeProxy(this);
	m_pProxy->setSourceModel(m_pModel);
	m_pFileTree->setModel(m_pProxy);

	// The file list shows the same icons as the tree
	m_pFileList->setIconProvider(m_pModel->iconProvider());

	// A single column for the file tree
	m_pFileTree->setColumnHidden(1, true);
	m_pFileTree->setColumnHidden(2, true);
	m_pFileTree->setColumnHidden(3, true);
	m_pFileTree->setHeaderHidden(true);
	m_pFileTree->setSortingEnabled(true);
	m_pFileTree->sortByColumn(0, Qt::AscendingOrder);

	// Show a menu for a right-click anywhere in the tree
	createTreeMenu();
	m_pFileTree->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_pFileTree, &QWidget::customContextMenuRequested, this,
		&FileView::slotTreeMenu);

	// Send a signal whenever a file is selected in either the list or the tree
	connect(m_pFileList, &FileList::fileRequested, this,
		&FileView::fileRequested);
	connect(m_pFileTree, &QAbstractItemView::activated, this,
		&FileView::slotTreeItemSelected);

	// Explain an empty tree. Queued, because the check may change the tree.
	connect(m_pProxy, &QAbstractItemModel::rowsInserted, this,
		&FileView::slotCheckTree, Qt::QueuedConnection);
	connect(m_pProxy, &QAbstractItemModel::rowsRemoved, this,
		&FileView::slotCheckTree, Qt::QueuedConnection);
	slotCheckTree();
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
		slotCheckTree();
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
	slotCheckTree();
}

/**
 * Sets the order of the file tree. Emits no signal.
 * @param	bDirsFirst	true to list directories before files, false to mix
 *						them
 */
void FileView::setDirsFirst(bool bDirsFirst)
{
	m_pProxy->setDirsFirst(bDirsFirst);
	m_pDirsFirstAction->setChecked(bDirsFirst);
}

/**
 * Shows or hides hidden files in the file tree. Emits no signal.
 * @param	bShow	true to show hidden files, false to hide them
 */
void FileView::setShowHidden(bool bShow)
{
	m_pProxy->setShowHidden(bShow);
	m_pShowHiddenAction->setChecked(bShow);
}

/**
 * Enables or disables the menu command that opens the external editor.
 * @param	bEnable	true if an external editor is configured, false otherwise
 */
void FileView::setExtEditorEnabled(bool bEnable)
{
	m_pExtEditorAction->setEnabled(bEnable);
}

/**
 * Enables or disables the menu command that updates the file list from a
 * directory.
 * @param	bEnable	true if a project is open whose file list can be changed,
 *					false otherwise
 */
void FileView::setUpdateEnabled(bool bEnable)
{
	m_pUpdateDirAction->setEnabled(bEnable);
}

/**
 * Creates the context menu of the file tree.
 * The commands for files and directories work on m_sMenuPath.
 */
void FileView::createTreeMenu()
{
	m_pTreeMenu = new QMenu(this);
	m_pTreeMenu->setObjectName("tree_menu");

	const auto addCommand = [this](const QString& sText, const char* szName,
		void (FileView::*signal)(const QString&)) {
		QAction* pAction = m_pTreeMenu->addAction(sText);
		pAction->setObjectName(QLatin1String(szName));
		connect(pAction, &QAction::triggered, this, [this, signal]() {
			emit (this->*signal)(m_sMenuPath);
		});
		return pAction;
	};

	m_pUpdateDirAction = addCommand(i18n("&Update Directory"),
		"tree_update_dir", &FileView::updateDirRequested);
	m_pUpdateDirAction->setEnabled(false);
	m_pShowImageAction = addCommand(i18n("Show &Image"),
		"tree_show_image", &FileView::imageRequested);
	m_pEditSourceAction = addCommand(i18n("Edit Image &Source"),
		"tree_edit_source", &FileView::sourceRequested);
	m_pImageProgramAction = addCommand(i18n("Open in External &Program"),
		"tree_image_viewer", &FileView::imageProgramRequested);
	m_pExtEditorAction = addCommand(i18n("Open in E&xternal Editor"),
		"tree_ext_editor", &FileView::extEditorRequested);
	m_pOpenFolderAction = addCommand(i18n("Open &Containing Folder"),
		"tree_open_folder", &FileView::folderRequested);

	// Options. The menu hides the separator if no command is shown
	m_pTreeMenu->addSeparator();

	// The signal triggered() is not emitted by setChecked(), so the setters
	// report nothing
	const auto addOption = [this](const QString& sText, const char* szName,
		auto slot) {
		QAction* pAction = m_pTreeMenu->addAction(sText);
		pAction->setObjectName(QLatin1String(szName));
		pAction->setCheckable(true);
		connect(pAction, &QAction::triggered, this, slot);
		return pAction;
	};

	m_pDirsFirstAction = addOption(i18n("List Folders &First"),
		"tree_dirs_first", [this](bool bChecked) {
		qCDebug(lcFileList) << "tree lists directories first:" << bChecked;
		m_pProxy->setDirsFirst(bChecked);
		emit dirsFirstChanged(bChecked);
	});
	m_pDirsFirstAction->setChecked(true);
	m_pShowHiddenAction = addOption(i18n("Show &Hidden Files"),
		"tree_show_hidden", [this](bool bChecked) {
		qCDebug(lcFileList) << "tree shows hidden files:" << bChecked;
		m_pProxy->setShowHidden(bChecked);
		emit hiddenShownChanged(bChecked);
	});
}

/**
 * Shows the context menu of the file tree, with the commands that fit to the
 * clicked item.
 * This slot is connected to the customContextMenuRequested() signal of the
 * tree view.
 * @param	ptLocal	The clicked point, in coordinates of the viewport
 */
void FileView::slotTreeMenu(const QPoint& ptLocal)
{
	const QModelIndex src = m_pProxy->mapToSource(
		m_pFileTree->indexAt(ptLocal));

	const bool bFile = src.isValid() && !m_pModel->isDir(src);

	m_sMenuPath = src.isValid() ? m_pModel->filePath(src) : QString();
	const bool bImage = bFile && ImageFile::isImage(m_sMenuPath);

	for (QAction* pAction : {m_pShowImageAction, m_pEditSourceAction,
		m_pImageProgramAction}) {
		pAction->setVisible(bImage);
	}
	if (bImage) {
		m_pShowImageAction->setEnabled(ImageFile::canShow(m_sMenuPath));
		m_pEditSourceAction->setEnabled(ImageFile::isSourceText(m_sMenuPath));
	}
	m_pUpdateDirAction->setVisible(src.isValid() && !bFile);
	m_pExtEditorAction->setVisible(bFile && !bImage);
	m_pOpenFolderAction->setVisible(bFile);

	qCDebug(lcFileList) << "tree menu for" << m_sMenuPath << "kind"
		<< (bImage ? "image" : bFile ? "file" : src.isValid() ? "directory" :
		"none");
	m_pTreeMenu->popup(m_pFileTree->viewport()->mapToGlobal(ptLocal));
}

/**
 * Finds out why the file tree does not show the files of the root directory.
 * @return	A message for the user, empty if there is no problem
 */
QString FileView::treeProblem() const
{
	const QString sClean = QDir::cleanPath(m_sRoot);

	if (m_sRoot.isEmpty())
		return i18n("No project is open.");

	const QFileInfo fi(sClean);
	if (!fi.exists()) {
		// An existing file in a directory that cannot be searched looks the
		// same as a missing one
		QFileInfo fiParent(fi.path());
		while (!fiParent.exists() && !fiParent.isRoot())
			fiParent.setFile(fiParent.path());

		if (!fiParent.isExecutable()) {
			return i18n("The root directory of the project cannot be reached: "
				"there is no permission to open %1.", fiParent.filePath());
		}

		return i18n("The root directory of the project does not exist: %1",
			sClean);
	}

	if (!fi.isDir()) {
		return i18n("The root of the project is not a directory: %1", sClean);
	}

	if (!fi.isReadable() || !fi.isExecutable()) {
		return i18n("There is no permission to read the root directory of the "
			"project: %1", sClean);
	}

	if (m_pProxy->rowCount(m_pFileTree->rootIndex()) == 0) {
		return i18n("The root directory of the project exists, but the file "
			"tree did not receive it from the system: %1", sClean);
	}

	return QString();
}

/**
 * Shows or hides the message above the file tree, after the tree changed.
 */
void FileView::slotCheckTree()
{
	// If the parent directory is missing, the view has no root index and would
	// show the top of the file system
	if (!m_sRoot.isEmpty() && QDir::cleanPath(m_sRoot) != QLatin1String("/") &&
		!m_pFileTree->rootIndex().isValid() && m_pProxy->rowCount() > 0) {
		m_pProxy->setRoot(QString());
	}

	const QString sProblem = treeProblem();
	if (sProblem == m_pTreeMessage->text())
		return;

	if (!sProblem.isEmpty() && !m_sRoot.isEmpty())
		qCWarning(lcFileList) << "file tree:" << sProblem;

	m_pTreeMessage->setText(sProblem);
	m_pTreeMessage->setToolTip(sProblem);
	m_pTreeMessage->setVisible(!sProblem.isEmpty());

	// Open a root directory that has just appeared
	if (sProblem.isEmpty())
		m_pFileTree->expand(m_pProxy->index(0, 0, m_pFileTree->rootIndex()));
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
 * Emits the treeFileRequested() signal when a file name is selected in the file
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

	emit treeFileRequested(m_pModel->filePath(src));
}
