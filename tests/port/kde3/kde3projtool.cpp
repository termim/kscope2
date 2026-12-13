/*
 * kde3projtool.cpp - writes and reads KScope project files (cscope.proj) with
 * KDE 3 KConfig, exactly as KScope 1.6.2 did.
 *
 * This is ground truth for the Qt 6 port: it is compiled and run inside the
 * reference image (tools/reference, Debian lenny with kdelibs 3.5) by
 * kde3projtool.sh, never by CMake. The blocks marked "1.6.2" are copies of
 * src/project.cpp and src/projectbase.h at tag v1.6.2, with m_pConf replaced by
 * a local KConfig object.
 *
 * Usage:
 *   kde3projtool write <case.in> <dir>   create <dir>/cscope.proj from a case
 *   kde3projtool read <dir>              print the dump of <dir>/cscope.proj
 *
 * The case and dump formats are described in tests/port/projcase.h; the Qt 6
 * side (projtool) implements the same formats.
 *
 * Exit status: 0 success, 1 failure, 2 usage error.
 */

#include <stdio.h>
#include <qdir.h>
#include <qfile.h>
#include <qptrlist.h>
#include <qstring.h>
#include <qstringlist.h>
#include <qtextstream.h>
#include <kconfig.h>
#include <kinstance.h>

/* --- 1.6.2: src/projectbase.h ------------------------------------------- */
#define DEF_IS_KERNEL		false
#define DEF_INV_INDEX		true
#define DEF_NO_COMPRESS		false
#define DEF_SLOW_PATH		false
#define DEF_AC_MIN_CHARS	3
#define DEF_AC_DELAY		500
#define DEF_AC_MAX_ENTRIES	100
#define DEF_TAB_WIDTH		0 /* Use editor's default */
#define DEF_CTAGS_COMMAND	\
	"--regex-c=\"/^[ \\t]*([_a-zA-Z][_a-zA-Z0-9]*):/\\1/l,label/\" " \
	"--regex-c=\"/^[ \\t]*#[ \\t]*include[ \\t]*[\\\"<]" \
	"([_a-zA-Z0-9\\.\\/]*)[\\\">]/\\1/i,include/\" " \
	"--regex-c++=\"/^[ \\t]*#[ \\t]*include[ \\t]*[\\\"<]" \
	"([_a-zA-Z0-9\\.\\/]*)[\\\">]/\\1/i,include/\""

struct FileLocation
{
	FileLocation(QString sPath, uint nLine, uint nCol) : m_sPath(sPath),
		m_nLine(nLine), m_nCol(nCol) {}
	QString m_sPath;
	uint m_nLine;
	uint m_nCol;
};

typedef QPtrList<FileLocation> FileLocationList;

struct Options {
	QString sSrcRootPath;
	QStringList slFileTypes;
	bool bKernel;
	bool bInvIndex;
	bool bNoCompress;
	bool bSlowPathDef;
	int nAutoRebuildTime;
	bool bACEnabled;
	uint nACMinChars;
	uint nACDelay;
	uint nACMaxEntries;
	uint nTabWidth;
	QString sCtagsCmd;
};

struct Session {
	FileLocationList fllOpenFiles;
	QString sLastFile;
	QStringList slQueryFiles;
	QStringList slCallTreeFiles;
	FileLocationList fllBookmarks;
	QString sMakeCmd;
	QString sMakeRoot;
};

/* --- 1.6.2: src/project.cpp ---------------------------------------------- */
#define PROJECT_CONFIG_VER 2

inline void flListFromStringList(FileLocationList& fll, const QStringList& sl)
{
	QStringList::ConstIterator itr;
	QString sPath;
	uint nLine, nCol;

	for (itr = sl.begin(); itr != sl.end(); ++itr) {
		sPath = (*itr).section(':', 0, 0);
		nLine = (*itr).section(':', 1, 1).toUInt();
		nCol = (*itr).section(':', 2, 2).toUInt();
		fll.append(new FileLocation(sPath, nLine, nCol));
	}
}

