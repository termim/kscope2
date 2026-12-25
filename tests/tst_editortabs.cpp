/*
 * tst_editortabs: Qt Test for the tab widgets of the editor module:
 * TabWidget on QTabWidget (the tab list button and the drag
 * signal) and EditorTabs (moving tabs, scrolling to a moved tab, the menu of
 * a tab and its icons, captions, icons, tool tips, the Window menu, Go
 * Left/Right, bookmarks and the session file list, the question about unsaved
 * changes, closing pages, saving and copying the path from the menu of a tab,
 * the tag list toggle, URL drops and tabs with images).
 *
 * Pages hold real KTextEditor 6 documents on the offscreen platform. Files
 * are copies of tests/tooldata/sample/src in a temporary directory; ctags is
 * replaced by tests/fixtures/fake-ctags.sh.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <memory>
#include <QAbstractItemView>
#include <QAccessible>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPixmap>
#include <QPointer>
#include <QProxyStyle>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStyle>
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

#include "app/tabwidget.h"
#include "editor/editormanager.h"
#include "editor/editorpage.h"
#include "editor/editortabs.h"
#include "editor/imagepage.h"
#include "editor/markdownpreview.h"
#include "frontends/ctagstool.h"
#include "query/queryview.h"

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

/**
 * @param	tabs	A tab widget
 * @return	The texts of all tabs, joined in their order
 */
QString tabOrder(const QTabWidget& tabs)
{
	QString sOrder;

	for (int i = 0; i < tabs.count(); i++)
		sOrder += tabs.tabText(i);

	return sOrder;
}

/**
 * @param	tabs	The editor tabs
 * @return	The buttons for the preview on all tabs, also hidden ones without a tab
 */
QList<QToolButton*> previewButtons(const EditorTabs& tabs)
{
	return tabs.tabBar()->findChildren<QToolButton*>(
		QStringLiteral("preview_button"));
}

/**
 * @param	tabs	The editor tabs
 * @param	nTab	The index of a tab
 * @return	The button for the preview at the side without the close button, nullptr if
 *			there is none
 */
QToolButton* previewButton(const EditorTabs& tabs, int nTab)
{
	const QTabBar* pBar = tabs.tabBar();
	const int nClose = pBar->style()->styleHint(
		QStyle::SH_TabBar_CloseButtonPosition, nullptr, pBar);
	const QWidget* pHolder = pBar->tabButton(nTab, nClose == QTabBar::LeftSide ?
		QTabBar::RightSide : QTabBar::LeftSide);

	return pHolder ? pHolder->findChild<QToolButton*>(
		QStringLiteral("preview_button")) : nullptr;
}

/**
 * @param	tabs	The editor tabs
 * @param	nTab	The index of a tab with a button for the preview
 * @return	The widget with the icon of the file, nullptr if there is none
 */
QWidget* fileIcon(const EditorTabs& tabs, int nTab)
{
	const QToolButton* pButton = previewButton(tabs, nTab);
	return pButton ? pButton->parentWidget()->findChild<QWidget*>(
		QStringLiteral("file_icon")) : nullptr;
}

/**
 * @param	pWidget	A widget
 * @return	The name that a screen reader gets for it
 */
QString spokenName(QWidget* pWidget)
{
	const QAccessibleInterface* pInterface = QAccessible::queryAccessibleInterface(
		pWidget);
	return pInterface ? pInterface->text(QAccessible::Name) : QString();
}

/**
 * A style with the close buttons at the left side of the tabs.
 */
class LeftCloseStyle : public QProxyStyle
{
public:
	int styleHint(StyleHint hint, const QStyleOption* pOption, const QWidget* pWidget,
		QStyleHintReturn* pReturn) const override
	{
		return hint == SH_TabBar_CloseButtonPosition ? int(QTabBar::LeftSide) :
			QProxyStyle::styleHint(hint, pOption, pWidget, pReturn);
	}
};

/**
 * Opens the context menu of a tab and closes it again.
 * @param	tabs	The editor tabs
 * @param	nTab	The index of the tab
 * @param	szName	The object name of an action of the menu
 * @return	The action, in the state it had for this tab, nullptr if there is
 *			no such menu or action
 */
QAction* tabAction(EditorTabs& tabs, int nTab, const char* szName)
{
	QTabBar* pBar = tabs.tabBar();

	emit pBar->customContextMenuRequested(pBar->tabRect(nTab).center());
	auto* pMenu = tabs.findChild<QMenu*>(QStringLiteral("tab_menu"));
	if (pMenu == nullptr || !pMenu->isVisible())
		return nullptr;

	pMenu->hide();
	return pMenu->findChild<QAction*>(QLatin1String(szName));
}

/**
 * Chooses an entry of the context menu of a tab.
 * @param	tabs	The editor tabs
 * @param	nTab	The index of the tab
 * @param	szName	The object name of the action
 * @return	true if the action exists and is enabled
 */
bool chooseTabAction(EditorTabs& tabs, int nTab, const char* szName)
{
	QAction* pAction = tabAction(tabs, nTab, szName);
	if (pAction == nullptr || !pAction->isEnabled())
		return false;

	pAction->trigger();
	return true;
}

/**
 * @param	tabs	The editor tabs
 * @param	szName	The object name of an action of the tab menu
 * @return	For each tab '1' if the action is enabled, '0' if it is disabled,
 *			or '?' if it does not exist
 */
QString enabledTabs(EditorTabs& tabs, const char* szName)
{
	QString sEnabled;

	for (int i = 0; i < tabs.count(); i++) {
		const QAction* pAction = tabAction(tabs, i, szName);
		sEnabled += QLatin1Char(!pAction ? '?' : pAction->isEnabled() ? '1' : '0');
	}

	return sEnabled;
}

/**
 * @param	bar		A tab bar
 * @return	The visible buttons that scroll the tabs (none if all tabs fit)
 */
QList<QToolButton*> scrollButtons(const QTabBar& bar)
{
	QList<QToolButton*> listButtons;

	for (const char* szName : {"ScrollLeftButton", "ScrollRightButton"}) {
		auto* pButton = bar.findChild<QToolButton*>(QLatin1String(szName));
		if (pButton != nullptr && pButton->isVisible())
			listButtons << pButton;
	}

	return listButtons;
}

/**
 * @param	tabs	A tab widget
 * @param	nTab	The index of a tab
 * @return	true if no part of the tab is scrolled out of the tab bar or lies
 *			under a scroll button
 */
bool tabVisible(const QTabWidget& tabs, int nTab)
{
	const QTabBar* pBar = tabs.tabBar();
	const QRect rcTab = pBar->tabRect(nTab);
	bool bVisible = rcTab.isValid() && pBar->rect().contains(rcTab);

	for (const QToolButton* pButton : scrollButtons(*pBar)) {
		if (rcTab.intersects(pButton->geometry()))
			bVisible = false;
	}

	if (!bVisible) {
		qInfo() << "tab" << nTab << "is not visible:" << rcTab << "in"
			<< pBar->rect();
		for (const QToolButton* pButton : scrollButtons(*pBar))
			qInfo() << pButton->objectName() << pButton->geometry();
	}

	return bVisible;
}

const QColor clrList(Qt::red);
const QColor clrRW(Qt::green);
const QColor clrRO(Qt::blue);
const QColor clrSave(Qt::yellow);
const QColor clrShow(Qt::cyan);
const QColor clrHide(Qt::magenta);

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
	void dragMovesTab();
	void tabMenuMoves();
	void movedTabVisible_data();
	void movedTabVisible();
	void captionsAndIcons();
	void newFileCaption();
	void modifiedIcon();
	void windowMenu();
	void goLeftRight();
	void editorChangedSignals();
	void bookmarksAndSession();
	void closeAllPrompt();
	void closeAllStopsOnFailure();
	void tabMenuCloses();
	void tabMenuClosesOthers();
	void closeSidePrompt();
	void closeFailedSave();
	void tabMenuSaves();
	void tabMenuSaveAs();
	void tabMenuCopiesPath();
	void tabMenuIcons();
	void closeRequested();
	void closePageDeletesDocument();
	void toggleTagList();
	void togglePreview();
	void previewButton();
	void previewButtonOtherTab();
	void previewButtonSaveAs();
	void previewButtonIcon();
	void previewButtonRight();
	void dropUrls();
	void imageTab();
	void imageTabScaled();
	void imageBesideEditors();
	void imageTabCloses();
	void imageTabMenu();

