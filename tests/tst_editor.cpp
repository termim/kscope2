/*
 * tst_editor: Qt Test for the editor module:
 * EditorManager (documents from KTextEditor::Editor), EditorPage (cursor,
 * selection, bookmarks, read-only mode, modified state and save, tab width,
 * layout and tag list signals, context menu, tag highlighting) and
 * SymbolCompletion (the completion model fed by a cscope query).
 *
 * Every test works on a real KTextEditor 6 document on the offscreen
 * platform. Files are copies of tests/tooldata/sample/src in a temporary
 * directory; ctags and cscope are replaced by tests/fixtures/fake-ctags.sh
 * and fake-cscope.sh, which print recorded output.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <memory>
#include <sys/stat.h>
#include <QBuffer>
#include <QDesktopServices>
#include <QDir>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QHeaderView>
#include <QImage>
#include <QImageReader>
#include <QLoggingCategory>
#include <QDomDocument>
#include <QMenu>
#include <QMetaMethod>
#include <QMimeData>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSplitter>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTreeWidget>
#include <QUrl>
#include <QtTest>
#include <KLocalizedString>
#include <KTextEditor/Document>
#include <KTextEditor/Editor>
#include <KTextEditor/View>

#include "editor/ctagslist.h"
#include "editor/editormanager.h"
#include "editor/editorpage.h"
#include "editor/markdownpreview.h"
#include "editor/symbolcompletion.h"
#include "frontends/cscopetool.h"
#include "frontends/ctagstool.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

const QString sSourceDir = QStringLiteral(KSCOPE_SOURCE_DIR);

QString fixture(const QString& sRel)
{
	return sSourceDir + QLatin1Char('/') + sRel;
}

QStringList readLines(const QString& sPath)
{
	QFile file(sPath);
	if (!file.open(QIODevice::ReadOnly))
		return {};
	QStringList sl = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
	if (!sl.isEmpty() && sl.last().isEmpty())
		sl.removeLast();
	return sl;
}

using PagePtr = std::unique_ptr<EditorPage>;

/**
 * Writes a file.
 * @param	sPath	The path
 * @param	sText	The contents
 * @return	true if successful
 */
bool writeFile(const QString& sPath, const QString& sText)
{
	QFile file(sPath);
	const QByteArray ba = sText.toUtf8();
	return file.open(QIODevice::WriteOnly) && file.write(ba) == ba.size();
}

/**
 * Writes a picture of one colour.
 * @param	sPath	The path
 * @param	nWidth	The width of the picture
 * @return	true if successful
 */
bool writeImage(const QString& sPath, int nWidth)
{
	QImage image(nWidth, 20, QImage::Format_RGB32);
	image.fill(Qt::blue);
	return image.save(sPath);
}

/**
 * @param	preview	A preview
 * @return	Its images in the order of the text, a symbol for an image that cannot be
 *			read
 */
QList<QImage> shownImages(const MarkdownPreview& preview)
{
	QList<QImage> listImages;

	for (QTextBlock block = preview.document()->begin(); block.isValid();
		block = block.next()) {
		for (auto itr = block.begin(); !itr.atEnd(); ++itr) {
			const QTextCharFormat fmt = itr.fragment().charFormat();
			if (!fmt.isImageFormat())
				continue;

			listImages << preview.document()->resource(
				QTextDocument::ImageResource,
				QUrl(fmt.toImageFormat().name())).value<QImage>();
		}
	}

	return listImages;
}

/**
 * @param	preview	A preview
 * @return	The widths of its images in the order of the text, 16 for an image that
 *			cannot be read. As those of widgets, they do not depend on the pixel ratio
 *			of the screen, which QT_SCALE_FACTOR can change
 */
QList<int> imageWidths(const MarkdownPreview& preview)
{
	QList<int> listWidths;

	const QList<QImage> listImages = shownImages(preview);
	for (const QImage& image : listImages)
		listWidths << qRound(image.deviceIndependentSize().width());

	return listWidths;
}

/**
 * Moves the divider of a splitter with the mouse.
 * @param	pSplit		The splitter
 * @param	nDistance	The distance in pixels, negative to the left
 */
void dragDivider(QSplitter* pSplit, int nDistance)
{
	QWidget* pHandle = pSplit->handle(1);
	const QPoint pos = pHandle->rect().center();
	QTest::mousePress(pHandle, Qt::LeftButton, Qt::NoModifier, pos);
	QMouseEvent event(QEvent::MouseMove, pos + QPoint(nDistance, 0),
		pHandle->mapToGlobal(pos + QPoint(nDistance, 0)), Qt::NoButton,
		Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(pHandle, &event);
	QTest::mouseRelease(pHandle, Qt::LeftButton, Qt::NoModifier, pos);
}

/**
 * Collects the messages of a log category, which are still printed.
 */
class LogCapture
{
public:
	/**
	 * @param	szCategory	The name of the category
	 */
	explicit LogCapture(const char* szCategory)
	{
		s_baCategory = szCategory;
		s_slMessages.clear();
		s_pOldHandler = qInstallMessageHandler(&LogCapture::handle);
	}

	~LogCapture() { qInstallMessageHandler(s_pOldHandler); }

	/**
	 * @param	sStart	The start of the messages
	 * @return	The messages that start in this way
	 */
	QStringList messages(const QString& sStart) const
	{
		QStringList slFound;
		for (const QString& sMsg : std::as_const(s_slMessages)) {
			if (sMsg.startsWith(sStart))
				slFound << sMsg;
		}
		return slFound;
	}

private:
	Q_DISABLE_COPY_MOVE(LogCapture)

	static inline QByteArray s_baCategory;
	static inline QStringList s_slMessages;
	static inline QtMessageHandler s_pOldHandler = nullptr;

	static void handle(QtMsgType type, const QMessageLogContext& ctx,
		const QString& sMsg)
	{
		if (s_baCategory == ctx.category)
			s_slMessages << sMsg;
		s_pOldHandler(type, ctx, sMsg);
	}
};

} // namespace

/**
 * Takes the web links that would open in a browser.
 */
class LinkReceiver : public QObject
{
	Q_OBJECT

public:
	/** The received links. */
	QList<QUrl> m_listUrls;

public slots:
	void openUrl(const QUrl& url) { m_listUrls << url; }
};

class TestEditor : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void init();
	void cleanup();
	void managerAddRemove();
	void managerWarnFlag();
	void openFile();
	void cursorRoundTrip();
	void cursorTabColumns();
	void cursorBeyondEnd();
	void wordAndSelection();
	void bookmarks();
	void bookmarkActions();
	void readOnly();
	void modifiedAndUndo();
	void saveEmitsFileSaved();
	void newFileSave();
	void tabWidth();
	void layoutSignals();
	void minimumWidths();
	void previewImages();
	void previewSpecialFiles();
	void previewStyleSheets();
	void previewEmbeddedImage();
	void previewPixelRatio();
	void previewImageWidth();
	void previewRotatedImage();
	void previewScroll();
	void previewFlatImage();
	void previewUnusedImages();
	void previewHtml_data();
	void previewHtml();
	void previewOpenTag_data();
	void previewOpenTag();
	void previewHtmlImageSize();
	void previewHtmlImageNoNumber_data();
	void previewHtmlImageNoNumber();
	void previewTagsInLinks();
	void previewManyTags();
	void previewSections();
	void previewFileLinks_data();
	void previewFileLinks();
	void previewWebLinks();
	void previewWebLinkFailed();
	void previewClick();
	void previewPalette();
	void previewShown();
	void previewNotShown();
	void previewSaveAs();
	void previewText();
	void previewReload();
	void previewDelay();
	void previewFont();
	void previewHiddenPage();
	void previewRenderedOnce();
	void previewWidthWhileHidden();
	void previewFocus();
	void previewSizes();
	void previewTagList();
	void previewNarrow();
	void previewNarrowResize();
	void previewSwitchedOff();
	void previewClosed();
	void tagSortSignal();
	void tagHighlight();
	void contextMenu();
	void gotoLine();
	void completionModelData();
	void completionMessages();
	void completionPrefixFilter();
	void completionInsert();
	void autoCompletion();
	void cursorMoveAborts();
	void dropSignal();

private:
	QTemporaryDir m_tmp;
	int m_nCopies = 0;

	QString copySample(const QString& sName);
	QString newDir();
	bool openPath(EditorPage& page, const QString& sPath);
	PagePtr newPage(EditorManager& mgr, QMenu* pMenu = nullptr);
	bool openSample(EditorPage& page, const QString& sName = "main.c",
		QString* pPath = nullptr);
	bool waitForTags(EditorPage& page, int nTags = 7);
	void useCscope(const QString& sOut);
	QString setCscopeLog();
	SymbolCompletion* completion(EditorPage& page);
	bool waitShown(QSignalSpy& spy, int nTimeout = 5000);
	void appendLine(EditorPage& page, const QString& sText);
	bool startLogCompletion(EditorPage& page);
};

/**
 * Copies a file of the sample project into the temporary directory.
 * Each call creates a new copy, so tests never share files.
 */
QString TestEditor::copySample(const QString& sName)
{
	const QString sDir = m_tmp.path() + QStringLiteral("/copy%1").arg(++m_nCopies);
	QDir().mkpath(sDir);
	const QString sPath = sDir + QLatin1Char('/') + sName;
	if (!QFile::copy(fixture(QStringLiteral("tests/tooldata/sample/src/") + sName),
		sPath)) {
		return QString();
	}
	QFile::setPermissions(sPath, QFile::ReadOwner | QFile::WriteOwner);
	return sPath;
}

/**
 * @return	The path of a new directory, empty if it cannot be created
 */
QString TestEditor::newDir()
{
	const QString sDir = m_tmp.path() + QStringLiteral("/dir%1").arg(++m_nCopies);
	return QDir().mkpath(sDir) ? sDir : QString();
}

/**
 * Opens a file and waits until it is loaded.
 */
bool TestEditor::openPath(EditorPage& page, const QString& sPath)
{
	QSignalSpy spy(&page, &EditorPage::fileOpened);
	page.open(sPath);
	return spy.count() > 0 || spy.wait(5000);
}

PagePtr TestEditor::newPage(EditorManager& mgr, QMenu* pMenu)
{
	KTextEditor::Document* pDoc = mgr.add();
	if (!pDoc)
		return nullptr;

	PagePtr pPage(new EditorPage(pDoc, pMenu));
	pPage->resize(900, 600);
	pPage->show();
	if (!QTest::qWaitForWindowExposed(pPage.get()))
		return nullptr;

	return pPage;
}

bool TestEditor::openSample(EditorPage& page, const QString& sName,
	QString* pPath)
{
	QSignalSpy spy(&page, &EditorPage::fileOpened);
	const QString sPath = copySample(sName);
	if (sPath.isEmpty())
		return false;

	if (pPath)
		*pPath = sPath;

	page.open(sPath);
	return spy.count() > 0 || spy.wait(5000);
}

bool TestEditor::waitForTags(EditorPage& page, int nTags)
{
	QTreeWidget* pTree = page.getTagList()->getList();
	return QTest::qWaitFor([&]() {
		return pTree->topLevelItemCount() == nTags;
	}, 5000);
}

void TestEditor::useCscope(const QString& sOut)
{
	qputenv("KSCOPE_FAKE_CSCOPE_OUT",
		fixture(QStringLiteral("tests/fixtures/editor/") + sOut).toLocal8Bit());
}

QString TestEditor::setCscopeLog()
{
	const QString sLog = m_tmp.path() + QStringLiteral("/cscope%1.log").arg(++m_nCopies);
	qputenv("KSCOPE_FAKE_CSCOPE_LOG", sLog.toLocal8Bit());
	return sLog;
}

SymbolCompletion* TestEditor::completion(EditorPage& page)
{
	return page.findChild<SymbolCompletion*>();
}

bool TestEditor::waitShown(QSignalSpy& spy, int nTimeout)
{
	return spy.count() > 0 || spy.wait(nTimeout);
}

/**
 * Adds a line at the end of the document and puts the cursor at its end.
 */
void TestEditor::appendLine(EditorPage& page, const QString& sText)
{
	KTextEditor::Document* pDoc = page.getDocument();
	pDoc->insertText(pDoc->documentEnd(), QLatin1Char('\n') + sText);
	page.getView()->setCursorPosition(pDoc->documentEnd());
}

/**
 * Opens main.c, puts the cursor after "log_" on line 11 (inside log_msg) and
 * runs a manual completion against complete-log.out.
 */
bool TestEditor::startLogCompletion(EditorPage& page)
{
	useCscope(QStringLiteral("complete-log.out"));
	if (!openSample(page))
		return false;

	// Line 11 is "\tlog_msg(...)": with tab width 8, display column 13 is
	// character column 5, right after "log_"
	page.setTabWidth(8);
	page.setCursorPos(11, 13);
	if (page.getView()->cursorPosition() != KTextEditor::Cursor(10, 5))
		return false;

	QSignalSpy spy(completion(page), &SymbolCompletion::completionShown);
	page.slotCompleteSymbol();
	return waitShown(spy);
}

