/*
 * tst_callgraph: Qt Test for the call graph: the graph
 * items (GraphNode, GraphEdge) and GraphWidget on QGraphicsView, with zoom,
 * rotation, the node and edge menus, edge tool tips, the dot export and the
 * session format.
 *
 * Layouts come from the recorded dot -Tplain output in tests/tooldata/fixtures
 * (through tests/fixtures/fake-dot.sh), from plain files written by the
 * test, and from the real dot when it is installed. Queries run
 * tests/fixtures/fake-cscope.sh on the recorded cscope output.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/call-graph.md.
 */

#include <cmath>
#include <cstdio>
#include <functional>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QGraphicsScene>
#include <QJsonArray>
#include <QJsonObject>
#include <QMenu>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolTip>
#include <QtTest>
#include <KLocalizedString>

#include "app/progressdlg.h"
#include "calltree/graphedge.h"
#include "calltree/graphnode.h"
#include "calltree/graphwidget.h"
#include "frontends/cscopetool.h"
#include "frontends/dottool.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

const QString sSourceDir = QStringLiteral(KSCOPE_SOURCE_DIR);
const QString sSample = QStringLiteral("$SAMPLE/src/main.c");

QString fixture(const QString& sRel)
{
	return sSourceDir + QLatin1Char('/') + sRel;
}

QString cscopeFixture(const QString& sName)
{
	return fixture(QStringLiteral("tests/tooldata/fixtures/cscope/") + sName);
}

// The callees of run_app in query-L2-run_app.out (7 distinct functions).
const QStringList slRunAppCallees { "str_reverse", "log_msg", "count_items",
	"Count_Items", "factorial", "is_even", "process_items" };

using EdgeList = QList<QPair<QString, QString>>;

QStringList readLines(const QString& sPath)
{
	QFile file(sPath);
	if (!file.open(QIODevice::ReadOnly))
		return {};
	QStringList sl = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
	if (!sl.isEmpty() && sl.last().isEmpty())
		sl.removeLast();
	return sl;
}

int countDotTempFiles()
{
	return QDir(QDir::tempPath()).entryList({ QStringLiteral("kscope_dot.*") },
		QDir::Files).size();
}

} // namespace

class TestCallGraph : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void cleanup();
	void edgeGeometry();
	void nodeRect();
	void layoutFromDot();
	void realDot();
	void realDotAnyName();
	void showCalledOneEdgePerPair();
	void selfLoopAndCycle();
	void showCallingEdges();
	void hideRemovesDisconnected();
	void removeNode();
	void multiCallNode();
	void openCallAndTooltip();
	void zoomAndRotate();
	void saveExport();
	void saveSession();
	void loadBadGraph_data();
	void loadBadGraph();
	void loadBadZoom();
	void prefsApplied();
	void openGraphRecoloured();

private:
	QString writePlain(const QStringList& slNodes, const EdgeList& edges);
	void useFakeDot(const QString& sPlain);
	void useFakeCscope(const QString& sOut);
	bool drawAndWait(GraphWidget& g);
	GraphWidget* newGraph();
	bool triggerMenu(GraphWidget& g, const QPoint& pos, const char* szMenu,
		const char* szAction);
	void closeNextMessageBox(std::function<void()> fnBeforeAccept = {});
	bool setupRunAppCalled(GraphWidget& g);

	QPoint nodePos(GraphWidget& g, const QString& sFunc)
	{
		return g.mapFromScene(QRectF(g.getNodes().value(sFunc)->rect()).center());
	}

	QTemporaryDir m_dir;
	int m_nPlain = 0;
	GraphWidget* m_pGraph = nullptr;
	QTimer* m_pBoxTimer = nullptr;
};

/**
 * Writes a dot -Tplain layout: node 0 on the left, the others in a column to
 * its right, so that the edges from node 0 fan out and their arrow heads do
 * not overlap. Edges run from the source centre to just outside the target
 * box; a self-loop is drawn to the right of its node.
 */
