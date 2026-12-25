/*
 * tst_mainwindow: Qt Test for the KScope main window: the
 * KF6 XMLGUI file and the actions (names, default shortcuts, tooltips, project
 * group),
 * the dock widgets and their toggles, the saved window layout, the cursor
 * position label, command-line arguments, file drops, the embedded pictures
 * and the open-project dialogue.
 *
 * The configuration, KF6 window state and XMLGUI data live in temporary XDG
 * directories (KF6 keeps the window state in $XDG_STATE_HOME/kscope2staterc); the
 * cscope, ctags and dot paths point at the fake tools in tests/fixtures,
 * and no test verifies Cscope, so no database is built.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/main-window.md.
 */

#include <QAction>
#include <QDir>
#include <QDockWidget>
#include <QDropEvent>
#include <QFile>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPixmap>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QScrollBar>
#include <QStatusBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QXmlStreamReader>
#include <QtTest>
#include <KActionCollection>
#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>
#include <kconfig_version.h>
#include <KLocalizedString>
#include <KStandardShortcut>
#include <KToolBar>
#include <KXMLGUIFactory>
#include <memory>
#include <utility>

#include "app/handbookdlg.h"
#include "app/kscope.h"
#include "app/kscopeactions.h"
#include "app/kscopepixmaps.h"
#include "app/welcomedlg.h"
#include "config/kscopeconfig.h"
#include "editor/editortabs.h"
#include "project/fileview.h"
#include "project/openprojectdlg.h"
#include "project/projectbase.h"
#include "project/projectmanager.h"
#include "query/queryview.h"
#include "query/querywidget.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

const QString s_sSourceDir = QStringLiteral(KSCOPE_SOURCE_DIR);
const QString s_sFixtures = s_sSourceDir + QStringLiteral("/tests/fixtures");
const QString s_sSample = s_sSourceDir +
	QStringLiteral("/tests/tooldata/sample/src/main.c");

/**
 * Writes a configuration to disk (KConfig::sync() is deprecated in 6.33).
 * @param	conf	The configuration
 * @return	true if successful
 */
bool syncConfig(KConfig& conf)
{
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
	return conf.syncNow();
#else
	return conf.sync();
#endif
}

/**
 * @param	w	The main window
 * @return	The permanent label of the status bar showing the cursor position
 */
QLabel* cursorLabel(KScope* w)
{
	const auto listLabels = w->statusBar()->findChildren<QLabel*>();

	for (QLabel* pLabel : listLabels) {
		if (pLabel->text().startsWith(QLatin1String(" Line:")))
			return pLabel;
	}

	return nullptr;
}

/**
 * @param	icon	An icon
 * @param	nSize	The size to draw it at
 * @param	dScale	The scale of the screen
 * @return	What is wrong with the picture, empty if it has the right size and is
 *			not fully transparent
 */
QString iconError(const QIcon& icon, int nSize, qreal dScale)
{
	const QImage image = icon.pixmap(QSize(nSize, nSize), dScale).toImage();
	const QSize size = QSize(nSize, nSize) * dScale;

	if (image.size() != size) {
		return QStringLiteral("%1x%2 pixels instead of %3x%4")
			.arg(image.width()).arg(image.height())
			.arg(size.width()).arg(size.height());
	}

	for (int y = 0; y < image.height(); y++) {
		for (int x = 0; x < image.width(); x++) {
			if (image.pixelColor(x, y).alpha() > 0)
				return QString();
		}
	}

	return QStringLiteral("nothing is drawn");
}

/**
 * Checks that an SVG file has only what the SVG plugin of every supported Qt
 * version draws: simple shapes, and linear gradients of the same file as fill.
 * @param	sPath	The file
 * @return	The first problem, empty if there is none
 */
QString svgError(const QString& sPath)
{
	static const QStringList slElements = {"svg", "g", "path", "rect", "circle",
		"ellipse", "defs", "linearGradient", "stop"};
	static const QStringList slAttributes = {"width", "height", "viewBox",
		"transform", "d", "x", "y", "rx", "ry", "cx", "cy", "r", "id", "x1", "y1",
		"x2", "y2", "offset", "stop-color", "fill", "stroke", "stroke-width",
		"stroke-linecap", "stroke-linejoin"};
	static const QRegularExpression reUrl(QStringLiteral("^url\\(#(.+)\\)$"));
	QStringList slGradients, slUsed;
	QFile file(sPath);

	if (!file.open(QIODevice::ReadOnly))
		return QStringLiteral("cannot be read");

	QXmlStreamReader xml(&file);
	while (!xml.atEnd()) {
		if (xml.readNext() != QXmlStreamReader::StartElement)
			continue;

		const QString sElement = xml.name().toString();
		if (!slElements.contains(sElement))
			return QStringLiteral("element ") + sElement;

		const QXmlStreamAttributes listAttrs = xml.attributes();
		for (const QXmlStreamAttribute& attr : listAttrs) {
			const QString sName = attr.qualifiedName().toString();
			const QString sValue = attr.value().toString();
			if (!slAttributes.contains(sName))
				return QStringLiteral("attribute ") + sName;

			if (sName == QLatin1String("id") &&
				sElement == QLatin1String("linearGradient")) {
				slGradients << sValue;
			}

			if (!sValue.contains(QLatin1String("url")))
				continue;

			const QRegularExpressionMatch match = reUrl.match(sValue);
			if (sName != QLatin1String("fill") || !match.hasMatch())
				return QStringLiteral("reference ") + sName + '=' + sValue;

			slUsed << match.captured(1);
		}
	}

	if (xml.hasError())
		return xml.errorString();

	for (const QString& sId : std::as_const(slUsed)) {
		if (!slGradients.contains(sId))
			return QStringLiteral("no gradient ") + sId;
	}

	return QString();
}

/**
 * Answers the next message box by clicking one of its buttons.
 * Polls for the active modal widget, so it works with message boxes opened by
 * exec() in the code under test.
 * @param	pContext	An object living as long as the calling test function
 * @param	button		The standard button to click
 * @param	pShown		Set to true when a message box was found
 */
void answerMessageBox(QObject* pContext, QMessageBox::StandardButton button,
	bool* pShown)
{
	const int MAX_TRIES = 300;
	QTimer* pTimer = new QTimer(pContext);
	auto pTries = std::make_shared<int>(0);

	pTimer->setInterval(10);
	QObject::connect(pTimer, &QTimer::timeout, pTimer,
		[pTimer, pTries, button, pShown]() {
		auto* pBox = qobject_cast<QMessageBox*>(
			QApplication::activeModalWidget());
		if (pBox == nullptr) {
			if (++*pTries < MAX_TRIES)
				return;

			qWarning("answerMessageBox: no message box appeared");
		}
		else {
			*pShown = true;
			pBox->button(button)->click();
		}

		pTimer->stop();
		pTimer->deleteLater();
	});
	pTimer->start();
}

} // namespace

