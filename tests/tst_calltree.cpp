/*
 * tst_calltree: Qt Test for the call tree dialogue:
 * CallTreeDlg with its saved call-tree files (the generated flex/bison
 * parser), its views and preferences, CallTreeManager, GraphPrefDlg and
 * ProgressDlg.
 *
 * The saved-file example comes from docs/formats.md
 * (tests/fixtures/calltree/main1). Layouts come from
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
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <KLocalizedString>

#include "calltreedlg.h"
#include "calltreemanager.h"
#include "cscopefrontend.h"
#include "dotfrontend.h"
#include "graphedge.h"
#include "graphnode.h"
#include "graphprefdlg.h"
#include "graphwidget.h"
#include "progressdlg.h"
#include "treewidget.h"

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
	void load162File();
	void loadBadVersion();
	void loadAfterParseError();
	void viewSwitch();
	void closeDeletesFileAndDialog();
	void managerSaveLoad();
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
	void loadUnquotedNames();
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
	QVERIFY(m_dir.isValid());
	KLocalizedString::setApplicationDomain("kscope");
	CscopeFrontend::init(QDir::tempPath(), 0);
	GraphWidget::setArrowInfo(20, 15);

	// Tree queries find nothing
	const QString sEmpty = m_dir.filePath(QStringLiteral("empty.out"));
	QVERIFY(writeFile(sEmpty, "cscope: 0 lines\n"));
	CscopeFrontend::setProgramPath(fixture(QStringLiteral(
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
	DotFrontend::setProgramPath(fixture(QStringLiteral(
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

	const QByteArray ba = readFile(dir.filePath(d1.getFileName()));
	QVERIFY2(ba.startsWith("VERSION=5\nView=0\n"), ba.constData());
	const qsizetype nCalled = ba.indexOf("calltree {");
	const qsizetype nCalling = ba.indexOf("callingtree {");
	const qsizetype nGraph = ba.indexOf("digraph G {");
	QVERIFY(nCalled > 0);
	QVERIFY(nCalling > nCalled);
	QVERIFY(nGraph > nCalling);
	QVERIFY(ba.contains("kscope_zoom=2"));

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
	QVERIFY(QFile::copy(fixture(QStringLiteral("tests/fixtures/calltree/main1")),
		dir.filePath(QStringLiteral("main1"))));

	CallTreeDlg d;
	QSignalSpy spy(d.m_pGraphWidget, &GraphWidget::drawn);
	QVERIFY(d.load(dir.path(), QStringLiteral("main1")));
	checkDocExample(d);
	QVERIFY(spy.wait(5000));
	QVERIFY(d.m_pGraphWidget->getNodes().value(QStringLiteral("init"))->isVisible());
}

/**
 * A file written by KScope 1.6.2: loading
 * and storing it keeps every call of the trees and the graph.
 */
void TestCallTree::load162File()
{
	const QString sName = QStringLiteral("run_app1");
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QByteArray baSaved = readFile(fixture(QStringLiteral(
		"tests/fixtures/saved-1.6/run_app1")));
	QVERIFY(baSaved.startsWith("VERSION=5\n"));
	QVERIFY(writeFile(dir.filePath(sName), baSaved));

	CallTreeDlg d;
	QVERIFY(d.load(dir.path(), sName));
	QCOMPARE(d.m_pCalledWidget->topLevelItem(0)->childCount(), 9);
	QCOMPARE(d.m_pCallingWidget->topLevelItem(0)->childCount(), 1);
	QCOMPARE(d.m_pGraphWidget->getNodes().size(), 8);
	GraphNode* pRoot = d.m_pGraphWidget->getNodes().value(
		QStringLiteral("run_app"));
	QVERIFY(pRoot != nullptr);
	QCOMPARE(pRoot->getOutEdges().size(), 7);
	GraphEdge* pEdge = pRoot->getOutEdges().value(QStringLiteral("str_reverse"));
	QVERIFY(pEdge != nullptr);
	QCOMPARE(pEdge->getFile(), QStringLiteral("$SAMPLE/src/main.c"));
	QCOMPARE(pEdge->getLine(), 27u);
	QCOMPARE(pEdge->getText(), QStringLiteral("str_reverse(name);"));

	// Loaded calls are sorted by function; calls of the same
	// function keep their order
	QList<QTreeWidgetItem*> listItems = d.m_pCalledWidget->findItems(
		QStringLiteral("process_items"), Qt::MatchExactly | Qt::MatchRecursive);
	QCOMPARE(listItems.size(), 1);
	QVERIFY(listItems.at(0)->isExpanded());
	QStringList slCalls;
	for (int i = 0; i < listItems.at(0)->childCount(); i++) {
		slCalls << listItems.at(0)->child(i)->text(0) + ':' +
			listItems.at(0)->child(i)->text(2);
	}
	QCOMPARE(slCalls, (QStringList{"compute_area:13", "log_msg:11",
		"log_msg:14", "log_msg:15"}));

	// Storing loses nothing. The font of the "node [...]" line is a preference.
	d.store(dir.path());
	auto sortedLines = [](const QByteArray& ba) {
		QList<QByteArray> list = ba.split('\n');
		list.removeIf([](const QByteArray& baLine) {
			return baLine.startsWith("\tnode [");
		});
		std::sort(list.begin(), list.end());
		return list;
	};
	QCOMPARE(sortedLines(readFile(dir.filePath(sName))), sortedLines(baSaved));
}

void TestCallTree::loadBadVersion()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QVERIFY(writeFile(dir.filePath(QStringLiteral("old1")),
		"VERSION=4\nView=0\ncalltree {\nmain\n{\n}\n}\n"));

	CallTreeDlg d;
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("version"));
	QVERIFY(!d.load(dir.path(), QStringLiteral("old1")));
	QVERIFY(d.getFileName().isEmpty());
}