QString TestCallGraph::writePlain(const QStringList& slNodes, const EdgeList& edges)
{
	QHash<QString, QPointF> pos;
	for (int i = 0; i < slNodes.size(); i++) {
		pos.insert(slNodes.at(i), i == 0 ? QPointF(0.5, 0.5) :
			QPointF(3.0, 0.5 * i));
	}

	QString sText = QStringLiteral("graph 1 4 %1\n").arg(0.5 * slNodes.size() + 1);
	for (const QString& sNode : slNodes) {
		const QPointF pt = pos.value(sNode);
		sText += QStringLiteral("node %1 %2 %3 0.75 0.3 %1 filled box black #c0ff80\n")
			.arg(sNode).arg(pt.x()).arg(pt.y());
	}

	for (const auto& edge : edges) {
		const QPointF ptA = pos.value(edge.first);
		const QPointF ptB = pos.value(edge.second);
		QList<QPointF> pts;
		if (edge.first == edge.second) {
			pts = { ptA + QPointF(0.375, -0.1), ptA + QPointF(0.8, -0.4),
				ptA + QPointF(0.8, 0.4), ptA + QPointF(0.375, 0.1) };
		}
		else {
			const QPointF ptDir = ptB - ptA;
			const double dLen = std::hypot(ptDir.x(), ptDir.y());
			const QPointF ptEnd = ptB - ptDir * (0.5 / dLen);
			pts = { ptA, ptA + (ptEnd - ptA) / 3, ptA + (ptEnd - ptA) * 2 / 3,
				ptEnd };
		}

		sText += QStringLiteral("edge %1 %2 4").arg(edge.first, edge.second);
		for (const QPointF& pt : pts)
			sText += QStringLiteral(" %1 %2").arg(pt.x()).arg(pt.y());
		sText += QStringLiteral(" solid black\n");
	}
	sText += QStringLiteral("stop\n");

	const QString sPath = m_dir.filePath(QStringLiteral("plain%1.out")
		.arg(++m_nPlain));
	QFile file(sPath);
	if (file.open(QIODevice::WriteOnly))
		file.write(sText.toUtf8());
	return sPath;
}

void TestCallGraph::useFakeDot(const QString& sPlain)
{
	DotTool::setProgramPath(fixture(QStringLiteral(
		"tests/fixtures/fake-dot.sh")));
	qputenv("KSCOPE_FAKE_DOT_OUT", sPlain.toLocal8Bit());
}

void TestCallGraph::useFakeCscope(const QString& sOut)
{
	CscopeTool::setProgramPath(fixture(QStringLiteral(
		"tests/fixtures/fake-cscope.sh")));
	qputenv("KSCOPE_FAKE_CSCOPE_OUT", sOut.toLocal8Bit());
}

bool TestCallGraph::drawAndWait(GraphWidget& g)
{
	QSignalSpy spy(&g, &GraphWidget::drawn);
	g.draw();
	return spy.wait(5000);
}

GraphWidget* TestCallGraph::newGraph()
{
	delete m_pGraph;
	m_pGraph = new GraphWidget();
	m_pGraph->resize(800, 600);
	m_pGraph->show();
	if (!QTest::qWaitForWindowExposed(m_pGraph))
		qWarning("graph window not exposed");
	return m_pGraph;
}

bool TestCallGraph::triggerMenu(GraphWidget& g, const QPoint& pos,
	const char* szMenu, const char* szAction)
{
	QMenu* pMenu = g.findChild<QMenu*>(QLatin1String(szMenu));
	if (pMenu == nullptr)
		return false;

	QTest::mouseClick(g.viewport(), Qt::RightButton, {}, pos);
	if (!QTest::qWaitFor([pMenu]() { return pMenu->isVisible(); }, 2000))
		return false;

	QAction* pAction = pMenu->findChild<QAction*>(QLatin1String(szAction));
	pMenu->hide();
	if (pAction == nullptr)
		return false;

	pAction->trigger();
	return true;
}

/**
 * Accepts the next modal message box. fnBeforeAccept runs once the box is
 * shown, before it is accepted.
 */
void TestCallGraph::closeNextMessageBox(std::function<void()> fnBeforeAccept)
{
	delete m_pBoxTimer;
	m_pBoxTimer = new QTimer(this);
	m_pBoxTimer->setInterval(50);
	connect(m_pBoxTimer, &QTimer::timeout, this, [this, fnBeforeAccept]() {
		auto* pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
		if (pBox == nullptr)
			return;

		m_pBoxTimer->stop();
		if (fnBeforeAccept)
			fnBeforeAccept();
		pBox->accept();
	});
	m_pBoxTimer->start();
}

/**
 * A common setup: root run_app, then Called Functions -> Show with the
 * recorded query output.
 */
bool TestCallGraph::setupRunAppCalled(GraphWidget& g)
{
	useFakeDot(writePlain({ "run_app" }, {}));
	QSignalSpy spyRoot(&g, &GraphWidget::drawn);
	g.setRoot(QStringLiteral("run_app"));
	if (!spyRoot.wait(5000))
		return false;

	EdgeList edges;
	for (const QString& sCallee : slRunAppCallees)
		edges.append({ QStringLiteral("run_app"), sCallee });
	useFakeDot(writePlain(QStringList { "run_app" } + slRunAppCallees, edges));
	useFakeCscope(cscopeFixture(QStringLiteral("query-L2-run_app.out")));

	QSignalSpy spy(&g, &GraphWidget::drawn);
	if (!triggerMenu(g, nodePos(g, QStringLiteral("run_app")), "graphNodeMenu",
		"showCalled")) {
		return false;
	}
	return spy.wait(5000);
}

