/*
 * projcase.cpp - test cases and dumps of KScope project files (see projcase.h).
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <QDir>
#include <QFile>
#include <QTextStream>
#include <KConfig>
#include <KConfigGroup>
#include "config/configutil.h"
#include "projcase.h"
#include "project/project.h"

/**
 * Escapes a value for a case or dump line.
 * @param	s	The value
 * @return	The escaped value
 */
QString escapeValue(const QString& s)
{
	QString r;
	int n = s.length();
	int nLead = 0, nTrail = 0;
	
	while (nLead < n && s[nLead] == QLatin1Char(' '))
		nLead++;
	while (nTrail < n - nLead && s[n - 1 - nTrail] == QLatin1Char(' '))
		nTrail++;
	
	for (int i = 0; i < n; i++) {
		QChar c = s[i];
		if (c == QLatin1Char('\\'))
			r += QLatin1String("\\\\");
		else if (c == QLatin1Char('\n'))
			r += QLatin1String("\\n");
		else if (c == QLatin1Char('\t'))
			r += QLatin1String("\\t");
		else if (c == QLatin1Char(' ') && (i < nLead || i >= n - nTrail))
			r += QLatin1String("\\s");
		else
			r += c;
	}
	return r;
}

/**
 * Reverses escapeValue().
 * @param	s	The escaped value
 * @return	The value
 */
QString unescapeValue(const QString& s)
{
	QString r;
	int n = s.length();
	
	for (int i = 0; i < n; i++) {
		if (s[i] != QLatin1Char('\\') || i + 1 >= n) {
			r += s[i];
			continue;
		}
		QChar c = s[++i];
		if (c == QLatin1Char('n'))
			r += QLatin1Char('\n');
		else if (c == QLatin1Char('t'))
			r += QLatin1Char('\t');
		else if (c == QLatin1Char('s'))
			r += QLatin1Char(' ');
		else
			r += c;
	}
	return r;
}

static bool toBool(const QString& s)
{
	return s == QLatin1String("true") || s == QLatin1String("yes");
}

static bool setError(QString* pError, const QString& sMsg)
{
	if (pError)
		*pError = sMsg;
	return false;
}

/**
 * Reads a case file.
 * @param	sPath	The case file
 * @param	c		Receives the case
 * @param	pError	Receives a message on failure
 * @return	true if successful, false otherwise
 */
/**
 * @param	sRaw	The raw value of opt.sCtagsCmd in a case file
 * @param	sVal	The unescaped value
 * @return	The ctags command the value stands for
 */
static QString ctagsCommand(const QString& sRaw, const QString& sVal)
{
	if (sRaw == QLatin1String("@DEF_CTAGS_COMMAND"))
		return QStringLiteral(DEF_CTAGS_COMMAND);
	if (sRaw == QLatin1String("@OLD_DEF_CTAGS_COMMAND"))
		return QStringLiteral(OLD_DEF_CTAGS_COMMAND);
	return sVal;
}

