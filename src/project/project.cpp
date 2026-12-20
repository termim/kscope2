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

#include <QSaveFile>
#include <QSet>
#include <QTextStream>
#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>
#include "project/project.h"
#include "config/configutil.h"
#include "frontends/cscopetool.h"

#define PROJECT_CONFIG_VER 2

namespace
{

/*
 * cscope.proj is read and written with the typed functions of KF6 KConfig,
 * which understand the files of KScope 1.6. Only FileTypes needs care: its
 * items are separated by spaces, so it is not a KConfig list.
 */

/**
 * @param	pConf	The project's configuration object
 * @return	The group without a name, written before the first [group]
 *			header
 */
KConfigGroup versionGroup(KConfig* pConf)
{
	return KConfigGroup(pConf, QString());
}

/**
 * Reads a list of the session, without empty entries.
 * @param	grp		The group to read from
 * @param	pKey	The entry key
 * @return	The list (empty if the key is missing or empty)
 */
QStringList readSessionList(const KConfigGroup& grp, const char* pKey)
{
	QStringList sl = grp.readEntry(pKey, QStringList());
	
	sl.removeAll(QString());
	return sl;
}

} // namespace

inline void flListFromStringList(FileLocationList& fll, const QStringList& sl)
{
	QStringList::ConstIterator itr;
	QString sPath;
	uint nLine, nCol;

	// Transform the string into a list of file locations
	for (itr = sl.begin(); itr != sl.end(); ++itr) {
		sPath = (*itr).section(':', 0, 0);
		nLine = (*itr).section(':', 1, 1).toUInt();
		nCol = (*itr).section(':', 2, 2).toUInt();
		fll.append(new FileLocation(sPath, nLine, nCol));
	}
}

inline void stringListFromFlList(QStringList& sl, const FileLocationList& fll)
{
	QString sLoc;

	sl.clear();
	
	// Turn the object list into a string list, so that it can be written in
	// the configuration file
	for (const FileLocation* pLoc : fll) {
		sLoc = "";
		QTextStream(&sLoc) << pLoc->m_sPath << ":" << pLoc->m_nLine << ":" 
				<< pLoc->m_nCol;
		sl.append(sLoc);
	}
}

/**
 */
Project::Project() : ProjectBase(),
	m_pConf(NULL)
{
}

/**
 */
Project::~Project()
{
	close();
}

/**
 */
bool Project::open(const QString& sPath, QString* pError)
{
	QString sConfFile;
	Options opt;
	
	// Associate the object with the project directory
	m_dir.setPath(sPath);
	if (!m_dir.exists()) {
		qCWarning(lcProject) << "project directory does not exist:" << sPath;
		if (pError)
			*pError = i18n("Project directory does not exist");
		return false;
	}
	
	// Initialise the file-list file object
	m_fiFileList.setFileName(sPath + "/cscope.files");

	// Open the configuration files
	m_pConf = new KConfig(sPath + "/cscope.proj", KConfig::SimpleConfig);

	// Verify the configuration file's version is compatible
	if (versionGroup(m_pConf).readEntry("Version", 0u) !=
		PROJECT_CONFIG_VER) {
		qCWarning(lcProject) << "incompatible project version:" << sPath;
		if (pError) {
			*pError = i18n("Your project is not compatible with this "
				"version of KScope2.\nPlease re-create the project.");
		}
		return false;
	}
	
	// Get the project name (an empty name is accepted; only a missing key
	// is an error)
	KConfigGroup grp(m_pConf, QStringLiteral("Project"));
	if (!grp.hasKey("Name")) {
		qCWarning(lcProject) << "no project name in" << sPath;
		if (pError)
			*pError = i18n("Cannot read project name");
		return false;
	}
	m_sName = grp.readEntry("Name", QString());
	
	// Get stored options
	initOptions();
	
	// Set default make values for new projects (overriden in loadSession(), 
	// which is not called for new projects)
	m_sMakeRoot = getSourceRoot();
	m_sMakeCmd = "make";
	
	qCDebug(lcProject) << "opened" << sPath << "name" << m_sName;
	return true;
}

/**
 */