void TestCallGraph::initTestCase()
{
	// KScope sets the availability from the checks of the tools; this test runs
	// them without a KScope
	BaseTool::setAvailable(BaseTool::Cscope, true);
	BaseTool::setAvailable(BaseTool::Ctags, true);
	BaseTool::setAvailable(BaseTool::Dot, true);

	QVERIFY(m_dir.isValid());

	// layoutFromDot() counts the temporary files of dot; other tests that draw
	// graphs at the same time must not add theirs
	const QString sTemp = m_dir.filePath(QStringLiteral("tmp"));
	QVERIFY(QDir().mkpath(sTemp));
	qputenv("TMPDIR", sTemp.toLocal8Bit());
	QCOMPARE(QDir::tempPath(), sTemp);

	KLocalizedString::setApplicationDomain("kscope2");
	CscopeTool::init(QDir::tempPath(), 0);
	GraphWidget::setArrowInfo(20, 15);
	cleanup();
}

void TestCallGraph::cleanup()
{
	delete m_pBoxTimer;
	m_pBoxTimer = nullptr;
	delete m_pGraph;
	m_pGraph = nullptr;

	GraphWidget::setDefaultPrefs(GraphPrefs());
	GraphWidget::setOrientation(QStringLiteral("TB"));
	GraphWidget::setMaxNodeDegree(10);
	CscopeTool::setSupArgs(0);
}

void TestCallGraph::edgeGeometry()
{
	GraphWidget::setArrowInfo(20, 15);
	GraphNode a(QStringLiteral("a")), b(QStringLiteral("b"));
	GraphEdge e(&a, &b);
	e.setPoints(QPolygon({ { 0, 0 }, { 33, 0 }, { 66, 0 }, { 100, 0 } }),
		GraphWidget::arrowInfo());

	// The arrow head: tip at the end of the curve, sides mirrored about it
	const QRect rcTip = e.tipRect();
	QVERIFY(rcTip.contains(QPoint(100, 0)));
	QCOMPARE(rcTip.right(), 100);
	const QPainterPath path = e.shape();
	QVERIFY(path.contains(QPointF(50, 0)));
	QVERIFY(!path.contains(QPointF(50, 20)));
	QVERIFY(path.contains(QPointF(95, 0)));

	// The sides are within 20±1 px of the tip, behind it and mirrored
	const double dSide = std::hypot(100 - rcTip.left(), rcTip.top());
	QVERIFY2(dSide >= 19.0 && dSide <= 21.0, qPrintable(QString::number(dSide)));
	QVERIFY(rcTip.left() < 100);
	QCOMPARE(rcTip.top(), -rcTip.bottom());

	e.setCallInfo(QStringLiteral("f.c"), QStringLiteral("12"),
		QStringLiteral("x()"));
	QCOMPARE(e.getTip(), QStringLiteral("x()<br><i>f.c</i>:12"));
	QCOMPARE(e.getLine(), 12u);

	QCOMPARE(int(GraphNode::Type), int(QGraphicsItem::UserType + 1));
	QCOMPARE(int(GraphEdge::Type), int(QGraphicsItem::UserType + 2));
	QCOMPARE(a.type(), int(GraphNode::Type));
	QCOMPARE(e.type(), int(GraphEdge::Type));
	QCOMPARE(qgraphicsitem_cast<GraphEdge*>(static_cast<QGraphicsItem*>(&e)), &e);
	QVERIFY(!qgraphicsitem_cast<GraphNode*>(static_cast<QGraphicsItem*>(&e)));
}

void TestCallGraph::nodeRect()
{
	GraphNode node(QStringLiteral("main"));
	const QRect rect(10, 20, 50, 30);
	node.setRect(rect);
	QCOMPARE(node.rect(), rect);
	QVERIFY(node.boundingRect().contains(QRectF(rect)));
	QVERIFY(!node.isMultiCall());
	QVERIFY(GraphNode(QStringLiteral("0000"), true).isMultiCall());
}

