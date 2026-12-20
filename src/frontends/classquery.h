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

#ifndef CLASSQUERY_H
#define CLASSQUERY_H

#include <atomic>
#include <QByteArray>
#include <QByteArrayView>
#include <QList>
#include <QLoggingCategory>
#include <QString>
#include <QStringList>
#include <QThread>

Q_DECLARE_LOGGING_CATEGORY(lcClassQuery)

/**
 * One line of the class data, as Universal Ctags writes it.
 * The fields refer to the bytes of the line, which must exist as long as the tag
 * is used. Nothing is decoded before it is needed, as a query reads every line.
 */
struct ClassTag
{
	/** The name, with the escapes of Ctags. */
	QByteArrayView baName;

	/** The path of the file, with the escapes of Ctags. */
	QByteArrayView baFile;

	/** The pattern between its slashes, with the escapes of a pattern. */
	QByteArrayView baPattern;

	/** The full name of the kind, such as "class". */
	QByteArrayView baKind;

	/** The language. */
	QByteArrayView baLanguage;

	/** The kind of the scope, empty without a scope. */
	QByteArrayView baScopeKind;

	/** The name of the scope, with the escapes of Ctags. */
	QByteArrayView baScope;

	/** The parent classes, separated by commas. */
	QByteArrayView baInherits;

	/** The modules mixed into a Ruby class, as "include:M,prepend:N". */
	QByteArrayView baMixin;

	/** The type of the tag, as "struct:name". */
	QByteArrayView baTyperef;

	/** The line, starting at 1. */
	uint nLine = 0;

	/** true if the tag has an access such as "public". */
	bool bAccess = false;

	bool parse(QByteArrayView baLine);
	QString text() const;

	static QString unescape(QByteArrayView baField);
};

/**
 * One result of a class query.
 */
struct ClassRecord
{
	/** The name of the member or the full name of the class. */
	QString sName;

	/** The absolute path of the file. */
	QString sFile;

	/** The line, starting at 1. */
	uint nLine = 0;

	/** The text of the line. */
	QString sText;
};

/**
 * Answers queries about classes from the file that ClassIndex has built, on a
 * worker thread.
 * Classes are all types that have members: also structures, unions, interfaces,
 * enumerations and the like, in every language that Ctags knows. Names are
 * compared, and not resolved as a compiler does: see nameKey() and
 * docs/front-ends.md.
 * @author Mikhail Terekhov
 */
class ClassQuery : public QThread
{
	Q_OBJECT

public:
	/** The queries. The numbers continue those of CscopeTool::QueryType, and are
		stored in saved query pages. */
	enum Type {
		Members = 20	/** The members of a class */,
		Owner = 21		/** The class of a member */,
		Parents = 22	/** The direct parents of a class */,
		Children = 23	/** The direct children of a class */
	};

	explicit ClassQuery(QObject* pParent = nullptr);
	~ClassQuery() override;

	/**
	 * @param	nType	The number of a query
	 * @return	true for the queries of this class, false for those of Cscope
	 */
	static bool isClassType(uint nType) { return nType >= Members && nType <= Children; }

	uint start(const QString& sPath, uint nType, const QString& sText, bool bCase);
	void cancel();

	/**
	 * @return	The results (valid after done() was emitted)
	 */
	const QList<ClassRecord>& records() const { return m_listRecords; }

	/**
	 * @return	true if the file could not be read (valid after done() was emitted)
	 */
	bool failed() const { return m_bFailed; }

	// The rules of names
	static QString nameKey(const QString& sName);
	static QString lastPart(const QString& sName);
	static QStringList splitParents(const QString& sInherits);
	static QStringList splitMixins(const QString& sMixin);

signals:
	/**
	 * Emitted when a query ends, also if it has failed, but not if it was
	 * cancelled (the last action of the thread).
	 * @param	nQuery	The number that start() has returned
	 */
	void done(uint nQuery);

protected:
	void run() override;

private:
	/** The path of the class data. */
	QString m_sPath;

	/** The query (see Type). */
	uint m_nType = Members;

	/** The text of the query. */
	QString m_sText;

	/** true if the case of the text matters. */
	bool m_bCase = true;

	/** The number of the current query. */
	uint m_nQuery = 0;

	/** The results. */
	QList<ClassRecord> m_listRecords;

	/** true if the file could not be read. */
	bool m_bFailed = false;

	/** Set from any thread to stop the query. */
	std::atomic<bool> m_bCancel{false};
};

#endif