private:
	QTemporaryDir m_tmp;
	int m_nCopies = 0;
	QTimer* m_pBoxTimer = nullptr;
	QTimer* m_pFileTimer = nullptr;
	QString m_sBoxText;

	QString copySample(const QString& sName);
	QString writeMarkdown(const QString& sName);
	bool showTabs(QTabWidget& tabs);
	EditorPage* openPage(EditorTabs& tabs, EditorManager& mgr,
		const QString& sPath);
	EditorPage* newPage(EditorTabs& tabs, EditorManager& mgr);
	bool waitForTags(EditorPage& page);
	QString saveImage(const QString& sName, const QSize& size = {40, 30});
	QWidget* addImage(EditorTabs& tabs, const QString& sName);
	void connectDeleter(EditorTabs& tabs, EditorManager& mgr);
	void closeNextMessageBox(QMessageBox::StandardButton button);
	void answerFileDialog(const QString& sPath);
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
	if (!QFile::copy(fixture(QStringLiteral("tests/tooldata/sample/src/") + sName),
		sPath)) {
		return QString();
	}
	QFile::setPermissions(sPath, QFile::ReadOwner | QFile::WriteOwner);
	return sPath;
}

/**
 * Writes a Markdown file to a new directory.
 * @param	sName	The file name
 * @return	The full path, empty if the file cannot be written
 */
QString TestEditorTabs::writeMarkdown(const QString& sName)
{
	const QString sDir = m_tmp.path() + QStringLiteral("/copy%1").arg(++m_nCopies);
	QDir().mkpath(sDir);
	QFile file(sDir + QLatin1Char('/') + sName);
	if (!file.open(QIODevice::WriteOnly) || file.write("# Title\n") <= 0)
		return QString();

	return file.fileName();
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
 * Writes a picture to the temporary directory.
 * @param	sName	The file name
 * @param	size	The size of the picture
 * @return	The full path, empty if the file cannot be written
 */
QString TestEditorTabs::saveImage(const QString& sName, const QSize& size)
{
	const QString sPath = m_tmp.filePath(sName);
	QImage image(size, QImage::Format_RGB32);

	// Noise, so that half of the file does not hold the whole picture
	QRandomGenerator random(1);
	for (int y = 0; y < size.height(); y++) {
		for (int x = 0; x < size.width(); x++)
			image.setPixel(x, y, 0xff000000u | random.bounded(0x1000000));
	}

	return image.save(sPath) ? sPath : QString();
}

/**
 * Writes a picture and shows it.
 * @param	tabs	The editor tabs
 * @param	sName	The file name
 * @return	The new current page, nullptr if the picture is not shown
 */
QWidget* TestEditorTabs::addImage(EditorTabs& tabs, const QString& sName)
{
	const QString sPath = saveImage(sName);
	if (sPath.isEmpty() || !tabs.showImage(sPath))
		return nullptr;

	return qobject_cast<ImagePage*>(tabs.currentWidget());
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

/**
 * Answers the next file dialogue.
 * @param	sPath	The file to choose, or an empty string to cancel
 */
void TestEditorTabs::answerFileDialog(const QString& sPath)
{
	delete m_pFileTimer;
	m_pFileTimer = new QTimer(this);
	m_pFileTimer->setInterval(50);
	connect(m_pFileTimer, &QTimer::timeout, this, [this, sPath]() {
		auto* pDlg = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
		if (pDlg == nullptr)
			return;

		m_pFileTimer->stop();
		QPointer<QDialog> pDialog(pDlg);
		auto* pEdit = pDlg->findChild<QLineEdit*>(QStringLiteral("fileNameEdit"));
		if (!sPath.isEmpty() && pEdit != nullptr) {
			// A file selected in the list would win over the name
			for (auto* pView : pDlg->findChildren<QAbstractItemView*>())
				pView->clearSelection();
			pEdit->setText(sPath);
			pDialog->accept();
		}

		// Do not let a test hang
		if (pDialog && pDialog->isVisible())
			pDialog->reject();
	});
	m_pFileTimer->start();
}

void TestEditorTabs::initTestCase()
{
	// KScope sets the availability from the checks of the tools; this test runs
	// them without a KScope
	BaseTool::setAvailable(BaseTool::Cscope, true);
	BaseTool::setAvailable(BaseTool::Ctags, true);
	BaseTool::setAvailable(BaseTool::Dot, true);

	QVERIFY(m_tmp.isValid());
	QStandardPaths::setTestModeEnabled(true);
	QLoggingCategory::setFilterRules(QStringLiteral(
		"kscope.editor.*.debug=true\nkscope.app.tabwidget.debug=true"));
	KLocalizedString::setApplicationDomain("kscope2");
	QVERIFY(KTextEditor::Editor::instance());

	CtagsTool::setProgramPath(fixture(QStringLiteral(
		"tests/fixtures/fake-ctags.sh")));
	qputenv("KSCOPE_FAKE_CTAGS_OUT", fixture(QStringLiteral(
		"tests/tooldata/fixtures/ctags/src_main.c.out")).toLocal8Bit());

	TabWidget::setListIcon(colourIcon(clrList));
	EditorTabs::setIcons({colourIcon(clrRW), colourIcon(clrRO),
		colourIcon(clrSave), colourIcon(clrShow), colourIcon(clrHide)});
}

void TestEditorTabs::init()
{
	EditorPage::setDefaultPrefs(EditorPrefs());
	EditorPage::setDefaultLayout(true, {});
	EditorPage::setDefaultPreview(false, {});
	EditorManager::setWarnModifiedOnDisk(true);
}

void TestEditorTabs::cleanup()
{
	delete m_pBoxTimer;
	m_pBoxTimer = nullptr;
	delete m_pFileTimer;
	m_pFileTimer = nullptr;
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
	QCOMPARE(spokenName(pButton), QStringLiteral("Shows a list of all open tabs"));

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
	const QPoint ptFar(QApplication::startDragDistance() + 5, 0);
	Qt::KeyboardModifiers modifiers = Qt::ControlModifier;

	auto move = [&](const QPoint& pt) {
		QMouseEvent ev(QEvent::MouseMove, QPointF(pt), QPointF(pBar->mapToGlobal(pt)),
			Qt::NoButton, Qt::LeftButton, modifiers);
		QApplication::sendEvent(pBar, &ev);
	};

	// Below the drag distance: nothing
	QTest::mousePress(pBar, Qt::LeftButton, modifiers, ptStart);
	move(ptStart + QPoint(1, 0));
	QCOMPARE(spy.count(), 0);
	QTest::mouseRelease(pBar, Qt::LeftButton, modifiers, ptStart);

	// Without Ctrl the tab bar handles the drag, even if Ctrl is pressed later
	modifiers = Qt::NoModifier;
	QTest::mousePress(pBar, Qt::LeftButton, modifiers, ptStart);
	move(ptStart + ptFar);
	QCOMPARE(spy.count(), 0);
	modifiers = Qt::ControlModifier;
	move(ptStart + 2 * ptFar);
	QCOMPARE(spy.count(), 0);
	QTest::mouseRelease(pBar, Qt::LeftButton, modifiers, ptStart);

	// With Ctrl the page is dragged
	QTest::mousePress(pBar, Qt::LeftButton, modifiers, ptStart);
	move(ptStart + ptFar);
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).value<QWidget*>(), tw.widget(1));
	QTest::mouseRelease(pBar, Qt::LeftButton, modifiers, ptStart);
}

/**
 * Dragging a tab moves it; with Ctrl the page is dragged and the order stays.
 */
