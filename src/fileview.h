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

#ifndef FILEVIEW_H
#define FILEVIEW_H

#include <QIcon>
#include <QSortFilterProxyModel>
#include <QWidget>
#include "ui_fileviewlayout.h"

class QFileSystemModel;

/**
 * Restricts a file system model to one directory tree, without hidden files, and
 * sorts directories before files.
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

protected:
	bool filterAcceptsRow(int nRow, const QModelIndex& srcParent) const override;
	bool lessThan(const QModelIndex& srcLeft, const QModelIndex& srcRight) const
		override;

private:
	/** The clean path of the root directory, empty for no tree. */
	QString m_sRoot;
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
	void clear();

signals:
	/**
	 * Emitted when a file is selected, by either double-clicking a list
	 * item, or by highlighting an item and pressing the ENTER key.
	 * @param	sPath	The full path of the selected file
	 * @param	nLine	Line number, always set to 0
	 */
	void fileRequested(const QString& sPath, uint nLine);

private:
	/** The file system model shown in the tree. */
	QFileSystemModel* m_pModel;

	/** Limits the tree to the root directory. */
	FileTreeProxy* m_pProxy;

	/** The current root of the file tree. */
	QString m_sRoot;

	QString treeProblem() const;

private slots:
	void slotTreeItemSelected(const QModelIndex&);
	void slotCheckTree();
};

#endif
