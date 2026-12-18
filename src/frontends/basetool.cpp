/***************************************************************************
 *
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
#include <QProcess>
#include <QStandardPaths>
#include <KLocalizedString>
#include "frontends/basetool.h"

bool BaseTool::s_bAvailable[Dot + 1] = { false, false, false };
std::function<void(BaseTool::Kind)> BaseTool::s_unavailableHandler;

namespace {

/**
 * Gives the first line of a program's output, for reports and logs.
 * @param	baOutput	The output
 * @return	The first line, without the line break
 */
QString firstLine(const QByteArray& baOutput)
{
	const qsizetype nEnd = baOutput.indexOf('\n');
	return QString::fromLocal8Bit(nEnd < 0 ? baOutput : baOutput.left(nEnd)).trimmed();
}

} // namespace

/**
 * Class constructor.
 * @param	nRecordSize	The number of fields in each record of the tool's output
 * @param	bAutoDelete	(Optional) true to delete the object when the process
 *						terminates, false (default) otherwise
 */
BaseTool::BaseTool(uint nRecordSize, bool bAutoDelete) :
	Frontend(nRecordSize, bAutoDelete),
	m_bSearch(false),
	m_status(Unchecked)
{
}

/**
 * Class destructor.
 */
BaseTool::~BaseTool()
{
}

/**
 * Sets the path of the program that verify() tries first.
 * @param	sPath	The path; empty to look up the candidate names only
 */
void BaseTool::setPath(const QString& sPath)
{
	m_sGivenPath = sPath;
	m_sPath = sPath;
}

/**
 * Determines whether verify() looks up the candidate names when the given path
 * fails. An empty path is always looked up.
 * @param	bSearch	true to look up the candidates, false (default) otherwise
 */
void BaseTool::setSearchCandidates(bool bSearch)
{
	m_bSearch = bSearch;
}

/**
 * Looks for a program that behaves like the tool: the given path first; if it is
 * empty, or it fails and the search is on, the candidate names in PATH, in the
 * order of candidates(). The first program that passes becomes path().
 * @return	true if a program passed, false otherwise (see status() and
 *			verifyError())
 */
bool BaseTool::verify()
{
	const QString sTool = toolName(kind());
	bool bFound = false;
	QString sFirstReason;
	QString sGivenFile;

	m_slReport.clear();
	m_sVerifyError.clear();
	m_sPath = m_sGivenPath;
	qCDebug(lcFrontend) << "verifying" << sTool << "path" << m_sGivenPath
		<< "search" << m_bSearch;

	if (!m_sGivenPath.isEmpty()) {
		if (tryProgram(m_sGivenPath, &bFound, &sFirstReason))
			return succeed(m_sGivenPath);
		sGivenFile = QFileInfo(m_sGivenPath).canonicalFilePath();
		if (!m_bSearch) {
			if (bFound)
				return fail(NotVerified, sFirstReason);
			return fail(NotFound, i18n("%1 was not found at %2", sTool,
				m_sGivenPath));
		}
	}

	for (const QString& sName : candidates()) {
		const QString sProgram = QStandardPaths::findExecutable(sName);
		QString sReason;

		qCDebug(lcFrontend) << sTool << "candidate" << sName << "found as"
			<< sProgram;
		if (sProgram.isEmpty()) {
			addReport(i18n("%1 is not in the search path", sName));
			continue;
		}

		// The given path, which has failed already
		if (!sGivenFile.isEmpty() &&
			QFileInfo(sProgram).canonicalFilePath() == sGivenFile) {
			qCDebug(lcFrontend) << sTool << "candidate" << sName
				<< "is the given path, not tried again";
			continue;
		}

		if (tryProgram(sProgram, &bFound, &sReason))
			return succeed(sProgram);
		if (sFirstReason.isEmpty())
			sFirstReason = sReason;
	}

	if (bFound)
		return fail(NotVerified, sFirstReason);
	if (m_sGivenPath.isEmpty())
		return fail(NotFound, i18n("%1 was not found in the search path", sTool));
	return fail(NotFound, i18n("%1 was not found at %2 or in the search path",
		sTool, m_sGivenPath));
}

