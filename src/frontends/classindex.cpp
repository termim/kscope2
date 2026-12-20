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

#include <cstdio>
#include <QFile>
#include <QFileInfo>
#include <KLocalizedString>
#include "frontends/classindex.h"

Q_LOGGING_CATEGORY(lcClassIndex, "kscope.frontend.classindex", QtInfoMsg)

QString ClassIndex::s_sProjDir;
bool ClassIndex::s_bTemporary = false;
bool ClassIndex::s_bBuilding = false;
std::function<void(ClassIndex::Status)> ClassIndex::s_notReadyHandler;

namespace {

/** Added to the name of the file while it is written. */
const QLatin1String NEW_SUFFIX(".new");

/** How long cancel() waits for a killed process, in milliseconds. */
const int KILL_TIMEOUT = 2000;

} // namespace

/**
 * Class constructor.
 */
ClassIndex::ClassIndex() : CtagsTool()
{
}

/**
 * Class destructor. Stops a running build.
 */
ClassIndex::~ClassIndex()
{
	// The receivers may be on their way out, too
	disconnect(this, &Frontend::finished, nullptr, nullptr);
	disconnect(this, &Frontend::aborted, nullptr, nullptr);
	cancel();
}

/**
 * Builds the class data of a project in the background. finished() is emitted at
 * the end, and error() before it if the build has failed; the old data is kept
 * then.
 * A build that is running goes on, and the next one starts after it with the last
 * list that was given. Builds that are asked for more often than they end could
 * otherwise never end. finished() is emitted after the last one.
 * Nothing happens without Universal Ctags: this is no error, and no handler is
 * called.
 * @param	sDir	The project directory
 * @param	slFiles	The entries of the file list
 * @return	true if a build has started or will start, false otherwise
 */
bool ClassIndex::build(const QString& sDir, const QStringList& slFiles)
{
	if (!isAvailable(Ctags) || !hasClassData()) {
		qCDebug(lcClassIndex) << "build skipped: no Universal Ctags";
		return false;
	}

	// Lines that start with a dash are options of Cscope
	m_baFiles.clear();
	int nFiles = 0;
	for (const QString& sEntry : slFiles) {
		if (sEntry.isEmpty() || sEntry.startsWith(QLatin1Char('-')))
			continue;

		// Ctags reads options from the list, too: "-a.c" is a file for Cscope
		const QString sPath = unquote(sEntry);
		if (sPath.startsWith(QLatin1Char('-')))
			m_baFiles += "./";
		m_baFiles += sPath.toUtf8() + '\n';
		nFiles++;
	}
	qCDebug(lcClassIndex) << "build requested:" << sDir << "files" << nFiles;

	// A build of another project leaves nothing behind
	if (sDir != m_sDir)
		cancel();

	// Before a restart, also if the old process has survived cancel()
	m_sDir = sDir;

	if (nFiles == 0) {
		qCDebug(lcClassIndex) << "build skipped: no files";
		cancel();
		return false;
	}

	// The running process works with an old list
	if (isRunning()) {
		qCDebug(lcClassIndex) << "next build waits for the running one";
		m_bRestart = true;
		return true;
	}

	return startBuild();
}

/**
 * Stops the build, if one is running, and waits for the end of the process. The
 * old data is kept.
 */
void ClassIndex::cancel()
{
	m_bRestart = false;
	if (!isRunning())
		return;

	qCDebug(lcClassIndex) << "build cancelled:" << m_sDir;
	m_bCancelled = true;
	kill();
	if (!waitForFinished(KILL_TIMEOUT))
		qCWarning(lcClassIndex) << "the process does not end:" << program();
	removeNewFile();
}

/**
 * Starts the Ctags process for m_sDir and m_baFiles.
 * @return	true if successful, false otherwise
 */
bool ClassIndex::startBuild()
{
	// Ctags refuses to overwrite a file that does not look like its own
	removeNewFile();
	m_bCancelled = false;

	// --options=NONE ignores the settings of the user, and prints a notice unless
	// --quiet comes first. The limit keeps files with very long lines small
	QStringList slArgs = { programPath(), QStringLiteral("--quiet=yes"),
		QStringLiteral("--options=NONE") };
	slArgs += languageArgs();
	slArgs << QStringLiteral("--sort=no") << QStringLiteral("--output-format=u-ctags")
		<< QStringLiteral("--excmd=pattern")
		<< QStringLiteral("--pattern-length-limit=250")
		<< QStringLiteral("--fields=+KnSsiaelzZ") << QStringLiteral("--kinds-C++=+p")
		<< QStringLiteral("-L") << QStringLiteral("-") << QStringLiteral("-f")
		<< QFileInfo(filePath(m_sDir)).fileName() + NEW_SUFFIX;

	qCDebug(lcClassIndex) << "build started in" << m_sDir << "command" << slArgs;
	m_timer.start();
	if (!BaseTool::run(QStringLiteral("ctags"), slArgs, m_sDir)) {
		qCWarning(lcClassIndex) << "build not started:" << getRunError();
		emit error(getRunError());
		return false;
	}

	s_bBuilding = true;

	// Buffered by QProcess and written from the event loop
	write(m_baFiles);
	closeWriteChannel();
	return true;
}

/**
 * Replaces the old data by the new one if the build was successful, and starts the
 * next build if one was asked for in the meantime.
 */
