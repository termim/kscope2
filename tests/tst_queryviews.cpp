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
#include <QAccessible>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QPointer>
#include <QScopeGuard>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QtTest>
#include <KLocalizedString>

#include "calltree/treewidget.h"
#include "frontends/classindex.h"
#include "frontends/classquery.h"
#include "frontends/cscopetool.h"
#include "frontends/ctagstool.h"
#include "make/findbar.h"
#include "make/makedlg.h"
#include "query/filterbutton.h"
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
		pDlg->m_pSearchHC->setCurrentText(sText);
		pDlg->m_pOKButton->click();
	});
}

// Opens the filter dialogue of a view and runs a function while it is open. The
// function closes the dialogue.
void withFilter(QueryView& view, int nCol,
	const std::function<void(SearchResultsDlg*)>& func)
{
	// The timer ends with this object, also if no dialogue has opened
	QObject context;
	bool bDone = false;

	QTimer::singleShot(0, &context, [&func, &bDone]() {
		auto* pDlg = qobject_cast<SearchResultsDlg*>(
			QApplication::activeModalWidget());
		QVERIFY(pDlg);
		pDlg->m_pTextRadio->setChecked(true);
		pDlg->m_pCaseSenCheck->setChecked(true);
		pDlg->m_pNegateCheck->setChecked(false);
		func(pDlg);
		bDone = true;

		// A failed check in the function leaves the dialogue open
		if (pDlg->isVisible())
			pDlg->reject();
	});
	view.slotFilter(nCol);
	QVERIFY(bDone);
}

// The rows that no filter hides, as "file:line", without the directories.
QString visibleRows(const QueryView& view)
{
	QStringList slRows;

	for (int i = 0; i < view.topLevelItemCount(); i++) {
		const QTreeWidgetItem* pItem = view.topLevelItem(i);
		if (!pItem->isHidden()) {
			slRows << pItem->text(1).section('/', -1) + ':' +
				pItem->text(2);
		}
	}

	return slRows.join(' ');
}

// Fills a view with three rows. The word "alpha" is in another column of each.
void addThreeRows(QueryView& view)
{
	view.setSortingEnabled(false);
	view.addRecord("alpha", "/p/a.c", "10", "one");
	view.addRecord("beta", "/p/alpha.c", "20", "two");
	view.addRecord("gamma", "/p/c.c", "30", "alpha three");
}

// Exposes the function that adds a line of make to the output.
struct TMakeDlg : MakeDlg { using MakeDlg::slotShowOutput; };

// One line of make, as its front-end reports it.
struct TToken : FrontendToken
{
	explicit TToken(const QString& sData) { m_sData = sData; }
};

// Adds lines of HTML to the output of the Make window, as its front-end does.
void addOutput(MakeDlg& dlg, const QStringList& slLines)
{
	for (const QString& sLine : slLines) {
		TToken token(sLine);
		(dlg.*(&TMakeDlg::slotShowOutput))(&token);
	}
}

