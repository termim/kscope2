/*
 * tst_editortabs: Qt Test for the tab widgets of the editor module after the
 * Qt 6 port: TabWidget on QTabWidget (the tab list button and the drag
 * signal) and EditorTabs (captions, icons, tool tips, the Window menu,
 * Go Left/Right, bookmarks and the session file list, the Close All prompt,
 * closing pages, the tag list toggle and URL drops).
 *
 * Pages hold real KTextEditor 6 documents on the offscreen platform. Files
 * are copies of tests/baseline/sample/src in a temporary directory; ctags is
 * replaced by tests/port/fixtures/fake-ctags.sh.
 */

#include <memory>
#include <QApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QLabel>
#include <QLoggingCategory>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPixmap>
#include <QPointer>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QtTest>
#include <KLocalizedString>
#include <KTextEditor/Document>
#include <KTextEditor/Editor>
#include <KTextEditor/View>

#include "ctagsfrontend.h"
#include "editormanager.h"
#include "editorpage.h"
#include "editortabs.h"
#include "queryview.h"
#include "tabwidget.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

const QString sSourceDir = QStringLiteral(KSCOPE_SOURCE_DIR);

QString fixture(const QString& sRel)
{
	return sSourceDir + QLatin1Char('/') + sRel;
}

QIcon colourIcon(const QColor& colour)
{
	QPixmap pix(16, 16);
	pix.fill(colour);
	return QIcon(pix);
}

QColor iconColour(const QIcon& icon)
{
	return icon.pixmap(16).toImage().pixelColor(0, 0);
}

QByteArray readFile(const QString& sPath)
{
	QFile file(sPath);
	if (!file.open(QIODevice::ReadOnly))
		return {};
	return file.readAll();
}

const QColor clrList(Qt::red);
const QColor clrRW(Qt::green);
const QColor clrRO(Qt::blue);
const QColor clrSave(Qt::yellow);

} // namespace

class TestEditorTabs : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void init();
	void cleanup();
	void tabListMenu();
	void tabDragSignal();
	void captionsAndIcons();
	void newFileCaption();
	void modifiedIcon();
	void windowMenu();
	void goLeftRight();
	void editorChangedSignals();
	void bookmarksAndSession();
	void closeAllPrompt();
	void closeAllStopsOnFailure();
	void closeRequested();
	void closePageDeletesDocument();
	void toggleTagList();
	void dropUrls();

private:
	QTemporaryDir m_tmp;
	int m_nCopies = 0;
	QTimer* m_pBoxTimer = nullptr;
	QString m_sBoxText;

	QString copySample(const QString& sName);
	bool showTabs(QTabWidget& tabs);
	EditorPage* openPage(EditorTabs& tabs, EditorManager& mgr,
		const QString& sPath);
	EditorPage* newPage(EditorTabs& tabs, EditorManager& mgr);
	bool waitForTags(EditorPage& page);
	void connectDeleter(EditorTabs& tabs, EditorManager& mgr);
	void closeNextMessageBox(QMessageBox::StandardButton button);
};

/**
 * Copies a file of the sample project into the temporary directory.
 * Each call creates a new copy, so tests never share files.
 */
QString TestEditorTabs::copySample(const QString& sName)
{
	const QString sDir = m_tmp.path() + QStringLiteral("/copy%1").arg(++m_nCopies);
	QDir().mkpath(sDir);
	const QString sPath = sDir + QLatin1Char('/') + sName;
	if (!QFile::copy(fixture(QStringLiteral("tests/baseline/sample/src/") + sName),
		sPath)) {
		return QString();
	}
	QFile::setPermissions(sPath, QFile::ReadOwner | QFile::WriteOwner);
	return sPath;
}

bool TestEditorTabs::showTabs(QTabWidget& tabs)
{
	tabs.resize(900, 600);
	tabs.show();
	return QTest::qWaitForWindowExposed(&tabs);
}

EditorPage* TestEditorTabs::newPage(EditorTabs& tabs, EditorManager& mgr)
{
	KTextEditor::Document* pDoc = mgr.add();
	if (!pDoc)
		return nullptr;

	EditorPage* pPage = new EditorPage(pDoc, nullptr, &tabs);
	tabs.addEditorPage(pPage);
	return pPage;
}

