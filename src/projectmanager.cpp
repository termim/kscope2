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
#include <KLocalizedString>
#include "projectmanager.h"
#include "project.h"

/**
 * Class constructor.
 */
ProjectManager::ProjectManager() : m_pCurProj(NULL)
{
}

/**
 * Class destructor.
 */
ProjectManager::~ProjectManager()
{
	close();
}

/**
 * Creates a project's directory, and associates this directory with the
 * current object. This directory is created under the given path, and using
 * the project's name (which, thus, has to be a legal file name). 
 * Note: this function attempts to create a new directory, so the given path
 * and name must not lead to an existing one.
 * @param	sName		The project's name
 * @param	sPath		The parent directory under which to create the 
 *						project's directory
 * @param	opt			A structure containing project options
 * @param	sProjDir	Receives the project's directory on success
 * @param	pError		If not null, receives a message for the user on
 *						failure
 * @return	true if successful, false otherwise
 */
bool ProjectManager::create(const QString& sName, const QString& sPath, 
	const ProjectBase::Options& opt, QString& sProjDir, QString* pError)
{
	QDir dir(sPath);
	QString sParentPath;
	QString sDirName = sName;
	QString sMsg;
	
	// Handle requests for a hidden .cscope directory
	if (dir.dirName() == ".cscope") {
		sParentPath = QDir::cleanPath(dir.absolutePath());
		sParentPath = sParentPath.section('/', 0, -2);
		dir.cd(sParentPath);
		sDirName = ".cscope";
	}
	
	// The parent directory must exist (1.6.2 printed an empty path here
	// unless a .cscope directory was requested)
	if (!dir.exists()) {
		if (sParentPath.isEmpty())
			sParentPath = QDir::cleanPath(dir.absolutePath());
		sMsg = i18n("The requested parent directory (%1) does not exist",
			sParentPath);
		return fail(sMsg, pError);
	}
	
	// Make sure the directory doesn't exist
	if (dir.exists(sDirName)) {
		sMsg = i18n("Cannot create a project inside an existing directory "
			"(%1/%2)", dir.canonicalPath(), sDirName);
		return fail(sMsg, pError);
	}

	// Try to create the projcet's directory
	if (!dir.mkdir(sDirName) || !dir.cd(sDirName)) {
		sMsg = i18n("Failed to create the project directory (%1/%2)",
			dir.canonicalPath(), sDirName);
		return fail(sMsg, pError);
	}
	
	if (!Project::create(sName, dir.absolutePath(), opt)) {
		sMsg = i18n("Failed to write the project file (%1)",
			dir.absolutePath() + QStringLiteral("/cscope.proj"));
		return fail(sMsg, pError);
	}
	
	sProjDir = dir.path();
	qCDebug(lcProject) << "created" << sProjDir;
	return true;
}

/**
 * Reports a failure: logs the message and passes it to the caller.
 * @param	sMsg	The message for the user
 * @param	pError	If not null, receives the message
 * @return	false (for use in return statements)
 */
bool ProjectManager::fail(const QString& sMsg, QString* pError)
{
	qCWarning(lcProject) << sMsg;
	if (pError)
		*pError = sMsg;
	return false;
}

/**
 * Opens a project and makes it the current one.
 * The caller adds the project to the list of recently opened projects.
 * @param	sPath	The directory containing the project's files
 * @param	pError	If not null, receives a message for the user on failure
 * @return	true if successful, false otherwise
 */
bool ProjectManager::open(const QString& sPath, QString* pError)
{
	Project* pProj;
	
	// Close the current project
	close();
	
	// Try to open the new project
	pProj = new Project();
	if (!pProj->open(sPath, pError)) {
		qCDebug(lcProject) << "failed to open project" << sPath;
		delete pProj;
		return false;
	}
	
	// Project opened successfully
	m_pCurProj = pProj;
	qCDebug(lcProject) << "current project" << sPath;
	return true;
}

/**
 * Opens a Cscope.out file as a temporary project.
 * The caller adds the file to the list of recently opened projects.
 * @param	sFilePath	The full path of the Cscope.out file
 * @param	pError		Left empty: 1.6.2 showed no message for a file that is
 *						not a cross-reference database
 * @return	true if successful, false otherwise
 */
bool ProjectManager::openCscopeOut(const QString& sFilePath, QString* pError)
{
	ProjectBase* pProj;
	
	// Close the current project
	close();
	
	// Try to open the new project
	pProj = new ProjectBase();
	if (!pProj->open(sFilePath, pError)) {
		qCDebug(lcProject) << "failed to open cscope.out" << sFilePath;
		delete pProj;
		return false;
	}
	
	// Project opened successfully
	m_pCurProj = pProj;
	qCDebug(lcProject) << "current temporary project" << sFilePath;
	return true;
}

/**
 * Performs clean-up on the project's variables, and detaches the associated
 * directory.
 */
void ProjectManager::close()
{
	if (m_pCurProj) {
		delete m_pCurProj;
		m_pCurProj = NULL;
	}
}

QString ProjectManager::getProjName() const
{
	if (!m_pCurProj)
		return i18n("No Project");
		
	return m_pCurProj->getName();
}