// Opens the menu of a tab of the Make window and chooses an entry. Returns all entries.
QStringList tabMenuTexts(MakeDlg& dlg, int nTab, const QString& sChoose)
{
	QTabBar* pBar = dlg.tabWidget2->tabBar();
	QStringList slTexts;
	QPointer<QAction> pChosen;

	emit pBar->customContextMenuRequested(pBar->tabRect(nTab).center());
	QPointer<QMenu> pMenu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
	if (!pMenu)
		return {"no menu"};

	for (QAction* pAction : pMenu->actions()) {
		slTexts << pAction->text().remove('&');
		if (slTexts.constLast() == sChoose)
			pChosen = pAction;
	}
	if (pChosen)
		pChosen->trigger();
	if (pMenu)
		pMenu->close();
	return slTexts;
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
	void filterColumns_data();
	void filterColumns();
	void filterPreview();
	void filterOnFilter();
	void filterInvalidPattern();
	void filterNewRows();
	void filterNoResults();
	void filterSingleRecord();
	void filterSelectNextPrev();
	void filterSourceRoot();
	void filterTreeRoot();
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
	void makeFilter();
	void findBarOpens();
	void findBarSearch();
	void findBarPositions();
	void findBarHighlights();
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

void TestQueryViews::filterColumns_data()
{
	QTest::addColumn<int>("clicked");
	QTest::addColumn<int>("chosen");
	QTest::addColumn<bool>("negate");
	QTest::addColumn<bool>("hideFirst");
	QTest::addColumn<QString>("text");
	QTest::addColumn<QString>("visible");

	const int nAll = QueryView::AllColumns;
	QTest::newRow("function") << 0 << 0 << false << false << "alpha" << "a.c:10";
	QTest::newRow("file") << 1 << 1 << false << false << "alpha" << "alpha.c:20";
	QTest::newRow("line") << 2 << 2 << false << false << "20" << "alpha.c:20";
	QTest::newRow("text") << 3 << 3 << false << false << "alpha" << "c.c:30";
	QTest::newRow("all") << nAll << nAll << false << false << "alpha"
		<< "a.c:10 alpha.c:20 c.c:30";
	QTest::newRow("all, one row") << nAll << nAll << false << false << "beta"
		<< "alpha.c:20";
	QTest::newRow("function, negated") << 0 << 0 << true << false << "alpha"
		<< "alpha.c:20 c.c:30";
	QTest::newRow("file, negated") << 1 << 1 << true << false << "alpha"
		<< "a.c:10 c.c:30";
	QTest::newRow("line, negated") << 2 << 2 << true << false << "20"
		<< "a.c:10 c.c:30";
	QTest::newRow("text, negated") << 3 << 3 << true << false << "alpha"
		<< "a.c:10 alpha.c:20";
	QTest::newRow("all, negated") << nAll << nAll << true << false << "beta"
		<< "a.c:10 c.c:30";
	QTest::newRow("all without a hidden column") << nAll << nAll << false << true
		<< "alpha" << "alpha.c:20 c.c:30";
	QTest::newRow("the chosen column counts") << 1 << 3 << false << false
		<< "alpha" << "c.c:30";
	QTest::newRow("all chosen") << 1 << nAll << false << false << "gamma"
		<< "c.c:30";
	QTest::newRow("beside the columns") << -1 << nAll << false << false << "two"
		<< "alpha.c:20";
}

/**
 * The filter searches the column of the dialogue; All searches the visible ones.
 */
void TestQueryViews::filterColumns()
{
	QFETCH(int, clicked);
	QFETCH(int, chosen);
	QFETCH(bool, negate);
	QFETCH(bool, hideFirst);
	QFETCH(QString, text);
	QFETCH(QString, visible);

	QueryView view;
	addThreeRows(view);
	view.setColumnHidden(0, hideFirst);
	withFilter(view, clicked, [&](SearchResultsDlg* pDlg) {
		QCOMPARE(pDlg->getColumn(),
			clicked < 0 ? QueryView::AllColumns : clicked);
		pDlg->m_pColumnCB->setCurrentIndex(chosen);
		pDlg->m_pNegateCheck->setChecked(negate);
		pDlg->m_pSearchHC->setCurrentText(text);
		pDlg->m_pOKButton->click();
	});
	QCOMPARE(visibleRows(view), visible);
	QVERIFY(view.isFiltered());
}

/**
 * The rows follow the dialogue before OK, and Cancel brings them back.
 */
void TestQueryViews::filterPreview()
{
	QueryView view;
	addThreeRows(view);
	const QString sAll = visibleRows(view);
	QSignalSpy spy(&view, &QueryView::filterChanged);

	withFilter(view, QueryView::AllColumns, [&](SearchResultsDlg* pDlg) {
		pDlg->m_pSearchHC->setCurrentText("beta");
		QCOMPARE(visibleRows(view), sAll);
		QTRY_COMPARE(visibleRows(view), QString("alpha.c:20"));
		QVERIFY(!view.isFiltered());

		// Every widget has an effect
		pDlg->m_pNegateCheck->setChecked(true);
		QTRY_COMPARE(visibleRows(view), QString("a.c:10 c.c:30"));
		pDlg->m_pNegateCheck->setChecked(false);
		pDlg->m_pSearchHC->setCurrentText("BETA");
		QTRY_COMPARE(visibleRows(view), QString());
		pDlg->m_pCaseSenCheck->setChecked(false);
		QTRY_COMPARE(visibleRows(view), QString("alpha.c:20"));
		pDlg->m_pColumnCB->setCurrentIndex(3);
		QTRY_COMPARE(visibleRows(view), QString());
		pDlg->m_pSearchHC->setCurrentText("t?o");
		QTest::qWait(200);
		QCOMPARE(visibleRows(view), QString());
		pDlg->m_pSimpRegExpRadio->setChecked(true);
		QTRY_COMPARE(visibleRows(view), QString("alpha.c:20"));

		// Without a text there is no filter, negated or not
		pDlg->m_pSearchHC->clearEditText();
		QTRY_COMPARE(visibleRows(view), sAll);
		pDlg->m_pNegateCheck->setChecked(true);
		QTest::qWait(200);
		QCOMPARE(visibleRows(view), sAll);
		pDlg->m_pNegateCheck->setChecked(false);

		pDlg->m_pSearchHC->setCurrentText("two");
		QTRY_COMPARE(visibleRows(view), QString("alpha.c:20"));
		pDlg->m_pCancelButton->click();
	});
	QCOMPARE(visibleRows(view), sAll);
	QVERIFY(!view.isFiltered());
	QCOMPARE(spy.count(), 0);

	// OK does not wait for the preview
	withFilter(view, QueryView::AllColumns, [&](SearchResultsDlg* pDlg) {
		pDlg->m_pSearchHC->setCurrentText("beta");
		pDlg->m_pOKButton->click();
	});
	QCOMPARE(visibleRows(view), QString("alpha.c:20"));
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toBool(), true);
	QTest::qWait(200);
	QCOMPARE(visibleRows(view), QString("alpha.c:20"));

	view.slotShowAll();
	QCOMPARE(visibleRows(view), sAll);
	QCOMPARE(spy.count(), 2);
	QCOMPARE(spy.at(1).at(0).toBool(), false);
	view.slotShowAll();
	QCOMPARE(spy.count(), 2);
}