EditorPage* TestEditorTabs::openPage(EditorTabs& tabs, EditorManager& mgr,
	const QString& sPath)
{
	EditorPage* pPage = newPage(tabs, mgr);
	if (!pPage || sPath.isEmpty())
		return nullptr;

	QSignalSpy spy(pPage, &EditorPage::fileOpened);
	pPage->open(sPath);
	if (spy.count() == 0 && !spy.wait(5000))
		return nullptr;

	return pPage;
}

bool TestEditorTabs::waitForTags(EditorPage& page)
{
	return QTest::qWaitFor([&]() {
		return page.getTagList()->getList()->topLevelItemCount() == 7;
	}, 5000);
}

/**
 * Deletes removed pages the way KScope::slotDeleteEditor() does: the
 * document (and its views) first, then the page.
 */
void TestEditorTabs::connectDeleter(EditorTabs& tabs, EditorManager& mgr)
{
	connect(&tabs, &EditorTabs::editorRemoved, &tabs, [&mgr](EditorPage* pPage) {
		mgr.remove(pPage->getDocument());
		delete pPage;
	});
}

/**
 * Answers the next message box with the given button, and stores its text.
 */
void TestEditorTabs::closeNextMessageBox(QMessageBox::StandardButton button)
{
	delete m_pBoxTimer;
	m_sBoxText.clear();
	m_pBoxTimer = new QTimer(this);
	m_pBoxTimer->setInterval(50);
	connect(m_pBoxTimer, &QTimer::timeout, this, [this, button]() {
		auto* pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
		if (pBox == nullptr)
			return;

		m_pBoxTimer->stop();
		m_sBoxText = pBox->text();
		pBox->button(button)->click();
	});
	m_pBoxTimer->start();
}

void TestEditorTabs::initTestCase()
{
	QVERIFY(m_tmp.isValid());
	QStandardPaths::setTestModeEnabled(true);
	QLoggingCategory::setFilterRules(QStringLiteral(
		"kscope.editor.*.debug=true\nkscope.app.tabwidget.debug=true"));
	KLocalizedString::setApplicationDomain("kscope");
	QVERIFY(KTextEditor::Editor::instance());

	CtagsFrontend::setProgramPath(fixture(QStringLiteral(
		"tests/port/fixtures/fake-ctags.sh")));
	qputenv("KSCOPE_FAKE_CTAGS_OUT", fixture(QStringLiteral(
		"tests/baseline/fixtures/ctags/src_main.c.out")).toLocal8Bit());

	TabWidget::setListIcon(colourIcon(clrList));
	EditorTabs::setIcons({colourIcon(clrRW), colourIcon(clrRO),
		colourIcon(clrSave)});
}

void TestEditorTabs::init()
{
	EditorPage::setDefaultPrefs(EditorPrefs());
	EditorPage::setDefaultLayout(true, {});
	EditorManager::setWarnModifiedOnDisk(true);
}

void TestEditorTabs::cleanup()
{
	delete m_pBoxTimer;
	m_pBoxTimer = nullptr;
}

void TestEditorTabs::tabListMenu()
{
	TabWidget tw;
	tw.addTab(new QLabel(QStringLiteral("A")), QStringLiteral("a"));
	tw.addTab(new QLabel(QStringLiteral("B")), QStringLiteral("b"));
	tw.addTab(new QLabel(QStringLiteral("C")), QStringLiteral("c"));
	QVERIFY(showTabs(tw));

	auto* pButton = tw.findChild<QToolButton*>(QStringLiteral("tab_list_button"));
	QVERIFY(pButton);
	QCOMPARE(iconColour(pButton->icon()), clrList);
	QCOMPARE(pButton->toolTip(), i18n("Shows a list of all open tabs"));

	QTest::mouseClick(pButton, Qt::LeftButton);
	auto* pMenu = tw.findChild<QMenu*>(QStringLiteral("tab_list_menu"));
	QVERIFY(pMenu);
	const QList<QAction*> listActions = pMenu->actions();
	QCOMPARE(listActions.count(), 3);
	QCOMPARE(listActions.at(0)->text(), QStringLiteral("a"));
	QCOMPARE(listActions.at(1)->text(), QStringLiteral("b"));
	QCOMPARE(listActions.at(2)->text(), QStringLiteral("c"));

	listActions.at(2)->trigger();
	QCOMPARE(tw.currentIndex(), 2);
	pMenu->hide();

	// The menu is rebuilt on each click
	QTest::mouseClick(pButton, Qt::LeftButton);
	QCOMPARE(pMenu->actions().count(), 3);
	pMenu->hide();
}

