/*
 * tst_queryviews: Qt Test for the query-side item views after the Qt 6 port:
 * QueryView with its driver and results menu actions, query and history pages
 * with their saved-page files, the call-tree widget and the make error list.
 *
 * Query results come from the recorded cscope output in tests/baseline/fixtures.
 * The driver takes an injected front-end whose stdout the test feeds (the
 * tst_frontends technique); widgets that create their own front-end run
 * tests/port/fixtures/fake-cscope.sh instead of cscope.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/port/item-views.md.
 */

#include <cstdio>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QHeaderView>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <KLocalizedString>

#include "cscopefrontend.h"
#include "historypage.h"
#include "historyview.h"
#include "makedlg.h"
#include "querypage.h"
#include "queryview.h"
#include "queryviewdriver.h"
#include "searchresultsdlg.h"
#include "treewidget.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

const QString sSourceDir = QStringLiteral(KSCOPE_SOURCE_DIR);
const QString sTrue = QStringLiteral("/bin/true");
const QString sFakeCscope = sSourceDir +
	QStringLiteral("/tests/port/fixtures/fake-cscope.sh");

// Exposes the protected feeding entry point of the cscope front-end.
struct TCscope : CscopeFrontend { using Frontend::feedStdout; };

QString fixturePath(const QString& sName)
{
	return sSourceDir + QStringLiteral("/tests/baseline/fixtures/cscope/") + sName;
}

QByteArray readFile(const QString& sPath)
{
	QFile file(sPath);
	if (!file.open(QIODevice::ReadOnly))
		qFatal("cannot read %s", qPrintable(sPath));
	return file.readAll();
}

QByteArray readFixture(const QString& sName)
{
	return readFile(fixturePath(sName));
}

// Runs one query through a driver with an injected front-end fed with baData.
void runQuery(QueryView& view, const QByteArray& baData,
	QTreeWidgetItem* pParent = nullptr)
{
	auto* pCs = new TCscope;
	QueryViewDriver drv(&view, nullptr, pCs);

	drv.query(CscopeFrontend::Definition, QStringLiteral("x"), true, pParent);
	pCs->feedStdout(baData);
	QTRY_VERIFY(!drv.isRunning());
}

QStringList columnTexts(const QTreeWidget& view, int nCol)
{
	QStringList sl;

	for (int i = 0; i < view.topLevelItemCount(); i++)
		sl += view.topLevelItem(i)->text(nCol);
	return sl;
}

QStringList rowTexts(const QTreeWidgetItem* pItem)
{
	QStringList sl;

	for (int i = 0; i < pItem->columnCount(); i++)
		sl += pItem->text(i);
	return sl;
}

// Clicks a header section of a shown view.
void clickHeader(QTreeView& view, int nCol)
{
	QHeaderView* pHeader = view.header();
	const QPoint pt(pHeader->sectionViewportPosition(nCol) +
		pHeader->sectionSize(nCol) / 2, pHeader->height() / 2);

	QTest::mouseClick(pHeader->viewport(), Qt::LeftButton, {}, pt);
}

// Answers the filter dialogue opened by QueryView::slotFilter().
void answerFilter(const QString& sText, bool bCaseSensitive)
{
	QTimer::singleShot(0, [sText, bCaseSensitive]() {
		SearchResultsDlg* pDlg = nullptr;
		for (QWidget* pWidget : QApplication::topLevelWidgets()) {
			if ((pDlg = qobject_cast<SearchResultsDlg*>(pWidget)) &&
				pDlg->isVisible())
				break;
			pDlg = nullptr;
		}
		QVERIFY(pDlg);
		pDlg->m_pTextRadio->setChecked(true);
		pDlg->m_pCaseSenCheck->setChecked(bCaseSensitive);
		pDlg->m_pNegateCheck->setChecked(false);
		pDlg->m_pSearchEdit->setText(sText);
		pDlg->m_pOKButton->click();
	});
}

} // namespace

