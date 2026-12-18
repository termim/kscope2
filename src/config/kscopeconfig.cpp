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
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QLoggingCategory>
#include <QStandardPaths>
#include <KConfig>
#include <KConfigGroup>
#include "config/kscopeconfig.h"
#include "config/configutil.h"

Q_LOGGING_CATEGORY(lcConfig, "kscope.config", QtInfoMsg)

// NOTE:
// This configuration file entry controls whether the welcome dialogue is
// displayed. Normally it only needs to be shown once, but the entry's name
// can be changed across versions to force the display of new information.
#define SHOW_WELCOME_ENTRY "ShowWelcomeDlg"

// The main window layout (QMainWindow::saveState()), group Workspace. The name
// differs from every dock layout key of KScope 1.6, which ignores it.
#define WORKSPACE_STATE_ENTRY "Qt6State"

/**
 * Stores the display name and the configuration file entry for a configurable
 * GUI element.
 * @author	Elad Lahav
 */
struct ElementInfo
{
	/** The display name of the element. */
	const char* szName;
	
	/** The configuration file entry. */
	const char* szEntry;
};

/**
 * A list of GUI elements for which the colour can be configured.
 */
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

/**
 * A list of GUI elements for which the font can be configured.
 */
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
	0, // Default graph view
	DesktopDefault, // Toolbar buttons
	true, // List directories first in the file tree
	false, // Show hidden files in the file tree
	"" // Image program
};

/**
 * Class constructor.
 * The configuration file is opened on first use: call setFilePath() before
 * load() to use a file other than defaultFilePath().
 */
KScopeConfig::KScopeConfig() : m_bFontsChanged(false)
{
}

/**
 * Class destructor.
 */
KScopeConfig::~KScopeConfig()
{
}

/**
 * Selects the configuration file.
 * Any open file is closed (without writing it): call store() first to keep
 * changes. An explicit path is never filled from the KScope 1.6 file (no
 * migration). Used by tests and tools; the application uses the default.
 * @param	sPath	The file path; empty selects defaultFilePath()
 */
void KScopeConfig::setFilePath(const QString& sPath)
{
	m_pConf.reset();
	m_sFilePath = sPath;
	qCDebug(lcConfig) << "configuration file set to" << getFilePath();
}

/**
 * @return	The path of the configuration file in use
 */
QString KScopeConfig::getFilePath() const
{
	return m_sFilePath.isEmpty() ? defaultFilePath() : m_sFilePath;
}

/**
 * @return	The default configuration file, kscoperc in the user's
 *			configuration directory (~/.config/kscoperc, the file KF6 uses for
 *			an application named "kscope")
 */
QString KScopeConfig::defaultFilePath()
{
	return QStandardPaths::writableLocation(
		QStandardPaths::GenericConfigLocation) + QLatin1String("/kscoperc");
}

/**
 * @return	The configuration file of KScope 1.6:
 *			$KDEHOME/share/config/kscoperc, where KDEHOME defaults to ~/.kde
 */
QString KScopeConfig::legacyFilePath()
{
	QString sKdeHome = qEnvironmentVariable("KDEHOME");
	
	if (sKdeHome.isEmpty())
		sKdeHome = QDir::homePath() + QLatin1String("/.kde");
	
	return sKdeHome + QLatin1String("/share/config/kscoperc");
}

/**
 * Opens the configuration file on first use.
 * When the default file is used and does not exist yet, an existing
 * file of KScope 1.6 (legacyFilePath()) is copied to it first. That file is
 * not changed.
 * @return	The configuration object
 */
