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

#ifndef SESSIONFILE_H
#define SESSIONFILE_H

#include <QJsonObject>
#include <QLoggingCategory>
#include <QString>

Q_DECLARE_LOGGING_CATEGORY(lcSession)

/**
 * The files that keep query pages and call trees between sessions.
 * The files are stored in the project directory, and their names are listed in
 * the session part of the project file. Each file holds one JSON object, whose
 * "format" tells what was saved.
 */
namespace SessionFile
{
	/** Tells whether the user may delete a file that could not be loaded. */
	enum class DeleteState {
		/** The file can be deleted. */
		Allowed,
		/** The file cannot be read, or its directory cannot be changed. */
		NoPermission,
		/** The file belongs to the project itself, or is outside of it. */
		InUse
	};

	QString freeName(const QString& sDir, const QString& sBase, int nFirst = 1);
	bool isValidName(const QString& sName);
	bool isUnreadable(const QString& sDir, const QString& sName);
	DeleteState deleteState(const QString& sDir, const QString& sName);
	bool remove(const QString& sDir, const QString& sName, QString* pError);
	bool read(const QString& sPath, const QString& sFormat, QJsonObject& obj);
	bool write(const QString& sPath, const QString& sFormat, QJsonObject obj);
}

#endif