void TestEditorTabs::dragMovesTab()
{
	EditorManager mgr;
	EditorTabs tabs;
	QMenu menu;
	tabs.setWindowMenu(&menu);
	for (const char* szName : {"a", "b", "c"}) {
		EditorPage* pPage = newPage(tabs, mgr);
		QVERIFY(pPage);
		tabs.setTabText(tabs.indexOf(pPage), QLatin1String(szName));
	}
	QVERIFY(showTabs(tabs));
	tabs.activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(&tabs));
	tabs.setCurrentIndex(0);
	QWidget* pPage = tabs.widget(0);

	QTabBar* pBar = tabs.tabBar();
	auto drag = [pBar](const QPoint& ptFrom, int nToX,
		Qt::KeyboardModifiers modifiers) {
		const int nStep = (nToX > ptFrom.x()) ? 5 : -5;
		QPoint pt = ptFrom;
		QTest::mousePress(pBar, Qt::LeftButton, modifiers, pt);
		while ((nToX - pt.x()) * nStep > 0) {
			pt.rx() += nStep;
			QMouseEvent ev(QEvent::MouseMove, QPointF(pt),
				QPointF(pBar->mapToGlobal(pt)), Qt::NoButton, Qt::LeftButton,
				modifiers);
			QApplication::sendEvent(pBar, &ev);
		}
		QTest::mouseRelease(pBar, Qt::LeftButton, modifiers, pt);
	};

	QSignalSpy spyDrag(&tabs, &TabWidget::initiateDrag);
	QSignalSpy spyChanged(&tabs, &EditorTabs::editorChanged);
	drag(pBar->tabRect(0).center(), pBar->tabRect(2).center().x() + 20,
		Qt::NoModifier);
	QCOMPARE(tabOrder(tabs), QStringLiteral("bca"));
	QCOMPARE(spyDrag.count(), 0);
	QCOMPARE(spyChanged.count(), 0);
	QCOMPARE(tabs.currentWidget(), pPage);
	QVERIFY(pPage->isVisible());
	QVERIFY(pPage->isAncestorOf(QApplication::focusWidget()));

	// The Window menu follows the new order
	menu.popup(QPoint());
	menu.hide();
	QStringList slTexts;
	for (const QAction* pAction : menu.actions())
		slTexts << pAction->text();
	QCOMPARE(slTexts, (QStringList{"&0 b", "&1 c", "&2 a"}));

	// The pages have no file, so no system drag starts
	drag(pBar->tabRect(2).center(), 0, Qt::ControlModifier);
	QCOMPARE(spyDrag.count(), 1);
	QCOMPARE(tabOrder(tabs), QStringLiteral("bca"));
}

/**
 * The move commands of the tab menu act on the clicked tab; the current page
 * and the keyboard focus stay.
 */
void TestEditorTabs::tabMenuMoves()
{
	EditorManager mgr;
	EditorTabs tabs;
	for (const char* szName : {"a", "b", "c", "d"}) {
		EditorPage* pPage = newPage(tabs, mgr);
		QVERIFY(pPage);
		tabs.setTabText(tabs.indexOf(pPage), QLatin1String(szName));
	}
	QVERIFY(showTabs(tabs));
	tabs.activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(&tabs));
	EditorPage* pCurrent = tabs.getCurrentPage();
	QCOMPARE(tabs.currentIndex(), 3);
	pCurrent->setEditorFocus();

	QCOMPARE(enabledTabs(tabs, "tab_move_left"), QStringLiteral("0111"));
	QCOMPARE(enabledTabs(tabs, "tab_move_first"), QStringLiteral("0111"));
	QCOMPARE(enabledTabs(tabs, "tab_move_right"), QStringLiteral("1110"));
	QCOMPARE(enabledTabs(tabs, "tab_move_last"), QStringLiteral("1110"));

	const struct { int nTab; const char* szName; const char* szOrder; } steps[] = {
		{1, "tab_move_left", "bacd"}, {1, "tab_move_last", "bcda"},
		{2, "tab_move_first", "dbca"}, {0, "tab_move_right", "bdca"},
		{0, "tab_move_last", "dcab"}};
	QSignalSpy spy(&tabs, &EditorTabs::editorChanged);
	for (const auto& step : steps) {
		QVERIFY2(chooseTabAction(tabs, step.nTab, step.szName), step.szOrder);
		QCOMPARE(tabOrder(tabs), QLatin1String(step.szOrder));
		QCOMPARE(tabs.getCurrentPage(), pCurrent);
		QVERIFY2(pCurrent->isVisible(), step.szOrder);
		QVERIFY2(pCurrent->isAncestorOf(QApplication::focusWidget()),
			step.szOrder);
	}
	QCOMPARE(spy.count(), 0);

	// No menu beyond the last tab
	QTabBar* pBar = tabs.tabBar();
	emit pBar->customContextMenuRequested(
		pBar->tabRect(3).center() + QPoint(pBar->tabRect(3).width(), 0));
	QVERIFY(!tabs.findChild<QMenu*>(QStringLiteral("tab_menu"))->isVisible());
}

void TestEditorTabs::movedTabVisible_data()
{
	QTest::addColumn<Qt::LayoutDirection>("direction");
	QTest::newRow("left to right") << Qt::LeftToRight;
	QTest::newRow("right to left") << Qt::RightToLeft;
}

/**
 * A tab moved by the menu is visible afterwards, if there are more tabs than
 * fit in the window. The current page and the keyboard focus stay.
 */
void TestEditorTabs::movedTabVisible()
{
	QFETCH(Qt::LayoutDirection, direction);
	const int nTabs = 20;
	EditorManager mgr;
	EditorTabs tabs;
	tabs.setLayoutDirection(direction);
	for (int i = 0; i < nTabs; i++) {
		EditorPage* pPage = newPage(tabs, mgr);
		QVERIFY(pPage);
		tabs.setTabText(tabs.indexOf(pPage), QStringLiteral("file%1.c").arg(i));
	}
	QVERIFY(showTabs(tabs));
	tabs.resize(500, 600);
	QTabBar* pBar = tabs.tabBar();
	QVERIFY2(QTest::qWaitFor([&]() {
		return tabs.width() == 500 && scrollButtons(*pBar).size() == 2;
	}), "the tab bar has no scroll buttons with the known names");
	tabs.activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(&tabs));

	EditorPage* pCurrent = nullptr;
	QSignalSpy spy(&tabs, &EditorTabs::editorChanged);
	const auto setCurrent = [&](int nTab) {
		tabs.setCurrentIndex(nTab);
		pCurrent = tabs.getCurrentPage();
		pCurrent->setEditorFocus();
		spy.clear();
	};
	const auto move = [&](int nFrom, const char* szName, int nTo) {
		const QWidget* pPage = tabs.widget(nFrom);
		QVERIFY2(tabVisible(tabs, nFrom), szName);
		QVERIFY2(chooseTabAction(tabs, nFrom, szName), szName);
		QCOMPARE(tabs.indexOf(pPage), nTo);
		QVERIFY2(tabVisible(tabs, nTo), szName);
		QCOMPARE(tabs.getCurrentPage(), pCurrent);
		QCOMPARE(spy.count(), 0);
		QVERIFY2(pCurrent->isAncestorOf(QApplication::focusWidget()), szName);
	};

	// The current tab
	setCurrent(10);
	move(10, "tab_move_first", 0);
	if (QTest::currentTestFailed())
		return;
	move(0, "tab_move_last", nTabs - 1);
	if (QTest::currentTestFailed())
		return;

	// Another tab: the current one may scroll out of view
	setCurrent(10);
	const int nOther = tabVisible(tabs, 11) ? 11 : 9;
	move(nOther, "tab_move_last", nTabs - 1);
	if (QTest::currentTestFailed())
		return;
	move(nTabs - 1, "tab_move_first", 0);
	if (QTest::currentTestFailed())
		return;

	// One step beyond the visible part
	int nLast = 0;
	while (nLast + 1 < nTabs && tabVisible(tabs, nLast + 1))
		nLast++;
	QVERIFY(nLast > 1);
	QVERIFY(nLast < nTabs - 1);
	move(nLast, "tab_move_right", nLast + 1);
	if (QTest::currentTestFailed())
		return;

	// No scrolling if the tab is visible anyway
	int nFirst = 0;
	while (nFirst < nTabs && !tabVisible(tabs, nFirst))
		nFirst++;
	QVERIFY(nFirst + 2 < nTabs);
	QVERIFY(tabVisible(tabs, nFirst + 2));
	const QRect rcFirst = pBar->tabRect(0);
	move(nFirst + 1, "tab_move_right", nFirst + 2);
	QCOMPARE(pBar->tabRect(0), rcFirst);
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

/**
 * The close commands of the tab menu act on the clicked tab.
 */
