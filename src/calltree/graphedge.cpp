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

#include <cmath>
#include <QPainter>
#include <QPainterPathStroker>
#include "calltree/graphedge.h"
#include "calltree/graphnode.h"
#include "calltree/graphwidget.h"

/**
 * Class constructor.
 * @param	pHead	The edge's starting point
 * @param	pTail	The edge's end point
 */
GraphEdge::GraphEdge(GraphNode* pHead, GraphNode* pTail) :
	m_pHead(pHead),
	m_pTail(pTail),
	m_arrPoly(4)
{
}

/**
 * Class destructor.
 * The QGraphicsItem destructor removes the edge from its scene.
 */
GraphEdge::~GraphEdge()
{
}

/**
 * Stores the edge's curve and computes its arrow head, its hit area and the
 * bounding rectangle of the head.
 * The hit area is used to find items in the scene. The bounding rectangle
 * defines the tip's region (@see QToolTip).
 * @param	arrCurve	The control points of the edge's spline (3n+1 points,
 *						as given by dot)
 * @param	ai			Used to calculate the arrow head polygon
 */
void GraphEdge::setPoints(const QPolygon& arrCurve, const ArrowInfo& ai)
{
	QPainterPathStroker stroker;
	int i;

	prepareGeometryChange();

	// Store the point array for drawing
	m_arrCurve = arrCurve;

	// A curve needs at least two points for the arrow head
	if (m_arrCurve.size() < 2) {
		m_path = QPainterPath();
		m_shape = QPainterPath();
		m_rcTip = QRect();
		qCWarning(lcGraph) << "edge" << m_pHead->getFunc() << m_pTail->getFunc()
			<< "has" << m_arrCurve.size() << "points";
		return;
	}

	// Calculate the arrowhead's polygon
	makeArrowhead(ai);

	// Build the spline from cubic Bezier segments
	m_path = QPainterPath();
	m_path.moveTo(m_arrCurve[0]);
	for (i = 1; i + 2 < m_arrCurve.size(); i += 3)
		m_path.cubicTo(m_arrCurve[i], m_arrCurve[i + 1], m_arrCurve[i + 2]);

	// The hit area is a stroke around the spline, plus the arrow head (a
	// union: with addPolygon() the overlap would become a hole)
	QPainterPath pathHead;
	pathHead.addPolygon(m_arrPoly);
	pathHead.closeSubpath();
	stroker.setWidth(6);
	m_shape = stroker.createStroke(m_path).united(pathHead);
	
	// Calculate the head's bounding rectangle
	m_rcTip = m_arrPoly.boundingRect();
}

/**
 * Sets the call information associated with this edge.
 * @param	sFile	The call's file path
 * @param	sLine	The call's line number
 * @param	sText	The call's text
 */
void GraphEdge::setCallInfo(const QString& sFile, const QString& sLine,
	const QString& sText)
{
	m_sFile = sFile;
	m_sLine = sLine;
	m_sText = sText;
} 

/**
 * Constructs a tool-tip string for this edge.
 * @return	The tool-tip text
 */
QString GraphEdge::getTip() const
{
	QString sTip;
	
	sTip = m_sText + "<br><i>" + m_sFile + "</i>:" + m_sLine;
	return sTip;
}

/**
 * @return	The bounding rectangle of the edge, including its head
 */
QRectF GraphEdge::boundingRect() const
{
	return m_shape.boundingRect().united(QRectF(m_rcTip)).adjusted(-1, -1, 1, 1);
}

/**
 * @return	The area in which the edge is hit by the mouse
 */
QPainterPath GraphEdge::shape() const
{
	return m_shape;
}

/**
 * Draws the arrow head and the spline.
 * @param	pPainter	Used for drawing the item
 * @param	pOption		Unused
 * @param	pWidget		Unused
 */
void GraphEdge::paint(QPainter* pPainter, const QStyleOptionGraphicsItem* pOption,
	QWidget* pWidget)
{
	Q_UNUSED(pOption);
	Q_UNUSED(pWidget);

	// Draw the polygon
	pPainter->setPen(pen());
	pPainter->setBrush(brush());
	pPainter->drawConvexPolygon(m_arrPoly);
	
	// Draw the Bezier curves
	pPainter->setBrush(Qt::NoBrush);
	pPainter->drawPath(m_path);
}

/**
 * Computes the coordinates of the edge's arrow head, based on its curve.
 * @param	ai	Pre-computed values used for all edges
 */
void GraphEdge::makeArrowhead(const ArrowInfo& ai)
{
	QPoint ptLast, ptPrev;
	double dX1, dY1, dX0, dY0, dX, dY, dDeltaX, dDeltaY, dNormLen;
	
	// The arrowhead follows the line from the second last to the last points
	// in the curve
	ptLast = m_arrCurve[m_arrCurve.size() - 1];
	ptPrev = m_arrCurve[m_arrCurve.size() - 2];
	
	// The first and last points of the polygon are the end of the curve
	m_arrPoly.setPoint(0, ptLast.x(), ptLast.y());
	m_arrPoly.setPoint(3, ptLast.x(), ptLast.y());
	
	// Convert integer points to double precision values
	dX1 = (double)ptLast.x();
	dY1 = (double)ptLast.y();
	dX0 = (double)ptPrev.x();
	dY0 = (double)ptPrev.y();
	
	// The values (x1-x0), (y1-y0) and sqrt(1 + tan(theta)^2) are useful
	dDeltaX = dX1 - dX0;
	dDeltaY = dY1 - dY0;
	
	// The normalised length of the arrow's sides
	dNormLen = ai.m_dLength / sqrt(dDeltaX * dDeltaX + dDeltaY * dDeltaY);
	
	// Compute the other two points
	dX = dX1 - ((dDeltaX - ai.m_dTan * dDeltaY) / ai.m_dSqrt) * dNormLen;
	dY = dY1 - ((dDeltaY + ai.m_dTan * dDeltaX) / ai.m_dSqrt) * dNormLen;
	m_arrPoly.setPoint(1, (int)dX, (int)dY);
	
	dX = dX1 - ((dDeltaX + ai.m_dTan * dDeltaY) / ai.m_dSqrt) * dNormLen;
	dY = dY1 - ((dDeltaY - ai.m_dTan * dDeltaX) / ai.m_dSqrt) * dNormLen;
	m_arrPoly.setPoint(2, (int)dX, (int)dY);
}
