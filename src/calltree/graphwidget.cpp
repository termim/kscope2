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

#include <algorithm>
#include <cmath>
#include <QDir>
#include <QFile>
#include <QFontInfo>
#include <QGraphicsScene>
#include <QHelpEvent>
#include <QJsonArray>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QTemporaryFile>
#include <QTextStream>
#include <QToolTip>
#include <KLocalizedString>
#include "calltree/graphwidget.h"
#include "app/progressdlg.h"
#include "calltree/graphedge.h"
#include "calltree/graphnode.h"
#include "frontends/encoder.h"
#include "query/queryviewdlg.h"

Q_LOGGING_CATEGORY(lcGraph, "kscope.calltree.graph", QtInfoMsg)

const char* GRAPH_DIRS[] = { "TB", "LR", "BT", "RL" };

/**
 * @return	The arrow head information shared by all graphs (writable)
 */
static ArrowInfo& sharedArrowInfo()
{
	static ArrowInfo ai = { 0.0, 0.0, 1.0 };
	return ai;
}

/**
 * @return	The colours and font shared by all graphs (writable)
 */
static GraphPrefs& sharedPrefs()
{
	static GraphPrefs prefs;
	return prefs;
}

/**
 * @return	The graph orientation shared by all graphs (writable)
 */
static QString& sharedOrientation()
{
	static QString sOrient = QStringLiteral("TB");
	return sOrient;
}

/**
 * Determines whether a name is that of a multi-call node.
 * @param	sName	The name of a node
 * @return	true for names made by addMultiCall(), false otherwise
 */
static bool isMultiCallName(const QString& sName)
{
	if (sName.size() != 4 || sName.at(0) != QLatin1Char('0'))
		return false;

	return std::all_of(sName.begin() + 1, sName.end(), [](QChar ch) {
		return (ch >= QLatin1Char('0') && ch <= QLatin1Char('9')) ||
			(ch >= QLatin1Char('a') && ch <= QLatin1Char('f'));
	});
}

/**
 * @return	The maximal node degree shared by all graphs (writable)
 */
static int& sharedMaxNodeDegree()
{
	static int nMaxNodeDegree = 10;
	return nMaxNodeDegree;
}

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
GraphWidget::GraphWidget(QWidget* pParent) :
	QGraphicsView(pParent),
	m_progress(this),
	m_dot(),
	m_dZoom(1.0),
	m_nMultiCallNum(0)
{
	QAction* pAction;
	
	// Nodes are deleted when they are removed (see ~GraphWidget())
	
	// Create a scene, drawn from the top left corner
	m_pScene = new QGraphicsScene(this);
	setScene(m_pScene);
	setAlignment(Qt::AlignLeft | Qt::AlignTop);
	applyPrefs();

	// Create a persistent Cscope process
	m_pCscope = new CscopeTool();
	
	// Add records output by the Cscope process
	connect(m_pCscope, &Frontend::dataReady, this, &GraphWidget::slotDataReady);
	
	// Display query progress information
	connect(m_pCscope, &Frontend::progress, this, &GraphWidget::slotProgress);
		
	// Draw the graph when the process has finished
	connect(m_pCscope, &Frontend::finished, this, &GraphWidget::slotFinished);
	
	// Show a multi-call node when a query results in too many records
	connect(m_pCscope, &Frontend::aborted, this, &GraphWidget::slotAborted);
	
	// Redraw the graph when Dot exits
	connect(&m_dot, &Frontend::finished, this, &GraphWidget::slotDotFinished);
	connect(&m_dot, &Frontend::error, this, [](const QString& sMsg) {
		qCWarning(lcGraph) << "dot:" << sMsg;
	});
	
	// Dot reports the laid-out graph through signals
	connect(&m_dot, &DotTool::graphSize, this, &GraphWidget::setGraphSize);
	connect(&m_dot, &DotTool::nodeReady, this, &GraphWidget::drawNode);
	connect(&m_dot, &DotTool::edgeReady, this, &GraphWidget::drawEdge);
	
	// Create the node popup menu
	m_pNodePopup = new QMenu(this);
	m_pNodePopup->setObjectName(QStringLiteral("graphNodeMenu"));
	
	m_pNodePopup->addSection(i18n("Called Functions"));
	pAction = m_pNodePopup->addAction(i18n("Show"), this,
		&GraphWidget::slotShowCalled);
	pAction->setObjectName(QStringLiteral("showCalled"));
	pAction = m_pNodePopup->addAction(i18n("List/Filter..."), this,
		&GraphWidget::slotListCalled);
	pAction->setObjectName(QStringLiteral("listCalled"));
	pAction = m_pNodePopup->addAction(i18n("Hide"), this,
		&GraphWidget::slotHideCalled);
	pAction->setObjectName(QStringLiteral("hideCalled"));
	
	m_pNodePopup->addSection(i18n("Calling Functions"));
	pAction = m_pNodePopup->addAction(i18n("Show"), this,
		&GraphWidget::slotShowCalling);
	pAction->setObjectName(QStringLiteral("showCalling"));
	pAction = m_pNodePopup->addAction(i18n("List/Filter..."), this,
		&GraphWidget::slotListCalling);
	pAction->setObjectName(QStringLiteral("listCalling"));
	pAction = m_pNodePopup->addAction(i18n("Hide"), this,
		&GraphWidget::slotHideCalling);
	pAction->setObjectName(QStringLiteral("hideCalling"));
	
	m_pNodePopup->addSection(i18n("This Function"));
	pAction = m_pNodePopup->addAction(i18n("Find Definition"), this,
		&GraphWidget::slotFindDef);
	pAction->setObjectName(QStringLiteral("findDef"));
	pAction = m_pNodePopup->addAction(i18n("Remove"), this,
		&GraphWidget::slotRemoveNode);
	pAction->setObjectName(QStringLiteral("removeNode"));
		
	// Create the multi-call node popup menu
	m_pMultiCallPopup = new QMenu(this);
	m_pMultiCallPopup->setObjectName(QStringLiteral("graphMultiCallMenu"));
	pAction = m_pMultiCallPopup->addAction(i18n("List..."), this,
		&GraphWidget::slotMultiCallDetails);
	pAction->setObjectName(QStringLiteral("multiCallList"));
	m_pMultiCallPopup->addSeparator();
	pAction = m_pMultiCallPopup->addAction(i18n("Remove"), this,
		&GraphWidget::slotRemoveNode);
	pAction->setObjectName(QStringLiteral("multiCallRemove"));
	
	// Create the edge menu
	m_pEdgePopup = new QMenu(this);
	m_pEdgePopup->setObjectName(QStringLiteral("graphEdgeMenu"));
	pAction = m_pEdgePopup->addAction(i18n("Open Call"), this,
		&GraphWidget::slotOpenCall);
	pAction->setObjectName(QStringLiteral("openCall"));
}

