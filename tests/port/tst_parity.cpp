/*
 * tst_parity: end-to-end Qt Test of the KScope main window on the baseline sample
 * project (tests/baseline/sample) with the real cscope, ctags and dot.
 *
 * The expected results are those of the 1.6.2 behaviour checklist
 * (docs/baseline/checklist.md); the functions name the BL-NNN items they check.
 * Source lines are compared with the sample files themselves.
 *
 * Each test works on its own copy of the sample. The configuration, KF6 window
 * state and the kscope_config script live in temporary XDG directories. The
 * debug output of KScope is printed on request only, for example with
 * QT_LOGGING_RULES="kscope.*.debug=true".
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/port/parity-results.md.
 */

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QtTest>
#include <KActionCollection>
#include <KConfig>
#include <KConfigGroup>
#include <kconfig_version.h>
#include <KLocalizedString>
#include <KTextEditor/Document>
#include <memory>

#include "calltreedlg.h"
#include "calltreemanager.h"
#include "cscopefrontend.h"
#include "editorpage.h"
#include "editortabs.h"
#include "filelist.h"
#include "graphwidget.h"
#include "kscope.h"
#include "progressdlg.h"
#include "project.h"
#include "projectmanager.h"
#include "queryview.h"
#include "querywidget.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

const QString s_sSourceDir = QStringLiteral(KSCOPE_SOURCE_DIR);

/** Time limit for a database build or a query, in milliseconds. */
const int TIMEOUT = 20000;

/** The sources of the sample project, relative to its root. */
const QStringList s_slSources = {"include/config.h", "include/shapes.h",
	"include/util.h", "src/main.c", "src/shapes.c", "src/util/broken.c",
	"src/util/log.c", "src/util/strutil.c"};

/** One query record: function, file relative to the root, line and text. */
typedef QStringList Record;

/**
 * @param	sPath	The path of a text file
 * @return	The contents of the file, empty if it cannot be read
 */
QString readFile(const QString& sPath)
{
	QFile file(sPath);

	if (!file.open(QIODevice::ReadOnly))
		return QString();

	return QString::fromUtf8(file.readAll());
}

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
 * Prints the version line of a tool.
 * @param	sPath	The program
 * @param	sArg	The option that prints the version
 */
void printVersion(const QString& sPath, const QString& sArg)
{
	QProcess proc;

	proc.setProcessChannelMode(QProcess::MergedChannels);
	proc.start(sPath, {sArg});
	proc.waitForFinished(5000);
	qInfo("%s: %s", qPrintable(sPath),
		proc.readAll().split('\n').constFirst().constData());
}

/**
 * Answers the next message box by clicking one of its buttons.
 * @param	pContext	An object living as long as the calling test function
 * @param	button		The standard button to click
 * @param	pText		Receives the text of the message box
 */
void answerMessageBox(QObject* pContext, QMessageBox::StandardButton button,
	QString* pText)
{
	const int MAX_TRIES = 300;
	QTimer* pTimer = new QTimer(pContext);
	auto pTries = std::make_shared<int>(0);

	pTimer->setInterval(10);
	QObject::connect(pTimer, &QTimer::timeout, pTimer,
		[pTimer, pTries, button, pText]() {
		auto* pBox = qobject_cast<QMessageBox*>(
			QApplication::activeModalWidget());
		if (pBox == nullptr) {
			if (++*pTries < MAX_TRIES)
				return;

			qWarning("answerMessageBox: no message box appeared");
		}
		else {
			*pText = pBox->text();
			pBox->button(button)->click();
		}

		pTimer->stop();
		pTimer->deleteLater();
	});
	pTimer->start();
}

/**
 * Passes a fixed list of files to Project::storeFileList().
 */
class ListSource : public FileListSource
{
public:
	explicit ListSource(const QStringList& slFiles) : m_slFiles(slFiles) {}

	bool firstItem(QString& sFile) override
	{
		m_nNext = 0;
		return nextItem(sFile);
	}

	bool nextItem(QString& sFile) override
	{
		if (m_nNext >= m_slFiles.size())
			return false;

		sFile = m_slFiles.at(m_nNext++);
		return true;
	}

private:
	QStringList m_slFiles;
	int m_nNext = 0;
};

/**
 * A copy of the sample with a project in <root>/.cscope (P-std of the
 * checklist), and a main window working on it.
 */
class Sandbox
{
public:
	~Sandbox() { delete m_pWindow; }

	bool create();
	bool useSavedProject();
	bool openWindow();
	bool openProject();
	bool closeProject();
	bool waitBuilt();
	bool query(uint nType, const QString& sText, bool bCase = true);