/**
 * A second filter works on the rows that the first has left.
 */
void TestQueryViews::filterOnFilter()
{
	QueryView view;
	addThreeRows(view);
	QSignalSpy spy(&view, &QueryView::filterChanged);
	const auto filter = [&view](const QString& sText, bool bOK) {
		withFilter(view, QueryView::AllColumns, [&](SearchResultsDlg* pDlg) {
			pDlg->m_pSearchHC->setCurrentText(sText);
			QTest::qWait(200);
			(bOK ? pDlg->m_pOKButton : pDlg->m_pCancelButton)->click();
		});
		return visibleRows(view);
	};

	QCOMPARE(filter("0", true), QString("a.c:10 alpha.c:20 c.c:30"));
	QCOMPARE(filter("t", true), QString("alpha.c:20 c.c:30"));
	QCOMPARE(filter("beta", false), QString("alpha.c:20 c.c:30"));
	QCOMPARE(filter("one", false), QString("alpha.c:20 c.c:30"));
	QCOMPARE(filter("", true), QString("alpha.c:20 c.c:30"));
	QCOMPARE(filter("one", true), QString());
	QCOMPARE(spy.count(), 1);

	view.slotShowAll();
	QCOMPARE(visibleRows(view), QString("a.c:10 alpha.c:20 c.c:30"));
	QCOMPARE(spy.count(), 2);
}

/**
 * An invalid pattern leaves the rows of the last valid one.
 */
void TestQueryViews::filterInvalidPattern()
{
	QueryView view;
	addThreeRows(view);

	withFilter(view, QueryView::AllColumns, [&](SearchResultsDlg* pDlg) {
		pDlg->m_pRegExpRadio->setChecked(true);
		pDlg->m_pSearchHC->setCurrentText("^two$");
		QTRY_COMPARE(visibleRows(view), QString("alpha.c:20"));
		pDlg->m_pSearchHC->setCurrentText("(");
		QTest::qWait(200);
		QCOMPARE(visibleRows(view), QString("alpha.c:20"));
		QVERIFY(!pDlg->m_pOKButton->isEnabled());
		QMetaObject::invokeMethod(pDlg, "accept");
		QVERIFY(pDlg->isVisible());
		pDlg->m_pCancelButton->click();
	});
	QCOMPARE(visibleRows(view), QString("a.c:10 alpha.c:20 c.c:30"));
	QVERIFY(!view.isFiltered());
}

/**
 * Rows that are added later obey the filter and the preview; clearing the view
 * keeps the filter.
 */
void TestQueryViews::filterNewRows()
{
	QueryView view;
	HistoryView history;

	for (QueryView* pView : {&view, static_cast<QueryView*>(&history)}) {
		withFilter(*pView, 1, [&](SearchResultsDlg* pDlg) {
			pDlg->m_pSearchHC->setCurrentText("main");
			pDlg->m_pOKButton->click();
		});
		pView->addRecord("f", "/p/main.c", "1", "x");
		pView->addRecord("f", "/p/util.c", "2", "x");
		QCOMPARE(visibleRows(*pView), QString("main.c:1"));

		pView->clear();
		QVERIFY(pView->isFiltered());
		pView->addRecord("f", "/p/util.c", "3", "x");
		pView->addRecord("f", "/p/main.c", "4", "x");
		QCOMPARE(visibleRows(*pView), QString("main.c:4"));

		// The preview of another filter
		withFilter(*pView, 2, [&](SearchResultsDlg* pDlg) {
			pDlg->m_pSearchHC->setCurrentText("5");
			QTRY_COMPARE(visibleRows(*pView), QString());
			pView->addRecord("f", "/p/main.c", "5", "x");
			pView->addRecord("f", "/p/main.c", "6", "x");
			pView->addRecord("f", "/p/util.c", "5", "x");
			QCOMPARE(visibleRows(*pView), QString("main.c:5"));
			pDlg->m_pCancelButton->click();
		});
		QStringList slRows = visibleRows(*pView).split(' ');
		slRows.sort();
		QCOMPARE(slRows, (QStringList{"main.c:4", "main.c:5", "main.c:6"}));
	}

	// New query on a page
	QueryPage page;
	QueryView* pView = page.findChild<QueryView*>();
	pView->addRecord("f", "/p/util.c", "3", "x");
	withFilter(*pView, 1, [&](SearchResultsDlg* pDlg) {
		pDlg->m_pSearchHC->setCurrentText("main");
		pDlg->m_pOKButton->click();
	});
	QCOMPARE(visibleRows(*pView), QString());
	page.clear();
	QVERIFY(!pView->isFiltered());
}

/**
 * No filter hides the "No results" row, also in a page that was loaded.
 */