inline void stringListFromFlList(QStringList& sl, const FileLocationList& fll)
{
	FileLocationList* pList;
	FileLocation* pLoc;
	QString sLoc;

	pList = (FileLocationList*)&fll;
	sl.clear();
	
	for (pLoc = pList->first(); pLoc != NULL; pLoc = pList->next()) {
		sLoc = "";
		QTextOStream(&sLoc) << pLoc->m_sPath << ":" << pLoc->m_nLine << ":" 
				<< pLoc->m_nCol;
		sl.append(sLoc);
	}
}

/* Project::getOptions() */
static void getOptions(KConfig* m_pConf, Options& opt)
{
	m_pConf->setGroup("Project");
	opt.sSrcRootPath = m_pConf->readEntry("RootPath", "/");
	opt.slFileTypes = m_pConf->readListEntry("FileTypes", ' ');
	opt.bKernel = m_pConf->readBoolEntry("Kernel", DEF_IS_KERNEL);
	opt.bInvIndex = m_pConf->readBoolEntry("InvIndex", DEF_INV_INDEX);
	opt.bNoCompress = m_pConf->readBoolEntry("NoCompress", DEF_NO_COMPRESS);
	opt.bSlowPathDef = m_pConf->readBoolEntry("SlowPathDef", DEF_SLOW_PATH);
	opt.nAutoRebuildTime = m_pConf->readNumEntry("AutoRebuildTime");
	opt.nTabWidth = m_pConf->readUnsignedNumEntry("TabWidth");
	opt.sCtagsCmd = m_pConf->readEntry("CtagsCommand", DEF_CTAGS_COMMAND);
			
	m_pConf->setGroup("AutoCompletion");
	opt.bACEnabled = m_pConf->readBoolEntry("Enabled");
	opt.nACMinChars = m_pConf->readUnsignedNumEntry("MinChars",
			DEF_AC_MIN_CHARS);
	opt.nACDelay = m_pConf->readUnsignedNumEntry("Delay", DEF_AC_DELAY);
	opt.nACMaxEntries = m_pConf->readUnsignedNumEntry("MaxEntries",
			DEF_AC_MAX_ENTRIES);
}

/* Project::loadSession() (sSourceRoot = getSourceRoot()) */
static void loadSession(KConfig* m_pConf, Session& sess,
	const QString& sSourceRoot)
{
	QStringList slEntry;
	
	m_pConf->setGroup("Session");
	slEntry = m_pConf->readListEntry("OpenFiles");
	flListFromStringList(sess.fllOpenFiles, slEntry);
	sess.sLastFile = m_pConf->readEntry("LastOpenFile");
	sess.slQueryFiles = m_pConf->readListEntry("QueryFiles");
	sess.slCallTreeFiles = m_pConf->readListEntry("CallTreeFiles");
	slEntry = m_pConf->readListEntry("Bookmarks");
	flListFromStringList(sess.fllBookmarks, slEntry);
	sess.sMakeCmd = m_pConf->readEntry("MakeCommand", "make");
	sess.sMakeRoot = m_pConf->readEntry("MakeRoot", sSourceRoot);
}

/* Project::storeSession() */
static void storeSession(KConfig* m_pConf, const Session& sess)
{
	QStringList slEntry;
	
	m_pConf->setGroup("Session");
	stringListFromFlList(slEntry, sess.fllOpenFiles);
	m_pConf->writeEntry("OpenFiles", slEntry);
	m_pConf->writeEntry("LastOpenFile", sess.sLastFile);
	m_pConf->writeEntry("QueryFiles", sess.slQueryFiles);
	m_pConf->writeEntry("CallTreeFiles", sess.slCallTreeFiles);
	stringListFromFlList(slEntry, sess.fllBookmarks);
	m_pConf->writeEntry("Bookmarks", slEntry);
	if (!sess.sMakeCmd.isEmpty())
		m_pConf->writeEntry("MakeCommand", sess.sMakeCmd);
	if (!sess.sMakeRoot.isEmpty())
		m_pConf->writeEntry("MakeRoot", sess.sMakeRoot);
}

