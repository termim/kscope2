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

#include <QImageReader>
#include <QMimeDatabase>
#include <QMimeType>
#include <QString>
#include "project/imagefile.h"

namespace
{

/**
 * @param	mime	The type of a file
 * @return	true for images of all formats, false for other files
 */
bool isImageType(const QMimeType& mime)
{
	return mime.name().startsWith(QLatin1String("image/"));
}

} // namespace

/**
 * @param	sPath	The path of a file
 * @return	true if the file is an image, by its name or contents, even if Qt
 *			cannot read its format
 */
bool ImageFile::isImage(const QString& sPath)
{
	return isImageType(QMimeDatabase().mimeTypeForFile(sPath));
}

/**
 * Tells whether an image can be changed in a text editor, such as SVG.
 * XPM and XBM files are C source code, but their types do not say so.
 * @param	sPath	The path of a file
 * @return	true for an image that is also text, false for other images and for
 *			files that are no images
 */
bool ImageFile::isSourceText(const QString& sPath)
{
	const QMimeType mime = QMimeDatabase().mimeTypeForFile(sPath);

	return isImageType(mime) &&
		(mime.inherits(QStringLiteral("text/plain")) ||
		mime.inherits(QStringLiteral("image/x-xpixmap")) ||
		mime.inherits(QStringLiteral("image/x-xbitmap")));
}

/**
 * Tells whether Qt can read an image. Only the start of the file is checked, so
 * a damaged file can still fail later.
 * @param	sPath	The path of a file
 * @return	true if the file is an image in a supported format
 */
bool ImageFile::canShow(const QString& sPath)
{
	return isImage(sPath) && QImageReader(sPath).canRead();
}