KConfig* KScopeConfig::conf()
{
	QString sPath, sLegacy;
	
	if (m_pConf)
		return m_pConf.get();
	
	sPath = getFilePath();
	sLegacy = legacyFilePath();
	if (m_sFilePath.isEmpty() && !QFile::exists(sPath) &&
		QFile::exists(sLegacy)) {
		QDir().mkpath(QFileInfo(sPath).absolutePath());
		if (QFile::copy(sLegacy, sPath)) {
			qCInfo(lcConfig) << "migrated settings from" << sLegacy << "to"
				<< sPath;
		}
		else {
			qCWarning(lcConfig) << "cannot copy the settings from" << sLegacy
				<< "to" << sPath << "- starting with default settings";
		}
	}
	
	m_pConf.reset(new KConfig(sPath, KConfig::SimpleConfig));
	qCDebug(lcConfig) << "opened" << sPath;
	return m_pConf.get();
}

/**
 * Sets the default fonts to the desktop's general font.
 * Needs a QGuiApplication, so it cannot be done in the static initialisation
 * of s_cpDef.
 */
void KScopeConfig::fillDefaultFonts()
{
	for (uint i = 0; i <= LAST_FONT; i++)
		s_cpDef.fonts[i] =
			QFontDatabase::systemFont(QFontDatabase::GeneralFont);
}

namespace
{

/**
 * Reads an enumeration value stored as an unsigned number.
 * A value above the last enumerator is replaced by the default.
 * @param	g			The group to read from
 * @param	pKey		The entry key
 * @param	nDefault	The value of a missing, unparsable or invalid entry
 * @param	nMax		The value of the last enumerator
 * @return	The value
 */
uint readEnum(const KConfigGroup& g, const char* pKey, uint nDefault, uint nMax)
{
	uint nValue = g.readEntry(pKey, nDefault);
	
	if (nValue <= nMax)
		return nValue;
	
	qCWarning(lcConfig) << "invalid value" << nValue << "for" << pKey
		<< "using the default" << nDefault;
	return nDefault;
}

/**
 * Reads a colour.
 * KConfig returns an invalid colour for some unusable values, such as
 * "invalid", an unknown name or an empty one; these give the default, too.
 * @param	g			The group to read from
 * @param	pKey		The entry key
 * @param	clrDefault	The colour of a missing or unusable entry
 * @return	The colour
 */
QColor readColor(const KConfigGroup& g, const char* pKey,
	const QColor& clrDefault)
{
	QColor clr = g.readEntry(pKey, clrDefault);
	
	if (clr.isValid())
		return clr;
	
	qCWarning(lcConfig) << "invalid colour for" << pKey
		<< "using the default" << clrDefault.name();
	return clrDefault;
}

} // namespace

/**
 * Reads KScope's parameters from the configuration file.
 */