/* Project::writeOptions() */
static void writeOptions(KConfig* pConf, const Options& opt)
{
	pConf->setGroup("Project");
	pConf->writeEntry("RootPath", opt.sSrcRootPath);
	pConf->writeEntry("FileTypes", opt.slFileTypes.join(" "));
	pConf->writeEntry("Kernel", opt.bKernel);
	pConf->writeEntry("InvIndex", opt.bInvIndex);		
	pConf->writeEntry("NoCompress", opt.bNoCompress);		
	pConf->writeEntry("SlowPathDef", opt.bSlowPathDef);		
	pConf->writeEntry("AutoRebuildTime", opt.nAutoRebuildTime);
	pConf->writeEntry("TabWidth", opt.nTabWidth);
	pConf->writeEntry("CtagsCommand", opt.sCtagsCmd);
	
	pConf->setGroup("AutoCompletion");
	pConf->writeEntry("Enabled", opt.bACEnabled);
	pConf->writeEntry("MinChars", opt.nACMinChars);
	pConf->writeEntry("Delay", opt.nACDelay);
	pConf->writeEntry("MaxEntries", opt.nACMaxEntries);
}
/* --- end of 1.6.2 copies ------------------------------------------------- */

/* --- Case and dump format (same rules as tests/port/projcase.cpp) -------- */

static QString escapeValue(const QString& s)
{
	QString r;
	uint n = s.length();
	uint nLead = 0, nTrail = 0;
	
	while (nLead < n && s[nLead] == ' ')
		nLead++;
	while (nTrail < n - nLead && s[n - 1 - nTrail] == ' ')
		nTrail++;
	
	for (uint i = 0; i < n; i++) {
		QChar c = s[i];
		if (c == '\\')
			r += "\\\\";
		else if (c == '\n')
			r += "\\n";
		else if (c == '\t')
			r += "\\t";
		else if (c == ' ' && (i < nLead || i >= n - nTrail))
			r += "\\s";
		else
			r += c;
	}
	return r;
}

static QString unescapeValue(const QString& s)
{
	QString r;
	uint n = s.length();
	
	for (uint i = 0; i < n; i++) {
		if (s[i] != '\\' || i + 1 >= n) {
			r += s[i];
			continue;
		}
		QChar c = s[++i];
		if (c == 'n')
			r += '\n';
		else if (c == 't')
			r += '\t';
		else if (c == 's')
			r += ' ';
		else
			r += c;
	}
	return r;
}

struct RawEntry {
	QString sGroup;
	QString sKey;
	QString sValue;
};

struct ProjCase {
	uint nVersion;
	bool bHasName;
	QString sName;
	bool bOptions;
	Options opt;
	bool bSession;
	QStringList slOpenFiles, slBookmarks, slQueryFiles, slCallTreeFiles;
	QString sLastFile, sMakeCmd, sMakeRoot;
	QValueList<RawEntry> raw;
};

static bool toBool(const QString& s)
{
	return s == "true" || s == "yes";
}

