/*
 * tst_calltree: Qt Test for the call tree dialogue:
 * CallTreeDlg with its saved call-tree files, its views and preferences,
 * CallTreeManager, GraphPrefDlg and ProgressDlg.
 *
 * The saved-file example comes from docs/formats.md
 * (tests/fixtures/calltree/main1.json). Layouts come from
 * tests/fixtures/fake-dot.sh; tree queries run
 * tests/fixtures/fake-cscope.sh on an empty result.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/call-graph.md.
 */

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <KLocalizedString>

#include "app/progressdlg.h"
#include "calltree/calltreedlg.h"
#include "calltree/calltreemanager.h"
#include "calltree/graphedge.h"
#include "calltree/graphnode.h"
#include "calltree/graphprefdlg.h"
#include "calltree/graphwidget.h"
#include "calltree/treewidget.h"
#include "frontends/cscopetool.h"
#include "frontends/dottool.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

const QString sSourceDir = QStringLiteral(KSCOPE_SOURCE_DIR);

QString fixture(const QString& sRel)
{
	return sSourceDir + QLatin1Char('/') + sRel;
}

QByteArray readFile(const QString& sPath)
{
	QFile file(sPath);
	if (!file.open(QIODevice::ReadOnly))
		return {};
	return file.readAll();
}

bool writeFile(const QString& sPath, const QByteArray& ba)
{
	QFile file(sPath);
	if (!file.open(QIODevice::WriteOnly))
		return false;
	return file.write(ba) == ba.size();
}

QJsonObject readJson(const QString& sPath)
{
	return QJsonDocument::fromJson(readFile(sPath)).object();
}

/** Writes a call tree file with the given members. */
bool writeCallTree(const QString& sPath, QJsonObject obj)
{
	obj["format"] = "kscope-calltree";
	obj["version"] = 1;
	return writeFile(sPath, QJsonDocument(obj).toJson());
}

QList<CallTreeDlg*> visibleCallTrees()
{
	QList<CallTreeDlg*> list;
	for (QWidget* pWidget : QApplication::topLevelWidgets()) {
		auto* pDlg = qobject_cast<CallTreeDlg*>(pWidget);
		if (pDlg != nullptr && pDlg->isVisible())
			list.append(pDlg);
	}
	return list;
}

} // namespace

class TestCallTree : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void cleanup();
	void storeLoadRoundTrip();
	void loadDocExample();
	void loadOldFiles();
	void loadBadContents_data();
	void loadBadContents();
	void loadBadLevels_data();
	void loadBadLevels();
	void restoredTreeExpands();
	void restoredRootQueried();
	void emptyTreeRestored();
	void viewSwitch();
	void closeDeletesFileAndDialog();
	void managerSaveLoad();
	void managerAppliesPrefs();
	void prefDialog();
	void progressDlg();
	void saveAnyName_data();
	void saveAnyName();
	void saveAnyCall_data();
	void saveAnyCall();
	void saveZoomAndFont_data();
	void saveZoomAndFont();
	void saveMultiCall();
	void loadLargeTree();
	void loadDeepTree();
	void restoredNameKept();
	void foreignNamesRefused();
	void failedStoreKeepsFile();

private:
	void useEmptyLayout();
	void checkDocExample(CallTreeDlg& d);

	QTemporaryDir m_dir;
};

void TestCallTree::initTestCase()
{
	// KScope sets the availability from the checks of the tools; this test runs
	// them without a KScope
	BaseTool::setAvailable(BaseTool::Cscope, true);
	BaseTool::setAvailable(BaseTool::Ctags, true);
	BaseTool::setAvailable(BaseTool::Dot, true);

	QVERIFY(m_dir.isValid());
	KLocalizedString::setApplicationDomain("kscope");
	CscopeTool::init(QDir::tempPath(), 0);
	GraphWidget::setArrowInfo(20, 15);

	// Tree queries find nothing
	const QString sEmpty = m_dir.filePath(QStringLiteral("empty.out"));
	QVERIFY(writeFile(sEmpty, "cscope: 0 lines\n"));
	CscopeTool::setProgramPath(fixture(QStringLiteral(
		"tests/fixtures/fake-cscope.sh")));
	qputenv("KSCOPE_FAKE_CSCOPE_OUT", sEmpty.toLocal8Bit());

	// Layouts name the two functions of the saved examples
	const QString sPlain = m_dir.filePath(QStringLiteral("main-init.plain"));
	QVERIFY(writeFile(sPlain,
		"graph 1 3 2\n"
		"node main 0.5 0.5 0.75 0.3 main filled box black #c0ff80\n"
		"node init 2.5 0.5 0.75 0.3 init filled box black #c0ff80\n"
		"edge main init 4 0.875 0.5 1.3 0.5 1.7 0.5 2.125 0.5 solid black\n"
		"stop\n"));
	DotTool::setProgramPath(fixture(QStringLiteral(
		"tests/fixtures/fake-dot.sh")));
	qputenv("KSCOPE_FAKE_DOT_OUT", sPlain.toLocal8Bit());

	cleanup();
}

