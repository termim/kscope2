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

#ifndef FILEVIEW_H
#define FILEVIEW_H

#include <QIcon>
#include <QSortFilterProxyModel>
#include <QWidget>
#include "ui_fileviewlayout.h"

class QAction;
class QFileSystemModel;
class QMenu;

/**
 * Restricts a file system model to one directory tree. By default it leaves out
 * hidden files and sorts directories before files.
 * The root directory itself is the single top-level node, so the view's
 * root index must be the root's parent. The root may be hidden or be below a
 * hidden directory, so the source model must include hidden files.
 */
class FileTreeProxy : public QSortFilterProxyModel
{
	Q_OBJECT

public:
	explicit FileTreeProxy(QObject* pParent = nullptr);

	void setRoot(const QString& sRoot);
	void setDirsFirst(bool bDirsFirst);
	void setShowHidden(bool bShow);

protected:
	bool filterAcceptsRow(int nRow, const QModelIndex& srcParent) const override;
	bool lessThan(const QModelIndex& srcLeft, const QModelIndex& srcRight) const
		override;

private:
	/** The clean path of the root directory, empty for no tree. */
	QString m_sRoot;

	/** Whether directories come before files. */
	bool m_bDirsFirst = true;

	/** Whether hidden files are shown. The root itself always is. */
	bool m_bShowHidden = false;

	template<class Function> void changeFilter(Function fnChange);
};

/**
 * A tabbed widget that contains a file list and a file tree.
 * The list is an object of type FileList, which displays all files included
 * in the current project. The tree shows the file system below a root
 * directory, set per project.
 * @author Elad Lahav
 */
class FileView : public QWidget, public Ui::FileViewLayout
{
	Q_OBJECT

public:
	explicit FileView(QWidget* pParent = nullptr);
	~FileView();

	/**
	 * @return	The file list widget which is a child of this widget.
	 */
	FileList* getFileList() { return m_pFileList; }

	void setTabIcons(const QIcon& iconList, const QIcon& iconTree);
	void setRoot(const QString&);
	void setDirsFirst(bool bDirsFirst);
	void setShowHidden(bool bShow);
	void setExtEditorEnabled(bool bEnable);
	void setUpdateEnabled(bool bEnable);
	void clear();

signals:
	/**
	 * Emitted when a file is selected in the file list, by either
	 * double-clicking a list item, or by highlighting an item and pressing
	 * the ENTER key.
	 * @param	sPath	The full path of the selected file
	 * @param	nLine	Line number, always set to 0
	 */
	void fileRequested(const QString& sPath, uint nLine);

	/**
	 * Emitted when a file is selected in the file tree in the same way.
	 * @param	sPath	The full path of the selected file
	 */
	void treeFileRequested(const QString& sPath);

	/**
	 * Emitted when the menu of the file tree should compare the file list of the
	 * project with a directory.
	 * @param	sDir	The full path of the directory
	 */
	void updateDirRequested(const QString& sDir);

	/**
	 * Emitted when the menu of the file tree should show an image.
	 * @param	sPath	The full path of the image
	 */
	void imageRequested(const QString& sPath);

	/**
	 * Emitted when the menu of the file tree should open the source of an
	 * image, which is text, in an editor.
	 * @param	sPath	The full path of the image
	 */
	void sourceRequested(const QString& sPath);

	/**
	 * Emitted when the menu of the file tree should open an image in another
	 * program.
	 * @param	sPath	The full path of the image
	 */
	void imageProgramRequested(const QString& sPath);

	/**
	 * Emitted when the menu of the file tree should open a file in the
	 * external editor.
	 * @param	sPath	The full path of the file
	 */
	void extEditorRequested(const QString& sPath);

	/**
	 * Emitted when the menu of the file tree should show the folder of a file
	 * in the file browser.
	 * @param	sPath	The full path of the file
	 */
	void folderRequested(const QString& sPath);

	/**
	 * Emitted when the user changes the order of the file tree in its menu.
	 * @param	bDirsFirst	true if directories are listed before files, false
	 *						if they are mixed
	 */
	void dirsFirstChanged(bool bDirsFirst);

	/**
	 * Emitted when the user shows or hides hidden files in the menu of the
	 * file tree.
	 * @param	bShown	true if hidden files are shown, false otherwise
	 */
	void hiddenShownChanged(bool bShown);

private:
	/** The file system model shown in the tree. */
	QFileSystemModel* m_pModel;

	/** Limits the tree to the root directory. */
	FileTreeProxy* m_pProxy;

	/** The current root of the file tree. */
	QString m_sRoot;

	/** The context menu of the file tree. */
	QMenu* m_pTreeMenu = nullptr;

	/** The path of the item for which the menu was opened, empty if there is
		none. */
	QString m_sMenuPath;

	/** Menu command: compare the file list with a directory. */
	QAction* m_pUpdateDirAction = nullptr;

	/** Menu command: show an image. */
	QAction* m_pShowImageAction = nullptr;

	/** Menu command: edit the source of an image. */
	QAction* m_pEditSourceAction = nullptr;

	/** Menu command: open an image in another program. */
	QAction* m_pImageProgramAction = nullptr;

	/** Menu command: open a file in the external editor. */
	QAction* m_pExtEditorAction = nullptr;

	/** Menu command: show the folder of a file. */
	QAction* m_pOpenFolderAction = nullptr;

	/** The check mark for listing directories first. */
	QAction* m_pDirsFirstAction = nullptr;

	/** The check mark for showing hidden files. */
	QAction* m_pShowHiddenAction = nullptr;

	QString treeProblem() const;
	void createTreeMenu();

private slots:
	void slotTreeItemSelected(const QModelIndex&);
	void slotTreeMenu(const QPoint&);
	void slotCheckTree();
};

#endif