	QString path(const QString& sFile) const { return m_sRoot + '/' + sFile; }
	QString projDir() const { return path(QStringLiteral(".cscope")); }
	QString sourceLine(const QString& sFile, int nLine) const;
	KConfigGroup session();

	QAction* action(const char* szName) const
	{
		return m_pWindow->actionCollection()->action(QLatin1String(szName));
	}

	QueryWidget* queries() const { return m_pWindow->findChild<QueryWidget*>(); }
	QTabWidget* queryTabs() const { return queries()->m_pQueryTabs; }
	EditorTabs* editors() const { return m_pWindow->findChild<EditorTabs*>(); }
	QueryView* view(int nTab) const
	{
		return queryTabs()->widget(nTab)->findChild<QueryView*>();
	}
	QueryView* currentView() const { return view(queryTabs()->currentIndex()); }
	int findTab(const QString& sCaption) const;
	QList<Record> records(const QueryView* pView) const;
	QString cursor() const;

	/** The main window. */
	KScope* m_pWindow = nullptr;

private:
	QTemporaryDir m_dir;
	QString m_sRoot;
	std::unique_ptr<KConfig> m_pProjConf;
};

/**
 * Copies the sample and creates the project with all its files.
 * @return	true if successful
 */
bool Sandbox::create()
{
	const QString sSample = s_sSourceDir +
		QStringLiteral("/tests/baseline/sample/");
	ProjectManager mgr;
	ProjectBase::Options opt;
	QString sProjDir, sError;
	QStringList slFiles;

	m_sRoot = QDir(m_dir.path()).canonicalPath();
	for (const QString& sFile : s_slSources) {
		if (!QDir().mkpath(QFileInfo(path(sFile)).absolutePath()) ||
			!QFile::copy(sSample + sFile, path(sFile))) {
			return false;
		}

		slFiles << path(sFile);
	}

	ProjectBase::getDefOptions(opt);
	opt.sSrcRootPath = m_sRoot;
	if (!mgr.create(QStringLiteral("sample"), projDir(), opt, sProjDir,
		&sError) || !mgr.open(sProjDir, &sError)) {
		qWarning("cannot create the project: %s", qPrintable(sError));
		return false;
	}

	ListSource source(slFiles);
	const bool bStored = mgr.curProject()->storeFileList(&source);
	mgr.close();
	return bStored;
}

/**
 * Replaces the project by the one that KScope 1.6.2 saved for the sample, with
 * its session (docs/baseline/reference-build.md).
 * @return	true if successful
 */
bool Sandbox::useSavedProject()
{
	const QDir dirSaved(s_sSourceDir +
		QStringLiteral("/tests/baseline/fixtures-2008/saved"));
	const QStringList slFiles = dirSaved.entryList(QDir::Files);

	if (!QDir(projDir()).removeRecursively() || !QDir().mkpath(projDir()))
		return false;

	for (const QString& sFile : slFiles) {
		QFile file(projDir() + '/' + sFile);
		if (!file.open(QIODevice::WriteOnly))
			return false;

		file.write(readFile(dirSaved.filePath(sFile)).replace(
			QLatin1String("$SAMPLE"), m_sRoot).toUtf8());
	}

	return !slFiles.isEmpty();
}

/**
 * Replaces the main window by a new one and waits for the Cscope check.
 * @return	true if successful
 */
bool Sandbox::openWindow()
{
	delete m_pWindow;
	m_pWindow = new KScope();
	m_pWindow->show();
	if (!QTest::qWaitForWindowExposed(m_pWindow))
		return false;

	m_pWindow->verifyCscope();
	return QTest::qWaitFor([this]() {
		return m_pWindow->statusBar()->currentMessage().endsWith(
			QLatin1String("installation...Done"));
	}, TIMEOUT);
}

/**
 * Opens the project and waits until its database is up to date.
 * @return	true if successful
 */
bool Sandbox::openProject()
{
	m_pWindow->openProject(projDir());
	return waitBuilt();
}

/**
 * Closes the project with Project > Close Project.
 * @return	true if no project is open afterwards
 */
bool Sandbox::closeProject()
{
	action("project_close")->trigger();
	return !action("project_close")->isEnabled();
}

/**
 * Waits for the end of a database build. The first build shows a progress
 * dialogue, which is deleted at the end; later ones report in the status bar.
 * @return	true if the build ended in time
 */