bool parseCase(const QString& sPath, ProjCase& c, QString* pError)
{
	QFile file(sPath);
	bool bTypesSet = false;
	QString sLine;
	
	c = ProjCase();
	
	// Defaults of the "Fast" profile (ProjectBase::getDefOptions()), with an
	// empty ctags command
	c.opt.sSrcRootPath = QStringLiteral("/");
	c.opt.slFileTypes = QStringList{QStringLiteral("*.c"), QStringLiteral("*.h")};
	c.opt.bKernel = DEF_IS_KERNEL;
	c.opt.bInvIndex = DEF_INV_INDEX;
	c.opt.bNoCompress = DEF_NO_COMPRESS;
	c.opt.bSlowPathDef = DEF_SLOW_PATH;
	c.opt.nAutoRebuildTime = 10;
	c.opt.bACEnabled = true;
	c.opt.nACMinChars = DEF_AC_MIN_CHARS;
	c.opt.nACDelay = DEF_AC_DELAY;
	c.opt.nACMaxEntries = DEF_AC_MAX_ENTRIES;
	c.opt.nTabWidth = DEF_TAB_WIDTH;
	c.opt.sCtagsCmd = QString();
	
	if (!file.open(QIODevice::ReadOnly))
		return setError(pError, QStringLiteral("cannot read ") + sPath);
	
	QTextStream str(&file);
	while (str.readLineInto(&sLine)) {
		if (sLine.trimmed().isEmpty() || sLine.startsWith(QLatin1Char('#')))
			continue;
		
		int nEq = sLine.indexOf(QLatin1Char('='));
		if (nEq < 0)
			return setError(pError, sPath + QStringLiteral(": bad line: ") + sLine);
		
		QString sKey = sLine.left(nEq);
		QString sRaw = sLine.mid(nEq + 1);
		QString sVal = unescapeValue(sRaw);
		
		if (sKey == QLatin1String("version")) c.nVersion = sVal.toUInt();
		else if (sKey == QLatin1String("name")) { c.bHasName = true; c.sName = sVal; }
		else if (sKey == QLatin1String("options")) c.bOptions = toBool(sVal);
		else if (sKey == QLatin1String("session")) c.bSession = toBool(sVal);
		else if (sKey == QLatin1String("opt.sSrcRootPath")) c.opt.sSrcRootPath = sVal;
		else if (sKey == QLatin1String("opt.slFileTypes[]")) {
			if (!bTypesSet)
				c.opt.slFileTypes.clear();
			bTypesSet = true;
			c.opt.slFileTypes.append(sVal);
		}
		else if (sKey == QLatin1String("opt.bKernel")) c.opt.bKernel = toBool(sVal);
		else if (sKey == QLatin1String("opt.bInvIndex")) c.opt.bInvIndex = toBool(sVal);
		else if (sKey == QLatin1String("opt.bNoCompress")) c.opt.bNoCompress = toBool(sVal);
		else if (sKey == QLatin1String("opt.bSlowPathDef")) c.opt.bSlowPathDef = toBool(sVal);
		else if (sKey == QLatin1String("opt.nAutoRebuildTime")) c.opt.nAutoRebuildTime = sVal.toInt();
		else if (sKey == QLatin1String("opt.bACEnabled")) c.opt.bACEnabled = toBool(sVal);
		else if (sKey == QLatin1String("opt.nACMinChars")) c.opt.nACMinChars = sVal.toUInt();
		else if (sKey == QLatin1String("opt.nACDelay")) c.opt.nACDelay = sVal.toUInt();
		else if (sKey == QLatin1String("opt.nACMaxEntries")) c.opt.nACMaxEntries = sVal.toUInt();
		else if (sKey == QLatin1String("opt.nTabWidth")) c.opt.nTabWidth = sVal.toUInt();
		else if (sKey == QLatin1String("opt.sCtagsCmd"))
			c.opt.sCtagsCmd = ctagsCommand(sRaw, sVal);
		else if (sKey == QLatin1String("sess.OpenFiles[]")) c.slOpenFiles.append(sVal);
		else if (sKey == QLatin1String("sess.Bookmarks[]")) c.slBookmarks.append(sVal);
		else if (sKey == QLatin1String("sess.QueryFiles[]")) c.slQueryFiles.append(sVal);
		else if (sKey == QLatin1String("sess.CallTreeFiles[]")) c.slCallTreeFiles.append(sVal);
		else if (sKey == QLatin1String("sess.sLastFile")) c.sLastFile = sVal;
		else if (sKey == QLatin1String("sess.sMakeCmd")) c.sMakeCmd = sVal;
		else if (sKey == QLatin1String("sess.sMakeRoot")) c.sMakeRoot = sVal;
		else if (sKey.startsWith(QLatin1String("raw.")))
			c.raw.append(qMakePair(sKey.mid(4), sVal));
		else
			return setError(pError, sPath + QStringLiteral(": unknown key: ") + sKey);
	}
	
	if ((c.bOptions || c.bSession) && (c.nVersion != 2 || !c.bHasName)) {
		return setError(pError, sPath +
			QStringLiteral(": options/session need version 2 and a name"));
	}
	
	return true;
}

