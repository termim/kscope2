/*
 * tst_queryviews: Qt Test for the query-side item views:
 * QueryView with its driver and results menu actions, query and history pages
 * with their saved-page files, the call-tree widget and the make error list.
 *
 * Query results come from the recorded cscope output in tests/tooldata/fixtures.
 * The driver takes an injected front-end whose stdout the test feeds (the
 * tst_frontends technique); widgets that create their own front-end run
 * tests/fixtures/fake-cscope.sh instead of cscope.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/item-views.md.
 */

#include <cstdio>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStyledItemDelegate>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <KLocalizedString>

#include "calltree/treewidget.h"
#include "frontends/classindex.h"
#include "frontends/classquery.h"
#include "frontends/cscopetool.h"
#include "frontends/ctagstool.h"
#include "make/makedlg.h"
#include "query/historypage.h"
#include "query/historyview.h"
#include "query/querypage.h"
#include "query/queryresultsmenu.h"
#include "query/queryview.h"
#include "query/queryviewdriver.h"
#include "query/searchresultsdlg.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

const QString sSourceDir = QStringLiteral(KSCOPE_SOURCE_DIR);
const QString sTrue = QStringLiteral("/bin/true");
const QString sFakeCscope = sSourceDir +
	QStringLiteral("/tests/fixtures/fake-cscope.sh");

// Exposes the protected feeding entry point of the cscope front-end.
struct TCscope : CscopeTool { using Frontend::feedStdout; };

