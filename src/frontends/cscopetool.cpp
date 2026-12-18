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

#include <QFileInfo>
#include <QRegularExpression>
#include <KLocalizedString>
#include "frontends/cscopetool.h"
#include "frontends/configfrontend.h"

#define BUILD_STR		"Building symbol database %d of %d"
#define SEARCH_STR		"Search %d of %d"
#define INV_STR			"Possible references retrieved %d of %d"
#define REGEXP_STR		"Symbols matched %d of %d"
#define SEARCHEND_STR	"%d lines"
#define NOTFOUND_STR	"cscope: cannot find file "

QString CscopeTool::s_sProjPath;
uint CscopeTool::s_nProjArgs;
uint CscopeTool::s_nSupArgs;
QString CscopeTool::s_sProgramPath = QStringLiteral("cscope");

/**
 * Class constructor.
 * @param	bAutoDelete	true to delete the object once the process has
 *						terminated, false otherwise
 */
CscopeTool::CscopeTool(bool bAutoDelete) : 
	BaseTool(CSCOPE_RECORD_SIZE, bAutoDelete),
	m_state(Unknown),
	m_sErrMsg(""),
	m_bRebuildOnExit(false)
{
}

/**
 * Class destructor.
 */
CscopeTool::~CscopeTool()
{
}

/**
 * Executes a Cscope process using the given command line arguments.
 * The full path to the Cscope executable should be set in the "Path" key
 * under the "Cscope" group.
 * @param	slArgs	Command line arguments for Cscope
 * @return	true if successful, false otherwise
 */
bool CscopeTool::run(const QStringList& slArgs)
{
	QStringList slCmdLine;

	// Set the command line arguments
	slCmdLine.append(s_sProgramPath);
	slCmdLine += slArgs;
	
	// Use verbose mode, if supported
	if (s_nSupArgs & VerboseOut)
		slCmdLine << "-v";
		
	// Project-specific options
	if (s_nProjArgs & Kernel)
		slCmdLine << "-k";
	if (s_nProjArgs & InvIndex)
		slCmdLine << "-q";
	if (s_nProjArgs & NoCompression)
		slCmdLine << "-c";
	if (s_nProjArgs & s_nSupArgs & SlowPathDef)
		slCmdLine << "-D";
		
	// Run a new process
	// A refused run (cscope not available) is not an aborted one
	if (!BaseTool::run("cscope", slCmdLine, s_sProjPath)) {
		if (isAvailable(Cscope))
			emit aborted();
		return false;
	}

	return true;
}

/**
 * Executes a Cscope query.
 * A query is composed of a numeric type and a query text, which are written
 * to the stndard input of the currently running Cscope process.
 * @param	nType		The type of query to run
 * @param	sText		The query's text
 * @param	bCase		true for case-sensitive queries, false otherwise
 * @param	nMaxRecords	The maximal number of records to return (abort if this
 *						number is exceeded)
 */
void CscopeTool::query(uint nType, const QString& sText, bool bCase, 
	uint nMaxRecords)
{
	QString sQuery;
	QStringList slArgs;
	
	// Not available: no process, no parser, no progress; the callers go back to
	// idle through the usual finished() (delivered later, as for a real query)
	if (refuseUnavailable()) {
		qCDebug(lcFrontend) << "cscope query refused:" << sText;
		QMetaObject::invokeMethod(this, [this]() { emit finished(0); },
			Qt::QueuedConnection);
		return;
	}

	m_nMaxRecords = nMaxRecords;
	
	// Create the Cscope command line
	slArgs.append(QString("-L") + QString::number(nType));
	slArgs.append(sText);
	slArgs.append("-d");
	if (!bCase)
		slArgs.append("-C");
		
	run(slArgs);
	
	// Initialise stdout parsing
	m_state = SearchSymbol;
	m_delim = WSpace;

	emit progress(0, 1);
}

/**
 * Rebuilds the symbol database of the current project.
 */