void Project::close()
{
	if (m_pConf) {
		if (!syncConfig(m_pConf))
			qCWarning(lcProject) << "failed to write" << m_pConf->name();
		delete m_pConf;
		m_pConf = nullptr;
		qCDebug(lcProject) << "closed" << m_dir.absolutePath();
	}

	m_fiFileList.close();
}

/**
 * Returns a semi-colon separated list of the file types included in the
 * current project.
 */
QString Project::getFileTypes() const
{
	return KConfigGroup(m_pConf, QStringLiteral("Project")).readEntry(
		"FileTypes", QString());
}

/**
 * Reads the project's options from the configuration file.
 * @param	opt	A structure to fill with the read options
 */
void Project::getOptions(Options& opt) const
{
	// Get project properties
	KConfigGroup grp(m_pConf, QStringLiteral("Project"));
	opt.sSrcRootPath = grp.readEntry("RootPath", QStringLiteral("/"));
	opt.slFileTypes = grp.readEntry("FileTypes", QString()).split(
		QLatin1Char(' '), Qt::SkipEmptyParts);
	opt.bKernel = grp.readEntry("Kernel", DEF_IS_KERNEL);
	opt.bInvIndex = grp.readEntry("InvIndex", DEF_INV_INDEX);
	opt.bNoCompress = grp.readEntry("NoCompress", DEF_NO_COMPRESS);
	opt.bSlowPathDef = grp.readEntry("SlowPathDef", DEF_SLOW_PATH);
	opt.nAutoRebuildTime = grp.readEntry("AutoRebuildTime", 0);
	opt.nTabWidth = grp.readEntry("TabWidth", 0u);
	
	// A present but empty value reads as empty (no extra ctags arguments);
	// only a missing key gives the default command
	opt.sCtagsCmd = grp.readEntry("CtagsCommand",
		QStringLiteral(DEF_CTAGS_COMMAND));
	if (opt.sCtagsCmd == QLatin1String(OLD_DEF_CTAGS_COMMAND)) {
		qCDebug(lcProject) << "ctags command of KScope 1.6 replaced by the"
			"current default";
		opt.sCtagsCmd = QStringLiteral(DEF_CTAGS_COMMAND);
	}
			
	// Get auto-completion options
	KConfigGroup grpAC(m_pConf, QStringLiteral("AutoCompletion"));
	opt.bACEnabled = grpAC.readEntry("Enabled", false);
	opt.nACMinChars = grpAC.readEntry("MinChars", uint(DEF_AC_MIN_CHARS));
	opt.nACDelay = grpAC.readEntry("Delay", uint(DEF_AC_DELAY));
	opt.nACMaxEntries = grpAC.readEntry("MaxEntries",
		uint(DEF_AC_MAX_ENTRIES));
}

/**
 * Sets project options.
 * @param	opt	A structure containing the new parameters to set
 */
void Project::setOptions(const Options& opt)
{
	// Write the options to the configuration nfile
	writeOptions(m_pConf, opt);
				
	// Update project parameters
	initOptions();
	qCDebug(lcProject) << "options updated";
}

/**
 */
void Project::loadSession(Session& sess)
{
	KConfigGroup grp(m_pConf, QStringLiteral("Session"));
	
	// Read the list of open file locations
	flListFromStringList(sess.fllOpenFiles,
		readSessionList(grp, "OpenFiles"));
	
	// Get the path of the last viewed file
	sess.sLastFile = grp.readEntry("LastOpenFile", QString());
	
	// Read the lists of locked query files and call-tree/graph files
	sess.slQueryFiles = readSessionList(grp, "QueryFiles");
	sess.slCallTreeFiles = readSessionList(grp, "CallTreeFiles");
	sess.slClassTreeFiles = readSessionList(grp, "ClassTreeFiles");
	
	// Read the list of bookmarks
	flListFromStringList(sess.fllBookmarks,
		readSessionList(grp, "Bookmarks"));
	
	// Read make-related information
	sess.sMakeCmd = grp.readEntry("MakeCommand", QStringLiteral("make"));
	sess.sMakeRoot = grp.readEntry("MakeRoot", getSourceRoot());
	
	qCDebug(lcProject) << "session loaded: open files" << sess.fllOpenFiles.count()
		<< "bookmarks" << sess.fllBookmarks.count() << "query files"
		<< sess.slQueryFiles.count() << "call-tree files"
		<< sess.slCallTreeFiles.count() << "class-tree files"
		<< sess.slClassTreeFiles.count();
	
	// Cache make values
	m_sMakeCmd = sess.sMakeCmd;
	m_sMakeRoot = sess.sMakeRoot;
}