QString fixturePath(const QString& sName)
{
	return sSourceDir + QStringLiteral("/tests/tooldata/fixtures/cscope/") + sName;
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

	drv.query(CscopeTool::Definition, QStringLiteral("x"), true, pParent);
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

// A saved page or call tree.
QJsonObject readJson(const QString& sPath)
{
	return QJsonDocument::fromJson(readFile(sPath)).object();
}

bool writeFile(const QString& sPath, const QByteArray& baData)
{
	QFile file(sPath);
	return file.open(QIODevice::WriteOnly) &&
		file.write(baData) == baData.size();
}

/**
 * A project directory with the recorded class data of tests/tooldata/classes, until
 * it ends.
 */
class ClassProject
{
public:
	ClassProject()
	{
		if (!QFile::copy(sSourceDir +
			QStringLiteral("/tests/tooldata/fixtures/classes/cpp.out"),
			ClassIndex::filePath(m_dir.path()))) {
			qFatal("cannot copy the class data");
		}
		CtagsTool::setClassData(true);
		ClassIndex::setProject(m_dir.path(), false);
		ClassIndex::setNotReadyHandler([this](ClassIndex::Status status) {
			m_listRefused << status;
		});
	}

	~ClassProject()
	{
		ClassIndex::setNotReadyHandler(nullptr);
		ClassIndex::setProject(QString(), false);
		CtagsTool::setClassData(false);
	}

	/** The directory. */
	QTemporaryDir m_dir;

	/** The refused queries. */
	QList<ClassIndex::Status> m_listRefused;

private:
	Q_DISABLE_COPY(ClassProject)
};

// The text that a view paints in the File column of an item.
QString shownFile(const QueryView& view, const QTreeWidgetItem* pItem)
{
	const auto* pDelegate = qobject_cast<QStyledItemDelegate*>(
		view.itemDelegateForColumn(1));

	return pDelegate ? pDelegate->displayText(pItem->text(1), QLocale()) :
		QStringLiteral("no delegate");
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
	void cleanup();
	void queryResultsFromFixture();
	void columnsGrow();
	void querySortNumericLine();
	void queryUnsortedWhileRunning();
	void queryFilterShowAll();
	void queryNoResults();
	void selectNextPrev();
	void copyToClipboard();
	void relativePaths_data();
	void relativePaths();
	void relativePathsFilter();
	void relativePathsRootChange();
	void relativePathsInAllViews();
	void pageSaveLoad_data();
	void pageSaveLoad();
	void pageNoResults();
	void pageRefused_data();
	void pageRefused();
	void classQueries_data();
	void classQueries();
	void classPageSaveLoad();
	void classPageSaved();
	void classQueryRefused();
	void classQueryUnreadable();
	void classQueryReplaced();
	void classQueryViewClosed();
	void classFindDefinition();
	void prefsApplied();
	void historyOrderAndNavigation();
	void historyTruncateAndDuplicate();
	void historyNotSortable();
	void historySaveLoad();
	void treeLazyExpand();
	void treeSave();
	void makeErrors();
	void makeFonts();
};

void TestQueryViews::initTestCase()
{
	// KScope sets the availability from the checks of the tools; this test runs
	// them without a KScope
	BaseTool::setAvailable(BaseTool::Cscope, true);
	BaseTool::setAvailable(BaseTool::Ctags, true);
	BaseTool::setAvailable(BaseTool::Dot, true);

	KLocalizedString::setApplicationDomain("kscope2");
	CscopeTool::setProgramPath(sTrue);
	CscopeTool::init(QDir::tempPath(), 0);
}

void TestQueryViews::cleanup()
{
	QueryView::setSourceRoot(QString());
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
	drv.query(CscopeTool::Definition, QStringLiteral("x"), true);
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

	// "Copy <column>" copies the field under the mouse
	for (int nCol = 0; nCol < 4; nCol++) {
		view.slotCopy(pItem, nCol);
		QCOMPARE(QGuiApplication::clipboard()->text(), pItem->text(nCol));
	}
}

void TestQueryViews::relativePaths_data()
{
	QTest::addColumn<QString>("sRoot");
	QTest::addColumn<QString>("sPath");
	QTest::addColumn<QString>("sShown");
	QTest::addColumn<QString>("sAbsolute");

	auto row = [](const char* szName, const char* szRoot, const char* szPath,
		const char* szShown, const char* szAbsolute) {
		QTest::newRow(szName) << QString::fromLatin1(szRoot)
			<< QString::fromLatin1(szPath) << QString::fromLatin1(szShown)
			<< QString::fromLatin1(szAbsolute);
	};
	row("under", "/p", "/p/src/a.c", "src/a.c", "/p/src/a.c");
	row("similar name", "/p", "/p2/x.c", "/p2/x.c", "/p2/x.c");
	row("system", "/p", "/usr/include/stdio.h", "/usr/include/stdio.h",
		"/usr/include/stdio.h");
	row("root is /", "/", "/p/src/a.c", "/p/src/a.c", "/p/src/a.c");
	row("no root", "", "/p/src/a.c", "/p/src/a.c", "/p/src/a.c");
	// From the cscope.out of a temporary project
	row("stored relative", "/p", "src/a.c", "src/a.c", "/p/src/a.c");
}

/**
 * Only the shown path is relative. The item, opening a record and the iterator
 * use the stored path; the tool-tip and Copy File the absolute one.
 */
void TestQueryViews::relativePaths()
{
	QFETCH(QString, sRoot);
	QFETCH(QString, sPath);
	QFETCH(QString, sShown);
	QFETCH(QString, sAbsolute);

	QueryView::setSourceRoot(sRoot);
	QueryView view;
	QSignalSpy spy(&view, &QueryView::lineRequested);
	QTreeWidgetItem* pItem = view.addRecord(QStringLiteral("f"), sPath,
		QStringLiteral("7"), QStringLiteral("f();"));

	QCOMPARE(shownFile(view, pItem), sShown);
	QCOMPARE(pItem->text(1), sPath);
	QCOMPARE(view.getIterator().getFile(), sPath);
	QCOMPARE(pItem->toolTip(1), sAbsolute);
	QVERIFY(pItem->toolTip(0).isEmpty());

	view.slotCopy(pItem, 1);
	QCOMPARE(QGuiApplication::clipboard()->text(), sAbsolute);
	view.slotCopy(pItem, 3);
	QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("f();"));

	view.slotRecordSelected(pItem);
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toString(), sPath);
}

/**
 * Filter matches the shown path, so "^src/" finds the files in src.
 */
void TestQueryViews::relativePathsFilter()
{
	const QString sRoot = QStringLiteral("/home/u/proj");
	QByteArray baData = readFixture(QStringLiteral("query-L0-log_msg.out"));
	QueryView view;

	baData.replace("$SAMPLE", sRoot.toUtf8());
	runQuery(view, baData);
	QCOMPARE(view.topLevelItemCount(), 8);

	auto filter = [&view](const QString& sPattern) {
		QTimer::singleShot(0, [sPattern]() {
			auto* pDlg = qobject_cast<SearchResultsDlg*>(
				QApplication::activeModalWidget());
			QVERIFY(pDlg);
			pDlg->m_pRegExpRadio->setChecked(true);
			pDlg->m_pNegateCheck->setChecked(false);
			pDlg->m_pSearchEdit->setText(sPattern);
			pDlg->m_pOKButton->click();
		});
		view.slotFilter(1);

		QStringList slVisible;
		for (QueryView::Iterator itr = view.getIterator(); !itr.isEOF();
			itr.next()) {
			slVisible += itr.getFile();
		}
		view.slotShowAll();
		return slVisible;
	};

	// Without a root, the path starts with /
	QVERIFY(filter(QStringLiteral("^src/")).isEmpty());

	QueryView::setSourceRoot(sRoot);
	const QStringList slVisible = filter(QStringLiteral("^src/"));
	QCOMPARE(slVisible.size(), 7);
	for (const QString& sFile : slVisible)
		QVERIFY2(sFile.startsWith(sRoot + "/src/"), qPrintable(sFile));
	QVERIFY(filter(QStringLiteral("proj")).isEmpty());
}

