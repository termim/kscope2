/*
 * tst_calltree: Qt Test for the call tree dialogue after the Qt 6 port:
 * CallTreeDlg with its saved call-tree files (the generated flex/bison
 * parser), its views and preferences, CallTreeManager, GraphPrefDlg and
 * ProgressDlg.
 *
 * The saved-file example comes from docs/baseline/formats.md
 * (tests/port/fixtures/calltree/main1). Layouts come from
 * tests/port/fixtures/fake-dot.sh; tree queries run
 * tests/port/fixtures/fake-cscope.sh on an empty result.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/port/call-graph.md.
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

private:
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
		"tests/port/fixtures/fake-cscope.sh")));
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
		"tests/port/fixtures/fake-dot.sh")));
	qputenv("KSCOPE_FAKE_DOT_OUT", sPlain.toLocal8Bit());

	cleanup();
}

void TestCallTree::cleanup()
{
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
	QVERIFY(QFile::copy(fixture(QStringLiteral("tests/port/fixtures/calltree/main1")),
		dir.filePath(QStringLiteral("main1"))));

	CallTreeDlg d;
	QSignalSpy spy(d.m_pGraphWidget, &GraphWidget::drawn);
	QVERIFY(d.load(dir.path(), QStringLiteral("main1")));
	checkDocExample(d);
	QVERIFY(spy.wait(5000));
	QVERIFY(d.m_pGraphWidget->getNodes().value(QStringLiteral("init"))->isVisible());
}

/**
 * A file written by KScope 1.6.2 (docs/baseline/reference-build.md): loading
 * and storing it keeps every call of the trees and the graph.
 */
void TestCallTree::load162File()
{
	const QString sName = QStringLiteral("run_app1");
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QByteArray baSaved = readFile(fixture(QStringLiteral(
		"tests/baseline/fixtures-2008/saved/run_app1")));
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

	// Loaded calls are sorted by function, as 1.6.2 does; calls of the same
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
	QVERIFY(QFile::copy(fixture(QStringLiteral("tests/port/fixtures/calltree/main1")),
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

QTEST_MAIN(TestCallTree)
#include "tst_calltree.moc"