/**
 * Saves session-related information in the project's configuration file.
 * @param	sess	Session parameters
 */
void Project::storeSession(const Session& sess)
{
	QStringList slEntry;
	KConfigGroup grp(m_pConf, QStringLiteral("Session"));
	
	// Write the list of open file locations
	stringListFromFlList(slEntry, sess.fllOpenFiles);
	grp.writeEntry("OpenFiles", slEntry);
	
	// Write the path of the last viewed file
	grp.writeEntry("LastOpenFile", sess.sLastFile);
	
	// Write the lists of locked query files and call-tree/graph files
	grp.writeEntry("QueryFiles", sess.slQueryFiles);
	grp.writeEntry("CallTreeFiles", sess.slCallTreeFiles);
	
	// Projects without class trees keep the file of older versions
	if (sess.slClassTreeFiles.isEmpty())
		grp.deleteEntry("ClassTreeFiles");
	else
		grp.writeEntry("ClassTreeFiles", sess.slClassTreeFiles);
	
	// Write the list of bookmarks
	stringListFromFlList(slEntry, sess.fllBookmarks);
	grp.writeEntry("Bookmarks", slEntry);
	
	// Write make-related information
	// Be careful not to write empty strings, as they may occur if the make
	// dialogue was not invoked during this session
	if (!sess.sMakeCmd.isEmpty())
		grp.writeEntry("MakeCommand", sess.sMakeCmd);
	if (!sess.sMakeRoot.isEmpty())
		grp.writeEntry("MakeRoot", sess.sMakeRoot);
	
	qCDebug(lcProject) << "session stored: open files" << sess.fllOpenFiles.count()
		<< "bookmarks" << sess.fllBookmarks.count() << "query files"
		<< sess.slQueryFiles.count() << "call-tree files"
		<< sess.slCallTreeFiles.count() << "class-tree files"
		<< sess.slClassTreeFiles.count();
}

/**
 * Fills a list object with all files in the project.
 * List items are created by reading and parsing all file name entries from
 * the project's 'cscope.files' file.
 * Note that the file may contain option lines, beginning with a dash. These
 * should be ignored.
 * @param	pList	Pointer to the object to fill
 */
bool Project::loadFileList(FileListTarget* pList)
{
	QString sFilePath;
	
	int nFiles = 0;
	
	// Open the 'cscope.files' file
	if (!m_fiFileList.open(QIODevice::ReadOnly)) {
		qCDebug(lcProject) << "cannot read" << m_fiFileList.fileName();
		return false;
	}

	// Read all file names from the file
	QTextStream str(&m_fiFileList);
	while (!(sFilePath = str.readLine()).isNull()) {
		// Skip option lines
		if (sFilePath.startsWith('-'))
			continue;

		// Set the new list item
		pList->addItem(sFilePath);
		nFiles++;
	}

	m_fiFileList.close();
	qCDebug(lcProject) << "file list loaded:" << nFiles << "files";
	return true;
}

/**
 * Writes all file entries in a list view widget to the project's
 * 'cscope.files' file (replacing current file contents.)
 * @param	pList	Pointer to the object from which to take the new entries
 */
bool Project::storeFileList(FileListSource* pList)
{
	QString sFilePath;
	
	int nFiles = 0;
	
	// Open the 'cscope.files' file
	if (!m_fiFileList.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		qCWarning(lcProject) << "cannot write" << m_fiFileList.fileName()
			<< m_fiFileList.errorString();
		return false;
	}

	QTextStream str(&m_fiFileList);

	// Write all file names
	if (pList->firstItem(sFilePath)) {
		do {
			str << sFilePath << "\n";
			nFiles++;
		} while (pList->nextItem(sFilePath));
	}

	// Qt 6 streams buffer their output: write it before closing the file
	str.flush();
	m_fiFileList.close();
	qCDebug(lcProject) << "file list stored:" << nFiles << "files";
	return true;
}

