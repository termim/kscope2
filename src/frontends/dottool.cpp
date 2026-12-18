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

#include <QFileInfo>
#include <algorithm>
#include <KLocalizedString>
#include "frontends/dottool.h"
#include "frontends/encoder.h"

QString DotTool::s_sProgramPath = QStringLiteral("dot");

/**
 * Class constructor.
 * @param	pGraph	The graph widget on which to draw the output
 */
DotTool::DotTool() : BaseTool(1),
	m_state(Graph),
	m_dDpiX(96.0),
	m_dDpiY(96.0)
{
}

/**
 * Class destructor.
 */
DotTool::~DotTool()
{
}

/**
 * Executes dot on the goven input file.
 * @param	sFile	The path to a temporary file holding the graph's 
 *					description
 * @return	true if successful, false otherwise
 */
bool DotTool::run(const QString& sFile, double dDpiX, double dDpiY)
{
	QString sPath;
	QStringList slArgs;
	
	// Set the horizontal and vertical DPI values (the logical DPI of the
	// caller's widget)
	m_dDpiX = dDpiX;
	m_dDpiY = dDpiY;

	// The executable, as configured by the application
	sPath = s_sProgramPath;
	
	// Set the command line arguments
	slArgs.append(sPath);
	slArgs.append("-Tplain");
	slArgs.append(sFile);
	
	// Run a new process
	qCDebug(lcFrontend) << "dot:" << sFile << "dpi" << m_dDpiX << m_dDpiY;
	if (!BaseTool::run("dot", slArgs)) {
		emit error(getRunError());
		return false;
	}

	// Initialize stdout parsing
	m_state = Graph;
	m_delim = All;
	m_sQuoted.clear();

	return true;
}

/**
 * Tests that the given file path leads to an executable.
 * @param	sPath	The path to check
 * @return	true if the file in the given path exists and has executable
 *			permissions, false otherwise
 */
bool DotTool::verify(const QString& sPath, QString* pError)
{
	QFileInfo fi(sPath);

	// Backends show no dialogues: the caller presents the message
	if (!fi.exists() || !fi.isFile() || !fi.isExecutable() ||
		fi.fileName() != "dot") {
		if (pError)
			*pError = i18n("Dot cannot be found in the given path");
		qCDebug(lcFrontend) << "dot verification failed for" << sPath;
		return false;
	}

	return true;
}

/**
 * Sets the dot executable used by all DotTool objects.
 * @param	sPath	The path (or name) of the dot executable
 */
void DotTool::setProgramPath(const QString& sPath)
{
	s_sProgramPath = sPath;
	qCDebug(lcFrontend) << "dot program:" << sPath;
}

/**
 * Restores a text that dot has put in quotes.
 * dot quotes names that are not identifiers. They may have white space, so
 * that several tokens form one text. Long names are broken into lines.
 * @param	sToken	The current token; holds the text without the quotes if it
 *					is complete
 * @param	delim	The delimiter that ends this token
 * @return	true if the token can be used, false if more tokens are needed
 */
bool DotTool::joinQuoted(QString& sToken, ParserDelim delim)
{
	qsizetype nEnd, i;
	
	if (m_sQuoted.isEmpty() && !sToken.startsWith(QLatin1Char('"')))
		return true;
	
	m_sQuoted += sToken;
	
	// The text ends with a quote that has no backslash of its own
	nEnd = m_sQuoted.size() - 1;
	for (i = nEnd; i > 0 && m_sQuoted.at(i - 1) == QLatin1Char('\\'); i--);
	if (nEnd == 0 || m_sQuoted.at(nEnd) != QLatin1Char('"') ||
		(nEnd - i) % 2 != 0) {
		m_sQuoted += QLatin1Char(delim == Newline ? '\n' :
			(delim == Tab ? '\t' : ' '));
		m_bKeepEmpty = true;
		return false;
	}
	
	sToken = Encoder::unescape(m_sQuoted.mid(1, nEnd - 1));
	m_sQuoted.clear();
	m_bKeepEmpty = false;
	return true;
}

/**
 * Reports output that is not complete.
 * Called when the process has terminated.
 */
void DotTool::finalize()
{
	if (!m_sQuoted.isEmpty())
		qCWarning(lcFrontend) << "dot: output ends inside a name";
}

#define PAD	5

/**
 * Parses the output of a Dot process.
 * @param	sToken	The current token read (the token delimiter is determined
 *					by the current state)
 * @param	delim	The delimiter that ends this token
 * @return	A value indicating the way this token should be treated: dropped,
 *			added to the token queue, or finishes a new record
 */
