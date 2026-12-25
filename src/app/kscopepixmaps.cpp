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

#include <QFile>
#include <QImageReader>
#include <QLoggingCategory>
#include "app/kscopepixmaps.h"

Q_LOGGING_CATEGORY(lcPixmaps, "kscope.app.pixmaps", QtInfoMsg)

namespace
{
/** Size of menu and list icons. */
const int SMALL_SIZE = 16;

/** Size of toolbar icons. */
const int TOOLBAR_SIZE = 22;

/** Size at which the application icon is checked. */
const int APP_SIZE = 32;
}

static const char* XPM_FUNC[] = {
	"12 12 2 1",
	". c #000000",
	"# c #58a8ff",
	"............",
	".##########.",
	".###....###.",
	".###.######.",
	".###.######.",
	".###.######.",
	".###....###.",
	".###.######.",
	".###.######.",
	".###.######.",
	".##########.",
	"............"
};

static const char* XPM_VAR[] = {
	"12 12 3 1",
	". c #000000",
	"a c #c00000",
	"# c #ff0000",
	"............",
	".##########.",
	".##########.",
	".##.####.##.",
	".##.####.##.",
	".##.a##a.##.",
	".##a.##.a##.",
	".###.aa.###.",
	".###a..a###.",
	".####..####.",
	".##########.",
	"............"
};

static const char* XPM_STRUCT[] = {
	"12 12 2 1",
	". c #000000",
	"# c #ffff00",
	"............",
	".##########.",
	".####...###.",
	".###.###.##.",
	".###.######.",
	".####.#####.",
	".#####.####.",
	".######.###.",
	".##.###.###.",
	".###...####.",
	".##########.",
	"............"
};

static const char* XPM_MACRO[] = {
	"12 12 2 1",
	". c #000000",
	"# c #00c000",
	"............",
	".##########.",
	".##.####.##.",
	".##..##..##.",
	".##.#..#.##.",
	".##.####.##.",
	".##.####.##.",
	".##.####.##.",
	".##.####.##.",
	".##.####.##.",
	".##########.",
	"............"
};

static const char* XPM_MEMBER[] = {
	"12 12 3 1",
	". c #000000",
	"a c #0000c0",
	"# c #c0c0ff",
	"............",
	".##########.",
	".##########.",
	".##########.",
	".##a.##.a##.",
	".##.a..a.##.",
	".##.#aa#.##.",
	".##.####.##.",
	".##.####.##.",
	".##########.",
	".##########.",
	"............"
};

static const char* XPM_ENUM[] = {
	"12 12 2 1",
	". c #000000",
	"# c #ff00ff",
	"............",
	".##########.",
	".##########.",
	".##......##.",
	".##.#######.",
	".##.#######.",
	".##.....###.",
	".##.#######.",
	".##.#######.",
	".##......##.",
	".##########.",
	"............"
};

static const char* XPM_ENUMERATOR[] = {
	"12 12 2 1",
	". c #000000",
	"# c #ffc0c0",
	"............",
	".##########.",
	".##########.",
	".###...####.",
	".##.###.###.",
	".##.###.###.",
	".##.....###.",
	".##.#######.",
	".##.###.###.",
	".###...####.",
	".##########.",
	"............"
};

static const char* XPM_TYPEDEF[] = {
	"12 12 2 1",
	". c #000000",
	"# c #c0ffc0",
	"............",
	".##########.",
	".#.......##.",
	".####.#####.",
	".####.#####.",
	".####.#####.",
	".####.#####.",
	".####.#####.",
	".####.#####.",
	".####.#####.",
	".##########.",
	"............"
};

static const char* XPM_LABEL[] = {
	"12 12 2 1",
	". c #000000",
	"# c #c0ff00",
	"............",
	".##########.",
	".#.########.",
	".#.########.",
	".#.########.",
	".#.########.",
	".#.########.",
	".#.########.",
	".#.########.",
	".#.......##.",
	".##########.",
	"............"
};