/**
 * Tests the main window.
 */
class TestMainWindow : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void cleanup();
	void guiLoaded();
	void rcActionsResolve();
	void actionsCreated();
	void defaultShortcuts_data();
	void defaultShortcuts();
	void noShortcuts();
	void toolTips_data();
	void toolTips();
	void toolTipsDescriptive();
	void toolBarToolTips();
	void lockToolTipFollowsState();
	void projectGroup();
	void sourceRootFollowsProject();
	void dockObjectNames();
	void dockToggles();
	void workspaceStateRoundTrip();
	void statusBarText();
	void parseCommandLine();
	void dropOpensFiles();
	void pixmapsLoaded();
	void picturesEmbedded();
	void bookmarksIcon();
	void sharedIconsReleased();
	void extEditorQuoting();
	void openProjectDlg();
	void helpContentsOpensHandbook();
	void helpContentsMissing();
	void handbookFollowsPalette();
	void welcomeLinks();

private:
	/** XDG_CONFIG_HOME: kscope2rc. */
	QTemporaryDir m_dirConfig;

	/** XDG_DATA_HOME: the XMLGUI local files. */
	QTemporaryDir m_dirData;
	
	/** XDG_STATE_HOME: the KF6 window state (kscope2staterc). */
	QTemporaryDir m_dirState;
	
	/** XDG_CACHE_HOME. */
	QTemporaryDir m_dirCache;

	/** An empty KDEHOME, so no KDE 3 settings are migrated. */
	QTemporaryDir m_dirKdeHome;
};

/**
 * Points the configuration at temporary directories and writes a kscope2rc
 * that opens no first-run dialogue and uses the fake tools.
 */
void TestMainWindow::initTestCase()
{
	QVERIFY(m_dirConfig.isValid());
	QVERIFY(m_dirData.isValid());
	QVERIFY(m_dirState.isValid());
	QVERIFY(m_dirCache.isValid());
	QVERIFY(m_dirKdeHome.isValid());
	qputenv("XDG_CONFIG_HOME", m_dirConfig.path().toLocal8Bit());
	qputenv("XDG_DATA_HOME", m_dirData.path().toLocal8Bit());
	qputenv("XDG_STATE_HOME", m_dirState.path().toLocal8Bit());
	qputenv("XDG_CACHE_HOME", m_dirCache.path().toLocal8Bit());
	qputenv("KDEHOME", m_dirKdeHome.path().toLocal8Bit());
	QCoreApplication::setApplicationName(QStringLiteral("kscope2"));
	KLocalizedString::setApplicationDomain("kscope2");

	KConfig conf(m_dirConfig.filePath(QStringLiteral("kscope2rc")),
		KConfig::SimpleConfig);
	KConfigGroup grp = conf.group(QStringLiteral("General"));
	grp.writeEntry("FirstTime", false);
	grp.writeEntry("ShowWelcomeDlg", false);
	grp = conf.group(QStringLiteral("Programs"));
	grp.writeEntry("CScope", s_sFixtures + QStringLiteral("/fake-cscope.sh"));
	grp.writeEntry("CTags", s_sFixtures + QStringLiteral("/fake-ctags.sh"));
	grp.writeEntry("Dot", s_sFixtures + QStringLiteral("/fake-dot.sh"));
	QVERIFY(syncConfig(conf));
}

/**
 * Clears the saved window layouts (KScope's and KF6's) between tests.
 */
void TestMainWindow::cleanup()
{
	Config().setWorkspaceState(QByteArray());
	Config().store();
	
	KSharedConfig::Ptr pState = KSharedConfig::openStateConfig();
	const QStringList slGroups = pState->groupList();
	for (const QString& sGroup : slGroups)
		pState->deleteGroup(sGroup);
	QVERIFY(syncConfig(*pState));
}

/**
 * The XMLGUI file is found: menus, popups and toolbars exist.
 */
void TestMainWindow::guiLoaded()
{
	QPointer<KScope> w = new KScope();

	for (const char* szName : {"file", "project", "cscope",
		"bookmarks_menu", "window", "query_popup"}) {
		QVERIFY2(w->guiFactory()->container(QLatin1String(szName), w) != nullptr,
			szName);
	}

	for (const char* szName : {"mainToolBar", "projectToolBar",
		"navigateToolBar", "queryToolBar", "workspaceToolBar"}) {
		QVERIFY2(w->findChild<KToolBar*>(QLatin1String(szName)) != nullptr,
			szName);
	}

	// The menu of the query tabs
	QStringList slEntries;
	for (const QAction* pAction : qobject_cast<QMenu*>(w->guiFactory()->container(
		QStringLiteral("query_popup"), w))->actions()) {
		slEntries << (pAction->isSeparator() ? QStringLiteral("-") :
			pAction->objectName());
	}
	QCOMPARE(slEntries, (QStringList{"query_new", "query_refresh",
		"query_toggle_locked", "-", "query_filter", "query_show_all", "-",
		"query_close"}));

	// Bookmarks stands between Go and Window, and not in Go
	QStringList slTitles;
	for (const QAction* pAction : w->menuBar()->actions())
		slTitles << pAction->text().remove('&');
	const qsizetype nMenu = slTitles.indexOf(QLatin1String("Bookmarks"));
	QVERIFY2(slTitles.contains(QLatin1String("Go")) &&
		slTitles.indexOf(QLatin1String("Go")) < nMenu &&
		nMenu < slTitles.indexOf(QLatin1String("Window")),
		qPrintable(slTitles.join('|')));
	QVERIFY(!w->guiFactory()->container(QStringLiteral("go"), w)->actions()
		.contains(w->actionCollection()->action(
		QStringLiteral("go_bookmarks"))));

	delete w;
}

/**
 * Every action named in kscopeui.rc exists in the action collection.
 */
void TestMainWindow::rcActionsResolve()
{
	QPointer<KScope> w = new KScope();
	QFile file(QStringLiteral(":/kxmlgui5/kscope2/kscopeui.rc"));
	QStringList slMissing;
	int nActions = 0;

	QVERIFY(file.open(QIODevice::ReadOnly));
	QXmlStreamReader xml(&file);
	while (!xml.atEnd()) {
		if (xml.readNext() != QXmlStreamReader::StartElement ||
			xml.name() != QLatin1String("Action")) {
			continue;
		}

		const QString sName = xml.attributes().value(QLatin1String("name"))
			.toString();
		nActions++;
		if (w->actionCollection()->action(sName) == nullptr)
			slMissing << sName;
	}

	QVERIFY(!xml.hasError());
	QVERIFY(nActions > 40);
	QCOMPARE(slMissing, QStringList());
	delete w;
}

/**
 * All 56 actions exist under their names.
 */
