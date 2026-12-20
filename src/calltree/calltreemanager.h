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

#ifndef CALLTREEMANAGER_H
#define CALLTREEMANAGER_H

#include <QList>
#include <QObject>
#include <QStringList>
#include <QWidget>

class CallTreeDlg;
class ClassTreeDlg;
class SavedTreeDlg;

/**
 * Manages all call tree dialogs and class tree windows within the project.
 * Responsible for saving/loading of both; each kind has its own list of files.
 * Requests and
 * settings changes from any dialogue are forwarded through the manager's
 * signals.
 * @author Albert Yosher
 */
class CallTreeManager : public QObject
{
	Q_OBJECT
	
public: 
	CallTreeManager(QWidget*);
	~CallTreeManager() override;
	
	void saveOpenDialogs(const QString&, QStringList&);
	void saveClassDialogs(const QString&, QStringList&);
	QStringList loadOpenDialogs(const QString&, const QStringList&);
	QStringList loadClassDialogs(const QString&, const QStringList&);
	CallTreeDlg* addDialog();
	ClassTreeDlg* addClassDialog();
	void closeAll();
	void applyPrefs();
	
signals:
	/**
	 * Emitted when any window sends a request to view a location
	 * in the source code.
	 * @param	sPath	The full path of the file to show
	 * @param	nLine	The line number in this file
	 */
	void lineRequested(const QString& sPath, uint nLine);
	
	/**
	 * Emitted when the user switches the view of a dialogue, which becomes
	 * the default view of new dialogues.
	 * @param	nView	The new default view
	 */
	void defaultViewChanged(int nView);
	
	/**
	 * Emitted when the user changes the maximal node degree.
	 * @param	nDegree	The new value
	 */
	void maxNodeDegreeChanged(int nDegree);
	
	/**
	 * Emitted when the user rotates a graph.
	 * @param	sOrient	The new orientation
	 */
	void orientationChanged(const QString& sOrient);
	
	/**
	 * Emitted when the user asks to edit the graph font.
	 */
	void fontsRequested();
	 
private:
	/** The kinds of windows. */
	enum Kind { Calls, Classes };

	/** The open windows of both kinds, in the order they were opened. */
	// owns its items
	QList<SavedTreeDlg*> m_lstDialogs;

	static Kind kindOf(const SavedTreeDlg*);
	void addWindow(SavedTreeDlg*);
	void saveWindows(Kind, const QString&, QStringList&);
	QStringList loadWindows(Kind, const QString&, const QStringList&);
	
private slots:
	void slotRemoveDialog(SavedTreeDlg*);
};

#endif
