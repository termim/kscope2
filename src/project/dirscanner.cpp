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

#include <QFileInfo>
#include "project/dirscanner.h"

Q_LOGGING_CATEGORY(lcScan, "kscope.project.scan", QtInfoMsg)

/**
 * Class constructor.
 * @param	pParent	The parent object
 */
DirScanner::DirScanner(QObject* pParent) : QThread(pParent)
{
}

/**
 * Class destructor.
 * Stops a running scan and waits for the thread, so that deleting the object
 * while it scans is safe.
 */
DirScanner::~DirScanner()
{
	cancel();
	wait();
}

/**
 * Begins a new search for source files.
 * Invokes the search thread on a given directory. The search may be either
 * recursive (i.e., the search will descend to each sub-directory) or flat
 * (will search the given directory only.)
 * @param	sDir		The name of the directory to search
 * @param	sNameFilter	Space- or semicolon-separated file-name patterns (the
 *						project's file types, e.g. "*.c *.h")
 * @param	bRecursive	true to descend into sub-directories, false otherwise
 * @param	setExisting	Absolute paths of files to leave out of the results
 */
void DirScanner::start(const QString& sDir, const QString& sNameFilter,
	bool bRecursive, const QSet<QString>& setExisting)
{
	if (isRunning()) {
		qCWarning(lcScan) << "scan already running, ignoring request for"
			<< sDir;
		return;
	}
	
	// Initialise the search parameters (spaces and semicolons separate the
	// patterns of the filter)
	m_dir = QDir(sDir);
	m_slNameFilters = QDir::nameFiltersFromString(sNameFilter);
	m_slNameFilters.removeAll(QString());
	m_setExisting = setExisting;
	m_bCancel = false;
	m_bRecursive = bRecursive;
	m_bCheck = false;
	m_slFiles.clear();
	m_slMissing.clear();
	m_setScanned.clear();

	qCDebug(lcScan) << "scan" << sDir << m_slNameFilters
		<< (bRecursive ? "recursive" : "flat") << "existing"
		<< setExisting.count();
	
	// Invoke the thread
	QThread::start();
}

/**
 * Begins a comparison of a file list with the disk.
 * Finds listed files that do not exist (see getMissing()), and files in the
 * source root and its sub-directories that are not listed (see getFiles()).
 * Unlike start(), the case of the file-name patterns matters, since "*.c" and
 * "*.C" are two file types of a project.
 * @param	sProjDir	The project directory (cscope resolves relative entries
 *						against it)
 * @param	sRoot		The source root of the project
 * @param	sNameFilter	Space- or semicolon-separated file-name patterns (if
 *						empty, only missing files are searched)
 * @param	slListed	The entries of the file list
 * @param	sDir		The absolute path of a directory, to find only files in it and
 *						its sub-directories, or empty for the whole list and the
 *						source root
 */
void DirScanner::check(const QString& sProjDir, const QString& sRoot,
	const QString& sNameFilter, const QStringList& slListed, const QString& sDir)
{
	if (isRunning()) {
		qCWarning(lcScan) << "scan already running, ignoring check of"
			<< sRoot;
		return;
	}
	
	// Initialise the search parameters
	m_sCheckDir = sDir.isEmpty() ? QString() : QDir::cleanPath(sDir);
	m_dir = QDir(m_sCheckDir.isEmpty() ? sRoot : m_sCheckDir);
	m_sProjDir = sProjDir;
	m_sRoot = sRoot;
	m_slListed = slListed;
	m_slNameFilters = QDir::nameFiltersFromString(sNameFilter);
	m_slNameFilters.removeAll(QString());
	m_bCancel = false;
	m_bRecursive = true;
	m_bCheck = true;
	m_setExisting.clear();
	m_setScanned.clear();
	m_slFiles.clear();
	m_slMissing.clear();

	qCDebug(lcScan) << "check" << sRoot << "directory" << m_sCheckDir
		<< m_slNameFilters << "listed" << slListed.count();
	
	// Invoke the thread
	QThread::start();
}

/**
 * Determines whether the file of an entry in the file list does not exist.
 * An entry whose real path is unknown is not reported as missing.
 * @param	sEntry		The entry, as it is written in the list
 * @param	sProjDir	The project directory
 * @param	sRoot		The source root of the project
 * @return	true if the file does not exist, false otherwise
 */
bool DirScanner::isMissing(const QString& sEntry, const QString& sProjDir,
	const QString& sRoot)
{
	// Bytes that are not UTF-8 were replaced when the list was read
	if (sEntry.isEmpty() || sEntry.contains(QChar(QChar::ReplacementCharacter)))
		return false;
	
	return listedPath(sEntry, sProjDir, sRoot).isEmpty();
}