static const char* XPM_INCLUDE[] = {
	"12 12 2 1",
	". c #000000",
	"# c #c0c0c0",
	"............",
	".##########.",
	".##.....###.",
	".####.#####.",
	".####.#####.",
	".####.#####.",
	".####.#####.",
	".####.#####.",
	".####.#####.",
	".##.....###.",
	".##########.",
	"............"
};

static const char* XPM_UNKNOWN[] = {
	"12 12 2 1",
	". c #000000",
	"# c #ffffff",
	"............",
	".##########.",
	".##.....###.",
	".#.#####.##.",
	".########.#.",
	".########.#.",
	".#######.##.",
	".######.###.",
	".####.#####.",
	".##########.",
	".####.#####.",
	"............"
};

/**
 * Class constructor.
 */
KScopePixmaps::KScopePixmaps()
{
}

/**
 * Class destructor.
 */
KScopePixmaps::~KScopePixmaps()
{
	release();
}

/**
 * Deletes the embedded pixmaps.
 * Call before the application object is destroyed: the global instance
 * outlives it, and Qt does not support destroying pixmap data without a
 * QGuiApplication. init() creates the pixmaps again.
 */
void KScopePixmaps::release()
{
	int i;
	
	if (m_pPixArray == nullptr)
		return;
	
	for (i = 0; i < PIX_ARRAY_SIZE; i++)
		delete m_pPixArray[i];
		
	delete [] m_pPixArray;
	m_pPixArray = nullptr;
	qCDebug(lcPixmaps) << "embedded pixmaps released";
}

/**
 * Creates the array of embedded pixmaps.
 * This function is separated from the constructor since QPixmap objects 
 * cannot be created at the time the static KScopePixmaps object is 
 * allocated. Calling it again has no effect.
 */
void KScopePixmaps::init()
{
	if (m_pPixArray != nullptr) {
		qCDebug(lcPixmaps) << "already initialised";
		return;
	}
	
	checkSvgPlugin();
	
	// Create the pixmap array
	m_pPixArray = new QPixmap * [PIX_ARRAY_SIZE];

	// Create all pixmaps
	m_pPixArray[SymFunc] = new QPixmap(XPM_FUNC);
	m_pPixArray[SymVar] = new QPixmap(XPM_VAR);
	m_pPixArray[SymStruct] = new QPixmap(XPM_STRUCT);
	m_pPixArray[SymMacro] = new QPixmap(XPM_MACRO);
	m_pPixArray[SymMember] = new QPixmap(XPM_MEMBER);
	m_pPixArray[SymEnum] = new QPixmap(XPM_ENUM);
	m_pPixArray[SymEnumerator] = new QPixmap(XPM_ENUMERATOR);
	m_pPixArray[SymTypedef] = new QPixmap(XPM_TYPEDEF);
	m_pPixArray[SymLabel] = new QPixmap(XPM_LABEL);
	m_pPixArray[SymInclude] = new QPixmap(XPM_INCLUDE);
	m_pPixArray[SymUnknown] = new QPixmap(XPM_UNKNOWN);
	
	qCDebug(lcPixmaps) << "embedded pixmaps created:" << PIX_ARRAY_SIZE;
}

/**
 * Returns a reference to an embedded pixmap.
 * init() must have been called before.
 * @param	name	The pixmap's identifier
 * @return	A reference to the requested pixmap
 */
const QPixmap& KScopePixmaps::getPixmap(PixName name) const
{
	return *m_pPixArray[name];
}

/**
 * Finds an icon: one of KScope's own pictures, or an icon of the theme.
 * @param	name	The icon's identifier
 * @return	The requested icon; nothing is drawn if it cannot be found
 */