class TestQueryViews : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void queryResultsFromFixture();
	void columnsGrow();
	void querySortNumericLine();
	void queryUnsortedWhileRunning();
	void queryFilterShowAll();
	void queryNoResults();
	void selectNextPrev();
	void copyToClipboard();
	void pageSaveLoad();
	void prefsApplied();
	void historyOrderAndNavigation();
	void historyTruncateAndDuplicate();
	void historyNotSortable();
	void treeLazyExpand();
	void treeSave();
	void makeErrors();
};

void TestQueryViews::initTestCase()
{
	KLocalizedString::setApplicationDomain("kscope");
	CscopeFrontend::setProgramPath(sTrue);
	CscopeFrontend::init(QDir::tempPath(), 0);
}

void TestQueryViews::queryResultsFromFixture()
{
	QueryView view;

	runQuery(view, readFixture(QStringLiteral("query-L0-log_msg.out")));

	QCOMPARE(view.columnCount(), 4);
	QCOMPARE(rowTexts(view.headerItem()), (QStringList { "Function", "File",
		"Line", "Text" }));
	QCOMPARE(view.topLevelItemCount(), 8);
	QCOMPARE(rowTexts(view.topLevelItem(0)), (QStringList { "<global>",
		"$SAMPLE/include/util.h", "5",
		"void log_msg(const char *msg, int value);" }));
	QCOMPARE(view.topLevelItem(7)->text(1), QStringLiteral("$SAMPLE/src/util/log.c"));
}

// Columns start as wide as their titles and only grow; a hidden one stays so.
void TestQueryViews::columnsGrow()
{
	QueryView view;
	view.setColumnHidden(0, true);
	view.resize(300, 200);
	view.show();
	QVERIFY(QTest::qWaitForWindowExposed(&view));
	QVERIFY(view.columnWidth(1) < 100);
	QTRY_VERIFY(view.columnWidth(1) >= view.header()->sectionSizeHint(1));

	const QString sLong = QStringLiteral("/a/rather/long/path/").repeated(5);
	QTreeWidgetItem* pItem = view.addRecord("f", sLong, "7", "text", nullptr);
	const int nText = view.fontMetrics().horizontalAdvance(sLong);
	QTRY_VERIFY(view.columnWidth(1) >= nText);
	const int nWidth = view.columnWidth(1);
	QTRY_VERIFY(view.horizontalScrollBar()->maximum() > 0);

	delete pItem;
	pItem = view.addRecord("f", "short", "7", "text", nullptr);
	pItem->setText(3, sLong);
	QTRY_VERIFY(view.columnWidth(3) >= nText);
	QCOMPARE(view.columnWidth(1), nWidth);
	QVERIFY(view.isColumnHidden(0));
}

void TestQueryViews::querySortNumericLine()
{
	QueryView view;

	runQuery(view, readFixture(QStringLiteral("query-L0-log_msg.out")));
	const QStringList slOrigFunc = columnTexts(view, 0);
	const QStringList slOrigLine = columnTexts(view, 2);

	// Line numbers sort numerically (a text sort puts "11" before "5")
	view.sortByColumn(2, Qt::AscendingOrder);
	QCOMPARE(columnTexts(view, 2), (QStringList { "5", "7", "11", "14", "15",
		"28", "29", "30" }));

	// Text columns sort locale-aware; equal keys keep the insertion order
	QList<int> order;
	for (int i = 0; i < slOrigFunc.size(); i++)
		order += i;
	std::stable_sort(order.begin(), order.end(), [&slOrigFunc](int a, int b) {
		return QString::localeAwareCompare(slOrigFunc.at(a), slOrigFunc.at(b)) < 0;
	});
	QStringList slFunc, slLine;
	for (int i : order) {
		slFunc += slOrigFunc.at(i);
		slLine += slOrigLine.at(i);
	}
	view.sortByColumn(0, Qt::AscendingOrder);
	QCOMPARE(columnTexts(view, 0), slFunc);
	QCOMPARE(columnTexts(view, 2), slLine);
}