void TestEditorTabs::tabMenuCloses()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));
	for (const char* szName : {"a", "b", "c", "d", "e"}) {
		EditorPage* pPage = newPage(tabs, mgr);
		QVERIFY(pPage);
		tabs.setTabText(tabs.indexOf(pPage), QLatin1String(szName));
	}
	QCOMPARE(tabs.currentIndex(), 4);

	QCOMPARE(enabledTabs(tabs, "tab_close"), QStringLiteral("11111"));
	QCOMPARE(enabledTabs(tabs, "tab_close_left"), QStringLiteral("01111"));
	QCOMPARE(enabledTabs(tabs, "tab_close_right"), QStringLiteral("11110"));
	QCOMPARE(enabledTabs(tabs, "tab_close_all"), QStringLiteral("11111"));

	// The current page stays
	QSignalSpy spyChanged(&tabs, &EditorTabs::editorChanged);
	QVERIFY(chooseTabAction(tabs, 1, "tab_close_left"));
	QCOMPARE(tabOrder(tabs), QStringLiteral("bcde"));
	QCOMPARE(spyChanged.count(), 0);

	// The current page is closed: the clicked one takes its place at once
	QVERIFY(chooseTabAction(tabs, 1, "tab_close_right"));
	QCOMPARE(tabOrder(tabs), QStringLiteral("bc"));
	QCOMPARE(spyChanged.count(), 1);
	QCOMPARE(tabs.currentIndex(), 1);

	QVERIFY(chooseTabAction(tabs, 0, "tab_close"));
	QCOMPARE(tabOrder(tabs), QStringLiteral("c"));

	// Close All is left to the main window
	QSignalSpy spyAll(&tabs, &EditorTabs::closeAllRequested);
	QVERIFY(chooseTabAction(tabs, 0, "tab_close_all"));
	QCOMPARE(spyAll.count(), 1);
	QCOMPARE(tabs.count(), 1);
}

/**
 * Close Others leaves only the clicked tab, and asks once about the unsaved
 * changes of the files that it closes.
 */
void TestEditorTabs::tabMenuClosesOthers()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));
	for (const char* szName : {"a", "b", "c", "d"}) {
		EditorPage* pPage = newPage(tabs, mgr);
		QVERIFY(pPage);
		tabs.setTabText(tabs.indexOf(pPage), QLatin1String(szName));
	}
	QCOMPARE(tabs.currentIndex(), 3);
	QCOMPARE(enabledTabs(tabs, "tab_close_others"), QStringLiteral("1111"));

	// The current page is closed: the clicked one takes its place at once
	QWidget* pClicked = tabs.widget(1);
	QSignalSpy spy(&tabs, &EditorTabs::editorChanged);
	QVERIFY(chooseTabAction(tabs, 1, "tab_close_others"));
	QCOMPARE(tabOrder(tabs), QStringLiteral("b"));
	QCOMPARE(spy.count(), 1);
	QCOMPARE(tabs.currentWidget(), pClicked);
	QCOMPARE(enabledTabs(tabs, "tab_close_others"), QStringLiteral("0"));

	// The current page stays
	QVERIFY(newPage(tabs, mgr));
	QVERIFY(newPage(tabs, mgr));
	tabs.setCurrentIndex(1);
	pClicked = tabs.currentWidget();
	spy.clear();
	QVERIFY(chooseTabAction(tabs, 1, "tab_close_others"));
	QCOMPARE(tabs.count(), 1);
	QCOMPARE(tabs.currentWidget(), pClicked);
	QCOMPARE(spy.count(), 0);
	QVERIFY(tabs.removeAllPages());

	// Three files with unsaved changes
	QStringList slPaths;
	QList<EditorPage*> listPages;
	for (int i = 0; i < 3; i++) {
		slPaths << copySample(QStringLiteral("main.c"));
		listPages << openPage(tabs, mgr, slPaths.last());
		QVERIFY(listPages.last());
		QVERIFY(waitForTags(*listPages.last()));
	}
	const QByteArray baOrig = readFile(slPaths.at(0));
	for (EditorPage* pPage : std::as_const(listPages)) {
		pPage->getDocument()->insertText(KTextEditor::Cursor(0, 0),
			QStringLiteral("x"));
	}

	// Cancel keeps everything
	closeNextMessageBox(QMessageBox::Cancel);
	QVERIFY(chooseTabAction(tabs, 1, "tab_close_others"));
	QVERIFY(!m_sBoxText.isEmpty());
	QCOMPARE(tabs.count(), 3);
	for (const QString& sPath : std::as_const(slPaths))
		QCOMPARE(readFile(sPath), baOrig);

	// Yes saves only the closed files
	closeNextMessageBox(QMessageBox::Yes);
	QVERIFY(chooseTabAction(tabs, 1, "tab_close_others"));
	QVERIFY(!m_sBoxText.isEmpty());
	QCOMPARE(tabs.count(), 1);
	QCOMPARE(tabs.currentWidget(), listPages.at(1));
	QCOMPARE(readFile(slPaths.at(0)), 'x' + baOrig);
	QCOMPARE(readFile(slPaths.at(1)), baOrig);
	QCOMPARE(readFile(slPaths.at(2)), 'x' + baOrig);
	QVERIFY(listPages.at(1)->isModified());
}

/**
 * Close Left and Close Right ask once about the unsaved changes of the files
 * that they close, and leave the other files alone.
 */
void TestEditorTabs::closeSidePrompt()
{
	const QString sPrompt = i18n("Some files contain unsaved changes.\nWould you "
		"like to save these files?");
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));

	QStringList slPaths;
	QList<EditorPage*> listPages;
	for (int i = 0; i < 3; i++) {
		slPaths << copySample(QStringLiteral("main.c"));
		listPages << openPage(tabs, mgr, slPaths.last());
		QVERIFY(listPages.last());
		QVERIFY(waitForTags(*listPages.last()));
	}
	const QByteArray baOrig = readFile(slPaths.at(0));
	for (int i : {0, 2}) {
		listPages.at(i)->getDocument()->insertText(KTextEditor::Cursor(0, 0),
			QStringLiteral("x"));
	}

	// Cancel keeps everything
	closeNextMessageBox(QMessageBox::Cancel);
	QVERIFY(chooseTabAction(tabs, 1, "tab_close_right"));
	QCOMPARE(m_sBoxText, sPrompt);
	QCOMPARE(tabs.count(), 3);
	QCOMPARE(tabs.currentWidget(), listPages.at(2));
	QCOMPARE(readFile(slPaths.at(2)), baOrig);

	// Yes saves only the closed files
	closeNextMessageBox(QMessageBox::Yes);
	QVERIFY(chooseTabAction(tabs, 1, "tab_close_right"));
	QCOMPARE(m_sBoxText, sPrompt);
	QCOMPARE(tabs.count(), 2);
	QCOMPARE(readFile(slPaths.at(2)), 'x' + baOrig);
	QCOMPARE(readFile(slPaths.at(0)), baOrig);
	QVERIFY(listPages.at(0)->isModified());

	// No closes without saving
	closeNextMessageBox(QMessageBox::No);
	QVERIFY(chooseTabAction(tabs, 1, "tab_close_left"));
	QCOMPARE(m_sBoxText, sPrompt);
	QCOMPARE(tabs.count(), 1);
	QCOMPARE(tabs.currentWidget(), listPages.at(1));
	QCOMPARE(readFile(slPaths.at(0)), baOrig);

	// Changes in files that stay open do not matter
	QVERIFY(openPage(tabs, mgr, copySample(QStringLiteral("shapes.c"))));
	listPages.at(1)->getDocument()->insertText(KTextEditor::Cursor(0, 0),
		QStringLiteral("x"));
	closeNextMessageBox(QMessageBox::Cancel);
	QVERIFY(chooseTabAction(tabs, 0, "tab_close_right"));
	QCOMPARE(m_sBoxText, QString());
	QCOMPARE(tabs.count(), 1);
	QVERIFY(listPages.at(1)->isModified());
}

/**
 * No file is closed if one of them could not be saved. Here the user cancels
 * the Save As dialogue of a new file.
 */