void ClassIndex::slotProcessExit()
{
	s_bBuilding = false;

	const QString sFile = filePath(m_sDir);
	const bool bNormal = exitStatus() == QProcess::NormalExit && exitCode() == 0;

	qCDebug(lcClassIndex) << "ctags ended: exit code" << exitCode() << "status"
		<< exitStatus() << "time" << m_timer.elapsed() << "ms, size"
		<< QFileInfo(sFile + NEW_SUFFIX).size() << "cancelled" << m_bCancelled;

	if (m_bCancelled) {
		removeNewFile();
	}
	else if (!bNormal) {
		qCWarning(lcClassIndex) << "build failed, exit code" << exitCode();
		removeNewFile();
		emit error(i18n("The class data could not be built"));
	}
	else if (std::rename(QFile::encodeName(sFile + NEW_SUFFIX).constData(),
		QFile::encodeName(sFile).constData()) != 0) {
		// Unlike QFile::rename(), rename() replaces an existing file in one step
		qCWarning(lcClassIndex) << "cannot replace" << sFile;
		removeNewFile();
		emit error(i18n("The class data could not be written: %1", sFile));
	}

	if (m_bRestart) {
		qCDebug(lcClassIndex) << "starting the next build";
		m_bRestart = false;
		if (startBuild())
			return;
	}

	emit finished(0);
}

/**
 * Deletes the unfinished file of this or of an earlier build.
 */
void ClassIndex::removeNewFile() const
{
	const QString sFile = filePath(m_sDir) + NEW_SUFFIX;

	if (QFile::exists(sFile) && !QFile::remove(sFile))
		qCWarning(lcClassIndex) << "cannot remove" << sFile;
}

/**
 * Ctags writes to a file, so nothing is expected on the standard output.
 * @return	DiscardToken
 */
Frontend::ParseResult ClassIndex::parseStdout(QString&, ParserDelim)
{
	return DiscardToken;
}

/**
 * Writes the messages of Ctags to the log. Most are about missing files, which
 * Cscope reports to the user, too.
 * @param	sText	The text sent to the standard error stream
 */
void ClassIndex::parseStderr(const QString& sText)
{
	const QStringList slLines = sText.split(QLatin1Char('\n'), Qt::SkipEmptyParts);

	for (const QString& sLine : slLines)
		qCWarning(lcClassIndex) << sLine;
}

/**
 * Selects the options of the project that tell which files belong to which
 * language. Others, such as -x, could change the format of the output.
 * @return	The options
 */
QStringList ClassIndex::languageArgs()
{
	QStringList slResult;

	for (const QString& sArg : extraArgs()) {
		for (const char* szPrefix : { "--langmap=", "--map-", "--langdef=",
			"--exclude=" }) {
			if (sArg.startsWith(QLatin1String(szPrefix)))
				slResult << sArg;
		}
	}

	return slResult;
}

/**
 * Gives the path of an entry in the file list. Like Cscope, accepts a path in
 * double quotes, with a backslash before quotes and backslashes in it.
 * @param	sEntry	The entry, as it is written in the list
 * @return	The path
 */
QString ClassIndex::unquote(const QString& sEntry)
{
	if (sEntry.size() < 2 || !sEntry.startsWith(QLatin1Char('"')) ||
		!sEntry.endsWith(QLatin1Char('"'))) {
		return sEntry;
	}

	QString sPath;
	for (qsizetype i = 1; i < sEntry.size() - 1; i++) {
		if (sEntry[i] == QLatin1Char('\\') && i + 1 < sEntry.size() - 1 &&
			(sEntry[i + 1] == QLatin1Char('"') || sEntry[i + 1] == QLatin1Char('\\'))) {
			i++;
		}
		sPath += sEntry[i];
	}

	return sPath;
}

/**
 * @param	sDir	A project directory
 * @return	The path of its class data, which may not exist
 */
QString ClassIndex::filePath(const QString& sDir)
{
	return sDir + QStringLiteral("/cscope.tags");
}

/**
 * @return	The path of the class data of the open project
 */
QString ClassIndex::filePath()
{
	return filePath(s_sProjDir);
}

/**
 * Sets the project that status() and class queries refer to.
 * @param	sDir		The project directory, empty if no project is open
 * @param	bTemporary	true for a project that is a cscope.out file
 */
void ClassIndex::setProject(const QString& sDir, bool bTemporary)
{
	s_sProjDir = sDir;
	s_bTemporary = bTemporary;
	qCDebug(lcClassIndex) << "project" << sDir << "temporary" << bTemporary;
}

/**
 * Tells whether class queries can run. Existing data is used while new data is
 * built.
 * @return	The status
 */
ClassIndex::Status ClassIndex::status()
{
	if (!isAvailable(Ctags))
		return NoCtags;
	if (!hasClassData())
		return OldCtags;
	if (s_bTemporary)
		return Temporary;
	if (!s_sProjDir.isEmpty() && QFile::exists(filePath()))
		return Ready;

	return s_bBuilding ? Building : NoData;
}

/**
 * Tells whether class queries can run. If not, the handler set with
 * setNotReadyHandler() is called. Callers that change visible state before a class
 * query call this first, and stop when it fails.
 * @return	true if there is class data, false otherwise
 */
bool ClassIndex::ensureReady()
{
	const Status stat = status();

	if (stat == Ready)
		return true;

	refuse(stat);
	return false;
}

/**
 * Calls the handler set with setNotReadyHandler(). Also for a query that could not
 * read the data, although the file exists.
 * @param	status	Why the query cannot run
 */
void ClassIndex::refuse(Status status)
{
	qCDebug(lcClassIndex) << "class query refused, status" << status;
	if (s_notReadyHandler)
		s_notReadyHandler(status);
}

/**
 * Sets the function that is told about refused class queries. The application
 * shows a message; tests count the calls.
 * @param	handler	The function; nullptr for none
 */
void ClassIndex::setNotReadyHandler(std::function<void(Status)> handler)
{
	s_notReadyHandler = std::move(handler);
}
