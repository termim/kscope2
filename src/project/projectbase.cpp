/***************************************************************************
 *
 * Copyright (C) 2007 Elad Lahav (elad_lahav@users.sourceforge.net)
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

#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>
#include "project/projectbase.h"
#include "frontends/cscopefrontend.h"

Q_LOGGING_CATEGORY(lcProject, "kscope.project", QtInfoMsg)

/** The default system profile is "Fast" (KScopeConfig::s_cpDef). */
bool ProjectBase::s_bFastProfile = true;

ProjectBase::ProjectBase()
{
}

ProjectBase::~ProjectBase()
{
}

/**
 * Opens a temporary project based on an existing cscope.out file.
 * A file that is not a cross-reference database is no error to show (it may be
 * a source file), so pError is left untouched in that case.
 * @param	sPath	The full path of the cscope.out file
 * @param	pError	Unused (kept for the common interface with Project)
 * @return	true if successful, false otherwise
 */
bool ProjectBase::open(const QString& sPath, QString* pError)
{
	QFileInfo fi(sPath);
	
	Q_UNUSED(pError);
		
	// Make sure the file exists, and that is is a cross-reference file
	if (!fi.exists() || !isCscopeOut(fi.absoluteFilePath())) {
		qCWarning(lcProject) << "not a cscope.out file:" << sPath;
		return false;
	}
		
	// Set the project's directory
	m_dir = fi.absolutePath();
	
	// Set the name of the project to be the full path of the file
	m_sName = fi.absoluteFilePath();
	
	// Initialise project options (assume source root is the folder holding the
	// cscope.out file)
	getDefOptions(m_opt);
	m_opt.sSrcRootPath = m_dir.absolutePath();
	
	// A temporary project passes no -k/-q/-c/-D flags to Cscope
	m_nArgs = 0;
	
	qCDebug(lcProject) << "temporary project" << m_sName;
	return true;
}

/**
 * Determines if the cscope.out file for this project exists.
 * @return	true if the database exists, false otherwise
 */
bool ProjectBase::dbExists()
{
	return m_dir.exists("cscope.out");
}

void ProjectBase::getOptions(Options& opt) const
{
	getDefOptions(opt);
}

void ProjectBase::getMakeParams(QString& sCmd, QString& sDir) const
{
	sCmd = "make";
	sDir = getSourceRoot();
}

/**
 * Fills a structure with default properties for a new project.
 * Default properties are partly based on the system profile.
 * @param	opt	The structure to fill
 */
void ProjectBase::getDefOptions(Options& opt)
{
	// Set default source path to file-system root
	opt.sSrcRootPath = "/";
	
	// Initialise MIME-type list
	opt.slFileTypes.append("*.c");
	opt.slFileTypes.append("*.h");

	// Set other options
	opt.bKernel = DEF_IS_KERNEL;
	opt.bInvIndex = DEF_INV_INDEX;
	opt.bNoCompress = DEF_NO_COMPRESS;
	opt.bSlowPathDef = DEF_SLOW_PATH;
	opt.nACMinChars = DEF_AC_MIN_CHARS;
	opt.nACDelay = DEF_AC_DELAY;
	opt.nACMaxEntries = DEF_AC_MAX_ENTRIES;
	opt.nTabWidth = DEF_TAB_WIDTH;
	
	// Set profile-dependant options
	if (s_bFastProfile) {
		opt.nAutoRebuildTime = 10;
		opt.bACEnabled = true;
	}
	else {
		opt.nAutoRebuildTime = -1;
		opt.bACEnabled = false;
	}
}
	
/**
 * Selects the system-profile dependent defaults used by getDefOptions().
 * Called by the application from its configuration (the project module does
 * not read the global configuration itself).
 * @param	bFast	true for the "Fast" profile, false for "Slow"
 */
void ProjectBase::setFastProfileDefaults(bool bFast)
{
	s_bFastProfile = bFast;
	qCDebug(lcProject) << "default profile:" << (bFast ? "fast" : "slow");
}