void TestEditorTabs::closeFailedSave()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));
	EditorPage* pNew = newPage(tabs, mgr);
	QVERIFY(pNew);
	pNew->getDocument()->insertText(KTextEditor::Cursor(0, 0),
		QStringLiteral("x"));

	int nQuestions = 0, nDialogs = 0;
	QTimer timer;
	connect(&timer, &QTimer::timeout, this, [&]() {
		QWidget* pModal = QApplication::activeModalWidget();
		auto* pBox = qobject_cast<QMessageBox*>(pModal);
		if (pBox != nullptr && pBox->button(QMessageBox::Yes) != nullptr) {
			nQuestions++;
			pBox->button(QMessageBox::Yes)->click();
		}
		else if (auto* pDlg = qobject_cast<QDialog*>(pModal)) {
			nDialogs++;
			pDlg->reject();
		}
	});
	timer.start(50);

	QVERIFY(!tabs.removeAllPages());
	QCOMPARE(nQuestions, 1);
	QCOMPARE(nDialogs, 1);
	QCOMPARE(tabs.count(), 1);
	QVERIFY(pNew->isModified());

	QVERIFY(newPage(tabs, mgr));
	QVERIFY(chooseTabAction(tabs, 1, "tab_close_left"));
	QCOMPARE(nQuestions, 2);
	QCOMPARE(nDialogs, 2);
	QCOMPARE(tabs.count(), 2);
	QVERIFY(pNew->isModified());
}

/**
 * The entries of the tab menu in their groups; Save works on the clicked tab
 * and Save All on all tabs.
 */
void TestEditorTabs::tabMenuSaves()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));

	QStringList slPaths;
	QList<EditorPage*> listPages;
	for (int i = 0; i < 3; i++) {
		slPaths << copySample(QStringLiteral("main.c"));
		listPages << openPage(tabs, mgr, slPaths.last());
		QVERIFY(listPages.last());
		QVERIFY(waitForTags(*listPages.last()));
	}
	const QByteArray baOrig = readFile(slPaths.at(0));
	const auto change = [&listPages](int i) {
		listPages.at(i)->getDocument()->insertText(KTextEditor::Cursor(0, 0),
			QStringLiteral("x"));
	};

	QCOMPARE(enabledTabs(tabs, "tab_save"), QStringLiteral("000"));
	QCOMPARE(enabledTabs(tabs, "tab_save_as"), QStringLiteral("111"));
	QCOMPARE(enabledTabs(tabs, "tab_save_all"), QStringLiteral("000"));
	QStringList slMenu;
	for (const QAction* pAction :
		tabs.findChild<QMenu*>(QStringLiteral("tab_menu"))->actions()) {
		slMenu << (pAction->isSeparator() ? QStringLiteral("-") :
			pAction->objectName());
	}
	QCOMPARE(slMenu, (QStringList{"tab_move_left", "tab_move_right",
		"tab_move_first", "tab_move_last", "-", "tab_close", "tab_close_others",
		"tab_close_left", "tab_close_right", "tab_close_all", "-", "tab_save",
		"tab_save_as", "tab_save_all", "-", "tab_copy_path"}));

	change(0);
	change(1);
	QCOMPARE(enabledTabs(tabs, "tab_save"), QStringLiteral("110"));
	QCOMPARE(enabledTabs(tabs, "tab_save_all"), QStringLiteral("111"));

	QSignalSpy spy(&tabs, &EditorTabs::editorChanged);
	QVERIFY(chooseTabAction(tabs, 0, "tab_save"));
	QCOMPARE(readFile(slPaths.at(0)), 'x' + baOrig);
	QCOMPARE(readFile(slPaths.at(1)), baOrig);
	QVERIFY(!listPages.at(0)->isModified());
	QCOMPARE(tabs.currentWidget(), listPages.at(2));

	change(0);
	QVERIFY(chooseTabAction(tabs, 2, "tab_save_all"));
	QCOMPARE(readFile(slPaths.at(0)), "xx" + baOrig);
	QCOMPARE(readFile(slPaths.at(1)), 'x' + baOrig);
	QCOMPARE(spy.count(), 0);

	// A new file needs a name
	listPages << newPage(tabs, mgr);
	QVERIFY(listPages.last());
	change(3);
	const QString sNew = m_tmp.path() + QStringLiteral("/saved.c");
	answerFileDialog(sNew);
	QVERIFY(chooseTabAction(tabs, 3, "tab_save"));
	QCOMPARE(readFile(sNew), QByteArray("x\n"));
	QCOMPARE(tabs.tabText(3), QStringLiteral("saved.c"));
}

/**
 * Save As gives the clicked tab a new path, and the old path is forgotten.
 */
void TestEditorTabs::tabMenuSaveAs()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));
	const QString sFirst = copySample(QStringLiteral("main.c"));
	const QString sSecond = copySample(QStringLiteral("shapes.c"));
	const QString sThird = copySample(QStringLiteral("main.c"));
	const QString sNew = m_tmp.path() + QStringLiteral("/renamed.c");
	EditorPage* pFirst = openPage(tabs, mgr, sFirst);
	EditorPage* pSecond = openPage(tabs, mgr, sSecond);
	QVERIFY(pFirst);
	QVERIFY(pSecond);

	// Cancel
	answerFileDialog(QString());
	QVERIFY(chooseTabAction(tabs, 0, "tab_save_as"));
	QCOMPARE(pFirst->getFilePath(), sFirst);
	QCOMPARE(tabs.tabText(0), QStringLiteral("main.c"));

	// A new path; the current page stays
	answerFileDialog(sNew);
	QVERIFY(chooseTabAction(tabs, 0, "tab_save_as"));
	QCOMPARE(readFile(sNew), readFile(sFirst));
	QCOMPARE(tabs.tabText(0), QStringLiteral("renamed.c"));
	QCOMPARE(tabs.tabToolTip(0), sNew);
	QCOMPARE(tabs.currentWidget(), pSecond);
	QVERIFY(tabs.findEditorPage(sFirst) == nullptr);
	QCOMPARE(tabs.findEditorPage(sNew), pFirst);

	QVERIFY(chooseTabAction(tabs, 0, "tab_close"));
	QVERIFY(tabs.findEditorPage(sFirst) == nullptr);
	QVERIFY(tabs.findEditorPage(sNew) == nullptr);

	// The path of another open file: it belongs to the file saved last
	QVERIFY(openPage(tabs, mgr, sThird));
	answerFileDialog(sThird);
	closeNextMessageBox(QMessageBox::Yes);
	QVERIFY(chooseTabAction(tabs, 0, "tab_save_as"));
	QCOMPARE(pSecond->getFilePath(), sThird);
	QVERIFY(chooseTabAction(tabs, 0, "tab_close_right"));
	QCOMPARE(tabs.count(), 1);
	QCOMPARE(tabs.findEditorPage(sThird), pSecond);
	QVERIFY(tabs.findEditorPage(sSecond) == nullptr);
}

/**
 * Copy Path copies the full path of the clicked tab.
 */
void TestEditorTabs::tabMenuCopiesPath()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));
	const QString sPath = copySample(QStringLiteral("main.c"));
	QVERIFY(openPage(tabs, mgr, sPath));
	QVERIFY(newPage(tabs, mgr));

	QGuiApplication::clipboard()->clear();
	QCOMPARE(enabledTabs(tabs, "tab_copy_path"), QStringLiteral("10"));
	QVERIFY(chooseTabAction(tabs, 0, "tab_copy_path"));
	QCOMPARE(QGuiApplication::clipboard()->text(), sPath);
}

/**
 * Each command of the tab menu has its icon of the icon theme. The test uses
 * its own theme, so it does not depend on the installed ones.
 */
