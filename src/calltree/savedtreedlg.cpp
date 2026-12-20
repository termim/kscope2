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

#include <QCloseEvent>
#include <QFile>
#include "calltree/savedtreedlg.h"
#include "frontends/sessionfile.h"

Q_LOGGING_CATEGORY(lcCallTree, "kscope.calltree.dlg", QtInfoMsg)

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
SavedTreeDlg::SavedTreeDlg(QWidget* pParent) : QWidget(pParent, Qt::Window)
{
}

/**
 * Class destructor.
 */
SavedTreeDlg::~SavedTreeDlg()
{
}

/**
 * Restores the tree from a file.
 * The file is kept until the user closes the window.
 * @param	sProjPath	The full path of the project directory
 * @param	sFileName	The name of the file to load
 * @return	true if successful, false otherwise
 */
bool SavedTreeDlg::load(const QString& sProjPath, const QString& sFileName)
{
	QJsonObject obj;

	// The name comes from the project file
	if (!SessionFile::isValidName(sFileName))
		return false;

	const QString sPath = sProjPath + "/" + sFileName;
	if (!SessionFile::read(sPath, fileFormat(), obj))
		return false;

	if (!readContents(obj)) {
		qCWarning(lcCallTree) << "load: bad contents in" << sPath;
		return false;
	}

	m_sFileName = sFileName;
	m_sFilePath = sPath;
	qCDebug(lcCallTree) << "loaded" << sPath;
	return true;
}

/**
 * Writes the tree to a file.
 * This method is called before the owner project is closed. A tree that has a file
 * uses it again. If writing fails, the previous contents of the file are kept.
 * @param	sProjPath	The full path of the project directory
 * @return	true if successful, false otherwise
 */
bool SavedTreeDlg::store(const QString& sProjPath)
{
	QString sFileName = m_sFileName;

	if (sFileName.isEmpty())
		sFileName = SessionFile::freeName(sProjPath, m_sRoot);
	else
		qCDebug(lcCallTree) << "file name used again:" << sFileName;

	const QString sPath = sProjPath + "/" + sFileName;
	if (!SessionFile::write(sPath, fileFormat(), contents()))
		return false;

	m_sFileName = sFileName;
	m_sFilePath = sPath;
	qCDebug(lcCallTree) << "stored" << sPath;
	return true;
}

/**
 * Tells the owner that this window should be removed from its list.
 * The close event is received when the window is explicitly closed by the user. It
 * will not appear when the project is reopened, and it is therefore safe to delete
 * its file at this point.
 * @param	pEvent	Information on the closing event
 */
void SavedTreeDlg::closeEvent(QCloseEvent* pEvent)
{
	if (!m_sFilePath.isEmpty()) {
		qCDebug(lcCallTree) << "removing" << m_sFilePath;
		QFile::remove(m_sFilePath);
	}

	emit closed(this);
	QWidget::closeEvent(pEvent);
}