void TestEditor::initTestCase()
{
	// KScope sets the availability from the checks of the tools; this test runs
	// them without a KScope
	BaseTool::setAvailable(BaseTool::Cscope, true);
	BaseTool::setAvailable(BaseTool::Ctags, true);
	BaseTool::setAvailable(BaseTool::Dot, true);

	QVERIFY(m_tmp.isValid());
	QStandardPaths::setTestModeEnabled(true);
	QLoggingCategory::setFilterRules(QStringLiteral("kscope.editor.*.debug=true"));
	KLocalizedString::setApplicationDomain("kscope2");
	QVERIFY(KTextEditor::Editor::instance());

	CtagsTool::setProgramPath(fixture(QStringLiteral(
		"tests/fixtures/fake-ctags.sh")));
	qputenv("KSCOPE_FAKE_CTAGS_OUT", fixture(QStringLiteral(
		"tests/tooldata/fixtures/ctags/src_main.c.out")).toLocal8Bit());
	CscopeTool::setProgramPath(fixture(QStringLiteral(
		"tests/fixtures/fake-cscope.sh")));
	CscopeTool::init(QDir::tempPath(), 0);
	useCscope(QStringLiteral("complete-none.out"));
}

void TestEditor::init()
{
	EditorPage::setDefaultPrefs(EditorPrefs());
	EditorPage::setDefaultLayout(true, {});
	EditorPage::setDefaultPreview(false, {});
	EditorManager::setWarnModifiedOnDisk(true);
	SymbolCompletion::initAutoCompletion(false, 3, 500, 100);
	qunsetenv("KSCOPE_FAKE_CSCOPE_LOG");
}

void TestEditor::cleanup()
{
	qunsetenv("KSCOPE_FAKE_CSCOPE_LOG");
}

void TestEditor::managerAddRemove()
{
	EditorManager mgr;
	KTextEditor::Document* pDoc1 = mgr.add();
	KTextEditor::Document* pDoc2 = mgr.add();
	QVERIFY(pDoc1);
	QVERIFY(pDoc2);
	QVERIFY(pDoc1 != pDoc2);
	QCOMPARE(pDoc1->parent(), &mgr);
	QCOMPARE(pDoc2->parent(), &mgr);

	QPointer<KTextEditor::Document> pFirst(pDoc1);
	mgr.remove(pDoc1);
	QVERIFY(pFirst.isNull());
	mgr.remove(nullptr);

	// Documents that are still open are deleted with the manager
	QPointer<KTextEditor::Document> pOpen;
	{
		EditorManager mgrShort;
		pOpen = mgrShort.add();
		QVERIFY(!pOpen.isNull());
	}
	QVERIFY(pOpen.isNull());
}

void TestEditor::managerWarnFlag()
{
	QTest::failOnWarning(QRegularExpression(
		QStringLiteral("no KTextEditor|failed to create")));

	EditorManager mgr;
	QVERIFY(EditorManager::isWarnModifiedOnDisk());
	EditorManager::setWarnModifiedOnDisk(false);
	QVERIFY(mgr.add());
	mgr.applyPrefs();
	QVERIFY(!EditorManager::isWarnModifiedOnDisk());
	EditorManager::setWarnModifiedOnDisk(true);
	mgr.applyPrefs();
	QVERIFY(EditorManager::isWarnModifiedOnDisk());
}

void TestEditor::openFile()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);

	QSignalSpy spyCursor(pPage.get(), &EditorPage::cursorPosChanged);
	QVERIFY(openSample(*pPage));
	QVERIFY2(pPage->getFilePath().endsWith(QStringLiteral("/main.c")),
		qPrintable(pPage->getFilePath()));
	QCOMPARE(pPage->getFileName(), QStringLiteral("main.c"));
	QVERIFY(pPage->isWritable());
	QVERIFY(!pPage->isNewFile());

	uint nLine = 0, nCol = 0;
	QVERIFY(pPage->getCursorPos(nLine, nCol));
	QCOMPARE(nLine, 1u);
	QCOMPARE(nCol, 1u);

	spyCursor.clear();
	pPage->setEditorFocus();
	QVERIFY(spyCursor.count() >= 1);
	QCOMPARE(spyCursor.last().at(0).toUInt(), 1u);
	QCOMPARE(spyCursor.last().at(1).toUInt(), 1u);

	QVERIFY2(waitForTags(*pPage), qPrintable(QString::number(
		pPage->getTagList()->getList()->topLevelItemCount())));
}

void TestEditor::cursorRoundTrip()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openSample(*pPage));

	QVERIFY(pPage->setCursorPos(19, 1));
	uint nLine = 0, nCol = 0;
	QVERIFY(pPage->getCursorPos(nLine, nCol));
	QCOMPARE(nLine, 19u);
	QCOMPARE(nCol, 1u);
	QCOMPARE(pPage->getLineContents(19), QStringLiteral("static int run_app(void)"));
	QVERIFY(pPage->getLineContents(0).isEmpty());
}

void TestEditor::cursorTabColumns()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openSample(*pPage));
	KTextEditor::View* pView = pPage->getView();

	// Line 11 is "\tlog_msg(...)": display column 9 is the "l"
	pPage->setTabWidth(8);
	QVERIFY(pPage->setCursorPos(11, 9));
	QCOMPARE(pView->cursorPosition(), KTextEditor::Cursor(10, 1));
	uint nLine = 0, nCol = 0;
	QVERIFY(pPage->getCursorPos(nLine, nCol));
	QCOMPARE(nLine, 11u);
	QCOMPARE(nCol, 9u);

	// Line 13 starts with two tabs
	QVERIFY(pPage->setCursorPos(13, 17));
	QCOMPARE(pView->cursorPosition(), KTextEditor::Cursor(12, 2));

	pPage->setTabWidth(4);
	QVERIFY(pPage->setCursorPos(11, 5));
	QCOMPARE(pView->cursorPosition(), KTextEditor::Cursor(10, 1));
}

void TestEditor::cursorBeyondEnd()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openSample(*pPage));
	KTextEditor::Document* pDoc = pPage->getDocument();

	QVERIFY(pPage->setCursorPos(10000, 5));
	QCOMPARE(pPage->getView()->cursorPosition(),
		KTextEditor::Cursor(pDoc->lines() - 1, 0));
	QVERIFY(!pPage->setCursorPos(0, 1));
}

void TestEditor::wordAndSelection()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openSample(*pPage));
	pPage->setTabWidth(8);

	// Line 28: "\tlog_msg(name, count_items(ids, 3) + Count_Items(ids, 3));"
	const QString sLine = pPage->getDocument()->line(27);
	const int nWord = sLine.indexOf(QStringLiteral("count_items"));
	QVERIFY(nWord > 0);
	const int nChar = nWord + 3;

	// One leading tab (8 columns), then one column per character
	QVERIFY(pPage->setCursorPos(28, (uint)(8 + nChar - 1 + 1)));
	QCOMPARE(pPage->getView()->cursorPosition(), KTextEditor::Cursor(27, nChar));

	uint nPos = 0;
	QCOMPARE(pPage->getWordUnderCursor(&nPos), QStringLiteral("count_items"));
	QCOMPARE((int)nPos, nChar - nWord);
	QVERIFY(pPage->getSelection().isNull());
	QCOMPARE(pPage->getSuggestedText(), QStringLiteral("count_items"));

	const int nOther = sLine.indexOf(QStringLiteral("Count_Items"));
	QVERIFY(nOther > 0);
	pPage->getView()->setSelection(KTextEditor::Range(27, nOther, 27,
		nOther + 11));
	QCOMPARE(pPage->getSelection(), QStringLiteral("Count_Items"));
	QCOMPARE(pPage->getSuggestedText(), QStringLiteral("Count_Items"));
}

void TestEditor::bookmarks()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openSample(*pPage));

	pPage->addBookmark(18);
	pPage->addBookmark(6);
	pPage->addBookmark(100000);

	FileLocationList fll;
	pPage->getBookmarks(fll);
	QCOMPARE(fll.count(), 2);
	QCOMPARE(fll.at(0)->m_sPath, pPage->getFilePath());
	QCOMPARE(fll.at(0)->m_nLine, 6u);
	QCOMPARE(fll.at(0)->m_nCol, 0u);
	QCOMPARE(fll.at(1)->m_nLine, 18u);
	qDeleteAll(fll);

	// Global Bookmarks shows the stored 0-based line + 1
	QCOMPARE(pPage->getLineContents(18 + 1),
		QStringLiteral("static int run_app(void)"));
}

/**
 * The bookmark commands for the menu of the main window. They are not in the
 * Go menu of the editor any more, but still in its context menu.
 */
void TestEditor::bookmarkActions()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openSample(*pPage));

	QStringList slParents;
	const QDomNodeList listElements = pPage->getView()->domDocument()
		.elementsByTagName(QStringLiteral("Action"));
	for (int i = 0; i < listElements.size(); i++) {
		const QDomElement elem = listElements.at(i).toElement();
		if (elem.attribute(QStringLiteral("name")) ==
			QLatin1String("bookmarks")) {
			slParents << elem.parentNode().toElement().attribute(
				QStringLiteral("name"));
		}
	}
	QCOMPARE(slParents, QStringList{"ktexteditor_popup"});

	const auto find = [](const QList<QAction*>& listActions,
		const QString& sStart) -> QAction* {
		for (QAction* pAction : listActions) {
			if (pAction->objectName() == sStart ||
				pAction->text().remove('&').startsWith(sStart + ' ')) {
				return pAction;
			}
		}
		return nullptr;
	};
	const QString sToggle = QStringLiteral("bookmarks_toggle");
	const QString sClear = QStringLiteral("bookmarks_clear");

	// No bookmarks
	QList<QAction*> listActions = pPage->getBookmarkActions();
	QCOMPARE(listActions.size(), 2);
	QVERIFY(find(listActions, sToggle) != nullptr);
	QVERIFY(find(listActions, sToggle)->isEnabled());
	QVERIFY(find(listActions, sClear) != nullptr);
	QVERIFY(!find(listActions, sClear)->isEnabled());

	// Two bookmarks below the cursor
	pPage->addBookmark(6);
	pPage->addBookmark(18);
	pPage->setCursorPos(1);
	listActions = pPage->getBookmarkActions();
	QVERIFY(find(listActions, sToggle) != nullptr);
	QVERIFY(find(listActions, sClear) != nullptr);
	QVERIFY(find(listActions, sClear)->isEnabled());
	QVERIFY(find(listActions, QStringLiteral("bookmarks_next")) != nullptr);
	QVERIFY(find(listActions, QStringLiteral("7")) != nullptr);
	QVERIFY(find(listActions, QStringLiteral("19")) != nullptr);

	// The entries do not pile up
	const int nCount = listActions.size();
	listActions = pPage->getBookmarkActions();
	QCOMPARE(listActions.size(), nCount);

	find(listActions, QStringLiteral("19"))->trigger();
	QCOMPARE(pPage->getView()->cursorPosition().line(), 18);
}

void TestEditor::readOnly()
{
	{
		EditorManager mgr;
		EditorPage::setDefaultPrefs({true, true});
		PagePtr pPage = newPage(mgr);
		QVERIFY(pPage);
		QVERIFY(openSample(*pPage));
		QVERIFY(!pPage->getDocument()->isReadWrite());
		QVERIFY(!pPage->isWritable());

		EditorPage::setDefaultPrefs({false, true});
		pPage->applyPrefs();
		QVERIFY(pPage->getDocument()->isReadWrite());
		QVERIFY(pPage->isWritable());

		// Other preferences keep the mode that the user has set in the editor
		pPage->getDocument()->setReadWrite(false);
		EditorPage::setDefaultPrefs({false, false});
		pPage->applyPrefs();
		QVERIFY(!pPage->getDocument()->isReadWrite());

		// The read-only preference itself still changes it
		EditorPage::setDefaultPrefs({true, true});
		pPage->applyPrefs();
		QVERIFY(!pPage->getDocument()->isReadWrite());
		EditorPage::setDefaultPrefs({false, true});
		pPage->applyPrefs();
		QVERIFY(pPage->getDocument()->isReadWrite());
	}
	{
		// A file without write permission
		EditorManager mgr;
		PagePtr pPage = newPage(mgr);
		QVERIFY(pPage);
		const QString sPath = copySample(QStringLiteral("main.c"));
		QVERIFY(QFile::setPermissions(sPath, QFile::ReadOwner));
		QSignalSpy spy(pPage.get(), &EditorPage::fileOpened);
		pPage->open(sPath);
		QVERIFY(spy.count() || spy.wait(5000));
		QVERIFY(!pPage->isWritable());
		QVERIFY(!pPage->getDocument()->isReadWrite());
		QFile::setPermissions(sPath, QFile::ReadOwner | QFile::WriteOwner);
	}
}

