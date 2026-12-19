/*
 * tst_lists: Qt Test for the searchable lists and file views:
 * SearchList through FileList, the file tree of FileView, ProjectFilesDlg, the
 * tag list (CtagsList) and the symbol dialogue's hint list.
 *
 * Tags come from the recorded ctags output in tests/tooldata/fixtures; the hint
 * list runs tests/fixtures/fake-cscope.sh instead of cscope; the file tree
 * shows tests/tooldata/sample.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/item-views.md.
 */

#include <QAbstractFileIconProvider>
#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileSystemModel>
#include <QSortFilterProxyModel>
#include <QHeaderView>
#include <QImage>
#include <QImageReader>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QtTest>
#include <KLocalizedString>

#include "ctagscheck.h"
#include "app/historycombo.h"
#include "editor/ctagslist.h"
#include "frontends/cscopetool.h"
#include "frontends/ctagstool.h"
#include "project/filelist.h"
#include "project/fileview.h"
#include "project/imagefile.h"
#include "project/project.h"
#include "project/projectfilesdlg.h"
#include "query/symboldlg.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

const QString sSourceDir = QStringLiteral(KSCOPE_SOURCE_DIR);
const QString sTrue = QStringLiteral("/bin/true");
const QString sFakeCscope = sSourceDir +
	QStringLiteral("/tests/fixtures/fake-cscope.sh");

// Exposes the protected feeding entry point of the ctags front-end.
struct TCtags : CtagsTool { using Frontend::feedStdout; };

QByteArray readFile(const QString& sPath)
{
	QFile file(sPath);
	if (!file.open(QIODevice::ReadOnly))
		qFatal("cannot read %s", qPrintable(sPath));
	return file.readAll();
}

QStringList columnTexts(const QTreeWidget& list, int nCol)
{
	QStringList sl;

	for (int i = 0; i < list.topLevelItemCount(); i++)
		sl += list.topLevelItem(i)->text(nCol);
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

// Fills a tag list with the ctags output for the sample's src/main.c.
void loadTags(CtagsList& list)
{
	TCtags ctags;

	QObject::connect(&ctags, &Frontend::dataReady, &list,
		&CtagsList::slotDataReady);
	QObject::connect(&ctags, &Frontend::finished, &list,
		&CtagsList::slotCtagsFinished);
	ctags.run(QStringLiteral("main.c"));
	ctags.feedStdout(readFile(sSourceDir +
		QStringLiteral("/tests/tooldata/fixtures/ctags/src_main.c.out")));
	if (ctags.isRunning())
		ctags.waitForFinished(5000);
	QTRY_VERIFY(!ctags.isRunning());
	QCoreApplication::processEvents();
}

// Distinct icons, one colour each.
QList<QIcon> makeIcons(int nCount)
{
	QList<QIcon> icons;

	for (int i = 0; i < nCount; i++) {
		QPixmap pix(8, 8);
		pix.fill(QColor::fromHsv(i * 30, 255, 255));
		icons += QIcon(pix);
	}
	return icons;
}

// Gives every file the same icon, and records the files it is asked for.
class FakeIcons : public QAbstractFileIconProvider
{
public:
	explicit FakeIcons(const QIcon& icon) : m_icon(icon) {}

	using QAbstractFileIconProvider::icon;
	QIcon icon(const QFileInfo& fi) const override
	{
		m_slPaths += fi.filePath();
		return m_icon;
	}

	mutable QStringList m_slPaths;

private:
	QIcon m_icon;
};

// The icon in the first column of a file list.
QIcon typeIcon(const QTreeWidgetItem* pItem)
{
	return pItem->data(0, Qt::DecorationRole).value<QIcon>();
}

/**
 * Creates an empty file.
 * @param	dir		An existing directory
 * @param	szName	The name of the file, relative to the directory
 * @return	true if successful
 */
bool addFile(const QDir& dir, const char* szName)
{
	QFile file(dir.filePath(QLatin1String(szName)));
	return file.open(QIODevice::WriteOnly);
}

/**
 * @param	pTree	The file tree
 * @return	The names directly below its root directory, in display order
 */
QStringList treeNames(const QTreeView* pTree)
{
	const QAbstractItemModel* pModel = pTree->model();
	const QModelIndex idxRoot = pModel->index(0, 0, pTree->rootIndex());
	QStringList slNames;

	for (int i = 0; i < pModel->rowCount(idxRoot); i++)
		slNames += pModel->index(i, 0, idxRoot).data().toString();
	return slNames;
}

} // namespace

class TestLists : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void searchListFind();
	void fileListRootAndSort();
	void fileListPaths();
	void fileListRootChange();
	void fileListIcons();
	void fileListIconsPainted();
	void fileListIconsOfVisibleRows();
	void fileListSortByType();
	void fileListPrefs();
	void fileTreeRoot();
	void fileTreeHiddenRoot_data();
	void fileTreeHiddenRoot();
	void fileTreeProblems();
	void fileTreeOrder();
	void fileTreeOptions();
	void fileTreeOptionsMenu();
	void fileTreeMenu_data();
	void fileTreeMenu();
	void imageFiles_data();
	void imageFiles();
	void projectFilesRemove();
	void projectFilesFilter();
	void ctagsListFromFixture();
	void ctagsListKinds();
	void ctagsListCppFile();
	void ctagsSortRemembered();
	void symbolHints();
};

void TestLists::initTestCase()
{
	// KScope sets the availability from the checks of the tools; this test runs
	// them without a KScope
	BaseTool::setAvailable(BaseTool::Cscope, true);
	BaseTool::setAvailable(BaseTool::Ctags, true);
	BaseTool::setAvailable(BaseTool::Dot, true);

	KLocalizedString::setApplicationDomain("kscope");
	CtagsTool::setProgramPath(sTrue);
	CscopeTool::setProgramPath(sTrue);
	CscopeTool::init(QDir::tempPath(), 0);
}

