/***************************************************************************
 *
 * Copyright (C) 2006 Elad Lahav (elad_lahav@users.sf.net)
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AS IS'' AND ANY EXPRESS OR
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
#ifndef DOTTOOL_H
#define DOTTOOL_H

#include <QPolygon>
#include <QRect>
#include "frontends/basetool.h"

/**
 * Front-end for executing graphviz's command-line tool.
 * This tool accepts the description of a graph in the 'dot' language, and
 * outputs a set of drawing instructions for the graph.
 * @author Elad Lahav
 */
class DotTool : public BaseTool
{
	Q_OBJECT

public:
	DotTool();
	~DotTool();

	bool run(const QString&, double dDpiX, double dDpiY);
	
	static bool verify(const QString&, QString* pError = nullptr);
	using BaseTool::verify;
	static void setProgramPath(const QString&);

	Kind kind() const override { return Dot; }
	QStringList candidates() const override;
	
signals:
	/**
	 * Emitted when the size of the laid-out graph is known.
	 * @param	nWidth	The width, in pixels (including padding)
	 * @param	nHeight	The height, in pixels (including padding)
	 */
	void graphSize(int nWidth, int nHeight);
	
	/**
	 * Emitted for every node of the laid-out graph.
	 * @param	sNode	The node's (function's) name
	 * @param	rect	The node's bounding rectangle, in pixels
	 */
	void nodeReady(const QString& sNode, const QRect& rect);
	
	/**
	 * Emitted for every edge of the laid-out graph.
	 * @param	sHead	The calling function
	 * @param	sTail	The called function
	 * @param	curve	The spline control points, in pixels
	 */
	void edgeReady(const QString& sHead, const QString& sTail,
		const QPolygon& curve);
	
protected:
	virtual ParseResult parseStdout(QString&, ParserDelim);
	virtual void finalize();
	bool checkProgram(const QString& sProgram, QString* pReason) override;

private:
	/** The dot executable (set by the application from its configuration). */
	static QString s_sProgramPath;
	
	/** Parser values carried between tokens. */
	int m_nWidth = 0, m_nHeight = 0, m_nXpos = 0, m_nYpos = 0;
	int m_nCurveSize = 0, m_nCurveCount = 0;
	QPolygon m_arrCurve;
	QString m_sNode, m_sEdgeHead, m_sEdgeTail;
	
	/** The beginning of a quoted text whose end was not read yet. */
	QString m_sQuoted;
	
	/** State values for the parser state machine. */
	enum ParserState { Graph, GraphScale, GraphWidth, GraphHeight,
		NodeEdgeStop, NodeName, NodeCentreX, NodeCentreY, NodeWidth, NodeHeight,
		EdgeHead, EdgeTail, EdgeCurveSize, EdgeCurveX, EdgeCurveY,
		EndNodeEdge };
	
	/** The current state of the parser state machine. */
	ParserState m_state;
	
	/** The horizontal DPI value of the graph widget. */
	double m_dDpiX;
	
	/** The vertical DPI value of the graph widget. */
	double m_dDpiY;
	
	bool joinQuoted(QString&, ParserDelim);
};

#endif
