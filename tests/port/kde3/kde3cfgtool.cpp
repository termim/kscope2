/*
 * kde3cfgtool.cpp - writes and reads the KScope global configuration file
 * (kscoperc) with KDE 3 KConfig, exactly as KScope 1.6.2 did.
 *
 * This is ground truth for the Qt 6 port: it is compiled and run inside the
 * reference image (tools/reference, Debian lenny with kdelibs 3.5) by
 * kde3cfgtool.sh, never by CMake. The blocks marked "1.6.2" are copies of
 * src/kscopeconfig.h and src/kscopeconfig.cpp at tag v1.6.2, with
 * kapp->config() replaced by a KConfig object on the given file, and without
 * loadWorkspace()/storeWorkspace() (the KDE 3 dock layout is not portable).
 *
 * Usage:
 *   kde3cfgtool write <case.in> <file>   create <file> from a case
 *   kde3cfgtool read <file>              print the dump of <file>
 *
 * "write" starts like a first run followed by "Defaults" in the preferences
 * dialogue: load() on the missing file (fills the default fonts), then
 * loadDefault() (all built-in defaults), then the case values through the
 * setters, store(), and finally the raw entries of the case.
 *
 * Case file (one key=value per line, # comments; values use the escapes \\ \n
 * \t \s of tests/port/projcase.h):
 *   cscope=, ctags=, dot=          programme paths
 *   showtaglist=0|1
 *   editor=<int>,<int>             editor splitter sizes
 *   recent[]=<path>                recent projects, newest first (repeatable)
 *   color.<Key>=#rrggbb            <Key> as in the Colors group
 *   font.<Key>=<family>|<pointSize>|<bold 0/1>|<italic 0/1>
 *   opt.<Key>=<value>              every key of the Options group (booleans
 *                                  0/1, enumerations as numbers)
 *   raw.<Group>/<Key>=<value>      written verbatim after store()
 *
 * Dump (read): cscope, ctags, dot, showtaglist, editor, recent.count,
 * recent[], color.<Key> (#rrggbb in lower case, or "invalid"), font.<Key>
 * (<family>|<pointSize>|<bold>|<italic>, or "default" when the Fonts group has
 * no such key), opt.<Key> in Options order, firsttime, showwelcomedlg.
 * Booleans are 0/1. The Qt 6 side (tests/port/cfgcase.cpp) produces the same
 * dump.
 *
 * Exit status: 0 success, 1 failure, 2 usage error.
 */

#include <stdio.h>
#include <qcolor.h>
#include <qfile.h>
#include <qfont.h>
#include <qstring.h>
#include <qstringlist.h>
#include <qtextstream.h>
#include <qvaluelist.h>
#include <kconfig.h>
#include <kglobalsettings.h>
#include <kinstance.h>

/* --- 1.6.2: src/kscopeconfig.h --------------------------------------------- */
typedef QValueList<int> SPLIT_SIZES;

class KScopeConfig
{
public:
	enum ColorElement { FileListFore = 0, FileListBack, TagListFore,
		TagListBack, QueryWindowFore, QueryWindowBack, GraphBack,
		GraphNode, GraphText, GraphMultiCall, LAST_COLOR = GraphMultiCall };
	enum FontElement { FileList = 0, TagList, QueryWindow, Graph,
		LAST_FONT = Graph };
	enum CtagSort { NameAsc = 0, NameDes, LineAsc, LineDes, TypeAsc,
		TypeDes };
	enum SysProfile { Fast, Slow };
	enum EditorPopup { Embedded, KScopeOnly };

	KScopeConfig(KConfig* pConf) : m_bFontsChanged(false), m_pConf(pConf) {}

	void load();
	void loadDefault();
	void store();
	bool isFirstTime();
	bool showWelcomeDlg();

	struct ConfParams {
		QString sCscopePath;
		QString sCtagsPath;
		QString sDotPath;
		bool bShowTagList;
		SPLIT_SIZES siEditor;
		QColor clrs[LAST_COLOR + 1];
		QFont fonts[LAST_FONT + 1];
		CtagSort ctagSortOrder;
		bool bReadOnlyMode;
		bool bLoadLastProj;
		bool bAutoTagHl;
		bool bBriefQueryCaptions;
		bool bWarnModifiedOnDisk;
		bool bAutoSortFiles;
		QString sExtEditor;
		SysProfile profile;
		EditorPopup popup;
		QString sGraphOrient;
		int nGraphMaxNodeDegree;
		int nDefGraphView;
	};