void TestCallTree::cleanup()
{
	qputenv("KSCOPE_FAKE_DOT_OUT",
		m_dir.filePath(QStringLiteral("main-init.plain")).toLocal8Bit());
	CallTreeDlg::setDefaultView(0);
	GraphWidget::setDefaultPrefs(GraphPrefs());
	GraphWidget::setOrientation(QStringLiteral("TB"));
	GraphWidget::setMaxNodeDegree(10);
}

void TestCallTree::storeLoadRoundTrip()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());

	CallTreeDlg d1;
	d1.setRoot(QStringLiteral("main"));
	d1.m_pGraphWidget->addCall({ QStringLiteral("main"), QStringLiteral("init"),
		QStringLiteral("/src/main.c"), QStringLiteral("12"),
		QStringLiteral("\tinit();") });
	d1.m_pGraphWidget->zoom(true);
	d1.store(dir.path());

	const QJsonArray arrRoot{QJsonObject{{"level", 0}, {"function", "main"},
		{"queried", false}}};
	QCOMPARE(readJson(dir.filePath(d1.getFileName())), (QJsonObject{
		{"format", "kscope-calltree"}, {"version", 1}, {"view", 0},
		{"called", arrRoot}, {"calling", arrRoot},
		{"graph", d1.m_pGraphWidget->toJson()}}));
	QCOMPARE(d1.m_pGraphWidget->toJson()["zoom"].toDouble(), 2.0);

	CallTreeDlg d2;
	QSignalSpy spy(d2.m_pGraphWidget, &GraphWidget::drawn);
	QVERIFY(d2.load(dir.path(), d1.getFileName()));
	QVERIFY(spy.wait(5000));
	QCOMPARE(d2.getFileName(), d1.getFileName());
	QCOMPARE(d2.m_pGraphWidget->getZoom(), 2.0);

	QStringList slNodes = d2.m_pGraphWidget->getNodes().keys();
	slNodes.sort();
	QCOMPARE(slNodes, (QStringList { "init", "main" }));
	GraphEdge* pEdge = d2.m_pGraphWidget->getNodes().value(QStringLiteral("main"))
		->getOutEdges().value(QStringLiteral("init"));
	QVERIFY(pEdge);
	QCOMPARE(pEdge->getFile(), QStringLiteral("/src/main.c"));
	QCOMPARE(pEdge->getLine(), 12u);
	QCOMPARE(pEdge->getText(), QStringLiteral("\tinit();"));
}

/**
 * The checks shared by the tests that load the formats.md example.
 */
void TestCallTree::checkDocExample(CallTreeDlg& d)
{
	QCOMPARE(d.getFileName(), QStringLiteral("main1"));

	// Called tree: main, with its expanded child init
	QCOMPARE(d.m_pCalledWidget->topLevelItemCount(), 1);
	QTreeWidgetItem* pRoot = d.m_pCalledWidget->topLevelItem(0);
	QCOMPARE(pRoot->text(0), QStringLiteral("main"));
	QCOMPARE(pRoot->childCount(), 1);
	QVERIFY(pRoot->isExpanded());
	QTreeWidgetItem* pChild = pRoot->child(0);
	QCOMPARE(pChild->text(0), QStringLiteral("init"));
	QCOMPARE(pChild->text(1), QStringLiteral("/src/main.c"));
	QCOMPARE(pChild->text(2), QStringLiteral("12"));
	QCOMPARE(pChild->text(3), QStringLiteral("\tinit();"));

	// Calling tree: main alone
	QCOMPARE(d.m_pCallingWidget->topLevelItemCount(), 1);
	QCOMPARE(d.m_pCallingWidget->topLevelItem(0)->text(0), QStringLiteral("main"));
	QCOMPARE(d.m_pCallingWidget->topLevelItem(0)->childCount(), 0);

	// Graph
	QStringList slNodes = d.m_pGraphWidget->getNodes().keys();
	slNodes.sort();
	QCOMPARE(slNodes, (QStringList { "init", "main" }));
	GraphEdge* pEdge = d.m_pGraphWidget->getNodes().value(QStringLiteral("main"))
		->getOutEdges().value(QStringLiteral("init"));
	QVERIFY(pEdge);
	QCOMPARE(pEdge->getLine(), 12u);
}

void TestCallTree::loadDocExample()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QVERIFY(QFile::copy(fixture(QStringLiteral("tests/fixtures/calltree/main1.json")),
		dir.filePath(QStringLiteral("main1"))));

	CallTreeDlg d;
	QSignalSpy spy(d.m_pGraphWidget, &GraphWidget::drawn);
	QVERIFY(d.load(dir.path(), QStringLiteral("main1")));
	checkDocExample(d);
	QVERIFY(spy.wait(5000));
	QVERIFY(d.m_pGraphWidget->getNodes().value(QStringLiteral("init"))->isVisible());

	// Storing it again changes nothing
	const QJsonObject objSaved = readJson(dir.filePath("main1"));
	QVERIFY(d.store(dir.path()));
	QCOMPARE(readJson(dir.filePath("main1")), objSaved);
}