void TestQueryViews::queryUnsortedWhileRunning()
{
	QueryView view;
	auto* pCs = new TCscope;
	QueryViewDriver drv(&view, nullptr, pCs);

	view.show();
	QVERIFY(QTest::qWaitForWindowExposed(&view));
	QVERIFY(view.isSortingEnabled());

	// Records are listed in cscope order while the query runs
	drv.query(CscopeFrontend::Definition, QStringLiteral("x"), true);
	QVERIFY(!view.isSortingEnabled());
	pCs->feedStdout(readFixture(QStringLiteral("query-L0-log_msg.out")));
	QTRY_VERIFY(!drv.isRunning());
	QVERIFY(!view.isSortingEnabled());
	QCOMPARE(view.topLevelItem(0)->text(1), QStringLiteral("$SAMPLE/include/util.h"));

	// The first header click sorts ascending by that column
	clickHeader(view, 1);
	QVERIFY(view.isSortingEnabled());
	QCOMPARE(view.sortColumn(), 1);
	QCOMPARE(view.header()->sortIndicatorOrder(), Qt::AscendingOrder);
	QStringList slFiles = columnTexts(view, 1);
	QStringList slSorted = slFiles;
	std::stable_sort(slSorted.begin(), slSorted.end(),
		[](const QString& a, const QString& b) {
			return QString::localeAwareCompare(a, b) < 0;
		});
	QCOMPARE(slFiles, slSorted);
}

void TestQueryViews::queryFilterShowAll()
{
	QueryView view;

	runQuery(view, readFixture(QStringLiteral("query-L0-log_msg.out")));

	// Plain text, case-insensitive: rows whose File lacks "main" are hidden
	answerFilter(QStringLiteral("MAIN"), false);
	view.slotFilter(1);
	int nVisible = 0;
	for (int i = 0; i < view.topLevelItemCount(); i++) {
		QTreeWidgetItem* pItem = view.topLevelItem(i);
		QCOMPARE(pItem->isHidden(), !pItem->text(1).contains("main"));
		nVisible += pItem->isHidden() ? 0 : 1;
	}
	QCOMPARE(nVisible, 6);

	// The iterator skips hidden rows
	int nIter = 0;
	for (QueryView::Iterator itr = view.getIterator(); !itr.isEOF(); itr.next()) {
		QVERIFY(itr.getFile().contains("main"));
		nIter++;
	}
	QCOMPARE(nIter, 6);

	view.slotShowAll();
	for (int i = 0; i < view.topLevelItemCount(); i++)
		QVERIFY(!view.topLevelItem(i)->isHidden());
}

void TestQueryViews::queryNoResults()
{
	{
		QueryView view;
		QSignalSpy spyShow(&view, &QueryView::needToShow);
		QSignalSpy spyLine(&view, &QueryView::lineRequested);

		runQuery(view, QByteArray("cscope: 0 lines\n"));
		QCOMPARE(view.topLevelItemCount(), 1);
		QCOMPARE(view.topLevelItem(0)->text(0), QStringLiteral("No results"));
		QCOMPARE(spyShow.count(), 1);

		// The "No results" row opens nothing
		view.slotRecordSelected(view.topLevelItem(0));
		QCOMPARE(spyLine.count(), 0);
	}
	{
		// A single result is opened at once and the list is not shown
		QueryView view;
		QSignalSpy spyShow(&view, &QueryView::needToShow);
		QSignalSpy spyLine(&view, &QueryView::lineRequested);

		runQuery(view, QByteArray("cscope: 1 lines\n"
			"$SAMPLE/src/util/log.c log_msg 7 void log_msg(const char *msg, int value)\n"));
		QCOMPARE(view.topLevelItemCount(), 1);
		QCOMPARE(view.currentItem(), view.topLevelItem(0));
		QCOMPARE(spyLine.count(), 1);
		QCOMPARE(spyLine.at(0).at(0).toString(),
			QStringLiteral("$SAMPLE/src/util/log.c"));
		QCOMPARE(spyLine.at(0).at(1).toUInt(), 7u);
		QCOMPARE(spyShow.count(), 0);
	}
}

