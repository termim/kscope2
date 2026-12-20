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
#ifndef BASETOOL_H
#define BASETOOL_H

#include <functional>
#include <QStringList>
#include "frontends/frontend.h"

/**
 * Base class of the external tools that KScope checks: cscope, ctags and dot.
 * A tool object checks a program with verify(): it tries the given path and, if
 * that is empty or fails and the search is on, the candidate names of the tool in
 * PATH. Each step runs the program synchronously, with a time-out of
 * kStepTimeout milliseconds. verify() changes only its own object; the program
 * that the application uses, and whether the tool is available, are set by the
 * application (KScope::applyBackendSettings()).
 * A tool that is not available is not run: run() refuses, without a process and
 * without aborted(), and the handler set with setUnavailableHandler() is told.
 * @author Mikhail Terekhov
 */
class BaseTool : public Frontend
{
	Q_OBJECT

public:
	/** The tools that are checked. */
	enum Kind { Cscope = 0, Ctags, Dot };

	/** The result of verify(). */
	enum Status {
		Unchecked	/** verify() has not run */,
		Verified	/** A program passed the check */,
		NotFound	/** No executable program was found */,
		NotVerified	/** A program was found, but failed the check */
	};

	/**
	 * The outcome of a check, which the application applies (see result()). The
	 * preferences pass theirs on, so that the programmes are not checked twice.
	 */
	struct Result
	{
		/** The tool. */
		Kind kind = Cscope;

		/** As status(). */
		Status status = Unchecked;

		/** As path(): the program that passed, otherwise the given path. */
		QString sPath;

		/** As verifyError(). */
		QString sError;

		/** The options that the program supports (CscopeTool::supArgs(), Cscope
			only). */
		uint nSupArgs = 0;

		/** Whether the program gives the class data (CtagsTool::hasClassData(),
			Ctags only). */
		bool bClassData = false;
	};

	BaseTool(uint nRecordSize, bool bAutoDelete = false);
	~BaseTool();

	/**
	 * @return	The tool that this class runs
	 */
	virtual Kind kind() const = 0;

	/**
	 * @return	The names of the tool's program, in the order in which they are
	 *			looked up in PATH
	 */
	virtual QStringList candidates() const = 0;

	void setPath(const QString& sPath);
	void setSearchCandidates(bool bSearch);
	virtual bool verify();

	/**
	 * @return	The program that passed the check; before that, or if no program
	 *			passed, the path given to setPath()
	 */
	const QString& path() const { return m_sPath; }

	/**
	 * @return	The result of the last verify()
	 */
	Status status() const { return m_status; }

	/**
	 * @return	Why the last verify() failed (translated); empty if it passed
	 */
	const QString& verifyError() const { return m_sVerifyError; }

	/**
	 * @return	One translated line per step of the last verify()
	 */
	const QStringList& report() const { return m_slReport; }

	virtual Result result() const;

	bool run(const QString& sName, const QStringList& slArgs,
		const QString& sWorkDir = "", bool bBlock = false) override;

	static QString toolName(Kind kind);
	static void setAvailable(Kind kind, bool bAvailable);
	static bool isAvailable(Kind kind);
	static bool ensureAvailable(Kind kind);
	static void setUnavailableHandler(std::function<void(Kind)> handler);

	/** The time-out of each process step of a check, in milliseconds. */
	static const int kStepTimeout = 2000;

protected:
	/**
	 * Checks whether a program behaves like the tool, and reads its attributes.
	 * @param	sProgram	The path of an existing executable file
	 * @param	pReason		Holds the reason (translated) if the check fails
	 * @return	true if the program passed, false otherwise
	 */
	virtual bool checkProgram(const QString& sProgram, QString* pReason) = 0;

	bool refuseUnavailable();
	bool runProgram(const QString& sProgram, const QStringList& slArgs,
		const QByteArray& baStdin, QByteArray* pOutput, int* pExitCode,
		QString* pReason);
	void addReport(const QString& sLine);

private:
	/** The path given to setPath(). */
	QString m_sGivenPath;

	/** The program that passed, or the given path. */
	QString m_sPath;

	/** Whether a given path that fails is replaced by a candidate. */
	bool m_bSearch;

	/** The result of the last verify(). */
	Status m_status;

	/** Why the last verify() failed. */
	QString m_sVerifyError;

	/** The steps of the last verify(). */
	QStringList m_slReport;

	/** Whether each tool may be run (indexed by Kind). */
	static bool s_bAvailable[Dot + 1];

	/** Told about each refused run (may be empty). */
	static std::function<void(Kind)> s_unavailableHandler;

	bool tryProgram(const QString& sProgram, bool* pFound, QString* pReason);
	bool succeed(const QString& sProgram);
	bool fail(Status status, const QString& sError);
};

#endif
