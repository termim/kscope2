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

#include <QGraphicsScene>
#include <QPainter>
#include "calltree/graphnode.h"

/**
 * Class constructor.
 * @param	sFunc		The node's function
 * @param	bMultiCall	Whether this node represents multiple calls
 */
GraphNode::GraphNode(const QString& sFunc, bool bMultiCall) :
	m_sFunc(sFunc),
	m_bMultiCall(bMultiCall),
	m_bDfsFlag(false)
{
	// Every node deletes its out-edges only (see ~GraphNode())
}

/**
 * Class destructor.
 * Deletes the outgoing edges, which are owned by this node.
 */
GraphNode::~GraphNode()
{
	qDeleteAll(m_dictOutEdges);
}

/**
 * Finds an edge leaving this node and reaching the given node.
 * If such an edge does not exist, a new one is created. A new edge is added
 * to the node's scene, hidden until the graph is drawn.
 * @param	pTail	The destination node
 * @return	The edge that ends at the given node
 */
GraphEdge* GraphNode::addOutEdge(GraphNode* pTail)
{
	GraphEdge* pEdge;
	
	// Look for the edge
	if ((pEdge = m_dictOutEdges.value(pTail->getFunc())) == NULL) {
		// Create a new edge
		pEdge = new GraphEdge(this, pTail);
		if (scene()) {
			scene()->addItem(pEdge);
			pEdge->hide();
		}
		m_dictOutEdges.insert(pTail->getFunc(), pEdge);
		pTail->m_dictInEdges.insert(m_sFunc, pEdge);
	}
	
	// Return the new/constructed edge
	return pEdge;
}

/**
 * Performs a weak depth-first-search on the graph.
 * The search continues along all edges, both incoming and outgoing.
 */
void GraphNode::dfs()
{
	// Stop if this node is already marked
	if (m_bDfsFlag)
		return;
		
	// Mark the node as visited
	m_bDfsFlag = true;
		
	// Continue along outgoing edges
	for (GraphEdge* pEdge : std::as_const(m_dictOutEdges))
		pEdge->getTail()->dfs();
		
	// Continue along incoming edges
	for (GraphEdge* pEdge : std::as_const(m_dictInEdges))
		pEdge->getHead()->dfs();
}
	
/**
 * Deletes all outgoing edges.
 * The edges are owned by the dictionary (was its auto-delete property).
 */
void GraphNode::removeOutEdges()
{
	qDeleteAll(m_dictOutEdges);
	m_dictOutEdges.clear();
}

/**
 * Deletes all incoming edges.
 * To avoid double deletions, the function lets the head node of the edge remove
 * it.
 */
void GraphNode::removeInEdges()
{
	// Delete edges through their head nodes (which own them)
	for (GraphEdge* pEdge : std::as_const(m_dictInEdges))
		delete pEdge->getHead()->m_dictOutEdges.take(m_sFunc);
	
	// remove edges from the local dictionary (will not delete them)
	m_dictInEdges.clear();
}

/**
 * Returns the first found node connected to this one.
 * This function is used with multi-call nodes for retrieving the parent node.
 * @param	pNode
 * @param	bCalled
 */
void GraphNode::getFirstNeighbour(GraphNode*& pNode, bool& bCalled)
{
	if (!m_dictInEdges.isEmpty()) {
		pNode = m_dictInEdges.constBegin().value()->getHead();
		bCalled = false;
	}
	else if (!m_dictOutEdges.isEmpty()) {
		pNode = m_dictOutEdges.constBegin().value()->getTail();
		bCalled = true;
	}
	else {
		pNode = NULL;
	}
}

/**
 * Modifies the bounding rectangle of the node.
 * @param	rect	The new coordinates to set
 */
void GraphNode::setRect(const QRect& rect)
{
	prepareGeometryChange();
	m_rect = rect;
}

/**
 * @return	The bounding rectangle of the item, including its border
 */
QRectF GraphNode::boundingRect() const
{
	return QRectF(m_rect).adjusted(-1, -1, 1, 1);
}

/**
 * Draws the node: a filled rectangle with the function name in the middle.
 * @param	pPainter	Used for drawing the item
 * @param	pOption		Unused
 * @param	pWidget		Unused
 */
void GraphNode::paint(QPainter* pPainter, const QStyleOptionGraphicsItem* pOption,
	QWidget* pWidget)
{
	Q_UNUSED(pOption);
	Q_UNUSED(pWidget);

	// Draw the rectangle
	pPainter->fillRect(m_rect, brush());
	pPainter->setPen(pen());
	pPainter->setBrush(Qt::NoBrush);
	pPainter->drawRect(m_rect);
	
	// Draw the text
	pPainter->setPen(m_clrText);
	pPainter->setFont(m_font);
	pPainter->drawText(m_rect, Qt::AlignCenter,
		m_bMultiCall ? QStringLiteral("...") : m_sFunc);
}