void TestQueryViews::selectNextPrev()
{
	QueryView view;

	runQuery(view, readFixture(QStringLiteral("query-L0-log_msg.out")));
	view.setCurrentItem(nullptr);
	QSignalSpy spyLine(&view, &QueryView::lineRequested);

	// No current item: the first record
	view.selectNext();
	QCOMPARE(view.currentItem(), view.topLevelItem(0));
	QVERIFY(view.currentItem()->isSelected());
	QCOMPARE(spyLine.count(), 1);

	// Stops at the last record
	for (int i = 0; i < 10; i++)
		view.selectNext();
	QCOMPARE(view.currentItem(), view.topLevelItem(7));

	// And back to the first one
	for (int i = 0; i < 10; i++)
		view.selectPrev();
	QCOMPARE(view.currentItem(), view.topLevelItem(0));

	// No current item: selectPrev() also starts at the first record
	view.setCurrentItem(nullptr);
	view.selectPrev();
	QCOMPARE(view.currentItem(), view.topLevelItem(0));
}

void TestQueryViews::copyToClipboard()
{
	QueryView view;

	runQuery(view, readFixture(QStringLiteral("query-L0-log_msg.out")));
	QTreeWidgetItem* pItem = view.topLevelItem(1);

	// "Copy <column>" copies the field under the mouse (1.6.2 behaviour)
	for (int nCol = 0; nCol < 4; nCol++) {
		view.slotCopy(pItem, nCol);
		QCOMPARE(QGuiApplication::clipboard()->text(), pItem->text(nCol));
	}
}

void TestQueryViews::pageSaveLoad()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString sProjPath = dir.path();
	QString sFileName;

	CscopeFrontend::setProgramPath(sFakeCscope);
	qputenv("KSCOPE_FAKE_CSCOPE_OUT",
		fixturePath(QStringLiteral("query-L0-log_msg.out")).toLocal8Bit());

	QList<QStringList> rows;
	{
		QueryPage page;
		page.query(CscopeFrontend::Definition, QStringLiteral("log_msg"), true);
		QueryView* pView = page.findChild<QueryView*>();
		QVERIFY(pView);
		QTRY_COMPARE(pView->topLevelItemCount(), 8);
		QTRY_VERIFY(!page.isRunning());
		for (int i = 0; i < 8; i++)
			rows += rowTexts(pView->topLevelItem(i));

		// Hidden rows are saved too
		for (int i = 0; i < 3; i++)
			pView->topLevelItem(i)->setHidden(true);

		page.setLocked(true);
		QVERIFY(page.shouldSave());
		QVERIFY(page.save(sProjPath, sFileName));
	}
	CscopeFrontend::setProgramPath(sTrue);
	QCOMPARE(sFileName, QStringLiteral("Definition_of_log_msg1"));

	// formats.md section 4: version, header, then 4 lines per record
	QStringList slExpected { "VERSION=2", "Definition of log_msg", "1",
		"log_msg" };
	for (const QStringList& slRow : rows)
		slExpected += slRow;
	const QString sSaved = QString::fromUtf8(readFile(sProjPath + "/" + sFileName));
	QCOMPARE(sSaved, slExpected.join('\n') + '\n');

	// Load restores the rows and deletes the file. The new page sorts by
	// Function, as the 1.6.2 QListView did (sort column 0 by default)
	{
		QueryPage page;
		QVERIFY(page.load(sProjPath, sFileName));
		QueryView* pView = page.findChild<QueryView*>();
		QCOMPARE(pView->topLevelItemCount(), 8);
		QList<QStringList> loaded;
		for (int i = 0; i < 8; i++)
			loaded += rowTexts(pView->topLevelItem(i));
		for (int i = 1; i < loaded.size(); i++) {
			QVERIFY(QString::localeAwareCompare(loaded.at(i - 1).at(0),
				loaded.at(i).at(0)) <= 0);
		}
		auto lessRow = [](const QStringList& a, const QStringList& b) {
			return a.join('\n') < b.join('\n');
		};
		std::sort(loaded.begin(), loaded.end(), lessRow);
		std::sort(rows.begin(), rows.end(), lessRow);
		QCOMPARE(loaded, rows);
		QCOMPARE(page.getCaption(), QStringLiteral("Definition of log_msg"));
		QVERIFY(!QFile::exists(sProjPath + "/" + sFileName));
	}

	// A file of another version is rejected and removed
	{
		QFile file(sProjPath + "/old1");
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("VERSION=1\nDefinition of x\n1\nx\n");
		file.close();
		QueryPage page;
		QTest::ignoreMessage(QtWarningMsg,
			QRegularExpression(QStringLiteral("load: version mismatch")));
		QVERIFY(!page.load(sProjPath, QStringLiteral("old1")));
		QVERIFY(!QFile::exists(sProjPath + "/old1"));
	}
}

