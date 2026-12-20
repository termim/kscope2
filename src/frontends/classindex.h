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

#ifndef CLASSINDEX_H
#define CLASSINDEX_H

#include <functional>
#include <QElapsedTimer>
#include <QLoggingCategory>
#include "frontends/ctagstool.h"

Q_DECLARE_LOGGING_CATEGORY(lcClassIndex)

/**
 * Builds the class data of a project: the file "cscope.tags" in the project
 * directory, which Ctags writes and ClassQuery reads.
 * Only Universal Ctags gives the data (@see CtagsTool::hasClassData()). The new
 * file replaces the old one when it is complete, so that queries can run during a
 * build.
 * The application tells with setProject() which project is open. status() then
 * tells whether class queries can run.
 * @author Mikhail Terekhov
 */
class ClassIndex : public CtagsTool
{
	Q_OBJECT

public:
	/** Whether class queries can run, or why not. */
	enum Status {
		Ready		/** There is class data */,
		NoCtags		/** No Ctags has passed its check */,
		OldCtags	/** Ctags is not Universal Ctags */,
		NoData		/** The data was not built yet */,
		Building	/** The first data of the project is being built */,
		Temporary	/** The project is a cscope.out file */
	};

	ClassIndex();
	~ClassIndex() override;

	bool build(const QString& sDir, const QStringList& slFiles);
	void cancel();

	static QString filePath(const QString& sDir);
	static QString filePath();
	static void setProject(const QString& sDir, bool bTemporary);
	static Status status();
	static bool ensureReady();
	static void refuse(Status status);
	static void setNotReadyHandler(std::function<void(Status)> handler);

protected:
	ParseResult parseStdout(QString& sToken, ParserDelim delim) override;
	void parseStderr(const QString& sText) override;

protected slots:
	void slotProcessExit() override;

private:
	/** The directory of the project whose data is built. */
	QString m_sDir;

	/** The files, as Ctags reads them from its standard input. */
	QByteArray m_baFiles;

	/** true to build again, with m_baFiles, when the process has ended. */
	bool m_bRestart = false;

	/** true if the process was killed by cancel(). */
	bool m_bCancelled = false;

	/** Measures the time of a build. */
	QElapsedTimer m_timer;

	/** The directory of the open project, empty if there is none. */
	static QString s_sProjDir;

	/** true if the open project is a cscope.out file. */
	static bool s_bTemporary;

	/** true while the data of the open project is being built. */
	static bool s_bBuilding;

	/** Told about each refused query (may be empty). */
	static std::function<void(Status)> s_notReadyHandler;

	bool startBuild();
	void removeNewFile() const;
	static QStringList languageArgs();
	static QString unquote(const QString& sEntry);
};

#endif
