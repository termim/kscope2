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

#include <QFile>
#include <QLoggingCategory>
#include "calltree/calltreemanager.h"
#include "calltree/calltreedlg.h"
#include "calltree/classtreedlg.h"
#include "frontends/sessionfile.h"

Q_LOGGING_CATEGORY(lcCallTreeMgr, "kscope.calltree.manager", QtInfoMsg)

/**
 * Class constructor.
 * @param	pParent	The widget to use as the parent of all Call Tree 
 *					dialogues
 */
CallTreeManager::CallTreeManager(QWidget* pParent) : QObject(pParent)
{
	// Dialogue objects are deleted when they are removed from the list
}

/**
 * Class destructor.
 * Deletes all dialogues in the list (the list owns its items).
 */
CallTreeManager::~CallTreeManager()
{
	closeAll();
}

/** 
 * Saves all call trees into the project directory.
 * A restored call tree that cannot be saved stays in the list as long as its
 * previous file exists.
 * @param	sProjPath	The project's directory
 * @param	slFiles		Holds a list of saved file names, upon return
 */
void CallTreeManager::saveOpenDialogs(const QString& sProjPath,
	QStringList& slFiles)
{
	saveWindows(Calls, sProjPath, slFiles);
}

/**
 * Saves all class trees into the project directory, as saveOpenDialogs() does with
 * call trees.
 * @param	sProjPath	The project's directory
 * @param	slFiles		Holds a list of saved file names, upon return
 */
void CallTreeManager::saveClassDialogs(const QString& sProjPath,
	QStringList& slFiles)
{
	saveWindows(Classes, sProjPath, slFiles);
}

/** 
 * Loads all call trees according to the list of files 
 * @param	sProjPath	The project's directory
 * @param	slFiles		A list of file names to open
 * @return	The names of files that exist but are damaged or of an older version.
 *			These files stay on disk
 */
QStringList CallTreeManager::loadOpenDialogs(const QString& sProjPath,
	const QStringList& slFiles)
{
	return loadWindows(Calls, sProjPath, slFiles);
}

/**
 * Loads all class trees according to the list of files.
 * @param	sProjPath	The project's directory
 * @param	slFiles		A list of file names to open
 * @return	The names of files that exist but cannot be used. They stay on disk
 */
QStringList CallTreeManager::loadClassDialogs(const QString& sProjPath,
	const QStringList& slFiles)
{
	return loadWindows(Classes, sProjPath, slFiles);
}

/** 
 * Creates a new Call Tree dialogue.
 * @return	The newly allocated dialogue object
 */
CallTreeDlg* CallTreeManager::addDialog() 
{
	CallTreeDlg* pDlg;
	
	// Create a modeless call tree dialogue
	pDlg = new CallTreeDlg();
	addWindow(pDlg);
	
	// Forward settings changes and requests
	connect(pDlg, &CallTreeDlg::defaultViewChanged, this,
		&CallTreeManager::defaultViewChanged);
	connect(pDlg, &CallTreeDlg::maxNodeDegreeChanged, this,
		&CallTreeManager::maxNodeDegreeChanged);
	connect(pDlg, &CallTreeDlg::orientationChanged, this,
		&CallTreeManager::orientationChanged);
	connect(pDlg, &CallTreeDlg::fontsRequested, this,
		&CallTreeManager::fontsRequested);

	return pDlg;
}

/**
 * Creates a new window for the hierarchy of a class.
 * @return	The newly allocated window
 */
ClassTreeDlg* CallTreeManager::addClassDialog()
{
	ClassTreeDlg* pDlg = new ClassTreeDlg();

	addWindow(pDlg);
	return pDlg;
}

/**
 * @param	pDlg	A window of the list
 * @return	Its kind
 */
CallTreeManager::Kind CallTreeManager::kindOf(const SavedTreeDlg* pDlg)
{
	return qobject_cast<const ClassTreeDlg*>(pDlg) != nullptr ? Classes : Calls;
}

/**
 * Adds a new window of either kind to the list.
 * @param	pDlg	The window
 */