/**
 * Files of KScope 1.6.2 and damaged files are refused and stay. The next file
 * can be loaded.
 */
void TestCallTree::loadOldFiles()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QByteArray baOld = readFile(fixture(QStringLiteral(
		"tests/fixtures/saved-1.6/run_app1")));
	const QByteArray baGood = readFile(fixture(QStringLiteral(
		"tests/fixtures/calltree/main1.json")));
	QVERIFY(baOld.startsWith("VERSION=5\n"));

	for (const QByteArray& ba : {baOld, baGood.left(baGood.size() / 2)}) {
		QVERIFY(writeFile(dir.filePath("old1"), ba));
		CallTreeDlg d;
		QTest::ignoreMessage(QtWarningMsg,
			QRegularExpression("not a JSON object"));
		QVERIFY(!d.load(dir.path(), QStringLiteral("old1")));
		QVERIFY(d.getFileName().isEmpty());
		QCOMPARE(readFile(dir.filePath("old1")), ba);
	}

	QVERIFY(writeFile(dir.filePath("main1"), baGood));
	CallTreeDlg d;
	QSignalSpy spy(d.m_pGraphWidget, &GraphWidget::drawn);
	QVERIFY(d.load(dir.path(), QStringLiteral("main1")));
	checkDocExample(d);
	QVERIFY(spy.wait(5000));
}

void TestCallTree::loadBadContents_data()
{
	QTest::addColumn<QJsonObject>("obj");

	QTest::newRow("called") << QJsonObject{{"called", "main"}};
	QTest::newRow("calling") << QJsonObject{{"calling", QJsonObject()}};
	QTest::newRow("graph") << QJsonObject{{"graph", QJsonArray()}};
}

/**
 * A tree or graph of another JSON type is refused.
 */
void TestCallTree::loadBadContents()
{
	QFETCH(QJsonObject, obj);
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	QVERIFY(writeCallTree(dir.filePath("bad1"), obj));
	CallTreeDlg d;
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("load: bad contents"));
	QVERIFY(!d.load(dir.path(), "bad1"));
	QVERIFY(d.getFileName().isEmpty());
}

void TestCallTree::loadBadLevels_data()
{
	const auto item = [](const QJsonValue& valLevel) {
		return QJsonObject{{"level", valLevel}, {"function", "f"}};
	};
	QTest::addColumn<QJsonArray>("arr");

	QTest::newRow("starts at 1") << QJsonArray{item(1)};
	QTest::newRow("two roots") << QJsonArray{item(0), item(0)};
	QTest::newRow("second root at the end")
		<< QJsonArray{item(0), item(1), item(0)};
	QTest::newRow("level left out") << QJsonArray{item(0), item(2)};
	QTest::newRow("negative") << QJsonArray{item(0), item(-1)};
	QTest::newRow("fraction") << QJsonArray{item(0), item(0.5)};
	QTest::newRow("text") << QJsonArray{item(0), item("1")};
	QTest::newRow("no level") << QJsonArray{QJsonObject{{"function", "f"}}};
	QTest::newRow("no object") << QJsonArray{item(0), 1};
}

/**
 * A tree with a wrong order of levels is refused.
 */
void TestCallTree::loadBadLevels()
{
	QFETCH(QJsonArray, arr);
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	for (const char* szTree : {"called", "calling"}) {
		QVERIFY(writeCallTree(dir.filePath("bad1"), QJsonObject{{szTree, arr}}));
		CallTreeDlg d;
		QTest::ignoreMessage(QtWarningMsg, QRegularExpression("load: bad item"));
		QTest::ignoreMessage(QtWarningMsg,
			QRegularExpression("load: bad contents"));
		QVERIFY(!d.load(dir.path(), "bad1"));
		QCOMPARE(d.m_pCalledWidget->topLevelItemCount(), 0);
		QCOMPARE(d.m_pCallingWidget->topLevelItemCount(), 0);
	}
}

/**
 * Restored items can be expanded if they were not queried before. Those that
 * were queried are not queried again, and loading starts no query.
 */
