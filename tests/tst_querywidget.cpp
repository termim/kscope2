/*
 * tst_querywidget: Qt Test for QueryWidget: the QTabWidget
 * tab API (insertion order, icons, captions and tool tips), the settings passed
 * in through static setters (tab icons, brief captions), closing pages with and
 * without the locked-page prompt, and the page menu shown without a page.
 *
 * Queries run /bin/true instead of cscope, so pages get their captions without
 * any output.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/item-views.md and docs/main-window.md.
 */

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QRegularExpression>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QtTest>
#include <KLocalizedString>
#include <memory>

#include "frontends/classquery.h"
#include "frontends/cscopetool.h"
#include "query/querypagebase.h"
#include "query/queryview.h"
#include "query/querywidget.h"

namespace {

/** Size used to compare tab icons. */
const QSize s_sizeIcon(16, 16);

/**
 * Creates a plain-coloured icon.
 * @param	color	The fill colour
 * @return	The icon
 */
QIcon colourIcon(const QColor& color)
{
	QPixmap pix(s_sizeIcon);
	pix.fill(color);
	return QIcon(pix);
}

/**
 * Compares two icons by the image of their 16x16 pixmaps.
 * @param	icon1	The first icon
 * @param	icon2	The second icon
 * @return	true if both icons render the same image
 */
bool sameIcon(const QIcon& icon1, const QIcon& icon2)
{
	return icon1.pixmap(s_sizeIcon).toImage() ==
		icon2.pixmap(s_sizeIcon).toImage();
}

/**
 * Clicks a button of the active modal message box once it appears.
 * The polling timer is a child of pContext, so it cannot outlive the test
 * function that owns pShown; it also gives up after about three seconds, so a
 * box that never appears cannot leave it running into later tests.
 * @param	pContext	An object living as long as the calling test function
 * @param	button		The standard button to click
 * @param	pShown		Set to true when a message box was found
 */
void answerMessageBox(QObject* pContext, QMessageBox::StandardButton button,
	bool* pShown)
{
	const int MAX_TRIES = 300;
	QTimer* pTimer = new QTimer(pContext);
	auto pTries = std::make_shared<int>(0);

	pTimer->setInterval(10);
	QObject::connect(pTimer, &QTimer::timeout, pTimer,
		[pTimer, pTries, button, pShown]() {
		auto* pBox = qobject_cast<QMessageBox*>(
			QApplication::activeModalWidget());
		if (pBox == nullptr) {
			if (++*pTries < MAX_TRIES)
				return;

			qWarning("answerMessageBox: no message box appeared");
		}
		else {
			*pShown = true;
			pBox->button(button)->click();
		}

		pTimer->stop();
		pTimer->deleteLater();
	});
	pTimer->start();
}

/** Two records of a query page, in display order. */
const QList<QStringList> s_listRecords = {
	{"<global>", "/src/a b.c", "1", QStringLiteral("\tint n = f(\"\u00e9\");")},
	{"main", "/src/main.c", "12", ""}};

/**
 * Adds a locked query page with the records of s_listRecords.
 * @param	widget	The query window
 * @param	sText	The text of the query
 */
void addLockedPage(QueryWidget& widget, const QString& sText)
{
	widget.initQuery(CscopeTool::Text, sText, true);
	auto* pView = widget.m_pQueryTabs->currentWidget()->findChild<QueryView*>();
	for (const QStringList& slRecord : s_listRecords) {
		pView->addRecord(slRecord.at(0), slRecord.at(1), slRecord.at(2),
			slRecord.at(3));
	}
	widget.slotLockCurrent(true);
}

/**
 * @param	widget	The query window
 * @param	nIndex	The index of a page
 * @return	The records of the page
 */
QList<QStringList> recordsOf(const QueryWidget& widget, int nIndex)
{
	QList<QStringList> list;
	auto* pView = widget.m_pQueryTabs->widget(nIndex)->findChild<QueryView*>();

	for (int i = 0; i < pView->topLevelItemCount(); i++) {
		const QTreeWidgetItem* pItem = pView->topLevelItem(i);
		list << QStringList{pItem->text(0), pItem->text(1), pItem->text(2),
			pItem->text(3)};
	}

	return list;
}

/**
 * @param	widget	The query window
 * @return	The full captions of all pages
 */
QStringList captionsOf(const QueryWidget& widget)
{
	QStringList sl;

	for (int i = 0; i < widget.m_pQueryTabs->count(); i++)
		sl << widget.m_pQueryTabs->tabToolTip(i);

	return sl;
}

/**
 * Writes a file.
 * @param	sPath	The path of the file
 * @param	ba		The contents
 * @return	true if successful, false otherwise
 */
bool writeFile(const QString& sPath, const QByteArray& ba)
{
	QFile file(sPath);

	return file.open(QIODevice::WriteOnly) && file.write(ba) == ba.size();
}

/** A saved page without records. */
const QByteArray s_baPage("{\"format\":\"kscope-query\",\"version\":1,"
	"\"type\":4,\"text\":\"victim\"}");

} // namespace