/**
 * Adds a single file to the file list.
 * @param	sPath	The path of the file to add
 * @return	true if successful, false otherwise
 */
bool Project::addFile(const QString& sPath)
{
	// Open the 'cscope.files' file
	if (!m_fiFileList.open(QIODevice::WriteOnly | QIODevice::Append)) {
		qCWarning(lcProject) << "cannot append to" << m_fiFileList.fileName()
			<< m_fiFileList.errorString();
		return false;
	}
	
	// Write the file path
	QTextStream str(&m_fiFileList);
	str << sPath << "\n";

	// Qt 6 streams buffer their output: write it before closing the file
	str.flush();
	m_fiFileList.close();
	return true;	
}

/**
 * Removes entries from the file list and adds new ones.
 * Unlike storeFileList(), keeps the option lines and the bytes of all other
 * entries. The old file stays complete if writing fails.
 * @param	slRemove	The entries to remove, as loadFileList() gives them
 * @param	slAdd		The paths to add (listed ones are skipped)
 * @return	true if successful, false otherwise
 */
bool Project::updateFileList(const QStringList& slRemove,
	const QStringList& slAdd)
{
	const QSet<QString> setRemove(slRemove.begin(), slRemove.end());
	QSet<QString> setListed;
	QByteArray data;
	int nRemoved = 0, nAdded = 0;
	
	if (slRemove.isEmpty() && slAdd.isEmpty())
		return true;
	
	// Read the current list
	if (!m_fiFileList.open(QIODevice::ReadOnly)) {
		qCWarning(lcProject) << "cannot read" << m_fiFileList.fileName()
			<< m_fiFileList.errorString();
		return false;
	}
	QList<QByteArray> listLines = m_fiFileList.readAll().split('\n');
	m_fiFileList.close();
	
	// No line follows the final newline
	if (listLines.last().isEmpty())
		listLines.removeLast();
	
	// Copy the lines to keep
	for (const QByteArray& line : std::as_const(listLines)) {
		if (!line.startsWith('-')) {
			const QString sEntry = QString::fromUtf8(
				line.endsWith('\r') ? line.chopped(1) : line);
			if (setRemove.contains(sEntry)) {
				nRemoved++;
				continue;
			}
			setListed.insert(sEntry);
		}
		data += line + '\n';
	}
	
	// Append the new entries
	for (const QString& sPath : slAdd) {
		if (setListed.contains(sPath))
			continue;
		setListed.insert(sPath);
		data += sPath.toUtf8() + '\n';
		nAdded++;
	}
	
	// Replace the file
	QSaveFile file(m_fiFileList.fileName());
	file.setDirectWriteFallback(true);
	if (!file.open(QIODevice::WriteOnly)) {
		qCWarning(lcProject) << "cannot write" << file.fileName()
			<< file.errorString();
		return false;
	}
	file.write(data);
	if (!file.commit()) {
		qCWarning(lcProject) << "failed to write" << file.fileName()
			<< file.errorString();
		return false;
	}
	
	qCDebug(lcProject) << "file list updated: removed" << nRemoved << "added"
		<< nAdded;
	return true;
}

/**
 * Determines whether the project includes any files.
 * Reads the 'cscope.files' file and looks for any file names in it. If none
 * is present, then the project is considered empty.
 * Note that the file may contain option lines, beginning with a dash. These
 * should be ignored.
 * @return	true if no files are included in the project, false otherwise
 */
bool Project::isEmpty()
{
	QString sPath, sFileName;
	bool bResult = true;
	
	// Open the 'cscope.files' file
	if (!m_fiFileList.open(QIODevice::ReadOnly))
		return true;

	// Find at least one file name entry in the file
	QTextStream str(&m_fiFileList);
	while (!(sPath = str.readLine()).isNull()) {
		if (!sPath.startsWith('-')) {
			bResult = false;
			break;
		}
	}

	m_fiFileList.close();
	return bResult;
}

/**
 * Copies the list of previously queried symbols to the target object.
 * @param	slSymHistory	The list object to copy into
 */
void Project::getSymHistory(QStringList& slSymHistory) const
{
	slSymHistory = m_slSymHistory;
}

/**
 * Copies the list of previously queried symbols from the target object.
 * @param	slSymHistory	The list object to copy from
 */