void TestQueryViews::prefsApplied()
{
	QueryPageBase::setDefaultPrefs({ Qt::yellow, Qt::darkBlue,
		QFont(QStringLiteral("Monospace"), 13) });
	{
		QueryPage page;
		HistoryPage history;
		for (QueryPageBase* pPage : { (QueryPageBase*)&page,
			(QueryPageBase*)&history }) {
			QueryView* pView = pPage->findChild<QueryView*>();
			QVERIFY(pView);
			QCOMPARE(pView->palette().color(QPalette::Base), QColor(Qt::darkBlue));
			QCOMPARE(pView->palette().color(QPalette::Text), QColor(Qt::yellow));
			QCOMPARE(pView->font().pointSize(), 13);
		}
	}
	QueryPageBase::setDefaultPrefs(ListPrefs());
}

void TestQueryViews::historyOrderAndNavigation()
{
	HistoryPage page;
	HistoryView* pView = page.findChild<HistoryView*>();
	QVERIFY(pView);

	page.addRecord(QStringLiteral("a.c"), 1, QStringLiteral("x"));
	page.addRecord(QStringLiteral("b.c"), 2, QStringLiteral("y"));
	page.addRecord(QStringLiteral("c.c"), 3, QStringLiteral("z"));

	// Newest on top and current; no Function column
	QCOMPARE(columnTexts(*pView, 1), (QStringList { "c.c", "b.c", "a.c" }));
	QCOMPARE(pView->currentItem(), pView->topLevelItem(0));
	QVERIFY(pView->isColumnHidden(0));

	QSignalSpy spyLine(&page, &QueryPageBase::lineRequested);
	page.selectPrev();
	QCOMPARE(pView->currentItem()->text(1), QStringLiteral("b.c"));
	page.selectNext();
	QCOMPARE(pView->currentItem()->text(1), QStringLiteral("c.c"));
	QCOMPARE(spyLine.count(), 2);
	QCOMPARE(spyLine.at(0).at(0).toString(), QStringLiteral("b.c"));
	QCOMPARE(spyLine.at(0).at(1).toUInt(), 2u);

	// Newest stays newest; oldest stays oldest
	page.selectNext();
	QCOMPARE(pView->currentItem()->text(1), QStringLiteral("c.c"));
	page.selectPrev();
	page.selectPrev();
	page.selectPrev();
	QCOMPARE(pView->currentItem()->text(1), QStringLiteral("a.c"));
}