void TestMainWindow::actionsCreated()
{
	QPointer<KScope> w = new KScope();
	const QStringList slNames = {
		"file_new", "file_open", "file_close", "file_quit", "options_configure",
		"options_configure_keybinding", "options_configure_editor",
		"file_open_file_from_list",
		"file_save_all", "edit_external_editor", "edit_goto_tag",
		"edit_comp_symbol", "project_new", "project_open", "project_cscope_out",
		"project_add_rem_files", "project_properties", "project_make",
		"project_remake", "project_close", "cscope_references",
		"cscope_definition", "cscope_called", "cscope_calling", "cscope_text",
		"cscope_pattern", "cscope_file", "cscope_including", "cscope_quick_def",
		"cscope_call_tree", "class_members", "class_owner", "class_parents",
		"class_children", "class_tree", "cscope_rebuild", "go_prev_result",
		"go_next_result", "go_prev_pos", "go_next_pos", "go_history",
		"go_bookmarks", "view_toggle_tag_list",
		"view_toggle_markdown_preview", "view_toggle_filelist_dock",
		"view_toggle_query_dock", "window_close_all", "window_go_left",
		"window_go_right", "help_welcome", "query_new", "query_refresh",
		"query_toggle_locked", "query_filter", "query_show_all", "query_close"};

	QCOMPARE(slNames.size(), 56);
	for (const QString& sName : slNames)
		QVERIFY2(w->actionCollection()->action(sName) != nullptr, qPrintable(sName));

	delete w;
}

/**
 * The default shortcuts of the actions.
 */
void TestMainWindow::defaultShortcuts_data()
{
	QTest::addColumn<QString>("sName");
	QTest::addColumn<QKeySequence>("seq");

	const QList<std::pair<const char*, const char*>> listRows = {
		{"cscope_references", "Ctrl+0"}, {"cscope_definition", "Ctrl+1"},
		{"cscope_called", "Ctrl+2"}, {"cscope_calling", "Ctrl+3"},
		{"cscope_text", "Ctrl+4"}, {"cscope_pattern", "Ctrl+5"},
		{"cscope_file", "Ctrl+7"}, {"cscope_including", "Ctrl+8"},
		{"cscope_quick_def", "Ctrl+]"}, {"cscope_call_tree", "Ctrl+\\"},
		{"project_make", "Ctrl+M"}, {"project_remake", "Ctrl+Shift+M"},
		{"edit_external_editor", "Ctrl+E"}, {"edit_goto_tag", "Ctrl+Shift+T"},
		{"edit_comp_symbol", "Ctrl+Space"},
		{"file_open_file_from_list", "Ctrl+Shift+O"},
		{"file_save_all", "Ctrl+L"}, {"go_prev_result", "Alt+Up"},
		{"go_next_result", "Alt+Down"}, {"go_prev_pos", "Alt+Left"},
		{"go_next_pos", "Alt+Right"}, {"go_history", "Ctrl+H"},
		{"go_bookmarks", "Ctrl+Shift+G"}, {"query_filter", "Ctrl+Shift+F"},
		{"view_toggle_filelist_dock", "Ctrl+/"},
		{"view_toggle_query_dock", "Ctrl+."},
		{"view_toggle_tag_list", "Ctrl+'"},
		{"view_toggle_markdown_preview", "Ctrl+,"},
		{"window_go_left", "Alt+Shift+Left"},
		{"window_go_right", "Alt+Shift+Right"}};
	for (const auto& row : listRows) {
		QTest::newRow(row.first) << QString::fromLatin1(row.first)
			<< QKeySequence(QString::fromLatin1(row.second));
	}

	// The standard actions use KF6's own defaults
	QTest::newRow("file_new") << QStringLiteral("file_new")
		<< KStandardShortcut::shortcut(KStandardShortcut::New).first();
	QTest::newRow("file_open") << QStringLiteral("file_open")
		<< KStandardShortcut::shortcut(KStandardShortcut::Open).first();
	QTest::newRow("file_close") << QStringLiteral("file_close")
		<< KStandardShortcut::shortcut(KStandardShortcut::Close).first();
	QTest::newRow("file_quit") << QStringLiteral("file_quit")
		<< KStandardShortcut::shortcut(KStandardShortcut::Quit).first();
}

/**
 * Each action has its default shortcut.
 */
void TestMainWindow::defaultShortcuts()
{
	QFETCH(QString, sName);
	QFETCH(QKeySequence, seq);
	QPointer<KScope> w = new KScope();

	QAction* pAction = w->actionCollection()->action(sName);
	QVERIFY(pAction != nullptr);
	QVERIFY(!seq.isEmpty());
	QCOMPARE(pAction->shortcut(), seq);
	delete w;
}

/**
 * The other KScope actions have no shortcut.
 */
void TestMainWindow::noShortcuts()
{
	QPointer<KScope> w = new KScope();

	for (const char* szName : {"class_members", "class_owner", "class_parents",
		"class_children", "class_tree", "cscope_rebuild", "project_new", "project_open",
		"project_cscope_out", "project_add_rem_files", "project_properties",
		"project_close", "window_close_all", "query_new", "query_refresh",
		"query_toggle_locked", "query_show_all", "query_close", "help_welcome",
		"options_configure_editor"}) {
		const QAction* pAction = w->actionCollection()->action(
			QLatin1String(szName));
		QVERIFY2(pAction != nullptr, szName);
		QVERIFY2(pAction->shortcuts().isEmpty(), szName);
	}

	delete w;
}

/**
 * The tooltips of the KScope actions that have no state.
 */