/**
 * Class destructor.
 * Stops running Cscope and Dot processes, then deletes the nodes before the
 * scene is destroyed.
 */
GraphWidget::~GraphWidget()
{
	Frontend* pProcs[] = { &m_dot, m_pCscope };
	
	// Stop the processes (Frontend's destructor neither kills nor waits).
	// Disconnect first: kill() emits aborted()
	for (Frontend* pProc : pProcs) {
		pProc->disconnect(this);
		if (!pProc->isRunning())
			continue;

		qCDebug(lcGraph) << "killed" << pProc->program();
		pProc->kill();
		pProc->waitForFinished(1000);
	}
	
	// The dictionary owns its nodes (was its auto-delete property)
	qDeleteAll(m_dictNodes);
	m_dictNodes.clear();
	
	delete m_pCscope;
	delete m_pProgressDlg;
	delete m_pDrawFile;
}

/**
 * Applies the shared colours to the view, and to the nodes and edges that are
 * already there. The graph is not laid out again, so a new font only applies at
 * the next draw.
 */
void GraphWidget::applyPrefs()
{
	setBackgroundBrush(defaultPrefs().clrBack);
	m_pScene->setBackgroundBrush(defaultPrefs().clrBack);

	for (GraphNode* pNode : std::as_const(m_dictNodes)) {
		colorNode(pNode);
		for (GraphEdge* pEdge : std::as_const(pNode->getOutEdges()))
			colorEdge(pEdge);
	}

	qCDebug(lcGraph) << "colours applied to" << m_dictNodes.size() << "nodes";
}

/**
 * Gives a node the shared colours.
 * @param	pNode	The node
 */
void GraphWidget::colorNode(GraphNode* pNode)
{
	const GraphPrefs& prefs = defaultPrefs();

	pNode->setPen(QPen(prefs.clrLine));
	pNode->setTextColor(prefs.clrText);
	pNode->setBrush(pNode->isMultiCall() ? prefs.clrMultiCall : prefs.clrNode);
}

/**
 * Gives an edge the shared colour.
 * @param	pEdge	The edge
 */
void GraphWidget::colorEdge(GraphEdge* pEdge)
{
	const GraphPrefs& prefs = defaultPrefs();

	pEdge->setPen(QPen(prefs.clrLine));
	pEdge->setBrush(QBrush(prefs.clrLine));
}

/**
 * Creates a root node for the graph.
 * The root node defines the connected component which is always displayed
 * (all other connected components are removed when they are no longer
 * strongly connected to the root).
 * @param	sFunc	The function name for the root node
 */
void GraphWidget::setRoot(const QString& sFunc)
{
	// Insert a new node to the graph
	addNode(sFunc);
	draw();
}

/**
 * Locates a node by its name and, if one does not exist, creates a new node.
 * @param	sFunc		The name of a function
 * @param	bMultiCall	true to create a multi-call node. A name of the form that
 *						addMultiCall() uses has the same effect: no function
 *						has such a name, but nodes of saved graphs do
 * @return	The node corresponding to the given name
 */
GraphNode* GraphWidget::addNode(const QString& sFunc, bool bMultiCall)
{
	GraphNode* pNode;
	
	// Look for a node with the given name
	if ((pNode = m_dictNodes.value(sFunc)) == nullptr) {
		// Node not found, create it
		bMultiCall = bMultiCall || isMultiCallName(sFunc);
		pNode = new GraphNode(sFunc, bMultiCall);
		m_dictNodes.insert(sFunc, pNode);
		m_pScene->addItem(pNode);
		pNode->hide();
		qCDebug(lcGraph) << "node added" << sFunc << bMultiCall;
	}
	
	// Return the found/created node
	return pNode;
}

/**
 * Adds a call to the graph.
 * A call is made between two functions, the caller and the callee.
 * @param	data	Contains information on the call
 */
void GraphWidget::addCall(const CallData& data)
{
	GraphNode* pCaller, * pCallee;
	GraphEdge* pEdge;
	
	// Find the relevant nodes (create new nodes if necessary)
	pCaller = addNode(data.m_sCaller);
	pCallee = addNode(data.m_sCallee);
	
	// Create a new edge
	pEdge = pCaller->addOutEdge(pCallee);
	pEdge->setCallInfo(data.m_sFile, data.m_sLine, data.m_sText);
}

