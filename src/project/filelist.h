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

#ifndef FILELIST_H
#define FILELIST_H

#include <QLoggingCategory>
#include "app/listprefs.h"
#include "app/searchlist.h"
#include "project/projectmanager.h"

class QAbstractFileIconProvider;

Q_DECLARE_LOGGING_CATEGORY(lcFileList)

/**
 * Implements a searchable list of files.
 * The file list is composed of a list view, and a search box, into which the
 * user can enter a file name. The name is matched against the contents of
 * the list, and matching items are selected.
 * The first column shows an icon for the type of each file, and is sorted by the
 * extension of the file name.
 * Colours, font and the auto-sort flag are set by KScope through the static
 * setters, since the project module does not read the configuration.
 * @author Elad Lahav
 */
class FileList : public SearchList, public FileListTarget
{
	Q_OBJECT

public:
	explicit FileList(QWidget* pParent = nullptr);
	~FileList();

	static void setDefaultPrefs(const ListPrefs& prefs);
	static void setAutoSortFiles(bool bAutoSort);
	static bool autoSortFiles();

	void addItem(const QString&) override;
	bool findFile(const QString&);
	void clear();
	void applyPrefs();
	void setRoot(const QString&);
	bool getTip(QTreeWidgetItem*, QString&) override;
	void setIconProvider(const QAbstractFileIconProvider* pProvider);

	/**
	 * @return	The object that finds the icons of the files, nullptr if none is
	 *			set
	 */
	const QAbstractFileIconProvider* iconProvider() const {
		return m_pIconProvider;
	}

signals:
	/**
	 * Emitted when a file is selected, by either double-clicking a list
	 * item, or by highlighting an item and pressing the ENTER key.
	 * @param	sPath	The full path of the selected file
	 * @param	nLine	Line number, always set to 0
	 */
	void fileRequested(const QString& sPath, uint nLine);

protected:
	void processItemSelected(QTreeWidgetItem*) override;

private:
	class FileItem;

	/** A common root path for all items in the list. */
	QString m_sRoot;

	/** Finds the icons of the files (not owned). Without it, none are shown. */
	const QAbstractFileIconProvider* m_pIconProvider = nullptr;

	void forgetIcons();
	static ListPrefs& defaultPrefs();
	static bool& autoSortFlag();
};

#endif