void TestMainWindow::toolTips_data()
{
	QTest::addColumn<QString>("sName");
	QTest::addColumn<QString>("sToolTip");

	const QList<std::pair<const char*, const char*>> listRows = {
		{"options_configure_editor",
			"Set up the editor and choose the colour theme of all windows"},
		{"file_open_file_from_list", "Move the focus to the file list of the project"},
		{"file_save_all", "Save all modified files"},
		{"edit_external_editor",
			"Open the current file at the cursor line in the external editor"},
		{"edit_goto_tag", "Move the focus to the tag list of the current file"},
		{"edit_comp_symbol",
			"List the symbols that complete the text left of the cursor"},
		{"project_new", "Create a new project"},
		{"project_open", "Open an existing project"},
		{"project_cscope_out", "Open a cscope.out database as a temporary project"},
		{"project_add_rem_files", "Add source files to the project or remove them"},
		{"project_properties", "Show and change the properties of the project"},
		{"project_make", "Open the Build dialogue to build the project"},
		{"project_remake", "Build the project again with the last command"},
		{"project_close", "Close the project and all its editor windows"},
		{"cscope_references", "Find all references to a symbol"},
		{"cscope_definition", "Find the global definition of a symbol"},
		{"cscope_called", "Find the functions called by a function"},
		{"cscope_calling", "Find the functions that call a function"},
		{"cscope_text", "Find all occurrences of a text"},
		{"cscope_pattern", "Find all text that matches an egrep pattern"},
		{"cscope_file", "Find files by name"},
		{"cscope_including", "Find the files that include a file"},
		{"cscope_quick_def", "Find the definition of the symbol under the cursor"},
		{"cscope_call_tree", "Show the call graph of a function"},
		{"class_members", "Find the members of a class"},
		{"class_owner", "Find the class that has a member"},
		{"class_parents", "Find the classes that a class inherits from"},
		{"class_children", "Find the classes that inherit from a class"},
		{"class_tree", "Show the children and parents of a class as a tree"},
		{"cscope_rebuild", "Rebuild the cscope database of the project"},
		{"go_prev_result", "Go to the previous result of the current query"},
		{"go_next_result", "Go to the next result of the current query"},
		{"go_prev_pos", "Go back to the previous position in the history"},
		{"go_next_pos", "Go forward to the next position in the history"},
		{"go_history", "Show the position history in the query window"},
		{"go_bookmarks", "Show the bookmarks of all open files"},
		{"view_toggle_tag_list", "Show or hide the tag lists of the editors"},
		{"view_toggle_markdown_preview",
			"Show or hide the preview of Markdown files"},
		{"view_toggle_filelist_dock", "Show or hide the file list of the project"},
		{"view_toggle_query_dock", "Show or hide the query window"},
		{"window_close_all", "Close all editor windows"},
		{"window_go_left", "Go to the editor tab on the left"},
		{"window_go_right", "Go to the editor tab on the right"},
		{"help_welcome", "Show the welcome message of the first start"},
		{"query_new", "Start a new query on a new page"},
		{"query_refresh", "Run the query of the current page again"},
		{"query_filter", "Show only some results of the current query page"},
		{"query_show_all", "Remove the filters of the current query page"},
		{"query_close", "Close the current query page"}};
	QCOMPARE(listRows.size(), 49);
	for (const auto& row : listRows) {
		QTest::newRow(row.first) << QString::fromLatin1(row.first)
			<< QString::fromLatin1(row.second);
	}
}

/**
 * Each KScope action has its tooltip.
 */
void TestMainWindow::toolTips()
{
	QFETCH(QString, sName);
	QFETCH(QString, sToolTip);
	QPointer<KScope> w = new KScope();

	const QAction* pAction = w->actionCollection()->action(sName);
	QVERIFY(pAction != nullptr);
	QCOMPARE(pAction->toolTip(), sToolTip);
	delete w;
}

/**
 * The tooltips of all 50 KScope actions are set explicitly and say what the
 * action does: not Qt's default from the text, no mnemonic, no final full stop
 * and no shortcut (KXmlGui adds it). The standard actions keep KF6's tooltips.
 */
void TestMainWindow::toolTipsDescriptive()
{
	QPointer<KScope> w = new KScope();
	const QStringList slNames = {
		"options_configure_editor", "file_open_file_from_list",
		"file_save_all", "edit_external_editor", "edit_goto_tag",
		"edit_comp_symbol", "project_new", "project_open",
		"project_cscope_out", "project_add_rem_files", "project_properties",
		"project_make", "project_remake", "project_close", "cscope_references",
		"cscope_definition", "cscope_called", "cscope_calling", "cscope_text",
		"cscope_pattern", "cscope_file", "cscope_including", "cscope_quick_def",
		"cscope_call_tree", "class_members", "class_owner", "class_parents",
		"class_children", "class_tree", "cscope_rebuild", "go_prev_result",
		"go_next_result", "go_prev_pos", "go_next_pos", "go_history",
		"go_bookmarks", "view_toggle_tag_list",
		"view_toggle_markdown_preview", "view_toggle_filelist_dock",
		"view_toggle_query_dock", "window_close_all", "window_go_left",
		"window_go_right", "help_welcome", "query_new", "query_refresh",
		"query_toggle_locked", "query_filter", "query_show_all", "query_close"};

	// The text of the action as Qt shows it without a tooltip
	auto plainText = [](const QAction* pAction) {
		QString sPlain = pAction->text().remove('&');
		if (sPlain.endsWith(QLatin1String("...")))
			sPlain.chop(3);
		else if (sPlain.endsWith(QChar(0x2026)))
			sPlain.chop(1);
		return sPlain;
	};

	QCOMPARE(slNames.size(), 50);
	for (const QString& sName : slNames) {
		const QAction* pAction = w->actionCollection()->action(sName);
		const QByteArray baName = sName.toLatin1();
		const char* szName = baName.constData();
		QVERIFY2(pAction != nullptr, szName);

		const QString sToolTip = pAction->toolTip();
		QVERIFY2(!sToolTip.isEmpty(), szName);
		QVERIFY2(sToolTip != plainText(pAction), szName);
		QVERIFY2(!sToolTip.contains('&'), szName);
		QVERIFY2(!sToolTip.endsWith('.'), szName);
		if (!pAction->shortcut().isEmpty()) {
			QVERIFY2(!sToolTip.contains(pAction->shortcut().toString(
				QKeySequence::NativeText)), szName);
		}
	}

	// KF6 gives these standard actions tooltips of their own
	for (const char* szName : {"file_new", "file_open", "file_close",
		"file_quit"}) {
		const QAction* pAction = w->actionCollection()->action(
			QLatin1String(szName));
		QVERIFY2(pAction != nullptr, szName);
		QVERIFY2(!pAction->toolTip().isEmpty() &&
			pAction->toolTip() != plainText(pAction), szName);
	}

	delete w;
}

/**
 * The buttons of KScope's toolbars show the tooltips of their actions.
 */
void TestMainWindow::toolBarToolTips()
{
	QPointer<KScope> w = new KScope();
	int nButtons = 0;

	for (const char* szBar : {"projectToolBar", "navigateToolBar",
		"queryToolBar", "workspaceToolBar"}) {
		auto* pBar = w->findChild<KToolBar*>(QLatin1String(szBar));
		QVERIFY2(pBar != nullptr, szBar);
		for (QAction* pAction : pBar->actions()) {
			if (pAction->isSeparator() || pAction->objectName().isEmpty())
				continue;

			auto* pButton = qobject_cast<QToolButton*>(
				pBar->widgetForAction(pAction));
			QVERIFY2(pButton != nullptr, qPrintable(pAction->objectName()));
			QCOMPARE(pButton->toolTip(), pAction->toolTip());
			nButtons++;
		}
	}

	// 2 + 4 + 6 + 3 actions in kscopeui.rc
	QCOMPARE(nButtons, 15);

	auto* pBar = w->findChild<KToolBar*>(QStringLiteral("queryToolBar"));
	QAction* pClose = w->actionCollection()->action(
		QStringLiteral("query_close"));
	QVERIFY(pBar != nullptr);
	QVERIFY(pClose != nullptr);
	auto* pButton = qobject_cast<QToolButton*>(pBar->widgetForAction(pClose));
	QVERIFY(pButton != nullptr);
	QCOMPARE(pButton->toolTip(), QStringLiteral("Close the current query page"));
	delete w;
}