void TestLists::searchListFind()
{
	FileList list;
	list.addItem(QStringLiteral("/p/src/main.c"));
	list.addItem(QStringLiteral("/p/src/util.c"));
	list.addItem(QStringLiteral("/p/include/util.h"));
	QTreeWidget* pList = list.getList();
	QLineEdit* pEdit = list.findChild<QLineEdit*>();
	QVERIFY(pEdit);
	QCOMPARE(columnTexts(*pList, 1), (QStringList { "main.c", "util.c",
		"util.h" }));

	// A prefix of the File column selects the first match
	QTest::keyClicks(pEdit, QStringLiteral("ut"));
	QCOMPARE(pList->currentItem()->text(1), QStringLiteral("util.c"));

	// Case-insensitive
	pEdit->clear();
	QTest::keyClicks(pEdit, QStringLiteral("Main"));
	QCOMPARE(pList->currentItem()->text(1), QStringLiteral("main.c"));

	// Exact matches win over prefixes, prefixes over substrings
	pEdit->setText(QStringLiteral("til.h"));
	QCOMPARE(pList->currentItem()->text(1), QStringLiteral("util.h"));
	pEdit->setText(QStringLiteral("util.c"));
	QCOMPARE(pList->currentItem()->text(1), QStringLiteral("util.c"));

	// Up/Down move between items that start with the text
	pEdit->setText(QStringLiteral("util"));
	pList->setCurrentItem(pList->topLevelItem(0));
	QTest::keyClick(pEdit, Qt::Key_Down);
	QCOMPARE(pList->currentItem()->text(1), QStringLiteral("util.c"));
	QTest::keyClick(pEdit, Qt::Key_Down);
	QCOMPARE(pList->currentItem()->text(1), QStringLiteral("util.h"));
	QTest::keyClick(pEdit, Qt::Key_Down);
	QCOMPARE(pList->currentItem()->text(1), QStringLiteral("util.h"));
	QTest::keyClick(pEdit, Qt::Key_Up);
	QCOMPARE(pList->currentItem()->text(1), QStringLiteral("util.c"));
	QTest::keyClick(pEdit, Qt::Key_Up);
	QCOMPARE(pList->currentItem()->text(1), QStringLiteral("util.c"));
	QTest::keyClick(pEdit, Qt::Key_PageUp);
	QCOMPARE(pList->currentItem()->text(1), QStringLiteral("main.c"));

	// Enter opens the current item and clears the edit box
	QSignalSpy spy(&list, &FileList::fileRequested);
	pEdit->setText(QStringLiteral("util.h"));
	QTest::keyClick(pEdit, Qt::Key_Return);
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("/p/include/util.h"));
	QCOMPARE(spy.at(0).at(1).toUInt(), 0u);
	QVERIFY(pEdit->text().isEmpty());

	// Tool-tips show the path
	QString sTip;
	QVERIFY(list.getTip(pList->topLevelItem(0), sTip));
	QCOMPARE(sTip, QStringLiteral("/p/src/main.c"));
}

void TestLists::fileListRootAndSort()
{
	QVERIFY(FileList::autoSortFiles());
	{
		// Sorted by File, paths relative to the root
		FileList list;
		list.setRoot(QStringLiteral("/p"));
		list.addItem(QStringLiteral("/p/src/b.c"));
		list.addItem(QStringLiteral("/p/a.c"));
		QCOMPARE(columnTexts(*list.getList(), 1), (QStringList { "a.c", "b.c" }));
		QCOMPARE(columnTexts(*list.getList(), 2), (QStringList { "a.c",
			"src/b.c" }));
		// The type is an icon
		QCOMPARE(columnTexts(*list.getList(), 0), (QStringList { "", "" }));
		QVERIFY(list.findFile(QStringLiteral("/p/a.c")));
		QVERIFY(!list.findFile(QStringLiteral("/p/z.c")));

		// A new root rewrites the paths
		list.setRoot(QStringLiteral("/p/src"));
		QCOMPARE(columnTexts(*list.getList(), 2), (QStringList { "/p/a.c",
			"b.c" }));
	}

	FileList::setAutoSortFiles(false);
	{
		// Project file order until a header click sorts
		FileList list;
		list.setRoot(QStringLiteral("/p"));
		list.addItem(QStringLiteral("/p/src/b.c"));
		list.addItem(QStringLiteral("/p/a.c"));
		QTreeWidget* pList = list.getList();
		QCOMPARE(columnTexts(*pList, 1), (QStringList { "b.c", "a.c" }));
		QVERIFY(!pList->isSortingEnabled());

		list.show();
		QVERIFY(QTest::qWaitForWindowExposed(&list));
		clickHeader(*pList, 1);
		QVERIFY(pList->isSortingEnabled());
		QCOMPARE(columnTexts(*pList, 1), (QStringList { "a.c", "b.c" }));
	}
	FileList::setAutoSortFiles(true);
}

/**
 * The Path column is relative to the root. The tool-tip, opening and finding a
 * file use the real path.
 */
void TestLists::fileListPaths()
{
	struct { QString sListed, sShown, sTip; } const aFiles[] = {
		{ "/p/src/a.c", "src/a.c", "/p/src/a.c" },
		{ "/p2/x.c", "/p2/x.c", "/p2/x.c" },
		{ "/x/p/y.c", "/x/p/y.c", "/x/p/y.c" },
		{ "/p/$d/z$.c", "$d/z$.c", "/p/$d/z$.c" },
		// As listed by some temporary projects
		{ "src/raw.c", "src/raw.c", "/p/src/raw.c" },
	};
	FileList list;
	QTreeWidget* pList = list.getList();
	QSignalSpy spy(&list, &FileList::fileRequested);

	list.setRoot(QStringLiteral("/p"));
	for (const auto& file : aFiles) {
		list.clear();
		list.addItem(file.sListed);
		QTreeWidgetItem* pItem = pList->topLevelItem(0);
		QCOMPARE(pItem->text(2), file.sShown);

		QString sTip;
		QVERIFY(list.getTip(pItem, sTip));
		QCOMPARE(sTip, file.sTip);
		QVERIFY(list.findFile(file.sTip));

		spy.clear();
		emit pList->itemActivated(pItem, 0);
		QCOMPARE(spy.count(), 1);
		QCOMPARE(spy.at(0).at(0).toString(), file.sListed);
	}

	// Nothing is shortened without a real root
	for (const char* szRoot : { "/", "" }) {
		FileList listAll;
		listAll.setRoot(QLatin1String(szRoot));
		listAll.addItem(QStringLiteral("/p/a.c"));
		QCOMPARE(listAll.getList()->topLevelItem(0)->text(2),
			QStringLiteral("/p/a.c"));
		QVERIFY(listAll.findFile(QStringLiteral("/p/a.c")));
	}

	// The search box finds files by name
	list.clear();
	list.addItem(QStringLiteral("/p/src/a.c"));
	list.addItem(QStringLiteral("/p/src/b.c"));
	list.findChild<QLineEdit*>()->setText(QStringLiteral("b.c"));
	QCOMPARE(pList->currentItem()->text(2), QStringLiteral("src/b.c"));
}

/**
 * A new root updates every row, whatever the order of the list, and keeps that
 * order.
 */
void TestLists::fileListRootChange()
{
	const QStringList slFiles { "/p/z.c", "/p/src/a.c", "/p/b.c", "/p/src/y.c",
		"/p/m.c" };
	const QStringList slSrc { "/p/z.c", "a.c", "/p/b.c", "y.c", "/p/m.c" };

	for (Qt::SortOrder order : { Qt::AscendingOrder, Qt::DescendingOrder }) {
		FileList list;
		QTreeWidget* pList = list.getList();
		list.setRoot(QStringLiteral("/p"));
		for (const QString& sFile : slFiles)
			list.addItem(sFile);
		pList->sortByColumn(2, order);

		list.setRoot(QStringLiteral("/p/src"));
		QStringList slExpected = slSrc;
		slExpected.sort();
		if (order == Qt::DescendingOrder)
			std::reverse(slExpected.begin(), slExpected.end());
		QCOMPARE(columnTexts(*pList, 2), slExpected);
		QVERIFY(pList->isSortingEnabled());
	}

	FileList::setAutoSortFiles(false);
	auto guard = qScopeGuard([]() { FileList::setAutoSortFiles(true); });
	FileList list;
	list.setRoot(QStringLiteral("/p"));
	for (const QString& sFile : slFiles)
		list.addItem(sFile);
	list.setRoot(QStringLiteral("/p/src"));
	QCOMPARE(columnTexts(*list.getList(), 2), slSrc);
	QVERIFY(!list.getList()->isSortingEnabled());
}

/**
 * The icon of a file is looked up once, and only when it is needed. The path is
 * absolute, also for files that are listed relative to the root.
 */