/**
 * Creates a special node representing multiple calls to/from a function.
 * Such a node is creates when the number of calls to/from a function exceeds
 * a certain number. Thus the graph does not become too cluttered.
 * A multiple call node can be replaced by some/all of the actual calls by
 * using the "Details..." action in the node's popup menu.
 * @param	sFunc	The parent function
 * @param	bCalled	true if the multiple calls are called from that function,
 *					false if they are calling the function
 */
void GraphWidget::addMultiCall(const QString& sFunc, bool bCalled)
{
	QString sMulti;
	GraphNode* pCaller, * pCallee;
	
	// Create a unique name for the new node.
	// The name is of the form 0XXX, where XXX is a hexadecimal number. 
	// We assume that no function starts with a digit, and that there are no
	// more than 0xfff multi-call nodes in the graph. A saved graph may already
	// use some of the names.
	for (int i = 0; i <= 0xfff; i++) {
		sMulti = QString::asprintf("0%.3x", m_nMultiCallNum);
		m_nMultiCallNum = (m_nMultiCallNum + 1) & 0xfff;
		if (!m_dictNodes.contains(sMulti))
			break;
	}
	
	// Find the relevant nodes (create new nodes if necessary)
	if (bCalled) {
		pCaller = addNode(sFunc);
		pCallee = addNode(sMulti, true);
	}
	else {
		pCaller = addNode(sMulti, true);
		pCallee = addNode(sFunc);
	}
	
	// Create a new edge
	pCaller->addOutEdge(pCallee);
}

/**
 * Draws the graph using the Dot engine.
 * The graph is written to a temporary file, which Dot lays out. The nodes
 * and edges are placed in the scene when Dot reports their positions. If Dot
 * is already running, the graph is drawn again when it finishes.
 */
void GraphWidget::draw()
{
	// Draw again when the current drawing process finishes
	if (m_dot.isRunning()) {
		m_bRedrawPending = true;
		qCDebug(lcGraph) << "draw deferred: dot is running";
		return;
	}
	
	// Apply the colours and the zoom factor
	applyPrefs();
	setTransform(QTransform::fromScale(m_dZoom, m_dZoom));

	// Do not draw until the Dot process finishes
	setUpdatesEnabled(false);

	// Open a temporary file
	m_pDrawFile = new QTemporaryFile(QDir::tempPath() +
		QStringLiteral("/kscope_dot.XXXXXX"));
	if (!m_pDrawFile->open()) {
		qCWarning(lcGraph) << "cannot create dot input"
			<< m_pDrawFile->errorString();
		delete m_pDrawFile;
		m_pDrawFile = nullptr;
		setUpdatesEnabled(true);
		emit drawn();
		return;
	}
	
	// Write the graph contents to the temporary file
	{
		QTextStream str(m_pDrawFile);
		write(str, "graph", "--");
	}
	
	// Close the file (it is removed when the object is deleted)
	m_pDrawFile->close();
	
	// Draw the graph
	if (!m_dot.run(m_pDrawFile->fileName(), logicalDpiX(), logicalDpiY())) {
		qCWarning(lcGraph) << "dot did not start";
		delete m_pDrawFile;
		m_pDrawFile = nullptr;
		setUpdatesEnabled(true);
		emit drawn();
		return;
	}

	// Create the progress dialogue
	m_pProgressDlg = new ProgressDlg(i18n("KScope2"),
		i18n("Generating graph, please wait"), this);
	m_pProgressDlg->setMinimumDuration(1000);
	m_pProgressDlg->setValue(0);
	
	qCDebug(lcGraph) << "draw" << m_dictNodes.size() << "nodes, zoom" << m_dZoom
		<< "rankdir" << orientation();
}

/**
 * Converts the graph to an object that fromJson() reads.
 * Nodes and calls are sorted by the names of the functions. Empty values of
 * calls, such as those to multi-call nodes, are left out.
 * @return	The zoom factor, the nodes and the calls
 */
QJsonObject GraphWidget::toJson() const
{
	QJsonArray arrNodes, arrCalls;
	
	QStringList slNodes = m_dictNodes.keys();
	slNodes.sort();
	for (const QString& sNode : std::as_const(slNodes)) {
		arrNodes.append(sNode);
		
		const QHash<QString, GraphEdge*>& dictEdges =
			m_dictNodes.value(sNode)->getOutEdges();
		QStringList slEdges = dictEdges.keys();
		slEdges.sort();
		for (const QString& sEdge : std::as_const(slEdges)) {
			const GraphEdge* pEdge = dictEdges.value(sEdge);
			QJsonObject obj;
			
			obj[QLatin1String("caller")] = sNode;
			obj[QLatin1String("callee")] = sEdge;
			if (!pEdge->getFile().isEmpty())
				obj[QLatin1String("file")] = pEdge->getFile();
			if (pEdge->getLine() > 0)
				obj[QLatin1String("line")] = int(pEdge->getLine());
			if (!pEdge->getText().isEmpty())
				obj[QLatin1String("text")] = pEdge->getText();
			
			arrCalls.append(obj);
		}
	}
	
	return {{QLatin1String("zoom"), m_dZoom},
		{QLatin1String("nodes"), arrNodes}, {QLatin1String("calls"), arrCalls}};
}

/**
 * Adds the nodes and calls of a saved graph, and sets the zoom factor.
 * The graph does not change if the object is not good. It is not drawn.
 * @param	obj	The saved graph (see toJson()). Missing lists are empty, and a
 *				zoom factor that is not a positive number is read as 1
 * @return	true if successful, false if a node or a call has no name
 */