/**
 * The tooltip of Lock/Unlock says what a click does: lock the page while the
 * action is unchecked, unlock it while it is checked. The toolbar button follows.
 */
void TestMainWindow::lockToolTipFollowsState()
{
	const QString sLock = QStringLiteral("Lock the current query page");
	const QString sUnlock = QStringLiteral("Unlock the current query page");
	QPointer<KScope> w = new KScope();

	QAction* pAction = w->actionCollection()->action(
		QStringLiteral("query_toggle_locked"));
	QVERIFY(pAction != nullptr);
	auto* pBar = w->findChild<KToolBar*>(QStringLiteral("queryToolBar"));
	QVERIFY(pBar != nullptr);
	auto* pButton = qobject_cast<QToolButton*>(pBar->widgetForAction(pAction));
	QVERIFY(pButton != nullptr);

	QVERIFY(!pAction->isChecked());
	QCOMPARE(pAction->toolTip(), sLock);

	// The query window sets the state when the current page changes
	pAction->setChecked(true);
	QCOMPARE(pAction->toolTip(), sUnlock);
	QCOMPARE(pButton->toolTip(), sUnlock);
	pAction->setChecked(false);
	QCOMPARE(pAction->toolTip(), sLock);
	QCOMPARE(pButton->toolTip(), sLock);

	// No query page exists, so a click locks no page
	auto* pQueryWidget = w->findChild<QueryWidget*>();
	QVERIFY(pQueryWidget != nullptr);
	auto* pTabs = pQueryWidget->findChild<QTabWidget*>(
		QStringLiteral("m_pQueryTabs"));
	QVERIFY(pTabs != nullptr);
	QCOMPARE(pTabs->count(), 0);

	// A click changes the state, and the tooltip with it
	pAction->setEnabled(true);
	pAction->trigger();
	QVERIFY(pAction->isChecked());
	QCOMPARE(pAction->toolTip(), sUnlock);
	pAction->trigger();
	QVERIFY(!pAction->isChecked());
	QCOMPARE(pAction->toolTip(), sLock);
	delete w;
}

/**
 * Project actions start disabled and follow the project group.
 */
void TestMainWindow::projectGroup()
{
	QPointer<KScope> w = new KScope();
	KActionCollection* pColl = w->actionCollection();

	QVERIFY(!pColl->action(QStringLiteral("cscope_references"))->isEnabled());
	QVERIFY(!pColl->action(QStringLiteral("query_new"))->isEnabled());
	QVERIFY(pColl->action(QStringLiteral("project_open"))->isEnabled());

	auto* pActions = w->findChild<KScopeActions*>();
	QVERIFY(pActions != nullptr);
	pActions->slotEnableProjectActions(true);
	QVERIFY(pColl->action(QStringLiteral("cscope_references"))->isEnabled());
	QVERIFY(pColl->action(QStringLiteral("query_new"))->isEnabled());
	delete w;
}

/**
 * The query views show paths relative to the root of the open project.
 */