void TestEditor::modifiedAndUndo()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openSample(*pPage));
	KTextEditor::Document* pDoc = pPage->getDocument();

	QSignalSpy spy(pPage.get(), &EditorPage::modified);
	pDoc->insertText(KTextEditor::Cursor(0, 0), QStringLiteral("x"));
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(1).toBool(), true);

	pDoc->insertText(KTextEditor::Cursor(0, 0), QStringLiteral("x"));
	QCOMPARE(spy.count(), 1);

	QVERIFY(QMetaObject::invokeMethod(pDoc, "undo"));
	QVERIFY(QMetaObject::invokeMethod(pDoc, "undo"));
	QCOMPARE(spy.count(), 2);
	QCOMPARE(spy.at(1).at(1).toBool(), false);
	QVERIFY(!pPage->isModified());
}

void TestEditor::saveEmitsFileSaved()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QString sPath;
	QVERIFY(openSample(*pPage, QStringLiteral("main.c"), &sPath));
	QVERIFY(waitForTags(*pPage));
	KTextEditor::Document* pDoc = pPage->getDocument();

	pDoc->insertText(KTextEditor::Cursor(0, 0), QStringLiteral("x"));
	QSignalSpy spySaved(pPage.get(), &EditorPage::fileSaved);
	QSignalSpy spyOpened(pPage.get(), &EditorPage::fileOpened);
	QSignalSpy spyModified(pPage.get(), &EditorPage::modified);
	pPage->save();
	QVERIFY(spySaved.count() || spySaved.wait(5000));
	QCOMPARE(spySaved.count(), 1);
	QCOMPARE(spySaved.at(0).at(0).toString(), sPath);
	QCOMPARE(spySaved.at(0).at(1).toBool(), false);
	QCOMPARE(spyModified.count(), 0);
	QVERIFY(spyOpened.count() >= 1);
	QVERIFY(readLines(sPath).value(0).startsWith(QLatin1Char('x')));
	QVERIFY(!pPage->isModified());

	// Nothing to save: no new signal
	pPage->save();
	QTest::qWait(300);
	QCOMPARE(spySaved.count(), 1);
}

void TestEditor::newFileSave()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QSignalSpy spy(pPage.get(), &EditorPage::newFile);
	pPage->setNewFile();
	QCOMPARE(spy.count(), 1);
	QVERIFY(pPage->isNewFile());
}

void TestEditor::tabWidth()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	pPage->setTabWidth(3);
	QCOMPARE(pPage->getDocument()->configValue(QStringLiteral("tab-width")).toInt(),
		3);
}

void TestEditor::layoutSignals()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QSplitter* pSplit = pPage->findChild<QSplitter*>();
	QVERIFY(pSplit);

	pPage->setLayout(true, {150, 600});
	QCoreApplication::processEvents();
	QSignalSpy spy(pPage.get(), &EditorPage::layoutSizesChanged);
	const int nOld = pSplit->sizes().at(0);

	// Only the user changes the stored sizes
	pSplit->setSizes({nOld + 10, 540});
	QCoreApplication::processEvents();
	pSplit->setSizes({nOld, 550});
	QCoreApplication::processEvents();
	QCOMPARE(spy.count(), 0);

	dragDivider(pSplit, 70);
	QVERIFY(spy.count() >= 1);
	const QList<int> listSizes = spy.last().at(0).value<QList<int>>();
	QCOMPARE(listSizes, pSplit->sizes());
	QCOMPARE(listSizes.at(0), nOld + 70);

	// Pages laid out afterwards use the reported sizes
	PagePtr pPage2 = newPage(mgr);
	QVERIFY(pPage2);
	pPage2->applyDefaultLayout();
	QCOMPARE(pPage2->findChild<QSplitter*>()->sizes().at(0), listSizes.at(0));

	pPage->setLayout(false, {});
	QVERIFY(!pPage->getTagList()->isVisible());
}

// Neither the tag list nor the editor can be dragged to nothing
void TestEditor::minimumWidths()
{
	const int MIN_TAG_LIST = 80, MIN_EDITOR = 200;
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	pPage->resize(800, 400);
	pPage->show();
	pPage->setLayout(true, {200, 600});
	QVERIFY(QTest::qWaitForWindowExposed(pPage.get()));
	QSplitter* pSplit = pPage->findChild<QSplitter*>();
	QVERIFY(pSplit);
	const auto drag = [pSplit](int nDistance) {
		dragDivider(pSplit, nDistance);
	};

	const int nOld = pSplit->sizes().at(0);
	drag(50);
	QVERIFY(pSplit->sizes().at(0) > nOld);
	drag(-1000);
	QVERIFY2(pSplit->sizes().at(0) >= MIN_TAG_LIST,
		qPrintable(QString::number(pSplit->sizes().at(0))));
	drag(2000);
	QVERIFY2(pSplit->sizes().at(1) >= MIN_EDITOR,
		qPrintable(QString::number(pSplit->sizes().at(1))));

	// Sizes stored while one of them was collapsed
	pPage->setLayout(true, {0, 800});
	QVERIFY(pSplit->sizes().at(0) >= MIN_TAG_LIST);
	pPage->setLayout(true, {800, 0});
	QVERIFY(pSplit->sizes().at(1) >= MIN_EDITOR);

	// The tag list can still be hidden
	pPage->setLayout(false, {});
	QVERIFY(!pPage->getTagList()->isVisible());
	QTRY_COMPARE(pPage->getView()->width(), pPage->width());
}

// Images are found beside the file, and nothing is loaded from the network
void TestEditor::previewImages()
{
	const QString sDir = newDir();
	QVERIFY(QDir().mkpath(sDir + QStringLiteral("/pics")));
	QVERIFY(writeImage(sDir + QStringLiteral("/small.png"), 40));
	QVERIFY(writeImage(sDir + QStringLiteral("/pics/my wide.png"), 3000));

	MarkdownPreview preview;
	preview.resize(500, 400);
	preview.show();
	QVERIFY(QTest::qWaitForWindowExposed(&preview));

	QVERIFY(writeFile(sDir + QStringLiteral("/bad.png"), QStringLiteral("text")));
	QTest::ignoreMessage(QtWarningMsg,
		QRegularExpression(QStringLiteral("cannot read image.*bad\\.png")));
	QByteArray baImage;
	QBuffer buffer(&baImage);
	QVERIFY(buffer.open(QIODevice::WriteOnly));
	QImage embedded(3, 3, QImage::Format_RGB32);
	embedded.fill(Qt::red);
	QVERIFY(embedded.save(&buffer, "PNG"));
	const QString sData = QString::fromLatin1(baImage.toBase64());
	const QString sText = QStringLiteral("# Title\n\n![s](small.png)\n\n"
		"![w](pics/my%20wide.png)\n\n![m](missing.png)\n\n"
		"![n](http://localhost:1/net.png)\n\n![b](bad.png)\n\n![d](pics)\n\n") +
		QStringLiteral("![e](data:image/png;base64,%1)\n").arg(sData);
	const QUrl url = QUrl::fromLocalFile(sDir + QStringLiteral("/a.md"));
	preview.showMarkdown(sText, url);

	const QList<int> listWidths = imageWidths(preview);
	const int nMax = preview.viewport()->width() -
		2 * qCeil(preview.document()->documentMargin());
	QCOMPARE(listWidths, QList<int>({40, nMax, 16, 16, 16, 16, 3}));
	QCOMPARE(preview.horizontalScrollBar()->maximum(), 0);

	// The damaged image is reported only once
	QTest::failOnWarning(QRegularExpression(QStringLiteral("cannot read image")));
	preview.showMarkdown(sText + QStringLiteral("\nMore\n"), url);
	QCOMPARE(imageWidths(preview), listWidths);

	// It is read again after it was repaired
	QTest::qWait(20);
	QVERIFY(writeImage(sDir + QStringLiteral("/bad.png"), 70));
	preview.showMarkdown(sText, url);
	QCOMPARE(imageWidths(preview).at(4), 70);

	// A changed image is read again
	QVERIFY(writeImage(sDir + QStringLiteral("/small.png"), 50));
	QFile file(sDir + QStringLiteral("/small.png"));
	QVERIFY(file.open(QIODevice::ReadWrite));
	QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(10),
		QFileDevice::FileModificationTime));
	file.close();
	preview.showMarkdown(sText, url);
	QCOMPARE(imageWidths(preview).constFirst(), 50);

	preview.showMarkdown(QString(), url);
	QVERIFY(preview.toPlainText().isEmpty());
}

// Pipes and devices are not read, as this could block the program
void TestEditor::previewSpecialFiles()
{
	const QString sPipe = newDir() + QStringLiteral("/pipe.png");
	QCOMPARE(::mkfifo(QFile::encodeName(sPipe).constData(), 0600), 0);

	MarkdownPreview preview;
	for (const QString& sPath : {sPipe, QStringLiteral("/dev/zero"),
		QStringLiteral("/dev/ptmx")}) {
		QTest::ignoreMessage(QtWarningMsg, QRegularExpression(
			QStringLiteral("cannot read image.*%1.*not a regular file")
			.arg(QRegularExpression::escape(sPath))));
		preview.showMarkdown(QStringLiteral("![x](%1)\n").arg(sPath),
			QUrl::fromLocalFile(QStringLiteral("/top/a.md")));
		QCOMPARE(imageWidths(preview), QList<int>{16});
	}
}

// Style sheets are not loaded: QTextDocument would read any file, also a pipe
void TestEditor::previewStyleSheets()
{
	const QString sDir = newDir();
	QCOMPARE(::mkfifo(QFile::encodeName(sDir + QStringLiteral("/pipe"))
		.constData(), 0600), 0);
	QVERIFY(writeFile(sDir + QStringLiteral("/a.css"),
		QStringLiteral("p { color: #ff0000 }")));

	MarkdownPreview preview;
	const QUrl url = QUrl::fromLocalFile(sDir + QStringLiteral("/a.md"));
	for (const char* szFile : {"a.css", "pipe"}) {
		// The style only applies to the HTML that it is a part of
		preview.showMarkdown(QStringLiteral("<style>@import url(\"%1\");</style>"
			"<p>Text</p>\n").arg(QLatin1String(szFile)), url);
		QCOMPARE(preview.toPlainText().trimmed(), QStringLiteral("Text"));
		const QTextCursor cur = preview.document()->find(QStringLiteral("Text"));
		QVERIFY(!cur.isNull());
		QVERIFY(cur.charFormat().foreground().color() != QColor(0xff, 0, 0));
	}
	QCOMPARE(preview.loadResource(QTextDocument::StyleSheetResource,
		QUrl(QStringLiteral("a.css"))), QVariant(QByteArray("")));
}

// Images inside the text are made smaller, too, and follow the width
void TestEditor::previewEmbeddedImage()
{
	QByteArray baImage;
	QBuffer buffer(&baImage);
	QVERIFY(buffer.open(QIODevice::WriteOnly));
	QImage image(3000, 20, QImage::Format_RGB32);
	image.fill(Qt::red);
	QVERIFY(image.save(&buffer, "PNG"));

	MarkdownPreview preview;
	preview.resize(500, 400);
	preview.show();
	QVERIFY(QTest::qWaitForWindowExposed(&preview));
	preview.showMarkdown(QStringLiteral("![a](data:image/png;base64,%1)\n\n"
		"![b](data:image/png,%2)\n\n![c](data:image/png;base64,AAAA)\n")
		.arg(QString::fromLatin1(baImage.toBase64()),
		QString::fromLatin1(baImage.toPercentEncoding())),
		QUrl::fromLocalFile(QStringLiteral("/top/a.md")));
	const auto maxWidth = [&preview]() {
		return preview.viewport()->width() -
			2 * qCeil(preview.document()->documentMargin());
	};
	QCOMPARE(imageWidths(preview), QList<int>({maxWidth(), maxWidth(), 16}));
	QCOMPARE(preview.horizontalScrollBar()->maximum(), 0);

	preview.resize(350, 400);
	QTRY_COMPARE(imageWidths(preview), QList<int>({maxWidth(), maxWidth(), 16}));
	QCOMPARE(preview.horizontalScrollBar()->maximum(), 0);
}