/**
 * Converts "path:line:col" items to file locations (rules of cscope.proj).
 */
static void toLocations(FileLocationList& fll, const QStringList& sl)
{
	for (const QString& s : sl) {
		fll.append(new FileLocation(s.section(QLatin1Char(':'), 0, 0),
			s.section(QLatin1Char(':'), 1, 1).toUInt(),
			s.section(QLatin1Char(':'), 2, 2).toUInt()));
	}
}

/**
 * Converts file locations back to "path:line:col" items.
 */
static QStringList fromLocations(const FileLocationList& fll)
{
	QStringList sl;
	
	for (const FileLocation* pLoc : fll) {
		sl.append(pLoc->m_sPath + QLatin1Char(':') +
			QString::number(pLoc->m_nLine) + QLatin1Char(':') +
			QString::number(pLoc->m_nCol));
	}
	return sl;
}

/**
 * Writes a project directory from a case, through the project code
 * where the case allows it (Project::create(), Project::storeSession()).
 * @param	c		The case
 * @param	sDir	The project directory (created if missing)
 * @param	pError	Receives a message on failure
 * @return	true if successful, false otherwise
 */
bool writeCase(const ProjCase& c, const QString& sDir, QString* pError)
{
	const QString sFile = sDir + QStringLiteral("/cscope.proj");
	
	if (!QDir().mkpath(sDir))
		return setError(pError, QStringLiteral("cannot create ") + sDir);
	
	if (c.bOptions) {
		if (!Project::create(c.sName, sDir, c.opt))
			return setError(pError, QStringLiteral("Project::create() failed"));
	}
	else {
		KConfig conf(sFile, KConfig::SimpleConfig);
		KConfigGroup(&conf, QString()).writeEntry("Version", c.nVersion);
		if (c.bHasName) {
			KConfigGroup(&conf, QStringLiteral("Project")).writeEntry("Name",
				c.sName);
		}
		if (!syncConfig(&conf))
			return setError(pError, QStringLiteral("cannot write ") + sFile);
	}
	
	if (c.bSession) {
		Project proj;
		Project::Session sess;
		QString sError;
		
		if (!proj.open(sDir, &sError))
			return setError(pError, QStringLiteral("open failed: ") + sError);
		
		toLocations(sess.fllOpenFiles, c.slOpenFiles);
		toLocations(sess.fllBookmarks, c.slBookmarks);
		sess.sLastFile = c.sLastFile;
		sess.slQueryFiles = c.slQueryFiles;
		sess.slCallTreeFiles = c.slCallTreeFiles;
		sess.sMakeCmd = c.sMakeCmd;
		sess.sMakeRoot = c.sMakeRoot;
		proj.storeSession(sess);
		proj.close();
	}
	
	if (!c.raw.isEmpty()) {
		KConfig conf(sFile, KConfig::SimpleConfig);
		for (const auto& entry : c.raw) {
			int nSlash = entry.first.lastIndexOf(QLatin1Char('/'));
			KConfigGroup(&conf, entry.first.left(nSlash)).writeEntry(
				entry.first.mid(nSlash + 1).toUtf8().constData(), entry.second);
		}
		if (!syncConfig(&conf))
			return setError(pError, QStringLiteral("cannot write ") + sFile);
	}
	
	return true;
}

/**
 * Finds the expected dump of a case.
 * @param	sFixtures	The directory of the fixtures
 * @param	sCase		The name of the case
 * @return	The path of native/<case>.out if it exists, of kde3/<case>.out
 *			otherwise
 */
