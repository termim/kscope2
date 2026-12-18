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


#include <QDir>
#include <QFileInfo>
#include <KLocalizedString>
#include "frontends/frontend.h"

Q_LOGGING_CATEGORY(lcFrontend, "kscope.frontend", QtInfoMsg)
Q_LOGGING_CATEGORY(lcFrontendRecords, "kscope.frontend.records", QtInfoMsg)

/**
 * Class constructor.
 * @param	nRecordSize	The number of fields in each record
 * @param	bAutoDelete	(Optional) true to delete the object when the process
 *						terminates, false (default) otherwise
 */
Frontend::Frontend(uint nRecordSize, bool bAutoDelete) : QProcess(),
	m_nRecords(0),
	m_pHeadToken(nullptr),
	m_pTailToken(nullptr),
	m_pCurToken(nullptr),
	m_delim(All),
	m_bAutoDelete(bAutoDelete),
	m_bInToken(false),
	m_nRecordSize(nRecordSize),
	m_bKilled(false),
	m_bUseShell(false)
{
	// Parse data on the standard output
	connect(this, &QProcess::readyReadStandardOutput, this,
		&Frontend::slotReadStdout);

	// Parse data on the standard error
	connect(this, &QProcess::readyReadStandardError, this,
		&Frontend::slotReadStderr);
		
	// Clean up when the process exits (QProcess::finished, not the
	// finished(uint) signal declared by this class)
	connect(this, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
		this, &Frontend::slotProcessExit);
}

/**
 * Class destructor.
 */
Frontend::~Frontend()
{
	// Stop a process that is still running: ~QProcess would otherwise
	// report its end to the slots of this object, which no longer exists
	disconnect(this, nullptr, this, nullptr);
	if (state() != QProcess::NotRunning) {
		qCDebug(lcFrontend) << "stopping" << program() << "on destruction";
		QProcess::kill();
		waitForFinished(1000);
	}

	// Delete all pending tokens
	while (m_pHeadToken)
		removeToken();
}

/**
 * Executes the back-end process.
 * The first element of the argument list is the program to execute; the name is
 * only used in error messages.
 * @param	sName		The name of the process, for error messages
 * @param	slArgs		The program and its command-line arguments
 * @param	sWorkDir	(Optional) working directory
 * @param	bBlock		(Optional) true to block, false otherwise
 * @return	true if the process was executed successfully, false otherwise
 */
bool Frontend::run(const QString& sName, const QStringList& slArgs, 
	const QString& sWorkDir, bool bBlock)
{
	// Cannot start if another controlled process is currently running
	if (isRunning()) {
		m_sError = i18n("Cannot restart while another process is still "
			"running");
		qCWarning(lcFrontend) << sName << "not started:" << m_sError;
		return false;
	}

	if (slArgs.isEmpty()) {
		m_sError = sName + i18n(": Failed to start process");
		qCWarning(lcFrontend) << sName << "not started: empty argument list";
		return false;
	}

	// Reset variables
	m_nRecords = 0;
	m_bKilled = false;
	m_bInToken = false;
	m_bKeepEmpty = false;
	m_baToken.clear();
	
	// Setup the command line
	if (m_bUseShell) {
		// The arguments are joined with spaces, without quoting
		setProgram(QStringLiteral("/bin/sh"));
		setArguments({ QStringLiteral("-c"), slArgs.join(QLatin1Char(' ')) });
	}
	else {
		setProgram(slArgs.first());
		setArguments(slArgs.mid(1));
	}
	
	// Set the working directory, if requested
	if (!sWorkDir.isEmpty())
		setWorkingDirectory(sWorkDir);

	qCDebug(lcFrontend) << "starting" << sName << "program" << program()
		<< "arguments" << arguments() << "workdir" << workingDirectory()
		<< (bBlock ? "(blocking)" : "");

	// Execute the child process
	start();
	if (!waitForStarted(-1)) {
		m_sError = sName + i18n(": Failed to start process");
		qCWarning(lcFrontend) << sName << "failed to start:" << errorString();
		return false;
	}
	
	// Blocking mode: return only after the process has exited (and its output
	// has been parsed)
	if (bBlock)
		waitForFinished(-1);
	
	m_sError = i18n("No error");
	return true;
}

/**
 * Kills the process, and emits the aborted() signal.
 * This function should not be called unless the process is known to be
 * running.
 */
void Frontend::kill()
{
	qCDebug(lcFrontend) << "killing" << program();
	m_bKilled = true;
	QProcess::kill();
	
	emit aborted();
}

/**
 * Appends a token to the end of the token list.
 * @param	pToken	The token to add
 */
void Frontend::addToken(FrontendToken* pToken)
{
	// Check if this is the firt token
	if (m_pHeadToken == nullptr) {
		m_pHeadToken = pToken;
		m_pTailToken = pToken;
	}
	else {
		// Not the first token, append and reset the tail token
		m_pTailToken->m_pNext = pToken;
		m_pTailToken = pToken;
	}
}

/**
 * Removes and deletes the token at the head of the token list.
 */
void Frontend::removeToken()
{
	FrontendToken* pToken;
	
	if (m_pHeadToken == nullptr)
		return;

	pToken = m_pHeadToken;
	m_pHeadToken = m_pHeadToken->m_pNext;
	delete pToken;

	if (m_pHeadToken == nullptr)
		m_pTailToken = nullptr;	
}