void TestEditorTabs::tabMenuIcons()
{
	const QStringList slExpected {"tab_move_left: go-previous",
		"tab_move_right: go-next", "tab_move_first: go-first",
		"tab_move_last: go-last", "tab_close: tab-close",
		"tab_close_others: tab-close-other", "tab_close_left: view-left-close",
		"tab_close_right: view-right-close", "tab_close_all: window-close",
		"tab_save: document-save", "tab_save_as: document-save-as",
		"tab_save_all: document-save-all", "tab_copy_path: edit-copy-path"};

	// Create the theme
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString sTheme = dir.path() + QStringLiteral("/kscope-test");
	QVERIFY(QDir().mkpath(sTheme + QStringLiteral("/16")));
	QFile file(sTheme + QStringLiteral("/index.theme"));
	const QByteArray baIndex("[Icon Theme]\nName=kscope-test\nComment=Test\n"
		"Directories=16\n\n[16]\nSize=16\nType=Fixed\n");
	QVERIFY(file.open(QIODevice::WriteOnly));
	QCOMPARE(file.write(baIndex), baIndex.size());
	file.close();
	QCOMPARE(file.error(), QFile::NoError);
	QPixmap pix(16, 16);
	pix.fill(Qt::red);
	for (const QString& sEntry : slExpected) {
		const QString sPath = sTheme + QStringLiteral("/16/") +
			sEntry.section(QStringLiteral(": "), 1) + QStringLiteral(".png");
		QVERIFY2(pix.save(sPath), qPrintable(sPath));
	}

	// Use only this theme, without the fallback theme
	const QStringList slOldPaths = QIcon::themeSearchPaths();
	const QString sOldName = QIcon::themeName();
	const auto restore = qScopeGuard([&]() {
		QIcon::setThemeSearchPaths(slOldPaths);
		QIcon::setThemeName(sOldName);
	});
	QIcon::setThemeSearchPaths({dir.path()});
	QIcon::setThemeName(QStringLiteral("kscope-test"));

	EditorTabs tabs;
	QStringList slIcons;
	for (const QAction* pAction :
		tabs.findChild<QMenu*>(QStringLiteral("tab_menu"))->actions()) {
		if (!pAction->isSeparator()) {
			slIcons << pAction->objectName() + QStringLiteral(": ") +
				pAction->icon().name();
		}
	}
	QCOMPARE(slIcons, slExpected);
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

/**
 * The preview of Markdown files is switched for all pages, also while an image is
 * the current tab.
 */
void TestEditorTabs::togglePreview()
{
	const QString sPath = m_tmp.filePath(QStringLiteral("preview.md"));
	QFile file(sPath);
	QVERIFY(file.open(QIODevice::WriteOnly));
	QVERIFY(file.write("# Title\n") > 0);
	file.close();

	EditorManager mgr;
	EditorTabs tabs;
	QVERIFY(showTabs(tabs));
	EditorPage* pPage = openPage(tabs, mgr, sPath);
	QVERIFY(pPage);
	QVERIFY(pPage->getPreview() == nullptr);

	QSignalSpy spy(&tabs, &EditorTabs::previewShownChanged);
	tabs.slotTogglePreview();
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toBool(), true);
	QVERIFY(EditorPage::isPreviewShown());
	QVERIFY(pPage->getPreview() && pPage->getPreview()->isVisible());
	QCOMPARE(pPage->getPreview()->toPlainText(), QStringLiteral("Title"));

	// The page follows when it becomes the current one
	QVERIFY(addImage(tabs, QStringLiteral("preview.png")));
	tabs.slotTogglePreview();
	QCOMPARE(spy.count(), 2);
	QCOMPARE(spy.at(1).at(0).toBool(), false);
	QVERIFY(!EditorPage::isPreviewShown());
	tabs.setCurrentWidget(pPage);
	QVERIFY(!pPage->getPreview()->isVisible());
}

/**
 * The tab of a Markdown file has a button that shows or hides the preview of all these
 * files. Other tabs have none.
 */
void TestEditorTabs::previewButton()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));
	EditorPage* pFirst = openPage(tabs, mgr, writeMarkdown(QStringLiteral("a.md")));
	QVERIFY(pFirst);
	QVERIFY(openPage(tabs, mgr, copySample(QStringLiteral("main.c"))));
	QVERIFY(addImage(tabs, QStringLiteral("button.png")));
	EditorPage* pLast = openPage(tabs, mgr, writeMarkdown(QStringLiteral("b.md")));
	QVERIFY(pLast);

	const auto checkState = [&tabs](const QColor& colour, const QString& sToolTip) {
		// The C file and the image never have a button
		QCOMPARE(previewButtons(tabs).size(), 2);
		QVERIFY(::previewButton(tabs, 1) == nullptr);
		QVERIFY(::previewButton(tabs, 2) == nullptr);

		for (int nTab : {0, 3}) {
			QToolButton* pButton = ::previewButton(tabs, nTab);
			QVERIFY(pButton && pButton->isVisible());
			QCOMPARE(iconColour(pButton->icon()), colour);
			QCOMPARE(pButton->toolTip(), sToolTip);
			QCOMPARE(spokenName(pButton), sToolTip);

			// Breeze paints a background behind direct children of the tab bar
			QVERIFY(pButton->parentWidget() != tabs.tabBar());
			QCOMPARE(pButton->focusPolicy(), Qt::NoFocus);
		}
	};
	checkState(clrShow, QStringLiteral("Show the preview"));
	if (QTest::currentTestFailed())
		return;

	// The button of the current tab
	QTest::mouseClick(::previewButton(tabs, 3), Qt::LeftButton);
	QVERIFY(EditorPage::isPreviewShown());
	QVERIFY(pLast->getPreview() && pLast->getPreview()->isVisible());
	checkState(clrHide, QStringLiteral("Hide the preview"));
	if (QTest::currentTestFailed())
		return;

	// The menu changes the buttons, too, also while an image is shown
	tabs.setCurrentIndex(2);
	tabs.slotTogglePreview();
	checkState(clrShow, QStringLiteral("Show the preview"));
	if (QTest::currentTestFailed())
		return;

	// So do the preferences
	EditorPage::setDefaultPreview(true, {});
	tabs.applyPrefs();
	checkState(clrHide, QStringLiteral("Hide the preview"));
	if (QTest::currentTestFailed())
		return;

	// The button works on its page after the tab was moved
	tabs.tabBar()->moveTab(0, 2);
	QCOMPARE(tabs.indexOf(pFirst), 2);
	QTest::mouseClick(::previewButton(tabs, 2), Qt::LeftButton);
	QCOMPARE(tabs.currentWidget(), pFirst);
	QVERIFY(!EditorPage::isPreviewShown());

	// The tab bar deletes the button with its tab
	QPointer<QToolButton> pButton(::previewButton(tabs, 2));
	tabs.slotRemovePage(pFirst);
	QTRY_VERIFY(pButton == nullptr);
	QCOMPARE(previewButtons(tabs).size(), 1);
}

/**
 * The button of another tab selects this tab first, and a right click on a button opens
 * the menu of its tab.
 */
void TestEditorTabs::previewButtonOtherTab()
{
	EditorManager mgr;
	EditorTabs tabs;
	QVERIFY(showTabs(tabs));
	EditorPage* pFirst = openPage(tabs, mgr, writeMarkdown(QStringLiteral("a.md")));
	EditorPage* pSecond = openPage(tabs, mgr, writeMarkdown(QStringLiteral("b.md")));
	QVERIFY(pFirst);
	QVERIFY(pSecond);
	tabs.slotTogglePreview();
	QVERIFY(pSecond->getPreview() && pSecond->getPreview()->isVisible());
	QVERIFY(pFirst->getPreview() == nullptr);
	QSignalSpy spy(&tabs, &EditorTabs::previewShownChanged);

	// A tab that is cut off would scroll away from the pointer if it was selected now
	QTest::mousePress(::previewButton(tabs, 0), Qt::LeftButton);
	QCOMPARE(tabs.currentWidget(), pSecond);
	QCOMPARE(spy.size(), 0);
	QTest::mouseRelease(::previewButton(tabs, 0), Qt::LeftButton);
	QCOMPARE(tabs.currentWidget(), pFirst);
	QCOMPARE(spy.size(), 1);
	QCOMPARE(spy.at(0).at(0).toBool(), false);

	// A preview that was never shown is not rendered only to hide it
	QVERIFY(pFirst->getPreview() == nullptr);
	QVERIFY(pFirst->getView()->hasFocus() ||
		pFirst->getView()->isAncestorOf(QApplication::focusWidget()));

	QTest::mouseClick(::previewButton(tabs, 1), Qt::LeftButton);
	QCOMPARE(tabs.currentWidget(), pSecond);
	QCOMPARE(spy.size(), 2);
	QCOMPARE(spy.at(1).at(0).toBool(), true);
	QVERIFY(pSecond->getPreview()->isVisible());

	// The menu of the tab, not of the current one
	QToolButton* pButton = ::previewButton(tabs, 0);
	const QPoint pos = pButton->rect().center();
	QContextMenuEvent event(QContextMenuEvent::Mouse, pos, pButton->mapToGlobal(pos));
	QApplication::sendEvent(pButton, &event);
	auto* pMenu = tabs.findChild<QMenu*>(QStringLiteral("tab_menu"));
	QVERIFY(pMenu && pMenu->isVisible());
	QVERIFY(!pMenu->findChild<QAction*>(QStringLiteral("tab_move_left"))->isEnabled());
	QVERIFY(pMenu->findChild<QAction*>(QStringLiteral("tab_move_right"))->isEnabled());
	pMenu->hide();
	QCOMPARE(tabs.currentWidget(), pSecond);
	QCOMPARE(spy.size(), 2);
}