void TestCallTree::restoredTreeExpands()
{
	const auto item = [](int nLevel, const char* szFunc, bool bQueried) {
		return QJsonObject{{"level", nLevel}, {"function", szFunc},
			{"queried", bQueried}};
	};
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	useEmptyLayout();
	const QString sLog = dir.filePath("queries.log");
	const auto queryCount = [&sLog]() { return readFile(sLog).count('\n'); };
	qputenv("KSCOPE_FAKE_CSCOPE_LOG", sLog.toLocal8Bit());
	const auto restore = qScopeGuard([]() {
		qunsetenv("KSCOPE_FAKE_CSCOPE_LOG");
	});

	QVERIFY(writeCallTree(dir.filePath("main1"), QJsonObject{{"called",
		QJsonArray{item(0, "main", true), item(1, "a", false),
			item(1, "b", true), item(1, "c", true), item(2, "d", false)}}}));
	CallTreeDlg dlg;
	QVERIFY(dlg.load(dir.path(), "main1"));
	TreeWidget* pTree = dlg.m_pCalledWidget;
	QTreeWidgetItem* pRoot = pTree->topLevelItem(0);
	QCOMPARE(pRoot->childCount(), 3);
	QTreeWidgetItem* pA = pRoot->child(0);
	QTreeWidgetItem* pB = pRoot->child(1);
	QTreeWidgetItem* pC = pRoot->child(2);
	QCOMPARE(pC->text(0), QString("c"));
	QCOMPARE(pC->childCount(), 1);

	QVERIFY(pRoot->isExpanded());
	QVERIFY(pC->isExpanded());
	QCOMPARE(pA->childIndicatorPolicy(), QTreeWidgetItem::ShowIndicator);
	QCOMPARE(pB->childIndicatorPolicy(), QTreeWidgetItem::DontShowIndicator);
	QCOMPARE(pC->child(0)->childIndicatorPolicy(),
		QTreeWidgetItem::ShowIndicator);
	QTest::qWait(100);
	QCOMPARE(queryCount(), 0);

	// Known results
	pB->setExpanded(true);
	pC->setExpanded(false);
	pC->setExpanded(true);
	QTest::qWait(100);
	QCOMPARE(queryCount(), 0);

	// The fake cscope finds nothing
	pA->setExpanded(true);
	QTRY_COMPARE(pA->childIndicatorPolicy(), QTreeWidgetItem::DontShowIndicator);
	QCOMPARE(queryCount(), 1);

	// The result of the query is stored
	QVERIFY(dlg.store(dir.path()));
	const QJsonArray arr = readJson(dir.filePath("main1"))["called"].toArray();
	QCOMPARE(arr, (QJsonArray{item(0, "main", true), item(1, "a", true),
		item(1, "b", true), item(1, "c", true), item(2, "d", false)}));
}

/**
 * The trees of a window that was stored in the graph view are queried when they
 * are shown for the first time.
 */
void TestCallTree::restoredRootQueried()
{
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	const QString sLog = dir.filePath("queries.log");
	const auto queryCount = [&sLog]() { return readFile(sLog).count('\n'); };
	CallTreeDlg d1;
	d1.setRoot("main");
	QVERIFY(d1.store(dir.path()));

	qputenv("KSCOPE_FAKE_CSCOPE_LOG", sLog.toLocal8Bit());
	const auto restore = qScopeGuard([]() {
		qunsetenv("KSCOPE_FAKE_CSCOPE_LOG");
	});
	CallTreeDlg d2;
	QVERIFY(d2.load(dir.path(), d1.getFileName()));
	d2.show();
	QVERIFY(QTest::qWaitForWindowExposed(&d2));
	QCOMPARE(queryCount(), 0);

	const auto isQueried = [](TreeWidget* pTree) {
		return pTree->topLevelItem(0)->childIndicatorPolicy() ==
			QTreeWidgetItem::DontShowIndicator;
	};
	d2.m_pCalledButton->click();
	QTRY_VERIFY(isQueried(d2.m_pCalledWidget));
	QCOMPARE(queryCount(), 1);
	d2.m_pCallingButton->click();
	QTRY_VERIFY(isQueried(d2.m_pCallingWidget));
	QCOMPARE(queryCount(), 2);

	d2.m_pGraphButton->click();
	d2.m_pCalledButton->click();
	d2.m_pCallingButton->click();
	QTest::qWait(100);
	QCOMPARE(queryCount(), 2);
}

/**
 * A tree whose root was removed comes back empty, beside its graph.
 */
void TestCallTree::emptyTreeRestored()
{
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	CallTreeDlg d1;
	d1.setRoot("main");
	delete d1.m_pCalledWidget->topLevelItem(0);
	QVERIFY(d1.store(dir.path()));
	QCOMPARE(readJson(dir.filePath(d1.getFileName()))["called"],
		QJsonValue(QJsonArray()));

	CallTreeDlg d2;
	QVERIFY(d2.load(dir.path(), d1.getFileName()));
	QCOMPARE(d2.m_pCalledWidget->topLevelItemCount(), 0);
	QCOMPARE(d2.m_pCallingWidget->topLevelItemCount(), 1);
	QVERIFY(d2.m_pGraphWidget->getNodes().contains("main"));
}