void TestQueryViews::filterNoResults()
{
	QueryView view;
	const auto filter = [](QueryView& v) {
		withFilter(v, QueryView::AllColumns, [&](SearchResultsDlg* pDlg) {
			pDlg->m_pSearchHC->setCurrentText("xyz");
			pDlg->m_pOKButton->click();
		});
	};

	// The filter is there first, as after Refresh
	filter(view);
	runQuery(view, QByteArray("cscope: 0 lines\n"));
	QCOMPARE(view.topLevelItemCount(), 1);
	QVERIFY(!view.topLevelItem(0)->isHidden());
	view.slotShowAll();
	filter(view);
	QVERIFY(!view.topLevelItem(0)->isHidden());

	QTemporaryDir dir;
	QString sFile;
	{
		QueryPage page;
		page.query(CscopeTool::Definition, QStringLiteral("x"), true);
		QTRY_VERIFY(!page.isRunning());
		QueryView* pView = page.findChild<QueryView*>();
		pView->clear();
		pView->queryFinished(0);
		QVERIFY(page.save(dir.path(), sFile));
	}
	QueryPage page;
	QVERIFY(page.load(dir.path(), sFile));
	QueryView* pView = page.findChild<QueryView*>();
	QCOMPARE(pView->topLevelItemCount(), 1);
	filter(*pView);
	QVERIFY(!pView->topLevelItem(0)->isHidden());
}

/**
 * A single record is not opened if a filter hides it or while the user is still
 * choosing the filter.
 */
void TestQueryViews::filterSingleRecord()
{
	const QByteArray baOne("cscope: 1 lines\n"
		"/p/util.c log_msg 7 void log_msg(void)\n");

	{
		QueryView view;
		withFilter(view, 1, [&](SearchResultsDlg* pDlg) {
			pDlg->m_pSearchHC->setCurrentText("main");
			pDlg->m_pOKButton->click();
		});
		QSignalSpy spyShow(&view, &QueryView::needToShow);
		QSignalSpy spyLine(&view, &QueryView::lineRequested);
		runQuery(view, baOne);
		QCOMPARE(view.topLevelItemCount(), 1);
		QCOMPARE(visibleRows(view), QString());
		QCOMPARE(spyLine.count(), 0);
		QCOMPARE(spyShow.count(), 1);
	}
	{
		QueryView view;
		QSignalSpy spyShow(&view, &QueryView::needToShow);
		QSignalSpy spyLine(&view, &QueryView::lineRequested);
		withFilter(view, 1, [&](SearchResultsDlg* pDlg) {
			view.addRecord("log_msg", "/p/util.c", "7", "x");
			view.queryFinished(1);
			pDlg->m_pCancelButton->click();
		});
		QCOMPARE(visibleRows(view), QString("util.c:7"));
		QCOMPARE(spyLine.count(), 0);
		QCOMPARE(spyShow.count(), 1);
	}
}

/**
 * The next and previous result are visible ones, whatever a filter hides.
 */
void TestQueryViews::filterSelectNextPrev()
{
	QueryView view;
	view.setSortingEnabled(false);
	for (int i = 1; i <= 6; i++) {
		view.addRecord("f", (i == 2 || i == 5) ? "/p/main.c" : "/p/util.c",
			QString::number(i), "x");
	}
	const auto filter = [&view](const QString& sText) {
		view.slotShowAll();
		withFilter(view, 1, [&](SearchResultsDlg* pDlg) {
			pDlg->m_pSearchHC->setCurrentText(sText);
			pDlg->m_pOKButton->click();
		});
	};
	const auto current = [&view]() { return view.currentItem()->text(2); };

	// The first row is hidden
	filter("main");
	view.setCurrentItem(nullptr);
	view.selectNext();
	QCOMPARE(current(), QString("2"));
	view.setCurrentItem(nullptr);
	view.selectPrev();
	QCOMPARE(current(), QString("2"));

	// The current row is hidden
	view.setCurrentItem(view.topLevelItem(2));
	view.selectNext();
	QCOMPARE(current(), QString("5"));
	view.setCurrentItem(view.topLevelItem(3));
	view.selectPrev();
	QCOMPARE(current(), QString("2"));

	// No visible row in this direction
	QSignalSpy spy(&view, &QueryView::lineRequested);
	view.setCurrentItem(view.topLevelItem(5));
	view.selectNext();
	QCOMPARE(current(), QString("6"));
	view.setCurrentItem(view.topLevelItem(0));
	view.selectPrev();
	QCOMPARE(current(), QString("1"));
	filter("nothing");
	view.setCurrentItem(nullptr);
	view.selectNext();
	QCOMPARE(view.currentItem(), nullptr);
	QCOMPARE(spy.count(), 0);
}

/**
 * Filters follow a new source root, as they match the shown paths.
 */