/**
 * Save As adds or removes the button, as the type of the file changes.
 */
void TestEditorTabs::previewButtonSaveAs()
{
	EditorManager mgr;
	EditorTabs tabs;
	QVERIFY(showTabs(tabs));
	EditorPage* pPage = newPage(tabs, mgr);
	QVERIFY(pPage);
	pPage->setNewFile();
	QCOMPARE(previewButtons(tabs).size(), 0);
	pPage->getDocument()->setText(QStringLiteral("# Title\n"));
	QCOMPARE(previewButtons(tabs).size(), 0);

	const QString sDir = m_tmp.path() + QStringLiteral("/copy%1").arg(++m_nCopies);
	QVERIFY(QDir().mkpath(sDir));
	const auto saveAs = [&](const QString& sName) {
		QSignalSpy spy(pPage, &EditorPage::fileOpened);
		return pPage->getDocument()->saveAs(QUrl::fromLocalFile(
			sDir + QLatin1Char('/') + sName)) && (spy.size() || spy.wait(5000));
	};
	QVERIFY(saveAs(QStringLiteral("a.md")));
	QVERIFY(::previewButton(tabs, 0) != nullptr);
	QCOMPARE(iconColour(::previewButton(tabs, 0)->icon()), clrShow);

	// The same name again
	QVERIFY(saveAs(QStringLiteral("a.md")));
	QCOMPARE(previewButtons(tabs).size(), 1);

	QTest::mouseClick(::previewButton(tabs, 0), Qt::LeftButton);
	QVERIFY(pPage->getPreview() && pPage->getPreview()->isVisible());
	QVERIFY(saveAs(QStringLiteral("a.txt")));
	QVERIFY(::previewButton(tabs, 0) == nullptr);
	QVERIFY(!pPage->getPreview()->isVisible());

	// The tab bar only hides a button that is taken away
	QTRY_COMPARE(previewButtons(tabs).size(), 0);

	// The button shows the current setting
	QVERIFY(saveAs(QStringLiteral("b.md")));
	QVERIFY(::previewButton(tabs, 0) != nullptr);
	QCOMPARE(iconColour(::previewButton(tabs, 0)->icon()), clrHide);
	QVERIFY(pPage->getPreview()->isVisible());

	// A new file has no button while the preview is on, either
	EditorPage* pNew = newPage(tabs, mgr);
	QVERIFY(pNew);
	pNew->setNewFile();
	tabs.applyPrefs();
	QVERIFY(::previewButton(tabs, 1) == nullptr);
	QCOMPARE(previewButtons(tabs).size(), 1);
}

/**
 * On the tab of a Markdown file, the button is between the icon of the file and its name.
 * The icon still follows the state of the file, and a click on it selects the tab.
 */
void TestEditorTabs::previewButtonIcon()
{
	EditorManager mgr;
	EditorTabs tabs;
	QVERIFY(showTabs(tabs));
	EditorPage* pPage = openPage(tabs, mgr, writeMarkdown(QStringLiteral("a.md")));
	QVERIFY(pPage);
	QVERIFY(openPage(tabs, mgr, copySample(QStringLiteral("main.c"))));
	QCOMPARE(iconColour(tabs.tabIcon(1)), clrRW);

	// Only one icon, before the button
	const QPointer<QWidget> pIcon(::fileIcon(tabs, 0));
	QVERIFY(pIcon && pIcon->isVisible());
	QVERIFY(tabs.tabIcon(0).isNull());
	QCOMPARE(pIcon->size(), tabs.iconSize());
	QVERIFY(pIcon->geometry().right() < ::previewButton(tabs, 0)->geometry().left());
	QVERIFY(pIcon->parentWidget()->rect().contains(
		::previewButton(tabs, 0)->geometry()));
	QCOMPARE(iconColour(QIcon(pIcon->grab())), clrRW);

	pPage->getDocument()->insertText({0, 0}, QStringLiteral("x"));
	QCOMPARE(iconColour(QIcon(pIcon->grab())), clrSave);
	QVERIFY(tabs.tabIcon(0).isNull());
	pPage->save();
	QTRY_COMPARE(iconColour(QIcon(pIcon->grab())), clrRW);

	// The icon belongs to the tab
	QCOMPARE(tabs.currentIndex(), 1);
	QTest::mouseClick(tabs.window()->windowHandle(), Qt::LeftButton, Qt::NoModifier,
		pIcon->mapTo(tabs.window(), pIcon->rect().center()));
	QCOMPARE(tabs.currentIndex(), 0);

	// Without the button, the tab bar draws the icon again
	QVERIFY(pPage->getDocument()->saveAs(QUrl::fromLocalFile(
		QFileInfo(pPage->getFilePath()).path() + QStringLiteral("/a.txt"))));
	QTRY_VERIFY(::previewButton(tabs, 0) == nullptr);
	QCOMPARE(iconColour(tabs.tabIcon(0)), clrRW);
	QTRY_VERIFY(pIcon == nullptr);
}

/**
 * If the style has the close buttons at the left side, the button for the preview is at
 * the right side, and the tab bar draws the icon of the file.
 */
void TestEditorTabs::previewButtonRight()
{
	LeftCloseStyle style;
	EditorManager mgr;
	EditorTabs tabs;
	tabs.tabBar()->setStyle(&style);
	QVERIFY(showTabs(tabs));
	QVERIFY(openPage(tabs, mgr, writeMarkdown(QStringLiteral("a.md"))));

	QVERIFY(::previewButton(tabs, 0) != nullptr);
	QVERIFY(::fileIcon(tabs, 0) == nullptr);
	QCOMPARE(iconColour(tabs.tabIcon(0)), clrRW);
}

void TestEditorTabs::dropUrls()
{
	EditorTabs tabs;
	QVERIFY(showTabs(tabs));
	QSignalSpy spy(&tabs, &EditorTabs::filesDropped);

	QMimeData urls;
	urls.setUrls({ QUrl::fromLocalFile(m_tmp.path() + QStringLiteral("/a.c")) });
	// The type of the position that QDragEnterEvent takes
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
	const QPointF ptEnter(10, 10);
#else
	const QPoint ptEnter(10, 10);
#endif
	QDragEnterEvent enter(ptEnter, Qt::CopyAction, &urls, Qt::LeftButton,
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
	QDragEnterEvent enterText(ptEnter, Qt::CopyAction, &text,
		Qt::LeftButton, Qt::NoModifier);
	enterText.setAccepted(true);
	QApplication::sendEvent(&tabs, &enterText);
	QVERIFY(!enterText.isAccepted());
}

/**
 * An image is shown in one tab, and read again when it is shown again. A file
 * that is no readable picture opens no tab.
 */
void TestEditorTabs::imageTab()
{
	EditorTabs tabs;
	QVERIFY(showTabs(tabs));
	QSignalSpy spy(&tabs, &EditorTabs::imageShown);

	const QString sPath = saveImage(QStringLiteral("logo.png"));
	QVERIFY(tabs.showImage(sPath));
	QCOMPARE(tabs.count(), 1);
	QCOMPARE(tabs.tabText(0), QStringLiteral("logo.png"));
	QCOMPARE(tabs.tabToolTip(0), sPath);
	QVERIFY(tabs.getCurrentPage() == nullptr);
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toString(), sPath);
	auto* pPage = qobject_cast<ImagePage*>(tabs.currentWidget());
	QVERIFY(pPage);
	QCOMPARE(pPage->getFilePath(), sPath);
	QCOMPARE(pPage->imageRect().size(), QSize(40, 30));

	// The same file again, with another picture
	QCOMPARE(saveImage(QStringLiteral("logo.png"), {50, 20}), sPath);
	QVERIFY(tabs.showImage(sPath));
	QCOMPARE(tabs.count(), 1);
	QCOMPARE(pPage->imageRect().size(), QSize(50, 20));

	// A second image: the signal reports the change between images
	QVERIFY(addImage(tabs, QStringLiteral("second.png")));
	QCOMPARE(tabs.count(), 2);
	QCOMPARE(spy.count(), 2);
	QVERIFY(tabs.showImage(sPath));
	QCOMPARE(tabs.currentWidget(), pPage);
	QCOMPARE(spy.count(), 3);
	QCOMPARE(spy.at(2).at(0).toString(), sPath);

	// Files that cannot be shown
	const QString sCut = saveImage(QStringLiteral("cut.png"));
	QVERIFY(QFile::resize(sCut, QFileInfo(sCut).size() / 2));
	const QString sEmpty = m_tmp.filePath(QStringLiteral("empty.png"));
	QFile fileEmpty(sEmpty);
	QVERIFY(fileEmpty.open(QIODevice::WriteOnly));
	fileEmpty.close();
	for (const QString& sBad : {sCut, sEmpty,
		m_tmp.filePath(QStringLiteral("missing.png"))}) {
		QVERIFY2(!tabs.showImage(sBad), qPrintable(sBad));
		QCOMPARE(tabs.count(), 2);
		QCOMPARE(tabs.currentWidget(), pPage);
	}

	// An open image that is damaged later keeps its picture
	QVERIFY(QFile::resize(sPath, QFileInfo(sPath).size() / 2));
	QVERIFY(!tabs.showImage(sPath));
	QCOMPARE(tabs.count(), 2);
	QCOMPARE(pPage->imageRect().size(), QSize(50, 20));
	QCOMPARE(spy.count(), 3);
}

