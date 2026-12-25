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

#ifndef MARKDOWNPREVIEW_H
#define MARKDOWNPREVIEW_H

#include <QDateTime>
#include <QFont>
#include <QHash>
#include <QImage>
#include <QPoint>
#include <QSizeF>
#include <QString>
#include <QTextBrowser>
#include <QTextImageFormat>
#include <QTimer>
#include <QUrl>

/**
 * Shows the text of a Markdown file as a formatted page.
 * Images of local files are shown, and made smaller if they are wider than the
 * preview. Nothing is loaded from the network.
 */
class MarkdownPreview : public QTextBrowser
{
	Q_OBJECT

public:
	explicit MarkdownPreview(QWidget* pParent = nullptr);

	void showMarkdown(const QString& sText, const QUrl& urlFile);
	bool setTextFont(const QFont& font);
	QVariant loadResource(int nType, const QUrl& url) override;

	/**
	 * @return	true if the text must be rendered again with showMarkdown(), as
	 *			something else than the text has changed while the preview was hidden
	 */
	bool isOutdated() const { return m_bOutdated; }

signals:
	/**
	 * Emitted when a link to a local file or directory is clicked.
	 * @param	sPath	The full path, without the section of the link
	 */
	void fileRequested(const QString& sPath);

protected:
	bool event(QEvent* pEvent) override;
	void changeEvent(QEvent* pEvent) override;
	void resizeEvent(QResizeEvent* pEvent) override;

private:
	/** An image that was read before, in the size in which it is shown. */
	struct ScaledImage
	{
		/** The time of the last change of the file. */
		QDateTime dtModified;

		/** The largest width that was allowed. */
		int nMaxWidth = 0;

		/** The pixel ratio of the screen. */
		qreal dRatio = 1;

		/** The image. */
		QImage image;
	};

	/** The Markdown text that is shown. */
	QString m_sText;

	/** The URL of the file that is shown. */
	QUrl m_urlFile;

	/** The font of the text. */
	QFont m_fontText;

	/** Whether the font must be set before the next rendering. */
	bool m_bNewFont = false;

	/** The images of the text, by path. */
	QHash<QString, ScaledImage> m_dictImages;

	/** The images that could not be read, by path, with the time of the last
		change of the file or its permissions. They are not read again before the
		next change. */
	QHash<QString, QDateTime> m_dictFailed;

	/** Renders the text again after a change of the width. */
	QTimer m_timerResize;

	/** Whether the text has images. */
	bool m_bHasImages = false;

	/** Whether the text must be rendered again once the preview is shown. */
	bool m_bOutdated = false;

	/** The largest width of images when the text was last rendered. */
	int m_nRenderedWidth = 0;

	int maxImageWidth() const;
	QImage missingImage() const;
	QImage fitImage(const QImage& image) const;
	void fitSizedImages();
	void removeUnusedImages();
	QSizeF shownSize(const QTextImageFormat& fmt) const;
	QPoint scrollPos() const;
	void renderText(const QPoint& posScroll);
	void renderAgain();
	bool gotoSection(const QString& sSection);

private slots:
	void slotAnchorClicked(const QUrl& url);
	void slotResizeTimeout();
};

#endif