// A wide image keeps the pixels that the screen can show
void TestEditor::previewPixelRatio()
{
	class Preview : public MarkdownPreview
	{
	public:
		qreal m_dRatio = 2;

	protected:
		int metric(PaintDeviceMetric m) const override
		{
			if (m == PdmDevicePixelRatio)
				return qRound(m_dRatio);
			if (m == PdmDevicePixelRatioScaled)
				return qRound(m_dRatio * devicePixelRatioFScale());
			return MarkdownPreview::metric(m);
		}
	};

	const QString sDir = newDir();
	QVERIFY(writeImage(sDir + QStringLiteral("/wide.png"), 3000));
	QVERIFY(writeImage(sDir + QStringLiteral("/small.png"), 40));

	Preview preview;
	preview.resize(500, 400);
	preview.show();
	QVERIFY(QTest::qWaitForWindowExposed(&preview));
	QCOMPARE(preview.devicePixelRatioF(), 2.0);
	preview.showMarkdown(QStringLiteral("![w](wide.png)\n\n![s](small.png)\n"),
		QUrl::fromLocalFile(sDir + QStringLiteral("/a.md")));
	const int nMax = preview.viewport()->width() -
		2 * qCeil(preview.document()->documentMargin());
	QCOMPARE(imageWidths(preview), QList<int>({nMax, 40}));
	QCOMPARE(shownImages(preview).constFirst().width(), 2 * nMax);
	QCOMPARE(preview.horizontalScrollBar()->maximum(), 0);

	// Another screen
	preview.m_dRatio = 1;
	QEvent event(QEvent::DevicePixelRatioChange);
	QApplication::sendEvent(&preview, &event);
	QCOMPARE(imageWidths(preview), QList<int>({nMax, 40}));
	QCOMPARE(shownImages(preview).constFirst().width(), nMax);
	QCOMPARE(preview.horizontalScrollBar()->maximum(), 0);
}

// The images follow the width of the preview
void TestEditor::previewImageWidth()
{
	const QString sReadme = fixture(QStringLiteral("README.md"));
	QFile file(sReadme);
	QVERIFY(file.open(QIODevice::ReadOnly));

	MarkdownPreview preview;
	preview.resize(500, 400);
	preview.show();
	QVERIFY(QTest::qWaitForWindowExposed(&preview));
	preview.showMarkdown(QString::fromUtf8(file.readAll()),
		QUrl::fromLocalFile(sReadme));

	for (const int nWidth : {500, 350, 600}) {
		preview.resize(nWidth, 400);
		const int nMax = nWidth - 2 * qCeil(preview.document()->documentMargin());
		QTRY_VERIFY(!imageWidths(preview).isEmpty() &&
			imageWidths(preview).constFirst() ==
			nMax - (nWidth - preview.viewport()->width()));
		QCOMPARE(preview.horizontalScrollBar()->maximum(), 0);
	}
}

// A photo is shown upright, as its EXIF data say
void TestEditor::previewRotatedImage()
{
	if (!QImageReader::supportedImageFormats().contains("jpeg"))
		QSKIP("Qt cannot read JPEG files here");

	QByteArray baImage;
	QBuffer buffer(&baImage);
	QVERIFY(buffer.open(QIODevice::WriteOnly));
	QImage image(40, 20, QImage::Format_RGB32);
	image.fill(Qt::blue);
	QVERIFY(image.save(&buffer, "JPEG"));

	const QString sDir = newDir();
	const auto save = [&sDir, &baImage](const QString& sName) {
		QFile file(sDir + QLatin1Char('/') + sName);
		return file.open(QIODevice::WriteOnly) &&
			file.write(baImage) == baImage.size();
	};
	QVERIFY(save(QStringLiteral("plain.jpg")));

	// After the start marker of the file: one entry, the orientation (0x112) with the
	// value 6, a rotation by 90 degrees
	baImage.insert(2, QByteArray::fromHex("ffe1 0022 457869660000"
		"49492a00 08000000 0100 1201 0300 01000000 06000000 00000000"));
	QVERIFY(save(QStringLiteral("rotated.jpg")));

	MarkdownPreview preview;
	preview.resize(400, 300);
	preview.showMarkdown(QStringLiteral("![a](plain.jpg) ![b](rotated.jpg)\n"),
		QUrl::fromLocalFile(sDir + QStringLiteral("/a.md")));
	QCOMPARE(imageWidths(preview), QList<int>({40, 20}));
}

// A change of the text does not move the page, another file starts at the top
void TestEditor::previewScroll()
{
	QString sText;
	for (int i = 0; i < 300; i++)
		sText += QStringLiteral("Paragraph %1\n\n").arg(i);

	MarkdownPreview preview;
	preview.resize(400, 300);
	preview.show();
	QVERIFY(QTest::qWaitForWindowExposed(&preview));
	preview.showMarkdown(sText, QUrl::fromLocalFile(QStringLiteral("/a/a.md")));
	QVERIFY(preview.verticalScrollBar()->maximum() > 3000);
	preview.verticalScrollBar()->setValue(3000);
	preview.showMarkdown(sText + QStringLiteral("End\n"),
		QUrl::fromLocalFile(QStringLiteral("/a/a.md")));
	QCOMPARE(preview.verticalScrollBar()->value(), 3000);
	QCoreApplication::processEvents();
	QCOMPARE(preview.verticalScrollBar()->value(), 3000);
	preview.showMarkdown(sText, QUrl::fromLocalFile(QStringLiteral("/a/b.md")));
	QCOMPARE(preview.verticalScrollBar()->value(), 0);

	// A long line of code needs horizontal scrolling
	const QString sCode = QStringLiteral("```\n%1\n```\n\n").arg(
		QString(300, QLatin1Char('x')));
	preview.showMarkdown(sCode, QUrl::fromLocalFile(QStringLiteral("/a/b.md")));
	QVERIFY(preview.horizontalScrollBar()->maximum() > 200);
	preview.horizontalScrollBar()->setValue(200);
	preview.showMarkdown(sCode + QStringLiteral("End\n"),
		QUrl::fromLocalFile(QStringLiteral("/a/b.md")));
	QCOMPARE(preview.horizontalScrollBar()->value(), 200);
	QCoreApplication::processEvents();
	QCOMPARE(preview.horizontalScrollBar()->value(), 200);
	preview.showMarkdown(sCode, QUrl::fromLocalFile(QStringLiteral("/a/a.md")));
	QCOMPARE(preview.horizontalScrollBar()->value(), 0);
}

/**
 * A wide image that is only a few pixels high does not vanish when it is made
 * smaller.
 */
void TestEditor::previewFlatImage()
{
	const QString sDir = newDir();
	QImage image(2000, 1, QImage::Format_RGB32);
	image.fill(Qt::red);
	QVERIFY(image.save(sDir + QStringLiteral("/line.png")));

	MarkdownPreview preview;
	preview.resize(400, 300);
	preview.show();
	QVERIFY(QTest::qWaitForWindowExposed(&preview));
	preview.showMarkdown(QStringLiteral("![](line.png)\n"),
		QUrl::fromLocalFile(sDir + QStringLiteral("/a.md")));
	const QImage shown = preview.loadResource(QTextDocument::ImageResource,
		QUrl(QStringLiteral("line.png"))).value<QImage>();
	QCOMPARE(shown.height(), 1);
	const qreal dWidth = shown.deviceIndependentSize().width();
	QVERIFY2(dWidth > 100 && dWidth < 400, qPrintable(QString::number(dWidth)));
	QCOMPARE(shown.pixelColor(0, 0), QColor(Qt::red));
}

// Images are read once, and forgotten when the text does not have them any more
void TestEditor::previewUnusedImages()
{
	const QString sDir = newDir();
	QVERIFY(writeImage(sDir + QStringLiteral("/a b.png"), 30));
	QVERIFY(writeImage(sDir + QStringLiteral("/sized.png"), 30));

	MarkdownPreview preview;
	preview.resize(500, 400);
	preview.show();
	QVERIFY(QTest::qWaitForWindowExposed(&preview));

	const LogCapture log("kscope.editor.preview");
	const auto show = [&preview, &sDir](const QString& sText) {
		preview.showMarkdown(sText,
			QUrl::fromLocalFile(sDir + QStringLiteral("/a.md")));
		preview.grab();
	};
	const auto loaded = [&log]() {
		return log.messages(QStringLiteral("image loaded")).size();
	};
	const QString sText = QStringLiteral("![a](a%20b.png)\n\n"
		"<img src=\"sized.png\" width=\"20\" height=\"20\">\n\n");

	show(sText);
	QCOMPARE(loaded(), 2);
	show(sText + QStringLiteral("More\n"));
	show(sText + QStringLiteral("Even more\n"));
	QCOMPARE(loaded(), 2);

	show(QStringLiteral("No images\n"));
	QCOMPARE(log.messages(QStringLiteral("unused images removed: 2")).size(), 1);
	show(sText);
	QCOMPARE(loaded(), 4);
}

void TestEditor::previewHtml_data()
{
	QTest::addColumn<QString>("sText");
	QTest::addColumn<QString>("sShown");

	// U+FFFC stands for an image or a line. Empty lines are left out
	QTest::newRow("line break") << "one<br>two" << "one|two";
	QTest::newRow("line break, closed") << "one<br/>two" << "one|two";
	QTest::newRow("upper case") << "one<BR>two" << "one|two";
	QTest::newRow("line break alone") << "<br>" << "";
	QTest::newRow("image") << "a <img src=\"i.png\"> b" << "a \uFFFC b";
	QTest::newRow("no quotes") << "a <img src=i.png> b" << "a \uFFFC b";
	QTest::newRow("bracket in a value")
		<< "a <img alt=\"x > y\" src='i.png'> b" << "a \uFFFC b";
	QTest::newRow("several lines") << "a <img\n  src=\"i.png\"\n> b"
		<< "a \uFFFC b";
	QTest::newRow("end tag") << "a <img src=\"i.png\"></img> b" << "a \uFFFC b";
	QTest::newRow("in a paragraph")
		<< "<p align=\"center\">\n  <img src=\"i.png\">\n</p>" << "\uFFFC";
	QTest::newRow("comment") << "<!-- a <br> b -->" << "";

	// Code is shown as it was written
	QTest::newRow("code span") << "use `<br>` here" << "use <br> here";
	QTest::newRow("code span and tag") << "`<br>` a<br>b" << "<br> a|b";
	QTest::newRow("code block") << "```\n<img src=\"i.png\">\n<br>\n```"
		<< "<img src=\"i.png\">|<br>";
	QTest::newRow("indented code") << "    <hr>" << "<hr>";
	QTest::newRow("escaped") << "a \\<br> b" << "a <br> b";
	QTest::newRow("other tag") << "a <kbd>F1</kbd> b" << "a F1 b";
}

void TestEditor::previewOpenTag_data()
{
	QTest::addColumn<QString>("sText");
	QTest::addColumn<QString>("sShown");
	QTest::addColumn<QString>("sNext");

	// The next paragraph has the quotation mark that ends an open value
	QTest::newRow("no bracket") << "a <br b" << "a <br b" << "Some text";
	QTest::newRow("quoted value") << "a <img src=\"i.png\""
		<< "a <img src=\"i.png\"" << "Some text";
	QTest::newRow("open value") << "a <img alt=\"i" << "a <img alt=\"i"
		<< "It is 5\" wide";
	QTest::newRow("open value, single quote") << "a <img alt='i"
		<< "a <img alt='i" << "It is 5' wide";
	QTest::newRow("code span") << "a `<input x` b" << "a <input x b"
		<< "Some text";
}

/**
 * A tag that is not finished, as while it is typed, does not take the bracket of a
 * quotation that follows.
 */
void TestEditor::previewOpenTag()
{
	QFETCH(QString, sText);
	QFETCH(QString, sShown);
	QFETCH(QString, sNext);

	for (const char* szEmpty : {"\n\n", "\n \t\n"}) {
		MarkdownPreview preview;
		preview.showMarkdown(sText + QLatin1String(szEmpty) + sNext +
			QStringLiteral("\n\n> Quoted\n"),
			QUrl::fromLocalFile(QStringLiteral("/top/a.md")));

		QCOMPARE(preview.document()->begin().text().trimmed(), sShown);
		const QTextBlock block = preview.document()->lastBlock();
		QCOMPARE(block.text(), QStringLiteral("Quoted"));
		QCOMPARE(block.blockFormat().intProperty(QTextFormat::BlockQuoteLevel), 1);
	}
}

/**
 * Tags without an end tag do not hide the rest of the text, and code with such tags
 * is not changed.
 */
void TestEditor::previewHtml()
{
	QFETCH(QString, sText);
	QFETCH(QString, sShown);

	const QString sDir = newDir();
	QVERIFY(writeImage(sDir + QStringLiteral("/i.png"), 30));
	MarkdownPreview preview;
	preview.showMarkdown(sText + QStringLiteral("\n\n# Head\n\nEnd\n"),
		QUrl::fromLocalFile(sDir + QStringLiteral("/a.md")));

	QStringList slLines;
	const QStringList slAll = preview.toPlainText().split(QLatin1Char('\n'));
	for (const QString& sLine : slAll) {
		if (!sLine.trimmed().isEmpty())
			slLines << sLine.trimmed();
	}
	QStringList slExpected = sShown.split(QLatin1Char('|'), Qt::SkipEmptyParts);
	slExpected << QStringLiteral("Head") << QStringLiteral("End");
	QCOMPARE(slLines, slExpected);
}