void TestCallTree::viewSwitch()
{
	CallTreeDlg::setDefaultView(2);
	CallTreeDlg d;
	d.setRoot(QStringLiteral("main"));
	d.show();
	QVERIFY(QTest::qWaitForWindowExposed(&d));

	QCOMPARE(d.windowTitle(), QStringLiteral("Calling Functions Tree"));
	QVERIFY(!d.m_pGraphGroup->isEnabled());
	QCOMPARE(d.m_pStack->currentIndex(), 2);
	QVERIFY(d.m_pCallingButton->isChecked());

	QSignalSpy spy(&d, &CallTreeDlg::defaultViewChanged);
	d.m_pGraphButton->click();
	QCOMPARE(d.windowTitle(), QStringLiteral("Call Graph"));
	QVERIFY(d.m_pGraphGroup->isEnabled());
	QCOMPARE(d.m_pStack->currentIndex(), 0);
	QCOMPARE(d.m_pHelpLabel->text(), QStringLiteral("Right-click a function node "
		"or an arrow head for more options."));
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toInt(), 0);
	QCOMPARE(CallTreeDlg::defaultView(), 0);

	d.m_pCalledButton->click();
	QCOMPARE(d.windowTitle(), QStringLiteral("Called Functions Tree"));
	QCOMPARE(d.m_pStack->currentIndex(), 1);
	QCOMPARE(d.m_pHelpLabel->text(),
		QStringLiteral("Right-click a tree item for more options."));
	QCOMPARE(CallTreeDlg::defaultView(), 1);

	// An invalid default is ignored
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("view"));
	CallTreeDlg::setDefaultView(7);
	QCOMPARE(CallTreeDlg::defaultView(), 1);
}

void TestCallTree::closeDeletesFileAndDialog()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());

	CallTreeManager mgr(nullptr);
	QPointer<CallTreeDlg> p = mgr.addDialog();
	p->setRoot(QStringLiteral("main"));
	p->show();
	QVERIFY(QTest::qWaitForWindowExposed(p.data()));

	QStringList sl;
	mgr.saveOpenDialogs(dir.path(), sl);
	QCOMPARE(sl, QStringList { p->getFileName() });
	const QString sPath = dir.filePath(sl.first());
	QVERIFY(QFile::exists(sPath));

	p->close();
	QVERIFY(!QFile::exists(sPath));
	QTRY_VERIFY(p.isNull());

	QStringList sl2;
	mgr.saveOpenDialogs(dir.path(), sl2);
	QVERIFY(sl2.isEmpty());
}

void TestCallTree::managerSaveLoad()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());

	CallTreeManager mgr(nullptr);
	QStringList sl;
	{
		CallTreeDlg* pDlg1 = mgr.addDialog();
		pDlg1->setRoot(QStringLiteral("main"));
		CallTreeDlg* pDlg2 = mgr.addDialog();
		pDlg2->setRoot(QStringLiteral("init"));
		mgr.saveOpenDialogs(dir.path(), sl);
		mgr.closeAll();
	}
	QCOMPARE(sl.size(), 2);
	QVERIFY(visibleCallTrees().isEmpty());

	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("cannot open.*missing1"));
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("dropped call tree.*missing1"));
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("not a JSON object"));
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("dropped call tree.*old1"));

	// Only files that exist are reported
	const QByteArray baOld("VERSION=5\nView=0\n");
	QVERIFY(writeFile(dir.filePath("old1"), baOld));
	QCOMPARE(mgr.loadOpenDialogs(dir.path(),
		sl + QStringList { "missing1", "old1" }), QStringList { "old1" });

	const QList<CallTreeDlg*> list = visibleCallTrees();
	QCOMPARE(list.size(), 2);
	QStringList slNames;
	for (CallTreeDlg* pDlg : list)
		slNames += pDlg->getFileName();
	slNames.sort();
	QStringList slExpected = sl;
	slExpected.sort();
	QCOMPARE(slNames, slExpected);

	// The unreadable file stays, but is not listed again
	QStringList slStored;
	mgr.saveOpenDialogs(dir.path(), slStored);
	slStored.sort();
	QCOMPARE(slStored, slExpected);
	QCOMPARE(readFile(dir.filePath("old1")), baOld);

	mgr.closeAll();
	QVERIFY(visibleCallTrees().isEmpty());
}

/**
 * New colours reach the graphs of all open dialogues.
 */
void TestCallTree::managerAppliesPrefs()
{
	CallTreeManager mgr(nullptr);
	const QList<CallTreeDlg*> list = { mgr.addDialog(), mgr.addDialog() };
	GraphPrefs prefs;
	prefs.clrBack = QColor(0x10, 0x20, 0x30);
	prefs.clrNode = QColor(0x40, 0x50, 0x60);

	for (CallTreeDlg* pDlg : list)
		pDlg->m_pGraphWidget->addNode(QStringLiteral("main"));
	GraphWidget::setDefaultPrefs(prefs);
	mgr.applyPrefs();

	for (const CallTreeDlg* pDlg : list) {
		const GraphWidget* pGraph = pDlg->m_pGraphWidget;
		QCOMPARE(pGraph->backgroundBrush().color(), prefs.clrBack);
		QCOMPARE(pGraph->getNodes().value(QStringLiteral("main"))->brush()
			.color(), prefs.clrNode);
	}
}