void CallTreeManager::addWindow(SavedTreeDlg* pDlg)
{
	m_lstDialogs.append(pDlg); 
	
	// Open an editor whenever a function or class name is double-clicked
	connect(pDlg, &SavedTreeDlg::lineRequested, this,
		&CallTreeManager::lineRequested);

	// Track the closing of the window
	connect(pDlg, &SavedTreeDlg::closed, this,
		&CallTreeManager::slotRemoveDialog);
	
	qCDebug(lcCallTreeMgr) << "window opened, kind" << kindOf(pDlg)
		<< "windows:" << m_lstDialogs.size();
}

/**
 * Saves all windows of one kind into the project directory.
 * @param	kind		The kind
 * @param	sProjPath	The project's directory
 * @param	slFiles		Holds a list of saved file names, upon return
 */
void CallTreeManager::saveWindows(Kind kind, const QString& sProjPath,
	QStringList& slFiles)
{
	for (SavedTreeDlg* pDlg : std::as_const(m_lstDialogs)) {
		if (kindOf(pDlg) != kind)
			continue;
		
		if (!pDlg->store(sProjPath)) {
			if (pDlg->getFileName().isEmpty() ||
				!QFile::exists(sProjPath + "/" + pDlg->getFileName())) {
				continue;
			}
			
			qCDebug(lcCallTreeMgr) << "previous file kept:"
				<< pDlg->getFileName();
		}
		
		slFiles += pDlg->getFileName();
	}
	
	qCDebug(lcCallTreeMgr) << "saved files:" << slFiles.size() << "kind" << kind;
}

/**
 * Loads all windows of one kind according to a list of files.
 * @param	kind		The kind
 * @param	sProjPath	The project's directory
 * @param	slFiles		A list of file names to open
 * @return	The names of files that exist but cannot be used
 */
QStringList CallTreeManager::loadWindows(Kind kind, const QString& sProjPath,
	const QStringList& slFiles)
{
	QStringList slSeen, slUnreadable;
	SavedTreeDlg *pDlg;
	
	for (const QString& sFile : slFiles) {
		// Two windows cannot share a file
		if (slSeen.contains(sFile)) {
			qCWarning(lcCallTreeMgr) << "call tree listed twice:" << sFile;
			continue;
		}
		slSeen += sFile;
		
		// Create a new window for this file
		if (kind == Classes)
			pDlg = addClassDialog();
		else
			pDlg = addDialog();
		
		// Try to load the tree from the file (the window was never shown,
		// so it can be deleted directly)
		if (!pDlg->load(sProjPath, sFile)) {
			qCWarning(lcCallTreeMgr) << "dropped call tree" << sFile;
			if (m_lstDialogs.removeOne(pDlg))
				delete pDlg;
			if (SessionFile::isUnreadable(sProjPath, sFile))
				slUnreadable += sFile;
			continue;
		}
		
		// Show the tree
		pDlg->show();
	}
	
	qCDebug(lcCallTreeMgr) << "loaded" << slFiles.size() << "files of kind" << kind
		<< "unreadable:" << slUnreadable.size();
	return slUnreadable;
}

/** 
 * Closes all windows of both kinds.
 * The dialogues are deleted directly, without a close event.
 */
void CallTreeManager::closeAll()
{
	for (SavedTreeDlg* pDlg : std::as_const(m_lstDialogs))
		pDlg->disconnect(this);
	
	qDeleteAll(m_lstDialogs);
	m_lstDialogs.clear();
}

/**
 * Applies changed settings, such as the colours of call graphs, to all windows.
 */
void CallTreeManager::applyPrefs()
{
	for (SavedTreeDlg* pDlg : std::as_const(m_lstDialogs))
		pDlg->applyPrefs();

	qCDebug(lcCallTreeMgr) << "colours applied to" << m_lstDialogs.size()
		<< "call trees";
}

/**
 * Removes a window of either kind from the list.
 * This slot is connected to the closed() signal emitted by the window. The
 * dialogue is deleted once control returns to the event loop, since the
 * signal is emitted from its close event.
 * @param	pDlg	The dialogue to remove from the list
 */
void CallTreeManager::slotRemoveDialog(SavedTreeDlg* pDlg) 
{
	// The list owns its items: delete the dialogue once removed
	if (m_lstDialogs.removeOne(pDlg))
		pDlg->deleteLater();
		
	qCDebug(lcCallTreeMgr) << "dialog closed, dialogs:" << m_lstDialogs.size();
}