/**
 * Removes a complete record from the head of the token list.
 */
void Frontend::removeRecord()
{
	uint i;

	for (i = 0; (i < m_nRecordSize) && (m_pHeadToken != nullptr); i++)
		removeToken();
}

/**
 * Extracts a delimited token from the given buffer.
 * Leading whitespace is skipped, unless m_bKeepIndent or m_bKeepEmpty is set.
 * Whitespace characters that are not part of the current delimiter set belong
 * to the token. The bytes of an
 * unfinished token are kept until a delimiter arrives, so a token may span any
 * number of output chunks; it is decoded only when complete.
 * @param	pBuf		The buffer to read from; advanced past the consumed bytes
 * @param	nSize		The number of bytes left; reduced accordingly
 * @param	sResult		Holds the decoded token, if one was completed
 * @param	delim		Holds the delimiter that ended the token
 * @return	true if a complete token was found, false if the buffer ended first
 */
bool Frontend::tokenize(const char*& pBuf, qsizetype& nSize, QString& sResult,
	ParserDelim& delim)
{
	bool bDelim, bWhiteSpace;
	
	while (nSize > 0) {
		const char c = *pBuf;
		pBuf++;
		nSize--;
		
		// Test if this is a delimiter character
		switch (c) {
		case '\n':
			bDelim = ((m_delim & Newline) != 0);
			bWhiteSpace = true;
			delim = Newline;
			break;

		case ' ':
			bDelim = ((m_delim & Space) != 0);
			bWhiteSpace = true;
			delim = Space;
			break;

		case '\t':
			bDelim = ((m_delim & Tab) != 0);
			bWhiteSpace = true;
			delim = Tab;
			break;

		default:
			bDelim = false;
			bWhiteSpace = false;
		}

		if ((m_bInToken || m_bKeepEmpty) && bDelim) {
			// The token is complete
			m_bInToken = false;
			sResult = QString::fromLocal8Bit(m_baToken);
			m_baToken.clear();
			return true;
		}
		
		if (!m_bInToken && bWhiteSpace && (bDelim || !m_bKeepIndent))
			continue; // skip whitespace between tokens
		
		m_bInToken = true;
		m_baToken.append(c);
	}

	sResult = QString();
	return false;
}

/**
 * Handles text sent by the back-end process to the standard error stream.
 * By default, this method emits the error() signal with the given text.
 * @param	sText	The text sent to the standard error stream
 */
void Frontend::parseStderr(const QString& sText)
{
	emit error(sText);
}

/**
 * Called when the process exits: finalizes parsing, reports the number of
 * records and deletes the object if it was created with bAutoDelete.
 */
void Frontend::slotProcessExit()
{
	qCDebug(lcFrontend) << program() << "exited, code" << exitCode()
		<< "status" << exitStatus() << "records" << m_nRecords
		<< (m_bKilled ? "(killed)" : "");

	// Allow specialised clean-up by inheriting classes
	finalize();
	
	// Signal the process has terminated
	emit finished(m_nRecords);
	
	// Delete the object, if required (later: we are inside a QProcess signal)
	if (m_bAutoDelete)
		deleteLater();
}

/**
 * Parses the given standard-output bytes into tokens and records.
 * Separated from the process so that tests can feed fixture output.
 * @param	baData	A chunk of the process' standard output
 */
void Frontend::feedStdout(const QByteArray& baData)
{
	const char* pBuf = baData.constData();
	qsizetype nSize = baData.size();
	QString sToken;
	ParserDelim delim = Newline;
	
	// Do nothing if waiting for process to die
	if (m_bKilled)
		return;
	
	// Iterate over the given buffer
	while (nSize > 0) {
		// Extract text until the requested delimiter; wait for more output
		// if the buffer ends first
		if (!tokenize(pBuf, nSize, sToken, delim))
			return;

		// Create a new token for the completed text
		m_pCurToken = new FrontendToken();
		m_pCurToken->m_sData = sToken;

		// Call the process-specific parser function
		switch (parseStdout(m_pCurToken->m_sData, delim)) {
		case DiscardToken:
			// Token should not be saved
			delete m_pCurToken;
			break;

		case AcceptToken:
			// Store token in linked list
			addToken(m_pCurToken);
			break;

		case RecordReady:
			// Store token, and notify the target object that an entry can
			// be read
			m_nRecords++;
			addToken(m_pCurToken);
			qCDebug(lcFrontendRecords) << "record" << m_nRecords;
			emit dataReady(m_pHeadToken);

			// Delete all tokens in the entry
			removeRecord();
			break;
			
		case Abort:
			delete m_pCurToken;
			m_pCurToken = nullptr;
			kill();
			return;
		}

		m_pCurToken = nullptr;
	}
}

/**
 * Parses the given standard-error bytes (decoded with the locale's encoding).
 * @param	baData	A chunk of the process' standard error
 */
void Frontend::feedStderr(const QByteArray& baData)
{
	// Do nothing if waiting for process to die
	if (m_bKilled)
		return;

	parseStderr(QString::fromLocal8Bit(baData));
}

/**
 * Reads data written on the standard output by the controlled process.
 */
void Frontend::slotReadStdout()
{
	feedStdout(readAllStandardOutput());
}

/**
 * Reads data written on the standard error by the controlled process.
 */
void Frontend::slotReadStderr()
{
	feedStderr(readAllStandardError());
}