void CscopeTool::rebuild()
{
	QStringList slArgs;
	
	// Not available: no process and no progress()
	if (refuseUnavailable()) {
		qCDebug(lcFrontend) << "cscope build refused";
		return;
	}

	// If a process is already running, kill it start a new one
	if (isRunning()) {
		m_bRebuildOnExit = true;
		kill();
		return;
	}
	
	// A killed process may have left an unfinished line
	m_sErrMsg.clear();
	
	// Run the database building process
	slArgs.append("-b");
	run(slArgs);
	
	// Initialise output parsing
	m_state = BuildStart;
	m_delim = Newline;
	
	emit progress(0, 1);
}

/**
 * Sets default parameters for all CscopeTool projects based on the
 * current project.
 * @param	sProjPath	The full path of the project's directory
 * @param	nArgs		Project-specific command-line arguments
 */
void CscopeTool::init(const QString& sProjPath, uint nArgs)
{
	s_sProjPath = sProjPath;
	s_nProjArgs = nArgs;
}

/**
 * Stops a Cscope action.
 */
void CscopeTool::slotCancel()
{
	kill();
}

/**
 * Parses the output of a Cscope process.
 * Implements a state machine, where states correspond to the output of the
 * controlled Cscope process.
 * @param	sToken	The current token read (the token delimiter is determined
 *					by the current state)
 * @return	A value indicating the way this token should be treated: dropped,
 *			added to the token queue, or finishes a new record
 */
Frontend::ParseResult CscopeTool::parseStdout(QString& sToken,
	ParserDelim /* ignored */)
{
	int nFiles, nTotal, nRecords;
	ParseResult result = DiscardToken;
	ParserState stPrev;
	
	// Remember previous state
	stPrev = m_state;
	
	// Handle the token according to the current state
	switch (m_state) {
	case BuildStart:
		if (sToken == "Building cross-reference...") {
			m_state = BuildSymbol;
			m_delim = WSpace;
		}
		else if (sToken == "Building inverted index...") {
			emit buildInvIndex();
		}
		
		result = DiscardToken;
		break;

	case BuildSymbol:
		// A single angle bracket is the prefix of a progress indication,
		// while double brackets is Cscope's prompt for a new query
		if (sToken == ">") {
			m_state = Building;
			m_delim = Newline;
		}

		result = DiscardToken;
		break;

	case Building:
		// Try to get building progress
		if (sscanf(sToken.toLatin1().constData(), BUILD_STR, &nFiles, &nTotal) == 2) {
			emit progress(nFiles, nTotal);
			
			// Check for last progress message
			if (nFiles == nTotal) {
				m_state = BuildStart;
				m_delim = Newline;
				
				result = DiscardToken;
				break;
			}
		}

		// Wait for another progress line or the "ready" symbol
		m_state = BuildSymbol;
		m_delim = WSpace;

		result = DiscardToken;
		break;

	case SearchSymbol:
		// Check for more search progress, or the end of the search,
		// designated by a line in the format of "cscope: X lines"
		if (sToken == ">") {
			m_state = Searching;
			m_delim = Newline;
			result = DiscardToken;
			break;
		}
		else if (sToken == "cscope:") {
			m_state = SearchEnd;
			m_delim = Newline;
			result = DiscardToken;
			break;
		}

	case File:
		// Is this the first entry? If so, signal that the query is complete
		if (stPrev != LineText)
			emit progress(1, 1);

		// Treat the token as the name of the file in this record
		m_state = Func;
		result = AcceptToken;
		break;

	case Searching:
		// Try to get the search progress value (ignore other messages)
		if ((sscanf(sToken.toLatin1().constData(), SEARCH_STR, &nFiles, &nTotal) == 2) ||
			(sscanf(sToken.toLatin1().constData(), INV_STR, &nFiles, &nTotal) == 2) ||
			(sscanf(sToken.toLatin1().constData(), REGEXP_STR, &nFiles, &nTotal) == 2)) {
			emit progress(nFiles, nTotal);
		}

		m_state = SearchSymbol;
		m_delim = WSpace;
		result = DiscardToken;
		break;

	case SearchEnd:
		// Get the number of results found in this search
		if ((sscanf(sToken.toLatin1().constData(), SEARCHEND_STR, &nRecords) == 1) &&
			(m_nMaxRecords > 0) &&
			(nRecords > m_nMaxRecords)) {
			result = Abort;
		}
		else {
			m_state = File;
			m_delim = WSpace;
			result = DiscardToken;
		}
		
		break;
		
	case Func:
		// Treat the token as the name of the function in this record
		if (sToken.toInt()) {
			// In case of a global definition, there is no function name, and
			// instead the line number is given immediately
			m_state = LineText;
			m_delim = Newline;
		}
		else {
			// Not a number, it is the name of the function
			m_state = Line;
		}
		
		result = AcceptToken;
		break;

	case Line:
		// Treat the token as the line number in this record
		m_state = LineText;
		m_delim = Newline;
		result = AcceptToken;
		break;

	case LineText:
		// Treat the token as the text of this record, and report a new
		// record
		m_state = File;
		m_delim = WSpace;
		result = RecordReady;
		break;

	default:
		// Do nothing (prevents a compilation warning for unused enum values)
		break;
	}

	return result;
}