void TestCallGraph::layoutFromDot()
{
	GraphWidget& g = *newGraph();

	// Build the graph of tests/tooldata/graph/callgraph.dot
	const QRegularExpression reEdge(QStringLiteral("^\\t(\\w+)--(\\w+);$"));
	const QRegularExpression reNode(QStringLiteral("^\\t(\\w+);$"));
	int nEdges = 0;
	for (const QString& sLine : readLines(fixture(QStringLiteral(
		"tests/tooldata/graph/callgraph.dot")))) {
		QRegularExpressionMatch m = reEdge.match(sLine);
		if (m.hasMatch()) {
			g.addCall({ m.captured(1), m.captured(2), {}, {}, {} });
			nEdges++;
			continue;
		}
		m = reNode.match(sLine);
		if (m.hasMatch())
			g.addNode(m.captured(1));
	}
	QCOMPARE(g.getNodes().size(), 11);
	QCOMPARE(nEdges, 14);

	// Lay it out with the recorded dot output
	const QString sPlain = fixture(QStringLiteral(
		"tests/tooldata/fixtures/dot/callgraph.out"));
	useFakeDot(sPlain);
	const int nTempFiles = countDotTempFiles();
	QVERIFY(drawAndWait(g));

	// Expected geometry, computed from the -Tplain text as in tst_frontends
	const double dDpiX = g.logicalDpiX();
	const double dDpiY = g.logicalDpiY();
	const int nPad = 5;
	QHash<QString, QRect> expected;
	QSize size;
	for (const QString& sLine : readLines(sPlain)) {
		const QStringList sl = sLine.split(QLatin1Char(' '), Qt::SkipEmptyParts);
		if (sl.isEmpty())
			continue;
		if (sl.at(0) == QLatin1String("graph")) {
			size = QSize(int(sl.at(2).toDouble() * dDpiX) + nPad * 2,
				int(sl.at(3).toDouble() * dDpiY) + nPad * 2);
		}
		else if (sl.at(0) == QLatin1String("node")) {
			const int nX = int(sl.at(2).toDouble() * dDpiX) + nPad;
			const int nY = int(sl.at(3).toDouble() * dDpiY) + nPad;
			const int nW = int(sl.at(4).toDouble() * dDpiX);
			const int nH = int(sl.at(5).toDouble() * dDpiY);
			expected.insert(sl.at(1), QRect(nX - nW / 2, nY - nH / 2, nW, nH));
		}
	}
	QCOMPARE(expected.size(), 11);

	for (GraphNode* pNode : g.getNodes()) {
		QVERIFY2(pNode->isVisible(), qPrintable(pNode->getFunc()));
		QCOMPARE(pNode->rect(), expected.value(pNode->getFunc()));
		for (GraphEdge* pEdge : pNode->getOutEdges())
			QVERIFY(pEdge->isVisible());
	}
	QCOMPARE(g.scene()->sceneRect(),
		QRectF(0, 0, size.width() + 2, size.height() + 2));

	// The temporary dot input was removed
	QCOMPARE(countDotTempFiles(), nTempFiles);
}

void TestCallGraph::realDot()
{
	const QString sDot = QStandardPaths::findExecutable(QStringLiteral("dot"));
	if (sDot.isEmpty())
		QSKIP("dot not installed");

	GraphWidget& g = *newGraph();
	const QRegularExpression reEdge(QStringLiteral("^\\t(\\w+)--(\\w+);$"));
	for (const QString& sLine : readLines(fixture(QStringLiteral(
		"tests/tooldata/graph/callgraph.dot")))) {
		QRegularExpressionMatch m = reEdge.match(sLine);
		if (m.hasMatch())
			g.addCall({ m.captured(1), m.captured(2), {}, {}, {} });
	}

	DotTool::setProgramPath(sDot);
	QVERIFY(drawAndWait(g));

	const QRectF rcScene = g.scene()->sceneRect();
	QVERIFY(!rcScene.isEmpty());
	for (GraphNode* pNode : g.getNodes()) {
		QVERIFY2(pNode->isVisible(), qPrintable(pNode->getFunc()));
		QVERIFY(!pNode->rect().isEmpty());
		QVERIFY2(rcScene.contains(QRectF(pNode->rect())),
			qPrintable(pNode->getFunc()));
	}

	GraphEdge* pLoop = g.getNodes().value(QStringLiteral("factorial"))
		->getOutEdges().value(QStringLiteral("factorial"));
	QVERIFY(pLoop);
	QVERIFY(pLoop->isVisible());
	QVERIFY(!pLoop->shape().isEmpty());
}

/**
 * The real dot draws functions whose names are not C identifiers, at any zoom.
 */
void TestCallGraph::realDotAnyName()
{
	const QString sDot = QStandardPaths::findExecutable(QStringLiteral("dot"));
	if (sDot.isEmpty())
		QSKIP("dot not installed");

	const QStringList slFuncs = {"<global>", "Foo::bar", "Foo::~Foo", "node",
		"Graph", "operator new", "a  b", "a\"b", "c\\",
		QStringLiteral("\u00e9"), QString(127, 'n') + ' ' + QString(130, 'm') +
		"  " + QString(130, 'o')};
	GraphWidget& g = *newGraph();
	for (const QString& sFunc : slFuncs)
		g.addCall({"main", sFunc, {}, {}, {}});
	g.addMultiCall("main", true);
	for (int i = 0; i < 15; i++)
		g.zoom(false);

	DotTool::setProgramPath(sDot);
	QVERIFY(drawAndWait(g));
	QCOMPARE(g.getNodes().size(), slFuncs.size() + 2);
	for (const GraphNode* pNode : g.getNodes())
		QVERIFY2(pNode->isVisible(), qPrintable(pNode->getFunc()));
	for (const QString& sFunc : slFuncs) {
		QVERIFY2(g.getNodes().value("main")->getOutEdges().value(sFunc)
			->isVisible(), qPrintable(sFunc));
	}
}