void KScopeConfig::load()
{
	uint i;
	
	// The default fonts depend on the desktop
	fillDefaultFonts();
	
	// Read the paths to required executables (no default)
	KConfigGroup grp = conf()->group(QStringLiteral("Programs"));
	m_cp.sCscopePath = grp.readEntry("CScope", QString());
	m_cp.sCtagsPath = grp.readEntry("CTags", QString());
	m_cp.sDotPath = grp.readEntry("Dot", QString());

	// Read size and position parameters
	grp = conf()->group(QStringLiteral("Geometry"));
	m_cp.bShowTagList = grp.readEntry("ShowTagList", s_cpDef.bShowTagList);
	m_cp.siEditor = grp.readEntry("Editor", SPLIT_SIZES());
	if (m_cp.siEditor.isEmpty())
		m_cp.siEditor << 200 << 800;

	// Read the recent projects list
	grp = conf()->group(QStringLiteral("Projects"));
	m_slProjects = grp.readEntry("Recent", QStringList());
	m_slProjects.removeAll(QString());

	// Read colour settings
	grp = conf()->group(QStringLiteral("Colors"));
	for (i = 0; i <= LAST_COLOR; i++)
		m_cp.clrs[i] = readColor(grp, COLOR_ENTRY(i), s_cpDef.clrs[i]);

	// Read font settings
	grp = conf()->group(QStringLiteral("Fonts"));
	for (i = 0; i <= LAST_FONT; i++)
		m_cp.fonts[i] = grp.readEntry(FONT_ENTRY(i), s_cpDef.fonts[i]);
	
	// Other options
	grp = conf()->group(QStringLiteral("Options"));
	m_cp.ctagSortOrder = (CtagSort)readEnum(grp, "CtagSortOrder",
		s_cpDef.ctagSortOrder, TypeDes);
	m_cp.bReadOnlyMode = grp.readEntry("ReadOnlyMode", s_cpDef.bReadOnlyMode);
	m_cp.bLoadLastProj = grp.readEntry("LoadLastProj", s_cpDef.bLoadLastProj);
	m_cp.bAutoTagHl = grp.readEntry("AutoTagHl", s_cpDef.bAutoTagHl);
	m_cp.bBriefQueryCaptions = grp.readEntry("BriefQueryCaptions",
		s_cpDef.bBriefQueryCaptions);
	m_cp.bWarnModifiedOnDisk = grp.readEntry("WarnModifiedOnDisk",
		s_cpDef.bWarnModifiedOnDisk);
	m_cp.bAutoSortFiles = grp.readEntry("AutoSortFiles",
		s_cpDef.bAutoSortFiles);
	m_cp.sExtEditor = grp.readEntry("ExternalEditor", s_cpDef.sExtEditor);
	m_cp.profile = (SysProfile)readEnum(grp, "SystemProfile", s_cpDef.profile,
		Slow);
	m_cp.popup = (EditorPopup)readEnum(grp, "EditorPopup", s_cpDef.popup,
		KScopeOnly);
	m_cp.sGraphOrient = grp.readEntry("GraphOrientation", s_cpDef.sGraphOrient);
	m_cp.nGraphMaxNodeDegree = grp.readEntry("GraphMaxNodeDegree",
		s_cpDef.nGraphMaxNodeDegree);
	m_cp.nDefGraphView = grp.readEntry("DefGraphView", s_cpDef.nDefGraphView);
	m_cp.toolBarStyle = (ToolBarStyle)readEnum(grp, "ToolBarStyle",
		s_cpDef.toolBarStyle, IconsAndText);
	m_cp.bTreeDirsFirst = grp.readEntry("TreeDirsFirst",
		s_cpDef.bTreeDirsFirst);
	m_cp.bTreeShowHidden = grp.readEntry("TreeShowHidden",
		s_cpDef.bTreeShowHidden);
	m_cp.sImageViewer = grp.readEntry("ImageViewer", s_cpDef.sImageViewer);
	
	// Main window layout; the dock keys of KScope 1.6 in this group are
	// not used and stay untouched
	loadWorkspaceState();
	
	qCDebug(lcConfig) << "loaded" << getFilePath() << "recent projects"
		<< m_slProjects.count() << "cscope" << m_cp.sCscopePath << "ctags"
		<< m_cp.sCtagsPath << "dot" << m_cp.sDotPath;
}

/**
 * Sets default values to he configuration parameters (except for those where
 * a default value has no meaning, such as the recent projects list).
 */
void KScopeConfig::loadDefault()
{
	fillDefaultFonts();
	m_cp = s_cpDef;
	qCDebug(lcConfig) << "default settings loaded";
}

/**
 * Writes KScope's parameters to the configuration file.
 */