/**
 * Tests the query widget.
 */
class TestQueryWidget : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void addPages();
	void historyAfterQueries();
	void briefCaptions();
	void allCaptions();
	void lockIcon();
	void closeUnlocked();
	void closeLockedPrompts();
	void closeAllResets();
	void menuWithoutPage();
	void pagesOf162();
	void saveAnyText_data();
	void saveAnyText();
	void pagesAfterCrash();
	void outdatedFilesRemoved();
	void nameListedTwice();
	void foreignFilesKept();
	void failedSaveKeepsFile();

private:
	/** Icon passed for unlocked pages. */
	QIcon m_iconUnlocked;

	/** Icon passed for locked pages. */
	QIcon m_iconLocked;
};

/**
 * Sets the tab icons and a harmless cscope replacement.
 */
void TestQueryWidget::initTestCase()
{
	// KScope sets the availability from the checks of the tools; this test runs
	// them without a KScope
	BaseTool::setAvailable(BaseTool::Cscope, true);
	BaseTool::setAvailable(BaseTool::Ctags, true);
	BaseTool::setAvailable(BaseTool::Dot, true);

	KLocalizedString::setApplicationDomain("kscope2");
	CscopeTool::setProgramPath(QStringLiteral("/bin/true"));
	CscopeTool::init(QDir::tempPath(), 0);

	m_iconUnlocked = colourIcon(Qt::green);
	m_iconLocked = colourIcon(Qt::red);
	QueryWidget::setTabIcons(m_iconUnlocked, m_iconLocked);
	QueryWidget::setBriefCaptions(false);
}

/**
 * New query pages become current and carry the unlocked icon.
 */
void TestQueryWidget::addPages()
{
	QueryWidget widget;

	widget.addQueryPage();
	widget.addQueryPage();

	QCOMPARE(widget.m_pQueryTabs->count(), 2);
	QCOMPARE(widget.m_pQueryTabs->currentIndex(), 1);
	QVERIFY(sameIcon(widget.m_pQueryTabs->tabIcon(1), m_iconUnlocked));
}

/**
 * Query pages are inserted before the history page.
 */
void TestQueryWidget::historyAfterQueries()
{
	QueryWidget widget;

	widget.addQueryPage();
	widget.addHistoryRecord(QStringLiteral("/src/main.c"), 12,
		QStringLiteral("int main()"));
	QCOMPARE(widget.m_pQueryTabs->count(), 2);

	widget.addQueryPage();
	QCOMPARE(widget.m_pQueryTabs->count(), 3);
	QCOMPARE(widget.m_pQueryTabs->currentIndex(), 1);
	QVERIFY(widget.m_pQueryTabs->widget(2)->inherits("HistoryPage"));
}

/**
 * Tabs show brief or full captions as set; the tool tip is always the full
 * caption.
 */
void TestQueryWidget::briefCaptions()
{
	for (bool bBrief : {true, false}) {
		QueryWidget widget;

		QueryWidget::setBriefCaptions(bBrief);
		widget.initQuery(CscopeTool::Reference, QStringLiteral("foo"), false);

		auto* pPage = qobject_cast<QueryPageBase*>(
			widget.m_pQueryTabs->widget(0));
		QVERIFY(pPage != nullptr);
		QCOMPARE(widget.m_pQueryTabs->tabText(0), pPage->getCaption(bBrief));
		QCOMPARE(widget.m_pQueryTabs->tabToolTip(0), pPage->getCaption(false));
	}

	QVERIFY(QueryWidget(nullptr).m_pQueryTabs->count() == 0);
	QueryWidget::setBriefCaptions(false);
}