void TestLists::fileListIcons()
{
	const QStringList slFiles { "/p/a.c", "src/raw.c" };

	// The second provider has no icons, like a system without an icon theme
	for (const QIcon& icon : { makeIcons(1).first(), QIcon() }) {
		const FakeIcons icons(icon);
		FileList list;
		QTreeWidget* pList = list.getList();
		list.setIconProvider(&icons);
		list.setRoot(QStringLiteral("/p"));
		for (const QString& sFile : slFiles)
			list.addItem(sFile);
		QCOMPARE(icons.m_slPaths, QStringList());

		// Sorted by name: a.c, raw.c
		for (int i = 0; i < 2; i++) {
			QCOMPARE(typeIcon(pList->topLevelItem(0)).cacheKey(),
				icon.cacheKey());
			QCOMPARE(icons.m_slPaths, QStringList("/p/a.c"));
		}
		typeIcon(pList->topLevelItem(1));
		QCOMPARE(icons.m_slPaths, (QStringList { "/p/a.c", "/p/src/raw.c" }));

		// With a new root, a relative path is another file
		icons.m_slPaths.clear();
		list.setRoot(QStringLiteral("/q"));
		typeIcon(pList->topLevelItem(1));
		QCOMPARE(icons.m_slPaths, QStringList("/q/src/raw.c"));

		// Other columns have no icon
		QVERIFY(!pList->topLevelItem(0)->data(1, Qt::DecorationRole).isValid());

		// No provider, no icons
		list.setIconProvider(nullptr);
		QVERIFY(typeIcon(pList->topLevelItem(0)).isNull());
	}

	// The list asks the same object as the tree next to it
	FileView view;
	auto* pProxy = qobject_cast<QSortFilterProxyModel*>(
		view.m_pFileTree->model());
	QVERIFY(pProxy);
	auto* pFsModel = qobject_cast<QFileSystemModel*>(pProxy->sourceModel());
	QVERIFY(pFsModel);
	QVERIFY(view.getFileList()->iconProvider());
	QCOMPARE(view.getFileList()->iconProvider(), pFsModel->iconProvider());
}

/**
 * A shown list is painted again after a new root, even if no text changed.
 */
void TestLists::fileListIconsPainted()
{
	FileList::setAutoSortFiles(false);
	auto guard = qScopeGuard([]() { FileList::setAutoSortFiles(true); });
	const FakeIcons icons(makeIcons(1).first());
	FileList list;
	list.setIconProvider(&icons);
	list.setRoot(QStringLiteral("/p"));
	list.addItem(QStringLiteral("src/raw.c"));
	list.show();
	QVERIFY(QTest::qWaitForWindowExposed(&list));
	QTRY_COMPARE(icons.m_slPaths, QStringList("/p/src/raw.c"));

	// Let the first painting and the adjustment of the columns finish
	QTest::qWait(50);
	icons.m_slPaths.clear();
	list.setRoot(QStringLiteral("/q"));
	QCOMPARE(list.getList()->topLevelItem(0)->text(2),
		QStringLiteral("src/raw.c"));
	QTRY_COMPARE(icons.m_slPaths, QStringList("/q/src/raw.c"));
}

/**
 * Only the visible rows need icons. Fitting the columns must not ask for more,
 * as each one may read a file.
 */
void TestLists::fileListIconsOfVisibleRows()
{
	const FakeIcons icons(makeIcons(1).first());
	FileList list;
	QTreeWidget* pList = list.getList();
	list.setIconProvider(&icons);
	for (int i = 0; i < 500; i++)
		list.addItem(QStringLiteral("/p/file%1.c").arg(i));

	// Fit the columns of the hidden list
	const int nPathWidth = pList->columnWidth(2);
	QTRY_VERIFY(pList->columnWidth(2) > nPathWidth);
	QCOMPARE(icons.m_slPaths, QStringList());

	list.resize(300, 300);
	list.show();
	QVERIFY(QTest::qWaitForWindowExposed(&list));
	QTRY_VERIFY(!icons.m_slPaths.isEmpty());
	const int nRows = pList->viewport()->height() /
		pList->visualItemRect(pList->topLevelItem(0)).height() + 1;
	QVERIFY2(icons.m_slPaths.size() <= nRows,
		qPrintable(QString::number(icons.m_slPaths.size())));

	// The icon fits into its column
	QVERIFY(pList->columnWidth(0) >= pList->style()->pixelMetric(
		QStyle::PM_SmallIconSize, nullptr, pList));
}

/**
 * The column of the icons is sorted by the extensions, which it does not show.
 */
void TestLists::fileListSortByType()
{
	const QStringList slFiles { "/p/b.h", "/p/a.c", "/p/noext", "/p/c.cpp" };
	const QStringList slUp { "noext", "a.c", "c.cpp", "b.h" };
	const QStringList slDown { "b.h", "c.cpp", "a.c", "noext" };

	auto guard = qScopeGuard([]() { FileList::setAutoSortFiles(true); });
	for (bool bAutoSort : { true, false }) {
		FileList::setAutoSortFiles(bAutoSort);
		FileList list;
		QTreeWidget* pList = list.getList();
		for (const QString& sFile : slFiles)
			list.addItem(sFile);
		list.show();
		QVERIFY(QTest::qWaitForWindowExposed(&list));

		clickHeader(*pList, 0);
		QCOMPARE(columnTexts(*pList, 1), slUp);
		clickHeader(*pList, 0);
		QCOMPARE(columnTexts(*pList, 1), slDown);

		// A file that is added later gets its place
		list.addItem(QStringLiteral("/p/d.cc"));
		QCOMPARE(columnTexts(*pList, 1), (QStringList { "b.h", "c.cpp", "d.cc",
			"a.c", "noext" }));
	}
}

void TestLists::fileListPrefs()
{
	FileList::setDefaultPrefs({ Qt::red, Qt::black,
		QFont(QStringLiteral("Monospace"), 11) });
	FileList list;
	QTreeWidget* pList = list.getList();
	QCOMPARE(pList->palette().color(QPalette::Base), QColor(Qt::black));
	QCOMPARE(pList->palette().color(QPalette::Text), QColor(Qt::red));
	QCOMPARE(pList->font().pointSize(), 11);

	FileList::setDefaultPrefs({ Qt::green, Qt::white, QFont() });
	list.applyPrefs();
	QCOMPARE(pList->palette().color(QPalette::Text), QColor(Qt::green));
	FileList::setDefaultPrefs(ListPrefs());
}