void TestCallGraph::showCalledOneEdgePerPair()
{
	GraphWidget& g = *newGraph();
	QVERIFY(setupRunAppCalled(g));

	GraphNode* pRunApp = g.getNodes().value(QStringLiteral("run_app"));
	QVERIFY(pRunApp);
	QStringList slCallees = pRunApp->getOutEdges().keys();
	slCallees.sort();
	QStringList slExpected = slRunAppCallees;
	slExpected.sort();
	QCOMPARE(slCallees, slExpected);
	QCOMPARE(g.getNodes().size(), 8);

	// log_msg is called on lines 28, 29 and 30: the last record wins
	GraphEdge* pEdge = pRunApp->getOutEdges().value(QStringLiteral("log_msg"));
	QCOMPARE(pEdge->getLine(), 30u);
	QCOMPARE(pEdge->getFile(), sSample);
	QCOMPARE(pEdge->getText(), QStringLiteral("log_msg(\"parity\", is_even(7));"));

	for (GraphNode* pNode : g.getNodes())
		QVERIFY2(pNode->isVisible(), qPrintable(pNode->getFunc()));
}

void TestCallGraph::selfLoopAndCycle()
{
	GraphWidget& g = *newGraph();
	useFakeDot(writePlain({ "factorial" }, {}));
	QSignalSpy spyRoot(&g, &GraphWidget::drawn);
	g.setRoot(QStringLiteral("factorial"));
	QVERIFY(spyRoot.wait(5000));

	useFakeDot(writePlain({ "factorial", "run_app" },
		{ { "run_app", "factorial" }, { "factorial", "factorial" } }));
	useFakeCscope(cscopeFixture(QStringLiteral("query-L3-factorial.out")));
	QSignalSpy spy(&g, &GraphWidget::drawn);
	QVERIFY(triggerMenu(g, nodePos(g, QStringLiteral("factorial")),
		"graphNodeMenu", "showCalling"));
	QVERIFY(spy.wait(5000));

	GraphNode* pFactorial = g.getNodes().value(QStringLiteral("factorial"));
	GraphEdge* pLoop = pFactorial->getOutEdges().value(QStringLiteral("factorial"));
	QVERIFY(pLoop);
	QCOMPARE(pLoop->getLine(), 26u);
	QVERIFY(g.getNodes().value(QStringLiteral("run_app"))->getOutEdges()
		.contains(QStringLiteral("factorial")));
	QCOMPARE(g.getNodes().size(), 2);

	// A cycle between two new functions adds each of them once
	g.addCall({ QStringLiteral("is_even"), QStringLiteral("is_odd"), {}, {}, {} });
	g.addCall({ QStringLiteral("is_odd"), QStringLiteral("is_even"), {}, {}, {} });
	QVERIFY(g.getNodes().value(QStringLiteral("is_even"))->getOutEdges()
		.contains(QStringLiteral("is_odd")));
	QVERIFY(g.getNodes().value(QStringLiteral("is_odd"))->getOutEdges()
		.contains(QStringLiteral("is_even")));
	QCOMPARE(g.getNodes().size(), 4);
}

void TestCallGraph::showCallingEdges()
{
	GraphWidget& g = *newGraph();
	useFakeDot(writePlain({ "log_msg" }, {}));
	QSignalSpy spyRoot(&g, &GraphWidget::drawn);
	g.setRoot(QStringLiteral("log_msg"));
	QVERIFY(spyRoot.wait(5000));

	useFakeDot(writePlain({ "log_msg", "process_items", "run_app" },
		{ { "process_items", "log_msg" }, { "run_app", "log_msg" } }));
	useFakeCscope(cscopeFixture(QStringLiteral("query-L3-log_msg.out")));
	QSignalSpy spy(&g, &GraphWidget::drawn);
	QVERIFY(triggerMenu(g, nodePos(g, QStringLiteral("log_msg")),
		"graphNodeMenu", "showCalling"));
	QVERIFY(spy.wait(5000));

	QCOMPARE(g.getNodes().size(), 3);
	for (const char* szCaller : { "process_items", "run_app" }) {
		GraphNode* pCaller = g.getNodes().value(QLatin1String(szCaller));
		QVERIFY2(pCaller, szCaller);
		QCOMPARE(pCaller->getOutEdges().keys(), QStringList { "log_msg" });
	}
	QVERIFY(g.getNodes().value(QStringLiteral("log_msg"))->getOutEdges()
		.isEmpty());
}

void TestCallGraph::hideRemovesDisconnected()
{
	GraphWidget& g = *newGraph();
	QVERIFY(setupRunAppCalled(g));
	g.addCall({ QStringLiteral("factorial"), QStringLiteral("factorial"), {}, {},
		{} });

	useFakeDot(writePlain({ "run_app" }, {}));
	QSignalSpy spy(&g, &GraphWidget::drawn);
	QVERIFY(triggerMenu(g, nodePos(g, QStringLiteral("run_app")),
		"graphNodeMenu", "hideCalled"));
	QVERIFY(spy.wait(5000));

	QCOMPARE(g.getNodes().keys(), QStringList { "run_app" });
	QVERIFY(g.getNodes().value(QStringLiteral("run_app"))->getOutEdges()
		.isEmpty());
}