bool GraphWidget::fromJson(const QJsonObject& obj)
{
	const QJsonValue valNodes = obj[QLatin1String("nodes")];
	const QJsonValue valCalls = obj[QLatin1String("calls")];
	const QJsonArray arrNodes = valNodes.toArray();
	const QJsonArray arrCalls = valCalls.toArray();
	
	// Check everything first
	const auto isList = [](const QJsonValue& val) {
		return val.isArray() || val.isUndefined();
	};
	const bool bNodes = std::all_of(arrNodes.begin(), arrNodes.end(),
		[](const QJsonValue& val) { return val.isString(); });
	const bool bCalls = std::all_of(arrCalls.begin(), arrCalls.end(),
		[](const QJsonValue& val) {
			return val[QLatin1String("caller")].isString() &&
				val[QLatin1String("callee")].isString();
		});
	if (!isList(valNodes) || !isList(valCalls) || !bNodes || !bCalls) {
		qCWarning(lcGraph) << "load: bad graph";
		return false;
	}
	
	m_dZoom = obj[QLatin1String("zoom")].toDouble();
	if (m_dZoom <= 0)
		m_dZoom = 1.0;
	
	for (const QJsonValue& val : arrNodes)
		addNode(val.toString());
	
	for (const QJsonValue& val : arrCalls) {
		const QJsonValue valLine = val[QLatin1String("line")];
		addCall({val[QLatin1String("caller")].toString(),
			val[QLatin1String("callee")].toString(),
			val[QLatin1String("file")].toString(),
			valLine.isDouble() ? QString::number(valLine.toInt()) : QString(),
			val[QLatin1String("text")].toString()});
	}
	
	qCDebug(lcGraph) << "loaded nodes:" << arrNodes.size() << "calls:"
		<< arrCalls.size() << "zoom" << m_dZoom;
	return true;
}

/**
 * Exports a graph to a dot file.
 * @param	sFile	The full path of the file to export to
 */
void GraphWidget::save(const QString& sFile)
{
	QFile file(sFile);
	
	// Open/create the file
	if (!file.open(QIODevice::WriteOnly)) {
		qCWarning(lcGraph) << "cannot write" << sFile << file.errorString();
		return;
	}
		
	QTextStream str(&file);
	write(str, "digraph", "->");
}

/**
 * Changes the zoom factor.
 * @param	bIn	true to zoom in, false to zoom out
 */
void GraphWidget::zoom(bool bIn)
{
	// Set the new zoom factor
	if (bIn)
		m_dZoom *= 2.0;
	else
		m_dZoom /= 2.0;
		
	// Apply the transformation
	setTransform(QTransform::fromScale(m_dZoom, m_dZoom));
	qCDebug(lcGraph) << "zoom" << m_dZoom;
}

/**
 * Changes the graph's direction 90 degrees counter-clockwise.
 * The orientation is shared by all graphs; orientationChanged() is emitted so
 * that the application can store it.
 */
void GraphWidget::rotate()
{
	QString sDir;
	int i;
	
	// Get the current direction
	sDir = orientation();
	
	// Find the next direction
	for (i = 0; i < 4 && sDir != GRAPH_DIRS[i]; i++);
	if (i == 4)
		i = 0;
	else
		i = (i + 1) % 4;

	// Set the new direction
	sDir = GRAPH_DIRS[i];
	setOrientation(sDir);
	emit orientationChanged(sDir);
	qCDebug(lcGraph) << "rotate" << sDir;
}

/**
 * Resizes the scene.
 * @param	nWidth	The new width
 * @param	nHeight	The new height
 */
void GraphWidget::setGraphSize(int nWidth, int nHeight)
{
	m_pScene->setSceneRect(0, 0, nWidth + 2, nHeight + 2);
}

/**
 * Displays a node in the scene.
 * Sets the parameters used for drawing the node.
 * @param	sFunc	The function corresponding to the node to draw
 * @param	rect	The coordinates of the node's rectangle
 */
void GraphWidget::drawNode(const QString& sFunc, const QRect& rect)
{
	GraphNode* pNode;

	// Find the node
	pNode = addNode(sFunc);
	
	// Set the visual aspects of the node
	pNode->setRect(rect);
	pNode->setZValue(2.0);
	pNode->setFont(defaultPrefs().font);
	colorNode(pNode);
	
	// Draw the node
	pNode->show();
}

/**
 * Displays an edge in the scene.
 * Sets the parameters used for drawing the edge.
 * @param	sCaller		Identifies the edge's head node
 * @param	sCallee		Identifies the edge's tail node
 * @param	arrCurve	Control points for the edge's spline
 */
void GraphWidget::drawEdge(const QString& sCaller, const QString& sCallee,
	const QPolygon& arrCurve)
{
	GraphNode* pCaller, * pCallee;
	GraphEdge* pEdge;
	
	// Find the edge
	pCaller = addNode(sCaller);
	pCallee = addNode(sCallee);
	pEdge = pCaller->addOutEdge(pCallee);
	
	// Set the visual aspects of the edge
	pEdge->setPoints(arrCurve, arrowInfo());
	pEdge->setZValue(1.0);
	colorEdge(pEdge);
	
	// Draw the edge
	pEdge->show();
}

/**
 * Sets and computes values used for drawing arrows.
 * Initialises the shared ArrowInfo structure, which is passed in drawEdge().
 * @param	nLength		The arrow head length
 * @param	nDegrees	The angle, in degrees, between the base line and each
 *						of the arrow head's sides
 */
