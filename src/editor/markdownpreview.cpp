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

#include <algorithm>
#include <QAbstractTextDocumentLayout>
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileInfo>
#include <QIcon>
#include <QImageReader>
#include <QLoggingCategory>
#include <QMap>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSet>
#include <QStyle>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QtMath>
#include "editor/markdownpreview.h"

Q_LOGGING_CATEGORY(lcPreview, "kscope.editor.preview", QtInfoMsg)

namespace
{

/** Time between a change of the width and the next rendering, in ms. */
const int RESIZE_DELAY = 150;

/** Width and height of the symbol for an image that cannot be read, in pixels. */
const int MISSING_IMAGE_SIZE = 16;

/** The end of a tag that was closed by closeVoidTags(). The attribute has no
	meaning in HTML; it only tells such tags from those written by the user. */
const QLatin1String CLOSED_TAG_END(" kscope-void/>");

/** The part of CLOSED_TAG_END that was added to the text. */
const QLatin1String CLOSED_TAG_MARK(" kscope-void/");

/**
 * Creates the name of a section from its heading, by the rules of GitHub: lower
 * case, hyphens for spaces, and no punctuation.
 * @param	sHeading	The text of the heading
 * @return	The name, without a number for repeated headings
 */
QString sectionName(const QString& sHeading)
{
	QString sName;

	// Whole characters: some letters, but also emoji, need two QChars
	const QList<uint> listChars = sHeading.trimmed().toLower().toUcs4();
	for (const char32_t ch : listChars) {
		if (ch == U' ')
			sName += QLatin1Char('-');
		else if (QChar::isLetterOrNumber(ch) || QChar::isMark(ch) || ch == U'-' ||
			ch == U'_') {
			sName += QString::fromUcs4(&ch, 1);
		}
	}

	return sName;
}

/**
 * Closes the HTML tags that have no end tag, such as <br> or <img>. The Markdown
 * reader of Qt counts the open tags, and would wait for the end of these: the rest
 * of the text would be missing.
 * Tags in code are closed, too, as only the reader knows what is code: see
 * restoreCode(). The same is true for the targets and titles of links and images: see
 * restoreLinks().
 * @param	sText	The Markdown text
 * @return	The text with closed tags
 */
QString closeVoidTags(const QString& sText)
{
	// The name, then attributes, whose quoted values can have any character. Tags
	// that are closed already, also by a needless end tag, are left alone. No tag
	// goes on after an empty line: a ">" that follows one belongs to something else,
	// such as a quotation
	static const QRegularExpression re(QStringLiteral(
		"(<(area|base|br|col|embed|hr|img|input|link|meta|param|source|track|wbr)"
		"(?=[\\s>])(?:[^<>\"'\\n]++|\\n(?![ \\t]*\\n)|"
		"\"(?:[^\"\\n]++|\\n(?![ \\t]*\\n))*+\"|"
		"'(?:[^'\\n]++|\\n(?![ \\t]*\\n))*+')*+)(?<!/)>"
		"(?!\\s*</\\2\\s*>)"), QRegularExpression::CaseInsensitiveOption);

	QString sResult = sText;
	return sResult.replace(re, QStringLiteral("\\1") + CLOSED_TAG_END);
}

/**
 * Shows the tags in code as they were written, after closeVoidTags().
 * @param	pDoc	The document with the rendered text
 * @return	The number of tags that were restored
 */
int restoreCode(QTextDocument* pDoc)
{
	int nTags = 0;

	// One edit block: otherwise the layout is updated for each tag
	QTextCursor cur(pDoc);
	cur.beginEditBlock();
	for (QTextBlock block = pDoc->begin(); block.isValid(); block = block.next()) {
		// QTextDocument::find() would copy the text of the block for each tag. From
		// the last tag to the first, the positions of the others stay valid
		const QString sText = block.text();
		qsizetype nPos = sText.size();
		while (nPos > 0 &&
			(nPos = sText.lastIndexOf(CLOSED_TAG_END, nPos - 1)) >= 0) {
			cur.setPosition(block.position() + int(nPos));
			cur.setPosition(cur.position() + int(CLOSED_TAG_MARK.size()),
				QTextCursor::KeepAnchor);
			cur.removeSelectedText();
			nTags++;
		}
	}
	cur.endEditBlock();

	return nTags;
}

/**
 * Removes the marks of closeVoidTags() from the texts in a format: the target of a
 * link, the name of an image, and their titles.
 * @param	fmt	The format to change
 * @return	true if the format had such a mark, false otherwise
 */
bool removeMarks(QTextFormat& fmt)
{
	bool bFound = false;

	const QMap<int, QVariant> mapProps = fmt.properties();
	for (auto itr = mapProps.cbegin(); itr != mapProps.cend(); ++itr) {
		if (itr->typeId() != QMetaType::QString)
			continue;

		QString sValue = itr->toString();
		if (sValue.contains(CLOSED_TAG_MARK)) {
			fmt.setProperty(itr.key(), sValue.remove(CLOSED_TAG_MARK));
			bFound = true;
		}
	}

	return bFound;
}

/**
 * Corrects the targets and titles of links and images after closeVoidTags(), as in
 * [text](<link>), where the brackets are not a tag.
 * @param	pDoc	The document with the rendered text
 * @return	The number of corrected links and images
 */
int restoreLinks(QTextDocument* pDoc)
{
	// Most texts have no such link
	const QList<QTextFormat> listFormats = pDoc->allFormats();
	if (std::none_of(listFormats.cbegin(), listFormats.cend(),
		[](QTextFormat fmt) { return removeMarks(fmt); })) {
		return 0;
	}

	int nLinks = 0;
	QTextCursor cur(pDoc);
	cur.beginEditBlock();
	for (QTextBlock block = pDoc->begin(); block.isValid(); block = block.next()) {
		// A new format makes the iterator invalid
		QList<QTextFragment> listFragments;
		for (auto itr = block.begin(); !itr.atEnd(); ++itr)
			listFragments << itr.fragment();

		for (const QTextFragment& fragment : std::as_const(listFragments)) {
			QTextCharFormat fmt = fragment.charFormat();
			if (!removeMarks(fmt))
				continue;

			cur.setPosition(fragment.position());
			cur.setPosition(fragment.position() + fragment.length(),
				QTextCursor::KeepAnchor);
			cur.setCharFormat(fmt);
			nLinks++;
		}
	}
	cur.endEditBlock();

	return nLinks;
}

/**
 * Removes a width or height that Qt could not read, as it is not a plain number. Qt
 * stores a negative value for it, and would draw the image over the text around it.
 * @param	fmt	The format of an image
 * @return	true if the format was changed, false otherwise
 */
bool removeUnknownSize(QTextImageFormat& fmt)
{
	bool bRemoved = false;

	for (const int nProp : {QTextFormat::ImageWidth, QTextFormat::ImageHeight}) {
		if (fmt.hasProperty(nProp) && fmt.doubleProperty(nProp) < 0) {
			fmt.clearProperty(nProp);
			bRemoved = true;
		}
	}

	return bRemoved;
}

/**
 * Reads an image inside the text.
 * @param	url	The URL with the data, "data:image/png;base64,..."
 * @return	The image, null if the data is damaged
 */
QImage embeddedImage(const QUrl& url)
{
	const QByteArray baUrl = url.toEncoded(QUrl::RemoveScheme);
	const int nComma = baUrl.indexOf(',');
	if (nComma < 0)
		return QImage();

	const QByteArray baData = QByteArray::fromPercentEncoding(
		baUrl.mid(nComma + 1));
	const QByteArray baHeader = QByteArray::fromPercentEncoding(
		baUrl.left(nComma)).trimmed().toLower();
	return QImage::fromData(baHeader.endsWith(";base64") ?
		QByteArray::fromBase64(baData) : baData);
}

}

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
MarkdownPreview::MarkdownPreview(QWidget* pParent) : QTextBrowser(pParent)
{
	// Links are handled here: the browser would load other files itself
	setOpenLinks(false);
	connect(this, &QTextBrowser::anchorClicked, this,
		&MarkdownPreview::slotAnchorClicked);

	// If the bar appeared only after the images were scaled to the width, they
	// would be too wide
	setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);

	m_timerResize.setSingleShot(true);
	m_timerResize.setInterval(RESIZE_DELAY);
	connect(&m_timerResize, &QTimer::timeout, this,
		&MarkdownPreview::slotResizeTimeout);
}