void TestQueryViews::filterSourceRoot()
{
	QueryView view;
	view.addRecord("f", "/p/src/a.c", "1", "x");
	view.addRecord("f", "/q/src/b.c", "2", "x");
	withFilter(view, 1, [&](SearchResultsDlg* pDlg) {
		pDlg->m_pRegExpRadio->setChecked(true);
		pDlg->m_pSearchHC->setCurrentText("^src/");
		pDlg->m_pOKButton->click();
	});
	QCOMPARE(visibleRows(view), QString());
	QueryView::setSourceRoot("/p");
	QCOMPARE(visibleRows(view), QString("a.c:1"));
	QueryView::setSourceRoot("/q");
	QCOMPARE(visibleRows(view), QString("b.c:2"));
}

/**
 * A new root of a tree starts without filters.
 */
void TestQueryViews::filterTreeRoot()
{
	TreeWidget tree;
	const auto filter = [&tree]() {
		withFilter(tree, 0, [&](SearchResultsDlg* pDlg) {
			pDlg->m_pSearchHC->setCurrentText("other");
			pDlg->m_pOKButton->click();
		});
		return tree.topLevelItem(0)->isHidden();
	};

	tree.setRoot("main");
	QVERIFY(filter());
	tree.setRoot("run_app");
	QVERIFY(!tree.isFiltered());
	QVERIFY(!tree.topLevelItem(0)->isHidden());

	const QJsonArray arrItems = tree.toJson();
	QVERIFY(filter());
	QVERIFY(tree.fromJson(arrItems));
	QVERIFY(!tree.topLevelItem(0)->isHidden());

	// The root of a loaded tree has no location, but is no "No results" row
	QVERIFY(filter());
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
			pDlg->m_pSearchHC->setCurrentText(sPattern);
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
 * The tab Errors and Warnings has a filter button and a menu. New errors and a new run
 * obey the filter. All skips the hidden Function column.
 */
void TestQueryViews::makeFilter()
{
	MakeDlg dlg;
	QueryView* pView = dlg.m_pErrorView;
	QTabWidget* pTabs = dlg.tabWidget2;
	auto* pButton = pTabs->tabBar()->findChild<FilterButton*>();
	QVERIFY(pButton);
	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));
	QCOMPARE(pTabs->currentWidget(), dlg.m_pOutputPage);

	pView->setSortingEnabled(false);
	pView->addRecord("warning", "/p/a.c", "1", "warning: unused");
	pView->addRecord("warning", "/p/b.c", "2", "error: missing");
	QCOMPARE(pButton->toolTip(), QString("Filter the results"));

	// A click selects the tab
	answerFilter("warning", true);
	QTest::mouseClick(pButton, Qt::LeftButton);
	QCOMPARE(pTabs->currentWidget(), dlg.m_pErrorsPage);
	QCOMPARE(visibleRows(*pView), QString("a.c:1"));
	QCOMPARE(pButton->toolTip(), QString("Remove the filter"));

	pView->addRecord("", "/p/c.c", "3", "warning: shadow");
	pView->addRecord("", "/p/d.c", "4", "error: syntax");
	QCOMPARE(visibleRows(*pView), QString("a.c:1 c.c:3"));

	// Another run
	dlg.m_pCommandHistory->setCurrentText("true");
	dlg.slotMake();
	QTRY_VERIFY(dlg.m_pMakeButton->isEnabled());
	QCOMPARE(pView->topLevelItemCount(), 0);
	QVERIFY(pView->isFiltered());
	pView->addRecord("", "/p/e.c", "5", "error: syntax");
	pView->addRecord("", "/p/f.c", "6", "warning: shadow");
	QCOMPARE(visibleRows(*pView), QString("f.c:6"));

	// The menu
	pTabs->setCurrentWidget(dlg.m_pOutputPage);
	QCOMPARE(tabMenuTexts(dlg, 1, "Show All"),
		(QStringList{"Filter...", "Show All"}));
	QCOMPARE(pTabs->currentWidget(), dlg.m_pErrorsPage);
	QCOMPARE(visibleRows(*pView), QString("e.c:5 f.c:6"));
	answerFilter("error", true);
	QCOMPARE(tabMenuTexts(dlg, 1, "Filter...").size(), 2);
	QCOMPARE(visibleRows(*pView), QString("e.c:5"));

	// Beside the tabs
	QTabBar* pBar = pTabs->tabBar();
	emit pBar->customContextMenuRequested(QPoint(pBar->width() + 50, 2));
	QVERIFY(QApplication::activePopupWidget() == nullptr);

	// Ctrl+Shift+F filters the visible rows
	dlg.activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(&dlg));
	pView->addRecord("", "/p/g.c", "7", "error: two");
	QCOMPARE(visibleRows(*pView), QString("e.c:5 g.c:7"));
	answerFilter("two", true);
	QTest::keyClick(&dlg, Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
	QCOMPARE(visibleRows(*pView), QString("g.c:7"));
	QCOMPARE(pTabs->currentWidget(), dlg.m_pErrorsPage);
	QVERIFY(dlg.m_pFindBar->isHidden());
}

/**
 * All ways to open the find bar show the output and focus the field.
 */