void GraphWidget::setArrowInfo(int nLength, int nDegrees)
{
	ArrowInfo& ai = sharedArrowInfo();
	double dRad;
	
	// Turn degrees into radians
	dRad = ((double)nDegrees) * M_PI / 180.0;
	
	ai.m_dLength = (double)nLength;
	ai.m_dTan = tan(dRad);
	ai.m_dSqrt = sqrt(1 + ai.m_dTan * ai.m_dTan);
}

/**
 * @return	The arrow head information used for drawing all edges
 */
const ArrowInfo& GraphWidget::arrowInfo()
{
	return sharedArrowInfo();
}

/**
 * Sets the colours and font used by all graphs.
 * They apply at the next draw; applyPrefs() applies the colours at once.
 * @param	prefs	The new colours and font
 */
void GraphWidget::setDefaultPrefs(const GraphPrefs& prefs)
{
	sharedPrefs() = prefs;
}

/**
 * @return	The colours and font used by all graphs
 */
const GraphPrefs& GraphWidget::defaultPrefs()
{
	return sharedPrefs();
}

/**
 * Sets the orientation of all graphs ("TB", "LR", "BT" or "RL").
 * It applies at the next draw.
 * @param	sOrient	The new orientation
 */
void GraphWidget::setOrientation(const QString& sOrient)
{
	sharedOrientation() = sOrient;
}

/**
 * @return	The orientation of all graphs
 */
QString GraphWidget::orientation()
{
	return sharedOrientation();
}

/**
 * Sets the maximal number of calling/called functions shown for every node.
 * If a query returns more records, a single multi-call node is shown.
 * @param	nMaxNodeDegree	The new value to set
 */
void GraphWidget::setMaxNodeDegree(int nMaxNodeDegree)
{
	sharedMaxNodeDegree() = nMaxNodeDegree;
}

/**
 * @return	The maximal number of calling/called functions shown for every
 *			node
 */
int GraphWidget::maxNodeDegree()
{
	return sharedMaxNodeDegree();
}

/**
 * Handles mouse clicks over the graph view.
 * A right-click over a node or an edge shows the matching popup menu. Nodes
 * take precedence over edges.
 * @param	pEvent	Includes information on the mouse press event
 */
void GraphWidget::mousePressEvent(QMouseEvent* pEvent)
{
	GraphNode* pNode;
	GraphEdge* pEdge;
	
	// Handle right-clicks only
	if (pEvent->button() != Qt::RightButton) {
		QGraphicsView::mousePressEvent(pEvent);
		return;
	}
	
	// Check if an item was clicked
	pNode = nullptr;
	pEdge = nullptr;
	const QList<QGraphicsItem*> listItems = items(pEvent->position().toPoint());
	for (QGraphicsItem* pItem : listItems) {
		if (GraphNode* pFound = qgraphicsitem_cast<GraphNode*>(pItem)) {
			pNode = pFound;
			break;
		}

		if (pEdge == nullptr)
			pEdge = qgraphicsitem_cast<GraphEdge*>(pItem);
	}
	
	// Handle clicks over different types of items
	if (pNode != nullptr) {
		// Show a context menu for nodes
		showNodeMenu(pNode, pEvent->globalPosition().toPoint());
	}
	else if (pEdge != nullptr) {
		// Show a context menu for edges
		showEdgeMenu(pEdge, pEvent->globalPosition().toPoint());
	}
	else {
		// Take the default action
		QGraphicsView::mousePressEvent(pEvent);
	}
}

/**
 * Shows the tool tip of the edge under the mouse.
 * The tip is shown while the mouse stays over the edge's arrow head.
 * NOTE: We currently show tool tips for edges only
 * @param	pEvent	The viewport event
 * @return	true if the event was handled, false otherwise
 */
bool GraphWidget::viewportEvent(QEvent* pEvent)
{
	QHelpEvent* pHelp;
	GraphEdge* pEdge;
	
	if (pEvent->type() != QEvent::ToolTip)
		return QGraphicsView::viewportEvent(pEvent);
	
	// Check if there is an edge at this position
	pHelp = static_cast<QHelpEvent*>(pEvent);
	pEdge = nullptr;
	const QList<QGraphicsItem*> listItems = items(pHelp->pos());
	for (QGraphicsItem* pItem : listItems) {
		pEdge = qgraphicsitem_cast<GraphEdge*>(pItem);
		if (pEdge != nullptr)
			break;
	}
	
	// No tip if no edge was found
	if (pEdge == nullptr) {
		QToolTip::hideText();
		pEvent->ignore();
		return true;
	}
	
	// The tip is closed when the mouse leaves the arrow head
	QRect rc = mapFromScene(QRectF(pEdge->tipRect())).boundingRect();
	QToolTip::showText(pHelp->globalPos(), pEdge->getTip(), viewport(), rc);
	return true;
}

/**
 * Writes a description of the graph to the given stream, using the Dot 
 * language.
 * The method allows for both directed graphs and non-directed graphs, the
 * latter are required for drawing purposes (since Dot will not produce the
 * arrow heads and the splines terminate before reaching the nodes).
 * @param	str			The stream to write to
 * @param	sType		Either "graph" or "digraph"
 * @param	sEdge		The edge connector ("--" or "->")
 */
