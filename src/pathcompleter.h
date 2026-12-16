/***************************************************************************
 *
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AS IS'' AND ANY EXPRESS OR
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

#ifndef PATHCOMPLETER_H
#define PATHCOMPLETER_H

#include <QCompleter>
#include <QString>
#include <QStringList>

class QFileSystemModel;
class QLineEdit;
class PathFilterModel;

/**
 * Offers the matching entries of a directory while a path is typed in a line
 * edit. Understands the paths that UrlRequester::expandPath() expands, and keeps
 * a typed "~", "~user" or "$VAR" in the chosen path.
 * Hidden entries are offered only if the typed name begins with a dot.
 * @author Mikhail Terekhov
 */
class PathCompleter : public QCompleter
{
	Q_OBJECT

public:
	explicit PathCompleter(QLineEdit* pEdit);

	void setDirectoriesOnly(bool bDirsOnly);

	QStringList splitPath(const QString& sText) const override;
	QString pathFromIndex(const QModelIndex& index) const override;
	bool eventFilter(QObject* pObj, QEvent* pEvent) override;

private slots:
	void slotTextEdited(const QString& sText);
	void slotDirectoryLoaded(const QString& sDir);

private:
	static bool parse(const QString& sText, QString& sDir, QString& sName);

	/** The line edit in which the path is typed. */
	QLineEdit* m_pEdit;

	/** Reads the directories in a thread of its own. */
	QFileSystemModel* m_pFiles;

	/** Leaves out the hidden entries of m_pFiles. */
	PathFilterModel* m_pFilter;

	/** The last typed text. */
	QString m_sTyped;

	/** Whether the root directory of m_pFiles is loaded. */
	bool m_bLoaded;

	/** Whether the list must be shown when the directory is loaded. */
	bool m_bPending;
};

#endif