bool Sandbox::waitBuilt()
{
	const bool bFirst = m_pWindow->findChild<ProgressDlg*>() != nullptr;

	return QTest::qWaitFor([this, bFirst]() {
		if (bFirst) {
			return m_pWindow->findChild<ProgressDlg*>() == nullptr &&
				QFile::exists(projDir() + QStringLiteral("/cscope.out"));
		}

		return m_pWindow->statusBar()->currentMessage().endsWith(
			QLatin1String("database...Done!"));
	}, TIMEOUT);
}

/**
 * Runs a query in the query window and waits for its end.
 * @param	nType	The query type
 * @param	sText	The query text
 * @param	bCase	true for a case-sensitive query
 * @return	true if the query ended in time
 */
bool Sandbox::query(uint nType, const QString& sText, bool bCase)
{
	queries()->initQuery(nType, sText, bCase);

	// A single result opens an editor, but keeps the query page current
	auto* pPage = qobject_cast<QueryPage*>(queryTabs()->currentWidget());
	if (pPage == nullptr)
		return false;

	return QTest::qWaitFor([pPage]() {
		return !pPage->isRunning() &&
			pPage->findChild<QueryView*>()->topLevelItemCount() > 0;
	}, TIMEOUT);
}

/**
 * @param	sFile	A file of the sample, relative to the root
 * @param	nLine	A line number, starting at 1
 * @return	The line without white space at its ends
 */
QString Sandbox::sourceLine(const QString& sFile, int nLine) const
{
	return readFile(path(sFile)).split('\n').value(nLine - 1).trimmed();
}

/**
 * @return	The [Session] group of cscope.proj, read again from disk
 */
KConfigGroup Sandbox::session()
{
	m_pProjConf = std::make_unique<KConfig>(projDir() +
		QStringLiteral("/cscope.proj"), KConfig::SimpleConfig);
	return m_pProjConf->group(QStringLiteral("Session"));
}

/**
 * @param	sCaption	A full page caption
 * @return	The index of the query page with this caption, -1 if none
 */
int Sandbox::findTab(const QString& sCaption) const
{
	for (int i = 0; i < queryTabs()->count(); i++) {
		if (queryTabs()->tabText(i) == sCaption)
			return i;
	}

	return -1;
}

/**
 * @param	pView	A list of query results
 * @return	The records in display order, with paths relative to the root
 */
QList<Record> Sandbox::records(const QueryView* pView) const
{
	QList<Record> listRecords;

	for (int i = 0; i < pView->topLevelItemCount(); i++) {
		const QTreeWidgetItem* pItem = pView->topLevelItem(i);
		QString sFile = pItem->text(1);

		if (sFile.startsWith(m_sRoot + '/'))
			sFile.remove(0, m_sRoot.size() + 1);

		listRecords << Record{pItem->text(0), sFile, pItem->text(2),
			pItem->text(3)};
	}

	return listRecords;
}

/**
 * @return	The position in the current editor as "file:line:column", with the
 *			path relative to the root; empty if no editor is open
 */
QString Sandbox::cursor() const
{
	EditorPage* pPage = editors()->getCurrentPage();
	uint nLine = 0, nCol = 0;

	if (pPage == nullptr || !pPage->getCursorPos(nLine, nCol))
		return QString();

	return QStringLiteral("%1:%2:%3").arg(
		pPage->getFilePath().mid(m_sRoot.size() + 1)).arg(nLine).arg(nCol);
}

} // namespace

/**
 * Tests the main window on the sample project.
 */
class TestParity : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void databaseBuild();
	void queryRecords_data();
	void queryRecords();
	void openResult();
	void lockedPageRestored();
	void sessionRestored();
	void temporaryProject();
	void projectOf162();

private:
	/** XDG_CONFIG_HOME, XDG_DATA_HOME, XDG_STATE_HOME, XDG_CACHE_HOME and
		KDEHOME are sub-directories of it. */
	QTemporaryDir m_dirHome;
};

/**
 * Finds the tools, and writes a configuration that uses them and opens no
 * first-run dialogue.
 */
