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

#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QLineEdit>
#include <QSortFilterProxyModel>
#include "app/pathcompleter.h"
#include "app/urlrequester.h"

/**
 * Leaves out the hidden entries of a file system model.
 * The filter of QFileSystemModel itself cannot be used: a hidden directory that
 * was once the root path, or above it, is shown in spite of that filter.
 */
class PathFilterModel : public QSortFilterProxyModel
{
public:
	explicit PathFilterModel(QObject* pParent) : QSortFilterProxyModel(pParent),
		m_bHidden(false) {}

	/**
	 * Sets what is shown.
	 * @param	sDir	The current directory: always shown, like those above it
	 * @param	bHidden	true to show hidden entries
	 */
	void setShown(const QString& sDir, bool bHidden) {
		if (sDir == m_sDir && bHidden == m_bHidden)
			return;

#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
		beginFilterChange();
		m_sDir = sDir;
		m_bHidden = bHidden;
		endFilterChange(Direction::Rows);
#else
		m_sDir = sDir;
		m_bHidden = bHidden;
		invalidateFilter();
#endif
	}

protected:
	/**
	 * @param	nRow	The row of the entry in the file system model
	 * @param	parent	The directory of the entry
	 * @return	true to show the entry, false otherwise
	 */
	bool filterAcceptsRow(int nRow, const QModelIndex& parent) const override {
		const QModelIndex index = sourceModel()->index(nRow, 0, parent);
		const QString sName = index.data(QFileSystemModel::FileNameRole).toString();
		if (m_bHidden || !sName.startsWith(QLatin1Char('.')))
			return true;

		const QString sPath = index.data(QFileSystemModel::FilePathRole).toString();
		return m_sDir == sPath || m_sDir.startsWith(sPath + QLatin1Char('/'));
	}

private:
	/** The current directory. */
	QString m_sDir;

	/** Whether hidden entries are shown. */
	bool m_bHidden;
};

/**
 * Class constructor.
 * Sets the new object as the completer of the line edit, which owns it.
 * @param	pEdit	The line edit in which paths are typed
 */
PathCompleter::PathCompleter(QLineEdit* pEdit) : QCompleter(pEdit),
	m_pEdit(pEdit),
	m_bLoaded(false),
	m_bPending(false)
{
	m_pFiles = new QFileSystemModel(this);
	m_pFiles->setOption(QFileSystemModel::DontUseCustomDirectoryIcons);
	// Without this call the order is not reliable
	m_pFiles->sort(0);

	m_pFilter = new PathFilterModel(this);
	m_pFilter->setSourceModel(m_pFiles);

	setModel(m_pFilter);
	setCompletionRole(QFileSystemModel::FileNameRole);
	setCaseSensitivity(Qt::CaseSensitive);
	setDirectoriesOnly(false);

	connect(m_pFiles, &QFileSystemModel::directoryLoaded, this,
		&PathCompleter::slotDirectoryLoaded);
	// QLineEdit emits textEdited() before it asks the completer for a list
	connect(m_pEdit, &QLineEdit::textEdited, this,
		&PathCompleter::slotTextEdited);
	// A click on an entry is not seen by eventFilter()
	connect(this, QOverload<const QString&>::of(&QCompleter::activated), this,
		[this] { m_bPending = false; });
	m_pEdit->setCompleter(this);
}

/**
 * Selects which entries are offered.
 * @param	bDirsOnly	true for directories only, false for files, too
 */
void PathCompleter::setDirectoriesOnly(bool bDirsOnly)
{
	QDir::Filters filters = QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot;
	if (!bDirsOnly)
		filters |= QDir::Files;

	m_pFiles->setFilter(filters);
	qCDebug(lcUrlRequester) << "completion offers"
		<< (bDirsOnly ? "directories" : "directories and files");
}

/**
 * Splits a typed path into the names that are looked up in the model.
 * @param	sText	The typed text
 * @return	The names from the root directory on. A text that is not completed
 *			gives a single name that matches nothing
 */
QStringList PathCompleter::splitPath(const QString& sText) const
{
	QString sDir, sName;
	if (!parse(sText, sDir, sName))
		return QStringList(sText);

	QStringList slParts(QStringLiteral("/"));
	slParts += sDir.split(QLatin1Char('/'), Qt::SkipEmptyParts);
	slParts += sName;
	return slParts;
}