void TestEditorTabs::tabDragSignal()
{
	TabWidget tw;
	tw.addTab(new QLabel(QStringLiteral("A")), QStringLiteral("a"));
	tw.addTab(new QLabel(QStringLiteral("B")), QStringLiteral("b"));
	tw.addTab(new QLabel(QStringLiteral("C")), QStringLiteral("c"));
	QVERIFY(showTabs(tw));

	QSignalSpy spy(&tw, &TabWidget::initiateDrag);
	QTabBar* pBar = tw.tabBar();
	const QPoint ptStart = pBar->tabRect(1).center();
	QTest::mousePress(pBar, Qt::LeftButton, {}, ptStart);

	auto move = [&](const QPoint& pt) {
		QMouseEvent ev(QEvent::MouseMove, QPointF(pt), QPointF(pBar->mapToGlobal(pt)),
			Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(pBar, &ev);
	};

	// Below the drag distance: nothing
	move(ptStart + QPoint(1, 0));
	QCOMPARE(spy.count(), 0);

	move(ptStart + QPoint(QApplication::startDragDistance() + 5, 0));
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).value<QWidget*>(), tw.widget(1));
	QTest::mouseRelease(pBar, Qt::LeftButton, {}, ptStart);
}

void TestEditorTabs::captionsAndIcons()
{
	EditorManager mgr;
	EditorTabs tabs;
	QVERIFY(showTabs(tabs));

	const QString sPath = copySample(QStringLiteral("main.c"));
	EditorPage* pPage = openPage(tabs, mgr, sPath);
	QVERIFY(pPage);
	const int nIndex = tabs.indexOf(pPage);
	QCOMPARE(tabs.tabText(nIndex), QStringLiteral("main.c"));
	QCOMPARE(tabs.tabToolTip(nIndex), sPath);
	QCOMPARE(iconColour(tabs.tabIcon(nIndex)), clrRW);

	// A read-only copy gets the read-only icon
	const QString sRoPath = copySample(QStringLiteral("shapes.c"));
	QVERIFY(QFile::setPermissions(sRoPath, QFile::ReadOwner));
	EditorPage* pRoPage = openPage(tabs, mgr, sRoPath);
	QVERIFY(pRoPage);
	QCOMPARE(iconColour(tabs.tabIcon(tabs.indexOf(pRoPage))), clrRO);
	QCOMPARE(tabs.currentWidget(), pRoPage);

	// Looking up an open file makes it current
	QCOMPARE(tabs.findEditorPage(sPath), pPage);
	QCOMPARE(tabs.currentWidget(), pPage);
	QCOMPARE(tabs.getCurrentPage(), pPage);
	QVERIFY(tabs.findEditorPage(m_tmp.path() + QStringLiteral("/none.c")) == nullptr);

	QFile::setPermissions(sRoPath, QFile::ReadOwner | QFile::WriteOwner);
}

void TestEditorTabs::newFileCaption()
{
	EditorManager mgr;
	EditorTabs tabs;

	EditorPage* pPage1 = newPage(tabs, mgr);
	QVERIFY(pPage1);
	pPage1->setNewFile();
	const int nIndex1 = tabs.indexOf(pPage1);
	QCOMPARE(tabs.tabText(nIndex1), i18n("Untitled ") + QStringLiteral("1"));
	QCOMPARE(tabs.tabToolTip(nIndex1), i18n("New unsaved file"));
	QCOMPARE(iconColour(tabs.tabIcon(nIndex1)), clrRW);

	EditorPage* pPage2 = newPage(tabs, mgr);
	QVERIFY(pPage2);
	pPage2->setNewFile();
	QCOMPARE(tabs.tabText(tabs.indexOf(pPage2)),
		i18n("Untitled ") + QStringLiteral("2"));
}