/**
 * Shows a text. The scroll position is kept, unless this is another file than
 * before.
 * @param	sText	The Markdown text
 * @param	urlFile	The URL of the file, the base of relative images and links
 */
void MarkdownPreview::showMarkdown(const QString& sText, const QUrl& urlFile)
{
	QPoint pos = scrollPos();

	if (urlFile != m_urlFile) {
		qCDebug(lcPreview) << "file changed from" << m_urlFile << "to" << urlFile;
		m_urlFile = urlFile;
		m_dictImages.clear();
		m_dictFailed.clear();
		pos = QPoint();
	}

	m_sText = sText;
	renderText(pos);
}

/**
 * Changes the font of the text. Code keeps its fixed-width family, and headings stay
 * larger than the text.
 * The font is used from the next rendering on, as the margins also depend on it. The
 * owner calls showMarkdown() when it is time for that, see isOutdated().
 * @param	font	The new font
 * @return	true if the font is another one than before, false otherwise
 */
bool MarkdownPreview::setTextFont(const QFont& font)
{
	if (font == m_fontText)
		return false;

	qCDebug(lcPreview) << "font changed from" << m_fontText << "to" << font;
	m_fontText = font;
	m_bNewFont = true;
	m_bOutdated = true;
	return true;
}

/**
 * Finds the data of an image.
 * @param	nType	The type of the resource (QTextDocument::ResourceType)
 * @param	url		The URL of the resource
 * @return	The image, not wider than the preview, or a small symbol if it cannot
 *			be read or is not a local file; empty data for other resources. It is
 *			never invalid: QTextDocument would then open the file itself, even a
 *			device or a pipe
 */