void TestQueryViews::historyTruncateAndDuplicate()
{
	HistoryPage page;
	HistoryView* pView = page.findChild<HistoryView*>();

	page.addRecord(QStringLiteral("a.c"), 1, QStringLiteral("x"));
	page.addRecord(QStringLiteral("b.c"), 2, QStringLiteral("y"));
	page.addRecord(QStringLiteral("c.c"), 3, QStringLiteral("z"));
	page.selectPrev();

	// Records newer than the current one are dropped
	page.addRecord(QStringLiteral("d.c"), 4, QStringLiteral("w"));
	QCOMPARE(columnTexts(*pView, 1), (QStringList { "d.c", "b.c", "a.c" }));

	// A duplicate of the current record is not added
	page.addRecord(QStringLiteral("d.c"), 4, QStringLiteral("w"));
	QCOMPARE(columnTexts(*pView, 1), (QStringList { "d.c", "b.c", "a.c" }));
}

void TestQueryViews::historyNotSortable()
{
	HistoryView view;

	view.addRecord(QString(), QStringLiteral("a.c"), QStringLiteral("1"),
		QStringLiteral("x"));
	view.addRecord(QString(), QStringLiteral("c.c"), QStringLiteral("3"),
		QStringLiteral("z"));
	view.addRecord(QString(), QStringLiteral("b.c"), QStringLiteral("2"),
		QStringLiteral("y"));
	view.show();
	QVERIFY(QTest::qWaitForWindowExposed(&view));

	clickHeader(view, 1);
	clickHeader(view, 2);
	QVERIFY(!view.isSortingEnabled());
	QCOMPARE(columnTexts(view, 1), (QStringList { "b.c", "c.c", "a.c" }));
}

void TestQueryViews::treeLazyExpand()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString sLog = dir.filePath(QStringLiteral("queries.log"));
	const QString sEmpty = dir.filePath(QStringLiteral("empty.out"));
	QFile empty(sEmpty);
	QVERIFY(empty.open(QIODevice::WriteOnly));
	empty.write("cscope: 0 lines\n");
	empty.close();

	auto queryCount = [&sLog]() {
		QFile log(sLog);
		if (!log.open(QIODevice::ReadOnly))
			return 0;
		return (int)log.readAll().count('\n');
	};

	CscopeFrontend::setProgramPath(sFakeCscope);
	qputenv("KSCOPE_FAKE_CSCOPE_LOG", sLog.toLocal8Bit());
	qputenv("KSCOPE_FAKE_CSCOPE_OUT",
		fixturePath(QStringLiteral("query-L2-run_app.out")).toLocal8Bit());

	{
		TreeWidget tree;
		tree.setMode(TreeWidget::Called);
		tree.setRoot(QStringLiteral("run_app"));
		QTreeWidgetItem* pRoot = tree.topLevelItem(0);
		QCOMPARE(pRoot->childIndicatorPolicy(), QTreeWidgetItem::ShowIndicator);

		// The root is queried and expanded, children in cscope order
		tree.queryRoot();
		QTRY_COMPARE(pRoot->childCount(), 9);
		QTRY_COMPARE(queryCount(), 1);
		QVERIFY(pRoot->isExpanded());
		QCOMPARE(pRoot->child(0)->text(0), QStringLiteral("str_reverse"));
		QCOMPARE(pRoot->child(8)->text(0), QStringLiteral("process_items"));
		for (int i = 0; i < 9; i++) {
			QCOMPARE(pRoot->child(i)->childIndicatorPolicy(),
				QTreeWidgetItem::ShowIndicator);
		}

		// Expanding a child queries it once
		QTreeWidgetItem* pChild = pRoot->child(1);
		pChild->setExpanded(true);
		QTRY_COMPARE(pChild->childCount(), 9);
		QTRY_VERIFY(tree.isEnabled());
		QCOMPARE(queryCount(), 2);
		pChild->setExpanded(false);
		pChild->setExpanded(true);
		QTest::qWait(100);
		QCOMPARE(queryCount(), 2);

		// A child without results loses its expand marker, and is not queried
		// again
		qputenv("KSCOPE_FAKE_CSCOPE_OUT", sEmpty.toLocal8Bit());
		QTreeWidgetItem* pLeaf = pRoot->child(0);
		pLeaf->setExpanded(true);
		QTRY_COMPARE(pLeaf->childIndicatorPolicy(),
			QTreeWidgetItem::DontShowIndicator);
		QTRY_VERIFY(tree.isEnabled());
		QCOMPARE(queryCount(), 3);
		QCOMPARE(pLeaf->childCount(), 0);
		pLeaf->setExpanded(false);
		pLeaf->setExpanded(true);
		QTest::qWait(100);
		QCOMPARE(queryCount(), 3);
	}

	qunsetenv("KSCOPE_FAKE_CSCOPE_LOG");
	CscopeFrontend::setProgramPath(sTrue);
}

