/***************************************************************************
 *
 * Copyright (C) 2005 Elad Lahav (elad_lahav@users.sourceforge.net)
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
	
	/**
	 * @return	The absolute paths of the files found, in scan order (valid
	 *			after scanDone() was emitted)
	 */
	const QStringList& getFiles() const { return m_slFiles; }
	
	/**
	 * Asks the scan to stop at the next directory boundary.
	 */
	void cancel() { m_bCancel = true; }
	
	/**
	 * @return	true if the last scan was cancelled
	 */
	bool wasCancelled() const { return m_bCancel; }
	
signals:
	/**
	 * Emitted after each scanned directory.
	 * @param	nFiles	The number of files added from that directory
	 */
	void progress(int nFiles);
	
	/**
	 * Emitted when the scan ends (the last action of the thread).
	 * @param	nFiles	The total number of files found (-1 or a partial
	 *					count if the scan was cancelled)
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
		(a snapshot, read only by the worker thread) */
	QSet<QString> m_setExisting;
	
	/** Canonical paths of the directories visited during the current scan
		(prevents loops through symbolic links) */
	QSet<QString> m_setScanned;
	
	/** The files found */
	QStringList m_slFiles;
	
	/** Set from any thread to stop the scan */
	std::atomic<bool> m_bCancel{false};
	
	/** true to descend into sub-directories */
	bool m_bRecursive = false;
	
	int scanDir(QDir&);
};

#endif
