/***************************************************************************
 *
 * Copyright (C) 2005 Elad Lahav (elad_lahav@users.sourceforge.net)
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
#include <KLocalizedString>
#include "ctagsfrontend.h"

QStringList CtagsFrontend::s_slExtraArgs;
QString CtagsFrontend::s_sProgramPath = QStringLiteral("ctags");

/**
 * Class constructor.
 */
CtagsFrontend::CtagsFrontend() : Frontend(CTAGS_RECORD_SIZE)
{
}

/**
 * Class destructor.
 */
CtagsFrontend::~CtagsFrontend()
{
}

/**
 * Executes a Ctags process on a source file.
 * @param	sFileName	The full path to the source file
 * @return	true if successful, false otherwise
 */
bool CtagsFrontend::run(const QString& sFileName)
{
	QString sPath;
	QStringList slArgs;

	// The executable, as configured by the application
	sPath = s_sProgramPath;

	// Set the command line arguments
	slArgs.append(sPath);
	slArgs.append("--excmd=n");
	slArgs.append("-u"); // don't sort
	slArgs.append("-f");
	slArgs.append("-");
	
	// Per-project command-line arguments
	slArgs += s_slExtraArgs;
	
	slArgs.append(sFileName);

	// Run a new process
	qCDebug(lcFrontend) << "ctags:" << sFileName << "extra args" << s_slExtraArgs;
	if (!Frontend::run("ctags", slArgs)) {
		emit error(getRunError());
		return false;
	}

	// Initialize stdout parsing
	m_state = Name;
	m_delim = Tab;

	return true;
}

/**
 * Tests that the given file path leads to an executable.
 * @param	sPath	The path to check
 * @return	true if the file in the given path exists and has executable
 *			permissions, false otherwise
 */
bool CtagsFrontend::verify(const QString& sPath, QString* pError)
{
	QFileInfo fi(sPath);

	// Backends show no dialogues: the caller presents the message (1.6.2
	// displayed a KMessageBox here)
	if (!fi.exists() || !fi.isFile() || !fi.isExecutable() ||
		fi.fileName().indexOf("ctags", 0, Qt::CaseInsensitive) == -1) {
		if (pError)
			*pError = i18n("Ctags cannot be found in the given path");
		qCDebug(lcFrontend) << "ctags verification failed for" << sPath;
		return false;
	}

	return true;
}

/**
 * Sets the ctags executable used by all CtagsFrontend objects.
 * @param	sPath	The path (or name) of the ctags executable
 */
void CtagsFrontend::setProgramPath(const QString& sPath)
{
	s_sProgramPath = sPath;
	qCDebug(lcFrontend) << "ctags program:" << sPath;
}

/**
 * Splits a command line into arguments using POSIX shell quoting rules, as KDE 3
 * KShell::splitArgs() did for the per-project Ctags command:
 * - unquoted whitespace separates arguments;
 * - '...' is literal;
 * - inside "...", a backslash escapes only ", \, $ and `; it is kept otherwise
 *   (so "[ \t]" stays [ \t]);
 * - outside quotes, a backslash escapes the next character.
 * QProcess::splitCommand() does not treat backslashes as escapes and splits
 * DEF_CTAGS_COMMAND differently, so it cannot be used here.
 * @param	sArgs	The command line
 * @return	The list of arguments
 */
QStringList CtagsFrontend::splitShellArgs(const QString& sArgs)
{
	QStringList slResult;
	QString sCur;
	bool bInArg = false;
	const int nLen = sArgs.length();
	
	for (int i = 0; i < nLen; i++) {
		const QChar c = sArgs.at(i);
		
		if (c == QLatin1Char('\'')) {
			bInArg = true;
			for (i++; i < nLen && sArgs.at(i) != QLatin1Char('\''); i++)
				sCur += sArgs.at(i);
		}
		else if (c == QLatin1Char('"')) {
			bInArg = true;
			for (i++; i < nLen && sArgs.at(i) != QLatin1Char('"'); i++) {
				if (sArgs.at(i) == QLatin1Char('\\') && i + 1 < nLen &&
					QStringLiteral("\"\\$`").contains(sArgs.at(i + 1))) {
					i++;
				}
				sCur += sArgs.at(i);
			}
		}
		else if (c == QLatin1Char('\\')) {
			bInArg = true;
			if (i + 1 < nLen)
				sCur += sArgs.at(++i);
		}
		else if (c.isSpace()) {
			if (bInArg) {
				slResult += sCur;
				sCur.clear();
				bInArg = false;
			}
		}
		else {
			bInArg = true;
			sCur += c;
		}
	}
	
	if (bInArg)
		slResult += sCur;
	
	return slResult;
}

/**
 * Turns the per-project string of additional arguments into a list of 
 * command-line arguments.
 * @param	sArgs	The per-project command string
 */
void CtagsFrontend::setExtraArgs(const QString& sArgs)
{
	s_slExtraArgs = splitShellArgs(sArgs);
	qCDebug(lcFrontend) << "ctags extra args:" << s_slExtraArgs;
}

/**
 * Parses the output of a Ctags process.
 * @param	sToken	The current token read (the token delimiter is determined
 *					by the current state)
 * @param	delim	The delimiter that ends this token
 * @return	A value indicating the way this token should be treated: dropped,
 *			added to the token queue, or finishes a new record
 */
Frontend::ParseResult CtagsFrontend::parseStdout(QString& sToken,
	ParserDelim delim)
{
	ParseResult result = DiscardToken;

	// Handle the token according to the current state
	switch (m_state) {
	case Name:
		if (sToken.left(6) == "ctags:") {
			m_state = Other;
			m_delim = Newline;
			break;
		}

		m_state = File;
		result = AcceptToken;
		break;

	case File:
		m_state = Line;
		result = DiscardToken;
		break;

	case Line:
		sToken = sToken.left(sToken.length() - 2);
		m_state = Type;
		m_delim = All;
		result = AcceptToken;
		break;
		
	case Type:
		if (delim == Newline) {
			m_state = Name;
			m_delim = Tab;
		}
		else {
			m_state = Other;
			m_delim = Newline;
		}
		
		result = RecordReady;
		break;

	case Other:
		m_state = Name;
		m_delim = Tab;
		result = DiscardToken;
		break;

	}

	return result;
}