void TestEditorTabs::modifiedIcon()
{
	EditorManager mgr;
	EditorTabs tabs;
	QVERIFY(showTabs(tabs));

	EditorPage* pPage = openPage(tabs, mgr, copySample(QStringLiteral("main.c")));
	QVERIFY(pPage);
	QVERIFY(waitForTags(*pPage));
	const int nIndex = tabs.indexOf(pPage);
	KTextEditor::Document* pDoc = pPage->getDocument();

	pDoc->insertText(KTextEditor::Cursor(0, 0), QStringLiteral("x"));
	QCOMPARE(iconColour(tabs.tabIcon(nIndex)), clrSave);

	QVERIFY(QMetaObject::invokeMethod(pDoc, "undo"));
	QCOMPARE(iconColour(tabs.tabIcon(nIndex)), clrRW);

	pDoc->insertText(KTextEditor::Cursor(0, 0), QStringLiteral("x"));
	QCOMPARE(iconColour(tabs.tabIcon(nIndex)), clrSave);
	QSignalSpy spy(pPage, &EditorPage::fileSaved);
	pPage->save();
	QVERIFY(spy.count() || spy.wait(5000));
	QCOMPARE(iconColour(tabs.tabIcon(nIndex)), clrRW);
}

void TestEditorTabs::windowMenu()
{
	EditorManager mgr;
	EditorTabs tabs;
	QVERIFY(showTabs(tabs));

	QMenu menu;
	QAction* pCloseAll = menu.addAction(QStringLiteral("Close All"));
	tabs.setWindowMenu(&menu);

	EditorPage* pMain = openPage(tabs, mgr, copySample(QStringLiteral("main.c")));
	EditorPage* pShapes = openPage(tabs, mgr,
		copySample(QStringLiteral("shapes.c")));
	QVERIFY(pMain);
	QVERIFY(pShapes);

	auto texts = [&]() {
		QStringList sl;
		for (QAction* pAction : menu.actions())
			sl.append(pAction->text());
		return sl;
	};

	menu.popup(QPoint());
	menu.hide();
	const QStringList slExpected { "Close All", "&0 main.c", "&1 shapes.c" };
	QCOMPARE(texts(), slExpected);

	// Showing the menu again does not duplicate the entries
	menu.popup(QPoint());
	menu.hide();
	QCOMPARE(texts(), slExpected);

	tabs.setCurrentWidget(pMain);
	menu.actions().at(2)->trigger();
	QCOMPARE(tabs.currentWidget(), pShapes);

	// Foreign actions are ignored
	pCloseAll->trigger();
	QCOMPARE(tabs.currentWidget(), pShapes);
}

void TestEditorTabs::goLeftRight()
{
	EditorManager mgr;
	EditorTabs tabs;
	for (int i = 0; i < 3; i++)
		QVERIFY(newPage(tabs, mgr));

	tabs.setCurrentIndex(2);
	tabs.slotGoLeft();
	QCOMPARE(tabs.currentIndex(), 1);
	tabs.slotGoRight();
	QCOMPARE(tabs.currentIndex(), 2);
	tabs.slotGoRight();
	QCOMPARE(tabs.currentIndex(), 2);

	tabs.setCurrentIndex(0);
	tabs.slotGoLeft();
	QCOMPARE(tabs.currentIndex(), 0);
}

void TestEditorTabs::editorChangedSignals()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));

	EditorPage* pPage1 = openPage(tabs, mgr, copySample(QStringLiteral("main.c")));
	EditorPage* pPage2 = openPage(tabs, mgr, copySample(QStringLiteral("shapes.c")));
	QVERIFY(pPage1);
	QVERIFY(pPage2);

	QSignalSpy spy(&tabs, &EditorTabs::editorChanged);
	tabs.setCurrentWidget(pPage1);
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).value<EditorPage*>(), pPage2);
	QCOMPARE(spy.at(0).at(1).value<EditorPage*>(), pPage1);

	// Removing pages: exactly one change to "no page"
	spy.clear();
	tabs.removeCurrentPage();
	tabs.removeCurrentPage();
	QCOMPARE(tabs.count(), 0);
	int nToNull = 0;
	for (const QList<QVariant>& args : std::as_const(spy)) {
		if (args.at(1).value<EditorPage*>() == nullptr)
			nToNull++;
	}
	QCOMPARE(nToNull, 1);
	QVERIFY(spy.last().at(1).value<EditorPage*>() == nullptr);
}