void TestParity::initTestCase()
{
	const QString sCscope = QStandardPaths::findExecutable(
		QStringLiteral("cscope"));
	const QString sCtags = QStandardPaths::findExecutable(
		QStringLiteral("ctags"));
	const QString sDot = QStandardPaths::findExecutable(QStringLiteral("dot"));

	if (sCscope.isEmpty())
		QSKIP("cscope not installed");
	if (sCtags.isEmpty())
		QSKIP("ctags not installed");

	printVersion(sCscope, QStringLiteral("-V"));
	printVersion(sCtags, QStringLiteral("--version"));
	if (sDot.isEmpty())
		qInfo("dot: not installed");
	else
		printVersion(sDot, QStringLiteral("-V"));

	QVERIFY(m_dirHome.isValid());
	for (const char* szVar : {"XDG_CONFIG_HOME", "XDG_DATA_HOME",
		"XDG_STATE_HOME", "XDG_CACHE_HOME", "KDEHOME"}) {
		const QString sDir = m_dirHome.filePath(QLatin1String(szVar));
		QVERIFY(QDir().mkpath(sDir));
		qputenv(szVar, sDir.toLocal8Bit());
	}

	// An uninstalled build does not find the script otherwise
	const QString sData = m_dirHome.filePath(
		QStringLiteral("XDG_DATA_HOME/kscope"));
	QVERIFY(QDir().mkpath(sData));
	QVERIFY(QFile::copy(s_sSourceDir + QStringLiteral("/src/kscope_config"),
		sData + QStringLiteral("/kscope_config")));

	QCoreApplication::setApplicationName(QStringLiteral("kscope"));
	KLocalizedString::setApplicationDomain("kscope");

	KConfig conf(m_dirHome.filePath(QStringLiteral("XDG_CONFIG_HOME/kscoperc")),
		KConfig::SimpleConfig);
	KConfigGroup grp = conf.group(QStringLiteral("General"));
	grp.writeEntry("FirstTime", false);
	grp.writeEntry("ShowWelcomeDlg", false);
	grp = conf.group(QStringLiteral("Programs"));
	grp.writeEntry("CScope", sCscope);
	grp.writeEntry("CTags", sCtags);
	grp.writeEntry("Dot", sDot);
	QVERIFY(syncConfig(conf));
}

/**
 * The first build shows a progress dialogue without a cancel button, a later
 * one reports in the status bar (BL-013).
 */
void TestParity::databaseBuild()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());

	// No database yet
	box.m_pWindow->openProject(box.projDir());
	QVERIFY(box.m_pWindow->windowTitle().startsWith(QLatin1String("sample")));
	auto* pProgress = box.m_pWindow->findChild<ProgressDlg*>();
	QVERIFY(pProgress != nullptr);
	QCOMPARE(pProgress->labelText(),
		QStringLiteral("Please wait while KScope builds the database"));
	QVERIFY(pProgress->findChildren<QPushButton*>().isEmpty());
	QVERIFY(box.waitBuilt());
	for (const char* szFile : {"cscope.out", "cscope.in.out", "cscope.po.out"}) {
		QVERIFY2(QFile::exists(box.projDir() + '/' + QLatin1String(szFile)),
			szFile);
	}

	// Rebuild the existing database
	QSignalSpy spy(box.m_pWindow->statusBar(), &QStatusBar::messageChanged);
	box.action("cscope_rebuild")->trigger();
	QVERIFY(box.m_pWindow->findChild<ProgressDlg*>() == nullptr);
	QVERIFY(box.waitBuilt());

	QStringList slMessages;
	for (const QList<QVariant>& args : std::as_const(spy))
		slMessages << args.at(0).toString();
	QVERIFY2(QRegularExpression(QStringLiteral(
		"^Rebuilding the cross reference database\\.\\.\\. \\d+%$"))
		.match(slMessages.value(0)).hasMatch(), qPrintable(slMessages.join('|')));
	QCOMPARE(slMessages.last(),
		QStringLiteral("Rebuilding the cross reference database...Done!"));
}

/**
 * Queries of every type with the records listed in the checklist. The text
 * of a record is the source line, unless the third field gives another one.
 */
