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
	// Iterate over the open dialogues
	for (CallTreeDlg* pDlg : std::as_const(m_lstDialogs)) {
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
	
	qCDebug(lcCallTreeMgr) << "saved" << slFiles.size() << "of"
		<< m_lstDialogs.size() << "call trees";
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
	QStringList::ConstIterator itr;
	QStringList slSeen, slUnreadable;
	CallTreeDlg *pDlg;
	
	for (itr = slFiles.begin(); itr != slFiles.end(); ++itr) {
		// Two windows cannot share a file
		if (slSeen.contains(*itr)) {
			qCWarning(lcCallTreeMgr) << "call tree listed twice:" << *itr;
			continue;
		}
		slSeen += *itr;
		
		// Create a new dialogue for this file
		pDlg = addDialog();
		
		// Try to load the graph from the file (the dialogue was never shown,
		// so it can be deleted directly)
		if (!pDlg->load(sProjPath, *itr)) {
			qCWarning(lcCallTreeMgr) << "dropped call tree" << *itr;
			if (m_lstDialogs.removeOne(pDlg))
				delete pDlg;
			if (SessionFile::isUnreadable(sProjPath, *itr))
				slUnreadable += *itr;
			continue;
		}
		
		// Show the call tree
		pDlg->show();
	}
	
	qCDebug(lcCallTreeMgr) << "loaded" << slFiles.size() << "files, unreadable:"
		<< slUnreadable.size();
	return slUnreadable;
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
	m_lstDialogs.append(pDlg); 
	
	// Open an editor whenever a function name is double-clicked
	connect(pDlg, &CallTreeDlg::lineRequested, this,
		&CallTreeManager::lineRequested);
	
	// Forward settings changes and requests
	connect(pDlg, &CallTreeDlg::defaultViewChanged, this,
		&CallTreeManager::defaultViewChanged);
	connect(pDlg, &CallTreeDlg::maxNodeDegreeChanged, this,
		&CallTreeManager::maxNodeDegreeChanged);
	connect(pDlg, &CallTreeDlg::orientationChanged, this,
		&CallTreeManager::orientationChanged);
	connect(pDlg, &CallTreeDlg::preferencesRequested, this,
		&CallTreeManager::preferencesRequested);

	// Track the closing of the call tree dialog
	connect(pDlg, &CallTreeDlg::closed, this,
		&CallTreeManager::slotRemoveDialog);
	
	qCDebug(lcCallTreeMgr) << "dialogs:" << m_lstDialogs.size();
	return pDlg;
}

/** 
 * Closes all Call Tree dialogues.
 * The dialogues are deleted directly, without a close event.
 */
void CallTreeManager::closeAll()
{
	for (CallTreeDlg* pDlg : std::as_const(m_lstDialogs))
		pDlg->disconnect(this);
	
	qDeleteAll(m_lstDialogs);
	m_lstDialogs.clear();
}

/**
 * Applies the shared colours of call graphs to all open dialogues.
 */
void CallTreeManager::applyPrefs()
{
	for (CallTreeDlg* pDlg : std::as_const(m_lstDialogs))
		pDlg->applyPrefs();

	qCDebug(lcCallTreeMgr) << "colours applied to" << m_lstDialogs.size()
		<< "call trees";
}

/**
 * Removes a Call Tree dialogue from the list of open Call Trees.
 * This slot is connected to the closed() signal emitted by the dialogue. The
 * dialogue is deleted once control returns to the event loop, since the
 * signal is emitted from its close event.
 * @param	pDlg	The dialogue to remove from the list
 */
void CallTreeManager::slotRemoveDialog(CallTreeDlg* pDlg) 
{
	// The list owns its items: delete the dialogue once removed
	if (m_lstDialogs.removeOne(pDlg))
		pDlg->deleteLater();
		
	qCDebug(lcCallTreeMgr) << "dialog closed, dialogs:" << m_lstDialogs.size();
}