void TestLists::fileTreeRoot()
{
	const QString sRoot = sSourceDir + QStringLiteral("/tests/tooldata/sample");
	FileView view;
	QTreeView* pTree = view.m_pFileTree;
	auto* pProxy = qobject_cast<QSortFilterProxyModel*>(pTree->model());
	QVERIFY(pProxy);
	auto* pFsModel = qobject_cast<QFileSystemModel*>(pProxy->sourceModel());
	QVERIFY(pFsModel);

	// Indexes move while the model sorts new rows: look them up by path
	auto idxOf = [pProxy, pFsModel](const QString& sPath) {
		return pProxy->mapFromSource(pFsModel->index(sPath));
	};
	auto childNames = [pProxy](const QModelIndex& idx) {
		QStringList sl;
		for (int i = 0; i < pProxy->rowCount(idx); i++)
			sl += pProxy->index(i, 0, idx).data().toString();
		return sl;
	};

	view.setTabIcons(makeIcons(1).at(0), makeIcons(2).at(1));
	QVERIFY(!view.m_pTabWidget->tabIcon(0).isNull());
	QVERIFY(!view.m_pTabWidget->tabIcon(1).isNull());

	// QFileSystemModel reads a directory when a shown view lays it out
	view.show();
	QVERIFY(QTest::qWaitForWindowExposed(&view));
	view.m_pTabWidget->setCurrentWidget(view.m_pFileTreePage);
	view.setRoot(sRoot);

	// The root directory is the single top node, open, with its children
	QTRY_COMPARE(childNames(pTree->rootIndex()), QStringList { "sample" });
	QCOMPARE(pTree->rootIndex(), idxOf(sRoot + "/.."));
	QTRY_VERIFY(pTree->isExpanded(idxOf(sRoot)));
	QTRY_VERIFY(childNames(idxOf(sRoot)).contains(QStringLiteral("src")));
	QTRY_VERIFY(childNames(idxOf(sRoot)).contains(QStringLiteral("include")));
	QVERIFY(!childNames(idxOf(sRoot)).contains(QStringLiteral(".gitignore")));

	// Activating a file opens it; a directory opens nothing
	// The signal is not that of the file list
	QSignalSpy spyList(&view, &FileView::fileRequested);
	QSignalSpy spy(&view, &FileView::treeFileRequested);
	emit pTree->activated(idxOf(sRoot + "/src"));
	QCOMPARE(spy.count(), 0);

	pTree->expand(idxOf(sRoot + "/src"));
	QTRY_VERIFY(childNames(idxOf(sRoot + "/src")).contains(QStringLiteral("main.c")));
	emit pTree->activated(idxOf(sRoot + "/src/main.c"));
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toString(), sRoot + QStringLiteral("/src/main.c"));
	QCOMPARE(spyList.count(), 0);

	// An empty root empties the tree
	view.setRoot(QString());
	QCOMPARE(pProxy->rowCount(pTree->rootIndex()), 0);
}

void TestLists::fileTreeHiddenRoot_data()
{
	QTest::addColumn<QString>("sRoot");
	QTest::newRow("hidden root") << ".hidden";
	QTest::newRow("below a hidden directory") << ".hidden/root";
}

/**
 * A hidden root directory stays in the tree when it changes, as .cscope does
 * while cscope writes its database.
 */
void TestLists::fileTreeHiddenRoot()
{
	QFETCH(QString, sRoot);
	QTemporaryDir dir;
	const QDir dirTop(QDir(dir.path()).canonicalPath());
	const QString sPath = dirTop.filePath(sRoot);
	QVERIFY(dirTop.mkpath(sRoot + QStringLiteral("/src")));
	QVERIFY(dirTop.mkpath(sRoot + QStringLiteral("/.private")));

	FileView view;
	QTreeView* pTree = view.m_pFileTree;
	auto* pProxy = qobject_cast<QSortFilterProxyModel*>(pTree->model());
	auto* pFsModel = qobject_cast<QFileSystemModel*>(pProxy->sourceModel());
	auto names = [](const QAbstractItemModel* pModel, const QModelIndex& idx) {
		QStringList sl;
		for (int i = 0; i < pModel->rowCount(idx); i++)
			sl += pModel->index(i, 0, idx).data().toString();
		return sl;
	};

	view.show();
	QVERIFY(QTest::qWaitForWindowExposed(&view));
	view.m_pTabWidget->setCurrentWidget(view.m_pFileTreePage);
	view.setRoot(sPath);
	const QStringList slRoot{QFileInfo(sPath).fileName()};
	QTRY_COMPARE(names(pProxy, pTree->rootIndex()), slRoot);
	const QPersistentModelIndex idxRoot = pProxy->index(0, 0,
		pTree->rootIndex());
	QTRY_COMPARE(names(pProxy, idxRoot), QStringList{"src"});

	// Change the directory. The new sibling tells when the model has read the
	// parent directory again, with the changed root.
	QVERIFY(dirTop.mkpath(sRoot + QStringLiteral("/include")));
	const QString sParent = QFileInfo(sPath).path();
	QVERIFY(QDir(sParent).mkdir(QStringLiteral("sibling")));
	QTRY_VERIFY(names(pFsModel, pFsModel->index(sParent)).contains(
		QStringLiteral("sibling")));
	QCOMPARE(names(pProxy, pTree->rootIndex()), slRoot);
	QTRY_COMPARE(names(pProxy, idxRoot), (QStringList{"include", "src"}));
	QVERIFY2(view.m_pTreeMessage->text().isEmpty(),
		qPrintable(view.m_pTreeMessage->text()));
}

/**
 * Directories are listed before files, each by name, also when they appear
 * later.
 */
void TestLists::fileTreeOrder()
{
	QTemporaryDir dir;
	const QDir dirTop(QDir(dir.path()).canonicalPath());
	QVERIFY(addFile(dirTop, "a.c"));
	QVERIFY(addFile(dirTop, "n.c"));
	QVERIFY(dirTop.mkdir(QStringLiteral("zdir")));
	QVERIFY(dirTop.mkdir(QStringLiteral("mdir")));
	// A link to a directory counts as a directory
	QVERIFY(QFile::link(dirTop.filePath(QStringLiteral("mdir")),
		dirTop.filePath(QStringLiteral("xlink"))));

	FileView view;
	QTreeView* pTree = view.m_pFileTree;
	view.show();
	QVERIFY(QTest::qWaitForWindowExposed(&view));
	view.m_pTabWidget->setCurrentWidget(view.m_pFileTreePage);
	view.setRoot(dirTop.path());
	QTRY_COMPARE(treeNames(pTree), (QStringList{"mdir", "xlink", "zdir", "a.c",
		"n.c"}));

	QVERIFY(dirTop.mkdir(QStringLiteral("ydir")));
	QVERIFY(addFile(dirTop, "b.c"));
	QTRY_COMPARE(treeNames(pTree), (QStringList{"mdir", "xlink", "ydir", "zdir",
		"a.c", "b.c", "n.c"}));
}

/**
 * Directories are listed first or mixed with the files, and hidden files are
 * shown or not. Open directories stay open when this changes.
 */