/**
 * Open views follow a new root, and the column grows if paths get longer.
 */
void TestQueryViews::relativePathsRootChange()
{
	const QString sRoot = QStringLiteral("/a/rather/long/path/of/a/source/root");
	QueryView::setSourceRoot(sRoot);
	QueryView view;
	QTreeWidgetItem* pItem = view.addRecord(QStringLiteral("f"),
		sRoot + "/a.c", QStringLiteral("7"), QStringLiteral("f();"));
	QTreeWidgetItem* pRaw = view.addRecord(QStringLiteral("g"),
		QStringLiteral("b.c"), QStringLiteral("8"), QStringLiteral("g();"));
	view.show();
	QVERIFY(QTest::qWaitForWindowExposed(&view));
	QCOMPARE(shownFile(view, pItem), QStringLiteral("a.c"));
	const int nWidth = view.columnWidth(1);

	QueryView::setSourceRoot(QStringLiteral("/other"));
	QCOMPARE(QueryView::getSourceRoot(), QStringLiteral("/other"));
	QCOMPARE(shownFile(view, pItem), sRoot + "/a.c");
	QCOMPARE(pItem->toolTip(1), sRoot + "/a.c");
	QCOMPARE(pRaw->toolTip(1), QStringLiteral("/other/b.c"));
	QVERIFY(view.columnWidth(1) > nWidth);
	QVERIFY(view.columnWidth(1) >=
		view.fontMetrics().horizontalAdvance(sRoot + "/a.c"));
}

/**
 * Position history, call trees and make errors are query views, too.
 */
void TestQueryViews::relativePathsInAllViews()
{
	const QString sPath = QStringLiteral("/p/src/a.c");
	QueryView::setSourceRoot(QStringLiteral("/p"));

	HistoryPage page;
	page.addRecord(sPath, 1, QStringLiteral("x"));
	HistoryView* pHistory = page.findChild<HistoryView*>();
	QCOMPARE(shownFile(*pHistory, pHistory->topLevelItem(0)),
		QStringLiteral("src/a.c"));

	// The same position is still recognised
	page.addRecord(sPath, 1, QStringLiteral("x"));
	QCOMPARE(pHistory->topLevelItemCount(), 1);

	TreeWidget tree;
	tree.setRoot(QStringLiteral("main"));
	QTreeWidgetItem* pCall = tree.addRecord(QStringLiteral("init"), sPath,
		QStringLiteral("12"), QStringLiteral("init();"), tree.topLevelItem(0));
	QCOMPARE(shownFile(tree, pCall), QStringLiteral("src/a.c"));
	QCOMPARE(pCall->toolTip(1), sPath);

	MakeDlg dlg;
	QTreeWidgetItem* pError = dlg.m_pErrorView->addRecord(QString(), sPath,
		QStringLiteral("12"), QStringLiteral("error"));
	QCOMPARE(shownFile(*dlg.m_pErrorView, pError), QStringLiteral("src/a.c"));
}

void TestQueryViews::pageSaveLoad_data()
{
	QTest::addColumn<QString>("sRoot");
	QTest::addColumn<bool>("bCase");

	// The root changes nothing in the file
	QTest::newRow("no root") << QString() << true;
	QTest::newRow("root") << QStringLiteral("$SAMPLE") << true;
	QTest::newRow("ignore case") << QString() << false;
}