void KScopeConfig::store()
{
	uint i;
	
	// Write the paths to required executables
	KConfigGroup grp = conf()->group(QStringLiteral("Programs"));
	grp.writeEntry("CScope", m_cp.sCscopePath);
	grp.writeEntry("CTags", m_cp.sCtagsPath);
	grp.writeEntry("Dot", m_cp.sDotPath);

	// Write size and position parameters
	grp = conf()->group(QStringLiteral("Geometry"));
	grp.writeEntry("ShowTagList", m_cp.bShowTagList);
	grp.writeEntry("Editor", m_cp.siEditor);

	// Write the recent projects list
	grp = conf()->group(QStringLiteral("Projects"));
	grp.writeEntry("Recent", m_slProjects);

	// Write colour settings
	grp = conf()->group(QStringLiteral("Colors"));
	for (i = 0; i <= LAST_COLOR; i++)
		grp.writeEntry(COLOR_ENTRY(i), m_cp.clrs[i]);

	// Write font settings
	if (m_bFontsChanged) {
		grp = conf()->group(QStringLiteral("Fonts"));
		for (i = 0; i <= LAST_FONT; i++)
			grp.writeEntry(FONT_ENTRY(i), m_cp.fonts[i]);
		
		m_bFontsChanged = false;
	}
		
	// Other options
	grp = conf()->group(QStringLiteral("Options"));
	grp.writeEntry("CtagSortOrder", (uint)m_cp.ctagSortOrder);
	grp.writeEntry("ReadOnlyMode", m_cp.bReadOnlyMode);
	grp.writeEntry("LoadLastProj", m_cp.bLoadLastProj);
	grp.writeEntry("AutoTagHl", m_cp.bAutoTagHl);
	grp.writeEntry("BriefQueryCaptions", m_cp.bBriefQueryCaptions);
	grp.writeEntry("WarnModifiedOnDisk", m_cp.bWarnModifiedOnDisk);
	grp.writeEntry("AutoSortFiles", m_cp.bAutoSortFiles);
	grp.writeEntry("ExternalEditor", m_cp.sExtEditor);
	grp.writeEntry("SystemProfile", (uint)m_cp.profile);
	grp.writeEntry("EditorPopup", (uint)m_cp.popup);
	grp.writeEntry("GraphOrientation", m_cp.sGraphOrient);
	grp.writeEntry("GraphMaxNodeDegree", m_cp.nGraphMaxNodeDegree);
	grp.writeEntry("DefGraphView", m_cp.nDefGraphView);
	grp.writeEntry("ToolBarStyle", (uint)m_cp.toolBarStyle);
	grp.writeEntry("TreeDirsFirst", m_cp.bTreeDirsFirst);
	grp.writeEntry("TreeShowHidden", m_cp.bTreeShowHidden);
	grp.writeEntry("ImageViewer", m_cp.sImageViewer);
	
	// Do not report it's the first time on the next run
	grp = conf()->group(QStringLiteral("General"));
	grp.writeEntry("FirstTime", false);
	grp.writeEntry(SHOW_WELCOME_ENTRY, false);
	
	// Main window layout (only once the window has saved one)
	if (!m_baWorkspace.isEmpty()) {
		grp = conf()->group(QStringLiteral("Workspace"));
		grp.writeEntry(WORKSPACE_STATE_ENTRY,
			QString::fromLatin1(m_baWorkspace.toBase64()));
		qCDebug(lcConfig) << "workspace state stored:" << m_baWorkspace.size()
			<< "bytes";
	}
	
	if (!syncConfig(conf())) {
		qCWarning(lcConfig) << "cannot write" << getFilePath();
		return;
	}
	
	qCDebug(lcConfig) << "stored" << getFilePath();
}

/**
 * Determines if this is the first time KScope was launched by the current
 * user.
 * @return	true if this is the first time, false otherwise
 */
bool KScopeConfig::isFirstTime()
{
	return conf()->group(QStringLiteral("General")).readEntry("FirstTime",
		true);
}

/**
 * Determines if the welcome dialogue should be displayed.
 * Note that while the dialogue is displayed on the first invocation of KScope,
 * it may be required on other occasions (e.g., to display important information
 * on a per-version basis) and thus it is separated from isFirstTime().
 * @return	true if the dialogue should be shown, false otherwise
 */
bool KScopeConfig::showWelcomeDlg()
{
	return conf()->group(QStringLiteral("General")).readEntry(
		SHOW_WELCOME_ENTRY, true);
}