QIcon KScopePixmaps::getIcon(LoadPixName name) const
{
	switch (name) {
	case TabUnlocked:
		return load(QStringLiteral("query_unlocked"), SMALL_SIZE);

	case TabLocked:
		return load(QStringLiteral("query_locked"), SMALL_SIZE);

	case Bookmarks:
		return load(QStringLiteral("bookmark"), SMALL_SIZE);

	case TabRW:
		return load(QStringLiteral("file_rw"), SMALL_SIZE);

	case TabRO:
		return load(QStringLiteral("file_ro"), SMALL_SIZE);

	case TabSave:
		return load(QStringLiteral("file_save"), SMALL_SIZE);
	
	case TabFileList:
		return load(QStringLiteral("view-list-details"), SMALL_SIZE);

	case TabFileTree:
		return load(QStringLiteral("view-list-tree"), SMALL_SIZE);
			
	case TabList:
		return load(QStringLiteral("tab_list"), SMALL_SIZE);
		
	case ButtonSaveAs:
		return load(QStringLiteral("document-save-as"), TOOLBAR_SIZE);
		
	case ButtonZoomIn:
		return load(QStringLiteral("zoom-in"), TOOLBAR_SIZE);
		
	case ButtonZoomOut:
		return load(QStringLiteral("zoom-out"), TOOLBAR_SIZE);
		
	case ButtonRotate:
		return load(QStringLiteral("object-rotate-right"), TOOLBAR_SIZE);
		
	case ButtonPref:
		return load(QStringLiteral("configure"), TOOLBAR_SIZE);
	
	case CalledTree:
		return load(QStringLiteral("called_tree"), TOOLBAR_SIZE);
	
	case CallingTree:
		return load(QStringLiteral("calling_tree"), TOOLBAR_SIZE);
			
	case CallGraph:
		return load(QStringLiteral("call_graph"), TOOLBAR_SIZE);
	
	case Filter:
		return load(QStringLiteral("query_filter"), SMALL_SIZE);
	
	case FilterClear:
		return load(QStringLiteral("query_filter_clear"), SMALL_SIZE);
	
	case Find:
		return load(QStringLiteral("find"), SMALL_SIZE);

	case PreviewShow:
		return load(QStringLiteral("preview_show"), SMALL_SIZE);

	case PreviewHide:
		return load(QStringLiteral("preview_hide"), SMALL_SIZE);
	}

	return QIcon();
}

/**
 * @return	KScope's own icon, for its windows. It is embedded, so that it does not
 *			depend on an installed icon theme
 */
QIcon KScopePixmaps::getAppIcon()
{
	return load(QStringLiteral("sc-apps-kscope2"), APP_SIZE);
}

/**
 * Finds an icon by name.
 * KScope's own pictures are embedded as Qt resources (:/kscope/pics/); any
 * other name is looked up in the icon theme.
 * @param	sName	The name of the picture or theme icon
 * @param	nSize	A usual size of the icon, at which it is checked
 * @return	The icon; nothing is drawn if neither source has it
 */
QIcon KScopePixmaps::load(const QString& sName, int nSize)
{
	const QString sPath = QStringLiteral(":/kscope/pics/") + sName +
		QStringLiteral(".svg");
	const bool bEmbedded = QFile::exists(sPath);
	const QIcon icon = bEmbedded ? QIcon(sPath) : QIcon::fromTheme(sName);
	
	// An icon that cannot be drawn is not always a null icon
	if (icon.pixmap(nSize).isNull()) {
		qCWarning(lcPixmaps) << "icon not found:" << sName;
	}
	else {
		qCDebug(lcPixmaps) << "icon loaded:" << sName <<
			(bEmbedded ? "embedded" : "from the theme") << "size" << nSize;
	}
	
	return icon;
}

/**
 * Warns once if Qt cannot read SVG files: without the plugin, KScope runs, but
 * its own pictures are missing.
 */
void KScopePixmaps::checkSvgPlugin()
{
	static bool bChecked = false;
	
	if (bChecked)
		return;
	
	bChecked = true;
	if (QImageReader::supportedImageFormats().contains("svg")) {
		qCDebug(lcPixmaps) << "Qt reads SVG files";
		return;
	}
	
	qCWarning(lcPixmaps) << "the SVG plugin of Qt is missing: KScope's own "
		"pictures cannot be shown";
}

/**
 * @return	A reference to a global KScopePixmaps object
 */
KScopePixmaps& Pixmaps()
{
	static KScopePixmaps pix;
	return pix;
}