void TestQueryViews::pageSaveLoad()
{
	QFETCH(QString, sRoot);
	QFETCH(bool, bCase);
	QueryView::setSourceRoot(sRoot);

	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString sProjPath = dir.path();
	const QString sLog = dir.filePath(QStringLiteral("queries.log"));
	QString sFileName;

	CscopeTool::setProgramPath(sFakeCscope);
	qputenv("KSCOPE_FAKE_CSCOPE_OUT",
		fixturePath(QStringLiteral("query-L0-log_msg.out")).toLocal8Bit());
	const auto restore = qScopeGuard([]() {
		qunsetenv("KSCOPE_FAKE_CSCOPE_LOG");
		CscopeTool::setProgramPath(sTrue);
	});

	QList<QStringList> rows;
	QJsonArray records;
	{
		QueryPage page;
		page.query(CscopeTool::Definition, QStringLiteral("log_msg"), bCase);
		QueryView* pView = page.findChild<QueryView*>();
		QVERIFY(pView);
		QTRY_COMPARE(pView->topLevelItemCount(), 8);
		QTRY_VERIFY(!page.isRunning());
		for (int i = 0; i < 8; i++) {
			rows += rowTexts(pView->topLevelItem(i));
			records += QJsonObject{{"function", rows.at(i).at(0)},
				{"file", rows.at(i).at(1)},
				{"line", rows.at(i).at(2).toInt()},
				{"text", rows.at(i).at(3)}};
		}

		// Hidden rows are saved too
		for (int i = 0; i < 3; i++)
			pView->topLevelItem(i)->setHidden(true);

		page.setLocked(true);
		QVERIFY(page.shouldSave());
		QVERIFY(page.save(sProjPath, sFileName));
	}
	QCOMPARE(sFileName, QStringLiteral("Definition_of_log_msg1"));

	// formats.md section 4
	const QByteArray baSaved = readFile(sProjPath + "/" + sFileName);
	QCOMPARE(readJson(sProjPath + "/" + sFileName), (QJsonObject{
		{"format", "kscope-query"}, {"version", 1}, {"type", 1},
		{"text", "log_msg"}, {"caseSensitive", bCase}, {"records", records}}));

	// Load restores the rows and keeps the file. The new page sorts by
	// Function (sort column 0 by default)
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
	QCOMPARE(page.fileName(), sFileName);
	QCOMPARE(readFile(sProjPath + "/" + sFileName), baSaved);

	// Refresh runs the same query
	qputenv("KSCOPE_FAKE_CSCOPE_LOG", sLog.toLocal8Bit());
	page.refresh();
	QTRY_COMPARE(pView->topLevelItemCount(), 8);
	QTRY_VERIFY(!page.isRunning());
	const QList<QByteArray> listArgs = readFile(sLog).trimmed().split(' ');
	QCOMPARE(listArgs.contains("-C"), !bCase);
}

/**
 * The item of a query without results has no file and no line.
 */
void TestQueryViews::pageNoResults()
{
	QTemporaryDir dir;
	QString sFileName;
	const QStringList slRow = {"No results", "", "", ""};

	QVERIFY(dir.isValid());
	{
		QueryPage page;
		page.query(CscopeTool::Definition, QStringLiteral("x"), true);
		QTRY_VERIFY(!page.isRunning());
		QueryView* pView = page.findChild<QueryView*>();
		pView->clear();
		pView->queryFinished(0);
		QCOMPARE(rowTexts(pView->topLevelItem(0)), slRow);
		QVERIFY(page.save(dir.path(), sFileName));
	}
	QCOMPARE(readJson(dir.filePath(sFileName))["records"].toArray(),
		(QJsonArray{QJsonObject{{"function", "No results"}}}));

	QueryPage page;
	QVERIFY(page.load(dir.path(), sFileName));
	QueryView* pView = page.findChild<QueryView*>();
	QCOMPARE(pView->topLevelItemCount(), 1);
	QCOMPARE(rowTexts(pView->topLevelItem(0)), slRow);
}

void TestQueryViews::classQueries_data()
{
	QTest::addColumn<uint>("nType");
	QTest::addColumn<QString>("sText");
	QTest::addColumn<QStringList>("slRecords");
	QTest::addColumn<QString>("sHeader");
	QTest::addColumn<QString>("sCopy");

	QTest::newRow("members") << uint(ClassQuery::Members) << "Table"
		<< QStringList { "find 20", "m_last 21" } << "Member" << "Copy Member";
	QTest::newRow("owner") << uint(ClassQuery::Owner) << "feed"
		<< QStringList { "zoo::Animal 30", "zoo::Animal 31" } << "Class"
		<< "Copy Class";
	QTest::newRow("parents") << uint(ClassQuery::Parents) << "Register"
		<< QStringList { "zoo::Table 17", "zoo::Walker 62" } << "Class"
		<< "Copy Class";
	QTest::newRow("children") << uint(ClassQuery::Children) << "::Dog"
		<< QStringList { "zoo::Dog 68", "Poodle 94" } << "Class" << "Copy Class";
	QTest::newRow("no results") << uint(ClassQuery::Children) << "Poodle"
		<< QStringList { "No results " } << "Class" << "Copy Class";
}

/**
 * The class queries run without Cscope, and the first column and its entry in the
 * menu say what it shows. A cscope query on the same page changes them back.
 */