/**
 * @return	The outcome of the last verify()
 */
BaseTool::Result BaseTool::result() const
{
	Result res;

	res.kind = kind();
	res.status = m_status;
	res.sPath = m_sPath;
	res.sError = m_sVerifyError;
	return res;
}

/**
 * Checks one program.
 * @param	sProgram	The path of the program
 * @param	pFound		Set to true if the program is an executable file
 * @param	pReason		Holds the error (translated) if the program fails
 * @return	true if the program passed the check, false otherwise
 */
bool BaseTool::tryProgram(const QString& sProgram, bool* pFound, QString* pReason)
{
	const QFileInfo fi(sProgram);
	QString sReason;

	qCDebug(lcFrontend) << toolName(kind()) << "trying" << sProgram;
	if (!fi.exists() || !fi.isFile() || !fi.isExecutable()) {
		*pReason = i18n("%1 does not exist or is not executable", sProgram);
		addReport(*pReason);
		return false;
	}

	*pFound = true;
	if (checkProgram(sProgram, &sReason))
		return true;

	*pReason = i18n("%1 failed the check: %2", sProgram, sReason);
	addReport(*pReason);
	return false;
}

/**
 * Records a program that passed.
 * @param	sProgram	The path of the program
 * @return	true
 */
bool BaseTool::succeed(const QString& sProgram)
{
	m_sPath = sProgram;
	m_status = Verified;
	addReport(i18n("%1 passed the check: %2", toolName(kind()), sProgram));
	qCDebug(lcFrontend) << toolName(kind()) << "verified:" << sProgram;
	return true;
}

/**
 * Records a failed check.
 * @param	status	NotFound or NotVerified
 * @param	sError	The error (translated)
 * @return	false
 */
bool BaseTool::fail(Status status, const QString& sError)
{
	m_status = status;
	m_sVerifyError = sError;
	if (status == NotFound)
		addReport(sError);
	qCWarning(lcFrontend) << toolName(kind())
		<< (status == NotFound ? "not found:" : "not verified:") << sError;
	return false;
}

/**
 * Runs one step of a check: a blocking process with merged output channels and
 * no shell. A process that does not end within kStepTimeout is killed.
 * @param	sProgram	The program
 * @param	slArgs		Its arguments
 * @param	baStdin		Text written to its standard input (may be empty)
 * @param	pOutput		Holds the output of both channels
 * @param	pExitCode	Holds the exit code
 * @param	pReason		Holds the error (translated) if the step fails
 * @return	true if the program ran and ended normally (whatever its exit code),
 *			false if it could not be started, crashed or did not end in time
 */
bool BaseTool::runProgram(const QString& sProgram, const QStringList& slArgs,
	const QByteArray& baStdin, QByteArray* pOutput, int* pExitCode,
	QString* pReason)
{
	const QString sCommand = (QStringList(sProgram) + slArgs).join(QLatin1Char(' '));
	QProcess proc;

	proc.setProcessChannelMode(QProcess::MergedChannels);
	proc.start(sProgram, slArgs);
	if (!proc.waitForStarted(kStepTimeout)) {
		*pReason = i18n("%1 could not be started", sCommand);
		addReport(*pReason);
		qCWarning(lcFrontend) << "cannot start" << sCommand << proc.errorString();
		return false;
	}

	if (!baStdin.isEmpty())
		proc.write(baStdin);
	proc.closeWriteChannel();

	if (!proc.waitForFinished(kStepTimeout)) {
		proc.kill();
		proc.waitForFinished(kStepTimeout);
		*pReason = i18n("%1 did not end and was stopped after %2 s", sCommand,
			kStepTimeout / 1000);
		addReport(*pReason);
		qCWarning(lcFrontend) << "time-out:" << sCommand << "stopped after"
			<< kStepTimeout << "ms";
		return false;
	}

	*pOutput = proc.readAll();
	*pExitCode = proc.exitCode();
	if (proc.exitStatus() != QProcess::NormalExit) {
		*pReason = i18n("%1 crashed", sCommand);
		addReport(*pReason);
		qCWarning(lcFrontend) << "crashed:" << sCommand;
		return false;
	}

	addReport(i18n("%1: exit code %2, output: %3", sCommand, *pExitCode,
		firstLine(*pOutput)));
	qCDebug(lcFrontend) << "ran" << sCommand << "exit code" << *pExitCode
		<< "first line" << firstLine(*pOutput);
	return true;
}

