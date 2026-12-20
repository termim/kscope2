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

#ifndef SAVEDTREEDLG_H
#define SAVEDTREEDLG_H

#include <QJsonObject>
#include <QLoggingCategory>
#include <QWidget>

Q_DECLARE_LOGGING_CATEGORY(lcCallTree)

/**
 * The base of the windows that show a tree and are kept in a file of the project
 * between sessions: call trees and class hierarchies.
 * Such a window is independent of the main window, so it can be maximised or
 * minimised. It is not deleted when closed: the owner deletes it after the closed()
 * signal.
 * @author Mikhail Terekhov
 */
class SavedTreeDlg : public QWidget
{
	Q_OBJECT

public:
	explicit SavedTreeDlg(QWidget* pParent = nullptr);
	~SavedTreeDlg() override;

	bool load(const QString& sProjPath, const QString& sFileName);
	bool store(const QString& sProjPath);

	/**
	 * Applies changed settings to the window.
	 */
	virtual void applyPrefs() = 0;

	/**
	 * @return	The name of the file that holds this tree, empty if it was neither
	 *			loaded nor stored
	 */
	QString getFileName() const { return m_sFileName; }

signals:
	/**
	 * Emitted when the user makes a request to view the contents of a
	 * location in the source code.
	 * This can be the location of a call, the definition of a function or class,
	 * etc.
	 * @param	sPath	The full path of the file to show
	 * @param	nLine	The line number in this file
	 */
	void lineRequested(const QString& sPath, uint nLine);

	/**
	 * Emitted when the user closes the window.
	 * The receiver may delete it, but only after control returns to the event
	 * loop (deleteLater()).
	 * @param	pDlg	This window
	 */
	void closed(SavedTreeDlg* pDlg);

protected:
	/**
	 * @return	The format of the files of this kind of window
	 */
	virtual QString fileFormat() const = 0;

	/**
	 * Fills the window from its file.
	 * @param	obj	The contents of the file
	 * @return	true if successful, false if the contents are bad
	 */
	virtual bool readContents(const QJsonObject& obj) = 0;

	/**
	 * @return	The contents of the window, for its file
	 */
	virtual QJsonObject contents() const = 0;

	void closeEvent(QCloseEvent*) override;

	/** The function or class at the root. New files are named after it. */
	QString m_sRoot;

private:
	/** The name of the file that holds the tree in the project directory, if
		there is one. */
	QString m_sFileName;

	/** The full path of this file. */
	QString m_sFilePath;
};

#endif