QVariant MarkdownPreview::loadResource(int nType, const QUrl& url)
{
	// For example a style sheet in the HTML of the text
	if (nType != QTextDocument::ImageResource) {
		qCDebug(lcPreview) << "resource not loaded, type" << nType;
		return QByteArray("");
	}

	const QUrl urlImage = m_urlFile.resolved(url);
	if (urlImage.scheme() == QLatin1String("data")) {
		m_bHasImages = true;
		const QImage image = embeddedImage(urlImage);
		return image.isNull() ? missingImage() : fitImage(image);
	}

	if (!urlImage.isLocalFile()) {
		qCDebug(lcPreview) << "image is not a local file:" << urlImage.scheme();
		return missingImage();
	}

	m_bHasImages = true;

	// Typing renders the text again and again, but the images stay the same
	const QString sPath = urlImage.toLocalFile();
	const QFileInfo fi(sPath);
	const QDateTime dtModified = fi.lastModified();
	const int nMaxWidth = maxImageWidth();
	const qreal dRatio = devicePixelRatioF();
	const auto itr = m_dictImages.constFind(sPath);
	if (itr != m_dictImages.constEnd() && itr->dtModified == dtModified &&
		itr->nMaxWidth == nMaxWidth && itr->dRatio == dRatio) {
		return itr->image;
	}

	// While a path is typed, its beginnings name nothing or a directory
	if (!fi.exists() || fi.isDir()) {
		qCDebug(lcPreview) << "no such image:" << sPath;
		return missingImage();
	}

	// A damaged image is not read at each rendering
	const QDateTime dtChanged = fi.metadataChangeTime();
	const auto itrFailed = m_dictFailed.constFind(sPath);
	if (itrFailed != m_dictFailed.constEnd() && *itrFailed == dtChanged)
		return missingImage();

	// Reading a device or a pipe could block the program or never end
	QImage image;
	QString sError = QStringLiteral("not a regular file");
	if (fi.isFile()) {
		QImageReader reader(sPath);
		reader.setAutoTransform(true);
		image = reader.read();
		sError = reader.errorString();
	}

	if (image.isNull()) {
		m_dictFailed.insert(sPath, dtChanged);
		qCWarning(lcPreview) << "cannot read image" << sPath << ":" << sError;
		return missingImage();
	}

	const int nWidth = image.width();
	image = fitImage(image);

	qCDebug(lcPreview) << "image loaded:" << sPath << "width" << nWidth
		<< "shown with" << image.width() << "pixel ratio"
		<< image.devicePixelRatio();
	m_dictFailed.remove(sPath);
	m_dictImages.insert(sPath, {dtModified, nMaxWidth, dRatio, image});
	return image;
}