static bool parseCase(const QString& sPath, ProjCase& c)
{
	QFile file(sPath);
	bool bTypesSet = false;
	
	c.nVersion = PROJECT_CONFIG_VER;
	c.bHasName = false;
	c.bOptions = false;
	c.bSession = false;
	
	// Defaults of the "Fast" profile (ProjectBase::getDefOptions()), with an
	// empty ctags command
	c.opt.sSrcRootPath = "/";
	c.opt.slFileTypes.clear();
	c.opt.slFileTypes << "*.c" << "*.h";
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
	c.opt.sCtagsCmd = "";
	
	if (!file.open(IO_ReadOnly)) {
		fprintf(stderr, "kde3projtool: cannot read %s\n", sPath.local8Bit().data());
		return false;
	}
	
	QTextStream str(&file);
	str.setEncoding(QTextStream::UnicodeUTF8);
	QString sLine;
	while (!(sLine = str.readLine()).isNull()) {
		if (sLine.stripWhiteSpace().isEmpty() || sLine.startsWith("#"))
			continue;
		
		int nEq = sLine.find('=');
		if (nEq < 0) {
			fprintf(stderr, "kde3projtool: bad line: %s\n", sLine.utf8().data());
			return false;
		}
		
		QString sKey = sLine.left(nEq);
		QString sVal = sLine.mid(nEq + 1);
		QString sRaw = sVal;
		sVal = unescapeValue(sVal);
		
		if (sKey == "version") c.nVersion = sVal.toUInt();
		else if (sKey == "name") { c.bHasName = true; c.sName = sVal; }
		else if (sKey == "options") c.bOptions = toBool(sVal);
		else if (sKey == "session") c.bSession = toBool(sVal);
		else if (sKey == "opt.sSrcRootPath") c.opt.sSrcRootPath = sVal;
		else if (sKey == "opt.slFileTypes[]") {
			if (!bTypesSet)
				c.opt.slFileTypes.clear();
			bTypesSet = true;
			c.opt.slFileTypes.append(sVal);
		}
		else if (sKey == "opt.bKernel") c.opt.bKernel = toBool(sVal);
		else if (sKey == "opt.bInvIndex") c.opt.bInvIndex = toBool(sVal);
		else if (sKey == "opt.bNoCompress") c.opt.bNoCompress = toBool(sVal);
		else if (sKey == "opt.bSlowPathDef") c.opt.bSlowPathDef = toBool(sVal);
		else if (sKey == "opt.nAutoRebuildTime") c.opt.nAutoRebuildTime = sVal.toInt();
		else if (sKey == "opt.bACEnabled") c.opt.bACEnabled = toBool(sVal);
		else if (sKey == "opt.nACMinChars") c.opt.nACMinChars = sVal.toUInt();
		else if (sKey == "opt.nACDelay") c.opt.nACDelay = sVal.toUInt();
		else if (sKey == "opt.nACMaxEntries") c.opt.nACMaxEntries = sVal.toUInt();
		else if (sKey == "opt.nTabWidth") c.opt.nTabWidth = sVal.toUInt();
		else if (sKey == "opt.sCtagsCmd")
			c.opt.sCtagsCmd = (sRaw == "@DEF_CTAGS_COMMAND") ?
				QString(DEF_CTAGS_COMMAND) : sVal;
		else if (sKey == "sess.OpenFiles[]") c.slOpenFiles.append(sVal);
		else if (sKey == "sess.Bookmarks[]") c.slBookmarks.append(sVal);
		else if (sKey == "sess.QueryFiles[]") c.slQueryFiles.append(sVal);
		else if (sKey == "sess.CallTreeFiles[]") c.slCallTreeFiles.append(sVal);
		else if (sKey == "sess.sLastFile") c.sLastFile = sVal;
		else if (sKey == "sess.sMakeCmd") c.sMakeCmd = sVal;
		else if (sKey == "sess.sMakeRoot") c.sMakeRoot = sVal;
		else if (sKey.startsWith("raw.")) {
			RawEntry e;
			QString sGK = sKey.mid(4);
			int nSlash = sGK.findRev('/');
			e.sGroup = sGK.left(nSlash);
			e.sKey = sGK.mid(nSlash + 1);
			e.sValue = sVal;
			c.raw.append(e);
		}
		else {
			fprintf(stderr, "kde3projtool: unknown key: %s\n", sKey.utf8().data());
			return false;
		}
	}
	
	return true;
}

static int doWrite(const QString& sCase, const QString& sDir)
{
	ProjCase c;
	
	if (!parseCase(sCase, c))
		return 1;
	
	QDir().mkdir(sDir);
	
	// Project::create() order: version, name, options; storeSession() later
	KConfig conf(sDir + "/cscope.proj");
	conf.setGroup("");
	conf.writeEntry("Version", (int)c.nVersion);
	if (c.bHasName) {
		conf.setGroup("Project");
		conf.writeEntry("Name", c.sName);
	}
	if (c.bOptions)
		writeOptions(&conf, c.opt);
	if (c.bSession) {
		Session sess;
		sess.fllOpenFiles.setAutoDelete(true);
		sess.fllBookmarks.setAutoDelete(true);
		flListFromStringList(sess.fllOpenFiles, c.slOpenFiles);
		flListFromStringList(sess.fllBookmarks, c.slBookmarks);
		sess.sLastFile = c.sLastFile;
		sess.slQueryFiles = c.slQueryFiles;
		sess.slCallTreeFiles = c.slCallTreeFiles;
		sess.sMakeCmd = c.sMakeCmd;
		sess.sMakeRoot = c.sMakeRoot;
		storeSession(&conf, sess);
	}
	for (QValueList<RawEntry>::ConstIterator itr = c.raw.begin();
		itr != c.raw.end(); ++itr) {
		conf.setGroup((*itr).sGroup);
		conf.writeEntry((*itr).sKey, (*itr).sValue);
	}
	conf.sync();
	return 0;
}

static QString b2s(bool b)
{
	return b ? "true" : "false";
}