/**
 * Reads the main window layout from [Workspace] Qt6State.
 * An entry that is not valid base64 is ignored (empty state, default layout).
 */
void KScopeConfig::loadWorkspaceState()
{
	KConfigGroup grp = conf()->group(QStringLiteral("Workspace"));
	QByteArray baValue = grp.readEntry(WORKSPACE_STATE_ENTRY, QString())
		.toLatin1();
	auto result = QByteArray::fromBase64Encoding(baValue,
		QByteArray::AbortOnBase64DecodingErrors);
	
	m_baWorkspace.clear();
	if (!result) {
		qCWarning(lcConfig) << "ignoring invalid workspace state in"
			<< getFilePath();
		return;
	}
	
	m_baWorkspace = *result;
	qCDebug(lcConfig) << "workspace state loaded:" << m_baWorkspace.size()
		<< "bytes";
}

/**
 * The main window layout is opaque QMainWindow::saveState() data, stored
 * base64-encoded in [Workspace] Qt6State. The dock layout keys of KScope 1.6
 * in the same group describe KDE 3 dock widgets and are ignored.
 * @return	The saved layout; empty if there is none (use the default
 *			layout, do not call QMainWindow::restoreState())
 */
QByteArray KScopeConfig::getWorkspaceState() const
{
	return m_baWorkspace;
}

/**
 * Sets the main window layout written by the next store() (see
 * getWorkspaceState()).
 * @param	baState	The QMainWindow::saveState() data
 */
void KScopeConfig::setWorkspaceState(const QByteArray& baState)
{
	m_baWorkspace = baState;
}

/**
 * @return	The full path of the Cscope executable
 */
const QString& KScopeConfig::getCscopePath() const
{
	return m_cp.sCscopePath;
}

/**
 * @param	sPath	The full path of the Cscope executable
 */
void KScopeConfig::setCscopePath(const QString& sPath)
{
	m_cp.sCscopePath = sPath;
}

/**
 * @return	The full path of the Ctags executable
 */
const QString& KScopeConfig::getCtagsPath() const
{
	return m_cp.sCtagsPath;
}

/**
 * @param	sPath	The full path of the Ctags executable
 */
void KScopeConfig::setCtagsPath(const QString& sPath)
{
	m_cp.sCtagsPath = sPath;
}

/**
 * @return	The full path of the Dot executable
 */
const QString& KScopeConfig::getDotPath() const
{
	return m_cp.sDotPath;
}

/**
 * @param	sPath	The full path of the Dot executable
 */
void KScopeConfig::setDotPath(const QString& sPath)
{
	m_cp.sDotPath = sPath;
}

/**
 * @return	A sorted list of recently used project paths.
 */
const QStringList& KScopeConfig::getRecentProjects() const
{
	return m_slProjects;
}

/**
 * Adds the given project path to the beginning of the recently used projects
 * list.
 * @param	sProjPath	The path of the project to add
 */
void KScopeConfig::addRecentProject(const QString& sProjPath)
{
	m_slProjects.removeAll(sProjPath);
	m_slProjects.prepend(sProjPath);
}

/**
 * Removes the given project path from recently used projects list.
 * @param	sProjPath	The path of the project to remove
 */
void KScopeConfig::removeRecentProject(const QString& sProjPath)
{
	m_slProjects.removeAll(sProjPath);
}

/**
 * @return	true if the tag list should be visible, false otherwise
 */
bool KScopeConfig::getShowTagList() const
{
	return m_cp.bShowTagList;
}

/**
 * @param	bShowTagList	true to make the tag list visible, false otherwise
 */
void KScopeConfig::setShowTagList(bool bShowTagList)
{
	m_cp.bShowTagList = bShowTagList;
}

/**
 * @return	A list containing the widths of the Ctags list part and the
 * editor part in an editor page.
 */
const SPLIT_SIZES& KScopeConfig::getEditorSizes() const
{
	return m_cp.siEditor;
}