/**
 * Adds a line to the report of the current check.
 * @param	sLine	The line (translated)
 */
void BaseTool::addReport(const QString& sLine)
{
	m_slReport.append(sLine);
}

/**
 * @param	kind	A tool
 * @return	The name of the tool, as shown to the user
 */
QString BaseTool::toolName(Kind kind)
{
	switch (kind) {
	case Cscope:
		return QStringLiteral("Cscope");
	case Ctags:
		return QStringLiteral("Ctags");
	case Dot:
		return QStringLiteral("Dot");
	}
	return QString();
}

/**
 * Sets whether a tool may be run. The application sets it from the result of
 * the tool's check.
 * @param	kind		The tool
 * @param	bAvailable	true if the tool passed its check, false otherwise
 */
void BaseTool::setAvailable(Kind kind, bool bAvailable)
{
	if (s_bAvailable[kind] != bAvailable)
		qCDebug(lcFrontend) << toolName(kind) << "available:" << bAvailable;
	s_bAvailable[kind] = bAvailable;
}

/**
 * @param	kind	The tool
 * @return	true if the tool may be run, false otherwise
 */
bool BaseTool::isAvailable(Kind kind)
{
	return s_bAvailable[kind];
}

/**
 * Tells whether a tool may be run. If not, the refusal is logged and the handler
 * set with setUnavailableHandler() is called.
 * Callers that change visible state before they run the tool call this first, and
 * stop when it fails.
 * @param	kind	The tool
 * @return	true if the tool is available, false otherwise
 */
bool BaseTool::ensureAvailable(Kind kind)
{
	if (s_bAvailable[kind])
		return true;

	qCWarning(lcFrontend) << toolName(kind) << "run refused: the tool has not passed"
		" its check";
	if (s_unavailableHandler)
		s_unavailableHandler(kind);
	return false;
}

/**
 * Sets the function that is told about refused runs. The application shows a
 * message; tests count the calls.
 * @param	handler	The function; nullptr for none
 */
void BaseTool::setUnavailableHandler(std::function<void(Kind)> handler)
{
	s_unavailableHandler = std::move(handler);
}

/**
 * Refuses to run the tool if it is not available: calls ensureAvailable() and sets
 * the run error.
 * @return	true if the run was refused, false if the tool may run
 */
bool BaseTool::refuseUnavailable()
{
	if (ensureAvailable(kind()))
		return false;

	m_sError = i18n("%1 is not configured", toolName(kind()));
	return true;
}

/**
 * Starts the tool's process, unless the tool is not available. A refused run starts
 * no process and emits no aborted() (see refuseUnavailable()).
 * @param	sName		The name of the tool, for messages
 * @param	slArgs		The program and its arguments
 * @param	sWorkDir	(Optional) The working directory
 * @param	bBlock		(Optional) true to wait for the process to end
 * @return	true if the process started, false otherwise (see getRunError())
 */
bool BaseTool::run(const QString& sName, const QStringList& slArgs,
	const QString& sWorkDir, bool bBlock)
{
	if (refuseUnavailable())
		return false;

	return Frontend::run(sName, slArgs, sWorkDir, bBlock);
}