/**
 * Gives the message of Cscope about a file that it cannot open, as parseStderr()
 * recognises it.
 * @param	sPath	The path of the file
 * @return	The message, without a line break
 */
QString CscopeTool::notFoundMessage(const QString& sPath)
{
	return QLatin1String(NOTFOUND_STR) + sPath;
}

/**
 * Handles Cscope messages sent to the standard error stream.
 * Files that were not found are reported by fileNotFound(), one at a time, and all
 * other lines together by error().
 * @param	sText	The error message text
 */
void CscopeTool::parseStderr(const QString& sText)
{
	// Wait for a complete line to arrive
	m_sErrMsg += sText;
	if (!sText.endsWith("\n"))
		return;
	
	// Reset the text accumulator
	QStringList slLines = m_sErrMsg.chopped(1).split('\n');
	m_sErrMsg.clear();
	
	// The path is the rest of the line, as it may contain spaces
	const QLatin1String sPrefix(NOTFOUND_STR);
	QStringList slNotFound;
	slLines.removeIf([&](const QString& sLine) {
		if (!sLine.startsWith(sPrefix))
			return false;
		
		slNotFound.append(sLine.mid(sPrefix.size()));
		return true;
	});
	
	if (!slNotFound.isEmpty()) {
		qCDebug(lcFrontend) << "files not found by cscope:"
			<< slNotFound.count();
	}
	for (const QString& sPath : std::as_const(slNotFound))
		emit fileNotFound(sPath);
	
	// Display the other messages
	const QString sMsg = slLines.join('\n');
	if (!sMsg.trimmed().isEmpty())
		emit error(sMsg);
}

/**
 * Called when the underlying process exits.
 * Checks if the rebuild flag was raised, and if so restarts the building
 * process.
 */
void CscopeTool::finalize()
{
	// Reset the parser state machine
	m_state = Unknown;
	
	// Restart the building process, if required
	if (m_bRebuildOnExit) {
		m_bRebuildOnExit = false;
		rebuild();
	}
}

/**
 * Checks the given cscope executable with the kscope_config script and reports
 * the supported options through done(), or notRun() if the script cannot be run.
 * The object deletes itself after either signal, which is never emitted before
 * this function returns.
 * @param	sCscopePath	The cscope executable to verify
 */
void CscopeVerifier::verify(const QString& sCscopePath)
{
	ConfigFrontend* pConf;
	 
	qCDebug(lcFrontend) << "verifying cscope:" << sCscopePath;
	pConf = new ConfigFrontend(true);
	connect(pConf, SIGNAL(result(uint, const QString&)), this,
		SLOT(slotConfigResult(uint, const QString&)));
	connect(pConf, SIGNAL(finished(uint)), this, SLOT(slotFinished()));
	
	if (!pConf->run(sCscopePath, "", "", true)) {
		// A process that did not start never finishes, so the front-end does
		// not delete itself
		delete pConf;
		QMetaObject::invokeMethod(this, &CscopeVerifier::slotNotRun,
			Qt::QueuedConnection);
	}
}