void TestCallGraph::removeNode()
{
	GraphWidget& g = *newGraph();
	QVERIFY(setupRunAppCalled(g));

	QStringList slRemaining = slRunAppCallees;
	slRemaining.removeOne(QStringLiteral("count_items"));
	EdgeList edges;
	for (const QString& sCallee : slRemaining)
		edges.append({ QStringLiteral("run_app"), sCallee });
	const QPoint pos = nodePos(g, QStringLiteral("count_items"));
	useFakeDot(writePlain(QStringList { "run_app" } + slRemaining, edges));

	QSignalSpy spy(&g, &GraphWidget::drawn);
	QVERIFY(triggerMenu(g, pos, "graphNodeMenu", "removeNode"));
	QVERIFY(spy.wait(5000));

	QVERIFY(!g.getNodes().contains(QStringLiteral("count_items")));
	QCOMPARE(g.getNodes().value(QStringLiteral("run_app"))->getOutEdges().size(),
		6);
}

void TestCallGraph::multiCallNode()
{
	CscopeTool::setSupArgs(CscopeTool::VerboseOut);
	GraphWidget::setMaxNodeDegree(2);

	GraphWidget& g = *newGraph();
	useFakeDot(writePlain({ "run_app" }, {}));
	QSignalSpy spyRoot(&g, &GraphWidget::drawn);
	g.setRoot(QStringLiteral("run_app"));
	QVERIFY(spyRoot.wait(5000));

	// 9 records > 2: the query aborts, a message box explains it, and a
	// multi-call node replaces the calls. Layouts that name the multi-call
	// node are only used once it exists (dot would otherwise create it as an
	// ordinary node)
	const QString sMultiPlain = writePlain({ "run_app", "0000" },
		{ { "run_app", "0000" } });
	closeNextMessageBox([this, sMultiPlain]() { useFakeDot(sMultiPlain); });
	useFakeCscope(cscopeFixture(QStringLiteral("query-L2-run_app.out")));
	QVERIFY(triggerMenu(g, nodePos(g, QStringLiteral("run_app")),
		"graphNodeMenu", "showCalled"));

	QTRY_VERIFY_WITH_TIMEOUT(g.getNodes().contains(QStringLiteral("0000")) &&
		g.getNodes().value(QStringLiteral("0000"))->isVisible(), 5000);

	GraphNode* pMulti = g.getNodes().value(QStringLiteral("0000"));
	QVERIFY(pMulti->isMultiCall());
	QVERIFY(g.getNodes().value(QStringLiteral("run_app"))->getOutEdges()
		.contains(QStringLiteral("0000")));
	QCOMPARE(g.getNodes().size(), 2);
	QCOMPARE(pMulti->brush().color(), QColor(0xff, 0x80, 0x00));

	// The multi-call node has its own menu
	QMenu* pMenu = g.findChild<QMenu*>(QStringLiteral("graphMultiCallMenu"));
	QVERIFY(pMenu);
	QTest::mouseClick(g.viewport(), Qt::RightButton, {}, nodePos(g,
		QStringLiteral("0000")));
	QTRY_VERIFY(pMenu->isVisible());
	QVERIFY(pMenu->findChild<QAction*>(QStringLiteral("multiCallList")));
	QVERIFY(pMenu->findChild<QAction*>(QStringLiteral("multiCallRemove")));
	QVERIFY(!g.findChild<QMenu*>(QStringLiteral("graphNodeMenu"))->isVisible());
	pMenu->hide();
}

void TestCallGraph::openCallAndTooltip()
{
	GraphWidget& g = *newGraph();
	QVERIFY(setupRunAppCalled(g));

	GraphEdge* pEdge = g.getNodes().value(QStringLiteral("run_app"))
		->getOutEdges().value(QStringLiteral("log_msg"));
	QVERIFY(pEdge && pEdge->isVisible());
	const QPoint pos = g.mapFromScene(QRectF(pEdge->tipRect()).center());

	QSignalSpy spy(&g, &GraphWidget::lineRequested);
	QVERIFY(triggerMenu(g, pos, "graphEdgeMenu", "openCall"));
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toString(), sSample);
	QCOMPARE(spy.at(0).at(1).toUInt(), 30u);

	QHelpEvent he(QEvent::ToolTip, pos, g.viewport()->mapToGlobal(pos));
	QApplication::sendEvent(g.viewport(), &he);
	QTRY_COMPARE(QToolTip::text(), pEdge->getTip());
	QToolTip::hideText();
}