	/* Public here so that the tool can apply cases and dump without one
	   accessor per value; the 1.6.2 setters only assign these members
	   (setFont() also sets m_bFontsChanged). */
	QStringList m_slProjects;
	ConfParams m_cp;
	static ConfParams s_cpDef;
	bool m_bFontsChanged;

private:
	KConfig* m_pConf;
};

/* --- 1.6.2: src/kscopeconfig.cpp ------------------------------------------- */
#define SHOW_WELCOME_ENTRY "ShowWelcomeDlg"

struct ElementInfo
{
	const char* szName;
	const char* szEntry;
};

const ElementInfo eiColors[] = {
	{ "File List (Foreground)", "FileListFore" },
	{ "File List (Background)", "FileListBack" },
	{ "Tag List (Foreground)", "TagListFore" },
	{ "Tag List (Background)", "TagListBack" },
	{ "Query Window (Foreground)", "QueryListFore" },
	{ "Query Window (Background)", "QueryListBack" },
	{ "Call Graph (Background)", "GraphBack" },
	{ "Call Graph (Nodes)", "GraphNode" },
	{ "Call Graph (Text)", "GraphText" },
	{ "Call Graph (Multi-Call Nodes)", "GraphMultiCall" }
};

const ElementInfo eiFonts[] = {
	{ "File List", "FileList" },
	{ "Tag List", "TagList" },
	{ "Query Page", "QueryList" },
	{ "Call Graph", "Graph" }
};

#define COLOR_NAME(_i)	eiColors[_i].szName
#define COLOR_ENTRY(_i)	eiColors[_i].szEntry
#define FONT_NAME(_i)	eiFonts[_i].szName
#define FONT_ENTRY(_i)	eiFonts[_i].szEntry

KScopeConfig::ConfParams KScopeConfig::s_cpDef = {
	"/usr/bin/cscope", // Cscope path
	"/usr/bin/ctags", // Ctags path
	"/usr/bin/dot", // Dot path
	true, // Show the tag list
	SPLIT_SIZES(), // Tag list width
	{
		QColor(Qt::black), // File list foreground
		QColor(Qt::white), // File list background
		QColor(Qt::black), // Tag list foreground
		QColor(Qt::white), // Tag list background
		QColor(Qt::black), // Query page foreground
		QColor(Qt::white), // Query page background
		QColor("#c0c0c0"), // Call graph background
		QColor("#c0ff80"), // Call graph nodes
		QColor(Qt::black), // Call graph text
		QColor("#ff8000")
	},
	{
		QFont(), // Font definitions are overriden in load()
		QFont(),
		QFont(),
		QFont()
	},
	NameAsc, // Ctags sort order
	false, // Read-only mode
	true, // Load last project
	true, // Automatic tag highlighting
	false, // Brief query captions
	true, // Warn when file is modified on the disk
	true, // Sort files when a project is loaded
	"kate --line %L %F", // External editor example
	Fast, // System profile
	Embedded, // Editor context menu
	"TB",  // Call graph orientation
	10, // Maximum calls per graph node
	0 // Default graph view
};