void TestQueryViews::classQueries()
{
	QFETCH(uint, nType);
	QFETCH(QString, sText);
	QFETCH(QStringList, slRecords);
	ClassProject project;
	QueryPage page;
	QueryView* pView = page.findChild<QueryView*>();
	auto* pMenu = pView->findChild<QueryResultsMenu*>();
	const auto copyText = [&]() {
		pMenu->slotShow(pView->topLevelItem(0), QPoint(), 0);
		pMenu->close();
		QStringList slCopy;
		for (const QAction* pAction : pMenu->actions())
			slCopy << pAction->text().remove('&');
		return slCopy.filter(QStringLiteral("Copy")).join(',');
	};

	BaseTool::setAvailable(BaseTool::Cscope, false);
	const auto guard = qScopeGuard([]() {
		BaseTool::setAvailable(BaseTool::Cscope, true);
	});

	for (int i = 0; i < 2; i++) {
		if (i == 0)
			page.query(nType, sText, true);
		else
			page.refresh();
		QVERIFY(page.isRunning());
		QVERIFY(!pView->isEnabled());
		QTRY_VERIFY(!page.isRunning());
		QVERIFY(pView->isEnabled());

		QStringList slFound;
		for (int j = 0; j < pView->topLevelItemCount(); j++) {
			slFound << pView->topLevelItem(j)->text(0) + ' ' +
				pView->topLevelItem(j)->text(2);
		}
		QCOMPARE(slFound, slRecords);
	}
	QTEST(pView->headerItem()->text(0), "sHeader");
	QTEST(copyText(), "sCopy");
	QVERIFY(project.m_listRefused.isEmpty());

	BaseTool::setAvailable(BaseTool::Cscope, true);
	page.clear();
	page.query(CscopeTool::Definition, QStringLiteral("x"), true);
	QTRY_VERIFY(!page.isRunning());
	QCOMPARE(pView->headerItem()->text(0), QStringLiteral("Function"));
	QCOMPARE(copyText(), QStringLiteral("Copy Function"));
}

/**
 * A page with a class query is saved and loaded like others.
 */
void TestQueryViews::classPageSaveLoad()
{
	ClassProject project;
	QString sFileName;
	{
		QueryPage page;
		page.query(ClassQuery::Children, QStringLiteral("ZOO::dog"), false);
		QTRY_VERIFY(!page.isRunning());
		QVERIFY(page.save(project.m_dir.path(), sFileName));
	}
	QCOMPARE(readJson(project.m_dir.filePath(sFileName)), (QJsonObject{
		{"format", "kscope-query"}, {"version", 1}, {"type", 23},
		{"text", "ZOO::dog"}, {"caseSensitive", false},
		{"records", QJsonArray{QJsonObject{{"function", "zoo::Puppy"},
			{"file", project.m_dir.filePath("zoo.h")}, {"line", 80},
			{"text", "class Puppy : public Dog"}}}}}));

	QueryPage page;
	QueryView* pView = page.findChild<QueryView*>();
	QVERIFY(page.load(project.m_dir.path(), sFileName));
	QCOMPARE(page.getCaption(), QStringLiteral("Children of ZOO::dog"));
	QCOMPARE(pView->headerItem()->text(0), QStringLiteral("Class"));
	QCOMPARE(columnTexts(*pView, 0), QStringList { "zoo::Puppy" });
	page.refresh();
	QTRY_VERIFY(!page.isRunning());
	QCOMPARE(columnTexts(*pView, 0), QStringList { "zoo::Puppy" });
}

/**
 * A page of this version stays readable, without any class data and without a
 * message.
 */
void TestQueryViews::classPageSaved()
{
	QueryPage page;
	int nRefused = 0;

	ClassIndex::setNotReadyHandler([&](ClassIndex::Status) { nRefused++; });
	const auto guard = qScopeGuard([]() {
		ClassIndex::setNotReadyHandler(nullptr);
	});
	QVERIFY(page.load(sSourceDir + QStringLiteral("/tests/fixtures"),
		QStringLiteral("saved-class-query.json")));
	QCOMPARE(page.getCaption(), QStringLiteral("Children of zoo::dog"));
	QCOMPARE(rowTexts(page.findChild<QueryView*>()->topLevelItem(0)),
		(QStringList { "zoo::Puppy", "/src/zoo.h", "80", "class Puppy : public Dog" }));
	QCOMPARE(nRefused, 0);
}

/**
 * Without class data, Refresh keeps the results, and the user is told once.
 */
void TestQueryViews::classQueryRefused()
{
	ClassProject project;
	QueryPage page;
	QueryView* pView = page.findChild<QueryView*>();

	page.query(ClassQuery::Members, QStringLiteral("Table"), true);
	QTRY_VERIFY(!page.isRunning());
	QCOMPARE(pView->topLevelItemCount(), 2);

	QVERIFY(QFile::remove(ClassIndex::filePath()));
	page.refresh();
	QVERIFY(!page.isRunning());
	QCOMPARE(pView->topLevelItemCount(), 2);
	QVERIFY(pView->isEnabled());
	QCOMPARE(project.m_listRefused,
		QList<ClassIndex::Status> { ClassIndex::NoData });
}