void GraphWidget::write(QTextStream& str, const QString& sType, 
	const QString& sEdge)
{
	QFont font;
	GraphEdge* pEdge;
	int nPoints;
	
	// A font may have its size in pixels
	font = defaultPrefs().font;
	nPoints = font.pointSize();
	if (nPoints <= 0)
		nPoints = QFontInfo(font).pointSize();

	// Header
	str << sType << " G {\n";
	
	// Graph attributes
	str << "\tgraph [rankdir=" << orientation() << "];\n";
	
	// Default node attributes
	str << "\tnode [shape=box, height=\"0.01\", style=filled, "
		<< "fillcolor=\"" << defaultPrefs().clrNode.name()
		<< "\", "
		<< "fontcolor=\"" << defaultPrefs().clrText.name()
		<< "\", "
		<< "fontname=\"" << Encoder::escape(font.family()) << "\", "
		<< "fontsize=" << nPoints
		<< "];\n";
	
	// Iterate over all nodes, in the order of their names: the layout depends
	// on the order, and that of QHash is different in every process
	QStringList slNodes = m_dictNodes.keys();
	slNodes.sort();
	for (const QString& sNode : std::as_const(slNodes)) {
		// Write a node
		GraphNode* pNode = m_dictNodes.value(sNode);
		str << "\t" << Encoder::quoteName(pNode->getFunc()) << ";\n";
		
		// Iterate over all edges leaving this node		
		const QHash<QString, GraphEdge*>& dictEdges = pNode->getOutEdges();
		QStringList slEdges = dictEdges.keys();
		slEdges.sort();
		for (const QString& sEdgeKey : std::as_const(slEdges)) {
			pEdge = dictEdges.value(sEdgeKey);
			str << "\t" << Encoder::quoteName(pEdge->getHead()->getFunc())
				<< sEdge << Encoder::quoteName(pEdge->getTail()->getFunc())
				<< ";\n";
		}
	}
	
	// Close the graph
	str << "}\n";
}

/**
 * Removes all edges attached to a function node at the given direction.
 * Any strongly connected components that are no longer connected to that
 * function are deleted.
 * @param	pNode	The node for which to remove the edges
 * @param	bOut	true for outgoing edges, false for incoming
 */
void GraphWidget::removeEdges(GraphNode* pNode, bool bOut)
{
	// Remove the edges
	if (bOut)
		pNode->removeOutEdges();
	else
		pNode->removeInEdges();
		
	// Remove all graph components no longer connected to this one
	removeDisconnected(pNode);
}

/**
 * Removes all edges and nodes that are not weakly connected to the given node.
 * This function is called to clean up the graph after edges were removed from
 * the given node.
 * @param	pNode	The node to which all other nodes have to be connected
 */
void GraphWidget::removeDisconnected(GraphNode* pNode)
{
	QHash<QString, GraphNode*>::iterator itr;
	
	// Find all weakly connected components attached to this node
	pNode->dfs();
	
	// Delete all unmarked nodes, reset marked ones
	itr = m_dictNodes.begin();
	while (itr != m_dictNodes.end()) {
		if (!(*itr)->dfsVisited()) {
			// The dictionary owns its nodes
			delete *itr;
			itr = m_dictNodes.erase(itr);
		}
		else {
			(*itr)->dfsReset();
			++itr;
		}
	}
}

/**
 * Shows a popup menu for a node.
 * This menu is shown after a node has been right-clicked.
 * @param	pNode	The node for which to show the menu
 * @param	ptPos	The position of the menu 
 */
void GraphWidget::showNodeMenu(GraphNode* pNode, const QPoint& ptPos)
{
	// Remember the node
	m_pMenuItem = pNode;
	
	// Show the popup menu.
	if (pNode->isMultiCall())
		m_pMultiCallPopup->popup(ptPos);
	else
		m_pNodePopup->popup(ptPos);
}

/**
 * Shows a popup menu for an edge.
 * This menu is shown after an edge has been right-clicked.
 * @param	pEdge	The edge for which to show the menu
 * @param	ptPos	The position of the menu 
 */
void GraphWidget::showEdgeMenu(GraphEdge* pEdge, const QPoint& ptPos)
{
	// Remember the edge
	m_pMenuItem = pEdge;
	
	// Show the popup menu.
	m_pEdgePopup->popup(ptPos);
}

/**
 * Removes the temporary file and redraws the widget when Dot has laid out
 * the graph.
 * This slot is connected to the finished() signal emitted by the dot front-
 * end. If another draw was requested in the meantime, it starts now.
 */
void GraphWidget::slotDotFinished()
{
	// Delete the temporary file
	delete m_pDrawFile;
	m_pDrawFile = nullptr;
	
	// Delete the progress dialogue
	delete m_pProgressDlg;
	m_pProgressDlg = nullptr;
	
	setUpdatesEnabled(true);
	viewport()->update();
	
	qCDebug(lcGraph) << "dot finished";
	emit drawn();
	
	// Run a draw requested while Dot was running
	if (m_bRedrawPending) {
		m_bRedrawPending = false;
		qCDebug(lcGraph) << "running deferred draw";
		draw();
	}
}

/**
 * Adds an entry to the tree, as the child of the active item.
 * Called by a CscopeTool object, when a new entry was received in its
 * whole from the Cscope back-end process. The entry contains the data of a
 * function calling the function described by the active item.
 * @param	pToken	The first token in the entry
 */