void CscopeVerifier::slotConfigResult(uint nType, const QString& sResult)
{
	switch (nType) {
	case ConfigFrontend::CscopeVerbose:
		if (sResult == "Yes")
			m_nArgs |= CscopeTool::VerboseOut;
		break;
	
	case ConfigFrontend::CscopeSlowPath:
		if (sResult == "Yes")
			m_nArgs |= CscopeTool::SlowPathDef;
			
		// If we got this far, then Cscope is configured properly
		m_bResult = true;
		break;
	}
}

void CscopeVerifier::slotFinished()
{
	qCDebug(lcFrontend) << "cscope verification"
		<< (m_bResult ? "passed" : "failed") << "args" << m_nArgs;
	emit done(m_bResult, m_nArgs);
	deleteLater();
}

/**
 * Reports that the script could not be run.
 */
void CscopeVerifier::slotNotRun()
{
	qCWarning(lcFrontend) << "cscope not verified: kscope_config cannot be run";
	emit notRun();
	deleteLater();
}

/**
 * Sets the cscope executable used by all CscopeTool objects.
 * @param	sPath	The path (or name) of the cscope executable
 */
void CscopeTool::setProgramPath(const QString& sPath)
{
	s_sProgramPath = sPath;
	qCDebug(lcFrontend) << "cscope program:" << sPath;
}

/**
 * @return	The names of the Cscope program, in the order in which they are looked
 *			up in PATH
 */
QStringList CscopeTool::candidates() const
{
	return { QStringLiteral("cscope") };
}

/**
 * Checks whether a program behaves like Cscope.
 * @param	sProgram	The path of an existing executable file
 * @param	pReason		Holds the reason (translated) if the check fails
 * @return	true if the program passed, false otherwise
 */
bool CscopeTool::checkProgram(const QString& sProgram, QString* pReason)
{
	static const QRegularExpression reVersion(QStringLiteral("version\\s+(\\d+\\.\\d+)"));
	static const QRegularExpression reVerbose(QStringLiteral("^[ \\t]*-v(\\s|$)"),
		QRegularExpression::MultilineOption);
	static const QRegularExpression reSlowPath(QStringLiteral("^[ \\t]*-D(\\s|$)"),
		QRegularExpression::MultilineOption);
	QByteArray baOutput;
	int nExit = 0;

	m_sVersion.clear();
	m_bVerbose = false;
	m_bSlowPath = false;

	// The exit status of -V and -h does not count (cscope 15.9 exits with 1 after
	// -h), only the output
	if (!runProgram(sProgram, { QStringLiteral("-V") }, QByteArray(), &baOutput,
		&nExit, pReason)) {
		return false;
	}

	const QRegularExpressionMatch match =
		reVersion.match(QString::fromLocal8Bit(baOutput));
	if (!match.hasMatch()) {
		*pReason = i18n("the output of -V has no version");
		qCWarning(lcFrontend) << sProgram << "-V gave no version";
		return false;
	}
	m_sVersion = match.captured(1);

	if (!runProgram(sProgram, { QStringLiteral("-h") }, QByteArray(), &baOutput,
		&nExit, pReason)) {
		return false;
	}

	const QString sHelp = QString::fromLocal8Bit(baOutput);
	m_bVerbose = sHelp.contains(reVerbose);
	m_bSlowPath = sHelp.contains(reSlowPath);
	qCDebug(lcFrontend) << sProgram << "version" << m_sVersion << "-v" << m_bVerbose
		<< "-D" << m_bSlowPath;
	return true;
}

/**
 * @return	The outcome of the last verify(), with the options that the program
 *			supports
 */
BaseTool::Result CscopeTool::result() const
{
	Result res = BaseTool::result();

	res.nSupArgs = supArgs();
	return res;
}

/**
 * Gives the supported optional arguments found by the last verify(), for
 * setSupArgs().
 * @return	A combination of VerboseOut and SlowPathDef
 */
uint CscopeTool::supArgs() const
{
	uint nArgs = 0;

	if (m_bVerbose)
		nArgs |= VerboseOut;
	if (m_bSlowPath)
		nArgs |= SlowPathDef;
	return nArgs;
}