void KScopeConfig::load()
{
	uint i;

	KConfig* pConf = m_pConf;

	// Need a working instance to get the system's default font (cannot be
	// initialised statically)
	s_cpDef.fonts[FileList] = KGlobalSettings::generalFont();
	s_cpDef.fonts[TagList] = KGlobalSettings::generalFont();
	s_cpDef.fonts[QueryWindow] = KGlobalSettings::generalFont();
	s_cpDef.fonts[Graph] = KGlobalSettings::generalFont();

	// Read the paths to required executables
	pConf->setGroup("Programs");
	m_cp.sCscopePath = pConf->readEntry("CScope");
	m_cp.sCtagsPath = pConf->readEntry("CTags");
	m_cp.sDotPath = pConf->readEntry("Dot");

	// Read size and position parameters
	pConf->setGroup("Geometry");
	m_cp.bShowTagList = pConf->readBoolEntry("ShowTagList",
		s_cpDef.bShowTagList);
	m_cp.siEditor = pConf->readIntListEntry("Editor");
	if (m_cp.siEditor.empty())
		m_cp.siEditor << 200 << 800;

	// Read the recent projects list
	pConf->setGroup("Projects");
	m_slProjects = pConf->readListEntry("Recent");

	// Read colour settings
	pConf->setGroup("Colors");
	for (i = 0; i <= LAST_COLOR; i++) {
		m_cp.clrs[i] = pConf->readColorEntry(COLOR_ENTRY(i),
			&s_cpDef.clrs[i]);
	}

	// Read font settings
	pConf->setGroup("Fonts");
	for (i = 0; i <= LAST_FONT; i++) {
		m_cp.fonts[i] = pConf->readFontEntry(FONT_ENTRY(i),
			&s_cpDef.fonts[i]);
	}

	// Other options
	pConf->setGroup("Options");
	m_cp.ctagSortOrder =
		(CtagSort)pConf->readUnsignedNumEntry("CtagSortOrder",
		s_cpDef.ctagSortOrder);
	m_cp.bReadOnlyMode = pConf->readBoolEntry("ReadOnlyMode",
		s_cpDef.bReadOnlyMode);
	m_cp.bLoadLastProj = pConf->readBoolEntry("LoadLastProj",
		s_cpDef.bLoadLastProj);
	m_cp.bAutoTagHl = pConf->readBoolEntry("AutoTagHl",
		s_cpDef.bAutoTagHl);
	m_cp.bBriefQueryCaptions = pConf->readBoolEntry("BriefQueryCaptions",
		s_cpDef.bBriefQueryCaptions);
	m_cp.bWarnModifiedOnDisk = pConf->readBoolEntry("WarnModifiedOnDisk",
		s_cpDef.bWarnModifiedOnDisk);
	m_cp.bAutoSortFiles = pConf->readBoolEntry("AutoSortFiles",
		s_cpDef.bAutoSortFiles);
	m_cp.sExtEditor = pConf->readEntry("ExternalEditor", s_cpDef.sExtEditor);
	m_cp.profile = (SysProfile)pConf->readUnsignedNumEntry("SystemProfile",
		s_cpDef.profile);
	m_cp.popup = (EditorPopup)pConf->readUnsignedNumEntry("EditorPopup",
		s_cpDef.popup);
	m_cp.sGraphOrient = pConf->readEntry("GraphOrientation",
		s_cpDef.sGraphOrient);
	m_cp.nGraphMaxNodeDegree = pConf->readNumEntry("GraphMaxNodeDegree",
		s_cpDef.nGraphMaxNodeDegree);
	m_cp.nDefGraphView = pConf->readNumEntry("DefGraphView",
		s_cpDef.nDefGraphView);
}

void KScopeConfig::loadDefault()
{
	m_cp = s_cpDef;
}

void KScopeConfig::store()
{
	uint i;

	KConfig* pConf = m_pConf;

	// Write the paths to required executables
	pConf->setGroup("Programs");
	pConf->writeEntry("CScope", m_cp.sCscopePath);
	pConf->writeEntry("CTags", m_cp.sCtagsPath);
	pConf->writeEntry("Dot", m_cp.sDotPath);

	// Write size and position parameters
	pConf->setGroup("Geometry");
	pConf->writeEntry("ShowTagList", m_cp.bShowTagList);
	pConf->writeEntry("Editor", m_cp.siEditor);

	// Write the recent projects list
	pConf->setGroup("Projects");
	pConf->writeEntry("Recent", m_slProjects);

	// Write colour settings
	pConf->setGroup("Colors");
	for (i = 0; i <= LAST_COLOR; i++)
		pConf->writeEntry(COLOR_ENTRY(i), m_cp.clrs[i]);

	// Write font settings
	if (m_bFontsChanged) {
		pConf->setGroup("Fonts");
		for (i = 0; i <= LAST_FONT; i++)
			pConf->writeEntry(FONT_ENTRY(i), m_cp.fonts[i]);

		m_bFontsChanged = false;
	}

	// Other options
	pConf->setGroup("Options");
	pConf->writeEntry("CtagSortOrder", (uint)m_cp.ctagSortOrder);
	pConf->writeEntry("ReadOnlyMode", m_cp.bReadOnlyMode);
	pConf->writeEntry("LoadLastProj", m_cp.bLoadLastProj);
	pConf->writeEntry("AutoTagHl", m_cp.bAutoTagHl);
	pConf->writeEntry("BriefQueryCaptions", m_cp.bBriefQueryCaptions);
	pConf->writeEntry("WarnModifiedOnDisk", m_cp.bWarnModifiedOnDisk);
	pConf->writeEntry("AutoSortFiles", m_cp.bAutoSortFiles);
	pConf->writeEntry("ExternalEditor", m_cp.sExtEditor);
	pConf->writeEntry("SystemProfile", (uint)m_cp.profile);
	pConf->writeEntry("EditorPopup", (uint)m_cp.popup);
	pConf->writeEntry("GraphOrientation", m_cp.sGraphOrient);
	pConf->writeEntry("GraphMaxNodeDegree", m_cp.nGraphMaxNodeDegree);
	pConf->writeEntry("DefGraphView", m_cp.nDefGraphView);

	// Do not report it's the first time on the next run
	pConf->setGroup("General");
	pConf->writeEntry("FirstTime", false);
	pConf->writeEntry(SHOW_WELCOME_ENTRY, false);
}

