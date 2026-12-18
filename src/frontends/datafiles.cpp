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

#include <QCoreApplication>
#include <QFileInfo>
#include <QStandardPaths>
#include "frontends/datafiles.h"

/**
 * Lists the directories that are searched for data files.
 * The "share" directory next to the executable comes first: the build creates
 * it, so that a program started from the build directory uses the files of its
 * own source tree and not those of an installed version. The generic data
 * directories follow ($XDG_DATA_HOME, then $XDG_DATA_DIRS).
 * @return	The absolute paths of the directories, in search order
 */
QStringList DataFiles::directories()
{
	QStringList slDirs = QStandardPaths::standardLocations(
		QStandardPaths::GenericDataLocation);
	const QString sOwn = QCoreApplication::applicationDirPath() +
		QLatin1String("/share");

	// An installed program has no such directory
	if (QFileInfo(sOwn).isDir())
		slDirs.prepend(sOwn);

	return slDirs;
}

/**
 * Finds a data file.
 * @param	sName	The path of the file, relative to a data directory
 * @return	The path of the first match, or an empty string if there is none
 */
QString DataFiles::locate(const QString& sName)
{
	const QStringList slDirs = directories();

	for (const QString& sDir : slDirs) {
		const QString sPath = sDir + QLatin1Char('/') + sName;
		const QFileInfo fi(sPath);
		if (fi.isFile() && fi.isReadable())
			return sPath;
	}

	return QString();
}