/**
 * Renders the text again on a screen with another pixel ratio, for which the
 * images need another size.
 * @param	pEvent	The event
 * @return	true if the event was handled, false otherwise
 */
bool MarkdownPreview::event(QEvent* pEvent)
{
	const bool bResult = QTextBrowser::event(pEvent);

	if (pEvent->type() == QEvent::DevicePixelRatioChange && m_bHasImages) {
		qCDebug(lcPreview) << "pixel ratio changed to" << devicePixelRatioF();
		renderAgain();
	}

	return bResult;
}

/**
 * Renders the text again when the palette has changed, for example with another
 * theme: links get their colour when the text is rendered.
 * @param	pEvent	The event
 */
void MarkdownPreview::changeEvent(QEvent* pEvent)
{
	QTextBrowser::changeEvent(pEvent);

	// Also called before a text is shown
	if (pEvent->type() == QEvent::PaletteChange && !m_urlFile.isEmpty()) {
		qCDebug(lcPreview) << "palette changed";
		renderAgain();
	}
}

/**
 * Prepares to fit the images to a new width.
 * @param	pEvent	The event
 */
void MarkdownPreview::resizeEvent(QResizeEvent* pEvent)
{
	QTextBrowser::resizeEvent(pEvent);

	if (m_bHasImages && maxImageWidth() != m_nRenderedWidth)
		m_timerResize.start();
}

/**
 * @return	The largest width of an image that needs no horizontal scrolling
 */
int MarkdownPreview::maxImageWidth() const
{
	return qMax(1, viewport()->width() - 2 * qCeil(document()->documentMargin()));
}

/**
 * Makes an image smaller if it is wider than the preview.
 * @param	image	The image
 * @return	The image in the size in which it is shown
 */
QImage MarkdownPreview::fitImage(const QImage& image) const
{
	const int nWidth = image.width();
	const int nMaxWidth = maxImageWidth();
	if (nWidth <= nMaxWidth)
		return image;

	// The largest width is in logical pixels, of which some screens have several
	// physical ones: keep as many pixels of the image as the screen can show
	const int nPixels = qMin(nWidth, qRound(nMaxWidth * devicePixelRatioF()));
	QImage result = image;
	if (nPixels < nWidth) {
		// A flat image, such as a line, must keep a height
		const int nHeight = qMax(1,
			qRound(qreal(image.height()) * nPixels / nWidth));
		result = image.scaled(nPixels, nHeight, Qt::IgnoreAspectRatio,
			Qt::SmoothTransformation);
	}
	result.setDevicePixelRatio(qreal(nPixels) / nMaxWidth);
	return result;
}

/**
 * Makes images smaller whose size in the HTML of the text is wider than the preview.
 * loadResource() cannot do this, as such a size replaces that of the image.
 * Sizes that are not plain numbers, such as "100%" or "80px", are ignored.
 */
