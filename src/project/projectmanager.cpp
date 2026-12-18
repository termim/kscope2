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

#include <QDir>
#include <QFileInfo>
#include <KLocalizedString>
#include "project/projectmanager.h"
#include "project/project.h"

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
 * An existing directory is used as it is: its files are kept, and a
 * 'cscope.files' file in it becomes the file list of the project. It must not
 * contain a project (see findProject()).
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
	
	// The parent directory must exist
	if (!dir.exists()) {
		if (sParentPath.isEmpty())
			sParentPath = QDir::cleanPath(dir.absolutePath());
		sMsg = i18n("The requested parent directory (%1) does not exist",
			sParentPath);
		return fail(sMsg, pError);
	}
	
	// Never overwrite an existing project
	if (dir.exists(sDirName + QStringLiteral("/cscope.proj"))) {
		sMsg = i18n("The directory %1/%2 already contains a project",
			dir.canonicalPath(), sDirName);
		return fail(sMsg, pError);
	}

	// Try to create the project's directory, unless it exists
	if (dir.exists(sDirName))
		qCDebug(lcProject) << "using the existing directory" << sDirName;
	else
		dir.mkdir(sDirName);
	if (!dir.cd(sDirName)) {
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
 * Looks for an existing project in the directory chosen for a new one.
 * This is the directory that create() would make, or the given path itself. For
 * a hidden .cscope directory, both are the same.
 * @param	sName	The name of the new project
 * @param	sPath	The path chosen for the new project, as for create()
 * @return	The directory of the existing project, or an empty string if there
 *			is none
 */
QString ProjectManager::findProject(const QString& sName, const QString& sPath)
{
	const QDir dir(sPath);
	QStringList slDirs(dir.path());
	
	if (dir.dirName() != QLatin1String(".cscope"))
		slDirs.prepend(dir.filePath(sName));
	
	for (const QString& sDir : std::as_const(slDirs)) {
		const QDir dirProj(sDir);
		if (QFileInfo(dirProj.filePath(QStringLiteral("cscope.proj"))).isFile())
			return QDir::cleanPath(dirProj.absolutePath());
	}
	
	return QString();
}

/**
 * Checks whether a project can be opened. Does not change the project or the
 * current one.
 * @param	sProjDir	The project's directory
 * @return	false if the project file is damaged or incompatible
 */
bool ProjectManager::canOpen(const QString& sProjDir)
{
	Project proj;
	return proj.open(sProjDir);
}

/**
 * Makes a project with a damaged or incompatible project file usable again.
 * The old file is kept as 'cscope.proj.bak' (or '.bak2' and so on, if there is
 * such a file), and is put back on failure. Other files are not touched.
 * @param	sProjDir	The project's directory
 * @param	sName		The project's name
 * @param	opt			Project options
 * @param	bKeep		true to use the name and the options only for entries
 *						missing in the file, false to write a new file
 * @param	pError		If not null, receives a message for the user on
 *						failure
 * @return	true if successful, false otherwise
 */
bool ProjectManager::repair(const QString& sProjDir, const QString& sName,
	const ProjectBase::Options& opt, bool bKeep, QString* pError)
{
	const QString sFile = sProjDir + QStringLiteral("/cscope.proj");
	const QString sPrefix = sFile + QStringLiteral(".bak");
	QString sBackup = sPrefix;
	bool bResult;
	
	// Save the old file, without replacing earlier copies
	for (int i = 2; QFileInfo::exists(sBackup); i++)
		sBackup = sPrefix + QString::number(i);
	bResult = bKeep ? QFile::copy(sFile, sBackup) :
		QFile::rename(sFile, sBackup);
	if (!bResult)
		return fail(i18n("Failed to back up the project file (%1)", sFile), pError);
	
	// Write the file, and make sure that it is usable now
	bResult = bKeep ? Project::repair(sName, sProjDir, opt) :
		Project::create(sName, sProjDir, opt);
	if (!bResult || !canOpen(sProjDir)) {
		QFile::remove(sFile);
		if (!QFile::rename(sBackup, sFile))
			qCWarning(lcProject) << "the old project file is in" << sBackup;
		return fail(i18n("Failed to write the project file (%1)", sFile), pError);
	}
	
	qCDebug(lcProject) << (bKeep ? "repaired" : "re-created") << sFile
		<< "old file" << sBackup;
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
 * @param	pError		Left empty for a file that is not a cross-reference
 *						database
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