/**
 * A large image is made smaller to fit, and a small one keeps its size.
 */
void TestEditorTabs::imageTabScaled()
{
	ImagePage page;
	page.resize(400, 400);
	QVERIFY(page.imageRect().isEmpty());

	QVERIFY(page.load(saveImage(QStringLiteral("large.png"), {2000, 1000})));
	QCOMPARE(page.imageRect(), QRect(0, 100, 400, 200));
	QVERIFY(page.load(saveImage(QStringLiteral("small.png"), {20, 10})));
	QCOMPARE(page.imageRect(), QRect(190, 195, 20, 10));

	// The picture is painted there, and only there
	page.setStyleSheet(QStringLiteral("background: white"));
	QImage red(20, 10, QImage::Format_RGB32);
	red.fill(Qt::red);
	const QString sRed = m_tmp.filePath(QStringLiteral("red.png"));
	QVERIFY(red.save(sRed));
	QVERIFY(page.load(sRed));
	const QImage image = page.grab().toImage().scaled(400, 400);
	QCOMPARE(image.pixelColor(200, 200), QColor(Qt::red));
	QVERIFY(image.pixelColor(180, 200) != QColor(Qt::red));
}

/**
 * Functions for editors leave images alone.
 */
void TestEditorTabs::imageBesideEditors()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));
	QSignalSpy spy(&tabs, &EditorTabs::editorChanged);

	EditorPage* pMain = openPage(tabs, mgr, copySample(QStringLiteral("main.c")));
	QVERIFY(pMain);
	spy.clear();
	QWidget* pImage = addImage(tabs, QStringLiteral("beside.png"));
	QVERIFY(pImage);
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).value<EditorPage*>(), pMain);
	QVERIFY(spy.at(0).at(1).value<EditorPage*>() == nullptr);
	EditorPage* pShapes = openPage(tabs, mgr,
		copySample(QStringLiteral("shapes.c")));
	QVERIFY(pShapes);
	QCOMPARE(spy.count(), 2);
	QVERIFY(spy.at(1).at(0).value<EditorPage*>() == nullptr);
	QCOMPARE(spy.at(1).at(1).value<EditorPage*>(), pShapes);
	QCOMPARE(tabs.count(), 3);

	FileLocationList fll;
	tabs.getOpenFiles(fll);
	QCOMPARE(fll.count(), 2);
	qDeleteAll(fll);
	QVERIFY(tabs.findEditorPage(
		m_tmp.filePath(QStringLiteral("beside.png"))) == nullptr);

	FileLocationList fllMarks;
	fllMarks.append(new FileLocation(pMain->getFilePath(), 18, 0));
	tabs.setBookmarks(fllMarks);
	qDeleteAll(fllMarks);

	// With the image as the current page, too
	for (QWidget* pPage : {static_cast<QWidget*>(pShapes), pImage}) {
		tabs.setCurrentWidget(pPage);
		tabs.slotSaveAll();
		tabs.applyPrefs();
		tabs.slotToggleTagList();
		tabs.slotToggleTagList();
		QueryView view;
		tabs.showBookmarks(&view);
		QCOMPARE(view.topLevelItemCount(), 1);
	}
	QCOMPARE(tabs.currentWidget(), pImage);
	QTRY_VERIFY(pImage->hasFocus());
}

/**
 * Image tabs can be closed in all ways. They have no document to delete.
 */
void TestEditorTabs::imageTabCloses()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));
	QSignalSpy spyRemoved(&tabs, &EditorTabs::editorRemoved);
	QSignalSpy spyShown(&tabs, &EditorTabs::imageShown);

	QList<QPointer<QWidget>> listImages;
	for (const char* szName : {"a.png", "b.png", "c.png", "d.png"}) {
		listImages << addImage(tabs, QLatin1String(szName));
		QVERIFY(listImages.last());
	}

	emit tabs.tabCloseRequested(0);
	QCOMPARE(tabs.count(), 3);
	QTRY_VERIFY(listImages.at(0).isNull());

	// The next image is reported
	spyShown.clear();
	tabs.removeCurrentPage();
	QCOMPARE(tabs.count(), 2);
	QTRY_VERIFY(listImages.at(3).isNull());
	QCOMPARE(spyShown.count(), 1);
	QCOMPARE(spyShown.at(0).at(0).toString(),
		m_tmp.filePath(QStringLiteral("c.png")));
	QCOMPARE(spyRemoved.count(), 0);

	QVERIFY(openPage(tabs, mgr, copySample(QStringLiteral("main.c"))));
	QVERIFY(addImage(tabs, QStringLiteral("e.png")));
	QVERIFY(tabs.removeAllPages());
	QCOMPARE(tabs.count(), 0);
	QCOMPARE(spyRemoved.count(), 1);
	QTRY_VERIFY(listImages.at(1).isNull());
	QTRY_VERIFY(listImages.at(2).isNull());
}

/**
 * The menu of an image tab has no commands that save, and the others work.
 */
void TestEditorTabs::imageTabMenu()
{
	EditorManager mgr;
	EditorTabs tabs;
	connectDeleter(tabs, mgr);
	QVERIFY(showTabs(tabs));
	EditorPage* pMain = openPage(tabs, mgr, copySample(QStringLiteral("main.c")));
	QVERIFY(pMain);
	QVERIFY(waitForTags(*pMain));
	QWidget* pImage = addImage(tabs, QStringLiteral("menu.png"));
	QVERIFY(pImage);

	QCOMPARE(enabledTabs(tabs, "tab_save"), QStringLiteral("00"));
	QCOMPARE(enabledTabs(tabs, "tab_save_as"), QStringLiteral("10"));
	QCOMPARE(enabledTabs(tabs, "tab_copy_path"), QStringLiteral("11"));
	QGuiApplication::clipboard()->clear();
	QVERIFY(chooseTabAction(tabs, 1, "tab_copy_path"));
	QCOMPARE(QGuiApplication::clipboard()->text(),
		m_tmp.filePath(QStringLiteral("menu.png")));

	// The moved image keeps the focus
	QVERIFY(chooseTabAction(tabs, 1, "tab_move_left"));
	QCOMPARE(tabs.indexOf(pImage), 0);
	QTRY_VERIFY(pImage->hasFocus());

	// Close Others on an editor
	QVERIFY(chooseTabAction(tabs, 1, "tab_close_others"));
	QCOMPARE(tabs.count(), 1);
	QCOMPARE(tabs.currentWidget(), pMain);

	// Close Others on an image asks about the editors
	pImage = addImage(tabs, QStringLiteral("menu.png"));
	QVERIFY(pImage);
	QVERIFY(addImage(tabs, QStringLiteral("other.png")));
	pMain->getDocument()->insertText(KTextEditor::Cursor(0, 0),
		QStringLiteral("x"));
	closeNextMessageBox(QMessageBox::Cancel);
	QVERIFY(chooseTabAction(tabs, 1, "tab_close_others"));
	QVERIFY(!m_sBoxText.isEmpty());
	QCOMPARE(tabs.count(), 3);
	closeNextMessageBox(QMessageBox::No);
	QVERIFY(chooseTabAction(tabs, 1, "tab_close_others"));
	QVERIFY(!m_sBoxText.isEmpty());
	QCOMPARE(tabs.count(), 1);
	QCOMPARE(tabs.currentWidget(), pImage);
}

QTEST_MAIN(TestEditorTabs)
#include "tst_editortabs.moc"
