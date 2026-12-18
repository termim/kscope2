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

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include "frontends/sessionfile.h"

Q_LOGGING_CATEGORY(lcSession, "kscope.session", QtInfoMsg)

namespace
{
/** The longest base of a file name, without the number. */
const int MAX_BASE_LENGTH = 100;

/** The version of the files. */
const int FILE_VERSION = 1;

/**
 * Determines whether a character can be used in a file name as it is.
 * @param	ch	The character to test
 * @return	true for ASCII letters, digits, '_', '-' and '.', false otherwise
 */
bool isSafeChar(QChar ch)
{
	const ushort nCode = ch.unicode();

	return (nCode >= 'a' && nCode <= 'z') || (nCode >= 'A' && nCode <= 'Z') ||
		(nCode >= '0' && nCode <= '9') || nCode == '_' || nCode == '-' ||
		nCode == '.';
}

/**
 * Determines whether a name is that of a file in the project directory.
 * @param	sName	The name to test
 * @return	true if the name is allowed, false if it is empty or leads to
 *			another directory
 */
bool isLocalName(const QString& sName)
{
	return !sName.isEmpty() && sName != QLatin1String(".") &&
		sName != QLatin1String("..") && !sName.contains(QLatin1Char('/'));
}
}

/**
 * Finds a name for a new file.
 * The base can be any text, such as a query or the name of a function.
 * Characters that do not belong in a file name are replaced, and a long text
 * is cut. The text itself is stored inside the file.
 * @param	sDir	The directory of the file
 * @param	sBase	The text to start the name with
 * @param	nFirst	The first number to try
 * @return	The name, with a number that no file in the directory uses
 */
QString SessionFile::freeName(const QString& sDir, const QString& sBase,
	int nFirst)
{
	QString sSafe, sName;
	int i;

	sSafe = sBase.left(MAX_BASE_LENGTH);
	for (QChar& ch : sSafe) {
		if (!isSafeChar(ch))
			ch = QLatin1Char('_');
	}

	// No hidden files
	if (sSafe.startsWith(QLatin1Char('.')))
		sSafe[0] = QLatin1Char('_');

	if (sSafe.isEmpty())
		sSafe = QStringLiteral("saved");

	if (sSafe != sBase)
		qCDebug(lcSession) << "file name" << sSafe << "used for" << sBase;

	i = nFirst;
	do {
		sName = sSafe + QString::number(i++);
	} while (QFileInfo::exists(sDir + QLatin1Char('/') + sName));

	return sName;
}

/**
 * Determines whether a name read from a project file can be a saved page or
 * call tree.
 * @param	sName	The name to test
 * @return	true if the name is that of a file in the project directory, false
 *			if it is empty or leads to another directory
 */
bool SessionFile::isValidName(const QString& sName)
{
	if (isLocalName(sName))
		return true;

	qCWarning(lcSession) << "file name refused:" << sName;
	return false;
}

/**
 * Determines why a saved page or call tree could not be loaded.
 * Does not log a refused name, as isValidName() has done so before.
 * @param	sDir	The project directory
 * @param	sName	The name of the file that failed to load
 * @return	true if the file exists, so that it must be damaged, of an older
 *			version or without read permission, false if it is missing, is no
 *			file or its name is not allowed
 */
bool SessionFile::isUnreadable(const QString& sDir, const QString& sName)
{
	return isLocalName(sName) &&
		QFileInfo(sDir + QLatin1Char('/') + sName).isFile();
}

/**
 * Determines whether the user may delete a file that could not be loaded.
 * The names come from the project file, which may list any file. Those that
 * start with "cscope." are the project file and its backups, the file list and
 * the database.
 * @param	sDir	The project directory
 * @param	sName	The name of the file
 * @return	Whether the file can be deleted, or why not. A missing file gives
 *			NoPermission, as it cannot be read
 */
SessionFile::DeleteState SessionFile::deleteState(const QString& sDir,
	const QString& sName)
{
	if (!isLocalName(sName) || sName.startsWith(QLatin1String("cscope.")))
		return DeleteState::InUse;

	// Deleting a file changes its directory
	if (!QFileInfo(sDir + QLatin1Char('/') + sName).isReadable() ||
		!QFileInfo(sDir).isWritable()) {
		return DeleteState::NoPermission;
	}

	return DeleteState::Allowed;
}