void TestMainWindow::sourceRootFollowsProject()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QFile file(dir.filePath(QStringLiteral("cscope.out")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write("cscope 15 /p               0000000000\n");
	file.close();

	QPointer<KScope> w = new KScope();
	QVERIFY(QueryView::getSourceRoot().isEmpty());

	QVERIFY(w->openCscopeOut(file.fileName()));
	QCOMPARE(QueryView::getSourceRoot(), dir.path());

	QAction* pClose = w->actionCollection()->action(
		QStringLiteral("project_close"));
	QVERIFY(pClose->isEnabled());
	pClose->trigger();
	QVERIFY(QueryView::getSourceRoot().isEmpty());
	delete w;
}

/**
 * The docks have stable object names and hold the expected widgets.
 */
void TestMainWindow::dockObjectNames()
{
	QPointer<KScope> w = new KScope();

	auto* pQuery = w->findChild<QDockWidget*>(QStringLiteral("QueryDock"));
	auto* pFiles = w->findChild<QDockWidget*>(QStringLiteral("FileViewDock"));
	QVERIFY(pQuery != nullptr);
	QVERIFY(pFiles != nullptr);
	QVERIFY(qobject_cast<QueryWidget*>(pQuery->widget()) != nullptr);
	QVERIFY(qobject_cast<FileView*>(pFiles->widget()) != nullptr);
	delete w;
}

/**
 * Closing a dock unchecks its View toggle; the toggle shows it again.
 */
void TestMainWindow::dockToggles()
{
	QPointer<KScope> w = new KScope();

	w->show();
	QVERIFY(QTest::qWaitForWindowExposed(w));

	const QList<std::pair<QString, QString>> listDocks = {
		{QStringLiteral("FileViewDock"), QStringLiteral("view_toggle_filelist_dock")},
		{QStringLiteral("QueryDock"), QStringLiteral("view_toggle_query_dock")}};
	for (const auto& dock : listDocks) {
		auto* pDock = w->findChild<QDockWidget*>(dock.first);
		QAction* pAction = w->actionCollection()->action(dock.second);
		QVERIFY(pDock != nullptr);
		QVERIFY(pAction != nullptr);
		QVERIFY(pDock->isVisible());
		QVERIFY(pAction->isChecked());

		pDock->close();
		QVERIFY(!pDock->isVisible());
		QVERIFY(!pAction->isChecked());

		pAction->trigger();
		QVERIFY(pDock->isVisible());
		QVERIFY(pAction->isChecked());
	}

	delete w;
}

/**
 * The dock layout is saved when the window closes and restored by the next
 * window.
 */
void TestMainWindow::workspaceStateRoundTrip()
{
	QPointer<KScope> w = new KScope();

	w->show();
	QVERIFY(QTest::qWaitForWindowExposed(w));
	w->findChild<QDockWidget*>(QStringLiteral("QueryDock"))->hide();
	QVERIFY(w->close());
	QTRY_VERIFY(w.isNull());
	QVERIFY(!Config().getWorkspaceState().isEmpty());

	w = new KScope();
	w->show();
	QVERIFY(QTest::qWaitForWindowExposed(w));
	QVERIFY(w->findChild<QDockWidget*>(QStringLiteral("QueryDock"))->isHidden());
	QVERIFY(!w->actionCollection()->action(
		QStringLiteral("view_toggle_query_dock"))->isChecked());
	QVERIFY(w->findChild<QDockWidget*>(QStringLiteral("FileViewDock"))
		->isVisible());
	delete w;
}

/**
 * The status bar shows the cursor position.
 */
void TestMainWindow::statusBarText()
{
	QPointer<KScope> w = new KScope();

	QLabel* pLabel = cursorLabel(w);
	QVERIFY(pLabel != nullptr);
	QCOMPARE(pLabel->text(), QStringLiteral(" Line: N/A Col: N/A "));

	QVERIFY(QMetaObject::invokeMethod(w, "slotShowCursorPos",
		Q_ARG(uint, 28), Q_ARG(uint, 5)));
	QCOMPARE(pLabel->text(), QStringLiteral(" Line: 28 Col: 5 "));
	delete w;
}

/**
 * Command-line arguments: a project directory opens the project, a missing
 * path is skipped, a source file opens an editor page.
 */
void TestMainWindow::parseCommandLine()
{
	QTemporaryDir dirTmp;
	ProjectManager mgr;
	ProjectBase::Options opt;
	QString sProjDir, sError;

	// A project with one source file (an empty one would open the modal
	// project files dialogue)
	QVERIFY(dirTmp.isValid());
	const QString sBase = QDir(dirTmp.path()).canonicalPath();
	const QString sSource = sBase + QStringLiteral("/main.c");
	QVERIFY(QFile::copy(s_sSample, sSource));
	ProjectBase::getDefOptions(opt);
	QVERIFY2(mgr.create(QStringLiteral("cmdline"), sBase, opt, sProjDir,
		&sError), qPrintable(sError));
	QFile fileList(sProjDir + QStringLiteral("/cscope.files"));
	QVERIFY(fileList.open(QIODevice::WriteOnly | QIODevice::Append));
	fileList.write(sSource.toLocal8Bit() + '\n');
	fileList.close();
	mgr.close();

	// The project directory
	QPointer<KScope> w = new KScope();
	w->parseCmdLine({sProjDir});
	QVERIFY2(w->windowTitle().contains(QStringLiteral("cmdline")),
		qPrintable(w->windowTitle()));
	delete w;

	// A missing path is skipped; a source file opens an editor page
	w = new KScope();
	QTest::ignoreMessage(QtWarningMsg,
		QRegularExpression(QStringLiteral("ignoring missing argument")));
	w->parseCmdLine({sBase + QStringLiteral("/missing.c")});
	QCOMPARE(w->findChild<EditorTabs*>()->count(), 0);

	w->parseCmdLine({sSource});
	QCOMPARE(w->findChild<EditorTabs*>()->count(), 1);
	delete w;
}

/**
 * Dropped local files open editor pages; other URLs are ignored.
 */
void TestMainWindow::dropOpensFiles()
{
	QPointer<KScope> w = new KScope();
	QMimeData data;

	data.setUrls({QUrl::fromLocalFile(s_sSample),
		QUrl(QStringLiteral("https://example.invalid/x.c"))});
	QDropEvent event(QPointF(1, 1), Qt::CopyAction, &data, Qt::LeftButton,
		Qt::NoModifier);

	auto* pTabs = w->findChild<EditorTabs*>();
	QVERIFY(pTabs != nullptr);
	emit pTabs->filesDropped(&event);
	QCOMPARE(pTabs->count(), 1);
	delete w;
}

/**
 * Embedded pixmaps load, and KScope's own pictures are drawn at their size, also
 * on a screen with the scale 2.
 */
void TestMainWindow::pixmapsLoaded()
{
	Pixmaps().init();
	const QPixmap* pFirst = &Pixmaps().getPixmap(KScopePixmaps::SymFunc);

	for (int i = 0; i < KScopePixmaps::PIX_ARRAY_SIZE; i++) {
		QVERIFY(!Pixmaps().getPixmap(
			static_cast<KScopePixmaps::PixName>(i)).isNull());
	}

	const struct {
		const char* szName;
		QIcon icon;
		int nSize;
	} icons[] = {
		{"query_unlocked", GET_ICON(TabUnlocked), 16},
		{"query_locked", GET_ICON(TabLocked), 16},
		{"query_filter", GET_ICON(Filter), 16},
		{"query_filter_clear", GET_ICON(FilterClear), 16},
		{"find", GET_ICON(Find), 16},
		{"preview_show", GET_ICON(PreviewShow), 16},
		{"preview_hide", GET_ICON(PreviewHide), 16},
		{"bookmark", GET_ICON(Bookmarks), 16},
		{"file_rw", GET_ICON(TabRW), 16},
		{"file_ro", GET_ICON(TabRO), 16},
		{"file_save", GET_ICON(TabSave), 16},
		{"tab_list", GET_ICON(TabList), 16},
		{"called_tree", GET_ICON(CalledTree), 22},
		{"calling_tree", GET_ICON(CallingTree), 22},
		{"call_graph", GET_ICON(CallGraph), 22},
		{"application icon", KScopePixmaps::getAppIcon(), 16},
		{"application icon", KScopePixmaps::getAppIcon(), 32},
		{"application icon", KScopePixmaps::getAppIcon(), 128}
	};
	for (const auto& entry : icons) {
		for (qreal dScale : {1.0, 2.0}) {
			const QString sError = iconError(entry.icon, entry.nSize, dScale);
			QVERIFY2(sError.isEmpty(), qPrintable(QStringLiteral(
				"%1, size %2, scale %3: %4").arg(QLatin1String(entry.szName))
				.arg(entry.nSize).arg(dScale).arg(sError)));
		}
	}

	// A second initialisation keeps the same pixmaps
	Pixmaps().init();
	QCOMPARE(&Pixmaps().getPixmap(KScopePixmaps::SymFunc), pFirst);
}

/**
 * The program embeds exactly the pictures of src/images/, and each of them has
 * only what Qt can draw.
 */
void TestMainWindow::picturesEmbedded()
{
	const QDir dir(s_sSourceDir + QStringLiteral("/src/images"));
	const QStringList slFiles = dir.entryList(QDir::Files, QDir::Name);

	QVERIFY(!slFiles.isEmpty());
	QCOMPARE(QDir(QStringLiteral(":/kscope/pics")).entryList(QDir::Files,
		QDir::Name), slFiles);

	for (const QString& sFile : slFiles) {
		QVERIFY2(sFile.endsWith(QLatin1String(".svg")), qPrintable(sFile));
		const QString sError = svgError(dir.filePath(sFile));
		QVERIFY2(sError.isEmpty(), qPrintable(sFile + QStringLiteral(": ") +
			sError));
	}
}

/**
 * Global Bookmarks shows KScope's star, also if the icon theme has an icon for
 * bookmarks.
 */
void TestMainWindow::bookmarksIcon()
{
	QTemporaryDir dir;
	const QString sTheme = dir.filePath(QStringLiteral("kscope-test"));
	QVERIFY(QDir().mkpath(sTheme + QStringLiteral("/16")));
	QFile file(sTheme + QStringLiteral("/index.theme"));
	const QByteArray baIndex("[Icon Theme]\nName=kscope-test\nComment=Test\n"
		"Directories=16\n\n[16]\nSize=16\nType=Fixed\n");
	QVERIFY(file.open(QIODevice::WriteOnly));
	QCOMPARE(file.write(baIndex), baIndex.size());
	file.close();
	QPixmap pix(16, 16);
	pix.fill(Qt::red);
	for (const char* szName : {"bookmark", "bookmarks"}) {
		QVERIFY(pix.save(sTheme + QStringLiteral("/16/") + QLatin1String(szName) +
			QStringLiteral(".png")));
	}

	const QStringList slOldPaths = QIcon::themeSearchPaths();
	const QString sOldName = QIcon::themeName();
	const auto restore = qScopeGuard([&]() {
		QIcon::setThemeSearchPaths(slOldPaths);
		QIcon::setThemeName(sOldName);
	});

	const std::unique_ptr<KScope> w(new KScope());
	const QAction* pAction = w->actionCollection()->action(
		QStringLiteral("go_bookmarks"));
	QVERIFY(pAction != nullptr);
	const QImage star = QIcon(QStringLiteral(":/kscope/pics/bookmark.svg"))
		.pixmap(16).toImage();
	QVERIFY(!star.isNull());
	QCOMPARE(pAction->icon().pixmap(16).toImage(), star);

	QIcon::setThemeSearchPaths({dir.path()});
	QIcon::setThemeName(QStringLiteral("kscope-test"));
	QCOMPARE(QIcon::fromTheme(QStringLiteral("bookmarks")).pixmap(16).toImage()
		.pixelColor(8, 8), QColor(Qt::red));
	QCOMPARE(pAction->icon().pixmap(16).toImage(), star);

	// A window that opens with this theme
	const std::unique_ptr<KScope> other(new KScope());
	QCOMPARE(other->actionCollection()->action(QStringLiteral("go_bookmarks"))
		->icon().pixmap(16).toImage(), star);
}

/**
 * Releasing the shared icons (done by main() after the event loop) frees the
 * embedded pixmaps; the next window creates them again and its query tabs
 * get their icons back.
 */
void TestMainWindow::sharedIconsReleased()
{
	KScope::releaseSharedIcons();

	auto* w = new KScope();
	auto* pQuery = w->findChild<QueryWidget*>();
	QVERIFY(pQuery != nullptr);

	for (int i = 0; i < KScopePixmaps::PIX_ARRAY_SIZE; i++) {
		QVERIFY(!Pixmaps().getPixmap(
			static_cast<KScopePixmaps::PixName>(i)).isNull());
	}

	pQuery->addQueryPage();
	QVERIFY(!pQuery->m_pQueryTabs->tabIcon(0).isNull());
	delete w;

	// Releasing twice is harmless
	KScope::releaseSharedIcons();
	KScope::releaseSharedIcons();
}

/**
 * The external editor command quotes the file path for the shell: a path
 * with spaces and shell syntax reaches the editor as one argument and runs
 * nothing.
 */
void TestMainWindow::extEditorQuoting()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString sMarker = dir.filePath(QStringLiteral("injected"));
	const QString sPath = dir.filePath(QStringLiteral("a b;touch ")) +
		sMarker + QStringLiteral(" $(touch ") + sMarker +
		QStringLiteral(")`touch ") + sMarker + QStringLiteral("`'x\".c");

	QCOMPARE(KScope::extEditorCommand(QStringLiteral("vi +%L %F"),
		QStringLiteral("/src/main.c"), 12),
		QStringLiteral("vi +12 /src/main.c"));

	// Placeholders inside the inserted path are not expanded again
	QCOMPARE(KScope::extEditorCommand(QStringLiteral("vi +%L %F"),
		QStringLiteral("/src/50%Load%F.c"), 7),
		QStringLiteral("vi +7 /src/50%Load%F.c"));

	// A lone or unknown % is copied as it is
	QCOMPARE(KScope::extEditorCommand(QStringLiteral("ed %x 100% %"),
		QStringLiteral("/a"), 1), QStringLiteral("ed %x 100% %"));

	// Run the command through the shell, as slotExtEdit() does, with printf
	// standing in for the editor
	QProcess proc;
	proc.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"),
		KScope::extEditorCommand(QStringLiteral("printf '[%s]' %F +%L"),
		sPath, 7)});
	QVERIFY(proc.waitForFinished(5000));
	QCOMPARE(proc.exitCode(), 0);
	QCOMPARE(QString::fromLocal8Bit(proc.readAllStandardOutput()),
		QStringLiteral("[") + sPath + QStringLiteral("][+7]"));
	QVERIFY(!QFile::exists(sMarker));
}