Frontend::ParseResult DotTool::parseStdout(QString& sToken,
	ParserDelim delim)
{
	ParseResult result = DiscardToken;
	double dVal;
	bool bOK;
	
	// Wait for the end of a quoted text
	if (!joinQuoted(sToken, delim))
		return DiscardToken;
	
	// Handle the token according to the current state
	switch (m_state) {
	case Graph:
		if (sToken == "graph")
			m_state = GraphScale;
		break;

	case GraphScale:
		sToken.toDouble(&bOK);
		if (bOK)
			m_state = GraphWidth;
		break;

	case GraphWidth:
		// Read and transform the graph's width
		dVal = sToken.toDouble(&bOK);
		if (bOK) {
			m_nWidth = (int)(dVal * m_dDpiX) + (PAD * 2);
			m_state = GraphHeight;
		}
		break;

	case GraphHeight:
		// Read and transform the graph's height
		dVal = sToken.toDouble(&bOK);
		if (bOK) {
			m_nHeight = (int)(dVal * m_dDpiY) + (PAD * 2);
			
			// Report the graph's size
			qCDebug(lcFrontend) << "dot: graph size" << m_nWidth << m_nHeight;
			emit graphSize(m_nWidth, m_nHeight);
			
			m_state = NodeEdgeStop;
		}
		break;
		
	case NodeEdgeStop:
		// "node" starts a new node
		// "edge" starts a new edge
		// "stop" ends this graph
		if (sToken == "node") {
			m_state = NodeName;
		}
		else if (sToken == "edge") {
			m_state = EdgeHead;
		}
		else if (sToken == "stop") {
			m_state = Graph;
		}
		break;

	case NodeName:
		// Get a node's name
		m_sNode = sToken;
		m_state = NodeCentreX;
		break;

	case NodeCentreX:
		// Read and transform the node's centre location (X coordinate)
		dVal = sToken.toDouble(&bOK);
		if (bOK) {
			m_nXpos = (int)(dVal * m_dDpiX) + PAD;
			m_state = NodeCentreY;
		}
		break;

	case NodeCentreY:
		// Read and transform the node's centre location (Y coordinate)
		dVal = sToken.toDouble(&bOK);
		if (bOK) {
			m_nYpos = (int)(dVal * m_dDpiY) + PAD;
			m_state = NodeWidth;
		}
		break;

	case NodeWidth:
		// Read and transform the node's width
		dVal = sToken.toDouble(&bOK);
		if (bOK) {
			m_nWidth = (int)(dVal * m_dDpiX);
			m_state = NodeHeight;
		}
		break;

	case NodeHeight:
		// Read and transform the node's height
		dVal = sToken.toDouble(&bOK);
		if (bOK) {
			m_nHeight = (int)(dVal * m_dDpiY);
			
			// Create the bounding rectangle of the node
			QRect rect;
			rect.setX(m_nXpos - (m_nWidth / 2));
			rect.setY(m_nYpos - (m_nHeight / 2));
			rect.setWidth(m_nWidth);
			rect.setHeight(m_nHeight);
			
			// Report the node
			emit nodeReady(m_sNode, rect);
			
			m_state = EndNodeEdge;
		}
		break;

	case EdgeHead:
		// Get the edge's head node
		m_sEdgeHead = sToken;
		m_state = EdgeTail;
		break;

	case EdgeTail:
		// Get the edge's tail node
		m_sEdgeTail = sToken;
		m_state = EdgeCurveSize;
		break;

	case EdgeCurveSize:
		// Get the number of control points in the edge's spline
		m_nCurveSize = sToken.toInt(&bOK);
		if (bOK) {
			m_arrCurve.resize(m_nCurveSize);
			m_nCurveCount = 0;
			m_state = EdgeCurveX;
		}
		break;

	case EdgeCurveX:
		// Read and a control point (X coordinate)
		dVal = sToken.toDouble(&bOK);
		if (bOK) {
			m_nXpos = (int)(dVal * m_dDpiX) + PAD;
			m_state = EdgeCurveY;
		}
		break;

	case EdgeCurveY:
		// Read and a control point (Y coordinate)
		dVal = sToken.toDouble(&bOK);
		if (bOK) {
			m_nYpos = (int)(dVal * m_dDpiY) + PAD;
			
			// Add the control point to the spline array
			m_arrCurve.setPoint(m_nCurveCount++, m_nXpos, m_nYpos);
			
			// Check if this is the last control point
			if (m_nCurveCount == m_nCurveSize) {
				// Report the edge (QPolygon is implicitly shared; the next
				// resize() detaches)
				emit edgeReady(m_sEdgeHead, m_sEdgeTail, m_arrCurve);
				
				m_state = EndNodeEdge;
			}
			else {
				// Another control point available
				m_state = EdgeCurveX;
			}
		}
		break;
		
	case EndNodeEdge:
		// Discard everything else on a node or edge line
		if (delim == Newline)
			m_state = NodeEdgeStop;
		break;
	}

	return result;
}

/**
 * @return	The names of the Dot program, in the order in which they are looked
 *			up in PATH
 */
QStringList DotTool::candidates() const
{
	return { QStringLiteral("dot") };
}

/**
 * Checks whether a program behaves like Dot.
 * @param	sProgram	The path of an existing executable file
 * @param	pReason		Holds the reason (translated) if the check fails
 * @return	true if the program passed, false otherwise
 */
bool DotTool::checkProgram(const QString& sProgram, QString* pReason)
{
	QByteArray baOutput;
	int nExit = 0;

	// Lay out a small graph in the format KScope reads
	if (!runProgram(sProgram, { QStringLiteral("-Tplain") },
		QByteArrayLiteral("digraph G {Hello->World}\n"), &baOutput, &nExit, pReason)) {
		return false;
	}

	if (nExit != 0) {
		*pReason = i18n("-Tplain ended with exit code %1", nExit);
		qCWarning(lcFrontend) << sProgram << "-Tplain exit code" << nExit;
		return false;
	}

	// Warnings of dot come on the error channel, which is read together with the
	// output, so the graph line need not be the first one
	const QList<QByteArray> lines = baOutput.split('\n');
	const bool bGraph = std::any_of(lines.cbegin(), lines.cend(),
		[](const QByteArray& baLine) { return baLine.startsWith("graph "); });
	if (!bGraph) {
		*pReason = i18n("the output of -Tplain has no line that starts with \"graph\"");
		qCWarning(lcFrontend) << sProgram << "-Tplain gave no plain graph";
		return false;
	}

	qCDebug(lcFrontend) << sProgram << "lays out plain graphs";
	return true;
}