void MarkdownPreview::fitSizedImages()
{
	const auto hasSize = [](const QTextFormat& fmt) {
		return fmt.isImageFormat() && (fmt.hasProperty(QTextFormat::ImageWidth) ||
			fmt.hasProperty(QTextFormat::ImageHeight));
	};

	// Most texts have no such image
	const QList<QTextFormat> listFormats = document()->allFormats();
	if (std::none_of(listFormats.cbegin(), listFormats.cend(), hasSize))
		return;

	// One edit block, as in restoreCode()
	QTextCursor cur(document());
	cur.beginEditBlock();
	const int nMaxWidth = maxImageWidth();
	for (QTextBlock block = document()->begin(); block.isValid();
		block = block.next()) {
		// A new format makes the iterator invalid
		QList<QTextFragment> listImages;
		for (auto itr = block.begin(); !itr.atEnd(); ++itr) {
			if (hasSize(itr.fragment().charFormat()))
				listImages << itr.fragment();
		}

		for (const QTextFragment& fragment : std::as_const(listImages)) {
			QTextImageFormat fmt = fragment.charFormat().toImageFormat();
			const bool bRemoved = removeUnknownSize(fmt);
			const QSizeF size = hasSize(fmt) ? shownSize(fmt) : QSizeF();

			// Also needed for images that are not local files: their symbol is
			// stretched, and may be too wide once the preview is narrower
			if (hasSize(fmt))
				m_bHasImages = true;

			if (size.width() > nMaxWidth) {
				fmt.setWidth(nMaxWidth);
				fmt.setHeight(qMax(1.0,
					size.height() * nMaxWidth / size.width()));
			}
			else if (!bRemoved) {
				continue;
			}

			cur.setPosition(fragment.position());
			cur.setPosition(fragment.position() + fragment.length(),
				QTextCursor::KeepAnchor);
			cur.setCharFormat(fmt);
			qCDebug(lcPreview) << "image with a size changed from" << size
				<< "to" << fmt.width() << fmt.height()
				<< "unknown size ignored" << bRemoved;
		}
	}
	cur.endEditBlock();
}

/**
 * Forgets the stored images that the text does not have any more.
 * The names are taken from the text, not from the calls of loadResource(): an image
 * with a width and a height is not loaded before it is drawn.
 */
void MarkdownPreview::removeUnusedImages()
{
	if (m_dictImages.isEmpty() && m_dictFailed.isEmpty())
		return;

	QSet<QString> setPaths;
	const QList<QTextFormat> listFormats = document()->allFormats();
	for (const QTextFormat& fmt : listFormats) {
		if (fmt.isImageFormat()) {
			setPaths << m_urlFile.resolved(
				QUrl(fmt.toImageFormat().name())).toLocalFile();
		}
	}

	const auto isUnused = [&setPaths](const auto& itr) {
		return !setPaths.contains(itr.key());
	};
	const qsizetype nRemoved = m_dictImages.removeIf(isUnused) +
		m_dictFailed.removeIf(isUnused);
	if (nRemoved > 0)
		qCDebug(lcPreview) << "unused images removed:" << nRemoved;
}

/**
 * @param	fmt	The format of an image
 * @return	The size in which the image is shown: a missing width or height follows
 *			from the other one
 */
QSizeF MarkdownPreview::shownSize(const QTextImageFormat& fmt) const
{
	const QSizeF size = document()->resource(QTextDocument::ImageResource,
		QUrl(fmt.name())).value<QImage>().deviceIndependentSize();
	const bool bWidth = fmt.hasProperty(QTextFormat::ImageWidth);
	const bool bHeight = fmt.hasProperty(QTextFormat::ImageHeight);

	if (bWidth && bHeight)
		return QSizeF(fmt.width(), fmt.height());
	if (size.isEmpty())
		return QSizeF(fmt.width(), fmt.height());
	if (bWidth)
		return QSizeF(fmt.width(), size.height() * fmt.width() / size.width());
	return QSizeF(size.width() * fmt.height() / size.height(), fmt.height());
}

/**
 * Creates the symbol for an image that cannot be read. It is never null, see
 * loadResource().
 * @return	The symbol
 */
QImage MarkdownPreview::missingImage() const
{
	QImage image(MISSING_IMAGE_SIZE, MISSING_IMAGE_SIZE,
		QImage::Format_ARGB32_Premultiplied);

	image.fill(Qt::transparent);
	QPainter painter(&image);
	style()->standardIcon(QStyle::SP_FileIcon).paint(&painter, image.rect());
	return image;
}

/**
 * @return	The horizontal and vertical scroll position
 */
QPoint MarkdownPreview::scrollPos() const
{
	return QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value());
}

/**
 * Renders the current text.
 * @param	posScroll	The scroll position to set afterwards, as a new text moves
 *						it to the beginning
 */