void GraphWidget::slotDataReady(FrontendToken* pToken)
{
	CallData data;
	QString sFunc;
	
	// Get the file name
	data.m_sFile = pToken->getData();
	pToken = pToken->getNext();

	// Get the function name
	sFunc = pToken->getData();
	pToken = pToken->getNext();

	// Get the line number (do not accept global information on a call tree)
	data.m_sLine = pToken->getData();
	if (data.m_sLine.toUInt() == 0)
		return;
		
	pToken = pToken->getNext();

	// Get the line's text
	data.m_sText = pToken->getData();
		
	// Determine the caller and the callee
	if (m_bCalled) {
		data.m_sCaller = m_sQueriedFunc;
		data.m_sCallee = sFunc;
	}
	else {
		data.m_sCaller = sFunc;
		data.m_sCallee = m_sQueriedFunc;
	}
		
	// Add the call to the graph
	addCall(data);
}

/**
 * Displays search progress information.
 * This slot is connected to the progress() signal emitted by a
 * CscopeTool object.
 * @param	nProgress	The current progress value
 * @param	nTotal		The expected final value
 */
void GraphWidget::slotProgress(int nProgress, int nTotal)
{
	m_progress.setProgress(nProgress, nTotal);
}

/**
 * Disables the expandability feature of an item, if no functions calling it
 * were found.
 * @param	nRecords	Number of records reported by the query
 */
void GraphWidget::slotFinished(uint /*nRecords*/)
{
	// Destroy the progress bar
	m_progress.finished();
		
	// Redraw the graph
	draw();
}

/**
 * Adds a multiple call node when a query results in too many entries.
 * This slot is attached to the aborted() signal of the Cscope process.
 */
void GraphWidget::slotAborted()
{	
	QMessageBox::information(this, i18n("KScope2"),
		i18n("The query produced too many results.\n"
		"A multiple-call node will appear in the graph instead.\n"
		"Hint: The maximum number of in/out edges\n"
		"can be adjusted by clicking the dialogue's \"Preferences\" button"));
	
	qCDebug(lcGraph) << "multi-call node for" << m_sQueriedFunc
		<< (m_bCalled ? "(called)" : "(calling)");
	addMultiCall(m_sQueriedFunc, m_bCalled);
	draw();
}

/**
 * Shows functions called from the current function node.
 * This slot is connected to the "Show Called Functions" popup menu
 * action.
 */
void GraphWidget::slotShowCalled()
{
	GraphNode* pNode;
	
	// Make sure the menu item is a node
	pNode = qgraphicsitem_cast<GraphNode*>(m_pMenuItem);
	m_pMenuItem = nullptr;
	if (pNode == nullptr)
		return;
	
	// Run a query for called functions
	m_sQueriedFunc = pNode->getFunc();
	m_bCalled = true;
	qCDebug(lcGraph) << "query called" << m_sQueriedFunc << "max"
		<< maxNodeDegree();
	m_pCscope->query(CscopeTool::Called, m_sQueriedFunc, true,
		maxNodeDegree());
}

/**
 * Shows a list of function calls from the current node.
 * The list is displayed in a query dialogue. The user can the select which
 * calls should be displayed in the graph.
 * This slot is connected to the "List Called Functions" popup menu
 * action.
 */
void GraphWidget::slotListCalled()
{
	GraphNode* pNode;
	int nCalls;

	// Make sure the menu item is a node
	pNode = qgraphicsitem_cast<GraphNode*>(m_pMenuItem);
	m_pMenuItem = nullptr;
	if (pNode == nullptr)
		return;
	
	// No list without Cscope (the user is told through the handler of BaseTool)
	if (!BaseTool::ensureAvailable(BaseTool::Cscope))
		return;

	QueryViewDlg dlg(0, parentWidget());
	
	// Show the query view dialogue
	dlg.query(CscopeTool::Called, pNode->getFunc());
	if (dlg.exec() != QDialog::Accepted)
		return;
		
	// The OK button was clicked, replace current calls with the listed ones
	pNode->removeOutEdges();
	
	QueryView::Iterator itr;
	CallData data;
	
	data.m_sCaller = pNode->getFunc();
	
	// Add all listed calls
	nCalls = 0;
	for (itr = dlg.getIterator(); !itr.isEOF(); itr.next()) {
		data.m_sCallee = itr.getFunc();
		data.m_sFile = itr.getFile();
		data.m_sLine = itr.getLine();
		data.m_sText = itr.getText();
		
		addCall(data);
		nCalls++;
	}
	
	qCDebug(lcGraph) << "listed" << nCalls << "calls from" << data.m_sCaller;
	
	// Clean-up and redraw the graph
	removeDisconnected(pNode);
	draw();
}

/**
 * Hides functions called from the current function node.
 * This slot is connected to the "Hide Called Functions" popup menu
 * action.
 */
void GraphWidget::slotHideCalled()
{
	GraphNode* pNode;
	
	// Make sure the menu item is a node
	pNode = qgraphicsitem_cast<GraphNode*>(m_pMenuItem);
	m_pMenuItem = nullptr;
	if (pNode == nullptr)
		return;
	
	// Remove edges and redraw the graph
	removeEdges(pNode, true);
	draw();
}

/**
 * Shows functions calling tothe current function node.
 * This slot is connected to the "Show Calling Functions" popup menu
 * action.
 */
void GraphWidget::slotShowCalling()
{
	GraphNode* pNode;
	
	// Make sure the menu item is a node
	pNode = qgraphicsitem_cast<GraphNode*>(m_pMenuItem);
	m_pMenuItem = nullptr;
	if (pNode == nullptr)
		return;
	
	// Run a query for calling functions
	m_sQueriedFunc = pNode->getFunc();
	m_bCalled = false;
	qCDebug(lcGraph) << "query calling" << m_sQueriedFunc << "max"
		<< maxNodeDegree();
	m_pCscope->query(CscopeTool::Calling, m_sQueriedFunc, true,
		maxNodeDegree());
}

