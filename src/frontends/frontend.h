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


#ifndef FRONTEND_H
#define FRONTEND_H

#include <QByteArray>
#include <QLoggingCategory>
#include <QProcess>
#include <QString>
#include <QStringList>

Q_DECLARE_LOGGING_CATEGORY(lcFrontend)
Q_DECLARE_LOGGING_CATEGORY(lcFrontendRecords)

/**
 * Represents a single token in the parsed output stream.
 * @author Elad Lahav
 */

class FrontendToken
{
public:
	/**
	 * Class constructor.
	 */
	FrontendToken() : m_pNext(nullptr) {}

	/**
	 * @return	The text associated with this token
	 */
	const QString& getData() const { return m_sData; }
	
	/**
	 * @return	A pointer to the next token in the strem.
	 */
	FrontendToken* getNext() const { return m_pNext; }

protected:
	/** Free text associated with the token. */
	QString m_sData;
	
	/** A pointer to the next token in the stream. */
	FrontendToken* m_pNext;

	friend class Frontend;
};
 
/**
 * Abstract base class that provides a front-end to console-based programmes.
 * Provides a parsing infrastructure which is based on a list of records, all
 * of the same structure. Each record is composed of a number of delimited
 * fields (tokens.)
 *
 * The first element of the argument list given to run() is the program to
 * execute. Output is decoded with the locale's encoding, one complete
 * token at a time. See docs/front-ends.md.
 * @author Elad Lahav
 */

class Frontend : public QProcess
{
	Q_OBJECT
	
public: 
	Frontend(uint, bool bAutoDelete = false);
	~Frontend();

	virtual bool run(const QString&, const QStringList&, 
		const QString& sWorkDir = "", bool bBlock = false);
	void kill();
	
	/**
	 * @return	true while the controlled process is starting or running
	 */
	bool isRunning() const { return state() != QProcess::NotRunning; }
	
	/**
	 * Determines whether run() executes the argument list through a shell.
	 * In shell mode the arguments are joined with single spaces (unquoted)
	 * and executed with "/bin/sh -c".
	 * @param	bUseShell	true to use a shell, false (default) otherwise
	 */
	void setUseShell(bool bUseShell) { m_bUseShell = bUseShell; }
		
	/**
	 * @return	An string describing the error which made run() fail
	 */
	const QString& getRunError() { return m_sError; }
	
signals:
	/**
	 * Indicates tokens can be read.
	 * The Frontend object parses the back-end output and creates a list of
	 * tokens. This signal is emitted when a batch of characters has been
	 * converted into a token list.
	 * @param	pToken	The head of the token list
	 */
	void dataReady(FrontendToken* pToken);
	
	/**
	 * Emitted when the back-end process terminates.
	 * @param	nRecords	The number of complete records parsed
	 */
	void finished(uint nRecords);
	
	/**
	 * Indicates that the Cscope process was terminated.
	 */
	void aborted();
	
	/**
	 * This signal is used to report the progress of the back-end process.
	 * @param	nProgress		The current progress value
	 * @param	nTotal			The progress value that indicates the process
	 *							is finished
	 */
	void progress(int nProgress, int nTotal);
	
	/**
	 * Emitted when an error message is produced by the back-end process.
	 */
	void error(const QString& sMsg);
	
protected:
	/** A set of possible delimiters for parsing process output. */
	enum ParserDelim { Newline = 0x01, Space = 0x02, Tab = 0x04,
		WSpace = Space | Tab, All = WSpace | Newline };

	/** Defines the set of return values for parseStdout(). Determines what
		needs to be done with a new token passed to this method. */
	enum ParseResult {
		DiscardToken	/** Delete this token */,
		AcceptToken		/** Add this token to the list */,
		RecordReady		/** This token completes a record */,
		Abort			/** Kill the process */
	};

	/** Number of complete records read so far. */
	uint m_nRecords;	
	
	/** The head of the list of parsed output tokens. */
	FrontendToken* m_pHeadToken;

	/** The tail of the list of parsed output tokens. */
	FrontendToken* m_pTailToken;

	/** An iterator on the list of parsed output tokens. */
	FrontendToken* m_pCurToken;

	/** The current delimiters used for parsing the output. */
	ParserDelim m_delim;
	
	/** true if white space at the start of a token belongs to the token, such
		as the indentation of a line; false to skip it. White space that is a
		current delimiter is always skipped. */
	bool m_bKeepIndent = false;
	
	/** true if every delimiter ends a token, which may be empty; false to take
		successive delimiters as one. For output whose white space matters, such
		as quoted text. */
	bool m_bKeepEmpty = false;
	
	/** An error string produced if run() fails. */
	QString m_sError;
	
	/**
	 * Processes tokens read from the standard output.
	 * This method needs to be implemented by inheriting classes.
	 * @param	sToken	The token read from the output stream
	 * @param	delim	The delimiter that terminated the token
	 * @return	A value of the ParseResult enum
	 */
	virtual ParseResult parseStdout(QString& sToken, ParserDelim delim) = 0;

	virtual void parseStderr(const QString&);
	
	/**
	 * Performs any needed actions after the process has terminated.
	 * This method should be overridden by inheriting classes that need to do
	 * some clean-up.
	 */
	virtual void finalize() {}
	
	void feedStdout(const QByteArray&);
	void feedStderr(const QByteArray&);

protected slots:
	virtual void slotProcessExit();
	
private:
	/** Determines whether the object should be deleted once the process has
		exited */
	bool m_bAutoDelete;

	/** Determines whether the parser is in the middle of a token, or between
		two tokens */
	bool m_bInToken;

	/** The number of fields in each parsed record. Should be defined for 
		every sub-class. */
	uint m_nRecordSize;
	
	/** This flag is raised when kill() is called. It signifies that even
		though the process may not be dead yet, it should be considered as
		such. */
	bool m_bKilled;
	
	/** Whether run() executes the arguments through /bin/sh -c. */
	bool m_bUseShell;
	
	/** Bytes of the token currently being read (decoded once complete, so
		multi-byte characters are never split between output chunks). */
	QByteArray m_baToken;
	
	void addToken(FrontendToken*);
	void removeToken();
	void removeRecord();
	bool tokenize(const char*&, qsizetype&, QString&, ParserDelim&);
		
private slots:
	void slotReadStdout();
	void slotReadStderr();
};

#endif
