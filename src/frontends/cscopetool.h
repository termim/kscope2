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

#ifndef CSCOPETOOL_H
#define CSCOPETOOL_H

#include <QStringList>
#include "frontends/basetool.h"

#define CSCOPE_RECORD_SIZE 4

/**
 * Controls a Cscope process for the current project.
 * This class creates a Cscope process, using the project's files for
 * configuration. Once the process is running, KScope uses the query() method
 * to initiate Cscope queries on the project's files. The queries' output is
 * parsed into a set of records, each consisting of the following fields:
 * - File name
 * - Function name
 * - Line number
 * - The line's text
 * These records are used to display the output in different windows, such as
 * QueryWidget and CallTreeDlg.
 * @author Elad Lahav
 */

class CscopeTool : public BaseTool
{
	Q_OBJECT

public:
	CscopeTool(bool bAutoDelete = false);
	~CscopeTool();

	/**
	 * The available Cscope query types.
	 */
	enum QueryType { Reference = 0, Definition = 1, Called = 2, Calling = 3,
		Text = 4, Pattern = 6, FileName = 7, Including = 8, None = 9 };

	/**
	 * Options for running Cscope, used to construct the command line.
	 * Some of these options are global, while some are project specific.
	 */
	enum Options { VerboseOut = 0x01, SlowPathDef = 0x02,
		Kernel = 0x04, InvIndex = 0x08, NoCompression = 0x10 };

	void query(uint, const QString&, bool bCase = true, uint nMaxRecords = 0);
	void rebuild();
	
	static void init(const QString&, uint);
	
	/**
	 * @param	nArgs	The command-line arguments supported by the version of
	 *					Cscope currently in use
	 */
	static void setSupArgs(uint nArgs) { s_nSupArgs = nArgs; }
	static void setProgramPath(const QString&);
	static QString notFoundMessage(const QString& sPath);

	Kind kind() const override { return Cscope; }
	QStringList candidates() const override;

	/**
	 * @return	The version found by the last verify(), such as "15.9"
	 */
	const QString& version() const { return m_sVersion; }

	/**
	 * @return	true if the last verify() found that cscope supports -v
	 */
	bool hasVerbose() const { return m_bVerbose; }

	/**
	 * @return	true if the last verify() found that cscope supports -D
	 */
	bool hasSlowPath() const { return m_bSlowPath; }

	uint supArgs() const;
	Result result() const override;
	
public slots:
	void slotCancel();

signals:
	/**
	 * Emitted when Cscope starts building the inverted index.
	 */
	void buildInvIndex();

	/**
	 * Emitted when Cscope cannot open a file of the project. Other messages are
	 * reported by error().
	 * @param	sPath	The path as Cscope prints it, which can differ from the
	 *					entry in the file list. Relative paths belong to the project
	 *					directory
	 */
	void fileNotFound(const QString& sPath);

protected:
	virtual ParseResult parseStdout(QString&, ParserDelim);
	virtual void parseStderr(const QString&);
	virtual void finalize();
	bool checkProgram(const QString& sProgram, QString* pReason) override;

private:
	/**
	 * The possible states of the parser state machine.
	 */
	enum ParserState { Unknown = 0, BuildStart, BuildSymbol, Building,
		SearchSymbol, Searching, SearchEnd, File, Func, Line, LineText };
	
	/** The current state of the parser state machine. */
	ParserState m_state;
	
	/** Accumulates text sent by Cscope to the standard error stream. */
	QString m_sErrMsg;
	
	/** If true, the rebuild process will be restarted when the process
		exits. */
	bool m_bRebuildOnExit;
	
	/** The maximal number of records requested for the current query.
		The process aborts if this number if reached. */
	int m_nMaxRecords;

	/** The version found by the last verify(). */
	QString m_sVersion;

	/** Whether the last verify() found the -v option. */
	bool m_bVerbose = false;

	/** Whether the last verify() found the -D option. */
	bool m_bSlowPath = false;
	
	/** The full path of the directory holding the project files. */
	static QString s_sProjPath;
	
	/** Project-specific options for the command-line arguments. */
	static uint s_nProjArgs;
	
	/** The command line arguments supported by this version of Cscope. */
	static uint s_nSupArgs;
	
	/** The cscope executable (set by the application from its configuration). */
	static QString s_sProgramPath;
	
	bool run(const QStringList&);
};

class CscopeVerifier : public QObject
{
	Q_OBJECT
	
public:
	CscopeVerifier() : m_bResult(false), m_nArgs(0) {}
	
	void verify(const QString& sCscopePath);
	
signals:
	/**
	 * The check ended.
	 * @param	bResult	true if cscope works, false otherwise
	 * @param	nArgs	The supported options (CscopeTool::Options)
	 */
	void done(bool bResult, uint nArgs);

	/**
	 * The kscope_config script could not be run, so nothing is known about
	 * cscope. Emitted instead of done().
	 */
	void notRun();
	
private:
	bool m_bResult;
	uint m_nArgs;
	
private slots:
	void slotConfigResult(uint, const QString&);
	void slotFinished();
	void slotNotRun();
};

#endif
