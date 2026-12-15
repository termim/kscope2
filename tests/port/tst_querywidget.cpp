/*
 * tst_querywidget: Qt Test for QueryWidget after the Qt 6 port: the QTabWidget
 * tab API (insertion order, icons, captions and tool tips), the settings passed
 * in through static setters (tab icons, brief captions), closing pages with and
 * without the locked-page prompt, and the page menu shown without a page.
 *
 * Queries run /bin/true instead of cscope, so pages get their captions without
 * any output.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/port/item-views.md and docs/port/main-window.md.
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

#include "cscopefrontend.h"
#include "querypagebase.h"
#include "querywidget.h"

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
	KLocalizedString::setApplicationDomain("kscope");
	CscopeFrontend::setProgramPath(QStringLiteral("/bin/true"));
	CscopeFrontend::init(QDir::tempPath(), 0);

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
 * caption (BL-051).
 */
void TestQueryWidget::briefCaptions()
{
	for (bool bBrief : {true, false}) {
		QueryWidget widget;

		QueryWidget::setBriefCaptions(bBrief);
		widget.initQuery(CscopeFrontend::Reference, QStringLiteral("foo"), false);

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
 * tabs change when the preferences are applied (BL-051).
 */
void TestQueryWidget::allCaptions()
{
	const struct { uint nType; const char* szFull; const char* szBrief; }
		captions[] = {
		{CscopeFrontend::Reference, "References to foo", "REF foo"},
		{CscopeFrontend::Definition, "Definition of foo", "DEF foo"},
		{CscopeFrontend::Called, "Functions called by foo", "<-- foo"},
		{CscopeFrontend::Calling, "Functions calling foo", "-->foo"},
		{CscopeFrontend::Text, "Search for foo", "TXT foo"},
		{CscopeFrontend::Pattern, "EGrep Search for foo", "GRP foo"},
		{CscopeFrontend::FileName, "Files named foo", "FIL foo"},
		{CscopeFrontend::Including, "Files #including foo", "INC foo"}};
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
 * Query and history pages saved by KScope 1.6.2
 * (docs/baseline/reference-build.md) come back locked and sorted by function,
 * as in 1.6.2, and are saved again under the same names without any loss.
 */
void TestQueryWidget::pagesOf162()
{
	const QString sSaved = QStringLiteral(KSCOPE_SOURCE_DIR
		"/tests/baseline/fixtures-2008/saved/");
	const QStringList slFiles = {"References_to_log_msg1",
		"Definition_of_log_msg1", "History_1"};
	const QStringList slCaptions = {"References to log_msg",
		"Definition of log_msg", "History 1"};
	const int nRecords[] = {8, 1, 1};
	QTemporaryDir dir;
	QueryWidget widget;
	QStringList slStored;

	// Loading deletes the files
	QVERIFY(dir.isValid());
	for (const QString& sFile : slFiles)
		QVERIFY(QFile::copy(sSaved + sFile, dir.filePath(sFile)));

	widget.loadPages(dir.path(), slFiles);
	QCOMPARE(widget.m_pQueryTabs->count(), 3);
	for (int i = 0; i < 3; i++) {
		auto* pPage = qobject_cast<QueryPageBase*>(
			widget.m_pQueryTabs->widget(i));
		QVERIFY(pPage != nullptr);
		QCOMPARE(pPage->getCaption(), slCaptions.at(i));
		QVERIFY(pPage->isLocked());
		QCOMPARE(pPage->findChild<QTreeWidget*>()->topLevelItemCount(),
			nRecords[i]);
		QVERIFY(!QFile::exists(dir.filePath(slFiles.at(i))));
	}

	QStringList slRecords;
	auto* pView = widget.m_pQueryTabs->widget(0)->findChild<QTreeWidget*>();
	for (int i = 0; i < pView->topLevelItemCount(); i++) {
		slRecords << pView->topLevelItem(i)->text(0) + ':' +
			pView->topLevelItem(i)->text(2);
	}
	QCOMPARE(slRecords, (QStringList{"<global>:5", "log_msg:7",
		"process_items:11", "process_items:14", "process_items:15",
		"run_app:28", "run_app:29", "run_app:30"}));

	auto sortedLines = [](QFile& file) {
		QList<QByteArray> list = file.readAll().split('\n');
		std::sort(list.begin(), list.end());
		return list;
	};
	widget.savePages(dir.path(), slStored);
	QCOMPARE(slStored, slFiles);
	for (const QString& sFile : slFiles) {
		QFile fileSaved(sSaved + sFile);
		QFile fileStored(dir.filePath(sFile));
		QVERIFY(fileSaved.open(QIODevice::ReadOnly));
		QVERIFY(fileStored.open(QIODevice::ReadOnly));
		QCOMPARE(sortedLines(fileStored), sortedLines(fileSaved));
	}
}

QTEST_MAIN(TestQueryWidget)

#include "tst_querywidget.moc"
