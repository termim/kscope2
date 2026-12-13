/***************************************************************************
 *
 * Copyright (C) 2007 Elad Lahav (elad_lahav@users.sourceforge.net)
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

#include <QTextStream>
#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>
#include <kconfig_version.h>
#include "project.h"
#include "cscopefrontend.h"

#define PROJECT_CONFIG_VER 2

namespace
{

/*
 * cscope.proj is written and read with the value semantics of KDE 3 KConfig
 * (kdelibs 3.5), which 1.6.2 used: the helpers below reproduce its list, bool
 * and number parsing on top of the plain string entries of KF6 KConfig, so that
 * files move between 1.6.2 and this port without a change in meaning. The
 * string-level escaping (\\, \n, \t, \s) is the same in both versions.
 */

/**
 * @param	pConf	The project's configuration object
 * @return	The group without a name, written before the first [group]
 *			header (KDE 3 setGroup(""))
 */
KConfigGroup versionGroup(KConfig* pConf)
{
	return KConfigGroup(pConf, QString());
}

/**
 * Writes pending changes to disk.
 * @param	pConf	The configuration object
 * @return	true if successful, false otherwise
 */
bool syncConfig(KConfig* pConf)
{
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
	return pConf->syncNow();
#else
	return pConf->sync();
#endif
}

/**
 * Splits a string list entry like KDE 3 KConfigBase::readListEntry(): a
 * backslash escapes the next character, a separator ends an item, and a
 * trailing unescaped separator does not start an empty last item.
 * @param	g		The group to read from
 * @param	pKey	The entry key
 * @param	cSep	The list separator (',' by default, ' ' for FileTypes)
 * @return	The list (empty if the key is missing or empty)
 */
QStringList readKde3List(const KConfigGroup& g, const char* pKey,
	QChar cSep = QLatin1Char(','))
{
	QString sValue = g.readEntry(pKey, QString());
	QStringList slResult;
	QString sItem;
	int nLen = sValue.length();

	if (nLen == 0)
		return slResult;
	
	for (int i = 0; i < nLen; i++) {
		if (sValue[i] == QLatin1Char('\\')) {
			if (++i < nLen)
				sItem += sValue[i];
			continue;
		}
		
		if (sValue[i] != cSep) {
			sItem += sValue[i];
			continue;
		}
		
		slResult.append(sItem);
		sItem.clear();
	}
	
	if (sValue[nLen - 1] != cSep ||
		(nLen > 1 && sValue[nLen - 2] == QLatin1Char('\\')))
		slResult.append(sItem);
	
	return slResult;
}

/**
 * Writes a string list entry like KDE 3 KConfigBase::writeEntry(QStringList):
 * separators and backslashes inside items are escaped with a backslash.
 * @param	g		The group to write to
 * @param	pKey	The entry key
 * @param	sl		The list to write
 */
void writeKde3List(KConfigGroup& g, const char* pKey, const QStringList& sl)
{
	QString sValue;
	bool bFirst = true;
	
	for (const QString& sItem : sl) {
		if (!bFirst)
			sValue += QLatin1Char(',');
		bFirst = false;
		
		for (QChar c : sItem) {
			if (c == QLatin1Char(',') || c == QLatin1Char('\\'))
				sValue += QLatin1Char('\\');
			sValue += c;
		}
	}
	
	g.writeEntry(pKey, sValue);
}

/**
 * @param	sValue	An entry value
 * @return	true if KDE 3 KConfig reads the value as the boolean true word
 */
bool isKde3True(const QString& sValue)
{
	return sValue == QLatin1String("true") || sValue == QLatin1String("on") ||
		sValue == QLatin1String("yes");
}

/**
 * Reads a boolean entry like KDE 3 KConfigBase::readBoolEntry().
 * @param	g		The group to read from
 * @param	pKey	The entry key
 * @param	bDefault	The value of a missing entry
 * @return	true for "true", "on", "yes" (case-sensitive) or a non-zero number,
 *			false for anything else, including an empty value
 */
bool readKde3Bool(const KConfigGroup& g, const char* pKey, bool bDefault)
{
	QString sValue;
	bool bOk;
	
	if (!g.hasKey(pKey))
		return bDefault;
	
	sValue = g.readEntry(pKey, QString());
	if (isKde3True(sValue))
		return true;
	
	return sValue.toInt(&bOk) != 0 && bOk;
}

/**
 * Reads a signed number like KDE 3 KConfigBase::readNumEntry().
 * @param	g		The group to read from
 * @param	pKey	The entry key
 * @param	nDefault	The value of a missing or unparsable entry
 * @return	The number (1 for a boolean true word)
 */