// Images fit in the preview, also with a size in their tag
void TestEditor::previewHtmlImageSize()
{
	const QString sDir = newDir();
	QImage image(3000, 1000, QImage::Format_RGB32);
	image.fill(Qt::blue);
	QVERIFY(image.save(sDir + QStringLiteral("/w.png")));

	MarkdownPreview preview;
	preview.resize(400, 400);
	preview.show();
	QVERIFY(QTest::qWaitForWindowExposed(&preview));
	const auto maxWidth = [&preview]() {
		return preview.viewport()->width() -
			2 * qCeil(preview.document()->documentMargin());
	};
	const auto imageSize = [&preview]() {
		for (QTextBlock block = preview.document()->begin(); block.isValid();
			block = block.next()) {
			for (auto itr = block.begin(); !itr.atEnd(); ++itr) {
				const QTextCharFormat fmt = itr.fragment().charFormat();
				if (fmt.isImageFormat()) {
					return QSizeF(fmt.toImageFormat().width(),
						fmt.toImageFormat().height());
				}
			}
		}
		return QSizeF(-1, -1);
	};
	const auto show = [&preview, &sDir](const char* szAttributes) {
		preview.showMarkdown(QStringLiteral("a <img src=\"w.png\" %1/> b\n")
			.arg(QLatin1String(szAttributes)),
			QUrl::fromLocalFile(sDir + QStringLiteral("/a.md")));
	};

	for (const char* szAttributes : {"width=\"800\"", "height=\"900\"",
		"width=\"800\" height=\"200\""}) {
		show(szAttributes);
		QVERIFY2(preview.horizontalScrollBar()->maximum() == 0, szAttributes);
	}
	QCOMPARE(imageSize(), QSizeF(maxWidth(), maxWidth() / 4.0));

	// The size follows the width of the preview, up to the one in the tag
	preview.resize(600, 400);
	QTRY_COMPARE(imageSize().width(), qreal(maxWidth()));
	preview.resize(1000, 400);
	QTRY_COMPARE(imageSize(), QSizeF(800, 200));

	// A size that fits is kept
	preview.resize(400, 400);
	show("width=\"200\"");
	QCOMPARE(imageSize().width(), 200.0);

	// The symbol of an image that is not shown can be stretched, too
	preview.showMarkdown(QStringLiteral(
		"<img src=\"http://localhost:1/n.png\" width=\"800\"/>\n"),
		QUrl::fromLocalFile(sDir + QStringLiteral("/a.md")));
	QCOMPARE(preview.horizontalScrollBar()->maximum(), 0);
	preview.resize(300, 400);
	QTRY_COMPARE(imageSize().width(), qreal(maxWidth()));
	QCOMPARE(preview.horizontalScrollBar()->maximum(), 0);

	// Also if it was not too wide at first
	preview.resize(1000, 400);
	QTRY_COMPARE(imageSize().width(), 800.0);
	preview.showMarkdown(QStringLiteral(
		"<img src=\"http://localhost:1/n.png\" width=\"600\"/>\n"),
		QUrl::fromLocalFile(sDir + QStringLiteral("/a.md")));
	QCOMPARE(imageSize().width(), 600.0);
	preview.resize(300, 400);
	QTRY_COMPARE(imageSize().width(), qreal(maxWidth()));
	QCOMPARE(preview.horizontalScrollBar()->maximum(), 0);
}

void TestEditor::previewHtmlImageNoNumber_data()
{
	QTest::addColumn<QString>("sAttributes");
	QTest::addColumn<QSize>("size");

	// The file has 300 x 100 pixels. Qt cannot read these sizes, so they are ignored
	QTest::newRow("width in percent") << "width=\"100%\"" << QSize(300, 100);
	QTest::newRow("width with a unit") << "width=\"80px\"" << QSize(300, 100);
	QTest::newRow("height in percent") << "height=\"50%\"" << QSize(300, 100);
	QTest::newRow("both in percent") << "width=\"50%\" height=\"50%\""
		<< QSize(300, 100);
	QTest::newRow("width is a number") << "width=\"150\" height=\"50%\""
		<< QSize(150, 50);
	QTest::newRow("height is a number") << "width=\"100%\" height=\"50\""
		<< QSize(150, 50);
}

/**
 * An image whose size is not a plain number has enough room, and does not cover the
 * text around it.
 */
void TestEditor::previewHtmlImageNoNumber()
{
	QFETCH(QString, sAttributes);
	QFETCH(QSize, size);

	const QString sDir = newDir();
	QImage image(300, 100, QImage::Format_RGB32);
	image.fill(Qt::blue);
	QVERIFY(image.save(sDir + QStringLiteral("/i.png")));

	MarkdownPreview preview;
	preview.resize(500, 400);
	preview.show();
	QVERIFY(QTest::qWaitForWindowExposed(&preview));
	preview.showMarkdown(QStringLiteral("Before\n\n<img src=\"i.png\" %1>\n\n"
		"After\n").arg(sAttributes),
		QUrl::fromLocalFile(sDir + QStringLiteral("/a.md")));

	// The area of the picture on the screen
	const QImage shown = preview.viewport()->grab().toImage();
	QRect rcImage;
	for (int y = 0; y < shown.height(); y++) {
		for (int x = 0; x < shown.width(); x++) {
			if (shown.pixelColor(x, y) == QColor(Qt::blue))
				rcImage |= QRect(x, y, 1, 1);
		}
	}

	// The picture has the pixels of the screen, the sizes are those of widgets
	const qreal dRatio = shown.devicePixelRatio();
	QCOMPARE((QSizeF(rcImage.size()) / dRatio).toSize(), size);

	const QTextCursor curAfter = preview.document()->find(QStringLiteral("After"));
	QVERIFY(!curAfter.isNull());
	const int nTop = preview.cursorRect(curAfter).top();
	const qreal dBottom = rcImage.bottom() / dRatio;
	QVERIFY2(nTop > dBottom,
		qPrintable(QStringLiteral("%1 %2").arg(nTop).arg(dBottom)));
}

// Names and titles that look like tags without an end tag are not changed
void TestEditor::previewTagsInLinks()
{
	const QString sDir = newDir();
	QImage image(30, 20, QImage::Format_RGB32);
	image.fill(Qt::blue);
	QVERIFY(image.save(sDir + QStringLiteral("/source"), "PNG"));

	MarkdownPreview preview;
	preview.showMarkdown(QStringLiteral("[a](<link>) `<br>` [b][ref] "
		"[c](c.md \"one <br> two\") ![d](<source>)\n\n[ref]: <meta>\n"),
		QUrl::fromLocalFile(sDir + QStringLiteral("/a.md")));

	QStringList slLinks, slTips;
	const QTextBlock block = preview.document()->begin();
	for (auto itr = block.begin(); !itr.atEnd(); ++itr) {
		const QTextCharFormat fmt = itr.fragment().charFormat();
		if (fmt.isAnchor())
			slLinks << fmt.anchorHref();
		if (!fmt.toolTip().isEmpty())
			slTips << fmt.toolTip();
	}
	QCOMPARE(slLinks, QStringList({QStringLiteral("link"), QStringLiteral("meta"),
		QStringLiteral("c.md")}));
	QCOMPARE(slTips, QStringList({QStringLiteral("one <br> two")}));
	QCOMPARE(imageWidths(preview), QList<int>{30});
	QVERIFY2(preview.toPlainText().startsWith(QStringLiteral("a <br> b c ")),
		qPrintable(preview.toPlainText()));
}

// Many tags in the code of one paragraph take about as long as other code. No fixed
// time, as it depends on the computer
void TestEditor::previewManyTags()
{
	const int nTags = 8000;
	const QUrl url = QUrl::fromLocalFile(QStringLiteral("/top/a.md"));
	MarkdownPreview preview;
	QElapsedTimer timer;

	timer.start();
	preview.showMarkdown(QStringLiteral("`<b1>` code ").repeated(nTags), url);
	const qint64 nOther = qMax(timer.restart(), qint64(20));
	preview.showMarkdown(QStringLiteral("`<br>` code ").repeated(nTags), url);
	const qint64 nVoid = timer.elapsed();

	QCOMPARE(preview.toPlainText(),
		QStringLiteral("<br> code ").repeated(nTags).trimmed());
	QVERIFY2(nVoid < 10 * nOther, qPrintable(QStringLiteral("%1 ms, other code %2 ms")
		.arg(nVoid).arg(nOther)));
}

// Links to sections jump to the heading
void TestEditor::previewSections()
{
	QString sFill;
	for (int i = 0; i < 40; i++)
		sFill += QStringLiteral("Text\n\n");

	MarkdownPreview preview;
	preview.resize(400, 300);
	preview.show();
	QVERIFY(QTest::qWaitForWindowExposed(&preview));
	preview.showMarkdown(QStringLiteral("# Top\n\n") + sFill +
		QStringLiteral("## Build, *test* & run_it!\n\n") + sFill +
		QStringLiteral("## Notes\n\n") + sFill + QStringLiteral("## Notes\n\n") +
		sFill + QStringLiteral("## Сборка\n\n") + sFill +
		QStringLiteral("## 🚀 Start\n\n") + sFill +
		QStringLiteral("## 𠀀 b\n\n") + sFill,
		QUrl::fromLocalFile(QStringLiteral("/a/my doc.md")));
	QSignalSpy spy(&preview, &MarkdownPreview::fileRequested);

	const auto jump = [&preview](const char* szUrl) {
		emit preview.anchorClicked(QUrl(QString::fromUtf8(szUrl)));
		return preview.verticalScrollBar()->value();
	};
	const int nBuild = jump("#build-test--run_it");
	const int nNotes = jump("#notes");
	const int nSecond = jump("#notes-1");
	const int nOther = jump("#сборка");
	QVERIFY2(0 < nBuild && nBuild < nNotes && nNotes < nSecond &&
		nSecond < nOther, qPrintable(QStringLiteral("%1 %2 %3 %4").arg(nBuild)
		.arg(nNotes).arg(nSecond).arg(nOther)));
	QCOMPARE(preview.cursorForPosition(QPoint(20, 10)).block().text(),
		QStringLiteral("Сборка"));

	// GitHub drops emoji, but keeps all letters
	const int nEmoji = jump("#-start");
	QVERIFY2(nEmoji > nOther, qPrintable(QString::number(nEmoji)));
	const int nLetter = jump("#𠀀-b");
	QVERIFY2(nLetter > nEmoji, qPrintable(QString::number(nLetter)));

	QCOMPARE(jump("my%20doc.md#notes"), nNotes);
	QCOMPARE(jump("#unknown"), nNotes);
	QCOMPARE(jump("#notes-2"), nNotes);
	QCOMPARE(jump("#"), 0);
	QCOMPARE(spy.count(), 0);
}

void TestEditor::previewFileLinks_data()
{
	QTest::addColumn<QString>("sLink");
	QTest::addColumn<QString>("sPath");

	QTest::newRow("beside") << "b.md" << "/top/dir/b.md";
	QTest::newRow("parent") << "../c.txt" << "/top/c.txt";
	QTest::newRow("space") << "my%20doc.md" << "/top/dir/my doc.md";
	QTest::newRow("section") << "sub/b.md#sec" << "/top/dir/sub/b.md";
	QTest::newRow("absolute") << "/etc/hosts" << "/etc/hosts";
	QTest::newRow("directory") << "sub/" << "/top/dir/sub/";
	QTest::newRow("file URL") << "file:///x/y.md" << "/x/y.md";
}

// Links to files are reported with their full path
void TestEditor::previewFileLinks()
{
	QFETCH(QString, sLink);
	QFETCH(QString, sPath);

	MarkdownPreview preview;
	preview.showMarkdown(QStringLiteral("Text"),
		QUrl::fromLocalFile(QStringLiteral("/top/dir/a.md")));
	QSignalSpy spy(&preview, &MarkdownPreview::fileRequested);
	emit preview.anchorClicked(QUrl(sLink));
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toString(), sPath);
	QCOMPARE(preview.toPlainText(), QStringLiteral("Text"));
}

// Web links are left to the desktop, and unknown ones are ignored
void TestEditor::previewWebLinks()
{
	LinkReceiver receiver;
	const QStringList slSchemes = {QStringLiteral("http"),
		QStringLiteral("https"), QStringLiteral("mailto"),
		QStringLiteral("ftp")};
	for (const QString& sScheme : slSchemes)
		QDesktopServices::setUrlHandler(sScheme, &receiver, "openUrl");
	const auto guard = qScopeGuard([&slSchemes]() {
		for (const QString& sScheme : slSchemes)
			QDesktopServices::unsetUrlHandler(sScheme);
	});

	MarkdownPreview preview;
	preview.showMarkdown(QStringLiteral("Text"),
		QUrl::fromLocalFile(QStringLiteral("/top/a.md")));
	QSignalSpy spy(&preview, &MarkdownPreview::fileRequested);
	const QList<QUrl> listUrls = {
		QUrl(QStringLiteral("http://example.org/a#b")),
		QUrl(QStringLiteral("https://example.org/")),
		QUrl(QStringLiteral("mailto:a@example.org"))};
	for (const QUrl& url : listUrls)
		emit preview.anchorClicked(url);
	QCOMPARE(receiver.m_listUrls, listUrls);

	QTest::ignoreMessage(QtWarningMsg,
		QRegularExpression(QStringLiteral("link ignored, scheme \"ftp\"")));
	emit preview.anchorClicked(QUrl(QStringLiteral("ftp://example.org/")));
	QCOMPARE(receiver.m_listUrls, listUrls);
	QCOMPARE(spy.count(), 0);
}