/**
 * The full and brief captions of every query type and of history pages; the
 * tabs change when the preferences are applied.
 */
void TestQueryWidget::allCaptions()
{
	const struct { uint nType; const char* szFull; const char* szBrief; }
		captions[] = {
		{CscopeTool::Reference, "References to foo", "REF foo"},
		{CscopeTool::Definition, "Definition of foo", "DEF foo"},
		{CscopeTool::Called, "Functions called by foo", "<-- foo"},
		{CscopeTool::Calling, "Functions calling foo", "-->foo"},
		{CscopeTool::Text, "Search for foo", "TXT foo"},
		{CscopeTool::Pattern, "EGrep Search for foo", "GRP foo"},
		{CscopeTool::FileName, "Files named foo", "FIL foo"},
		{CscopeTool::Including, "Files #including foo", "INC foo"},
		{ClassQuery::Members, "Members of foo", "MEM foo"},
		{ClassQuery::Owner, "Class of foo", "CLS foo"},
		{ClassQuery::Parents, "Parents of foo", "PAR foo"},
		{ClassQuery::Children, "Children of foo", "CHD foo"}};
	QueryWidget widget;
	QTabWidget* pTabs = widget.m_pQueryTabs;
	QStringList slFull, slBrief;

	QueryWidget::setBriefCaptions(false);
	for (const auto& caption : captions) {
		widget.initQuery(caption.nType, QStringLiteral("foo"), true);
		widget.slotLockCurrent(true);
		slFull << QLatin1String(caption.szFull);
		slBrief << QLatin1String(caption.szBrief);
	}
	widget.addQueryPage();
	widget.addHistoryRecord(QStringLiteral("/src/main.c"), 12,
		QStringLiteral("int main()"));

	const auto texts = [pTabs](bool bTip) {
		QStringList slTexts;
		for (int i = 0; i < pTabs->count(); i++)
			slTexts << (bTip ? pTabs->tabToolTip(i) : pTabs->tabText(i));
		return slTexts;
	};
	const QString sHistory = pTabs->tabText(pTabs->count() - 1);
	const QRegularExpressionMatch match = QRegularExpression(
		QStringLiteral("^History (\\d+)$")).match(sHistory);
	QVERIFY2(match.hasMatch(), qPrintable(sHistory));
	slFull << QStringLiteral("Query") << sHistory;
	slBrief << QStringLiteral("Query")
		<< QStringLiteral("HIS ") + match.captured(1);
	QCOMPARE(texts(false), slFull);

	QueryWidget::setBriefCaptions(true);
	widget.applyPrefs();
	QCOMPARE(texts(false), slBrief);
	QCOMPARE(texts(true), slFull);
	QueryWidget::setBriefCaptions(false);
}

/**
 * Locking a page changes its icon and the lock action; unlocking reverts both.
 */
void TestQueryWidget::lockIcon()
{
	QueryWidget widget;
	QMenu menu;
	QAction* pLock = menu.addAction(QStringLiteral("Lock"));

	pLock->setCheckable(true);
	widget.setPageMenu(&menu, pLock);
	widget.addQueryPage();
	widget.addQueryPage();

	widget.slotLockCurrent(true);
	QVERIFY(sameIcon(widget.m_pQueryTabs->tabIcon(1), m_iconLocked));
	widget.m_pQueryTabs->setCurrentIndex(0);
	QVERIFY(!pLock->isChecked());
	widget.m_pQueryTabs->setCurrentIndex(1);
	QVERIFY(pLock->isChecked());

	widget.slotLockCurrent(false);
	QVERIFY(sameIcon(widget.m_pQueryTabs->tabIcon(1), m_iconUnlocked));
	widget.m_pQueryTabs->setCurrentIndex(0);
	widget.m_pQueryTabs->setCurrentIndex(1);
	QVERIFY(!pLock->isChecked());
}

/**
 * The close button removes an unlocked page without a prompt.
 */
void TestQueryWidget::closeUnlocked()
{
	QueryWidget widget;

	widget.addQueryPage();
	QCOMPARE(widget.m_pQueryTabs->count(), 1);

	emit widget.m_pQueryTabs->tabCloseRequested(0);
	QCOMPARE(widget.m_pQueryTabs->count(), 0);
}