void TestCallTree::prefDialog()
{
	{
		GraphPrefDlg dlg(5);
		QCOMPARE(dlg.m_pMaxDegSpin->value(), 5);
		QCOMPARE(dlg.getMaxNodeDegree(), 5);

		QSignalSpy spy(&dlg, &GraphPrefDlg::preferencesRequested);
		dlg.m_pColorButton->click();
		dlg.m_pFontButton->click();
		QCOMPARE(spy.count(), 2);
		QCOMPARE(spy.at(0).at(0).value<GraphPrefDlg::Page>(), GraphPrefDlg::Colors);
		QCOMPARE(spy.at(1).at(0).value<GraphPrefDlg::Page>(), GraphPrefDlg::Fonts);
	}

	// Through the call tree dialogue: the new degree is applied and reported
	CallTreeDlg d;
	bool bSeen = false;
	QTimer::singleShot(0, this, [&bSeen]() {
		auto* pDlg = qobject_cast<GraphPrefDlg*>(QApplication::activeModalWidget());
		if (pDlg == nullptr)
			return;
		bSeen = true;
		QCOMPARE(pDlg->m_pMaxDegSpin->value(), 10);
		pDlg->m_pMaxDegSpin->setValue(3);
		pDlg->accept();
	});
	QSignalSpy spy(&d, &CallTreeDlg::maxNodeDegreeChanged);
	d.m_pPrefButton->click();
	QVERIFY(bSeen);
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toInt(), 3);
	QCOMPARE(GraphWidget::maxNodeDegree(), 3);
}

void TestCallTree::progressDlg()
{
	ProgressDlg p(QStringLiteral("KScope"), QStringLiteral("text"));
	p.setValue(0);
	QCOMPARE(p.maximum(), 0);
	p.setValue(40);
	QCOMPARE(p.maximum(), 100);
	QCOMPARE(p.value(), 40);
	p.setIdle();
	QCOMPARE(p.maximum(), 0);

	QVERIFY(p.findChildren<QPushButton*>().isEmpty());
	QCOMPARE(p.labelText(), QStringLiteral("text"));
	QCOMPARE(p.windowTitle(), QStringLiteral("KScope"));
}

/**
 * Makes the fake dot report a graph without nodes, for tests whose functions
 * are not main and init.
 */
void TestCallTree::useEmptyLayout()
{
	const QString sPlain = m_dir.filePath(QStringLiteral("empty.plain"));

	QVERIFY(writeFile(sPlain, "graph 1 1 1\nstop\n"));
	qputenv("KSCOPE_FAKE_DOT_OUT", sPlain.toLocal8Bit());
}

/**
 * Names of functions, also those that are not C identifiers.
 */
void TestCallTree::saveAnyName_data()
{
	QTest::addColumn<QString>("sFunc");

	QTest::newRow("C name") << "main";
	QTest::newRow("global") << "<global>";
	QTest::newRow("method") << "Foo::bar";
	QTest::newRow("destructor") << "Foo::~Foo";
	QTest::newRow("operator") << "operator new";
	QTest::newRow("two spaces") << "a  b";
	QTest::newRow("node") << "node";
	QTest::newRow("Graph") << "Graph";
	QTest::newRow("calltree") << "calltree";
	QTest::newRow("slash") << "a/b";
	QTest::newRow("quote") << "a\"b";
	QTest::newRow("backslash") << "c\\";
	QTest::newRow("not ASCII") << QStringLiteral("\u00e9t\u00e9");
	QTest::newRow("300 characters") << QString(300, 'x');
}

/**
 * The trees and the graph come back for any function name.
 */
void TestCallTree::saveAnyName()
{
	QFETCH(QString, sFunc);
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	useEmptyLayout();
	CallTreeDlg d1;
	d1.setRoot(sFunc);
	d1.m_pGraphWidget->addCall({sFunc, "init", "/src/main.c", "12", "init();"});
	d1.m_pGraphWidget->addCall({"init", sFunc, "/src/init.c", "7", "again();"});
	d1.m_pCalledWidget->addRecord("init", "/src/main.c", "12", "init();",
		d1.m_pCalledWidget->topLevelItem(0));
	d1.m_pCalledWidget->addRecord(sFunc, "/src/init.c", "7", "again();",
		d1.m_pCalledWidget->topLevelItem(0)->child(0));
	d1.store(dir.path());

	CallTreeDlg d2;
	QVERIFY(d2.load(dir.path(), d1.getFileName()));
	QStringList slNodes = d2.m_pGraphWidget->getNodes().keys();
	slNodes.sort();
	QStringList slExpected = {sFunc, "init"};
	slExpected.sort();
	QCOMPARE(slNodes, slExpected);
	const GraphEdge* pEdge = d2.m_pGraphWidget->getNodes().value("init")
		->getOutEdges().value(sFunc);
	QVERIFY(pEdge != nullptr);
	QCOMPARE(pEdge->getFile(), QString("/src/init.c"));
	QCOMPARE(pEdge->getLine(), 7u);
	QVERIFY(d2.m_pGraphWidget->getNodes().value(sFunc)->getOutEdges()
		.contains("init"));

	const QTreeWidgetItem* pRoot = d2.m_pCalledWidget->topLevelItem(0);
	QCOMPARE(pRoot->text(0), sFunc);
	QCOMPARE(pRoot->childCount(), 1);
	QCOMPARE(pRoot->child(0)->childCount(), 1);
	QCOMPARE(pRoot->child(0)->child(0)->text(0), sFunc);
	QCOMPARE(d2.m_pCallingWidget->topLevelItem(0)->text(0), sFunc);
}