// A web link that cannot be opened gives a warning in the log
void TestEditor::previewWebLinkFailed()
{
	// QDesktopServices::openUrl() fails without this slot, and starts no browser
	LinkReceiver receiver;
	QDesktopServices::setUrlHandler(QStringLiteral("https"), &receiver,
		"noSuchSlot");
	const auto guard = qScopeGuard([]() {
		QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
	});

	MarkdownPreview preview;
	preview.showMarkdown(QStringLiteral("Text"),
		QUrl::fromLocalFile(QStringLiteral("/top/a.md")));
	QSignalSpy spy(&preview, &MarkdownPreview::fileRequested);
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression(
		QStringLiteral("cannot open the link.*https://example\\.org/a")));
	emit preview.anchorClicked(QUrl(QStringLiteral("https://example.org/a")));
	QCOMPARE(spy.count(), 0);
	QCOMPARE(preview.toPlainText(), QStringLiteral("Text"));
}

// A real click on a link does not replace the text
void TestEditor::previewClick()
{
	MarkdownPreview preview;
	preview.resize(400, 300);
	preview.show();
	QVERIFY(QTest::qWaitForWindowExposed(&preview));
	preview.showMarkdown(QStringLiteral("[a long link text](b.md)"),
		QUrl::fromLocalFile(QStringLiteral("/top/a.md")));
	QSignalSpy spy(&preview, &MarkdownPreview::fileRequested);

	const QPoint pos = preview.cursorRect().center() + QPoint(15, 0);
	QCOMPARE(preview.anchorAt(pos), QStringLiteral("b.md"));
	QTest::mouseClick(preview.viewport(), Qt::LeftButton, Qt::NoModifier, pos);
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("/top/b.md"));
	QCOMPARE(preview.toPlainText(), QStringLiteral("a long link text"));
}

// Links have the colour of the current palette
void TestEditor::previewPalette()
{
	MarkdownPreview preview;
	preview.show();
	QVERIFY(QTest::qWaitForWindowExposed(&preview));
	preview.showMarkdown(QStringLiteral("[link](b.md)"),
		QUrl::fromLocalFile(QStringLiteral("/top/a.md")));
	const auto linkColor = [&preview]() {
		return preview.document()->begin().begin().fragment().charFormat()
			.foreground().color().name();
	};

	const QPalette palOld = QApplication::palette();
	const auto guard = qScopeGuard([&palOld]() {
		QApplication::setPalette(palOld);
	});
	for (const char* szColor : {"#12ab34", "#ab1234"}) {
		QPalette pal = palOld;
		pal.setColor(QPalette::Link, QColor(QLatin1String(szColor)));
		QApplication::setPalette(pal);
		QTRY_COMPARE(linkColor(), QLatin1String(szColor));
	}

	// A hidden preview only tells that it must be rendered again
	preview.hide();
	QPalette pal = palOld;
	pal.setColor(QPalette::Link, QColor(0x33, 0x44, 0x55));
	QApplication::setPalette(pal);
	QTest::qWait(50);
	QCOMPARE(linkColor(), QLatin1String("#ab1234"));
	QVERIFY(preview.isOutdated());
	preview.show();
	preview.showMarkdown(QStringLiteral("[link](b.md)"),
		QUrl::fromLocalFile(QStringLiteral("/top/a.md")));
	QCOMPARE(linkColor(), QLatin1String("#334455"));
	QVERIFY(!preview.isOutdated());
}

// The preview of a real file appears and goes with the setting
void TestEditor::previewShown()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	const QString sPath = newDir() + QStringLiteral("/README.md");
	QVERIFY(QFile::copy(fixture(QStringLiteral("README.md")), sPath));
	QVERIFY(openPath(*pPage, sPath));

	// Off: not even created
	pPage->applyDefaultLayout();
	QVERIFY(!EditorPage::isPreviewShown());
	QVERIFY(pPage->getPreview() == nullptr);

	EditorPage::setPreviewShown(true);
	pPage->applyDefaultLayout();
	QVERIFY(pPage->getPreview() != nullptr);
	QVERIFY(pPage->getPreview()->isVisible());
	QVERIFY(pPage->getPreview()->toPlainText().startsWith(
		QStringLiteral("KScope2")));
	QCOMPARE(pPage->findChild<QSplitter*>()->count(), 2);

	// Equal widths
	auto* pViewSplit = qobject_cast<QSplitter*>(
		pPage->getPreview()->parentWidget());
	QVERIFY(pViewSplit);
	QTRY_VERIFY2(qAbs(pViewSplit->sizes().at(0) - pViewSplit->sizes().at(1)) <= 2,
		qPrintable(QStringLiteral("%1 %2").arg(pViewSplit->sizes().at(0))
		.arg(pViewSplit->sizes().at(1))));

	EditorPage::setPreviewShown(false);
	pPage->applyDefaultLayout();
	QVERIFY(!pPage->getPreview()->isVisible());
	QTRY_COMPARE(pPage->getView()->width(), pViewSplit->width());

	// On before the file is opened
	EditorPage::setPreviewShown(true);
	PagePtr pPage2 = newPage(mgr);
	QVERIFY(pPage2);
	pPage2->applyDefaultLayout();
	QVERIFY(openPath(*pPage2, sPath));
	QVERIFY(pPage2->getPreview() && pPage2->getPreview()->isVisible());
	QVERIFY(!pPage2->getPreview()->toPlainText().isEmpty());
}

// Other files and new ones have no preview
void TestEditor::previewNotShown()
{
	EditorManager mgr;
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	pPage->setNewFile();
	pPage->getDocument()->setText(QStringLiteral("# Title\n"));
	pPage->applyDefaultLayout();
	QVERIFY(pPage->getPreview() == nullptr);

	PagePtr pPage2 = newPage(mgr);
	QVERIFY(pPage2);
	QVERIFY(openSample(*pPage2));
	pPage2->applyDefaultLayout();
	QVERIFY(pPage2->getPreview() == nullptr);
}

// Save As changes the type of the file, or the directory of its images
void TestEditor::previewSaveAs()
{
	const QString sDir1 = newDir(), sDir2 = newDir();
	QVERIFY(writeImage(sDir1 + QStringLiteral("/i.png"), 30));
	QVERIFY(writeImage(sDir2 + QStringLiteral("/i.png"), 60));
	QVERIFY(writeFile(sDir1 + QStringLiteral("/a.txt"),
		QStringLiteral("![i](i.png)\n")));

	EditorManager mgr;
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openPath(*pPage, sDir1 + QStringLiteral("/a.txt")));
	QVERIFY(pPage->getPreview() == nullptr);

	const auto saveAs = [&pPage](const QString& sPath) {
		QSignalSpy spy(pPage.get(), &EditorPage::fileOpened);
		return pPage->getDocument()->saveAs(QUrl::fromLocalFile(sPath)) &&
			(spy.count() > 0 || spy.wait(5000));
	};
	QVERIFY(saveAs(sDir1 + QStringLiteral("/a.md")));
	QVERIFY(pPage->getPreview() && pPage->getPreview()->isVisible());
	QCOMPARE(imageWidths(*pPage->getPreview()), QList<int>{30});

	QVERIFY(saveAs(sDir2 + QStringLiteral("/a.md")));
	QCOMPARE(imageWidths(*pPage->getPreview()), QList<int>{60});
	QSignalSpy spyLink(pPage.get(), &EditorPage::linkRequested);
	emit pPage->getPreview()->anchorClicked(QUrl(QStringLiteral("b.md")));
	QCOMPARE(spyLink.count(), 1);
	QCOMPARE(spyLink.at(0).at(0).toString(), sDir2 + QStringLiteral("/b.md"));

	QVERIFY(saveAs(sDir2 + QStringLiteral("/a.txt")));
	QVERIFY(!pPage->getPreview()->isVisible());
}

// Text that is not saved appears after a pause
void TestEditor::previewText()
{
	const QString sPath = newDir() + QStringLiteral("/a.md");
	QVERIFY(writeFile(sPath, QStringLiteral("First\n")));
	EditorManager mgr;
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openPath(*pPage, sPath));
	QCOMPARE(pPage->getPreview()->toPlainText(), QStringLiteral("First"));

	pPage->getDocument()->setText(QStringLiteral("**Second**\n"));
	QCOMPARE(pPage->getPreview()->toPlainText(), QStringLiteral("First"));
	QTRY_COMPARE(pPage->getPreview()->toPlainText(), QStringLiteral("Second"));
	QVERIFY(pPage->isModified());
}

// A file that another program has changed is shown again, at the same position
void TestEditor::previewReload()
{
	const QString sPath = newDir() + QStringLiteral("/a.md");
	const QString sFill = QStringLiteral("Text\n\n").repeated(200);
	QVERIFY(writeFile(sPath, QStringLiteral("First\n\n") + sFill));
	EditorManager mgr;
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openPath(*pPage, sPath));
	MarkdownPreview* pPreview = pPage->getPreview();
	QVERIFY(pPreview->toPlainText().startsWith(QStringLiteral("First")));
	QVERIFY(pPreview->verticalScrollBar()->maximum() > 500);
	pPreview->verticalScrollBar()->setValue(500);

	QVERIFY(writeFile(sPath, QStringLiteral("Second\n\n") + sFill));
	QVERIFY(pPage->getDocument()->documentReload());
	QTRY_VERIFY(pPreview->toPlainText().startsWith(QStringLiteral("Second")));
	QCOMPARE(pPreview->verticalScrollBar()->value(), 500);
	QVERIFY(!pPage->isModified());
}

// The pause is longer after a slow rendering, and short again after a fast one
void TestEditor::previewDelay()
{
	const QString sPath = newDir() + QStringLiteral("/a.md");
	QVERIFY(writeFile(sPath, QStringLiteral("Some *text* here\n\n").repeated(60000)));
	EditorManager mgr;
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);

	// No fixed times, as they depend on the computer
	const LogCapture log("kscope.editor.page");
	const auto delays = [&log]() {
		QList<int> listDelays;
		const QStringList slMessages = log.messages(QStringLiteral("preview delay"));
		for (const QString& sMsg : slMessages)
			listDelays << sMsg.section(QLatin1Char(' '), 2, 2).toInt();
		return listDelays;
	};
	QVERIFY(openPath(*pPage, sPath));
	QCOMPARE(delays().size(), 1);
	QVERIFY2(delays().at(0) > 300, qPrintable(QString::number(delays().at(0))));

	pPage->getDocument()->setText(QStringLiteral("Small\n"));
	QTRY_COMPARE_WITH_TIMEOUT(pPage->getPreview()->toPlainText(),
		QStringLiteral("Small"), 8000);
	QCOMPARE(delays().size(), 2);
	QVERIFY2(delays().at(1) >= 300 && delays().at(1) < delays().at(0),
		qPrintable(QStringLiteral("%1 %2").arg(delays().at(0)).arg(delays().at(1))));
}

