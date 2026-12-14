/*
 * tst_mainwindow: Qt Test for the KScope main window after the Qt 6 port: the
 * KF6 XMLGUI file and the actions (names, default shortcuts, project group),
 * the dock widgets and their toggles, the saved window layout, the cursor
 * position label, command-line arguments, file drops, the embedded pictures
 * and the open-project dialogue.
 *
 * The configuration, KF6 window state and XMLGUI data live in temporary XDG
 * directories (KF6 keeps the window state in $XDG_STATE_HOME/kscopestaterc); the
 * cscope, ctags and dot paths point at the fake tools in tests/port/fixtures,
 * and no test verifies Cscope, so no database is built.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/port/main-window.md.
 */

#include <QAction>
#include <QDir>
#include <QDockWidget>
#include <QDropEvent>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QMimeData>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTemporaryDir>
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
#include <utility>

#include "editortabs.h"
#include "fileview.h"
#include "kscope.h"
#include "kscopeactions.h"
#include "kscopeconfig.h"
#include "kscopepixmaps.h"
#include "openprojectdlg.h"
#include "projectbase.h"
#include "projectmanager.h"
#include "querywidget.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

const QString s_sSourceDir = QStringLiteral(KSCOPE_SOURCE_DIR);
const QString s_sFixtures = s_sSourceDir + QStringLiteral("/tests/port/fixtures");
const QString s_sSample = s_sSourceDir +
	QStringLiteral("/tests/baseline/sample/src/main.c");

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
	void projectGroup();
	void dockObjectNames();
	void dockToggles();
	void workspaceStateRoundTrip();
	void statusBarText();
	void parseCommandLine();
	void dropOpensFiles();
	void pixmapsLoaded();
	void sharedIconsReleased();
	void extEditorQuoting();
	void openProjectDlg();

private:
	/** XDG_CONFIG_HOME: kscoperc. */
	QTemporaryDir m_dirConfig;

	/** XDG_DATA_HOME: the XMLGUI local files. */
	QTemporaryDir m_dirData;
	
	/** XDG_STATE_HOME: the KF6 window state (kscopestaterc). */
	QTemporaryDir m_dirState;
	
	/** XDG_CACHE_HOME. */
	QTemporaryDir m_dirCache;

	/** An empty KDEHOME, so no KDE 3 settings are migrated. */
	QTemporaryDir m_dirKdeHome;
};

/**
 * Points the configuration at temporary directories and writes a kscoperc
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
	QCoreApplication::setApplicationName(QStringLiteral("kscope"));
	KLocalizedString::setApplicationDomain("kscope");

	KConfig conf(m_dirConfig.filePath(QStringLiteral("kscoperc")),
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

	for (const char* szName : {"file", "project", "cscope", "window",
		"query_popup"}) {
		QVERIFY2(w->guiFactory()->container(QLatin1String(szName), w) != nullptr,
			szName);
	}

	for (const char* szName : {"mainToolBar", "projectToolBar",
		"navigateToolBar", "queryToolBar", "workspaceToolBar"}) {
		QVERIFY2(w->findChild<KToolBar*>(QLatin1String(szName)) != nullptr,
			szName);
	}

	delete w;
}

/**
 * Every action named in kscopeui.rc exists in the action collection.
 */
void TestMainWindow::rcActionsResolve()
{
	QPointer<KScope> w = new KScope();
	QFile file(QStringLiteral(":/kxmlgui5/kscope/kscopeui.rc"));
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
 * The 47 actions of 1.6.2 exist under their names.
 */
void TestMainWindow::actionsCreated()
{
	QPointer<KScope> w = new KScope();
	const QStringList slNames = {
		"file_new", "file_open", "file_close", "file_quit", "options_configure",
		"options_configure_keybinding", "file_open_file_from_list",
		"file_save_all", "edit_external_editor", "edit_goto_tag",
		"edit_comp_symbol", "project_new", "project_open", "project_cscope_out",
		"project_add_rem_files", "project_properties", "project_make",
		"project_remake", "project_close", "cscope_references",
		"cscope_definition", "cscope_called", "cscope_calling", "cscope_text",
		"cscope_pattern", "cscope_file", "cscope_including", "cscope_quick_def",
		"cscope_call_tree", "cscope_rebuild", "go_prev_result",
		"go_next_result", "go_prev_pos", "go_next_pos", "go_history",
		"go_bookmarks", "view_toggle_tag_list", "view_toggle_filelist_dock",
		"view_toggle_query_dock", "window_close_all", "window_go_left",
		"window_go_right", "help_welcome", "query_new", "query_refresh",
		"query_toggle_locked", "query_close"};

	QCOMPARE(slNames.size(), 47);
	for (const QString& sName : slNames)
		QVERIFY2(w->actionCollection()->action(sName) != nullptr, qPrintable(sName));

	delete w;
}

/**
 * Default shortcuts of BL-151.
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
		{"go_bookmarks", "Ctrl+Shift+G"},
		{"view_toggle_filelist_dock", "Ctrl+/"},
		{"view_toggle_query_dock", "Ctrl+."},
		{"view_toggle_tag_list", "Ctrl+'"},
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
 * Each action has its 1.6.2 default shortcut.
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
 * Closing a dock unchecks its View toggle; the toggle shows it again
 * (BL-152).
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
 * The status bar shows the cursor position (BL-125).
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
 * path is skipped, a source file opens an editor page (BL-161).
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
 * Embedded pixmaps and KScope's own pictures load.
 */
void TestMainWindow::pixmapsLoaded()
{
	Pixmaps().init();
	const QPixmap* pFirst = &Pixmaps().getPixmap(KScopePixmaps::SymFunc);

	for (int i = 0; i < KScopePixmaps::PIX_ARRAY_SIZE; i++) {
		QVERIFY(!Pixmaps().getPixmap(
			static_cast<KScopePixmaps::PixName>(i)).isNull());
	}

	for (KScopePixmaps::LoadPixName name : {KScopePixmaps::TabUnlocked,
		KScopePixmaps::TabLocked, KScopePixmaps::TabRW, KScopePixmaps::TabRO,
		KScopePixmaps::TabSave, KScopePixmaps::TabList,
		KScopePixmaps::CalledTree, KScopePixmaps::CallingTree,
		KScopePixmaps::CallGraph}) {
		QVERIFY2(!Pixmaps().getPixmap(name).isNull(),
			qPrintable(QString::number(name)));
	}

	// A second initialisation keeps the same pixmaps
	Pixmaps().init();
	QCOMPARE(&Pixmaps().getPixmap(KScopePixmaps::SymFunc), pFirst);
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

QTEST_MAIN(TestMainWindow)

#include "tst_mainwindow.moc"