int readKde3Int(const KConfigGroup& g, const char* pKey, int nDefault)
{
	QString sValue = g.readEntry(pKey, QString());
	bool bOk;
	int nValue;
	
	if (isKde3True(sValue))
		return 1;
	
	nValue = sValue.toInt(&bOk);
	return bOk ? nValue : nDefault;
}

/**
 * Reads an unsigned number like KDE 3 KConfigBase::readUnsignedNumEntry().
 * @param	g		The group to read from
 * @param	pKey	The entry key
 * @param	nDefault	The value of a missing or unparsable entry
 * @return	The number (unlike readKde3Int(), a boolean true word is not
 *			read as 1)
 */
uint readKde3UInt(const KConfigGroup& g, const char* pKey, uint nDefault)
{
	bool bOk;
	uint nValue = g.readEntry(pKey, QString()).toUInt(&bOk);
	
	return bOk ? nValue : nDefault;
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
	if (readKde3UInt(versionGroup(m_pConf), "Version", 0) !=
		PROJECT_CONFIG_VER) {
		qCWarning(lcProject) << "incompatible project version:" << sPath;
		if (pError) {
			*pError = i18n("Your project is not compatible with this "
				"version of KScope.\nPlease re-create the project.");
		}
		return false;
	}
	
	// Get the project name (an empty name is accepted, as in 1.6.2; only a
	// missing key is an error)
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
	opt.slFileTypes = readKde3List(grp, "FileTypes", QLatin1Char(' '));
	opt.bKernel = readKde3Bool(grp, "Kernel", DEF_IS_KERNEL);
	opt.bInvIndex = readKde3Bool(grp, "InvIndex", DEF_INV_INDEX);
	opt.bNoCompress = readKde3Bool(grp, "NoCompress", DEF_NO_COMPRESS);
	opt.bSlowPathDef = readKde3Bool(grp, "SlowPathDef", DEF_SLOW_PATH);
	opt.nAutoRebuildTime = readKde3Int(grp, "AutoRebuildTime", 0);
	opt.nTabWidth = readKde3UInt(grp, "TabWidth", 0);
	
	// A present but empty value reads as empty (no extra ctags arguments),
	// as with KDE 3; only a missing key gives the default command
	opt.sCtagsCmd = grp.readEntry("CtagsCommand",
		QStringLiteral(DEF_CTAGS_COMMAND));
			
	// Get auto-completion options
	KConfigGroup grpAC(m_pConf, QStringLiteral("AutoCompletion"));
	opt.bACEnabled = readKde3Bool(grpAC, "Enabled", false);
	opt.nACMinChars = readKde3UInt(grpAC, "MinChars", DEF_AC_MIN_CHARS);
	opt.nACDelay = readKde3UInt(grpAC, "Delay", DEF_AC_DELAY);
	opt.nACMaxEntries = readKde3UInt(grpAC, "MaxEntries", DEF_AC_MAX_ENTRIES);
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
	flListFromStringList(sess.fllOpenFiles, readKde3List(grp, "OpenFiles"));
	
	// Get the path of the last viewed file
	sess.sLastFile = grp.readEntry("LastOpenFile", QString());
	
	// Read the lists of locked query files and call-tree/graph files
	sess.slQueryFiles = readKde3List(grp, "QueryFiles");
	sess.slCallTreeFiles = readKde3List(grp, "CallTreeFiles");
	
	// Read the list of bookmarks
	flListFromStringList(sess.fllBookmarks, readKde3List(grp, "Bookmarks"));
	
	// Read make-related information
	sess.sMakeCmd = grp.readEntry("MakeCommand", QStringLiteral("make"));
	sess.sMakeRoot = grp.readEntry("MakeRoot", getSourceRoot());
	
	qCDebug(lcProject) << "session loaded: open files" << sess.fllOpenFiles.count()
		<< "bookmarks" << sess.fllBookmarks.count() << "query files"
		<< sess.slQueryFiles.count() << "call-tree files"
		<< sess.slCallTreeFiles.count();
	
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
	writeKde3List(grp, "OpenFiles", slEntry);
	
	// Write the path of the last viewed file
	grp.writeEntry("LastOpenFile", sess.sLastFile);
	
	// Write the lists of locked query files and call-tree/graph files
	writeKde3List(grp, "QueryFiles", sess.slQueryFiles);
	writeKde3List(grp, "CallTreeFiles", sess.slCallTreeFiles);
	
	// Write the list of bookmarks
	stringListFromFlList(slEntry, sess.fllBookmarks);
	writeKde3List(grp, "Bookmarks", slEntry);
	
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
		<< sess.slCallTreeFiles.count();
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