void TestEditorTabs::bookmarksAndSession()
{
	EditorManager mgr;
	EditorTabs tabs;
	QVERIFY(showTabs(tabs));

	const QString sMain = copySample(QStringLiteral("main.c"));
	const QString sShapes = copySample(QStringLiteral("shapes.c"));
	EditorPage* pMain = openPage(tabs, mgr, sMain);
	EditorPage* pShapes = openPage(tabs, mgr, sShapes);
	QVERIFY(pMain);
	QVERIFY(pShapes);

	// Bookmarks of files that are not open are ignored
	FileLocationList fllSet;
	fllSet.append(new FileLocation(sMain, 18, 0));
	fllSet.append(new FileLocation(m_tmp.path() + QStringLiteral("/none.c"), 3, 0));
	tabs.setBookmarks(fllSet);
	qDeleteAll(fllSet);

	FileLocationList fll;
	tabs.getBookmarks(fll);
	QCOMPARE(fll.count(), 1);
	QCOMPARE(fll.at(0)->m_sPath, sMain);
	QCOMPARE(fll.at(0)->m_nLine, 18u);
	QCOMPARE(fll.at(0)->m_nCol, 0u);
	qDeleteAll(fll);
	fll.clear();

	// Open files with their cursor positions
	QVERIFY(pMain->setCursorPos(28, 2));
	uint nLine = 0, nCol = 0;
	QVERIFY(pMain->getCursorPos(nLine, nCol));
	tabs.getOpenFiles(fll);
	QCOMPARE(fll.count(), 2);
	QCOMPARE(fll.at(0)->m_sPath, sMain);
	QCOMPARE(fll.at(0)->m_nLine, 28u);
	QCOMPARE(fll.at(0)->m_nCol, nCol);
	QCOMPARE(fll.at(1)->m_sPath, sShapes);
	QCOMPARE(fll.at(1)->m_nLine, 1u);
	QCOMPARE(fll.at(1)->m_nCol, 1u);
	qDeleteAll(fll);

	// Global Bookmarks shows the 1-based line and its text
	QueryView view;
	tabs.showBookmarks(&view);
	QCOMPARE(view.topLevelItemCount(), 1);
	QCOMPARE(view.topLevelItem(0)->text(1), sMain);
	QCOMPARE(view.topLevelItem(0)->text(2), QStringLiteral("19"));
	QCOMPARE(view.topLevelItem(0)->text(3), QStringLiteral("static int run_app(void)"));
}

void TestEditorTabs::closeAllPrompt()
{
	const QString sPrompt = i18n("Some files contain unsaved changes.\nWould you "
		"like to save these files?");

	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));

	// Cancel keeps everything
	const QString sMain = copySample(QStringLiteral("main.c"));
	EditorPage* pMain = openPage(tabs, mgr, sMain);
	QVERIFY(openPage(tabs, mgr, copySample(QStringLiteral("shapes.c"))));
	QVERIFY(pMain);
	QVERIFY(waitForTags(*pMain));
	const QByteArray baOrig = readFile(sMain);
	pMain->getDocument()->insertText(KTextEditor::Cursor(0, 0), QStringLiteral("x"));

	closeNextMessageBox(QMessageBox::Cancel);
	QVERIFY(!tabs.removeAllPages());
	QCOMPARE(m_sBoxText, sPrompt);
	QCOMPARE(tabs.count(), 2);

	// No closes without saving
	closeNextMessageBox(QMessageBox::No);
	QVERIFY(tabs.removeAllPages());
	QCOMPARE(tabs.count(), 0);
	QCOMPARE(readFile(sMain), baOrig);

	// Yes saves, then closes
	const QString sMain2 = copySample(QStringLiteral("main.c"));
	EditorPage* pMain2 = openPage(tabs, mgr, sMain2);
	QVERIFY(openPage(tabs, mgr, copySample(QStringLiteral("shapes.c"))));
	QVERIFY(pMain2);
	QVERIFY(waitForTags(*pMain2));
	pMain2->getDocument()->insertText(KTextEditor::Cursor(0, 0), QStringLiteral("x"));

	closeNextMessageBox(QMessageBox::Yes);
	QVERIFY(tabs.removeAllPages());
	QCOMPARE(m_sBoxText, sPrompt);
	QCOMPARE(tabs.count(), 0);
	QVERIFY(readFile(sMain2).startsWith('x'));
}

/**
 * Close All reports failure when a page cannot be closed, instead of
 * reporting success with pages still open (or retrying forever). A tab that
 * holds no editor page cannot be removed by removePage().
 */