/**
 * Deletes a file that could not be loaded, for good.
 * @param	sDir	The project directory
 * @param	sName	The name of the file
 * @param	pError	Receives the error of the system if deleting fails. It is
 *					empty if the file may not be deleted (@see deleteState())
 * @return	true if the file is gone, also if it did not exist, false otherwise
 */
bool SessionFile::remove(const QString& sDir, const QString& sName,
	QString* pError)
{
	const QString sPath = sDir + QLatin1Char('/') + sName;
	const DeleteState state = deleteState(sDir, sName);

	pError->clear();

	if (state == DeleteState::InUse) {
		qCWarning(lcSession) << "not deleted, used by the project:" << sPath;
		return false;
	}

	// Comes before the permissions, as a missing file is not readable
	if (!QFileInfo::exists(sPath)) {
		qCDebug(lcSession) << "already deleted:" << sPath;
		return true;
	}

	if (state == DeleteState::NoPermission) {
		qCWarning(lcSession) << "not deleted, no permission:" << sPath;
		return false;
	}

	QFile file(sPath);
	if (!file.remove()) {
		*pError = file.errorString();
		qCWarning(lcSession) << "cannot delete" << sPath << *pError;
		return false;
	}

	qCDebug(lcSession) << "deleted" << sPath;
	return true;
}

/**
 * Reads a saved page or call tree.
 * @param	sPath	The full path of the file
 * @param	sFormat	The expected format
 * @param	obj		Receives the contents; not changed on failure
 * @return	true if successful, false if the file cannot be read or has another
 *			format or version
 */
bool SessionFile::read(const QString& sPath, const QString& sFormat,
	QJsonObject& obj)
{
	QFile file(sPath);
	QJsonParseError error;
	QJsonObject objFile;

	if (!file.open(QIODevice::ReadOnly)) {
		qCWarning(lcSession) << "cannot open" << sPath << file.errorString();
		return false;
	}

	const QByteArray baData = file.readAll();
	const QJsonDocument doc = QJsonDocument::fromJson(baData, &error);
	if (!doc.isObject()) {
		qCWarning(lcSession) << "not a JSON object:" << sPath
			<< error.errorString();
		return false;
	}

	objFile = doc.object();
	if (objFile.value(QLatin1String("format")).toString() != sFormat) {
		qCWarning(lcSession) << "wrong format in" << sPath << "expected"
			<< sFormat;
		return false;
	}

	if (objFile.value(QLatin1String("version")).toInt() != FILE_VERSION) {
		qCWarning(lcSession) << "wrong version in" << sPath << "expected"
			<< FILE_VERSION;
		return false;
	}

	obj = objFile;
	qCDebug(lcSession) << "read" << sPath << sFormat << baData.size()
		<< "bytes";
	return true;
}

/**
 * Writes a page or call tree.
 * If writing fails, the previous contents of the file are kept.
 * @param	sPath	The full path of the file
 * @param	sFormat	The format to store in the file
 * @param	obj		The contents
 * @return	true if successful, false otherwise
 */
bool SessionFile::write(const QString& sPath, const QString& sFormat,
	QJsonObject obj)
{
	QSaveFile file(sPath);
	QByteArray baData;

	obj[QLatin1String("format")] = sFormat;
	obj[QLatin1String("version")] = FILE_VERSION;
	baData = QJsonDocument(obj).toJson(QJsonDocument::Compact);

	if (!file.open(QIODevice::WriteOnly)) {
		qCWarning(lcSession) << "cannot open" << sPath << file.errorString();
		return false;
	}

	// Replace the previous file only if everything was written
	if (file.write(baData) != baData.size() || !file.commit()) {
		qCWarning(lcSession) << "cannot write" << sPath << file.errorString();
		return false;
	}

	qCDebug(lcSession) << "written" << sPath << sFormat << baData.size()
		<< "bytes";
	return true;
}