/**
 * The dialogue lists the passed projects and reports removals.
 */
void TestMainWindow::openProjectDlg()
{
	OpenProjectDlg dlg({QStringLiteral("/a"), QStringLiteral("/b")});
	QSignalSpy spy(&dlg, &OpenProjectDlg::recentProjectRemoved);

	QCOMPARE(dlg.m_pRecentList->count(), 2);
	dlg.m_pRecentList->setCurrentRow(1);
	dlg.m_pRemoveButton->click();

	QCOMPARE(spy.size(), 1);
	QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("/b"));
	QCOMPARE(dlg.m_pRecentList->count(), 1);
}

/**
 * Help > KScope Handbook opens the Markdown handbook found in the data
 * directories, follows links between pages and keeps a single window.
 */
void TestMainWindow::helpContentsOpensHandbook()
{
	const QString sHandbook = m_dirData.filePath(
		QStringLiteral("kscope2/handbook"));
	auto guard = qScopeGuard([&sHandbook]() {
		QDir(sHandbook).removeRecursively();
	});
	QVERIFY(QDir().mkpath(sHandbook));

	const QDir dirSource(s_sSourceDir + QStringLiteral("/doc/en"));
	const QStringList slFiles = dirSource.entryList(
		{QStringLiteral("*.md"), QStringLiteral("*.png")}, QDir::Files);
	for (const QString& sFile : slFiles) {
		QVERIFY(QFile::copy(dirSource.filePath(sFile),
			sHandbook + QLatin1Char('/') + sFile));
	}

	QPointer<KScope> w = new KScope();
	QAction* pHelp = w->actionCollection()->action(
		QStringLiteral("help_contents"));
	QVERIFY(pHelp != nullptr);
	qDebug() << "help action" << pHelp->text() << pHelp->shortcut();
	if (auto* pMenu = qobject_cast<QMenu*>(w->guiFactory()->container(
		QStringLiteral("help"), w))) {
		QStringList slEntries;
		const auto listActions = pMenu->actions();
		for (QAction* pAction : listActions)
			slEntries << pAction->text();
		qDebug() << "help menu" << slEntries;
	}

	pHelp->trigger();
	HandbookDlg* pDlg = w->findChild<HandbookDlg*>();
	QVERIFY(pDlg != nullptr);
	QVERIFY(pDlg->isVisible());

	QTextBrowser* pBrowser = pDlg->browser();
	qDebug() << "source" << pBrowser->source();
	QVERIFY(pBrowser->source().path().endsWith(QLatin1String("/index.md")));
	QCOMPARE(pBrowser->sourceType(), QTextDocument::MarkdownResource);

	// A chapter link opens that page; Back returns to the contents
	pBrowser->setSource(pBrowser->source().resolved(
		QUrl(QStringLiteral("editing.md"))));
	QVERIFY(pBrowser->source().path().endsWith(QLatin1String("/editing.md")));
	QVERIFY(pBrowser->isBackwardAvailable());
	pBrowser->backward();
	QVERIFY(pBrowser->source().path().endsWith(QLatin1String("/index.md")));

	pHelp->trigger();
	QCOMPARE(w->findChildren<HandbookDlg*>().size(), 1);

	delete w;
}