/**
 * Class data that exists but cannot be read is no empty result.
 */
void TestQueryViews::classQueryUnreadable()
{
	ClassProject project;
	QueryPage page;
	QueryView* pView = page.findChild<QueryView*>();

	// Opening a directory as a file fails for every user, also for root
	QVERIFY(QFile::remove(ClassIndex::filePath()));
	QVERIFY(QDir().mkdir(ClassIndex::filePath()));
	QTest::ignoreMessage(QtWarningMsg,
		QRegularExpression(QStringLiteral("cannot read")));
	page.query(ClassQuery::Members, QStringLiteral("Table"), true);
	QTRY_VERIFY(!page.isRunning());
	QVERIFY(pView->isEnabled());
	QVERIFY(pView->updatesEnabled());
	QCOMPARE(pView->topLevelItemCount(), 0);
	QCOMPARE(project.m_listRefused,
		QList<ClassIndex::Status> { ClassIndex::NoData });
}

/**
 * The result of a class query that was replaced is dropped, also if the new query
 * runs cscope.
 */
void TestQueryViews::classQueryReplaced()
{
	ClassProject project;
	QueryView view;
	auto* pCs = new TCscope;
	QueryViewDriver drv(&view, nullptr, pCs);

	drv.query(ClassQuery::Members, QStringLiteral("Dog"), true);
	drv.query(ClassQuery::Members, QStringLiteral("Table"), true);
	QTRY_VERIFY(!drv.isRunning());
	QCOMPARE(columnTexts(view, 0), (QStringList { "find", "m_last" }));

	view.clear();
	drv.query(ClassQuery::Members, QStringLiteral("Dog"), true);
	drv.query(CscopeTool::Definition, QStringLiteral("x"), true);
	pCs->feedStdout(readFixture(QStringLiteral("query-L0-log_msg.out")));
	QTRY_VERIFY(!drv.isRunning());
	QTest::qWait(50);
	QCOMPARE(view.topLevelItemCount(), 8);

	// The other way round, the end of cscope is dropped, whenever it comes
	QTemporaryDir dir;
	const QString sHanging = dir.filePath(QStringLiteral("hanging"));
	QFile file(sHanging);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write("#!/bin/sh\nexec sleep 60\n");
	file.close();
	QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
		QFile::ExeOwner));
	view.clear();
	CscopeTool::setProgramPath(sHanging);
	const auto guard = qScopeGuard([]() { CscopeTool::setProgramPath(sTrue); });
	drv.query(CscopeTool::Definition, QStringLiteral("x"), true);
	QVERIFY(pCs->isRunning());
	drv.query(ClassQuery::Members, QStringLiteral("Table"), true);
	QVERIFY(!pCs->isRunning());
	QVERIFY(drv.isRunning());
	QTRY_VERIFY(!drv.isRunning());
	QTest::qWait(50);
	QCOMPARE(columnTexts(view, 0), (QStringList { "find", "m_last" }));

	// A new query of cscope can start at once
	view.clear();
	drv.query(CscopeTool::Definition, QStringLiteral("x"), true);
	drv.query(ClassQuery::Members, QStringLiteral("Table"), true);
	CscopeTool::setProgramPath(sFakeCscope);
	qputenv("KSCOPE_FAKE_CSCOPE_OUT",
		fixturePath(QStringLiteral("query-L0-log_msg.out")).toLocal8Bit());
	drv.query(CscopeTool::Definition, QStringLiteral("x"), true);
	QTRY_VERIFY(!drv.isRunning());
	QCOMPARE(view.topLevelItemCount(), 8);
}

/**
 * A view can be closed while its class query runs.
 */
void TestQueryViews::classQueryViewClosed()
{
	ClassProject project;
	QObject parent;
	auto* pView = new QueryView;
	auto* pDriver = new QueryViewDriver(pView, &parent);

	pDriver->query(ClassQuery::Members, QStringLiteral("Dog"), true);
	QVERIFY(pDriver->isRunning());
	delete pView;
	QVERIFY(!pDriver->isRunning());
	QTest::qWait(50);
	QVERIFY(project.m_listRefused.isEmpty());
}

/**
 * Find Definition looks for the last part of the name of a class, as cscope knows
 * no full names; names of functions and members stay as they are.
 */