void TestCallGraph::zoomAndRotate()
{
	GraphWidget& g = *newGraph();
	QCOMPARE(g.getZoom(), 1.0);
	g.zoom(true);
	g.zoom(true);
	g.zoom(false);
	QCOMPARE(g.getZoom(), 2.0);
	QCOMPARE(g.transform().m11(), 2.0);
	QCOMPARE(g.transform().m22(), 2.0);

	QSignalSpy spy(&g, &GraphWidget::orientationChanged);
	for (int i = 0; i < 4; i++)
		g.rotate();
	QStringList slDirs;
	for (const QList<QVariant>& args : spy)
		slDirs += args.at(0).toString();
	QCOMPARE(slDirs, (QStringList { "LR", "BT", "RL", "TB" }));
	QCOMPARE(GraphWidget::orientation(), QStringLiteral("TB"));

	// An unknown orientation becomes TB
	GraphWidget::setOrientation(QStringLiteral("XX"));
	g.rotate();
	QCOMPARE(GraphWidget::orientation(), QStringLiteral("TB"));
}

void TestCallGraph::saveExport()
{
	GraphPrefs prefs;
	prefs.font = QFont(QStringLiteral("Sans"), 10);
	GraphWidget::setDefaultPrefs(prefs);

	GraphWidget g;
	g.addCall({ QStringLiteral("main"), QStringLiteral("init"),
		QStringLiteral("/src/main.c"), QStringLiteral("12"),
		QStringLiteral("\tinit();") });
	g.addCall({ QStringLiteral("main"), QStringLiteral("done"),
		QStringLiteral("/src/main.c"), QStringLiteral("14"),
		QStringLiteral("\tdone();") });

	const QString sPath = m_dir.filePath(QStringLiteral("export.dot"));
	g.save(sPath);
	QStringList sl = readLines(sPath);
	QCOMPARE(sl.size(), 9);
	QCOMPARE(sl.first(), QStringLiteral("digraph G {"));
	QCOMPARE(sl.at(1), QStringLiteral("\tgraph [rankdir=TB];"));
	QCOMPARE(sl.at(2), QStringLiteral("\tnode [shape=box, height=\"0.01\", "
		"style=filled, fillcolor=\"#c0ff80\", fontcolor=\"#000000\", "
		"fontname=\"%1\", fontsize=10];").arg(prefs.font.family()));
	QCOMPARE(sl.last(), QStringLiteral("}"));

	// Sorted by name: dot's layout depends on the order
	QCOMPARE(sl.mid(3, 5), (QStringList { "\tdone;", "\tinit;", "\tmain;",
		"\tmain->done;", "\tmain->init;" }));
}

void TestCallGraph::saveSession()
{
	GraphWidget g;
	g.addCall({ QStringLiteral("main"), QStringLiteral("init"),
		QStringLiteral("/src/main.c"), QStringLiteral("12"),
		QStringLiteral("\tinit();") });

	g.addCall({ QStringLiteral("init"), QStringLiteral("abort"), {}, {}, {} });
	g.zoom(false);

	// Sorted by name; empty values are left out
	const QJsonObject obj{{"zoom", 0.5},
		{"nodes", QJsonArray{"abort", "init", "main"}},
		{"calls", QJsonArray{
			QJsonObject{{"caller", "init"}, {"callee", "abort"}},
			QJsonObject{{"caller", "main"}, {"callee", "init"},
				{"file", "/src/main.c"}, {"line", 12}, {"text", "\tinit();"}}}}};
	QCOMPARE(g.toJson(), obj);

	GraphWidget gLoaded;
	QVERIFY(gLoaded.fromJson(obj));
	QCOMPARE(gLoaded.toJson(), obj);

	// Nothing is required
	GraphWidget gEmpty;
	QVERIFY(gEmpty.fromJson(QJsonObject()));
	QVERIFY(gEmpty.getNodes().isEmpty());
	QCOMPARE(gEmpty.getZoom(), 1.0);
}

void TestCallGraph::loadBadGraph_data()
{
	QTest::addColumn<QJsonObject>("obj");

	QTest::newRow("nodes are no list") << QJsonObject{{"nodes", "main"}};
	QTest::newRow("node is no text") << QJsonObject{{"nodes", QJsonArray{1}}};
	QTest::newRow("calls are no list") << QJsonObject{{"calls", 1}};
	QTest::newRow("call is no object") << QJsonObject{{"calls", QJsonArray{"a"}}};
	QTest::newRow("no callee") << QJsonObject{{"nodes", QJsonArray{"main"}},
		{"calls", QJsonArray{QJsonObject{{"caller", "main"}}}}};
}

/**
 * A bad graph is refused as a whole.
 */
void TestCallGraph::loadBadGraph()
{
	QFETCH(QJsonObject, obj);
	GraphWidget g;

	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("load: bad graph"));
	QVERIFY(!g.fromJson(obj));
	QVERIFY(g.getNodes().isEmpty());
}

/**
 * A zoom that cannot be used is read as 1.
 */
void TestCallGraph::loadBadZoom()
{
	const QList<QJsonValue> listZooms = {0, -2, "2", QJsonValue()};

	for (const QJsonValue& val : listZooms) {
		GraphWidget g;
		QVERIFY(g.fromJson(QJsonObject{{"zoom", val}}));
		QCOMPARE(g.getZoom(), 1.0);
	}
}