/**
 * Paths and source lines of calls.
 */
void TestCallTree::saveAnyCall_data()
{
	QTest::addColumn<QString>("sFile");
	QTest::addColumn<QString>("sText");

	QTest::newRow("plain") << "/src/main.c" << "\tinit(\"a\");";
	QTest::newRow("quote in path") << "/src/a\"b.c" << "init();";
	QTest::newRow("backslash in path") << "/src/a\\b\\" << "init();";
	QTest::newRow("path not ASCII") << QStringLiteral("/src/\u00e9.c") << "init();";
	QTest::newRow("Latin text") << "/src/main.c"
		<< QStringLiteral("init(\"\u00e9\u00df\");");
	QTest::newRow("Cyrillic text") << "/src/main.c"
		<< QStringLiteral("init(\"\u0434\u0430\");");
	QTest::newRow("no text") << "/src/main.c" << "";
}

/**
 * The path and the source line of a call come back in the tree and the graph.
 */
void TestCallTree::saveAnyCall()
{
	QFETCH(QString, sFile);
	QFETCH(QString, sText);
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	CallTreeDlg d1;
	d1.setRoot("main");
	d1.m_pGraphWidget->addCall({"main", "init", sFile, "12", sText});
	d1.m_pCalledWidget->addRecord("init", sFile, "12", sText,
		d1.m_pCalledWidget->topLevelItem(0));
	d1.store(dir.path());

	CallTreeDlg d2;
	QVERIFY(d2.load(dir.path(), d1.getFileName()));
	const GraphEdge* pEdge = d2.m_pGraphWidget->getNodes().value("main")
		->getOutEdges().value("init");
	QVERIFY(pEdge != nullptr);
	QCOMPARE(pEdge->getFile(), sFile);
	QCOMPARE(pEdge->getLine(), 12u);
	QCOMPARE(pEdge->getText(), sText);
	const QTreeWidgetItem* pItem = d2.m_pCalledWidget->topLevelItem(0)->child(0);
	QCOMPARE(pItem->text(1), sFile);
	QCOMPARE(pItem->text(2), QString("12"));
	QCOMPARE(pItem->text(3), sText);
}

/**
 * Numbers of zoom steps (negative to zoom out) and sizes of the font.
 */
void TestCallTree::saveZoomAndFont_data()
{
	QTest::addColumn<int>("nSteps");
	QTest::addColumn<int>("nPixels");

	QTest::newRow("out once") << -1 << 0;
	QTest::newRow("out 15 times") << -15 << 0;
	QTest::newRow("in 21 times") << 21 << 0;
	QTest::newRow("font in pixels") << 0 << 14;
}

/**
 * The zoom comes back exactly, and a font with a size in pixels does no harm.
 */
void TestCallTree::saveZoomAndFont()
{
	QFETCH(int, nSteps);
	QFETCH(int, nPixels);
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	if (nPixels > 0) {
		GraphPrefs prefs;
		prefs.font.setPixelSize(nPixels);
		GraphWidget::setDefaultPrefs(prefs);
	}

	CallTreeDlg d1;
	d1.setRoot("main");
	for (int i = 0; i < qAbs(nSteps); i++)
		d1.m_pGraphWidget->zoom(nSteps > 0);
	d1.store(dir.path());

	CallTreeDlg d2;
	QVERIFY(d2.load(dir.path(), d1.getFileName()));
	QCOMPARE(d2.m_pGraphWidget->getZoom(), d1.m_pGraphWidget->getZoom());
}

/**
 * Multi-call nodes come back as such, and new ones get other names.
 */
void TestCallTree::saveMultiCall()
{
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	useEmptyLayout();
	CallTreeDlg d1;
	d1.setRoot("main");
	d1.m_pGraphWidget->addMultiCall("main", true);
	d1.m_pGraphWidget->addMultiCall("main", false);
	d1.store(dir.path());

	CallTreeDlg d2;
	QVERIFY(d2.load(dir.path(), d1.getFileName()));
	const auto& dictNodes = d2.m_pGraphWidget->getNodes();
	const auto countMulti = [&dictNodes]() {
		return std::count_if(dictNodes.begin(), dictNodes.end(),
			[](const GraphNode* pNode) { return pNode->isMultiCall(); });
	};
	QCOMPARE(dictNodes.size(), 3);
	QCOMPARE(countMulti(), 2);
	QVERIFY(!dictNodes.value("main")->isMultiCall());

	d2.m_pGraphWidget->addMultiCall("main", true);
	QCOMPARE(dictNodes.size(), 4);
	QCOMPARE(countMulti(), 3);
	QCOMPARE(dictNodes.value("main")->getOutEdges().size(), 2);
}