void TestQueryViews::classFindDefinition()
{
	QTemporaryDir dir;
	const QString sLog = dir.filePath(QStringLiteral("queries.log"));
	QueryView view;
	const auto queried = [&](const QString& sName) {
		QFile::remove(sLog);
		view.slotFindDef(sName);
		const bool bQueried = QTest::qWaitFor([&]() {
			return QFile::exists(sLog) && readFile(sLog).endsWith('\n');
		});
		return bQueried ? QString::fromLocal8Bit(readFile(sLog)) : QString();
	};

	CscopeTool::setProgramPath(sFakeCscope);
	qputenv("KSCOPE_FAKE_CSCOPE_OUT",
		fixturePath(QStringLiteral("query-L0-log_msg.out")).toLocal8Bit());
	qputenv("KSCOPE_FAKE_CSCOPE_LOG", sLog.toLocal8Bit());
	const auto restore = qScopeGuard([]() {
		qunsetenv("KSCOPE_FAKE_CSCOPE_LOG");
		CscopeTool::setProgramPath(sTrue);
	});

	view.setNameKind(QueryView::Class);
	QString sArgs = queried(QStringLiteral("zoo::Tmpl<int>"));
	QVERIFY2(sArgs.contains(QLatin1String("-L1 Tmpl ")), qPrintable(sArgs));
	view.setNameKind(QueryView::Member);
	sArgs = queried(QStringLiteral("operator<"));
	QVERIFY2(sArgs.contains(QLatin1String("-L1 operator< ")), qPrintable(sArgs));
	view.setNameKind(QueryView::Function);
	sArgs = queried(QStringLiteral("log_msg"));
	QVERIFY2(sArgs.contains(QLatin1String("-L1 log_msg ")), qPrintable(sArgs));
	for (QWidget* pWidget : QApplication::topLevelWidgets()) {
		if (pWidget->inherits("QueryViewDlg"))
			pWidget->close();
	}
}

void TestQueryViews::pageRefused_data()
{
	QTest::addColumn<QByteArray>("baFields");
	QTest::addColumn<QString>("sWarning");

	QTest::newRow("records are no list")
		<< QByteArray("\"type\":1,\"text\":\"x\",\"records\":\"a\"")
		<< "load: bad records";
	QTest::newRow("record is no object")
		<< QByteArray("\"type\":1,\"text\":\"x\",\"records\":[{},1]")
		<< "load: bad records";
	QTest::newRow("no type") << QByteArray("\"text\":\"x\"")
		<< "load: bad query";
	QTest::newRow("type 5") << QByteArray("\"type\":5,\"text\":\"x\"")
		<< "load: bad query";
	QTest::newRow("type 9") << QByteArray("\"type\":9,\"text\":\"x\"")
		<< "load: bad query";
	for (int nType : {10, 19, 24}) {
		QTest::addRow("type %d", nType) << QByteArray("\"type\":" +
			QByteArray::number(nType) + ",\"text\":\"x\"") << "load: bad query";
	}
	QTest::newRow("type -1") << QByteArray("\"type\":-1,\"text\":\"x\"")
		<< "load: bad query";
	QTest::newRow("no text") << QByteArray("\"type\":1") << "load: bad query";
}

/**
 * A page that cannot be loaded changes nothing, and its file stays.
 */
void TestQueryViews::pageRefused()
{
	QFETCH(QByteArray, baFields);
	QFETCH(QString, sWarning);
	const QByteArray baHeader("{\"format\":\"kscope-query\",\"version\":1,");
	const QByteArray baBad = baHeader + baFields + '}';
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	QVERIFY(writeFile(dir.filePath("good1"), baHeader +
		"\"type\":4,\"text\":\"y\",\"records\":[{\"function\":\"f\"}]}"));
	QVERIFY(writeFile(dir.filePath("bad1"), baBad));

	QueryPage page;
	QVERIFY(page.load(dir.path(), QStringLiteral("good1")));
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression(sWarning));
	QVERIFY(!page.load(dir.path(), QStringLiteral("bad1")));
	QCOMPARE(page.getCaption(), QStringLiteral("Search for y"));
	QCOMPARE(page.fileName(), QStringLiteral("good1"));
	QCOMPARE(page.findChild<QueryView*>()->topLevelItemCount(), 1);
	QCOMPARE(readFile(dir.filePath("bad1")), baBad);

	// Without records, the page is empty
	QVERIFY(writeFile(dir.filePath("empty1"), baHeader +
		"\"type\":1,\"text\":\"x\"}"));
	QueryPage pageEmpty;
	QVERIFY(pageEmpty.load(dir.path(), QStringLiteral("empty1")));
	QCOMPARE(pageEmpty.getCaption(), QStringLiteral("Definition of x"));
	QCOMPARE(pageEmpty.findChild<QueryView*>()->topLevelItemCount(), 0);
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

/**
 * A saved history comes back in the same order, every time.
 */