void TestCallGraph::prefsApplied()
{
	GraphWidget& g = *newGraph();
	useFakeDot(writePlain({ "main", "init" }, { { "main", "init" } }));
	g.addCall({ QStringLiteral("main"), QStringLiteral("init"), {}, {}, {} });
	QVERIFY(drawAndWait(g));

	GraphNode* pNode = g.getNodes().value(QStringLiteral("main"));
	QCOMPARE(pNode->brush().color(), QColor(0xc0, 0xff, 0x80));
	QCOMPARE(g.backgroundBrush().color(), QColor(0xc0, 0xc0, 0xc0));

	// New colours apply at the next draw
	GraphPrefs prefs;
	prefs.clrBack = QColor(0x10, 0x20, 0x30);
	prefs.clrNode = QColor(0x40, 0x50, 0x60);
	prefs.clrText = QColor(0x70, 0x80, 0x90);
	GraphWidget::setDefaultPrefs(prefs);
	QVERIFY(drawAndWait(g));
	QCOMPARE(pNode->brush().color(), prefs.clrNode);
	QCOMPARE(g.backgroundBrush().color(), prefs.clrBack);
	QCOMPARE(g.scene()->backgroundBrush().color(), prefs.clrBack);

	const QString sPath = m_dir.filePath(QStringLiteral("prefs.dot"));
	g.save(sPath);
	const QStringList sl = readLines(sPath);
	QVERIFY(sl.size() > 2);
	QVERIFY2(sl.at(2).contains(QStringLiteral("fillcolor=\"#405060\", "
		"fontcolor=\"#708090\"")), qPrintable(sl.at(2)));
}

/**
 * New colours apply to a graph that is already drawn, without a new layout.
 */
void TestCallGraph::openGraphRecoloured()
{
	GraphWidget::setDefaultPrefs(GraphPrefs());
	GraphWidget& g = *newGraph();
	g.addCall({ QStringLiteral("main"), QStringLiteral("init"), {}, {}, {} });
	g.addMultiCall(QStringLiteral("main"), true);

	// The name of the multi-call node is given by the graph
	QString sMulti;
	for (const GraphNode* pNode : g.getNodes()) {
		if (pNode->isMultiCall())
			sMulti = pNode->getFunc();
	}
	QVERIFY(!sMulti.isEmpty());
	useFakeDot(writePlain({ "main", "init", sMulti },
		{ { "main", "init" }, { "main", sMulti } }));
	QVERIFY(drawAndWait(g));

	// A node that dot has not placed yet
	const GraphNode* pHidden = g.addNode(QStringLiteral("hidden"));
	QVERIFY(!pHidden->isVisible());

	GraphNode* pMain = g.getNodes().value(QStringLiteral("main"));
	const GraphNode* pMulti = g.getNodes().value(sMulti);
	const GraphEdge* pEdge = pMain->getOutEdges().value(QStringLiteral("init"));
	const QRect rcMain = pMain->rect();
	const QRectF rcEdge = pEdge->boundingRect();
	QCOMPARE(pMain->pen().color(), QColor(Qt::black));
	QCOMPARE(pEdge->pen().color(), QColor(Qt::black));

	GraphPrefs prefs;
	prefs.clrBack = QColor(0x10, 0x20, 0x30);
	prefs.clrNode = QColor(0x40, 0x50, 0x60);
	prefs.clrMultiCall = QColor(0x60, 0x10, 0x10);
	prefs.clrText = QColor(0xe0, 0xf0, 0xe0);
	prefs.clrLine = QColor(0xd0, 0xd0, 0xf0);
	GraphWidget::setDefaultPrefs(prefs);
	QSignalSpy spy(&g, &GraphWidget::drawn);
	g.applyPrefs();

	QCOMPARE(g.backgroundBrush().color(), prefs.clrBack);
	QCOMPARE(g.scene()->backgroundBrush().color(), prefs.clrBack);
	QCOMPARE(pMain->brush().color(), prefs.clrNode);
	QCOMPARE(pMain->textColor(), prefs.clrText);
	QCOMPARE(pMain->pen().color(), prefs.clrLine);
	QCOMPARE(pMulti->brush().color(), prefs.clrMultiCall);
	QCOMPARE(pEdge->pen().color(), prefs.clrLine);
	QCOMPARE(pEdge->brush().color(), prefs.clrLine);

	// No progress dialogue: dot was not started
	QVERIFY(g.findChild<ProgressDlg*>() == nullptr);
	QVERIFY(!spy.wait(200));
	QCOMPARE(pMain->rect(), rcMain);
	QCOMPARE(pEdge->boundingRect(), rcEdge);
	QVERIFY(pMain->isVisible());
	QVERIFY(!pHidden->isVisible());

	GraphWidget::setDefaultPrefs(GraphPrefs());
}

QTEST_MAIN(TestCallGraph)
#include "tst_callgraph.moc"