void TestLists::fileTreeOptions()
{
	QTemporaryDir dir;
	const QDir dirTop(QDir(dir.path()).canonicalPath());
	QVERIFY(dirTop.mkdir(QStringLiteral("bdir")));
	QVERIFY(dirTop.mkdir(QStringLiteral(".hdir")));
	for (const char* szName : {"a.c", "c.c", ".h.c", "bdir/x.c"})
		QVERIFY(addFile(dirTop, szName));

	FileView view;
	QTreeView* pTree = view.m_pFileTree;
	view.show();
	QVERIFY(QTest::qWaitForWindowExposed(&view));
	view.m_pTabWidget->setCurrentWidget(view.m_pFileTreePage);
	view.setRoot(dirTop.path());
	QTRY_COMPARE(treeNames(pTree), (QStringList{"bdir", "a.c", "c.c"}));

	const QAbstractItemModel* pModel = pTree->model();
	const QPersistentModelIndex idxDir = pModel->index(0, 0,
		pModel->index(0, 0, pTree->rootIndex()));
	QCOMPARE(idxDir.data().toString(), QStringLiteral("bdir"));
	pTree->expand(idxDir);
	QTRY_COMPARE(pModel->rowCount(idxDir), 1);

	view.setDirsFirst(false);
	QTRY_COMPARE(treeNames(pTree), (QStringList{"a.c", "bdir", "c.c"}));
	QVERIFY(pTree->isExpanded(idxDir));

	view.setShowHidden(true);
	QTRY_COMPARE(treeNames(pTree), (QStringList{".h.c", ".hdir", "a.c", "bdir",
		"c.c"}));
	QVERIFY(pTree->isExpanded(idxDir));

	view.setDirsFirst(true);
	QTRY_COMPARE(treeNames(pTree), (QStringList{".hdir", "bdir", ".h.c", "a.c",
		"c.c"}));
	QVERIFY(pTree->isExpanded(idxDir));

	view.setShowHidden(false);
	QTRY_COMPARE(treeNames(pTree), (QStringList{"bdir", "a.c", "c.c"}));
	QVERIFY(pTree->isExpanded(idxDir));
}

/**
 * The menu of the tree changes the options, also where it shows no file.
 */
void TestLists::fileTreeOptionsMenu()
{
	QTemporaryDir dir;
	const QDir dirTop(QDir(dir.path()).canonicalPath());
	QVERIFY(dirTop.mkdir(QStringLiteral("bdir")));
	for (const char* szName : {"a.c", ".h.c"})
		QVERIFY(addFile(dirTop, szName));

	FileView view;
	QTreeView* pTree = view.m_pFileTree;
	view.resize(300, 400);
	view.show();
	QVERIFY(QTest::qWaitForWindowExposed(&view));
	view.m_pTabWidget->setCurrentWidget(view.m_pFileTreePage);
	view.setRoot(dirTop.path());
	QTRY_COMPARE(treeNames(pTree), (QStringList{"bdir", "a.c"}));

	// Below the last row
	const QPoint pt(5, pTree->viewport()->height() - 2);
	QVERIFY(!pTree->indexAt(pt).isValid());
	emit pTree->customContextMenuRequested(pt);
	auto* pMenu = view.findChild<QMenu*>(QStringLiteral("tree_menu"));
	QVERIFY(pMenu);
	QVERIFY(pMenu->isVisible());
	pMenu->close();
	auto* pDirsFirst = pMenu->findChild<QAction*>(
		QStringLiteral("tree_dirs_first"));
	auto* pShowHidden = pMenu->findChild<QAction*>(
		QStringLiteral("tree_show_hidden"));
	QVERIFY(pDirsFirst);
	QVERIFY(pShowHidden);
	QVERIFY(pDirsFirst->isChecked());
	QVERIFY(!pShowHidden->isChecked());

	QSignalSpy spyDirs(&view, &FileView::dirsFirstChanged);
	QSignalSpy spyHidden(&view, &FileView::hiddenShownChanged);
	pDirsFirst->trigger();
	QCOMPARE(spyDirs.count(), 1);
	QCOMPARE(spyDirs.at(0).at(0).toBool(), false);
	QTRY_COMPARE(treeNames(pTree), (QStringList{"a.c", "bdir"}));
	pShowHidden->trigger();
	QCOMPARE(spyHidden.count(), 1);
	QCOMPARE(spyHidden.at(0).at(0).toBool(), true);
	QTRY_COMPARE(treeNames(pTree), (QStringList{".h.c", "a.c", "bdir"}));

	// The setters change the check marks, but report nothing
	view.setDirsFirst(true);
	view.setShowHidden(false);
	QVERIFY(pDirsFirst->isChecked());
	QVERIFY(!pShowHidden->isChecked());
	QCOMPARE(spyDirs.count(), 1);
	QCOMPARE(spyHidden.count(), 1);
}

void TestLists::fileTreeMenu_data()
{
	QTest::addColumn<QString>("sItem");
	// Whether the external editor and Update Directory can be used
	QTest::addColumn<bool>("bEnabled");
	// Object names without "tree_", with "-" in front of disabled entries
	QTest::addColumn<QStringList>("slExpected");

	QTest::newRow("file") << "main.c" << true
		<< QStringList{"ext_editor", "open_folder"};
	QTest::newRow("file, no external editor") << "main.c" << false
		<< QStringList{"-ext_editor", "open_folder"};
	QTest::newRow("image") << "logo.png" << true
		<< QStringList{"show_image", "-edit_source", "image_viewer",
			"open_folder"};
	QTest::newRow("image, no external editor") << "logo.png" << false
		<< QStringList{"show_image", "-edit_source", "image_viewer",
			"open_folder"};
	QTest::newRow("image with source") << "icon.xpm" << true
		<< QStringList{"show_image", "edit_source", "image_viewer",
			"open_folder"};
	QTest::newRow("unknown image") << "a.xcf" << true
		<< QStringList{"-show_image", "-edit_source", "image_viewer",
			"open_folder"};
	QTest::newRow("directory") << "dir" << true << QStringList{"update_dir"};
	QTest::newRow("directory, no project") << "dir" << false
		<< QStringList{"-update_dir"};
	QTest::newRow("empty area") << QString() << true << QStringList();
}

/**
 * The menu of the tree has the commands that fit to the clicked item, and each
 * one reports the path of the item.
 */