void TestQueryViews::historySaveLoad()
{
	QTemporaryDir dir;
	QString sFileName;

	QVERIFY(dir.isValid());
	{
		HistoryPage page;
		page.addRecord(QStringLiteral("a.c"), 1, QStringLiteral("x"));
		page.addRecord(QStringLiteral("b.c"), 2, QStringLiteral("\ty"));
		page.addRecord(QStringLiteral("c.c"), 3, QString());
		QVERIFY(page.save(dir.path(), sFileName));
	}
	const QJsonObject objSaved = readJson(dir.filePath(sFileName));
	QCOMPARE(objSaved, (QJsonObject{{"format", "kscope-history"},
		{"version", 1}, {"records", QJsonArray{
			QJsonObject{{"file", "c.c"}, {"line", 3}},
			QJsonObject{{"file", "b.c"}, {"line", 2}, {"text", "\ty"}},
			QJsonObject{{"file", "a.c"}, {"line", 1}, {"text", "x"}}}}}));

	for (int i = 0; i < 2; i++) {
		HistoryPage page;
		QVERIFY(page.load(dir.path(), sFileName));
		HistoryView* pView = page.findChild<HistoryView*>();
		QCOMPARE(columnTexts(*pView, 1), (QStringList{"c.c", "b.c", "a.c"}));
		QCOMPARE(pView->currentItem(), pView->topLevelItem(0));
		QCOMPARE(rowTexts(pView->topLevelItem(1)),
			(QStringList{"", "b.c", "2", "\ty"}));
		QVERIFY(page.save(dir.path(), sFileName));
		QCOMPARE(readJson(dir.filePath(sFileName)), objSaved);

		page.selectPrev();
		QCOMPARE(pView->currentItem()->text(1), QStringLiteral("b.c"));
	}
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

	CscopeTool::setProgramPath(sFakeCscope);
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
	CscopeTool::setProgramPath(sTrue);
}

void TestQueryViews::treeSave()
{
	// formats.md section 5 example: main calls init at /src/main.c:12
	// (a source root does not change the stored path)
	const QJsonObject objRoot{{"level", 0}, {"function", "main"},
		{"queried", true}};
	const QJsonObject objCall{{"level", 1}, {"function", "init"},
		{"file", "/src/main.c"}, {"line", 12}, {"text", "\tinit();"},
		{"queried", false}};
	QueryView::setSourceRoot(QStringLiteral("/src"));
	TreeWidget tree;

	// A tree without a root is empty
	QCOMPARE(tree.toJson(), QJsonArray());

	tree.setRoot(QStringLiteral("main"));
	QCOMPARE(tree.toJson(), (QJsonArray{QJsonObject{{"level", 0},
		{"function", "main"}, {"queried", false}}}));

	tree.addRecord(QStringLiteral("init"), QStringLiteral("/src/main.c"),
		QStringLiteral("12"), QStringLiteral("\tinit();"), tree.topLevelItem(0));
	QCOMPARE(tree.toJson(), (QJsonArray{objRoot, objCall}));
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

	// The line of a link follows the last ampersand
	emit dlg.m_pOutputBrowser->anchorClicked(
		QUrl(QStringLiteral("/tmp/R&D/a.c&8")));
	QCOMPARE(spyFile.count(), 2);
	QCOMPARE(spyFile.at(1).at(0).toString(), QStringLiteral("/tmp/R&D/a.c"));
	QCOMPARE(spyFile.at(1).at(1).toUInt(), 8u);
}

/**
 * The output and the errors have the fixed font of the system, other widgets keep
 * the font of the application.
 */
void TestQueryViews::makeFonts()
{
	MakeDlg dlg;
	const QFont fontFixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);

	for (const QWidget* pWidget : std::initializer_list<const QWidget*>{
		dlg.m_pOutputBrowser, dlg.m_pErrorView}) {
		QCOMPARE(pWidget->font().family(), fontFixed.family());
		QCOMPARE(pWidget->font().pointSizeF(), fontFixed.pointSizeF());
	}

	// The text of the output uses it, too, and keeps it when it is cleared
	dlg.m_pOutputBrowser->clear();
	QCOMPARE(dlg.m_pOutputBrowser->document()->defaultFont().family(),
		fontFixed.family());

	const QueryView view;
	for (const QWidget* pWidget : std::initializer_list<const QWidget*>{
		dlg.m_pCommandHistory, dlg.m_pRootURL, dlg.m_pMakeButton,
		dlg.m_pStopButton, dlg.m_pCloseButton, &view}) {
		QCOMPARE(pWidget->font().family(), QApplication::font(pWidget).family());
		QCOMPARE(pWidget->font().pointSizeF(),
			QApplication::font(pWidget).pointSizeF());
	}
}

QTEST_MAIN(TestQueryViews)
#include "tst_queryviews.moc"