void MarkdownPreview::renderText(const QPoint& posScroll)
{
	QElapsedTimer timer;

	timer.start();
	m_timerResize.stop();
	m_bHasImages = false;
	m_bOutdated = false;
	m_nRenderedWidth = maxImageWidth();

	if (m_bNewFont) {
		// Without the old text, which would get a new layout for nothing
		m_bNewFont = false;
		clear();
		setFont(m_fontText);
	}

	document()->setBaseUrl(m_urlFile);
	const QString sText = closeVoidTags(m_sText);
	setMarkdown(sText);
	if (sText != m_sText) {
		const int nRestored = restoreCode(document());
		const int nLinks = restoreLinks(document());
		qCDebug(lcPreview) << "HTML tags closed, restored in code:" << nRestored
			<< "in links:" << nLinks;
	}
	fitSizedImages();
	removeUnusedImages();

	// The layout must be complete, or the scroll bars have not their full range
	document()->documentLayout()->documentSize();
	horizontalScrollBar()->setValue(posScroll.x());
	verticalScrollBar()->setValue(posScroll.y());
	qCDebug(lcPreview) << "rendered" << m_urlFile.toLocalFile() << "length"
		<< m_sText.length() << "in" << timer.elapsed() << "ms";
}

/**
 * Renders the current text again at the same scroll position. If the preview
 * cannot be seen, it is only marked as out of date: the owner, which may have a
 * new text, too, calls showMarkdown() when it is shown.
 */
void MarkdownPreview::renderAgain()
{
	if (!isVisible()) {
		m_bOutdated = true;
		return;
	}

	renderText(scrollPos());
}

/**
 * Scrolls to a heading of the text.
 * @param	sSection	The name of the section; empty for the beginning
 * @return	true if successful, false if there is no such heading
 */
bool MarkdownPreview::gotoSection(const QString& sSection)
{
	if (sSection.isEmpty()) {
		verticalScrollBar()->setValue(0);
		return true;
	}

	// Repeated names get a number: "name", "name-1", "name-2"
	QHash<QString, int> dictCount;
	const QString sWanted = sSection.toLower();
	for (QTextBlock block = document()->begin(); block.isValid();
		block = block.next()) {
		if (block.blockFormat().headingLevel() <= 0)
			continue;

		QString sName = sectionName(block.text());
		const int nCount = dictCount[sName]++;
		if (nCount > 0)
			sName += QLatin1Char('-') + QString::number(nCount);

		if (sName == sWanted) {
			verticalScrollBar()->setValue(qRound(
				document()->documentLayout()->blockBoundingRect(block).top()));
			return true;
		}
	}

	return false;
}

/**
 * Follows a link.
 * @param	url	The URL as written in the text, which can be relative
 */
void MarkdownPreview::slotAnchorClicked(const QUrl& url)
{
	const QUrl urlLink = m_urlFile.resolved(url);
	const QUrl urlTarget = urlLink.adjusted(QUrl::RemoveFragment);
	const QString sScheme = urlLink.scheme();

	if (urlLink.hasFragment() && urlTarget == m_urlFile) {
		const QString sSection = urlLink.fragment(QUrl::FullyDecoded);
		const bool bFound = gotoSection(sSection);
		qCDebug(lcPreview) << "link to section" << sSection
			<< (bFound ? "followed" : "not found");
		return;
	}

	if (urlLink.isLocalFile()) {
		qCDebug(lcPreview) << "link to file" << urlTarget.toLocalFile();
		emit fileRequested(urlTarget.toLocalFile());
		return;
	}

	if (sScheme == QLatin1String("http") || sScheme == QLatin1String("https") ||
		sScheme == QLatin1String("mailto")) {
		qCDebug(lcPreview) << "external link, scheme" << sScheme;
		if (!QDesktopServices::openUrl(urlLink))
			qCWarning(lcPreview) << "cannot open the link" << urlLink;
		return;
	}

	qCWarning(lcPreview) << "link ignored, scheme" << sScheme;
}

/**
 * Renders the text again if its images do not fit the width any more.
 */
void MarkdownPreview::slotResizeTimeout()
{
	if (maxImageWidth() == m_nRenderedWidth)
		return;

	qCDebug(lcPreview) << "image width changed from" << m_nRenderedWidth << "to"
		<< maxImageWidth();
	renderAgain();
}
