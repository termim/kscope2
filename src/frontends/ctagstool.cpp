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

#include <KLocalizedString>
#include "frontends/ctagstool.h"

QStringList CtagsTool::s_slExtraArgs;
QString CtagsTool::s_sProgramPath = QStringLiteral("ctags");
bool CtagsTool::s_bClassData = false;

/**
 * Class constructor.
 */
CtagsTool::CtagsTool() : BaseTool(CTAGS_RECORD_SIZE)
{
}

/**
 * Class destructor.
 */
CtagsTool::~CtagsTool()
{
}

/**
 * Executes a Ctags process on a source file.
 * @param	sFileName	The full path to the source file
 * @return	true if successful, false otherwise
 */
bool CtagsTool::run(const QString& sFileName)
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
	if (!BaseTool::run("ctags", slArgs)) {
		emit error(getRunError());
		return false;
	}

	// Initialize stdout parsing
	m_state = Name;
	m_delim = Tab;

	return true;
}

/**
 * Sets the ctags executable used by all CtagsTool objects.
 * @param	sPath	The path (or name) of the ctags executable
 */
void CtagsTool::setProgramPath(const QString& sPath)
{
	s_sProgramPath = sPath;
	qCDebug(lcFrontend) << "ctags program:" << sPath;
}

/**
 * Sets whether the program gives the class data, which only Universal Ctags does.
 * @param	bClassData	true if it does, false for another Ctags, or if no program
 *						has passed the check
 */
void CtagsTool::setClassData(bool bClassData)
{
	s_bClassData = bClassData;
	qCDebug(lcFrontend) << "ctags class data:" << bClassData;
}

/**
 * @return	true if the program gives the class data (@see ClassIndex), false
 *			otherwise
 */
bool CtagsTool::hasClassData()
{
	return s_bClassData;
}

/**
 * Splits a command line into arguments using POSIX shell quoting rules, for the
 * per-project Ctags command:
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
QStringList CtagsTool::splitShellArgs(const QString& sArgs)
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
void CtagsTool::setExtraArgs(const QString& sArgs)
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
Frontend::ParseResult CtagsTool::parseStdout(QString& sToken,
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

/**
 * The usual names of Universal Ctags come first, as only it gives the class data.
 * @return	The names of the Ctags program, in the order in which they are looked
 *			up in PATH
 */
QStringList CtagsTool::candidates() const
{
	return { QStringLiteral("ctags-universal"), QStringLiteral("ctags"),
		QStringLiteral("exctags"), QStringLiteral("ctags-exuberant"),
		QStringLiteral("exuberant-ctags") };
}

/**
 * @return	The outcome of the last verify(), with the class data
 */
BaseTool::Result CtagsTool::result() const
{
	Result res = BaseTool::result();

	res.bClassData = res.status == Verified && m_bUniversal;
	return res;
}

/**
 * Checks whether a program behaves like Ctags.
 * @param	sProgram	The path of an existing executable file
 * @param	pReason		Holds the reason (translated) if the check fails
 * @return	true if the program passed, false otherwise
 */
bool CtagsTool::checkProgram(const QString& sProgram, QString* pReason)
{
	QByteArray baOutput;
	int nExit = 0;

	m_bUniversal = false;

	// The exit status of --help does not count, only the output
	if (!runProgram(sProgram, { QStringLiteral("--help") }, QByteArray(), &baOutput,
		&nExit, pReason)) {
		return false;
	}

	// KScope reads the line numbers of the tags (--excmd=n)
	if (!baOutput.contains("--excmd=number")) {
		*pReason = i18n("the output of --help does not list --excmd=number");
		qCWarning(lcFrontend) << sProgram << "--help does not list --excmd=number";
		return false;
	}

	m_bUniversal = baOutput.contains("Universal Ctags");
	qCDebug(lcFrontend) << sProgram << "supports --excmd=number, Universal Ctags:"
		<< m_bUniversal;
	return true;
}