void TestLists::fileTreeMenu()
{
	QFETCH(QString, sItem);
	QFETCH(bool, bEnabled);
	QFETCH(QStringList, slExpected);
	QTemporaryDir dir;
	const QDir dirTop(QDir(dir.path()).canonicalPath());
	QVERIFY(dirTop.mkdir(QStringLiteral("dir")));
	QVERIFY(addFile(dirTop, "main.c"));
	QImage image(8, 8, QImage::Format_RGB32);
	image.fill(Qt::red);
	QVERIFY(image.save(dirTop.filePath(QStringLiteral("logo.png"))));
	QVERIFY(image.save(dirTop.filePath(QStringLiteral("icon.xpm"))));
	QFile file(dirTop.filePath(QStringLiteral("a.xcf")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	QVERIFY(file.write("gimp xcf file") > 0);
	file.close();

	FileView view;
	QTreeView* pTree = view.m_pFileTree;
	view.resize(300, 400);
	view.show();
	QVERIFY(QTest::qWaitForWindowExposed(&view));
	view.m_pTabWidget->setCurrentWidget(view.m_pFileTreePage);
	view.setExtEditorEnabled(bEnabled);
	view.setUpdateEnabled(bEnabled);
	view.setRoot(dirTop.path());
	QTRY_COMPARE(treeNames(pTree).size(), 5);

	// Open the menu on the item, or below the last row
	const int nRow = treeNames(pTree).indexOf(sItem);
	QPoint pt(5, pTree->viewport()->height() - 2);
	if (!sItem.isEmpty()) {
		QVERIFY(nRow >= 0);
		const QModelIndex idxRoot = pTree->model()->index(0, 0,
			pTree->rootIndex());
		QTRY_VERIFY(pTree->visualRect(pTree->model()->index(nRow, 0, idxRoot))
			.isValid());
		pt = pTree->visualRect(pTree->model()->index(nRow, 0, idxRoot))
			.center();
	}
	emit pTree->customContextMenuRequested(pt);
	auto* pMenu = view.findChild<QMenu*>(QStringLiteral("tree_menu"));
	QVERIFY(pMenu->isVisible());
	pMenu->close();

	QStringList slShown;
	QList<QAction*> listEnabled;
	for (QAction* pAction : pMenu->actions()) {
		if (pAction->isSeparator() || !pAction->isVisible())
			continue;

		const QString sName = pAction->objectName().mid(5);
		slShown << (pAction->isEnabled() ? sName : '-' + sName);
		if (pAction->isEnabled() && !pAction->isCheckable())
			listEnabled << pAction;
	}
	QCOMPARE(slShown, slExpected + QStringList({"dirs_first", "show_hidden"}));

	// Each command emits its own signal
	const QHash<QString, void (FileView::*)(const QString&)> hashSignals = {
		{"update_dir", &FileView::updateDirRequested},
		{"show_image", &FileView::imageRequested},
		{"edit_source", &FileView::sourceRequested},
		{"image_viewer", &FileView::imageProgramRequested},
		{"ext_editor", &FileView::extEditorRequested},
		{"open_folder", &FileView::folderRequested}};
	for (QAction* pAction : std::as_const(listEnabled)) {
		const QString sName = pAction->objectName().mid(5);
		QVERIFY2(hashSignals.contains(sName), qPrintable(sName));
		int nOthers = 0;
		QStringList slPaths;
		QObject context;
		for (auto itr = hashSignals.begin(); itr != hashSignals.end(); ++itr) {
			connect(&view, itr.value(), &context,
				[&, bOwn = itr.key() == sName](const QString& sPath) {
					if (bOwn)
						slPaths << sPath;
					else
						nOthers++;
				});
		}
		pAction->trigger();
		QCOMPARE(slPaths, QStringList{dirTop.filePath(sItem)});
		QCOMPARE(nOthers, 0);
	}
}

void TestLists::imageFiles_data()
{
	QTest::addColumn<QString>("sFile");
	// The contents; null for a picture that Qt writes
	QTest::addColumn<QByteArray>("baData");
	QTest::addColumn<bool>("bImage");
	QTest::addColumn<bool>("bSourceText");
	// 1 or 0, -1 if it is not compared
	QTest::addColumn<int>("nShow");

	const bool bSvg = QImageReader::supportedImageFormats().contains("svg");
	for (const char* szFile : {"a.png", "a.jpg", "a.bmp", "a.ppm"}) {
		QTest::newRow(szFile) << QString::fromLatin1(szFile) << QByteArray()
			<< true << false << 1;
	}
	for (const char* szFile : {"a.xpm", "a.xbm"}) {
		QTest::newRow(szFile) << QString::fromLatin1(szFile) << QByteArray()
			<< true << true << 1;
	}
	QTest::newRow("a.svg") << "a.svg" << QByteArray("<?xml version=\"1.0\"?>\n"
		"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" height=\"10\">"
		"<rect width=\"10\" height=\"10\" fill=\"red\"/></svg>\n")
		<< true << true << (bSvg ? 1 : -1);
	QTest::newRow("a.eps") << "a.eps"
		<< QByteArray("%!PS-Adobe-3.0 EPSF-3.0\n") << true << true << -1;
	// Without the zero byte at its end, the header is wrong also for the XCF
	// plugin of KDE, which may be installed
	QTest::newRow("a.xcf") << "a.xcf" << QByteArray("gimp xcf file")
		<< true << false << 0;
	QTest::newRow("empty.png") << "empty.png" << QByteArray("")
		<< true << false << 0;
	QTest::newRow("main.c") << "main.c" << QByteArray("int main;\n")
		<< false << false << -1;
	QTest::newRow("README") << "README" << QByteArray("Read me\n")
		<< false << false << -1;
	QTest::newRow("source tree") << sSourceDir +
		QStringLiteral("/src/images/32-apps-kscope.png") << QByteArray()
		<< true << false << 1;
}

/**
 * Files are images by their MIME type; some of them are also text. Qt reads
 * most of them.
 */
void TestLists::imageFiles()
{
	QFETCH(QString, sFile);
	QFETCH(QByteArray, baData);
	QFETCH(bool, bImage);
	QFETCH(bool, bSourceText);
	QFETCH(int, nShow);
	QTemporaryDir dir;
	const QString sPath = QDir(dir.path()).absoluteFilePath(sFile);

	if (!baData.isNull()) {
		QFile file(sPath);
		QVERIFY(file.open(QIODevice::WriteOnly));
		QCOMPARE(file.write(baData), baData.size());
	}
	else if (QDir::isAbsolutePath(sFile)) {
		QVERIFY(QFile::exists(sPath));
	}
	else {
		QImage image(8, 8, QImage::Format_RGB32);
		image.fill(Qt::red);
		QVERIFY(image.save(sPath));
	}

	QCOMPARE(ImageFile::isImage(sPath), bImage);
	QCOMPARE(ImageFile::isSourceText(sPath), bSourceText);
	if (nShow >= 0)
		QCOMPARE(ImageFile::canShow(sPath), nShow == 1);
	else if (!bImage)
		QVERIFY(!ImageFile::canShow(sPath));
}

/**
 * A message explains why the tree is empty.
 */
void TestLists::fileTreeProblems()
{
	QTemporaryDir dir;
	const QDir dirTop(QDir(dir.path()).canonicalPath());
	FileView view;
	QTreeView* pTree = view.m_pFileTree;
	QLabel* pMessage = view.m_pTreeMessage;
	auto rows = [pTree]() {
		return pTree->model()->rowCount(pTree->rootIndex());
	};

	view.show();
	QVERIFY(QTest::qWaitForWindowExposed(&view));
	view.m_pTabWidget->setCurrentWidget(view.m_pFileTreePage);
	QCOMPARE(pMessage->text(), QStringLiteral("No project is open."));
	QVERIFY(pMessage->isVisible());

	// A missing root, which is created later and removed again
	const QString sRoot = dirTop.filePath(QStringLiteral("root"));
	const QString sMissing = QStringLiteral(
		"The root directory of the project does not exist: ");
	view.setRoot(sRoot);
	QCOMPARE(pMessage->text(), sMissing + sRoot);
	QCOMPARE(rows(), 0);
	QVERIFY(dirTop.mkdir(QStringLiteral("root")));
	QTRY_COMPARE(pMessage->text(), QString());
	QVERIFY(!pMessage->isVisible());
	QCOMPARE(rows(), 1);
	QVERIFY(dirTop.rmdir(QStringLiteral("root")));
	QTRY_COMPARE(pMessage->text(), sMissing + sRoot);
	QCOMPARE(rows(), 0);

	// The parent directory is missing, too
	const QString sDeep = dirTop.filePath(QStringLiteral("no/such"));
	view.setRoot(sDeep);
	QCOMPARE(pMessage->text(), sMissing + sDeep);
	QCOMPARE(rows(), 0);

	// A file
	const QString sFile = dirTop.filePath(QStringLiteral("file"));
	QFile file(sFile);
	QVERIFY(file.open(QIODevice::WriteOnly));
	view.setRoot(sFile);
	QCOMPARE(pMessage->text(), QStringLiteral(
		"The root of the project is not a directory: ") + sFile);

	// No permission for the root, or for a directory above it
	const QString sLocked = dirTop.filePath(QStringLiteral("locked"));
	QVERIFY(dirTop.mkpath(QStringLiteral("locked/root")));
	QVERIFY(QFile::setPermissions(sLocked, QFileDevice::Permissions()));
	auto guard = qScopeGuard([&sLocked]() {
		QFile::setPermissions(sLocked, QFileDevice::ReadOwner |
			QFileDevice::WriteOwner | QFileDevice::ExeOwner);
	});
	if (QFileInfo(sLocked).isReadable())
		QSKIP("permissions do not apply to this user");
	view.setRoot(sLocked);
	QCOMPARE(pMessage->text(), QStringLiteral("There is no permission to read "
		"the root directory of the project: ") + sLocked);
	view.setRoot(sLocked + QStringLiteral("/root"));
	QCOMPARE(pMessage->text(), QStringLiteral("The root directory of the "
		"project cannot be reached: there is no permission to open %1.")
		.arg(sLocked));

	view.clear();
	QCOMPARE(pMessage->text(), QStringLiteral("No project is open."));
}

void TestLists::projectFilesRemove()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString sRoot = dir.path();
	const QString sProjDir = sRoot + QStringLiteral("/proj");
	ProjectBase::Options opt;
	Project proj;

	ProjectBase::getDefOptions(opt);
	opt.sSrcRootPath = sRoot;
	QVERIFY(QDir().mkpath(sProjDir));
	QVERIFY(Project::create(QStringLiteral("p"), sProjDir, opt));
	QVERIFY(proj.open(sProjDir));

	ProjectFilesDlg dlg(&proj);
	QCOMPARE(dlg.m_pFileList->headerItem()->text(0), QStringLiteral("File Path"));
	dlg.addItem(sRoot + QStringLiteral("/src/a.c"));
	dlg.addItem(sRoot + QStringLiteral("/src/util/b.c"));
	dlg.addItem(sRoot + QStringLiteral("/c.c"));

	// The directory alone (QFileDialog returns it without a trailing '/')
	dlg.removeFilesIn(sRoot + QStringLiteral("/src"), false);
	QCOMPARE(columnTexts(*dlg.m_pFileList, 0), (QStringList {
		sRoot + "/c.c", sRoot + "/src/util/b.c" }));

	// The whole tree
	dlg.removeFilesIn(sRoot + QStringLiteral("/src/"), true);
	QCOMPARE(columnTexts(*dlg.m_pFileList, 0), (QStringList { sRoot + "/c.c" }));

	// The dialogue lists its files for the project
	QString sFile;
	QVERIFY(dlg.firstItem(sFile));
	QCOMPARE(sFile, sRoot + QStringLiteral("/c.c"));
	QVERIFY(!dlg.nextItem(sFile));
}

void TestLists::projectFilesFilter()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString sProjDir = dir.path() + QStringLiteral("/proj");
	ProjectBase::Options opt;
	Project proj;

	ProjectBase::getDefOptions(opt);
	opt.sSrcRootPath = dir.path();
	QVERIFY(QDir().mkpath(sProjDir));
	QVERIFY(Project::create(QStringLiteral("p"), sProjDir, opt));
	QVERIFY(proj.open(sProjDir));

	ProjectFilesDlg dlg(&proj);
	dlg.addItem(QStringLiteral("/s/a.c"));
	dlg.addItem(QStringLiteral("/s/b.h"));
	dlg.addItem(QStringLiteral("/s/c.c"));
	dlg.m_pFileList->selectAll();

	// Non-matching rows are hidden and cannot be selected
	dlg.m_pFilterEdit->setText(QStringLiteral("*.c"));
	dlg.m_pFilterButton->click();
	QTreeWidgetItem* pHeader = dlg.m_pFileList->topLevelItem(1);
	QCOMPARE(pHeader->text(0), QStringLiteral("/s/b.h"));
	QVERIFY(pHeader->isHidden());
	QVERIFY(!pHeader->isSelected());
	QVERIFY(!(pHeader->flags() & Qt::ItemIsSelectable));
	QVERIFY(!dlg.m_pFileList->topLevelItem(0)->isHidden());
	QVERIFY(!dlg.m_pFileList->topLevelItem(2)->isHidden());
	dlg.m_pFileList->selectAll();
	QVERIFY(!pHeader->isSelected());

	// Show All restores them
	dlg.m_pShowAllButton->click();
	QVERIFY(!pHeader->isHidden());
	QVERIFY(pHeader->flags() & Qt::ItemIsSelectable);
}