// The preview has the font of the text, also after zooming
void TestEditor::previewFont()
{
	const QString sPath = newDir() + QStringLiteral("/a.md");
	QVERIFY(writeFile(sPath, QStringLiteral("# Title\n\nText `code`\n\n") +
		QStringLiteral("Line\n\n").repeated(200)));
	EditorManager mgr;
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	KTextEditor::View* pView = pPage->getView();
	const auto viewFont = [pView]() {
		return pView->configValue(QStringLiteral("font")).value<QFont>();
	};

	// Set before the preview is created
	QFont font = viewFont();
	font.setPointSize(17);
	pView->setConfigValue(QStringLiteral("font"), font);
	QVERIFY(openPath(*pPage, sPath));
	MarkdownPreview* pPreview = pPage->getPreview();
	QVERIFY(pPreview != nullptr);
	const auto previewFont = [pPreview]() {
		return pPreview->document()->defaultFont();
	};
	QCOMPARE(previewFont().pointSizeF(), 17.0);
	QCOMPARE(previewFont().family(), font.family());

	// Another family and size, at the same scroll position
	const LogCapture log("kscope.editor.preview");
	const auto rendered = [&log]() {
		return log.messages(QStringLiteral("rendered")).size();
	};
	pPreview->verticalScrollBar()->setValue(100);
	font.setFamily(QStringLiteral("Serif"));
	font.setPointSize(11);
	pView->setConfigValue(QStringLiteral("font"), font);
	QTRY_COMPARE(previewFont().pointSizeF(), 11.0);
	QCOMPARE(previewFont().family(), QStringLiteral("Serif"));
	QCOMPARE(pPreview->verticalScrollBar()->value(), 100);
	QVERIFY(pPreview->toPlainText().startsWith(QStringLiteral("Title\nText code")));
	QCOMPARE(rendered(), 1);

	// Several steps are rendered once
	QAction* pZoom = pView->action(QStringLiteral("view_inc_font_sizes"));
	QVERIFY(pZoom != nullptr);
	for (int i = 0; i < 3; i++)
		pZoom->trigger();
	QVERIFY(viewFont().pointSizeF() > 11.0);
	QTRY_COMPARE(previewFont().pointSizeF(), viewFont().pointSizeF());
	QTest::qWait(500);
	QCOMPARE(rendered(), 2);

	// Other settings do not render the text
	pView->setConfigValue(QStringLiteral("line-numbers"),
		!pView->configValue(QStringLiteral("line-numbers")).toBool());
	QTest::qWait(500);
	QCOMPARE(rendered(), 2);

	// A hidden page, then a hidden preview, are rendered when they are shown
	pPage->hide();
	font.setPointSize(20);
	pView->setConfigValue(QStringLiteral("font"), font);
	QTest::qWait(500);
	QCOMPARE(rendered(), 2);
	pPage->show();
	QCOMPARE(previewFont().pointSizeF(), 20.0);
	QCOMPARE(rendered(), 3);

	EditorPage::setPreviewShown(false);
	pPage->applyDefaultLayout();
	font.setPointSize(9);
	pView->setConfigValue(QStringLiteral("font"), font);
	EditorPage::setPreviewShown(true);
	pPage->applyDefaultLayout();
	QCOMPARE(previewFont().pointSizeF(), 9.0);
	QCOMPARE(rendered(), 4);
}

// A page in the background is rendered only when it is shown
void TestEditor::previewHiddenPage()
{
	const QString sPath = newDir() + QStringLiteral("/a.md");
	QVERIFY(writeFile(sPath, QStringLiteral("First\n")));
	EditorManager mgr;
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openPath(*pPage, sPath));

	pPage->hide();
	pPage->getDocument()->setText(QStringLiteral("Second\n"));
	QTest::qWait(500);
	QCOMPARE(pPage->getPreview()->toPlainText(), QStringLiteral("First"));
	pPage->show();
	QCOMPARE(pPage->getPreview()->toPlainText(), QStringLiteral("Second"));

	// Hidden before the pause has ended
	pPage->getDocument()->setText(QStringLiteral("Third\n"));
	pPage->hide();
	QTest::qWait(500);
	QCOMPARE(pPage->getPreview()->toPlainText(), QStringLiteral("Second"));
	pPage->show();
	QCOMPARE(pPage->getPreview()->toPlainText(), QStringLiteral("Third"));
}

// A page is rendered once when it is shown, whatever has changed meanwhile
void TestEditor::previewRenderedOnce()
{
	const QString sPath = newDir() + QStringLiteral("/a.md");
	QVERIFY(writeFile(sPath, QStringLiteral("[first](b.md)\n")));
	EditorManager mgr;
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openPath(*pPage, sPath));

	const LogCapture log("kscope.editor.preview");
	const auto rendered = [&log]() {
		return log.messages(QStringLiteral("rendered")).size();
	};
	const QPalette palOld = QApplication::palette();
	const auto guard = qScopeGuard([&palOld]() {
		QApplication::setPalette(palOld);
	});
	const auto setLinkColor = [&palOld](const QColor& clr) {
		QPalette pal = palOld;
		pal.setColor(QPalette::Link, clr);
		QApplication::setPalette(pal);
		QCoreApplication::processEvents();
	};
	const auto linkColor = [&pPage]() {
		return pPage->getPreview()->document()->begin().begin().fragment()
			.charFormat().foreground().color();
	};

	// Only the colours, then also the text
	pPage->hide();
	setLinkColor(QColor(0x12, 0xab, 0x34));
	qsizetype nBefore = rendered();
	pPage->show();
	QCOMPARE(rendered() - nBefore, 1);
	QCOMPARE(linkColor(), QColor(0x12, 0xab, 0x34));

	pPage->hide();
	setLinkColor(QColor(0xab, 0x12, 0x34));
	pPage->getDocument()->setText(QStringLiteral("[second](b.md)\n"));
	nBefore = rendered();
	pPage->show();
	QCOMPARE(rendered() - nBefore, 1);
	QCOMPARE(linkColor(), QColor(0xab, 0x12, 0x34));
	QCOMPARE(pPage->getPreview()->toPlainText(), QStringLiteral("second"));

	// The same when only the preview was hidden
	EditorPage::setPreviewShown(false);
	pPage->applyDefaultLayout();
	setLinkColor(QColor(0x33, 0x44, 0x55));
	nBefore = rendered();
	EditorPage::setPreviewShown(true);
	pPage->applyDefaultLayout();
	QCOMPARE(rendered() - nBefore, 1);
	QCOMPARE(linkColor(), QColor(0x33, 0x44, 0x55));
}

// Nor is it rendered in the old width first, if another page got new widths and the
// text has changed meanwhile
void TestEditor::previewWidthWhileHidden()
{
	const QString sDir = newDir();
	const QString sPath = sDir + QStringLiteral("/a.md");
	QVERIFY(writeImage(sDir + QStringLiteral("/wide.png"), 3000));
	QVERIFY(writeFile(sPath, QStringLiteral("First\n\n![x](wide.png)\n")));
	EditorManager mgr;
	EditorPage::setDefaultLayout(true, {200, 800});
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	pPage->resize(1400, 600);
	pPage->applyDefaultLayout();
	QVERIFY(openPath(*pPage, sPath));
	MarkdownPreview* pPreview = pPage->getPreview();
	QVERIFY(pPreview != nullptr);
	QTest::qWait(300);
	const int nOldWidth = pPreview->width();

	// As with a change of the tab, the page is shown before its layout is applied
	const LogCapture log("kscope.editor.preview");
	pPage->hide();
	pPage->getDocument()->setText(QStringLiteral("Second\n\n![x](wide.png)\n"));
	EditorPage::setDefaultLayout(true, {300, 700});
	EditorPage::setDefaultPreview(true, {300, 700});
	pPage->show();
	pPage->applyDefaultLayout();

	// Longer than the pause after a change of the width
	QTest::qWait(500);
	QVERIFY2(pPreview->width() > nOldWidth, qPrintable(QStringLiteral("%1 %2")
		.arg(nOldWidth).arg(pPreview->width())));
	QCOMPARE(pPreview->horizontalScrollBar()->maximum(), 0);
	QCOMPARE(log.messages(QStringLiteral("rendered")).size(), 1);
}

// The keyboard focus stays in the text, or returns to it from a hidden preview
void TestEditor::previewFocus()
{
	const QString sPath = newDir() + QStringLiteral("/a.md");
	QVERIFY(writeFile(sPath, QStringLiteral("First\n")));
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openPath(*pPage, sPath));
	pPage->activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(pPage.get()));
	pPage->setEditorFocus();
	QWidget* pFocus = QApplication::focusWidget();
	QVERIFY(pFocus && pPage->getView()->isAncestorOf(pFocus));

	EditorPage::setPreviewShown(true);
	pPage->applyDefaultLayout();
	QCOMPARE(QApplication::focusWidget(), pFocus);
	pPage->getDocument()->setText(QStringLiteral("Second\n"));
	QTRY_COMPARE(pPage->getPreview()->toPlainText(), QStringLiteral("Second"));
	QCOMPARE(QApplication::focusWidget(), pFocus);

	// A hidden preview gives the focus back to the text, with and without links
	for (const char* szText : {"Third\n", "[Fourth](b.md)\n"}) {
		pPage->getDocument()->setText(QString::fromLatin1(szText));
		EditorPage::setPreviewShown(true);
		pPage->applyDefaultLayout();
		pPage->getPreview()->setFocus();
		QCOMPARE(QApplication::focusWidget(), pPage->getPreview());
		EditorPage::setPreviewShown(false);
		pPage->applyDefaultLayout();
		QVERIFY2(QApplication::focusWidget() == pFocus, szText);
	}
}

// Only the user changes the widths, which other pages take over
void TestEditor::previewSizes()
{
	const QString sPath = newDir() + QStringLiteral("/a.md");
	QVERIFY(writeFile(sPath, QStringLiteral("First\n")));
	EditorManager mgr;
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QSignalSpy spy(pPage.get(), &EditorPage::previewSizesChanged);
	QVERIFY(openPath(*pPage, sPath));
	pPage->applyDefaultLayout();
	pPage->resize(1000, 600);
	QCoreApplication::processEvents();
	QCOMPARE(spy.count(), 0);

	auto* pViewSplit = qobject_cast<QSplitter*>(
		pPage->getPreview()->parentWidget());
	const int nOld = pViewSplit->sizes().at(1);
	dragDivider(pViewSplit, 60);
	QVERIFY(spy.count() >= 1);
	const QList<int> listSizes = spy.last().at(0).value<QList<int>>();
	QCOMPARE(listSizes, pViewSplit->sizes());
	QCOMPARE(listSizes.at(1), nOld - 60);
	pPage->applyDefaultLayout();
	QCOMPARE(pViewSplit->sizes(), listSizes);

	PagePtr pPage2 = newPage(mgr);
	QVERIFY(pPage2);
	pPage2->resize(1000, 600);
	QVERIFY(openPath(*pPage2, sPath));
	pPage2->applyDefaultLayout();
	QCoreApplication::processEvents();
	const QList<int> listSizes2 = qobject_cast<QSplitter*>(
		pPage2->getPreview()->parentWidget())->sizes();
	QVERIFY2(qAbs(listSizes2.at(1) - listSizes.at(1)) <= 2,
		qPrintable(QStringLiteral("%1 %2").arg(listSizes2.at(1))
		.arg(listSizes.at(1))));

	// Neither part can be dragged to nothing
	dragDivider(pViewSplit, 2000);
	QVERIFY(pViewSplit->sizes().at(1) >= 80);
	dragDivider(pViewSplit, -2000);
	QVERIFY(pViewSplit->sizes().at(0) >= 200);
}

// The width of the tag list is still reported beside a preview
void TestEditor::previewTagList()
{
	const QString sPath = newDir() + QStringLiteral("/a.md");
	QVERIFY(writeFile(sPath, QStringLiteral("First\n")));
	EditorManager mgr;
	EditorPage::setDefaultLayout(true, {200, 800});
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	pPage->resize(1000, 600);
	pPage->applyDefaultLayout();
	QVERIFY(openPath(*pPage, sPath));
	QCoreApplication::processEvents();

	QSignalSpy spy(pPage.get(), &EditorPage::layoutSizesChanged);
	auto* pSplit = pPage->findChild<QSplitter*>();
	dragDivider(pSplit, 20);
	dragDivider(pSplit, 20);
	QVERIFY(spy.count() >= 1);
	const QList<int> listSizes = spy.last().at(0).value<QList<int>>();
	QCOMPARE(listSizes.count(), 2);
	QCOMPARE(listSizes.at(0), pSplit->sizes().at(0));
}

// A preview that takes room from the tag list does not change its stored width
void TestEditor::previewNarrow()
{
	const QString sPath = newDir() + QStringLiteral("/a.md");
	QVERIFY(writeFile(sPath, QStringLiteral("First\n")));
	EditorManager mgr;
	EditorPage::setDefaultLayout(true, {200, 800});
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);

	// Room for the text and the preview, whose smallest width is half of that of the
	// text, but not for all of the tag list
	pPage->resize(EditorPage::minimumEditorSize(pPage.get()).width() * 3 / 2 + 150,
		600);
	pPage->applyDefaultLayout();
	QCoreApplication::processEvents();

	QSignalSpy spy(pPage.get(), &EditorPage::layoutSizesChanged);
	QVERIFY(openPath(*pPage, sPath));
	QVERIFY(pPage->getPreview() && pPage->getPreview()->isVisible());
	QTest::qWait(100);
	const int nTagList = pPage->findChild<QSplitter*>()->sizes().at(0);
	QVERIFY2(nTagList < 200, qPrintable(QString::number(nTagList)));
	QVERIFY2(spy.count() == 0, qPrintable(spy.isEmpty() ? QString() :
		QString::number(spy.last().at(0).value<QList<int>>().at(0))));
}