bool KScopeConfig::isFirstTime()
{
	KConfig* pConf = m_pConf;

	pConf->setGroup("General");
	return pConf->readBoolEntry("FirstTime", true);
}

bool KScopeConfig::showWelcomeDlg()
{
	KConfig* pConf = m_pConf;

	pConf->setGroup("General");
	return pConf->readBoolEntry(SHOW_WELCOME_ENTRY, true);
}
/* --- end of 1.6.2 copies --------------------------------------------------- */

/* --- Case and dump format (same rules as tests/port/cfgcase.cpp) ----------- */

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

/* Keys of the Options group, in the order of KScopeConfig::store() */
static const char* const s_aszOptions[] = {
	"CtagSortOrder", "ReadOnlyMode", "LoadLastProj", "AutoTagHl",
	"BriefQueryCaptions", "WarnModifiedOnDisk", "AutoSortFiles",
	"ExternalEditor", "SystemProfile", "EditorPopup", "GraphOrientation",
	"GraphMaxNodeDegree", "DefGraphView", 0
};

struct RawEntry {
	QString sGroup;
	QString sKey;
	QString sValue;
};

static int findEntry(const ElementInfo* pInfo, uint nCount, const QString& sKey)
{
	for (uint i = 0; i < nCount; i++) {
		if (sKey == pInfo[i].szEntry)
			return (int)i;
	}
	return -1;
}

static bool setOption(KScopeConfig& conf, const QString& sKey,
	const QString& sVal)
{
	KScopeConfig::ConfParams& cp = conf.m_cp;
	bool b = (sVal == "1");

	if (sKey == "CtagSortOrder")
		cp.ctagSortOrder = (KScopeConfig::CtagSort)sVal.toUInt();
	else if (sKey == "ReadOnlyMode") cp.bReadOnlyMode = b;
	else if (sKey == "LoadLastProj") cp.bLoadLastProj = b;
	else if (sKey == "AutoTagHl") cp.bAutoTagHl = b;
	else if (sKey == "BriefQueryCaptions") cp.bBriefQueryCaptions = b;
	else if (sKey == "WarnModifiedOnDisk") cp.bWarnModifiedOnDisk = b;
	else if (sKey == "AutoSortFiles") cp.bAutoSortFiles = b;
	else if (sKey == "ExternalEditor") cp.sExtEditor = sVal;
	else if (sKey == "SystemProfile")
		cp.profile = (KScopeConfig::SysProfile)sVal.toUInt();
	else if (sKey == "EditorPopup")
		cp.popup = (KScopeConfig::EditorPopup)sVal.toUInt();
	else if (sKey == "GraphOrientation") cp.sGraphOrient = sVal;
	else if (sKey == "GraphMaxNodeDegree") cp.nGraphMaxNodeDegree = sVal.toInt();
	else if (sKey == "DefGraphView") cp.nDefGraphView = sVal.toInt();
	else
		return false;

	return true;
}