void TestLists::ctagsListFromFixture()
{
	const QList<QIcon> icons = makeIcons(11);
	CtagsList::setTypeIcons(icons);
	CtagsList list;
	QTreeWidget* pList = list.getList();

	loadTags(list);

	// One row per tag; sorted by Name, ascending (the default)
	QCOMPARE(pList->topLevelItemCount(), 7);
	QCOMPARE(pList->headerItem()->text(0), QStringLiteral("Name"));
	QCOMPARE(pList->headerItem()->text(1), QStringLiteral("Line"));
	QCOMPARE(pList->headerItem()->text(2), QStringLiteral("Type"));
	QCOMPARE(pList->sortColumn(), 0);
	QCOMPARE(pList->header()->sortIndicatorOrder(), Qt::AscendingOrder);
	QStringList slNames = columnTexts(*pList, 0);
	QStringList slSorted = slNames;
	std::sort(slSorted.begin(), slSorted.end(),
		[](const QString& a, const QString& b) {
			return QString::localeAwareCompare(a, b) < 0;
		});
	QCOMPARE(slNames, slSorted);

	// Types and icons
	QList<QTreeWidgetItem*> found = pList->findItems(QStringLiteral("run_app"),
		Qt::MatchExactly, 0);
	QCOMPARE(found.size(), 1);
	QCOMPARE(found.at(0)->text(1), QStringLiteral("19"));
	QCOMPARE(found.at(0)->text(2), QStringLiteral("Function"));
	QCOMPARE(found.at(0)->icon(0).cacheKey(),
		icons.at(CtagsList::Function).cacheKey());
	found = pList->findItems(QStringLiteral("stdio.h"), Qt::MatchExactly, 0);
	QCOMPARE(found.at(0)->text(2), QStringLiteral("Include"));
	QCOMPARE(found.at(0)->icon(0).cacheKey(),
		icons.at(CtagsList::Include).cacheKey());

	// The tag at or before a line becomes current
	list.gotoLine(20);
	QCOMPARE(pList->currentItem()->text(0), QStringLiteral("run_app"));
	list.gotoLine(34);
	QCOMPARE(pList->currentItem()->text(0), QStringLiteral("main"));
	list.gotoLine(6);
	QCOMPARE(pList->currentItem()->text(0), QStringLiteral("util.h"));

	// Selecting a tag requests its line
	QSignalSpy spy(&list, &CtagsList::lineRequested);
	emit pList->itemActivated(found.at(0), 0);
	QCOMPARE(spy.count(), 1);
	QCOMPARE(spy.at(0).at(0).toUInt(), 2u);

	CtagsList::setTypeIcons({});
}