/**
 * Closing a locked page asks first: No keeps the page, Yes removes it.
 */
void TestQueryWidget::closeLockedPrompts()
{
	bool bShown = false;
	QueryWidget widget;

	widget.addQueryPage();
	widget.slotLockCurrent(true);

	answerMessageBox(&widget, QMessageBox::No, &bShown);
	emit widget.m_pQueryTabs->tabCloseRequested(0);
	QVERIFY(bShown);
	QCOMPARE(widget.m_pQueryTabs->count(), 1);

	bShown = false;
	answerMessageBox(&widget, QMessageBox::Yes, &bShown);
	widget.slotCloseCurrent();
	QVERIFY(bShown);
	QCOMPARE(widget.m_pQueryTabs->count(), 0);
}

/**
 * After closing all pages, a new query page is the first tab again.
 */
void TestQueryWidget::closeAllResets()
{
	QueryWidget widget;

	widget.addQueryPage();
	widget.addQueryPage();
	widget.addHistoryRecord(QStringLiteral("/src/main.c"), 3,
		QStringLiteral("x"));
	widget.slotCloseAll();
	QCOMPARE(widget.m_pQueryTabs->count(), 0);

	widget.addQueryPage();
	QCOMPARE(widget.m_pQueryTabs->count(), 1);
	QCOMPARE(widget.m_pQueryTabs->currentIndex(), 0);
	QVERIFY(widget.m_pQueryTabs->widget(0)->inherits("QueryPage"));
}

/**
 * Without a page under the mouse, only "New" is enabled while the menu is
 * open; the other actions get their states back afterwards.
 */
void TestQueryWidget::menuWithoutPage()
{
	QueryWidget widget;
	QMenu menu;
	QAction* pNew = menu.addAction(QStringLiteral("New"));
	QAction* pClose = menu.addAction(QStringLiteral("Close"));
	QAction* pLock = menu.addAction(QStringLiteral("Lock"));
	bool bChecked = false;

	pNew->setObjectName(QStringLiteral("query_new"));
	pClose->setObjectName(QStringLiteral("query_close"));
	pLock->setCheckable(true);
	widget.setPageMenu(&menu, pLock);
	widget.resize(400, 300);
	widget.show();
	QVERIFY(QTest::qWaitForWindowExposed(&widget));

	// Check the actions while the menu is open, then close it
	QTimer::singleShot(50, &widget, [&]() {
		QVERIFY(pNew->isEnabled());
		QVERIFY(!pClose->isEnabled());
		QVERIFY(!pLock->isEnabled());
		bChecked = true;
		menu.close();
	});

	// No pages: a right click on the empty tab bar
	QTabBar* pBar = widget.m_pQueryTabs->tabBar();
	emit pBar->customContextMenuRequested(QPoint(1, 1));

	QVERIFY(bChecked);
	QVERIFY(pNew->isEnabled());
	QVERIFY(pClose->isEnabled());
	QVERIFY(pLock->isEnabled());
}

/**
 * Query and history pages saved by KScope 1.6.2 (tests/fixtures/saved-1.6) are
 * reported as unreadable. They stay on disk, also when a page with the same
 * caption is saved.
 */
void TestQueryWidget::pagesOf162()
{
	const QString sSaved = QStringLiteral(KSCOPE_SOURCE_DIR
		"/tests/fixtures/saved-1.6/");
	const QStringList slFiles = {"References_to_log_msg1",
		"Definition_of_log_msg1", "History_1"};
	QTemporaryDir dir;
	QueryWidget widget;
	QStringList slStored;

	QVERIFY(dir.isValid());
	for (const QString& sFile : slFiles) {
		QVERIFY(QFile::copy(sSaved + sFile, dir.filePath(sFile)));
		QTest::ignoreMessage(QtWarningMsg,
			QRegularExpression("not a JSON object.*" + sFile));
	}

	QCOMPARE(widget.loadPages(dir.path(), slFiles), slFiles);
	for (int i = 0; i < widget.m_pQueryTabs->count(); i++) {
		auto* pPage = qobject_cast<QueryPageBase*>(
			widget.m_pQueryTabs->widget(i));
		QVERIFY(pPage != nullptr);
		QVERIFY(!pPage->isLocked());
		QCOMPARE(recordsOf(widget, i).size(), 0);
	}

	widget.m_pQueryTabs->setCurrentIndex(0);
	widget.initQuery(CscopeTool::Definition, "log_msg", true);
	widget.slotLockCurrent(true);
	widget.savePages(dir.path(), slStored);
	QCOMPARE(slStored, QStringList{"Definition_of_log_msg2"});
	for (const QString& sFile : slFiles) {
		QFile fileSaved(sSaved + sFile);
		QFile fileKept(dir.filePath(sFile));
		QVERIFY(fileSaved.open(QIODevice::ReadOnly));
		QVERIFY(fileKept.open(QIODevice::ReadOnly));
		QCOMPARE(fileKept.readAll(), fileSaved.readAll());
	}
}