void TestQueryViews::findBarOpens()
{
	MakeDlg dlg;
	QTabWidget* pTabs = dlg.tabWidget2;
	FindBar* pBar = dlg.m_pFindBar;
	QTextBrowser* pOutput = dlg.m_pOutputBrowser;
	QToolButton* pButton = nullptr;
	for (auto side : {QTabBar::LeftSide, QTabBar::RightSide}) {
		if (QWidget* pHolder = pTabs->tabBar()->tabButton(0, side))
			pButton = pHolder->findChild<QToolButton*>();
	}
	QVERIFY(pButton);
	QCOMPARE(pButton->toolTip(), QString("Find text in the output"));
	QCOMPARE(QAccessible::queryAccessibleInterface(pButton)->text(QAccessible::Name),
		pButton->toolTip());
	QCOMPARE(pButton->focusPolicy(), Qt::NoFocus);
	addOutput(dlg, {"first line", "Second line", "third"});
	dlg.show();
	dlg.activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(&dlg));
	QVERIFY(pBar->isHidden());

	// Escape does nothing without the bar
	pOutput->setFocus();
	QTest::keyClick(pOutput, Qt::Key_Escape);
	QVERIFY(dlg.isVisible());

	const QList<std::pair<const char*, std::function<void()>>> listWays = {
		{"Ctrl+F", [&]() { QTest::keyClick(&dlg, Qt::Key_F, Qt::ControlModifier); }},
		{"button", [&]() { QTest::mouseClick(pButton, Qt::LeftButton); }},
		{"menu", [&]() {
			QCOMPARE(tabMenuTexts(dlg, 0, "Find..."), QStringList("Find...")); }},
		{"Ctrl+Shift+F", [&]() { QTest::keyClick(&dlg, Qt::Key_F,
			Qt::ControlModifier | Qt::ShiftModifier); }}};
	for (const auto& [szWay, open] : listWays) {
		for (QWidget* pPage : {dlg.m_pErrorsPage, dlg.m_pOutputPage}) {
			// On the errors, Ctrl+Shift+F is the filter
			if (pPage == dlg.m_pErrorsPage && !qstrcmp(szWay, "Ctrl+Shift+F"))
				continue;

			dlg.activateWindow();
			QVERIFY(QTest::qWaitForWindowActive(&dlg));
			pTabs->setCurrentWidget(pPage);
			open();
			QVERIFY2(pBar->isVisible(), szWay);
			QCOMPARE(pTabs->currentWidget(), dlg.m_pOutputPage);
			QTRY_VERIFY2(pBar->m_pFindEdit->hasFocus(), szWay);

			QTest::keyClick(pBar->m_pFindEdit, Qt::Key_Escape);
			QVERIFY2(pBar->isHidden(), szWay);
			QVERIFY(pOutput->hasFocus());
			QVERIFY(dlg.isVisible());
		}
	}

	// A selection within one line becomes the text
	const auto select = [pOutput](int nStart, int nEnd) {
		QTextCursor cursor(pOutput->document());
		cursor.setPosition(nStart);
		cursor.setPosition(nEnd, QTextCursor::KeepAnchor);
		pOutput->setTextCursor(cursor);
	};
	select(6, 10);
	pBar->openBar();
	QCOMPARE(pBar->m_pFindEdit->text(), QString("line"));
	QCOMPARE(pBar->m_pFindEdit->selectedText(), QString("line"));
	QCOMPARE(pOutput->textCursor().selectionStart(), 6);

	// Two lines do not; the text stays
	select(6, 14);
	pBar->openBar();
	QCOMPARE(pBar->m_pFindEdit->text(), QString("line"));

	// The case of the typed text stays, though the match differs
	pBar->m_pFindEdit->setText("SECOND");
	QTRY_COMPARE(pOutput->textCursor().selectedText(), QString("Second"));
	pBar->openBar();
	QCOMPARE(pBar->m_pFindEdit->text(), QString("SECOND"));

	// A text that was typed just now stays, too, though its search has not started
	pBar->m_pFindEdit->setText("line");
	pBar->openBar();
	QCOMPARE(pBar->m_pFindEdit->text(), QString("line"));
	QCOMPARE(pOutput->textCursor().selectedText(), QString("line"));
	pBar->m_pFindEdit->setText("second");
	pBar->closeBar();
	QCOMPARE(pOutput->extraSelections().size(), 0);
	pBar->openBar();
	QCOMPARE(pBar->m_pFindEdit->text(), QString("second"));
	QCOMPARE(pOutput->textCursor().selectedText(), QString("Second"));

	pBar->m_pCloseButton->click();
	QVERIFY(pBar->isHidden());
	QCOMPARE(pOutput->extraSelections().size(), 0);
}

/**
 * Finding while typing, the next and previous match, case, no match.
 */