static QString optionValue(const KScopeConfig& conf, const QString& sKey)
{
	const KScopeConfig::ConfParams& cp = conf.m_cp;

	if (sKey == "CtagSortOrder") return QString::number((uint)cp.ctagSortOrder);
	if (sKey == "ReadOnlyMode") return cp.bReadOnlyMode ? "1" : "0";
	if (sKey == "LoadLastProj") return cp.bLoadLastProj ? "1" : "0";
	if (sKey == "AutoTagHl") return cp.bAutoTagHl ? "1" : "0";
	if (sKey == "BriefQueryCaptions") return cp.bBriefQueryCaptions ? "1" : "0";
	if (sKey == "WarnModifiedOnDisk") return cp.bWarnModifiedOnDisk ? "1" : "0";
	if (sKey == "AutoSortFiles") return cp.bAutoSortFiles ? "1" : "0";
	if (sKey == "ExternalEditor") return escapeValue(cp.sExtEditor);
	if (sKey == "SystemProfile") return QString::number((uint)cp.profile);
	if (sKey == "EditorPopup") return QString::number((uint)cp.popup);
	if (sKey == "GraphOrientation") return escapeValue(cp.sGraphOrient);
	if (sKey == "GraphMaxNodeDegree") return QString::number(cp.nGraphMaxNodeDegree);
	if (sKey == "DefGraphView") return QString::number(cp.nDefGraphView);
	return QString::null;
}

static bool applyCase(const QString& sPath, KScopeConfig& conf,
	QValueList<RawEntry>& raw)
{
	QFile file(sPath);
	QStringList slRecent;

	if (!file.open(IO_ReadOnly)) {
		fprintf(stderr, "kde3cfgtool: cannot read %s\n", sPath.local8Bit().data());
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
			fprintf(stderr, "kde3cfgtool: bad line: %s\n", sLine.utf8().data());
			return false;
		}

		QString sKey = sLine.left(nEq);
		QString sVal = unescapeValue(sLine.mid(nEq + 1));
		bool bOk = true;

		if (sKey == "cscope") conf.m_cp.sCscopePath = sVal;
		else if (sKey == "ctags") conf.m_cp.sCtagsPath = sVal;
		else if (sKey == "dot") conf.m_cp.sDotPath = sVal;
		else if (sKey == "showtaglist") conf.m_cp.bShowTagList = (sVal == "1");
		else if (sKey == "editor") {
			conf.m_cp.siEditor.clear();
			QStringList sl = QStringList::split(',', sVal);
			for (QStringList::ConstIterator itr = sl.begin(); itr != sl.end();
				++itr)
				conf.m_cp.siEditor.append((*itr).toInt());
		}
		else if (sKey == "recent[]") slRecent.append(sVal);
		else if (sKey.startsWith("color.")) {
			int i = findEntry(eiColors, KScopeConfig::LAST_COLOR + 1, sKey.mid(6));
			bOk = (i >= 0);
			if (bOk)
				conf.m_cp.clrs[i] = QColor(sVal);
		}
		else if (sKey.startsWith("font.")) {
			int i = findEntry(eiFonts, KScopeConfig::LAST_FONT + 1, sKey.mid(5));
			QStringList sl = QStringList::split('|', sVal, true);
			bOk = (i >= 0 && sl.count() == 4);
			if (bOk) {
				QFont font(sl[0]);
				font.setPointSize(sl[1].toInt());
				font.setBold(sl[2] == "1");
				font.setItalic(sl[3] == "1");
				/* KScopeConfig::setFont() */
				conf.m_bFontsChanged = true;
				conf.m_cp.fonts[i] = font;
			}
		}
		else if (sKey.startsWith("opt.")) bOk = setOption(conf, sKey.mid(4), sVal);
		else if (sKey.startsWith("raw.")) {
			RawEntry e;
			QString sGK = sKey.mid(4);
			int nSlash = sGK.findRev('/');
			e.sGroup = sGK.left(nSlash);
			e.sKey = sGK.mid(nSlash + 1);
			e.sValue = sVal;
			raw.append(e);
		}
		else
			bOk = false;

		if (!bOk) {
			fprintf(stderr, "kde3cfgtool: bad line: %s\n", sLine.utf8().data());
			return false;
		}
	}

	/* KScopeConfig::addRecentProject() prepends: add the oldest first */
	for (int i = (int)slRecent.count() - 1; i >= 0; i--) {
		conf.m_slProjects.remove(slRecent[i]);
		conf.m_slProjects.prepend(slRecent[i]);
	}

	return true;
}