/**
 * @param	siEditor	A list containing the widths of the Ctags list part
 * and the editor part in an editor page.
 */
void KScopeConfig::setEditorSizes(const SPLIT_SIZES& siEditor)
{
	m_cp.siEditor = siEditor;
}

/**
 * Finds a colour to use for a GUI element.
 * @param	ce		Identifies the GUI element
 * @return	A reference to the colour object to use
 */
const QColor& KScopeConfig::getColor(ColorElement ce) const
{
	return m_cp.clrs[ce];
}

/**
 * Returns the display name of a GUI element whose colour can be configured.
 * @param	ce	The GUI element
 * @return	A name used in the colour configuration page
 */
QString KScopeConfig::getColorName(ColorElement ce) const
{
	return COLOR_NAME(ce);
}

/**
 * Sets a new colour to a GUI element.
 * @param	ce		Identifies the GUI element
 * @param	clr		The colour to use
 */ 
void KScopeConfig::setColor(ColorElement ce, const QColor& clr)
{
	m_cp.clrs[ce] = clr;
}

/**
 * Finds a font to use for a GUI element.
 * @param	fe		Identifies the GUI element
 * @return	A reference to the font object to use
 */
const QFont& KScopeConfig::getFont(FontElement fe) const
{
	return m_cp.fonts[fe];
}

/**
 * Returns the display name of a GUI element whose font can be configured.
 * @param	ce	The GUI element
 * @return	A name used in the font configuration page
 */
QString KScopeConfig::getFontName(FontElement ce) const
{
	return FONT_NAME(ce);
}

/**
 * Sets a new font to a GUI element.
 * @param	fe		Identifies the GUI element
 * @param	font	The font to use
 */ 
void KScopeConfig::setFont(FontElement fe, const QFont& font)
{
	m_bFontsChanged = true;
	m_cp.fonts[fe] = font;
}

/**
 * @return	The column and direction by which the tags should be sorted
 */
KScopeConfig::CtagSort KScopeConfig::getCtagSortOrder() const
{
	return m_cp.ctagSortOrder;
}

/**
 * @param	ctagSortOrder	The column and direction by which the tags should
 *							be sorted
 */
void KScopeConfig::setCtagSortOrder(CtagSort ctagSortOrder)
{
	m_cp.ctagSortOrder = ctagSortOrder;
}

/**
 * Translates a tag list sort order into a list column and a sort direction.
 * @param	sort	The sort order value
 * @param	nColumn	The sort column (0 name, 1 line, 2 type), on return
 * @param	order	The sort direction, on return
 */
void KScopeConfig::ctagSortToColumn(CtagSort sort, int& nColumn,
	Qt::SortOrder& order)
{
	switch (sort) {
	case LineAsc:
	case LineDes:
		nColumn = 1;
		break;

	case TypeAsc:
	case TypeDes:
		nColumn = 2;
		break;

	default:
		nColumn = 0;
	}

	order = (sort == NameDes || sort == LineDes || sort == TypeDes) ?
		Qt::DescendingOrder : Qt::AscendingOrder;
}

/**
 * Translates a tag list column and sort direction into a sort order value.
 * An unknown column maps to NameAsc.
 * @param	nColumn	The sort column (0 name, 1 line, 2 type)
 * @param	order	The sort direction
 * @return	The sort order value
 */
KScopeConfig::CtagSort KScopeConfig::columnToCtagSort(int nColumn,
	Qt::SortOrder order)
{
	bool bAsc = (order == Qt::AscendingOrder);

	switch (nColumn) {
	case 0:
		return bAsc ? NameAsc : NameDes;

	case 1:
		return bAsc ? LineAsc : LineDes;

	case 2:
		return bAsc ? TypeAsc : TypeDes;
	}

	return NameAsc;
}

/**
 * @return	true to work in Read-Only mode, false otherwise
 */
bool KScopeConfig::getReadOnlyMode() const
{
	return m_cp.bReadOnlyMode;
}