void TestParity::queryRecords_data()
{
	QTest::addColumn<uint>("nType");
	QTest::addColumn<QString>("sText");
	QTest::addColumn<bool>("bCase");
	QTest::addColumn<QString>("sCaption");
	// "function file:line[ text]"
	QTest::addColumn<QStringList>("slExpected");

	QTest::newRow("BL-031 references") << uint(CscopeFrontend::Reference)
		<< "log_msg" << true << "References to log_msg"
		<< QStringList{"<global> include/util.h:5",
			"process_items src/main.c:11", "process_items src/main.c:14",
			"process_items src/main.c:15", "run_app src/main.c:28",
			"run_app src/main.c:29", "run_app src/main.c:30",
			"log_msg src/util/log.c:7"};
	QTest::newRow("BL-032 definition") << uint(CscopeFrontend::Definition)
		<< "log_msg" << true << "Definition of log_msg"
		<< QStringList{"log_msg src/util/log.c:7"};
	QTest::newRow("BL-033 called") << uint(CscopeFrontend::Called)
		<< "process_items" << true << "Functions called by process_items"
		<< QStringList{"log_msg src/main.c:11", "compute_area src/main.c:13",
			"log_msg src/main.c:14", "log_msg src/main.c:15"};
	QTest::newRow("BL-034 calling") << uint(CscopeFrontend::Calling)
		<< "log_msg" << true << "Functions calling log_msg"
		<< QStringList{"process_items src/main.c:11",
			"process_items src/main.c:14", "process_items src/main.c:15",
			"run_app src/main.c:28", "run_app src/main.c:29",
			"run_app src/main.c:30"};
	QTest::newRow("BL-035 text") << uint(CscopeFrontend::Text)
		<< "KSCOPE_BASELINE_MARKER" << true
		<< "Search for KSCOPE_BASELINE_MARKER"
		<< QStringList{"<unknown> include/config.h:7"};
	QTest::newRow("BL-035 macro references") << uint(CscopeFrontend::Reference)
		<< "BASELINE_MARKER" << true << "References to BASELINE_MARKER"
		<< QStringList{"<global> include/config.h:7",
			"process_items src/main.c:15"};
	QTest::newRow("BL-036 pattern") << uint(CscopeFrontend::Pattern)
		<< "is_(even|odd)" << true << "EGrep Search for is_(even|odd)"
		<< QStringList{"<unknown> include/shapes.h:18",
			"<unknown> include/shapes.h:19", "<unknown> src/main.c:30",
			"<unknown> src/shapes.c:29", "<unknown> src/shapes.c:30",
			"<unknown> src/shapes.c:32", "<unknown> src/shapes.c:35",
			"<unknown> src/shapes.c:37"};
	QTest::newRow("BL-037 file") << uint(CscopeFrontend::FileName)
		<< "log.c" << true << "Files named log.c"
		<< QStringList{"<unknown> src/util/log.c:1 <unknown>"};
	QTest::newRow("BL-037 files") << uint(CscopeFrontend::FileName)
		<< "util" << true << "Files named util"
		<< QStringList{"<unknown> include/util.h:1 <unknown>",
			"<unknown> src/util/broken.c:1 <unknown>",
			"<unknown> src/util/log.c:1 <unknown>",
			"<unknown> src/util/strutil.c:1 <unknown>"};
	QTest::newRow("BL-038 util.h") << uint(CscopeFrontend::Including)
		<< "util.h" << true << "Files #including util.h"
		<< QStringList{"<global> src/main.c:5", "<global> src/util/broken.c:2",
			"<global> src/util/log.c:5", "<global> src/util/strutil.c:3"};
	QTest::newRow("BL-038 config.h") << uint(CscopeFrontend::Including)
		<< "config.h" << true << "Files #including config.h"
		<< QStringList{"<global> include/shapes.h:5", "<global> src/main.c:3"};
	QTest::newRow("BL-038 shapes.h") << uint(CscopeFrontend::Including)
		<< "shapes.h" << true << "Files #including shapes.h"
		<< QStringList{"<global> src/main.c:4", "<global> src/shapes.c:2"};
	QTest::newRow("BL-042 case-sensitive") << uint(CscopeFrontend::Definition)
		<< "count_items" << true << "Definition of count_items"
		<< QStringList{"count_items src/util/strutil.c:5"};
	QTest::newRow("BL-042 case-insensitive") << uint(CscopeFrontend::Definition)
		<< "count_items" << false << "Definition of count_items"
		<< QStringList{"count_items src/util/strutil.c:5",
			"count_items src/util/strutil.c:16"};
}

/**
 * A query shows its caption and exactly the expected records, in cscope's
 * order. A single record is opened in an editor at once.
 */
void TestParity::queryRecords()
{
	QFETCH(uint, nType);
	QFETCH(QString, sText);
	QFETCH(bool, bCase);
	QFETCH(QString, sCaption);
	QFETCH(QStringList, slExpected);
	static const QRegularExpression reRecord(
		QStringLiteral("^(\\S+) (\\S+):(\\d+)(?: (.*))?$"));
	Sandbox box;
	QList<Record> listExpected;

	QVERIFY(box.create());
	for (const QString& sRecord : std::as_const(slExpected)) {
		const QRegularExpressionMatch m = reRecord.match(sRecord);
		QVERIFY2(m.hasMatch(), qPrintable(sRecord));
		const QString sLineText = m.hasCaptured(4) ? m.captured(4) :
			box.sourceLine(m.captured(2), m.captured(3).toInt());
		listExpected << Record{m.captured(1), m.captured(2), m.captured(3),
			sLineText};
	}

	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(nType, sText, bCase));
	QCOMPARE(box.queryTabs()->tabText(box.queryTabs()->currentIndex()),
		sCaption);
	QCOMPARE(box.records(box.currentView()), listExpected);

	if (listExpected.size() > 1) {
		QCOMPARE(box.editors()->count(), 0);
		return;
	}

	const Record& rec = listExpected.constFirst();
	QTRY_COMPARE(box.cursor(), rec.at(1) + ':' + rec.at(2) + ":1");
}