void TestCallTree::loadAfterParseError()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());

	// A file cut off inside the called tree
	QVERIFY(writeFile(dir.filePath(QStringLiteral("cut1")),
		"VERSION=5\nView=0\ncalltree {\nmain\n{\ninit [ kscope_file=\""));
	{
		CallTreeDlg d;
		QTest::ignoreMessage(QtWarningMsg, QRegularExpression("saved call tree"));
		QTest::ignoreMessage(QtWarningMsg, QRegularExpression("cannot parse"));
		QVERIFY(!d.load(dir.path(), QStringLiteral("cut1")));
	}

	// The parser starts afresh on the next file
	QVERIFY(QFile::copy(fixture(QStringLiteral("tests/fixtures/calltree/main1")),
		dir.filePath(QStringLiteral("main1"))));
	CallTreeDlg d;
	QSignalSpy spy(d.m_pGraphWidget, &GraphWidget::drawn);
	QVERIFY(d.load(dir.path(), QStringLiteral("main1")));
	checkDocExample(d);
	QVERIFY(spy.wait(5000));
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
	mgr.loadOpenDialogs(dir.path(), sl + QStringList { "missing1" });

	const QList<CallTreeDlg*> list = visibleCallTrees();
	QCOMPARE(list.size(), 2);
	QStringList slNames;
	for (CallTreeDlg* pDlg : list)
		slNames += pDlg->getFileName();
	slNames.sort();
	QStringList slExpected = sl;
	slExpected.sort();
	QCOMPARE(slNames, slExpected);

	mgr.closeAll();
	QVERIFY(visibleCallTrees().isEmpty());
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
 * A tree can have more calls than the stack of the parser has places.
 */
void TestCallTree::loadLargeTree()
{
	const int nCalls = 12000;
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	QByteArray ba = "VERSION=5\nView=0\ncalltree {\nmain\n{\n";
	for (int i = 0; i < nCalls; i++) {
		ba += "init [ kscope_file=\"/src/main.c\", kscope_line=" +
			QByteArray::number(i + 1) + ", kscope_text=\"3A\"]\n{\n}\n";
	}
	ba += "}\n}\ncallingtree {\nmain\n{\n}\n}\ndigraph G {\n\tmain;\n}\n";
	QVERIFY(writeFile(dir.filePath("main1"), ba));

	CallTreeDlg d;
	QVERIFY(d.load(dir.path(), "main1"));
	QCOMPARE(d.m_pCalledWidget->topLevelItem(0)->childCount(), nCalls);
}

/**
 * Files written before names were quoted.
 */
void TestCallTree::loadUnquotedNames()
{
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	useEmptyLayout();
	QVERIFY(writeFile(dir.filePath("old1"),
		"VERSION=5\nView=0\n"
		"calltree {\nFoo::bar\n{\n"
		"<global> [ kscope_file=\"/src/a.cpp\", kscope_line=3, "
		"kscope_text=\"(/\"]\n{\n}\n}\n}\n"
		"callingtree {\nFoo::bar\n{\n}\n}\n"
		"digraph G {\n"
		"\tgraph [rankdir=TB, kscope_zoom=3.05176e-05];\n"
		"\tnode [shape=box, height=\"0.01\", fontsize=-1];\n"
		"\t0000;\n\t00a1;\n"
		"\t00a1->Foo::bar [kscope_file=\"\",kscope_line=0,kscope_text=\"\"];\n"
		"\t<global>;\n"
		"\t<global>->Foo::bar [kscope_file=\"/src/a.cpp\",kscope_line=3,"
		"kscope_text=\"3A\"];\n"
		"\tFoo::bar;\n"
		"\tFoo::bar->0000 [kscope_file=\"\",kscope_line=0,kscope_text=\"\"];\n"
		"}\n"));

	CallTreeDlg d;
	QVERIFY(d.load(dir.path(), "old1"));
	const QTreeWidgetItem* pRoot = d.m_pCalledWidget->topLevelItem(0);
	QCOMPARE(pRoot->text(0), QString("Foo::bar"));
	QCOMPARE(pRoot->child(0)->text(0), QString("<global>"));

	const auto& dictNodes = d.m_pGraphWidget->getNodes();
	QStringList slNodes = dictNodes.keys();
	slNodes.sort();
	QCOMPARE(slNodes, (QStringList{"0000", "00a1", "<global>", "Foo::bar"}));
	QVERIFY(dictNodes.value("0000")->isMultiCall());
	QVERIFY(dictNodes.value("00a1")->isMultiCall());
	QVERIFY(!dictNodes.value("<global>")->isMultiCall());
	QCOMPARE(dictNodes.value("<global>")->getOutEdges().value("Foo::bar")
		->getText(), QString(":"));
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
	QVERIFY(QFile::copy(fixture(QStringLiteral("tests/fixtures/calltree/main1")),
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
	QVERIFY(QFile::copy(fixture(QStringLiteral("tests/fixtures/calltree/main1")),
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
		QStringLiteral("tests/fixtures/calltree/main1"));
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

	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("cannot write.*main1"));
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("cannot write.*init1"));
	mgr.saveOpenDialogs(dir.path(), slFiles);
	QVERIFY(QFile::setPermissions(dir.path(), perms));
	QCOMPARE(slFiles, QStringList{"main1"});
	QCOMPARE(readFile(dir.filePath("main1")), readFile(sFixture));
}

QTEST_MAIN(TestCallTree)
#include "tst_calltree.moc"