static void dumpList(QTextStream& out, const char* szName, const QStringList& sl)
{
	out << szName << ".count=" << sl.count() << "\n";
	for (QStringList::ConstIterator itr = sl.begin(); itr != sl.end(); ++itr)
		out << szName << "[]=" << escapeValue(*itr) << "\n";
}

static int doRead(const QString& sDir)
{
	QTextStream out(stdout, IO_WriteOnly);
	out.setEncoding(QTextStream::UnicodeUTF8);
	
	/* 1.6.2 Project::open() */
	QDir dir(sDir);
	if (!dir.exists()) {
		out << "open=error\n";
		return 0;
	}
	
	KConfig* m_pConf = new KConfig(sDir + "/cscope.proj");
	m_pConf->setGroup("");
	if (m_pConf->readUnsignedNumEntry("Version", 0) != PROJECT_CONFIG_VER) {
		out << "open=error\n";
		delete m_pConf;
		return 0;
	}
	
	m_pConf->setGroup("Project");
	QString m_sName = m_pConf->readEntry("Name");
	if (m_sName == QString::null) {
		out << "open=error\n";
		delete m_pConf;
		return 0;
	}
	/* end of Project::open() */
	
	Options opt;
	getOptions(m_pConf, opt);
	
	m_pConf->setGroup("Project");
	QString sTypes = m_pConf->readEntry("FileTypes");
	
	Session sess;
	sess.fllOpenFiles.setAutoDelete(true);
	sess.fllBookmarks.setAutoDelete(true);
	loadSession(m_pConf, sess, opt.sSrcRootPath);
	
	QStringList slOpenFiles, slBookmarks;
	stringListFromFlList(slOpenFiles, sess.fllOpenFiles);
	stringListFromFlList(slBookmarks, sess.fllBookmarks);
	
	out << "open=ok\n";
	out << "name=" << escapeValue(m_sName) << "\n";
	out << "filetypes.raw=" << escapeValue(sTypes) << "\n";
	out << "opt.sSrcRootPath=" << escapeValue(opt.sSrcRootPath) << "\n";
	dumpList(out, "opt.slFileTypes", opt.slFileTypes);
	out << "opt.bKernel=" << b2s(opt.bKernel) << "\n";
	out << "opt.bInvIndex=" << b2s(opt.bInvIndex) << "\n";
	out << "opt.bNoCompress=" << b2s(opt.bNoCompress) << "\n";
	out << "opt.bSlowPathDef=" << b2s(opt.bSlowPathDef) << "\n";
	out << "opt.nAutoRebuildTime=" << opt.nAutoRebuildTime << "\n";
	out << "opt.bACEnabled=" << b2s(opt.bACEnabled) << "\n";
	out << "opt.nACMinChars=" << opt.nACMinChars << "\n";
	out << "opt.nACDelay=" << opt.nACDelay << "\n";
	out << "opt.nACMaxEntries=" << opt.nACMaxEntries << "\n";
	out << "opt.nTabWidth=" << opt.nTabWidth << "\n";
	out << "opt.sCtagsCmd=" << escapeValue(opt.sCtagsCmd) << "\n";
	dumpList(out, "sess.OpenFiles", slOpenFiles);
	out << "sess.sLastFile=" << escapeValue(sess.sLastFile) << "\n";
	dumpList(out, "sess.QueryFiles", sess.slQueryFiles);
	dumpList(out, "sess.CallTreeFiles", sess.slCallTreeFiles);
	dumpList(out, "sess.Bookmarks", slBookmarks);
	out << "sess.sMakeCmd=" << escapeValue(sess.sMakeCmd) << "\n";
	out << "sess.sMakeRoot=" << escapeValue(sess.sMakeRoot) << "\n";
	
	delete m_pConf;
	return 0;
}

int main(int argc, char** argv)
{
	KInstance inst("kde3projtool");
	
	if (argc == 4 && QString(argv[1]) == "write")
		return doWrite(QFile::decodeName(argv[2]), QFile::decodeName(argv[3]));
	if (argc == 3 && QString(argv[1]) == "read")
		return doRead(QFile::decodeName(argv[2]));
	
	fprintf(stderr, "usage: kde3projtool write <case.in> <dir> | read <dir>\n");
	return 2;
}