void ProjectBase::initOptions()
{
	// Load the options
	getOptions(m_opt);

	// Create the argument list for invoking Cscope
	m_nArgs = 0;
	if (m_opt.bKernel)
		m_nArgs |= CscopeFrontend::Kernel;
	if (m_opt.bInvIndex)
		m_nArgs |= CscopeFrontend::InvIndex;
	if (m_opt.bNoCompress)
		m_nArgs |= CscopeFrontend::NoCompression;
	if (m_opt.bSlowPathDef)
		m_nArgs |= CscopeFrontend::SlowPathDef;
	
	qCDebug(lcProject) << "cscope args" << m_nArgs;
}

/**
 * Determines if the given file is a Cscope cross-reference database.
 * @param	sPath	The full path of the file to check
 * @return	true if the given file is a cscope.out file, false otherwise
 */
bool ProjectBase::isCscopeOut(const QString& sPath)
{
	// Accepts what sscanf("cscope %d %s") == 2 accepts: the literal
	// "cscope", an optionally signed number (leading whitespace allowed), then
	// at least one non-space character after optional whitespace (possessive
	// \d++ so "cscope 15" without a path is rejected)
	static const QRegularExpression reHeader(
		QStringLiteral("^cscope\\s*[-+]?\\d++\\s*\\S"));
	QFile file(sPath);
	QString sLine;

	// Try to open the file
	if (!file.open(QIODevice::ReadOnly))
		return false;
		
	// Check if the first line matches the expected format
	sLine = QTextStream(&file).readLine();
	return reHeader.match(sLine).hasMatch();
}

/**
 * Fills a list object with all files in the project.
 * List items are created by reading and parsing all file name entries from
 * the project's 'cscope.files' file.
 * Note that the file may contain option lines, beginning with a dash. These
 * should be ignored.
 * @param	pList	Pointer to the object to fill
 */
bool ProjectBase::loadFileList(FileListTarget* pList)
{
	QString sFilePath;
	QFile file;
	
	// Make sure the file exists
	if (!m_dir.exists("cscope.files"))
		return false;
	
	// Open the file
	file.setFileName(m_dir.absolutePath() + "/cscope.files");
	if (!file.open(QIODevice::ReadOnly))
		return false;

	// Read all file names from the file
	QTextStream str(&file);
	while (!(sFilePath = str.readLine()).isNull()) {
		// Skip option lines
		if (sFilePath.startsWith('-'))
			continue;

		// Set the new list item
		pList->addItem(sFilePath);
	}

	file.close();
	return true;
}

/**
 * Shortens a file path for display.
 * Only a leading root directory is removed, so paths outside the root stay
 * absolute. Nothing is removed if the root is the file system's root.
 * @param	sPath	The path of a file
 * @param	sRoot	The source root (may be empty)
 * @return	The path relative to the root, or sPath if it is not under the root
 */
QString ProjectBase::relativePath(const QString& sPath, const QString& sRoot)
{
	if (sRoot.isEmpty())
		return sPath;

	const QString sPrefix = QDir::cleanPath(sRoot) + '/';

	// The prefix is "//" for the file system's root
	if (sPrefix == QLatin1String("//") || !sPath.startsWith(sPrefix))
		return sPath;

	return sPath.mid(sPrefix.size());
}

/**
 * Resolves a file path that may be relative to the source root.
 * @param	sPath	The path of a file
 * @param	sRoot	The source root (may be empty)
 * @return	The absolute path, or sPath if it is empty, already absolute, or if
 *			there is no root
 */
QString ProjectBase::absolutePath(const QString& sPath, const QString& sRoot)
{
	if (sPath.isEmpty() || sPath.startsWith('/') || sRoot.isEmpty())
		return sPath;

	return QDir::cleanPath(sRoot + '/' + sPath);
}

/**
 * Determines whether a directory is the user's home directory or contains it.
 * Such a source root is too large to search it without a request of the user.
 * @param	sRoot	The path of the directory
 * @return	true for the home directory and all directories above it, false
 *			otherwise, and if the directory does not exist
 */
bool ProjectBase::containsHome(const QString& sRoot)
{
	// An empty QDir is the current directory
	if (sRoot.isEmpty())
		return false;

	const QString sDir = QDir(sRoot).canonicalPath();
	const QString sHome = QDir(QDir::homePath()).canonicalPath();
	if (sDir.isEmpty() || sHome.isEmpty())
		return false;

	return sDir == QLatin1String("/") || sDir == sHome ||
		sHome.startsWith(sDir + '/');
}
