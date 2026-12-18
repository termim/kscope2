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

#ifndef DIRSCANNER_H
#define DIRSCANNER_H

#include <QDir>
#include <QLoggingCategory>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QThread>
#include <atomic>

Q_DECLARE_LOGGING_CATEGORY(lcScan)

/**
 * Scans a directory for source files on a worker thread.
 * Progress and completion are reported by the progress() and scanDone()
 * signals, which are emitted on the worker thread (connections to objects in
 * the GUI thread are therefore queued). Files that are already listed by the
 * caller are passed as a snapshot to start(), so the worker never reads
 * caller-owned data.
 * check() compares a file list with the disk in the same way: it finds listed
 * files that do not exist, and files that are not listed.
 * @author Elad Lahav
 */
class DirScanner : public QThread
{
	Q_OBJECT

public: 
	explicit DirScanner(QObject* pParent = nullptr);
	~DirScanner() override;

	void start(const QString& sDir, const QString& sNameFilter,
		bool bRecursive, const QSet<QString>& setExisting);
	void check(const QString& sProjDir, const QString& sRoot,
		const QString& sNameFilter, const QStringList& slListed,
		const QString& sDir = QString());
	
	static bool isMissing(const QString& sEntry, const QString& sProjDir,
		const QString& sRoot);
	static QStringList missingEntries(const QStringList& slListed,
		const QStringList& slReported, const QString& sProjDir,
		const QString& sRoot, QStringList* pUnmatched = nullptr);
	
	/**
	 * @return	The absolute paths of the files found, in scan order (valid
	 *			after scanDone() was emitted)
	 */
	const QStringList& getFiles() const { return m_slFiles; }
	
	/**
	 * @return	Entries of the file list whose files do not exist, as they are
	 *			written in the list and in its order (valid after scanDone() was
	 *			emitted, empty after start())
	 */
	const QStringList& getMissing() const { return m_slMissing; }
	
	/**
	 * Asks the scan to stop at the next file or directory.
	 */
	void cancel() { m_bCancel = true; }
	
	/**
	 * @return	true if the last scan was cancelled
	 */
	bool wasCancelled() const { return m_bCancel; }
	
signals:
	/**
	 * Emitted after each scanned directory (and with 0 when a check starts).
	 * @param	nFiles	The number of files added from that directory
	 */
	void progress(int nFiles);
	
	/**
	 * Emitted when the scan ends (the last action of the thread).
	 * @param	nFiles	The total number of files found (-1 or a partial
	 *					count if the scan was cancelled, always -1 for a
	 *					cancelled check)
	 */
	void scanDone(int nFiles);
	
protected:
	void run() override;

private:
	/** The directory to scan */
	QDir m_dir;
	
	/** File-name patterns of files to include */
	QStringList m_slNameFilters;
	
	/** Absolute paths of files that should not appear in the scan results
		(a snapshot, used only by the worker thread; a check adds the canonical
		paths) */
	QSet<QString> m_setExisting;
	
	/** Canonical paths of the directories visited during the current scan
		(prevents loops through symbolic links) */
	QSet<QString> m_setScanned;
	
	/** The files found */
	QStringList m_slFiles;
	
	/** The project directory, for relative entries of the list (check only) */
	QString m_sProjDir;
	
	/** The source root, for relative entries of the list (check only) */
	QString m_sRoot;
	
	/** The only directory to compare, as a clean path, or empty for the whole
		list (check only) */
	QString m_sCheckDir;
	
	/** The entries of the file list (check only) */
	QStringList m_slListed;
	
	/** The entries of m_slListed whose files do not exist */
	QStringList m_slMissing;
	
	/** true for a check of a file list, false for a scan */
	bool m_bCheck = false;
	
	/** Set from any thread to stop the scan */
	std::atomic<bool> m_bCancel{false};
	
	/** true to descend into sub-directories */
	bool m_bRecursive = false;
	
	static QStringList possiblePaths(const QString& sEntry,
		const QString& sProjDir, const QString& sRoot);
	static QString listedPath(const QString& sEntry, const QString& sProjDir,
		const QString& sRoot);
	bool isBelow(const QString& sEntry) const;
	void checkListed();
	int scanDir(QDir&);
};

#endif