/**
 * Shows a list of function calls to the current node.
 * The list is displayed in a query dialogue. The user can the select which
 * calls should be displayed in the graph.
 * This slot is connected to the "List Calling Functions" popup menu
 * action.
 */
void GraphWidget::slotListCalling()
{
	GraphNode* pNode;
	int nCalls;

	// Make sure the menu item is a node
	pNode = qgraphicsitem_cast<GraphNode*>(m_pMenuItem);
	m_pMenuItem = nullptr;
	if (pNode == nullptr)
		return;
	
	// No list without Cscope (the user is told through the handler of BaseTool)
	if (!BaseTool::ensureAvailable(BaseTool::Cscope))
		return;

	QueryViewDlg dlg(0, parentWidget());
	
	// Show the query view dialogue
	dlg.query(CscopeTool::Calling, pNode->getFunc());
	if (dlg.exec() != QDialog::Accepted)
		return;
		
	// The OK button was clicked, replace current calls with the listed ones
	pNode->removeInEdges();
	
	QueryView::Iterator itr;
	CallData data;
	
	data.m_sCallee = pNode->getFunc();
	
	// Add all listed calls
	nCalls = 0;
	for (itr = dlg.getIterator(); !itr.isEOF(); itr.next()) {
		data.m_sCaller = itr.getFunc();
		data.m_sFile = itr.getFile();
		data.m_sLine = itr.getLine();
		data.m_sText = itr.getText();
		
		addCall(data);
		nCalls++;
	}
	
	qCDebug(lcGraph) << "listed" << nCalls << "calls to" << data.m_sCallee;
	
	// Clean-up and redraw the graph
	removeDisconnected(pNode);
	draw();
}

/**
 * Hides functions calling to the current function node.
 * This slot is connected to the "Hide CallingFunctions" popup menu
 * action.
 */
void GraphWidget::slotHideCalling()
{
	GraphNode* pNode;
	
	// Make sure the menu item is a node
	pNode = qgraphicsitem_cast<GraphNode*>(m_pMenuItem);
	m_pMenuItem = nullptr;
	if (pNode == nullptr)
		return;
	
	// Remove edges and redraw the graph
	removeEdges(pNode, false);
	draw();
}

/**
 * Looks up the definition of the current function node.
 * This slot is connected to the "Find Definition" popup menu action.
 */
void GraphWidget::slotFindDef()
{
	GraphNode* pNode;
	QueryViewDlg* pDlg;
	
	// Make sure the menu item is a node
	pNode = qgraphicsitem_cast<GraphNode*>(m_pMenuItem);
	m_pMenuItem = nullptr;
	if (pNode == nullptr)
		return;
	
	// No list without Cscope (the user is told through the handler of BaseTool)
	if (!BaseTool::ensureAvailable(BaseTool::Cscope))
		return;

	// Create a query view dialogue
	pDlg = new QueryViewDlg(QueryViewDlg::DestroyOnSelect, this);
	
	// Display a line when it is selected in the dialogue
	connect(pDlg, &QueryViewDlg::lineRequested, this,
		&GraphWidget::lineRequested);
		
	// Start the query
	pDlg->query(CscopeTool::Definition, pNode->getFunc());
}

/**
 * Deletes a node from the graph (along with all edges connected to this 
 * node).
 * The node removed is the one over which the context menu was invoked.
 * This slot is connected to the "Remove" popup menu action.
 */
void GraphWidget::slotRemoveNode()
{
	GraphNode* pNode;
	
	// Make sure the menu item is a node
	pNode = qgraphicsitem_cast<GraphNode*>(m_pMenuItem);
	m_pMenuItem = nullptr;
	if (pNode == nullptr)
		return;
	
	// Remove all incoming edges
	pNode->removeInEdges();
	
	// Remove the node (also deletes the object and its outgoing edges)
	qCDebug(lcGraph) << "node removed" << pNode->getFunc();
	delete m_dictNodes.take(pNode->getFunc());
	
	// Redraw the graph
	draw();
}

/**
 * Shows the list of calls that is represented by a single multi-call node.
 * This slot handles the "Details..." command of the multi-call node menu.
 */
void GraphWidget::slotMultiCallDetails()
{
	GraphNode* pNode, * pParent;
	bool bCalled;
	
	// Make sure the menu item is a node
	pNode = qgraphicsitem_cast<GraphNode*>(m_pMenuItem);
	m_pMenuItem = nullptr;
	if (pNode == nullptr || !pNode->isMultiCall())
		return;
	
	// No list without Cscope (the user is told through the handler of BaseTool)
	if (!BaseTool::ensureAvailable(BaseTool::Cscope))
		return;

	// Get the required information from the node
	pNode->getFirstNeighbour(pParent, bCalled);
	if (!pParent)
		return;
		
	QueryViewDlg dlg(0, parentWidget());
	
	dlg.query(bCalled ? CscopeTool::Calling : CscopeTool::Called, 
		pParent->getFunc());
	dlg.exec();
}

/**
 * Emits a signal to open an editor at the file and line matching the call
 * information of the current edge.
 * This slot is connected to the "Open Call" popup menu action (for edges).
 */
void GraphWidget::slotOpenCall()
{
	GraphEdge* pEdge;
	
	// Make sure the menu item is an edge
	pEdge = qgraphicsitem_cast<GraphEdge*>(m_pMenuItem);
	m_pMenuItem = nullptr;
	if (pEdge != nullptr && !pEdge->getFile().isEmpty())
		emit lineRequested(pEdge->getFile(), pEdge->getLine());
}