/**
 * Without an installed handbook, Help > KScope Handbook shows a message box and
 * opens no window.
 */
void TestMainWindow::helpContentsMissing()
{
	// GenericDataLocation also searches $XDG_DATA_DIRS, which may hold an
	// installed handbook
	const QByteArray baDataDirs = qgetenv("XDG_DATA_DIRS");
	auto guard = qScopeGuard([&baDataDirs]() {
		qputenv("XDG_DATA_DIRS", baDataDirs);
	});
	qputenv("XDG_DATA_DIRS", m_dirData.path().toLocal8Bit());

	QPointer<KScope> w = new KScope();
	QAction* pHelp = w->actionCollection()->action(
		QStringLiteral("help_contents"));
	QVERIFY(pHelp != nullptr);

	bool bShown = false;
	answerMessageBox(w, QMessageBox::Ok, &bShown);
	pHelp->trigger();

	QVERIFY(bShown);
	QVERIFY(w->findChild<HandbookDlg*>() == nullptr);

	delete w;
}

/**
 * A new link colour reaches the page that the handbook shows. The page, its
 * position and the history stay.
 */
void TestMainWindow::handbookFollowsPalette()
{
	const auto guard = qScopeGuard([]() {
		QApplication::setPalette(QPalette());
	});
	const auto linkColours = [](const QTextBrowser* pBrowser) {
		QSet<QRgb> set;
		for (QTextBlock block = pBrowser->document()->begin(); block.isValid();
			block = block.next()) {
			for (auto itr = block.begin(); !itr.atEnd(); ++itr) {
				const QTextCharFormat fmt = itr.fragment().charFormat();
				if (fmt.isAnchor() && !fmt.anchorHref().isEmpty())
					set += fmt.foreground().color().rgb();
			}
		}
		return set;
	};

	HandbookDlg dlg(s_sSourceDir + QStringLiteral("/doc/en/index.md"));
	dlg.setAttribute(Qt::WA_DeleteOnClose, false);
	dlg.show();
	QTextBrowser* pBrowser = dlg.browser();
	dlg.showPage(QStringLiteral("editing.md"));
	QScrollBar* pBar = pBrowser->verticalScrollBar();
	QTRY_VERIFY(pBar->maximum() > 100);
	const int nPos = pBar->maximum() / 2;
	pBar->setValue(nPos);
	const QUrl url = pBrowser->source();

	const QColor clrLink(0x12, 0xab, 0xcd);
	QVERIFY(!linkColours(pBrowser).isEmpty());
	QVERIFY(!linkColours(pBrowser).contains(clrLink.rgb()));

	QPalette pal = QApplication::palette();
	pal.setColor(QPalette::Link, clrLink);
	QApplication::setPalette(pal);
	QTRY_COMPARE(linkColours(pBrowser), QSet<QRgb>{clrLink.rgb()});
	QCOMPARE(pBrowser->source(), url);
	QCOMPARE(pBar->value(), nPos);
	QCOMPARE(pBrowser->backwardHistoryCount(), 1);
}

/**
 * The links of the Welcome message open pages of the handbook, which stays open
 * after the message is closed; the message keeps its text.
 */
void TestMainWindow::welcomeLinks()
{
	const QString sHandbook = m_dirData.filePath(
		QStringLiteral("kscope2/handbook"));
	auto guard = qScopeGuard([&sHandbook]() {
		QDir(sHandbook).removeRecursively();
	});
	QVERIFY(QDir().mkpath(sHandbook));
	const QDir dirSource(s_sSourceDir + QStringLiteral("/doc/en"));
	for (const QString& sFile : dirSource.entryList(
		{QStringLiteral("*.md")}, QDir::Files)) {
		QVERIFY(QFile::copy(dirSource.filePath(sFile),
			sHandbook + QLatin1Char('/') + sFile));
	}

	QPointer<KScope> w = new KScope();
	const QList<std::pair<QString, QString>> listLinks = {
		{"Configure", "config_dlg.md"}, {"Create", "projects.md"},
		{"Populate", "projects.md"}, {"Browse", "query_system.md"},
		{"edit", "editing.md"}, {"manual", "index.md"}};
	QStringList slPages;
	bool bKept = false, bChild = false;
	QTimer::singleShot(0, w, [&]() {
		auto* pDlg = qobject_cast<WelcomeDlg*>(
			QApplication::activeModalWidget());
		if (pDlg == nullptr)
			return;

		QTextBrowser* pBrowser = pDlg->m_pBrowser;
		const QString sText = pBrowser->toPlainText();
		for (const auto& link : listLinks) {
			const QTextCursor cur = pBrowser->document()->find(link.first, 0,
				QTextDocument::FindCaseSensitively |
				QTextDocument::FindWholeWords);
			QTest::mouseClick(pBrowser->viewport(), Qt::LeftButton, {},
				pBrowser->cursorRect(cur).center() - QPoint(5, 0));
			const auto* pBook = pDlg->findChild<HandbookDlg*>();
			slPages << (pBook == nullptr ? QString() :
				pBook->browser()->source().fileName());
		}

		bKept = !sText.isEmpty() && pBrowser->toPlainText() == sText;
		bChild = pDlg->findChildren<HandbookDlg*>().size() == 1;
		pDlg->reject();
	});
	w->actionCollection()->action(QStringLiteral("help_welcome"))->trigger();

	QStringList slExpected;
	for (const auto& link : listLinks)
		slExpected << link.second;
	QCOMPARE(slPages, slExpected);
	QVERIFY(bKept);
	QVERIFY(bChild);

	const HandbookDlg* pBook = w->findChild<HandbookDlg*>();
	QVERIFY(pBook != nullptr);
	QVERIFY(pBook->isVisible());
	QVERIFY(!pBook->browser()->toPlainText().isEmpty());
	delete w;
}

QTEST_MAIN(TestMainWindow)

#include "tst_mainwindow.moc"