void TestQueryViews::treeSave()
{
	// formats.md section 5 example: main calls init at /src/main.c:12
	{
		TreeWidget tree;
		tree.setMode(TreeWidget::Called);
		tree.setRoot(QStringLiteral("main"));
		tree.addRecord(QStringLiteral("init"), QStringLiteral("/src/main.c"),
			QStringLiteral("12"), QStringLiteral("\tinit();"), tree.topLevelItem(0));

		FILE* pFile = tmpfile();
		QVERIFY(pFile);
		tree.save(pFile);
		fflush(pFile);
		rewind(pFile);
		QFile file;
		QVERIFY(file.open(pFile, QIODevice::ReadOnly));
		QCOMPARE(QString::fromUtf8(file.readAll()), QStringLiteral(
			"calltree {\n"
			"main\n"
			"{\n"
			"init [ kscope_file=\"/src/main.c\", kscope_line=12, "
			"kscope_text=\"09696E697428293B\"]\n"
			"{\n"
			"}\n"
			"}\n"
			"}\n"));
		file.close();
		fclose(pFile);
	}
	{
		// The calling tree uses its own block name
		TreeWidget tree;
		tree.setMode(TreeWidget::Calling);
		tree.setRoot(QStringLiteral("main"));
		FILE* pFile = tmpfile();
		tree.save(pFile);
		fflush(pFile);
		rewind(pFile);
		QFile file;
		QVERIFY(file.open(pFile, QIODevice::ReadOnly));
		QCOMPARE(QString::fromUtf8(file.readAll()),
			QStringLiteral("callingtree {\nmain\n{\n}\n}\n"));
		file.close();
		fclose(pFile);
	}
	{
		// A tree without a root writes nothing
		TreeWidget tree;
		FILE* pFile = tmpfile();
		QTest::ignoreMessage(QtWarningMsg,
			QRegularExpression(QStringLiteral("save: the tree has no root")));
		tree.save(pFile);
		fflush(pFile);
		QCOMPARE(ftell(pFile), 0L);
		fclose(pFile);
	}
}

void TestQueryViews::makeErrors()
{
	MakeDlg dlg;
	QVERIFY(dlg.windowFlags().testFlag(Qt::WindowCloseButtonHint));
	QSignalSpy spyFile(&dlg, &MakeDlg::fileRequested);

	QVERIFY(dlg.m_pErrorView->isColumnHidden(0));
	dlg.m_pErrorView->addRecord(QString(), QStringLiteral("src/main.c"),
		QStringLiteral("12"), QStringLiteral("error: 'x' undeclared"));
	QCOMPARE(dlg.m_pErrorView->topLevelItemCount(), 1);
	QCOMPARE(rowTexts(dlg.m_pErrorView->topLevelItem(0)), (QStringList { "",
		"src/main.c", "12", "error: 'x' undeclared" }));

	// Selecting an error requests its location
	dlg.m_pErrorView->slotRecordSelected(dlg.m_pErrorView->topLevelItem(0));
	QCOMPARE(spyFile.count(), 1);
	QCOMPARE(spyFile.at(0).at(0).toString(), QStringLiteral("src/main.c"));
	QCOMPARE(spyFile.at(0).at(1).toUInt(), 12u);
}

QTEST_MAIN(TestQueryViews)
#include "tst_queryviews.moc"