/**
 * Returns the text for an entry of the list. A "~", "~user" or "$VAR" that was
 * typed stays, if the entry is this directory or below it.
 * @param	index	The entry
 * @return	The path to write into the line edit
 */
QString PathCompleter::pathFromIndex(const QModelIndex& index) const
{
	const QString sPath = index.data(QFileSystemModel::FilePathRole).toString();
	const QString sTyped = completionPrefix();
	if (!sTyped.startsWith(QLatin1Char('~')) && !sTyped.startsWith(QLatin1Char('$')))
		return sPath;

	const QString sStart = sTyped.section(QLatin1Char('/'), 0, 0);
	QString sBase = QDir::cleanPath(UrlRequester::expandPath(sStart));
	if (sPath == sBase)
		return sStart;

	if (sBase == QLatin1String("/"))
		sBase.clear();
	if (!sPath.startsWith(sBase + QLatin1Char('/')))
		return sPath;

	return sStart + sPath.mid(sBase.size());
}

/**
 * Keeps a list closed that the user closes before its directory is loaded (it
 * can show entries that are already known). A key that changes the text asks for
 * the list again in slotTextEdited().
 * @param	pObj	The list or the line edit
 * @param	pEvent	The event
 * @return	true if the event was handled, false otherwise
 */
bool PathCompleter::eventFilter(QObject* pObj, QEvent* pEvent)
{
	if (pObj != m_pEdit && (pEvent->type() == QEvent::KeyPress ||
		pEvent->type() == QEvent::MouseButtonPress)) {
		m_bPending = false;
	}

	return QCompleter::eventFilter(pObj, pEvent);
}

/**
 * Finds the directory to complete in and the start of the name.
 * Relative paths, and a "~" or "$VAR" without a following "/", are not
 * completed.
 * @param	sText	The typed text
 * @param	sDir	Returns the cleaned absolute path of the directory
 * @param	sName	Returns the text after the last "/"
 * @return	true if the text can be completed, false otherwise
 */
bool PathCompleter::parse(const QString& sText, QString& sDir, QString& sName)
{
	if (!sText.contains(QLatin1Char('/')))
		return false;

	const QString sPath = UrlRequester::expandPath(sText);
	if (!sPath.startsWith(QLatin1Char('/')))
		return false;

	const qsizetype nName = sPath.lastIndexOf(QLatin1Char('/')) + 1;
	sDir = QDir::cleanPath(sPath.left(nName));
	sName = sPath.mid(nName);
	return true;
}

/**
 * Loads the directory of the typed path, unless it is loaded already.
 * This slot is connected to the textEdited() signal of the line edit, which is
 * not emitted for a text set by the program.
 * @param	sText	The typed text
 */
void PathCompleter::slotTextEdited(const QString& sText)
{
	m_sTyped = sText;
	m_bPending = false;

	QString sDir, sName;
	if (!parse(sText, sDir, sName) || !QFileInfo(sDir).isDir())
		return;

	m_pFilter->setShown(sDir, sName.startsWith(QLatin1Char('.')));
	if (sDir != m_pFiles->rootPath()) {
		qCDebug(lcUrlRequester) << "completion requests directory" << sDir;
		m_bLoaded = false;
		m_pFiles->setRootPath(sDir);
	}

	m_bPending = !m_bLoaded;
}

/**
 * Shows the list if the user still waits for this directory.
 * This slot is connected to the directoryLoaded() signal of the model, which is
 * also emitted when the directory changes later.
 * @param	sDir	The loaded directory
 */
void PathCompleter::slotDirectoryLoaded(const QString& sDir)
{
	if (sDir != m_pFiles->rootPath())
		return;

	m_bLoaded = true;
	if (!m_bPending)
		return;

	m_bPending = false;
	// The program can have replaced the typed text meanwhile
	if (!m_pEdit->hasFocus() || m_pEdit->text() != m_sTyped)
		return;

	// The model sorts new entries later; the list must not change its order
	m_pFiles->sort(0);
	setCompletionPrefix(m_sTyped);
	qCDebug(lcUrlRequester) << "completion loaded directory" << sDir
		<< "matches" << completionCount();
	complete();
}