/**
 * Texts of queries that are not usual file names.
 */
void TestQueryWidget::saveAnyText_data()
{
	QTest::addColumn<QString>("sText");

	QTest::newRow("plain") << "log_msg";
	QTest::newRow("slash") << "a/b";
	QTest::newRow("global") << "<global>";
	QTest::newRow("method") << "Foo::bar";
	QTest::newRow("parent directory") << "../x";
	QTest::newRow("300 characters") << QString(300, 'x');
	QTest::newRow("not ASCII") << QStringLiteral("\u00e9");
	QTest::newRow("quotes") << "a \"b\" * c";
}

/**
 * A locked page comes back with its caption and records for any query text.
 */
void TestQueryWidget::saveAnyText()
{
	QFETCH(QString, sText);
	QTemporaryDir dir;
	QStringList slFiles;

	QVERIFY(dir.isValid());
	{
		QueryWidget widget;
		addLockedPage(widget, sText);
		widget.savePages(dir.path(), slFiles);
	}
	QCOMPARE(slFiles.size(), 1);

	QueryWidget widget;
	widget.loadPages(dir.path(), slFiles);
	QCOMPARE(captionsOf(widget), QStringList{"Search for " + sText});
	QCOMPARE(recordsOf(widget, 0), s_listRecords);
	QVERIFY(qobject_cast<QueryPageBase*>(widget.m_pQueryTabs->widget(0))
		->isLocked());
}

/**
 * Pages that were loaded but not saved, as after a crash, can be loaded again.
 */
void TestQueryWidget::pagesAfterCrash()
{
	QTemporaryDir dir;
	QStringList slFiles;

	QVERIFY(dir.isValid());
	{
		QueryWidget widget;
		addLockedPage(widget, "one");
		addLockedPage(widget, "two");
		widget.addHistoryRecord("/src/main.c", 12, "init();");
		widget.selectActiveHistory();
		widget.slotLockCurrent(true);
		widget.savePages(dir.path(), slFiles);
	}
	QCOMPARE(slFiles.size(), 3);

	for (int i = 0; i < 2; i++) {
		QueryWidget widget;
		widget.loadPages(dir.path(), slFiles);
		QCOMPARE(widget.m_pQueryTabs->count(), 3);
		QCOMPARE(captionsOf(widget).mid(0, 2),
			(QStringList{"Search for one", "Search for two"}));
		QCOMPARE(recordsOf(widget, 1), s_listRecords);
		QCOMPARE(recordsOf(widget, 2).size(), 1);
	}
}

/**
 * Saving removes the files of pages that are closed, unlocked or used again,
 * and keeps the names of the others.
 */
void TestQueryWidget::outdatedFilesRemoved()
{
	QTemporaryDir dir;
	QStringList slFiles, slNew;

	QVERIFY(dir.isValid());
	{
		QueryWidget widget;
		for (const char* szText : {"closed", "kept", "reused", "unlocked"})
			addLockedPage(widget, QLatin1String(szText));
		widget.savePages(dir.path(), slFiles);
	}
	QCOMPARE(slFiles, (QStringList{"Search_for_closed1", "Search_for_kept1",
		"Search_for_reused1", "Search_for_unlocked1"}));

	QueryWidget widget;
	widget.loadPages(dir.path(), slFiles);
	QCOMPARE(widget.m_pQueryTabs->count(), 4);
	widget.m_pQueryTabs->setCurrentIndex(3);
	widget.slotLockCurrent(false);
	widget.m_pQueryTabs->setCurrentIndex(2);
	widget.slotLockCurrent(false);
	addLockedPage(widget, "kept");
	widget.m_pQueryTabs->setCurrentIndex(0);
	widget.slotLockCurrent(false);
	widget.slotCloseCurrent();
	widget.savePages(dir.path(), slNew);

	// The page of "reused" now shows a second query for "kept"
	QCOMPARE(slNew, (QStringList{"Search_for_kept1", "Search_for_kept2"}));
	QCOMPARE(QDir(dir.path()).entryList(QDir::Files, QDir::Name), slNew);
}