void Project::setSymHistory(QStringList& slSymHistory)
{
	m_slSymHistory = slSymHistory;
}

void Project::getMakeParams(QString& sCmd, QString& sDir) const
{
	sCmd = m_sMakeCmd;
	sDir = m_sMakeRoot;
}

/**
 * Creates a project by writing a configuration file inside the given
 * directory.
 * @param	sName	The project's name
 * @param	sPath	The full path of the project's directory
 * @param	opt		Project options
 */
bool Project::create(const QString& sName, const QString& sPath,
	const Options& opt)
{
	// Prepare the project's files
	KConfig conf(sPath + "/cscope.proj", KConfig::SimpleConfig);

	// Write the configuration file version
	versionGroup(&conf).writeEntry("Version", PROJECT_CONFIG_VER);
	
	// Write project properties in the configuration file
	KConfigGroup(&conf, QStringLiteral("Project")).writeEntry("Name", sName);
	writeOptions(&conf, opt);
	
	// Flush the config file data, so the project is created even if KScope
	// crashes...
	if (!syncConfig(&conf)) {
		qCWarning(lcProject) << "failed to write" << conf.name();
		return false;
	}

	qCDebug(lcProject) << "project file created in" << sPath;
	return true;
}

/**
 * Completes the configuration file of a project that cannot be opened. Sets
 * the version, and adds the entries that are missing. Entries that can be read,
 * including those of the last session, are kept.
 * @param	sName	The project's name, if the file has none
 * @param	sPath	The full path of the project's directory
 * @param	opt		The options to use for missing entries
 * @return	true if successful, false otherwise
 */
bool Project::repair(const QString& sName, const QString& sPath,
	const Options& opt)
{
	KConfig conf(sPath + "/cscope.proj", KConfig::SimpleConfig);
	KConfig confNew(QString(), KConfig::SimpleConfig);
	int nAdded = 0;

	// The entries of a complete file (in memory only)
	KConfigGroup(&confNew, QStringLiteral("Project")).writeEntry("Name", sName);
	writeOptions(&confNew, opt);
	
	// Add those that are missing
	for (const char* szGroup : {"Project", "AutoCompletion"}) {
		const KConfigGroup grpNew(&confNew, QLatin1String(szGroup));
		KConfigGroup grp(&conf, QLatin1String(szGroup));
		const QStringList slKeys = grpNew.keyList();
		for (const QString& sKey : slKeys) {
			if (!grp.hasKey(sKey)) {
				grp.writeEntry(sKey, grpNew.readEntry(sKey, QString()));
				nAdded++;
			}
		}
	}
	
	versionGroup(&conf).writeEntry("Version", PROJECT_CONFIG_VER);
	if (!syncConfig(&conf)) {
		qCWarning(lcProject) << "failed to write" << conf.name();
		return false;
	}

	qCDebug(lcProject) << "project file repaired in" << sPath << "added"
		<< nAdded << "entries";
	return true;
}

void Project::writeOptions(KConfig* pConf, const Options& opt)
{
	KConfigGroup grp(pConf, QStringLiteral("Project"));
	grp.writeEntry("RootPath", opt.sSrcRootPath);
	grp.writeEntry("FileTypes", opt.slFileTypes.join(QLatin1Char(' ')));
	grp.writeEntry("Kernel", opt.bKernel);
	grp.writeEntry("InvIndex", opt.bInvIndex);
	grp.writeEntry("NoCompress", opt.bNoCompress);
	grp.writeEntry("SlowPathDef", opt.bSlowPathDef);
	grp.writeEntry("AutoRebuildTime", opt.nAutoRebuildTime);
	grp.writeEntry("TabWidth", opt.nTabWidth);
	grp.writeEntry("CtagsCommand", opt.sCtagsCmd);
	
	// Set auto-completion options
	KConfigGroup grpAC(pConf, QStringLiteral("AutoCompletion"));
	grpAC.writeEntry("Enabled", opt.bACEnabled);
	grpAC.writeEntry("MinChars", opt.nACMinChars);
	grpAC.writeEntry("Delay", opt.nACDelay);
	grpAC.writeEntry("MaxEntries", opt.nACMaxEntries);
}