/**
 * A double click and Enter open a record, reuse the editor and add history
 * records (BL-049).
 */
void TestParity::openResult()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeFrontend::Reference, QStringLiteral("log_msg")));

	QueryView* pView = box.currentView();
	QTreeWidgetItem* pItem = pView->topLevelItem(4);
	QCOMPARE(pItem->text(2), QStringLiteral("28"));
	const QPoint pt = pView->visualItemRect(pItem).center();
	QTest::mouseClick(pView->viewport(), Qt::LeftButton, {}, pt);
	QTest::mouseDClick(pView->viewport(), Qt::LeftButton, {}, pt);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:28:1"));

	pItem = pView->topLevelItem(2);
	QCOMPARE(pItem->text(2), QStringLiteral("14"));
	pView->setCurrentItem(pItem);
	QTest::keyClick(pView, Qt::Key_Return);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:14:1"));
	QCOMPARE(box.editors()->count(), 1);

	// Newest on top
	const int nHistory = box.findTab(QStringLiteral("History 1"));
	QVERIFY(nHistory >= 0);
	QCOMPARE(box.records(box.view(nHistory)), (QList<Record>{
		{"", "src/main.c", "14", box.sourceLine("src/main.c", 14)},
		{"", "src/main.c", "28", box.sourceLine("src/main.c", 28)}}));
}

/**
 * A locked query page is stored when the project is closed and comes back
 * locked; an unlocked one does not (BL-062).
 */
void TestParity::lockedPageRestored()
{
	const QString sCaption = QStringLiteral("References to log_msg");
	const QString sFile = QStringLiteral("References_to_log_msg1");
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	QVERIFY(box.query(CscopeFrontend::Reference, QStringLiteral("log_msg")));
	const QList<Record> listRecords = box.records(box.currentView());
	QCOMPARE(listRecords.size(), 8);
	box.queries()->slotLockCurrent(true);
	QVERIFY(box.query(CscopeFrontend::Definition, QStringLiteral("count_items")));
	QVERIFY(box.findTab(sCaption) >= 0);
	QVERIFY(box.closeProject());
	QCOMPARE(box.queryTabs()->count(), 0);

	const QStringList slLines = readFile(box.projDir() + '/' + sFile)
		.split('\n');
	QCOMPARE(slLines.mid(0, 4), (QStringList{"VERSION=2", sCaption, "0",
		"log_msg"}));
	QCOMPARE(slLines.size(), 4 + 8 * 4 + 1);
	QCOMPARE(box.session().readEntry("QueryFiles", QStringList()),
		QStringList{sFile});

	QVERIFY(box.openProject());
	const int nTab = box.findTab(sCaption);
	QVERIFY(nTab >= 0);
	QVERIFY(qobject_cast<QueryPageBase*>(box.queryTabs()->widget(nTab))
		->isLocked());
	QCOMPARE(box.findTab(QStringLiteral("Definition of count_items")), -1);
	QVERIFY(!QFile::exists(box.projDir() + '/' + sFile));

	// The page is sorted after loading, as in 1.6.2
	QList<Record> listLoaded = box.records(box.view(nTab));
	QList<Record> listSaved = listRecords;
	std::sort(listLoaded.begin(), listLoaded.end());
	std::sort(listSaved.begin(), listSaved.end());
	QCOMPARE(listLoaded, listSaved);
}

/**
 * Open files with their cursors, the active file, bookmarks, a locked history
 * page and an open call graph are restored by a new window (BL-162 to
 * BL-164).
 */