/**
 * A name that is listed twice gives one page.
 */
void TestQueryWidget::nameListedTwice()
{
	QTemporaryDir dir;
	QueryWidget widget;
	QStringList slFiles;

	QVERIFY(dir.isValid());
	QVERIFY(writeFile(dir.filePath("page1"), s_baPage));
	QCOMPARE(widget.loadPages(dir.path(), {"page1", "page1"}), QStringList());
	QCOMPARE(captionsOf(widget), QStringList{"Search for victim"});
	widget.savePages(dir.path(), slFiles);
	QCOMPARE(slFiles, QStringList{"page1"});
}

/**
 * Files outside the project directory and files that are not pages survive
 * loading and saving.
 */
void TestQueryWidget::foreignFilesKept()
{
	QTemporaryDir dir;
	QueryWidget widget;
	QStringList slFiles;

	QVERIFY(dir.isValid());
	QVERIFY(QDir(dir.path()).mkdir("project"));
	const QString sProject = dir.filePath("project");
	QVERIFY(writeFile(dir.filePath("victim"), s_baPage));
	QVERIFY(writeFile(sProject + "/old", "VERSION=2\nDefinition of x\n1\nx\n"));
	QVERIFY(writeFile(sProject + "/cut", s_baPage.left(50)));
	QVERIFY(writeFile(sProject + "/other",
		"{\"format\":\"kscope-history\",\"version\":1}"));

	QTest::ignoreMessage(QtWarningMsg,
		QRegularExpression(QStringLiteral("file name refused")));
	for (int i = 0; i < 2; i++) {
		QTest::ignoreMessage(QtWarningMsg,
			QRegularExpression(QStringLiteral("not a JSON object")));
	}
	QTest::ignoreMessage(QtWarningMsg,
		QRegularExpression(QStringLiteral("wrong format")));
	QTest::ignoreMessage(QtWarningMsg,
		QRegularExpression(QStringLiteral("cannot open")));

	// Only files that exist are reported
	QCOMPARE(widget.loadPages(sProject, {"../victim", "old", "cut", "other",
		"missing"}), (QStringList{"old", "cut", "other"}));
	widget.savePages(sProject, slFiles);
	QCOMPARE(slFiles, QStringList());
	QVERIFY(QFile::exists(dir.filePath("victim")));
	QVERIFY(QFile::exists(sProject + "/old"));
	QVERIFY(QFile::exists(sProject + "/cut"));
	QVERIFY(QFile::exists(sProject + "/other"));
}

/**
 * If a restored page cannot be saved, its file stays in the session as it was.
 */
void TestQueryWidget::failedSaveKeepsFile()
{
	QTemporaryDir dir;
	QueryWidget widget;
	QStringList slFiles;

	QVERIFY(dir.isValid());
	QVERIFY(writeFile(dir.filePath("page1"), s_baPage));
	widget.loadPages(dir.path(), {"page1"});
	addLockedPage(widget, "new");

	const QFile::Permissions perms = QFile::permissions(dir.path());
	QVERIFY(QFile::setPermissions(dir.path(),
		QFile::ReadOwner | QFile::ExeOwner));
	if (QFileInfo(dir.path()).isWritable()) {
		QVERIFY(QFile::setPermissions(dir.path(), perms));
		QSKIP("the user can write everywhere");
	}

	for (int i = 0; i < 2; i++) {
		QTest::ignoreMessage(QtWarningMsg,
			QRegularExpression(QStringLiteral("cannot open")));
	}
	widget.savePages(dir.path(), slFiles);
	QVERIFY(QFile::setPermissions(dir.path(), perms));

	QCOMPARE(slFiles, QStringList{"page1"});
	QFile file(dir.filePath("page1"));
	QVERIFY(file.open(QIODevice::ReadOnly));
	QCOMPARE(file.readAll(), s_baPage);
}

QTEST_MAIN(TestQueryWidget)

#include "tst_querywidget.moc"
