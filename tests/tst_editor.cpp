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
#include <QDir>
#include <QDropEvent>
#include <QFile>
#include <QHeaderView>
#include <QLoggingCategory>
#include <QDomDocument>
#include <QMenu>
#include <QMetaMethod>
#include <QMimeData>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QSplitter>
#include <QStandardPaths>
#include <QTemporaryDir>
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

} // namespace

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
	pSplit->setSizes({200, 550});
	QCoreApplication::processEvents();
	pSplit->setSizes({220, 530});
	QCoreApplication::processEvents();
	QVERIFY(spy.count() >= 1);
	// The tag list reports while the splitter is still laying out, so only
	// the tag list width is final
	const QList<int> listSizes = spy.last().at(0).value<QList<int>>();
	QCOMPARE(listSizes.count(), 2);
	QCOMPARE(listSizes.at(0), pSplit->sizes().at(0));
	QCOMPARE(listSizes.at(0), 220);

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
		QWidget* pHandle = pSplit->handle(1);
		const QPoint pos = pHandle->rect().center();
		QTest::mousePress(pHandle, Qt::LeftButton, Qt::NoModifier, pos);
		QMouseEvent event(QEvent::MouseMove, pos + QPoint(nDistance, 0),
			pHandle->mapToGlobal(pos + QPoint(nDistance, 0)), Qt::NoButton,
			Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(pHandle, &event);
		QTest::mouseRelease(pHandle, Qt::LeftButton, Qt::NoModifier, pos);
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