void TestQueryViews::findBarSearch()
{
	MakeDlg dlg;
	FindBar* pBar = dlg.m_pFindBar;
	QTextBrowser* pOutput = dlg.m_pOutputBrowser;
	QLineEdit* pEdit = pBar->m_pFindEdit;
	const auto match = [pOutput]() {
		const QTextCursor cursor = pOutput->textCursor();
		return QString("%1:%2 %3").arg(cursor.block().blockNumber())
			.arg(cursor.selectionStart() - cursor.block().position())
			.arg(cursor.selectedText());
	};

	addOutput(dlg, {"cc main.c", "Main unit", "a  main", "mark"});
	dlg.show();
	dlg.activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(&dlg));
	pBar->openBar();
	QVERIFY(!pBar->m_pNextButton->isEnabled());
	QVERIFY(!pBar->m_pPrevButton->isEnabled());

	// More letters keep the match while it fits
	QTest::keyClicks(pEdit, "ma");
	QVERIFY(!pOutput->textCursor().hasSelection());
	QTRY_COMPARE(match(), QString("0:3 ma"));
	QTest::keyClicks(pEdit, "r");
	QTRY_COMPARE(match(), QString("3:0 mar"));
	QTest::keyClick(pEdit, Qt::Key_Backspace);
	QTRY_COMPARE(match(), QString("3:0 ma"));
	QTest::keyClicks(pEdit, "in");
	QTRY_COMPARE(match(), QString("0:3 main"));
	QVERIFY(pBar->m_pNextButton->isEnabled());
	QVERIFY(pBar->m_pResultLabel->isHidden());

	// Next and previous, with the buttons and the keys
	pBar->m_pNextButton->click();
	QCOMPARE(match(), QString("1:0 Main"));
	QTest::keyClick(pEdit, Qt::Key_Return);
	QCOMPARE(match(), QString("2:3 main"));
	QTest::keyClick(pEdit, Qt::Key_Enter);
	QCOMPARE(match(), QString("0:3 main"));
	pBar->m_pPrevButton->click();
	QCOMPARE(match(), QString("2:3 main"));
	QTest::keyClick(pEdit, Qt::Key_Return, Qt::ShiftModifier);
	QCOMPARE(match(), QString("1:0 Main"));
	QVERIFY(pEdit->hasFocus());

	// The current match does not fit any more
	QVERIFY(!pBar->m_pCaseCheck->isChecked());
	pBar->m_pCaseCheck->setChecked(true);
	QTRY_COMPARE(match(), QString("2:3 main"));
	QTest::keyClick(pEdit, Qt::Key_Return);
	QCOMPARE(match(), QString("0:3 main"));
	QTest::keyClick(pEdit, Qt::Key_Return);
	QCOMPARE(match(), QString("2:3 main"));

	// Nothing is selected without a match
	pEdit->setText("mainly");
	QTRY_VERIFY(pBar->m_pResultLabel->isVisible());
	QCOMPARE(pBar->m_pResultLabel->text(), QString("No matches"));
	QVERIFY(!pOutput->textCursor().hasSelection());
	QTest::keyClick(pEdit, Qt::Key_Return);
	QVERIFY(pBar->m_pResultLabel->isVisible());

	// A line with a match arrives
	addOutput(dlg, {"nothing"});
	QTest::qWait(200);
	QVERIFY(pBar->m_pResultLabel->isVisible());
	addOutput(dlg, {"mainly"});
	QTRY_VERIFY(pBar->m_pResultLabel->isHidden());

	pEdit->setText("mainly none");
	QTRY_VERIFY(pBar->m_pResultLabel->isVisible());
	pEdit->clear();
	QVERIFY(pBar->m_pResultLabel->isHidden());
	QVERIFY(!pBar->m_pNextButton->isEnabled());
	QTRY_COMPARE(pOutput->extraSelections().size(), 0);

	// Next does not wait for the search of a new text
	pEdit->setText("main");
	pBar->m_pNextButton->click();
	QCOMPARE(pOutput->textCursor().selectedText(), QString("main"));
	QVERIFY(pBar->m_pResultLabel->isHidden());

	// The bar and its text stay in the next run, which has no match at first
	dlg.m_pCommandHistory->setCurrentText("true");
	dlg.slotMake();
	QTRY_VERIFY(dlg.m_pMakeButton->isEnabled());
	QVERIFY(pBar->isVisible());
	QCOMPARE(pEdit->text(), QString("main"));
	QTRY_COMPARE(pOutput->extraSelections().size(), 0);
	QTRY_VERIFY(pBar->m_pResultLabel->isVisible());
	addOutput(dlg, {"main"});
	QTRY_COMPARE(pOutput->extraSelections().size(), 1);
	QVERIFY(pBar->m_pResultLabel->isHidden());
}

/**
 * Every match in a line is highlighted, and nothing else.
 */
void TestQueryViews::findBarPositions()
{
	MakeDlg dlg;
	FindBar* pBar = dlg.m_pFindBar;
	const auto matches = [&dlg]() {
		QStringList slMatches;
		for (const QTextEdit::ExtraSelection& sel :
			dlg.m_pOutputBrowser->extraSelections()) {
			slMatches << QString("%1:%2 %3").arg(QString::number(
				sel.cursor.blockNumber()), QString::number(
				sel.cursor.selectionStart() - sel.cursor.block().position()),
				sel.cursor.selectedText());
		}
		return slMatches;
	};

	addOutput(dlg, {"a main  Main", "mark", "mainmain"});
	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));
	pBar->openBar();
	pBar->m_pFindEdit->setText("main");
	QTRY_COMPARE(matches(),
		(QStringList{"0:2 main", "0:8 Main", "2:0 main", "2:4 main"}));
	pBar->m_pCaseCheck->setChecked(true);
	QTRY_COMPARE(matches(), (QStringList{"0:2 main", "2:0 main", "2:4 main"}));
}