// Nor does a window that is made narrow afterwards
void TestEditor::previewNarrowResize()
{
	const QString sPath = newDir() + QStringLiteral("/a.md");
	QVERIFY(writeFile(sPath, QStringLiteral("First\n")));
	EditorManager mgr;
	EditorPage::setDefaultLayout(true, {200, 800});
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	pPage->resize(1000, 600);
	pPage->applyDefaultLayout();
	QVERIFY(openPath(*pPage, sPath));
	QCoreApplication::processEvents();
	auto* pSplit = pPage->findChild<QSplitter*>();
	QCOMPARE(pSplit->sizes().at(0), 200);

	// The final width leaves no room for all of the tag list, as in previewNarrow()
	QSignalSpy spy(pPage.get(), &EditorPage::layoutSizesChanged);
	const int nLast =
		EditorPage::minimumEditorSize(pPage.get()).width() * 3 / 2 + 150;
	for (int nWidth = nLast + 140; nWidth >= nLast; nWidth -= 20) {
		pPage->resize(nWidth, 600);
		QCoreApplication::processEvents();
	}
	QVERIFY2(pSplit->sizes().at(0) < 200,
		qPrintable(QString::number(pSplit->sizes().at(0))));
	QCOMPARE(spy.count(), 0);

	// Another page has the width that the user has chosen
	PagePtr pPage2 = newPage(mgr);
	QVERIFY(pPage2);
	pPage2->resize(1000, 600);
	pPage2->applyDefaultLayout();
	QCoreApplication::processEvents();
	QCOMPARE(pPage2->findChild<QSplitter*>()->sizes().at(0), 200);
}

// A page is not rendered when it is shown after the preview was switched off
void TestEditor::previewSwitchedOff()
{
	const QString sPath = newDir() + QStringLiteral("/a.md");
	QVERIFY(writeFile(sPath, QStringLiteral("First\n")));
	EditorManager mgr;
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openPath(*pPage, sPath));

	// As with a change of the tab, the page is shown before its layout is applied
	pPage->hide();
	pPage->getDocument()->setText(QStringLiteral("Second\n"));
	EditorPage::setPreviewShown(false);
	const LogCapture log("kscope.editor.preview");
	pPage->show();
	pPage->applyDefaultLayout();
	QVERIFY(!pPage->getPreview()->isVisible());
	QCOMPARE(log.messages(QStringLiteral("rendered")).size(), 0);

	EditorPage::setPreviewShown(true);
	pPage->applyDefaultLayout();
	QCOMPARE(pPage->getPreview()->toPlainText(), QStringLiteral("Second"));
	QCOMPARE(log.messages(QStringLiteral("rendered")).size(), 1);
}

// A page can be closed while an update is planned
void TestEditor::previewClosed()
{
	const QString sPath = newDir() + QStringLiteral("/a.md");
	QVERIFY(writeFile(sPath, QStringLiteral("First\n")));
	EditorManager mgr;
	EditorPage::setPreviewShown(true);
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openPath(*pPage, sPath));
	pPage->getDocument()->setText(QStringLiteral("Second\n"));

	// The update is still to come
	QCOMPARE(pPage->getPreview()->toPlainText(), QStringLiteral("First"));
	const LogCapture log("kscope.editor.preview");
	QVERIFY(pPage->close(true));
	mgr.remove(pPage->getDocument());
	pPage.reset();
	QTest::qWait(500);
	QCOMPARE(log.messages(QStringLiteral("rendered")).size(), 0);
}

void TestEditor::tagSortSignal()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QSignalSpy spy(pPage.get(), &EditorPage::tagSortOrderChanged);

	QHeaderView* pHeader = pPage->getTagList()->getList()->header();
	const QPoint pt(pHeader->sectionViewportPosition(0) + 5,
		pHeader->height() / 2);
	QTest::mouseClick(pHeader->viewport(), Qt::LeftButton, {}, pt);
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toInt(), 0);
}

void TestEditor::tagHighlight()
{
	{
		EditorManager mgr;
		PagePtr pPage = newPage(mgr);
		QVERIFY(pPage);
		QVERIFY(openSample(*pPage));
		QVERIFY(waitForTags(*pPage));

		// Line 19 (run_app) is the nearest tag at or above line 20
		pPage->setCursorPos(20, 1);
		QTreeWidget* pTree = pPage->getTagList()->getList();
		QTRY_VERIFY(pTree->currentItem());
		QCOMPARE(pTree->currentItem()->text(0), QStringLiteral("run_app"));
	}
	{
		EditorPage::setDefaultPrefs({false, false});
		EditorManager mgr;
		PagePtr pPage = newPage(mgr);
		QVERIFY(pPage);
		QVERIFY(openSample(*pPage));
		QVERIFY(waitForTags(*pPage));

		QTreeWidget* pTree = pPage->getTagList()->getList();
		QTreeWidgetItem* pBefore = pTree->currentItem();
		pPage->setCursorPos(20, 1);
		QTest::qWait(100);
		QCOMPARE(pTree->currentItem(), pBefore);
	}
}

void TestEditor::contextMenu()
{
	EditorManager mgr;
	QMenu menu;
	menu.setObjectName(QStringLiteral("kscope_popup"));
	PagePtr pPage = newPage(mgr, &menu);
	QVERIFY(pPage);
	QCOMPARE(pPage->getView()->contextMenu(), &menu);
}

void TestEditor::gotoLine()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openSample(*pPage));

	pPage->slotGotoLine(28);
	QCOMPARE(pPage->getView()->cursorPosition().line(), 27);
}

void TestEditor::completionModelData()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	const QString sLog = setCscopeLog();
	QVERIFY(startLogCompletion(*pPage));

	SymbolCompletion* pModel = completion(*pPage);
	QCOMPARE(pModel->entryTexts(), (QStringList { "log_level", "log_msg" }));
	QVERIFY(!pModel->isMessage());
	QCOMPARE(pModel->rowCount(), 2);
	QCOMPARE(pModel->data(pModel->index(1, KTextEditor::CodeCompletionModel::Name),
		Qt::DisplayRole).toString(), QStringLiteral("log_msg"));
	QCOMPARE(pModel->data(pModel->index(1,
		KTextEditor::CodeCompletionModel::Postfix), Qt::DisplayRole).toString(),
		QStringLiteral("void log_msg(const char *msg, int value)"));

	const QStringList slLog = readLines(sLog);
	QCOMPARE(slLog.count(), 1);
	QVERIFY2(slLog.at(0).contains(QStringLiteral("log_.*")), qPrintable(slLog.at(0)));
}

void TestEditor::completionMessages()
{
	{
		// No match
		useCscope(QStringLiteral("complete-none.out"));
		EditorManager mgr;
		PagePtr pPage = newPage(mgr);
		QVERIFY(pPage);
		QVERIFY(openSample(*pPage));
		pPage->setTabWidth(8);
		pPage->setCursorPos(11, 13);
		SymbolCompletion* pModel = completion(*pPage);
		QSignalSpy spy(pModel, &SymbolCompletion::completionShown);
		pPage->slotCompleteSymbol();
		QVERIFY(waitShown(spy));
		QCOMPARE(pModel->entryTexts(),
			QStringList { i18n("No matching completion found...") });
		QVERIFY(pModel->isMessage());
		QVERIFY(pModel->data(pModel->index(0,
			KTextEditor::CodeCompletionModel::Postfix), Qt::DisplayRole).isNull());
	}
	{
		// Too many entries for auto-completion
		useCscope(QStringLiteral("complete-log.out"));
		SymbolCompletion::initAutoCompletion(true, 3, 10, 1);
		EditorManager mgr;
		PagePtr pPage = newPage(mgr);
		QVERIFY(pPage);
		QVERIFY(openSample(*pPage));
		SymbolCompletion* pModel = completion(*pPage);
		QSignalSpy spy(pModel, &SymbolCompletion::completionShown);
		appendLine(*pPage, QStringLiteral("log_"));
		pModel->slotAutoComplete();
		QVERIFY(waitShown(spy));
		QCOMPARE(pModel->entryTexts(), QStringList { i18n("Too many options...") });
		QVERIFY(pModel->isMessage());
	}
}

void TestEditor::completionPrefixFilter()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(startLogCompletion(*pPage));

	const QString sLog = setCscopeLog();
	pPage->getView()->insertText(QStringLiteral("m"));
	SymbolCompletion* pModel = completion(*pPage);
	QSignalSpy spy(pModel, &SymbolCompletion::completionShown);
	pPage->slotCompleteSymbol();
	QVERIFY(waitShown(spy));
	QCOMPARE(pModel->entryTexts(), QStringList { "log_msg" });
	QVERIFY(readLines(sLog).isEmpty());
}

void TestEditor::completionInsert()
{
	useCscope(QStringLiteral("complete-log.out"));
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openSample(*pPage));
	KTextEditor::Document* pDoc = pPage->getDocument();
	KTextEditor::View* pView = pPage->getView();

	appendLine(*pPage, QStringLiteral("log_"));
	const int nLine = pDoc->lines() - 1;
	SymbolCompletion* pModel = completion(*pPage);
	QSignalSpy spy(pModel, &SymbolCompletion::completionShown);
	pPage->slotCompleteSymbol();
	QVERIFY(waitShown(spy));
	QCOMPARE(pModel->entryTexts(), (QStringList { "log_level", "log_msg" }));

	// The prefix is replaced by the symbol, not duplicated
	pModel->executeCompletionItem(pView, KTextEditor::Range(nLine, 0, nLine, 4),
		pModel->index(1, KTextEditor::CodeCompletionModel::Name));
	QCOMPARE(pDoc->line(nLine), QStringLiteral("log_msg"));

	// A message inserts nothing
	useCscope(QStringLiteral("complete-none.out"));
	appendLine(*pPage, QStringLiteral("zzz"));
	const int nMsgLine = pDoc->lines() - 1;
	spy.clear();
	pPage->slotCompleteSymbol();
	QVERIFY(waitShown(spy));
	QVERIFY(pModel->isMessage());
	pModel->executeCompletionItem(pView, KTextEditor::Range(nMsgLine, 3, nMsgLine,
		3), pModel->index(0, KTextEditor::CodeCompletionModel::Name));
	QCOMPARE(pDoc->line(nMsgLine), QStringLiteral("zzz"));
}

void TestEditor::autoCompletion()
{
	useCscope(QStringLiteral("complete-log.out"));
	SymbolCompletion::initAutoCompletion(true, 3, 50, 100);
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openSample(*pPage));
	KTextEditor::Document* pDoc = pPage->getDocument();
	KTextEditor::View* pView = pPage->getView();
	SymbolCompletion* pModel = completion(*pPage);

	QSignalSpy spy(pModel, &SymbolCompletion::completionShown);
	pView->setCursorPosition(pDoc->documentEnd());
	pView->insertText(QStringLiteral("\nlog"));
	QVERIFY(waitShown(spy, 2000));
	QCOMPARE(pModel->entryTexts(), (QStringList { "log_level", "log_msg" }));

	// Shorter than the minimum: nothing
	SymbolCompletion::initAutoCompletion(true, 4, 50, 100);
	spy.clear();
	pView->setCursorPosition(pDoc->documentEnd());
	pView->insertText(QStringLiteral("\nlog"));
	QTest::qWait(300);
	QCOMPARE(spy.count(), 0);
}

void TestEditor::cursorMoveAborts()
{
	useCscope(QStringLiteral("complete-log.out"));
	SymbolCompletion::initAutoCompletion(true, 3, 300, 100);
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QVERIFY(openSample(*pPage));
	KTextEditor::Document* pDoc = pPage->getDocument();
	KTextEditor::View* pView = pPage->getView();

	const QString sLog = setCscopeLog();
	QSignalSpy spy(completion(*pPage), &SymbolCompletion::completionShown);
	pView->setCursorPosition(pDoc->documentEnd());
	pView->insertText(QStringLiteral("\nlog"));
	pPage->setCursorPos(1, 1);
	QTest::qWait(600);
	QCOMPARE(spy.count(), 0);
	QVERIFY(readLines(sLog).isEmpty());
}

void TestEditor::dropSignal()
{
	EditorManager mgr;
	PagePtr pPage = newPage(mgr);
	QVERIFY(pPage);
	QSignalSpy spy(pPage.get(), &EditorPage::filesDropped);

	KTextEditor::View* pView = pPage->getView();
	const int nIdx = pView->metaObject()->indexOfSignal("dropEventPass(QDropEvent*)");
	if (nIdx < 0)
		QSKIP("KTextEditor has no dropEventPass signal");

	QMimeData data;
	data.setUrls({ QUrl::fromLocalFile(m_tmp.path() + QStringLiteral("/a.c")) });
	QDropEvent ev(QPointF(10, 10), Qt::CopyAction, &data, Qt::LeftButton,
		Qt::NoModifier);
	QVERIFY(pView->metaObject()->method(nIdx).invoke(pView, Qt::DirectConnection,
		Q_ARG(QDropEvent*, &ev)));
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).value<QDropEvent*>(), &ev);
}

QTEST_MAIN(TestEditor)
#include "tst_editor.moc"