/**
 * Finds the entries in the file list that stand for files which cscope could not
 * find. Cscope may print a path in another form than the list has it, so clean
 * absolute paths are compared. Only the reported files are tested on the disk.
 * @param	slListed	The entries of the file list
 * @param	slReported	The paths that cscope has reported (relative ones belong to
 *						the project directory, where cscope runs)
 * @param	sProjDir	The project directory
 * @param	sRoot		The source root of the project
 * @param	pUnmatched	If not null, receives the reported paths that give no
 *						missing entry, such as those of unreadable files
 * @return	The missing entries, as they are written in the list and in its order
 */
QStringList DirScanner::missingEntries(const QStringList& slListed,
	const QStringList& slReported, const QString& sProjDir, const QString& sRoot,
	QStringList* pUnmatched)
{
	const auto reportedPath = [&sProjDir](const QString& sPath) {
		return QDir::cleanPath(sPath.startsWith('/') ? sPath :
			sProjDir + '/' + sPath);
	};
	QSet<QString> setReported, setMatched, setFound;
	QStringList slMissing, slUnmatched;
	
	for (const QString& sPath : slReported)
		setReported.insert(reportedPath(sPath));
	
	for (const QString& sEntry : slListed) {
		// The first path is the one that cscope uses
		const QString sPath = QDir::cleanPath(
			possiblePaths(sEntry, sProjDir, sRoot).value(0));
		if (!setReported.contains(sPath) || setFound.contains(sEntry) ||
			!isMissing(sEntry, sProjDir, sRoot)) {
			continue;
		}
		
		setMatched.insert(sPath);
		setFound.insert(sEntry);
		slMissing.append(sEntry);
	}
	
	for (const QString& sPath : slReported) {
		if (!setMatched.contains(reportedPath(sPath)))
			slUnmatched.append(sPath);
	}
	
	// Cscope reports a file again if it is listed twice
	slUnmatched.removeDuplicates();
	
	qCDebug(lcScan) << "files reported by cscope:" << slReported.count()
		<< "missing entries" << slMissing.count() << "unmatched"
		<< slUnmatched.count();
	if (pUnmatched)
		*pUnmatched = slUnmatched;
	
	return slMissing;
}

/**
 * Begins a scan of files on the directory associated with this object.
 * Note that this function is synchronous: it returns when the scan ends.
 */
void DirScanner::run()
{
	int nFiles = 0;
	
	if (m_bCheck)
		checkListed();
	
	// A check without file types or a source root looks for missing files only
	// (an empty QDir is the current directory)
	if (!m_bCheck || (!m_slNameFilters.isEmpty() && !m_sRoot.isEmpty() &&
		m_dir.exists())) {
		nFiles = scanDir(m_dir);
	}
	if (m_bCheck && m_bCancel)
		nFiles = -1;
	m_setScanned.clear();
	
	qCDebug(lcScan) << "scan done:" << nFiles << "files"
		<< (m_bCancel ? "(cancelled)" : "");
	emit scanDone(nFiles);
}

/**
 * Lists the paths that an entry in the file list can stand for.
 * Like cscope, accepts a path in double quotes, with a backslash before quotes
 * and backslashes in it. A relative path is looked up in the project directory,
 * as cscope does, and then in the source root, as KScope does.
 * @param	sEntry		The entry, as it is written in the list
 * @param	sProjDir	The project directory
 * @param	sRoot		The source root of the project
 * @return	The paths, in the order of the search
 */
QStringList DirScanner::possiblePaths(const QString& sEntry,
	const QString& sProjDir, const QString& sRoot)
{
	QString sPath = sEntry;
	
	if (sEntry.size() >= 2 && sEntry.startsWith('"') && sEntry.endsWith('"')) {
		const QString sQuoted = sEntry.mid(1, sEntry.size() - 2);
		sPath.clear();
		for (qsizetype i = 0; i < sQuoted.size(); i++) {
			if (sQuoted[i] == '\\' && i + 1 < sQuoted.size() &&
				(sQuoted[i + 1] == '"' || sQuoted[i + 1] == '\\')) {
				i++;
			}
			sPath += sQuoted[i];
		}
	}
	
	if (sPath.isEmpty())
		return QStringList();
	
	if (sPath.startsWith('/'))
		return QStringList{sPath};
	
	QStringList slPaths;
	for (const QString& sDir : {sProjDir, sRoot}) {
		if (!sDir.isEmpty())
			slPaths.append(sDir + '/' + sPath);
	}
	
	return slPaths;
}

