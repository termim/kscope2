/***************************************************************************
 *
 * Copyright (C) 2006 Elad Lahav (elad_lahav@users.sourceforge.net)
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

#include <QRegularExpression>
#include "frontends/makefrontend.h"

// TODO:
// This should probably be configurable on a per-project basis.
#define PATH_ELEM "[a-zA-Z0-9_\\.\\-]+"

#define RE_FILE_LINE \
	"((?:\\/)?(?:" PATH_ELEM "\\/)*" PATH_ELEM "):([0-9]+)(:[0-9]+)?: (.*)"
// make < 4.0 quotes the directory as `dir', make >= 4.0 as 'dir': accept both
#define RE_ENTER_DIR \
	"Entering directory " \
	"[`']((\\/)?(" PATH_ELEM "\\/)*" PATH_ELEM ")"
#define RE_EXIT_DIR "Leaving directory"

/**
 * Class constructor.
 * @param	bAutoDelete	If true, the object is deleted when the process
 *						terminates (false by default)
 */
MakeFrontend::MakeFrontend(bool bAutoDelete) : Frontend(1, bAutoDelete)
{
	// Execute inside a shell
	setUseShell(true);
	
	// Each token represent a complete line
	m_delim = Newline;
	
	// Compilers mark a position with a caret in the line below the source line
	m_bKeepIndent = true;
}

/**
 * Class destructor.
 */
MakeFrontend::~MakeFrontend()
{
}

/**
 * Executes the make command.
 * @param	sName		The name of the process (for error messages)
 * @param	slArgs		A list containing the command-line arguments
 * @param	sWorkDir	Initial build directory
 * @param	bBlock		(Optional) true to block, false otherwise
 * @return	true if the process was executed successfully, false otherwise
 */
bool MakeFrontend::run(const QString& sName, const QStringList& slArgs, 
	const QString& sWorkDir, bool bBlock)
{
	QStringList slShellArgs;
	
	// Store the current build directory
	m_slPathStack.push_back(sWorkDir);
	
	// Join the output streams, so that they can both be parsed by
	// parseStdout()
	slShellArgs = slArgs;
	slShellArgs << "2>&1";
	
	// Execute the command
	return Frontend::run(sName, slShellArgs, sWorkDir, bBlock);
}

/**
 * Parses lines of output produced by the make command, and turns them into HTML.
 * The href of a link to a source line is the path, an ampersand and the line.
 * @param	sToken	A single line of output; holds the HTML on return
 * @return	RecordReady, or DiscardToken for a line with nothing but white space
 */
Frontend::ParseResult MakeFrontend::parseStdout(QString& sToken, ParserDelim)
{
	static const QRegularExpression reErrWarn(RE_FILE_LINE);
	static const QRegularExpression reEntDir(RE_ENTER_DIR);
	static const QRegularExpression reExtDir(RE_EXIT_DIR);
	QRegularExpressionMatch match;
	QString sFile, sLine, sText;
	
	if (sToken.trimmed().isEmpty())
		return DiscardToken;
	
	if ((match = reErrWarn.match(sToken)).hasMatch()) {
		// An error/warning message
		if (match.captured(1).startsWith('/')) {
			sFile = match.captured(1);
		}
		else if (!m_slPathStack.isEmpty()) {
			sFile = m_slPathStack.last() + "/" +
				match.captured(1);
		}
		else {
			// Unbalanced "Leaving directory" lines emptied the stack: keep the
			// name relative rather than calling last() on an empty list
			qCWarning(lcFrontend) << "make: no current directory for"
				<< match.captured(1);
			sFile = match.captured(1);
		}
		
		sLine = match.captured(2);
		sText = match.captured(4);
		qCDebug(lcFrontend) << "make: error/warning link" << sFile << sLine;
		emit error(sFile, sLine, sText);
		
		sToken = sToken.left(match.capturedStart(0)).toHtmlEscaped() +
			"<a href=\"" + sFile.toHtmlEscaped() + "&amp;" + sLine + "\">" +
			match.captured(1).toHtmlEscaped() + ':' + sLine + "</a>" +
			match.captured(3) + ": " + sText.toHtmlEscaped() +
			sToken.mid(match.capturedEnd(0)).toHtmlEscaped();
	}
	else if ((match = reEntDir.match(sToken)).hasMatch()) {
		// Recursing into a directory
		m_slPathStack.push_back(match.captured(1));
		qCDebug(lcFrontend) << "make: entering" << m_slPathStack.last();
		sToken = QString("<b>Entering directory</b> ") +
			m_slPathStack.last().toHtmlEscaped();
	}
	else if (reExtDir.match(sToken).hasMatch() && !m_slPathStack.isEmpty()) {
		// Leaving a directory (the stack check guards against unbalanced
		// output; Qt 6 asserts on last()/pop_back() of an empty list)
		qCDebug(lcFrontend) << "make: leaving" << m_slPathStack.last();
		sToken = QString("<b>Leaving directory</b> ") +
			m_slPathStack.last().toHtmlEscaped();
		m_slPathStack.pop_back();
	}
	else {
		sToken = sToken.toHtmlEscaped();
	}

	return RecordReady;
}