QString expectedDump(const QString& sFixtures, const QString& sCase)
{
	const QString sNative = sFixtures + QStringLiteral("/native/") + sCase +
		QStringLiteral(".out");
	
	if (QFile::exists(sNative))
		return sNative;
	
	return sFixtures + QStringLiteral("/kde3/") + sCase +
		QStringLiteral(".out");
}

/**
 * Applies to a dump the migration KScope makes when it reads a project: the
 * default ctags command of KScope 1.6 becomes the current default.
 * @param	sDump	A dump read by KDE 3
 * @return	The dump KScope reads
 */
QString migrateDump(const QString& sDump)
{
	QString sResult = sDump;

	return sResult.replace(QLatin1String("opt.sCtagsCmd=") +
		escapeValue(QStringLiteral(OLD_DEF_CTAGS_COMMAND)) + QLatin1Char('\n'),
		QLatin1String("opt.sCtagsCmd=") +
		escapeValue(QStringLiteral(DEF_CTAGS_COMMAND)) + QLatin1Char('\n'));
}

static QString b2s(bool b)
{
	return b ? QStringLiteral("true") : QStringLiteral("false");
}

static void dumpList(QString& out, const char* szName, const QStringList& sl)
{
	out += QLatin1String(szName) + QStringLiteral(".count=") +
		QString::number(sl.count()) + QLatin1Char('\n');
	for (const QString& s : sl)
		out += QLatin1String(szName) + QStringLiteral("[]=") + escapeValue(s) +
			QLatin1Char('\n');
}

/**
 * Reads a project directory with the project code.
 * @param	sDir	The project directory
 * @return	The dump (see projcase.h)
 */
QString dumpProject(const QString& sDir)
{
	Project proj;
	ProjectBase::Options opt;
	Project::Session sess;
	QString out;
	
	if (!proj.open(sDir))
		return QStringLiteral("open=error\n");
	
	proj.getOptions(opt);
	proj.loadSession(sess);
	
	auto line = [&out](const char* szKey, const QString& sValue) {
		out += QLatin1String(szKey) + QLatin1Char('=') + sValue +
			QLatin1Char('\n');
	};
	
	out = QStringLiteral("open=ok\n");
	line("name", escapeValue(proj.getName()));
	line("filetypes.raw", escapeValue(proj.getFileTypes()));
	line("opt.sSrcRootPath", escapeValue(opt.sSrcRootPath));
	dumpList(out, "opt.slFileTypes", opt.slFileTypes);
	line("opt.bKernel", b2s(opt.bKernel));
	line("opt.bInvIndex", b2s(opt.bInvIndex));
	line("opt.bNoCompress", b2s(opt.bNoCompress));
	line("opt.bSlowPathDef", b2s(opt.bSlowPathDef));
	line("opt.nAutoRebuildTime", QString::number(opt.nAutoRebuildTime));
	line("opt.bACEnabled", b2s(opt.bACEnabled));
	line("opt.nACMinChars", QString::number(opt.nACMinChars));
	line("opt.nACDelay", QString::number(opt.nACDelay));
	line("opt.nACMaxEntries", QString::number(opt.nACMaxEntries));
	line("opt.nTabWidth", QString::number(opt.nTabWidth));
	line("opt.sCtagsCmd", escapeValue(opt.sCtagsCmd));
	dumpList(out, "sess.OpenFiles", fromLocations(sess.fllOpenFiles));
	line("sess.sLastFile", escapeValue(sess.sLastFile));
	dumpList(out, "sess.QueryFiles", sess.slQueryFiles);
	dumpList(out, "sess.CallTreeFiles", sess.slCallTreeFiles);
	dumpList(out, "sess.Bookmarks", fromLocations(sess.fllBookmarks));
	line("sess.sMakeCmd", escapeValue(sess.sMakeCmd));
	line("sess.sMakeRoot", escapeValue(sess.sMakeRoot));
	
	return out;
}