/**
 * Finds the file of an entry in the file list.
 * @param	sEntry		The entry, as it is written in the list
 * @param	sProjDir	The project directory
 * @param	sRoot		The source root of the project
 * @return	The path of the existing file, or an empty string if there is none
 */
QString DirScanner::listedPath(const QString& sEntry, const QString& sProjDir,
	const QString& sRoot)
{
	const QStringList slPaths = possiblePaths(sEntry, sProjDir, sRoot);
	for (const QString& sPath : slPaths) {
		if (QFileInfo::exists(sPath))
			return sPath;
	}
	
	return QString();
}

/**
 * Determines whether an entry in the file list belongs to the directory of the
 * check. The file does not need to exist.
 * @param	sEntry	The entry, as it is written in the list
 * @return	true if the entry stands for a path below the directory, or if the
 *			whole list is checked, false otherwise
 */
bool DirScanner::isBelow(const QString& sEntry) const
{
	if (m_sCheckDir.isEmpty())
		return true;
	
	// The path of the top directory already ends with a slash
	const QString sPrefix = m_sCheckDir.endsWith('/') ? m_sCheckDir :
		m_sCheckDir + '/';
	const QStringList slPaths = possiblePaths(sEntry, m_sProjDir, m_sRoot);
	for (const QString& sPath : slPaths) {
		if (QDir::cleanPath(sPath).startsWith(sPrefix))
			return true;
	}
	
	return false;
}

/**
 * Tests each entry of the file list on the disk.
 * Missing files are added to m_slMissing, if they belong to the directory of the
 * check. The names of the others are added to m_setExisting, so that scanDir()
 * does not report them as new files. These are needed from all directories, since
 * a file can be listed under another name.
 */
void DirScanner::checkListed()
{
	// Show the progress window with its Cancel button before the first file is
	// tested, and also if no directory is scanned
	emit progress(0);
	
	for (const QString& sEntry : m_slListed) {
		if (m_bCancel)
			return;
		
		if (isMissing(sEntry, m_sProjDir, m_sRoot)) {
			if (isBelow(sEntry)) {
				qCDebug(lcScan) << "missing" << sEntry;
				m_slMissing.append(sEntry);
			}
			continue;
		}
		
		m_setExisting.insert(sEntry);
		const QString sPath = listedPath(sEntry, m_sProjDir, m_sRoot);
		if (!sPath.isEmpty())
			m_setExisting.insert(QFileInfo(sPath).canonicalFilePath());
	}
	
	qCDebug(lcScan) << "missing files:" << m_slMissing.count();
}

/**
 * Recursively scans a directory for a files matching the current filter.
 * @param	dir	A directory object set to the folder from which files are
 *			added
 * @return	The total number of files added (-1 if cancelled)
 */
int DirScanner::scanDir(QDir& dir)
{
	QString sCanon;
	QStringList slDirFiles, slDirs;
	QString sFile;
	int nFiles = 0;

	if (m_bCancel)
		return -1;
		
	// Make sure this directory has not been previously visited (e.g., through a
	// symbolic link)
	sCanon = dir.canonicalPath();
	if (m_setScanned.contains(sCanon))
		return 0;
	
	m_setScanned.insert(sCanon);
	
	// Add all files in this directory, sorted by name, ignoring case
	QDir::Filters filters = QDir::Files;
	if (m_bCheck)
		filters |= QDir::CaseSensitive;
	slDirFiles = dir.entryList(m_slNameFilters, filters,
		QDir::Name | QDir::IgnoreCase);
	for (const QString& sName : slDirFiles) {
		if (m_bCancel)
			return -1;

		sFile = dir.absolutePath() + "/" + sName;

		// Make sure an entry for this file does not exist
		if (m_setExisting.contains(sFile))
			continue;

		// A check also leaves out other names of a known file
		if (m_bCheck) {
			const QString sCanonFile = QFileInfo(sFile).canonicalFilePath();
			// The path is empty if the file was deleted meanwhile
			if (sCanonFile.isEmpty() || m_setExisting.contains(sCanonFile))
				continue;
			m_setExisting.insert(sCanonFile);
		}

		m_slFiles.append(sFile);
		nFiles++;
	}

	qCDebug(lcScan) << "directory" << sCanon << "files" << nFiles;
	emit progress(nFiles);
	
	// Recurse into sub-directories, if requested
	if (!m_bRecursive)
		return nFiles;

	slDirs = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot,
		QDir::Name | QDir::IgnoreCase);

	// Iterate the list of sub-directories
	for (const QString& sName : slDirs) {
		if (m_bCancel)
			return -1;
			
		// Add the files in each sub-directory
		QDir dirSub(dir);
		if (dirSub.cd(sName))
			nFiles += scanDir(dirSub);
	}

	return nFiles;
}