/**
 * @param	bReadOnlyMode	true to work in Read-Only mode, false otherwise
 */
void KScopeConfig::setReadOnlyMode(bool bReadOnlyMode)
{
	m_cp.bReadOnlyMode = bReadOnlyMode;
}

/**
 * @return	true to load the last project on start-up, false otherwise
 */
bool KScopeConfig::getLoadLastProj() const
{
	return m_cp.bLoadLastProj;
}

/**
 * @param	bLoadLastProj	true to load the last project on start-up, false
 *							otherwise
 */
void KScopeConfig::setLoadLastProj(bool bLoadLastProj)
{
	m_cp.bLoadLastProj = bLoadLastProj;
}

/**
 * @return	true to enable tag highlighting based on cursor position, false
 *			to disable this feature
 */
bool KScopeConfig::getAutoTagHl() const
{
	return m_cp.bAutoTagHl;
}

/**
 * @param	bAutoTagHl	true to enable tag highlighting based on cursor
 *			position, false to disable this feature
 */
void KScopeConfig::setAutoTagHl(bool bAutoTagHl)
{
	m_cp.bAutoTagHl = bAutoTagHl;
}

/**
 * @return	true to use the short version of the query captions, false to use
 *			the long version
 */
bool KScopeConfig::getUseBriefQueryCaptions() const
{
	return m_cp.bBriefQueryCaptions;
}

/**
 * @param	bBrief	true to use the short version of the query captions, false
 *			to use the long version
 */
void KScopeConfig::setUseBriefQueryCaptions(bool bBrief)
{
	m_cp.bBriefQueryCaptions = bBrief;
}

/**
 * @return	true to warn user when file is modified on disk, false
 *			otherwise
 */
bool KScopeConfig::getWarnModifiedOnDisk() const
{
	return m_cp.bWarnModifiedOnDisk;
}

/**
 * @param	bWarn	true to warn user when file is modified on disk,
 *					false otherwise
 */
void KScopeConfig::setWarnModifiedOnDisk(bool bWarn)
{
	m_cp.bWarnModifiedOnDisk = bWarn;
}

/**
 * @return	true to sort files when a project is loaded, false otherwise
 */
bool KScopeConfig::getAutoSortFiles() const
{
	return m_cp.bAutoSortFiles;
}

/**
 * @param	bSort	true to sort files when a project is loaded, false 
 *					otherwise
 */
void KScopeConfig::setAutoSortFiles(bool bSort)
{
	m_cp.bAutoSortFiles = bSort;
}

/**
 * @return	A command line for launching an external editor
 */
const QString& KScopeConfig::getExtEditor() const
{
	return m_cp.sExtEditor;
}

/**
 * @param	sExtEditor	A command line for launching an external editor
 */
void KScopeConfig::setExtEditor(const QString& sExtEditor)
{
	m_cp.sExtEditor = sExtEditor;
}

/**
 * Determines if an external editor should be used.
 * An external editor is used if KScope is in Read-Only mode, and a command-
 * line for the editor was specified.
 * @return	true to use an external editor, false otherwise
 */
bool KScopeConfig::useExtEditor() const
{
	return !m_cp.sExtEditor.isEmpty();
}

/**
 * @return	The chosen profile for this system (@see SysProfile)
 */
KScopeConfig::SysProfile KScopeConfig::getSysProfile() const
{
	return m_cp.profile;
}

/**
 * @param	profile	The system profile to use (@see SysProfile)
 */
void KScopeConfig::setSysProfile(KScopeConfig::SysProfile profile)
{
	m_cp.profile = profile;
}

/**
 * @return	The chosen popup menu type for the embedded editor (@see
 *			EditorPopup)
 */
KScopeConfig::EditorPopup KScopeConfig::getEditorPopup() const
{
	return m_cp.popup;
}

/**
 * @return	The name of the popup menu to use in the embedded editor
 */