/**
 * The matches are highlighted in the visible lines only, and follow scrolling, a new
 * size, new output and a new palette. New output leaves the current match alone.
 */
void TestQueryViews::findBarHighlights()
{
	MakeDlg dlg;
	FindBar* pBar = dlg.m_pFindBar;
	QTextBrowser* pOutput = dlg.m_pOutputBrowser;
	QScrollBar* pScroll = pOutput->verticalScrollBar();
	const auto lines = [pOutput]() {
		QList<int> listLines;
		for (const QTextEdit::ExtraSelection& sel : pOutput->extraSelections())
			listLines << sel.cursor.block().blockNumber();
		return listLines;
	};
	const auto visible = [pOutput]() {
		const QRect rect = pOutput->viewport()->rect();
		QList<int> listLines;
		for (int i = pOutput->cursorForPosition(rect.topLeft()).blockNumber();
			i <= pOutput->cursorForPosition(rect.bottomRight()).blockNumber(); i++)
			listLines << i;
		return listLines;
	};

	QStringList slLines;
	for (int i = 0; i < 300; i++)
		slLines << QString("<a href=\"a.c&1\">match</a> %1").arg(i);
	addOutput(dlg, slLines);
	dlg.show();
	dlg.activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(&dlg));
	pScroll->setValue(0);
	pBar->openBar();
	pBar->m_pFindEdit->setText("match");
	QCOMPARE(lines(), QList<int>());
	QTRY_COMPARE(lines(), visible());
	QVERIFY(lines().size() > 5);
	QVERIFY2(lines().size() < 100, qPrintable(QString::number(lines().size())));

	pScroll->setValue(pScroll->maximum() / 2);
	QTRY_COMPARE(lines(), visible());
	QVERIFY(lines().constFirst() > 50);
	const qsizetype nCount = lines().size();
	dlg.resize(dlg.width(), dlg.height() + 200);
	QTRY_VERIFY(visible().size() > nCount);
	QTRY_COMPARE(lines(), visible());

	// The colours follow the palette, and the links keep theirs
	const auto background = [pOutput]() {
		return pOutput->extraSelections().at(0).format.background().color();
	};
	QVERIFY(!pOutput->extraSelections().at(0).format.hasProperty(
		QTextFormat::ForegroundBrush));
	const QColor clrOld = background();
	QPalette pal = dlg.palette();
	pal.setColor(QPalette::Base, Qt::black);
	pal.setColor(QPalette::Highlight, Qt::red);
	pal.setColor(QPalette::Link, Qt::yellow);
	dlg.setPalette(pal);
	QTRY_VERIFY(background() != clrOld);
	QVERIFY(background().red() > 50 && background().green() == 0);
	QCOMPARE(pOutput->document()->begin().begin().fragment().charFormat()
		.foreground().color(), QColor(Qt::yellow));

	// Scrolled up: neither the view nor the match moves. The match is at the end of
	// the output, where QTextBrowser would make it longer
	pBar->m_pFindEdit->setText("299");
	QTRY_COMPARE(pOutput->textCursor().selectedText(), QString("299"));
	QVERIFY(pOutput->textCursor().selectionEnd() ==
		pOutput->document()->characterCount() - 1);
	pScroll->setValue(100);
	addOutput(dlg, {"299 more"});
	QCOMPARE(pScroll->value(), 100);
	QCOMPARE(pOutput->textCursor().selectedText(), QString("299"));

	// At the end: the view follows, the match stays
	pBar->m_pFindEdit->setText("more");
	QTRY_COMPARE(pOutput->textCursor().selectedText(), QString("more"));
	pScroll->setValue(pScroll->maximum());

	// Enough lines to move the match out of sight, whatever the size of the font
	const int nNew = int(visible().size()) + 10;
	QVERIFY(nNew <= slLines.size());
	addOutput(dlg, slLines.mid(0, nNew));
	QCOMPARE(pScroll->value(), pScroll->maximum());
	QCOMPARE(pOutput->textCursor().selectedText(), QString("more"));
	QTRY_COMPARE(lines(), QList<int>());
	pBar->m_pFindEdit->setText("match");
	QTRY_COMPARE(pOutput->textCursor().selectedText(), QString("match"));
	pScroll->setValue(pScroll->maximum());
	QTRY_COMPARE(lines(), visible());
	addOutput(dlg, slLines.mid(0, 3));
	QTRY_COMPARE(lines(), visible());
	QCOMPARE(lines().constLast(), int(slLines.size()) + nNew + 3);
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