// The kinds of Universal Ctags for C and C++ and the label kind of the default
// command have names; other kinds show as unknown
void TestLists::ctagsListKinds()
{
	const QList<QIcon> icons = makeIcons(11);
	CtagsList::setTypeIcons(icons);
	CtagsList list;
	TCtags ctags;

	QObject::connect(&ctags, &Frontend::dataReady, &list,
		&CtagsList::slotDataReady);
	QObject::connect(&ctags, &Frontend::finished, &list,
		&CtagsList::slotCtagsFinished);
	ctags.run(QStringLiteral("shape.cpp"));
	ctags.feedStdout("geo\tshape.h\t3;\"\tn\n"
		"Shape\tshape.h\t4;\"\tc\tnamespace:geo\n"
		"value\tshape.h\t9;\"\tu\tnamespace:geo\n"
		"done\tshape.h\t12;\"\tb\n"
		"size\tshape.h\t14;\"\tz\n");
	if (ctags.isRunning())
		ctags.waitForFinished(5000);
	QTRY_VERIFY(!ctags.isRunning());
	QCoreApplication::processEvents();

	QTreeWidget* pList = list.getList();
	QCOMPARE(pList->topLevelItemCount(), 5);
	const QList<std::pair<QString, QString>> types = {
		{QStringLiteral("geo"), QStringLiteral("Namespace")},
		{QStringLiteral("Shape"), QStringLiteral("Class")},
		{QStringLiteral("value"), QStringLiteral("Union")},
		{QStringLiteral("done"), QStringLiteral("Label")},
		{QStringLiteral("size"), QStringLiteral("Unknown")}};
	for (const auto& type : types) {
		QList<QTreeWidgetItem*> found = pList->findItems(type.first,
			Qt::MatchExactly, 0);
		QCOMPARE(found.size(), 1);
		QCOMPARE(found.at(0)->text(2), type.second);
	}
	QList<QTreeWidgetItem*> found = pList->findItems(QStringLiteral("done"),
		Qt::MatchExactly, 0);
	QCOMPARE(found.at(0)->icon(0).cacheKey(),
		icons.at(CtagsList::Label).cacheKey());

	CtagsList::setTypeIcons({});
}

// The installed ctags with the default command: the classes and namespaces of
// a C++ file have names in the tag list
void TestLists::ctagsListCppFile()
{
	const QString sCtags = findSupportedCtags();
	if (sCtags.isEmpty())
		QSKIP("Exuberant or Universal Ctags not installed");

	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString sFile = dir.path() + QStringLiteral("/shape.h");
	QFile file(sFile);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write("#include <string>\n"
		"namespace geo {\n"
		"class Shape {\n"
		"public:\n"
		"\tstd::string name() const { return m_name; }\n"
		"private:\n"
		"\tstd::string m_name;\n"
		"};\n"
		"}\n");
	file.close();

	CtagsTool::setProgramPath(sCtags);
	CtagsTool::setExtraArgs(QStringLiteral(DEF_CTAGS_COMMAND));
	auto restore = qScopeGuard([] {
		CtagsTool::setProgramPath(sTrue);
		CtagsTool::setExtraArgs(QString());
	});
	CtagsList list;
	CtagsTool ctags;
	QObject::connect(&ctags, &Frontend::dataReady, &list,
		&CtagsList::slotDataReady);
	QObject::connect(&ctags, &Frontend::finished, &list,
		&CtagsList::slotCtagsFinished);
	QVERIFY(ctags.run(sFile));
	QTRY_VERIFY(!ctags.isRunning());
	QCoreApplication::processEvents();

	QTreeWidget* pList = list.getList();
	const QList<std::pair<QString, QString>> types = {
		{QStringLiteral("string"), QStringLiteral("Include")},
		{QStringLiteral("geo"), QStringLiteral("Namespace")},
		{QStringLiteral("Shape"), QStringLiteral("Class")},
		{QStringLiteral("name"), QStringLiteral("Function")},
		{QStringLiteral("m_name"), QStringLiteral("Member")}};
	for (const auto& type : types) {
		QList<QTreeWidgetItem*> found = pList->findItems(type.first,
			Qt::MatchExactly, 0);
		QVERIFY2(found.size() == 1, qPrintable(type.first));
		QCOMPARE(found.at(0)->text(2), type.second);
	}
	QVERIFY(pList->findItems(QStringLiteral("Unknown"), Qt::MatchExactly,
		2).isEmpty());
}

void TestLists::ctagsSortRemembered()
{
	CtagsList::setDefaultSortOrder(1, Qt::DescendingOrder);
	{
		// Line sorts numerically
		CtagsList list;
		loadTags(list);
		QCOMPARE(columnTexts(*list.getList(), 1), (QStringList { "34", "19", "7",
			"5", "4", "3", "2" }));

		// A click on Type reports the new order
		QSignalSpy spy(&list, &CtagsList::sortOrderChanged);
		list.show();
		QVERIFY(QTest::qWaitForWindowExposed(&list));
		clickHeader(*list.getList(), 2);
		QCOMPARE(spy.count(), 1);
		QCOMPARE(spy.at(0).at(0).toInt(), 2);
		QCOMPARE(spy.at(0).at(1).value<Qt::SortOrder>(), Qt::AscendingOrder);
	}
	{
		// Lists created afterwards use it
		CtagsList list;
		QCOMPARE(list.getList()->sortColumn(), 2);
		QCOMPARE(list.getList()->header()->sortIndicatorOrder(),
			Qt::AscendingOrder);
	}
	CtagsList::setDefaultSortOrder(0, Qt::AscendingOrder);
}

void TestLists::symbolHints()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString sLog = dir.filePath(QStringLiteral("queries.log"));
	auto queryCount = [&sLog]() {
		QFile log(sLog);
		if (!log.open(QIODevice::ReadOnly))
			return 0;
		return (int)log.readAll().count('\n');
	};

	CscopeTool::setProgramPath(sFakeCscope);
	qputenv("KSCOPE_FAKE_CSCOPE_LOG", sLog.toLocal8Bit());
	qputenv("KSCOPE_FAKE_CSCOPE_OUT", (sSourceDir +
		"/tests/tooldata/fixtures/cscope/query-L0-log_msg.out").toLocal8Bit());
	{
		SymbolDlg dlg;
		dlg.m_pSymbolHC->setCurrentText(QStringLiteral("log"));
		QVERIFY(dlg.m_pBeginWithRadio->isChecked());
		dlg.m_pHintButton->click();

		// Eight records, one distinct symbol
		QTRY_COMPARE(dlg.m_pHintList->topLevelItemCount(), 1);
		QTRY_COMPARE(queryCount(), 1);
		QTest::qWait(200);
		QCOMPARE(dlg.m_pHintList->topLevelItemCount(), 1);
		QCOMPARE(dlg.m_pHintList->topLevelItem(0)->text(0),
			QStringLiteral("log_msg"));

		// Selecting a hint copies it to the symbol box
		dlg.m_pHintList->setCurrentItem(dlg.m_pHintList->topLevelItem(0));
		QCOMPARE(dlg.m_pSymbolHC->currentText(), QStringLiteral("log_msg"));

		// Another query clears the list first (no current item)
		dlg.m_pHintButton->click();
		QTRY_COMPARE(queryCount(), 2);
		QTRY_COMPARE(dlg.m_pHintList->topLevelItemCount(), 1);
		QTest::qWait(200);
		QCOMPARE(dlg.m_pHintList->topLevelItemCount(), 1);
	}
	qunsetenv("KSCOPE_FAKE_CSCOPE_LOG");
	CscopeTool::setProgramPath(sTrue);
}

QTEST_MAIN(TestLists)
#include "tst_lists.moc"