QString KScopeConfig::getEditorPopupName() const
{
	switch (m_cp.popup) {
	case Embedded:
		return "ktexteditor_popup";
		
	case KScopeOnly:
		return "kscope_popup";
	}
	
	// Will not happen, but the compiler complains if no return statement is
	// given here
	return "";
}

/**
 * @param	popup	The popup menu to use for the embedded editor (@see
 *					EditorPopup)
 */
void KScopeConfig::setEditorPopup(KScopeConfig::EditorPopup popup)
{
	m_cp.popup = popup;
}

/**
 * @return	The default orientation for call graphs
 */
QString KScopeConfig::getGraphOrientation() const
{
	return m_cp.sGraphOrient;
}

/**
 * @param	sOrient	The default orientation for call graphs
 */
void KScopeConfig::setGraphOrientation(const QString& sOrient)
{
	m_cp.sGraphOrient = sOrient;
}

/**
 * @return	The maximal number of calls per graph node
 */
int KScopeConfig::getGraphMaxNodeDegree() const
{
	return m_cp.nGraphMaxNodeDegree;
}

/**
 * @param	nMaxNodeDegree	The maximal number of calls per graph node
 */
void KScopeConfig::setGraphMaxNodeDegree(int nMaxNodeDegree)
{
	m_cp.nGraphMaxNodeDegree = nMaxNodeDegree;
}

/**
 * @return	The default view in the call graph dialogue
 */
int KScopeConfig::getDefGraphView() const
{
	return m_cp.nDefGraphView;
}

/**
 * @param	nDefGraphView	The default view in the call graph dialogue
 */
void KScopeConfig::setDefGraphView(int nDefGraphView)
{
	m_cp.nDefGraphView = nDefGraphView;
}

/**
 * @return	The look of the toolbar buttons in the main window (see
 *			ToolBarStyle)
 */
KScopeConfig::ToolBarStyle KScopeConfig::getToolBarStyle() const
{
	return m_cp.toolBarStyle;
}

/**
 * @param	style	The look of the toolbar buttons in the main window (see
 *					ToolBarStyle)
 */
void KScopeConfig::setToolBarStyle(KScopeConfig::ToolBarStyle style)
{
	m_cp.toolBarStyle = style;
}

/**
 * @return	true if the file tree lists directories before files, false if it
 *			mixes them
 */
bool KScopeConfig::getTreeDirsFirst() const
{
	return m_cp.bTreeDirsFirst;
}

/**
 * @param	bDirsFirst	true to list directories before files in the file tree,
 *						false to mix them
 */
void KScopeConfig::setTreeDirsFirst(bool bDirsFirst)
{
	m_cp.bTreeDirsFirst = bDirsFirst;
}

/**
 * @return	true if the file tree shows hidden files, false otherwise
 */
bool KScopeConfig::getTreeShowHidden() const
{
	return m_cp.bTreeShowHidden;
}

/**
 * @param	bShow	true to show hidden files in the file tree, false otherwise
 */
void KScopeConfig::setTreeShowHidden(bool bShow)
{
	m_cp.bTreeShowHidden = bShow;
}

/**
 * @return	The program that opens images, empty if none was chosen yet
 */
const QString& KScopeConfig::getImageViewer() const
{
	return m_cp.sImageViewer;
}

/**
 * @param	sProgram	The path or name of the program that opens images, without
 *						options
 */
void KScopeConfig::setImageViewer(const QString& sProgram)
{
	m_cp.sImageViewer = sProgram;
}

/**
 * Returns a reference to a global configuration object.
 * The static object defined is this function should be the only KSCopeConfig
 * object in this programme. Any code that wishes to get or set global
 * configuration parameters, should call Config(), instead of defining its
 * own object.
 * @return	Reference to a statically allocated configuration object
 */
KScopeConfig& Config()
{
	static KScopeConfig conf;
	return conf;
}