static int doWrite(const QString& sCase, const QString& sFile)
{
	QValueList<RawEntry> raw;

	if (QFile::exists(sFile)) {
		fprintf(stderr, "kde3cfgtool: %s already exists\n",
			sFile.local8Bit().data());
		return 1;
	}

	KConfig conf(sFile, false, false);
	KScopeConfig cfg(&conf);

	cfg.load();
	cfg.loadDefault();
	if (!applyCase(sCase, cfg, raw))
		return 1;
	cfg.store();

	for (QValueList<RawEntry>::ConstIterator itr = raw.begin();
		itr != raw.end(); ++itr) {
		conf.setGroup((*itr).sGroup);
		conf.writeEntry((*itr).sKey, (*itr).sValue);
	}
	conf.sync();
	return 0;
}

static QString colorValue(const QColor& clr)
{
	if (!clr.isValid())
		return "invalid";

	QString s;
	s.sprintf("#%02x%02x%02x", clr.red(), clr.green(), clr.blue());
	return s;
}

static int doRead(const QString& sFile)
{
	QTextStream out(stdout, IO_WriteOnly);
	out.setEncoding(QTextStream::UnicodeUTF8);

	KConfig conf(sFile, true, false);
	KScopeConfig cfg(&conf);
	const KScopeConfig::ConfParams& cp = cfg.m_cp;
	uint i;

	cfg.load();

	out << "cscope=" << escapeValue(cp.sCscopePath) << "\n";
	out << "ctags=" << escapeValue(cp.sCtagsPath) << "\n";
	out << "dot=" << escapeValue(cp.sDotPath) << "\n";
	out << "showtaglist=" << (cp.bShowTagList ? "1" : "0") << "\n";

	QStringList slSizes;
	for (SPLIT_SIZES::ConstIterator itr = cp.siEditor.begin();
		itr != cp.siEditor.end(); ++itr)
		slSizes.append(QString::number(*itr));
	out << "editor=" << slSizes.join(",") << "\n";

	out << "recent.count=" << cfg.m_slProjects.count() << "\n";
	for (QStringList::ConstIterator itr = cfg.m_slProjects.begin();
		itr != cfg.m_slProjects.end(); ++itr)
		out << "recent[]=" << escapeValue(*itr) << "\n";

	for (i = 0; i <= KScopeConfig::LAST_COLOR; i++) {
		out << "color." << COLOR_ENTRY(i) << "=" << colorValue(cp.clrs[i])
			<< "\n";
	}

	conf.setGroup("Fonts");
	for (i = 0; i <= KScopeConfig::LAST_FONT; i++) {
		const QFont& font = cp.fonts[i];
		out << "font." << FONT_ENTRY(i) << "=";
		if (!conf.hasKey(FONT_ENTRY(i)))
			out << "default\n";
		else
			out << escapeValue(font.family()) << "|" << font.pointSize() << "|"
				<< (font.bold() ? "1" : "0") << "|"
				<< (font.italic() ? "1" : "0") << "\n";
	}

	for (i = 0; s_aszOptions[i]; i++) {
		out << "opt." << s_aszOptions[i] << "="
			<< optionValue(cfg, s_aszOptions[i]) << "\n";
	}

	out << "firsttime=" << (cfg.isFirstTime() ? "1" : "0") << "\n";
	out << "showwelcomedlg=" << (cfg.showWelcomeDlg() ? "1" : "0") << "\n";
	return 0;
}

int main(int argc, char** argv)
{
	KInstance inst("kde3cfgtool");

	if (argc == 4 && QString(argv[1]) == "write")
		return doWrite(QFile::decodeName(argv[2]), QFile::decodeName(argv[3]));
	if (argc == 3 && QString(argv[1]) == "read")
		return doRead(QFile::decodeName(argv[2]));

	fprintf(stderr, "usage: kde3cfgtool write <case.in> <file> | read <file>\n");
	return 2;
}