void TestEditorTabs::closeAllStopsOnFailure()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));
	QVERIFY(openPage(tabs, mgr, copySample(QStringLiteral("main.c"))));

	QLabel* pLabel = new QLabel(QStringLiteral("not an editor"));
	tabs.addTab(pLabel, QStringLiteral("label"));
	tabs.setCurrentWidget(pLabel);

	QTest::ignoreMessage(QtWarningMsg,
		QRegularExpression(QStringLiteral("close all stopped after 0 pages")));
	QVERIFY(!tabs.removeAllPages());
	QCOMPARE(tabs.count(), 2);
}

void TestEditorTabs::closeRequested()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));
	QVERIFY(openPage(tabs, mgr, copySample(QStringLiteral("main.c"))));

	QSignalSpy spy(&tabs, &EditorTabs::editorRemoved);
	emit tabs.tabCloseRequested(0);
	QCOMPARE(tabs.count(), 0);
	QCOMPARE(spy.count(), 1);
}

void TestEditorTabs::closePageDeletesDocument()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));

	EditorPage* pFirst = openPage(tabs, mgr, copySample(QStringLiteral("main.c")));
	EditorPage* pSecond = openPage(tabs, mgr,
		copySample(QStringLiteral("shapes.c")));
	QVERIFY(pFirst);
	QVERIFY(pSecond);

	QPointer<EditorPage> pPage(pFirst);
	QPointer<KTextEditor::Document> pDoc(pFirst->getDocument());
	QPointer<KTextEditor::View> pView(pFirst->getView());

	tabs.setCurrentWidget(pFirst);
	tabs.removeCurrentPage();
	QCOMPARE(tabs.count(), 1);
	QCoreApplication::processEvents();
	QVERIFY(pPage.isNull());
	QVERIFY(pDoc.isNull());
	QVERIFY(pView.isNull());

	uint nLine = 0, nCol = 0;
	QVERIFY(pSecond->getCursorPos(nLine, nCol));

	QVERIFY(tabs.removeAllPages());
	QCOMPARE(tabs.count(), 0);
}

void TestEditorTabs::toggleTagList()
{
	EditorManager mgr;
	EditorTabs tabs;
	QVERIFY(showTabs(tabs));
	EditorPage* pPage = openPage(tabs, mgr, copySample(QStringLiteral("main.c")));
	QVERIFY(pPage);
	QVERIFY(pPage->getTagList()->isVisible());

	QSignalSpy spy(&tabs, &EditorTabs::tagListShownChanged);
	tabs.slotToggleTagList();
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toBool(), false);
	QVERIFY(!EditorPage::isTagListShown());
	QVERIFY(!pPage->getTagList()->isVisible());

	tabs.slotToggleTagList();
	QCOMPARE(spy.count(), 2);
	QCOMPARE(spy.at(1).at(0).toBool(), true);
	QVERIFY(EditorPage::isTagListShown());
	QVERIFY(pPage->getTagList()->isVisible());
}

void TestEditorTabs::dropUrls()
{
	EditorTabs tabs;
	QVERIFY(showTabs(tabs));
	QSignalSpy spy(&tabs, &EditorTabs::filesDropped);

	QMimeData urls;
	urls.setUrls({ QUrl::fromLocalFile(m_tmp.path() + QStringLiteral("/a.c")) });
	QDragEnterEvent enter(QPointF(10, 10), Qt::CopyAction, &urls, Qt::LeftButton,
		Qt::NoModifier);
	enter.setAccepted(false);
	QApplication::sendEvent(&tabs, &enter);
	QVERIFY(enter.isAccepted());

	QDropEvent drop(QPointF(10, 10), Qt::CopyAction, &urls, Qt::LeftButton,
		Qt::NoModifier);
	QApplication::sendEvent(&tabs, &drop);
	QCOMPARE(spy.count(), 1);

	// Text only: not accepted
	QMimeData text;
	text.setText(QStringLiteral("main.c"));
	QDragEnterEvent enterText(QPointF(10, 10), Qt::CopyAction, &text,
		Qt::LeftButton, Qt::NoModifier);
	enterText.setAccepted(true);
	QApplication::sendEvent(&tabs, &enterText);
	QVERIFY(!enterText.isAccepted());
}

QTEST_MAIN(TestEditorTabs)
#include "tst_editortabs.moc"