void TestParity::sessionRestored()
{
	const struct { const char* szFile; uint nLine; uint nCol; } files[] = {
		{"src/main.c", 28, 5}, {"src/util/log.c", 7, 1}, {"src/shapes.c", 24, 1}};
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	// Two jumps fill the history page; then place the cursors
	QVERIFY(box.query(CscopeFrontend::Definition, QStringLiteral("log_msg")));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));
	QVERIFY(box.query(CscopeFrontend::Definition, QStringLiteral("run_app")));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:19:1"));
	const int nHistory = box.findTab(QStringLiteral("History 1"));
	QVERIFY(nHistory >= 0);
	QList<Record> listHistory = box.records(box.view(nHistory));
	QCOMPARE(listHistory.size(), 2);
	box.queryTabs()->setCurrentIndex(nHistory);
	box.queries()->slotLockCurrent(true);

	QStringList slOpen;
	emit box.m_pWindow->findChild<FileList*>()->fileRequested(
		box.path(QStringLiteral("src/shapes.c")), 0);
	QTRY_COMPARE(box.editors()->count(), 3);
	for (const auto& file : files) {
		EditorPage* pPage = box.editors()->findEditorPage(
			box.path(QLatin1String(file.szFile)));
		QVERIFY2(pPage != nullptr, file.szFile);
		QTRY_VERIFY(pPage->getDocument()->lines() > 5);
		QVERIFY(pPage->setCursorPos(file.nLine, file.nCol));
		uint nLine = 0, nCol = 0;
		QVERIFY(pPage->getCursorPos(nLine, nCol));
		slOpen << QStringLiteral("%1:%2:%3").arg(
			box.path(QLatin1String(file.szFile))).arg(nLine).arg(nCol);
	}
	const QString sCursor = box.cursor();
	QCOMPARE(sCursor, QStringLiteral("src/shapes.c:24:1"));

	// Bookmarks are stored with 0-based lines
	const QStringList slMarks = {box.path("src/main.c") + ":18:0",
		box.path("src/util/log.c") + ":6:0"};
	FileLocationList fllMarks;
	fllMarks << new FileLocation(box.path("src/main.c"), 18, 0)
		<< new FileLocation(box.path("src/util/log.c"), 6, 0);
	box.editors()->setBookmarks(fllMarks);
	qDeleteAll(fllMarks);

	CallTreeDlg* pGraph = box.m_pWindow->findChild<CallTreeManager*>()
		->addDialog();
	pGraph->setRoot(QStringLiteral("run_app"));
	pGraph->show();

	QVERIFY(box.closeProject());
	QCOMPARE(box.editors()->count(), 0);
	const KConfigGroup grp = box.session();
	QStringList slStored = grp.readEntry("OpenFiles", QStringList());
	slStored.sort();
	slOpen.sort();
	QCOMPARE(slStored, slOpen);
	QCOMPARE(grp.readEntry("LastOpenFile", QString()), box.path("src/shapes.c"));
	QStringList slStoredMarks = grp.readEntry("Bookmarks", QStringList());
	slStoredMarks.sort();
	QCOMPARE(slStoredMarks, slMarks);
	QCOMPARE(grp.readEntry("QueryFiles", QStringList()), QStringList{"History_1"});
	const QStringList slGraphs = grp.readEntry("CallTreeFiles", QStringList());
	QCOMPARE(slGraphs.size(), 1);
	QVERIFY(QFile::exists(box.projDir() + '/' + slGraphs.at(0)));

	// A new window, as after a restart
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QCOMPARE(box.editors()->count(), 3);
	QTRY_COMPARE(box.cursor(), sCursor);
	fllMarks.clear();
	box.editors()->getBookmarks(fllMarks);
	QStringList slRestoredMarks;
	for (const FileLocation* pLoc : std::as_const(fllMarks)) {
		slRestoredMarks << QStringLiteral("%1:%2:%3").arg(pLoc->m_sPath)
			.arg(pLoc->m_nLine).arg(pLoc->m_nCol);
	}
	qDeleteAll(fllMarks);
	slRestoredMarks.sort();
	QCOMPARE(slRestoredMarks, slMarks);

	const int nRestored = box.findTab(QStringLiteral("History 1"));
	QVERIFY(nRestored >= 0);
	QVERIFY(qobject_cast<QueryPageBase*>(box.queryTabs()->widget(nRestored))
		->isLocked());
	QList<Record> listRestored = box.records(box.view(nRestored));
	std::sort(listRestored.begin(), listRestored.end());
	std::sort(listHistory.begin(), listHistory.end());
	QCOMPARE(listRestored, listHistory);
	QVERIFY(!QFile::exists(box.projDir() + QStringLiteral("/History_1")));

	int nGraphs = 0;
	for (QWidget* pWidget : QApplication::topLevelWidgets()) {
		auto* pDlg = qobject_cast<CallTreeDlg*>(pWidget);
		if (pDlg != nullptr && pDlg->isVisible()) {
			nGraphs++;
			QCOMPARE(pDlg->getFileName(), slGraphs.at(0));
		}
	}
	QCOMPARE(nGraphs, 1);

	// The other cursors
	for (const auto& file : files) {
		QVERIFY(box.editors()->findEditorPage(
			box.path(QLatin1String(file.szFile))) != nullptr);
		QTRY_COMPARE(box.cursor(), QStringLiteral("%1:%2:%3").arg(
			QLatin1String(file.szFile)).arg(file.nLine).arg(file.nCol));
	}
}

