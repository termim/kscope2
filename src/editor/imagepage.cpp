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
#include <QLoggingCategory>
#include <QPainter>
#include "editor/imagepage.h"

Q_LOGGING_CATEGORY(lcImagePage, "kscope.editor.image", QtInfoMsg)

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
ImagePage::ImagePage(QWidget* pParent) : QWidget(pParent)
{
	setFocusPolicy(Qt::StrongFocus);
}

/**
 * Reads an image file and shows it. If this fails, the page does not change.
 * @param	sPath	The full path of the file
 * @return	true if successful, false if Qt cannot read the file
 */
bool ImagePage::load(const QString& sPath)
{
	QImageReader reader(sPath);

	// Photographs may be stored sideways
	reader.setAutoTransform(true);
	const QImage image = reader.read();
	if (image.isNull()) {
		qCWarning(lcImagePage) << "cannot read image" << sPath << ":"
			<< reader.errorString();
		return false;
	}

	m_pixImage = QPixmap::fromImage(image);
	m_sPath = sPath;
	qCDebug(lcImagePage) << "image loaded:" << sPath << image.size();
	update();
	return true;
}

/**
 * @return	The full path of the shown file, empty if there is none
 */
const QString& ImagePage::getFilePath() const
{
	return m_sPath;
}

/**
 * Finds the place of the picture: in the centre of the widget, and never larger
 * than the original.
 * @return	The rectangle of the picture, empty if there is none
 */
QRect ImagePage::imageRect() const
{
	QSize sizeImage = m_pixImage.size();

	if (sizeImage.width() > width() || sizeImage.height() > height())
		sizeImage.scale(size(), Qt::KeepAspectRatio);

	QRect rc(QPoint(0, 0), sizeImage);
	rc.moveTopLeft(QPoint((width() - sizeImage.width()) / 2,
		(height() - sizeImage.height()) / 2));
	return rc;
}

/**
 * Draws the picture.
 */
void ImagePage::paintEvent(QPaintEvent*)
{
	QPainter painter(this);

	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	painter.drawPixmap(imageRect(), m_pixImage);
}