/**
 * A tree with many calls.
 */
void TestCallTree::loadLargeTree()
{
	const int nCalls = 12000;
	QTemporaryDir dir;
	QJsonArray arr{QJsonObject{{"level", 0}, {"function", "main"}}};

	QVERIFY(dir.isValid());
	for (int i = 0; i < nCalls; i++) {
		arr.append(QJsonObject{{"level", 1}, {"function", "init"},
			{"file", "/src/main.c"}, {"line", i + 1}, {"text", ":"}});
	}
	QVERIFY(writeCallTree(dir.filePath("main1"), QJsonObject{{"called", arr}}));

	CallTreeDlg d;
	QVERIFY(d.load(dir.path(), "main1"));
	QCOMPARE(d.m_pCalledWidget->topLevelItem(0)->childCount(), nCalls);
}

/**
 * A chain of calls that is much deeper than any a user opens.
 */
void TestCallTree::loadDeepTree()
{
	const int nLevels = 2000;
	QTemporaryDir dir;
	QJsonArray arr;

	QVERIFY(dir.isValid());
	for (int i = 0; i < nLevels; i++) {
		arr.append(QJsonObject{{"level", i}, {"function", "f"},
			{"queried", true}});
	}
	QVERIFY(writeCallTree(dir.filePath("main1"), QJsonObject{{"called", arr}}));

	CallTreeDlg d;
	QVERIFY(d.load(dir.path(), "main1"));
	QVERIFY(d.store(dir.path()));
	QCOMPARE(readJson(dir.filePath("main1"))["called"].toArray(), arr);
}

/**
 * A window for the function of a restored one gets another file, and the
 * restored one keeps its own.
 */
void TestCallTree::restoredNameKept()
{
	QTemporaryDir dir;
	CallTreeManager mgr(nullptr);
	QStringList slFiles;

	QVERIFY(dir.isValid());
	QVERIFY(QFile::copy(fixture(QStringLiteral("tests/fixtures/calltree/main1.json")),
		dir.filePath("main1")));
	// Listed twice: one window
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("listed twice"));
	mgr.loadOpenDialogs(dir.path(), {"main1", "main1"});
	QCOMPARE(visibleCallTrees().size(), 1);
	mgr.addDialog()->setRoot("main");
	mgr.addDialog()->setRoot("main");
	mgr.saveOpenDialogs(dir.path(), slFiles);
	QCOMPARE(slFiles, (QStringList{"main1", "main2", "main3"}));
	mgr.closeAll();

	mgr.loadOpenDialogs(dir.path(), slFiles);
	const QList<CallTreeDlg*> list = visibleCallTrees();
	QCOMPARE(list.size(), 3);
	int nChildren = 0;
	for (const CallTreeDlg* pDlg : list)
		nChildren += pDlg->m_pCalledWidget->topLevelItem(0)->childCount();
	QCOMPARE(nChildren, 1);
}

/**
 * Names that lead out of the project directory are refused.
 */
void TestCallTree::foreignNamesRefused()
{
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	QVERIFY(QDir(dir.path()).mkdir("project"));
	QVERIFY(QFile::copy(fixture(QStringLiteral("tests/fixtures/calltree/main1.json")),
		dir.filePath("main1")));
	CallTreeDlg d;
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("file name refused"));
	QVERIFY(!d.load(dir.filePath("project"), "../main1"));
}

/**
 * If a window cannot be stored, a restored one keeps its file and its place in
 * the session. A new one is not listed.
 */
void TestCallTree::failedStoreKeepsFile()
{
	const QString sFixture = fixture(
		QStringLiteral("tests/fixtures/calltree/main1.json"));
	QTemporaryDir dir;
	CallTreeManager mgr(nullptr);
	QStringList slFiles;

	QVERIFY(dir.isValid());
	QVERIFY(writeFile(dir.filePath("main1"), readFile(sFixture)));
	mgr.loadOpenDialogs(dir.path(), {"main1"});
	mgr.addDialog()->setRoot("init");

	const QFile::Permissions perms = QFile::permissions(dir.path());
	QVERIFY(QFile::setPermissions(dir.path(),
		QFile::ReadOwner | QFile::ExeOwner));
	if (QFileInfo(dir.path()).isWritable()) {
		QVERIFY(QFile::setPermissions(dir.path(), perms));
		QSKIP("the user can write everywhere");
	}

	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("cannot open.*main1"));
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("cannot open.*init1"));
	mgr.saveOpenDialogs(dir.path(), slFiles);
	QVERIFY(QFile::setPermissions(dir.path(), perms));
	QCOMPARE(slFiles, QStringList{"main1"});
	QCOMPARE(readFile(dir.filePath("main1")), readFile(sFixture));
}

QTEST_MAIN(TestCallTree)
#include "tst_calltree.moc"