/**
 * A cscope.out file opens as a temporary project: queries work, the project
 * dialogues are refused, and no session is kept (BL-024, BL-166).
 */
void TestParity::temporaryProject()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.closeProject());

	const QString sDb = box.projDir() + QStringLiteral("/cscope.out");
	const QString sProjFile = box.projDir() + QStringLiteral("/cscope.proj");
	const QString sProjBefore = readFile(sProjFile);
	const QStringList slFilesBefore = QDir(box.projDir()).entryList(QDir::Files);
	QVERIFY(box.m_pWindow->openCscopeOut(sDb));
	QVERIFY2(box.m_pWindow->windowTitle().startsWith(sDb),
		qPrintable(box.m_pWindow->windowTitle()));
	QCOMPARE(box.m_pWindow->findChild<FileList*>()->getList()
		->topLevelItemCount(), s_slSources.size());

	QVERIFY(box.query(CscopeFrontend::Definition, QStringLiteral("log_msg")));
	QCOMPARE(box.records(box.currentView()), (QList<Record>{{"log_msg",
		"src/util/log.c", "7", box.sourceLine("src/util/log.c", 7)}}));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));

	QObject context;
	QString sText;
	answerMessageBox(&context, QMessageBox::Ok, &sText);
	box.action("project_add_rem_files")->trigger();
	QCOMPARE(sText.simplified(), QStringLiteral("The Add/Remove Files dialogue "
		"is not available for temporary projects."));
	sText.clear();
	answerMessageBox(&context, QMessageBox::Ok, &sText);
	box.action("project_properties")->trigger();
	QCOMPARE(sText.simplified(), QStringLiteral("The Project Properties "
		"dialogue is not available for temporary projects."));

	// Neither the editor nor the locked page comes back
	box.queries()->slotLockCurrent(true);
	QVERIFY(box.closeProject());
	QCOMPARE(readFile(sProjFile), sProjBefore);
	QCOMPARE(QDir(box.projDir()).entryList(QDir::Files), slFilesBefore);
	QVERIFY(box.m_pWindow->openCscopeOut(sDb));
	QCOMPARE(box.editors()->count(), 0);
	QCOMPARE(box.queryTabs()->count(), 1);
	QCOMPARE(box.queryTabs()->tabText(0), QStringLiteral("Query"));
}

/**
 * A project written by KScope 1.6.2 opens with its session: files, cursors,
 * locked pages and the call graph dialogue (BL-162, BL-164).
 */
void TestParity::projectOf162()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.useSavedProject());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.m_pWindow->windowTitle().startsWith(
		QLatin1String("baseline")));
	QCOMPARE(box.m_pWindow->findChild<FileList*>()->getList()
		->topLevelItemCount(), s_slSources.size());

	QCOMPARE(box.editors()->count(), 2);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:19:16"));
	QVERIFY(box.editors()->findEditorPage(box.path("src/util/log.c"), true)
		!= nullptr);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));

	QCOMPARE(box.queryTabs()->count(), 3);
	for (int i = 0; i < 3; i++) {
		QVERIFY(qobject_cast<QueryPageBase*>(box.queryTabs()->widget(i))
			->isLocked());
	}
	const int nRefs = box.findTab(QStringLiteral("References to log_msg"));
	QVERIFY(nRefs >= 0);
	QList<Record> listSaved = box.records(box.view(nRefs));
	QCOMPARE(listSaved.size(), 8);
	QVERIFY(box.findTab(QStringLiteral("Definition of log_msg")) >= 0);
	QVERIFY(box.findTab(QStringLiteral("History 1")) >= 0);

	// The same query gives the same records as in 1.6.2 (a restored page is
	// sorted by function)
	QVERIFY(box.query(CscopeFrontend::Reference, QStringLiteral("log_msg")));
	QList<Record> listQueried = box.records(box.currentView());
	std::sort(listQueried.begin(), listQueried.end());
	std::sort(listSaved.begin(), listSaved.end());
	QCOMPARE(listQueried, listSaved);

	QList<CallTreeDlg*> listGraphs;
	for (QWidget* pWidget : QApplication::topLevelWidgets()) {
		auto* pDlg = qobject_cast<CallTreeDlg*>(pWidget);
		if (pDlg != nullptr && pDlg->isVisible())
			listGraphs << pDlg;
	}
	QCOMPARE(listGraphs.size(), 1);
	QCOMPARE(listGraphs.at(0)->getFileName(), QStringLiteral("run_app1"));
	QCOMPARE(listGraphs.at(0)->m_pGraphWidget->getNodes().size(), 8);
}

QTEST_MAIN(TestParity)

#include "tst_parity.moc"
