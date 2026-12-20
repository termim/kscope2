/*
 * tst_classtree: Qt Test for the window with the hierarchy of a class:
 * ClassTreeDlg with its views and saved files, and CallTreeManager with both kinds of
 * windows.
 *
 * The queries read the recorded class data of tests/tooldata/classes; some lines of
 * the test are added for classes that inherit from each other.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/call-graph.md.
 */

#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QtTest>
#include <KLocalizedString>

#include "calltree/calltreedlg.h"
#include "calltree/calltreemanager.h"
#include "calltree/classtreedlg.h"
#include "calltree/treewidget.h"
#include "frontends/classindex.h"
#include "frontends/ctagstool.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

bool writeFile(const QString& sPath, const QByteArray& ba)
{
	QFile file(sPath);
	return file.open(QIODevice::WriteOnly) && file.write(ba) == ba.size();
}

QByteArray readFile(const QString& sPath)
{
	QFile file(sPath);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// The names of the children of an item, sorted.
QStringList childNames(const QTreeWidgetItem* pItem)
{
	QStringList sl;

	for (int i = 0; i < pItem->childCount(); i++)
		sl << pItem->child(i)->text(0);
	sl.sort();
	return sl;
}

// The child of an item with a name.
QTreeWidgetItem* childOf(QTreeWidgetItem* pItem, const QString& sName)
{
	for (int i = 0; i < pItem->childCount(); i++) {
		if (pItem->child(i)->text(0) == sName)
			return pItem->child(i);
	}

	qFatal("no child %s", qPrintable(sName));
	return nullptr;
}

// Opens an item, as the user does, and waits for its query.
QStringList expand(QTreeWidgetItem* pItem)
{
	pItem->setExpanded(false);
	pItem->setExpanded(true);
	if (!QTest::qWaitFor([pItem]() { return pItem->treeWidget()->isEnabled(); }))
		qFatal("the query does not end");
	return childNames(pItem);
}

bool hasMarker(const QTreeWidgetItem* pItem)
{
	return pItem->childIndicatorPolicy() == QTreeWidgetItem::ShowIndicator;
}

} // namespace

class TestClassTree : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void init();
	void cleanupTestCase();
	void children();
	void parents();
	void sameLastName();
	void caseIgnored();
	void outside();
	void circle();
	void noResult();
	void notReady();
	void lineRequested();
	void saveLoad();
	void loadKeepsUnknownLevels();
	void loadBad_data();
	void loadBad();
	void managerSeparatesKinds();
	void closeDeletesFile();

private:
	QTemporaryDir m_dir;
	int m_nRefused = 0;
	QByteArray m_baData;

	QTreeWidgetItem* shownRoot(ClassTreeDlg& dlg, const QString& sClass,
		ClassTreeDlg::View view);
};

void TestClassTree::initTestCase()
{
	KLocalizedString::setApplicationDomain("kscope2");
	QVERIFY(m_dir.isValid());
	m_baData = readFile(QStringLiteral(KSCOPE_SOURCE_DIR
		"/tests/tooldata/fixtures/classes/cpp.out"));
	QVERIFY(!m_baData.isEmpty());
	m_baData += "Snake\tring.h\t/^class Snake : public Ring {};$/;\"\tkind:class\t"
		"line:1\tlanguage:C++\tinherits:Ring\tend:1\n"
		"Ring\tring.h\t/^class Ring : public Snake {};$/;\"\tkind:class\t"
		"line:2\tlanguage:C++\tinherits:Snake\tend:2\n";

	BaseTool::setAvailable(BaseTool::Ctags, true);
	CtagsTool::setClassData(true);
	ClassIndex::setProject(m_dir.path(), false);
	ClassIndex::setNotReadyHandler([this](ClassIndex::Status) { m_nRefused++; });
}

void TestClassTree::init()
{
	QVERIFY(writeFile(ClassIndex::filePath(), m_baData));
	m_nRefused = 0;
}

void TestClassTree::cleanupTestCase()
{
	ClassIndex::setNotReadyHandler(nullptr);
	ClassIndex::setProject(QString(), false);
}

/**
 * Shows a new window, chooses a view and waits for its query.
 * @param	dlg		The window
 * @param	sClass	The root
 * @param	view	The view
 * @return	The root item of the view
 */
QTreeWidgetItem* TestClassTree::shownRoot(ClassTreeDlg& dlg, const QString& sClass,
	ClassTreeDlg::View view)
{
	TreeWidget* pTree = view == ClassTreeDlg::Parents ? dlg.m_pParentsWidget :
		dlg.m_pChildrenWidget;

	dlg.setRoot(sClass);
	dlg.show();
	if (view == ClassTreeDlg::Parents)
		dlg.m_pParentsButton->click();
	if (!QTest::qWaitFor([&dlg]() {
		return dlg.m_pChildrenWidget->isEnabled() &&
			dlg.m_pParentsWidget->isEnabled();
	})) {
		qFatal("the query does not end");
	}

	return pTree->topLevelItem(0);
}

/**
 * The children come first; each level is queried when it is opened.
 */
void TestClassTree::children()
{
	ClassTreeDlg dlg;
	QTreeWidgetItem* pRoot = shownRoot(dlg, "Animal", ClassTreeDlg::Children);

	QCOMPARE(dlg.windowTitle(), QStringLiteral("Children of Animal"));
	QVERIFY(dlg.m_pChildrenButton->isChecked());
	QCOMPARE(dlg.m_pStack->currentIndex(), int(ClassTreeDlg::Children));
	QCOMPARE(dlg.m_pChildrenWidget->headerItem()->text(0), QStringLiteral("Class"));
	QCOMPARE(pRoot->text(0), QStringLiteral("Animal"));
	QVERIFY(pRoot->isExpanded());
	QCOMPARE(childNames(pRoot), (QStringList { "Sheep", "zoo::Dog" }));
	QCOMPARE(dlg.m_pParentsWidget->topLevelItem(0)->childCount(), 0);

	QTreeWidgetItem* pDog = childOf(pRoot, "zoo::Dog");
	QCOMPARE(pDog->text(1), m_dir.filePath("zoo.h"));
	QCOMPARE(pDog->text(2), QStringLiteral("68"));
	QVERIFY(hasMarker(pDog));
	QCOMPARE(pDog->childCount(), 0);
	QCOMPARE(expand(pDog), QStringList { "zoo::Puppy" });
	QCOMPARE(expand(pDog->child(0)), QStringList());
	QVERIFY(!hasMarker(pDog->child(0)));

	// An opened level is not queried again
	QCOMPARE(expand(pDog), QStringList { "zoo::Puppy" });
	QCOMPARE(m_nRefused, 0);
}

/**
 * The second view has the parents, in several levels.
 */
void TestClassTree::parents()
{
	ClassTreeDlg dlg;
	QTreeWidgetItem* pRoot = shownRoot(dlg, "Puppy", ClassTreeDlg::Parents);

	QCOMPARE(dlg.windowTitle(), QStringLiteral("Parents of Puppy"));
	QCOMPARE(dlg.m_pStack->currentIndex(), int(ClassTreeDlg::Parents));
	QCOMPARE(dlg.m_pParentsWidget->headerItem()->text(0), QStringLiteral("Class"));
	QCOMPARE(childNames(pRoot), QStringList { "zoo::Dog" });
	QCOMPARE(expand(pRoot->child(0)),
		(QStringList { "Dog", "zoo::Animal", "zoo::Walker" }));

	dlg.m_pChildrenButton->click();
	QCOMPARE(dlg.windowTitle(), QStringLiteral("Children of Puppy"));
	QCOMPARE(dlg.m_pStack->currentIndex(), int(ClassTreeDlg::Children));
}

/**
 * The root finds all classes with the last name. A node stands for one class: the
 * global Dog has no parents, although zoo::Dog has, and the "::" is not shown. That
 * is still so after the tree was restored.
 */
void TestClassTree::sameLastName()
{
	ClassTreeDlg dlg;
	QTreeWidgetItem* pRoot = shownRoot(dlg, "Dog", ClassTreeDlg::Children);
	QCOMPARE(childNames(pRoot), (QStringList { "Poodle", "zoo::Dog", "zoo::Puppy" }));
	QCOMPARE(expand(childOf(pRoot, "zoo::Dog")), QStringList { "zoo::Puppy" });

	ClassTreeDlg dlgParents;
	pRoot = shownRoot(dlgParents, "Poodle", ClassTreeDlg::Parents);
	QCOMPARE(childNames(pRoot), QStringList { "Dog" });
	QVERIFY(dlgParents.store(m_dir.path()));
	QCOMPARE(expand(pRoot->child(0)), QStringList());

	ClassTreeDlg dlgLoaded;
	QVERIFY(dlgLoaded.load(m_dir.path(), dlgParents.getFileName()));
	dlgLoaded.show();
	pRoot = dlgLoaded.m_pParentsWidget->topLevelItem(0);
	QCOMPARE(childNames(pRoot), QStringList { "Dog" });
	QVERIFY(hasMarker(pRoot->child(0)));
	QCOMPARE(expand(pRoot->child(0)), QStringList());
	QVERIFY(!hasMarker(pRoot->child(0)));

	// The user can ask for exactly one class, too
	ClassTreeDlg dlgExact;
	pRoot = shownRoot(dlgExact, "::Dog", ClassTreeDlg::Children);
	QCOMPARE(childNames(pRoot), (QStringList { "Poodle", "zoo::Dog" }));
}

/**
 * The case can be ignored for the root, also after the window was restored. The
 * levels below have exact names.
 */
void TestClassTree::caseIgnored()
{
	ClassTreeDlg dlgExact;
	QCOMPARE(shownRoot(dlgExact, "ANIMAL", ClassTreeDlg::Children)->childCount(), 0);

	ClassTreeDlg dlgNew;
	dlgNew.setRoot(QStringLiteral("ANIMAL"), false);
	QVERIFY(dlgNew.store(m_dir.path()));

	ClassTreeDlg dlg;
	QVERIFY(dlg.load(m_dir.path(), dlgNew.getFileName()));
	dlg.show();
	QTreeWidgetItem* pRoot = dlg.m_pChildrenWidget->topLevelItem(0);
	QCOMPARE(expand(pRoot), (QStringList { "Sheep", "zoo::Dog" }));
	QCOMPARE(expand(childOf(pRoot, "zoo::Dog")), QStringList { "zoo::Puppy" });
	QCOMPARE(expand(dlg.m_pParentsWidget->topLevelItem(0)), QStringList { "QObject" });
}

/**
 * A parent outside of the project is shown at the class that names it, and has no
 * parents. As the root, it has its children.
 */
void TestClassTree::outside()
{
	ClassTreeDlg dlg;
	QTreeWidgetItem* pRoot = shownRoot(dlg, "Animal", ClassTreeDlg::Parents);
	QCOMPARE(childNames(pRoot), QStringList { "QObject" });
	QCOMPARE(pRoot->child(0)->text(2), QStringLiteral("24"));
	QCOMPARE(expand(pRoot->child(0)), QStringList());

	ClassTreeDlg dlgRoot;
	pRoot = shownRoot(dlgRoot, "QObject", ClassTreeDlg::Children);
	QCOMPARE(childNames(pRoot), QStringList { "zoo::Animal" });
}

/**
 * Classes that inherit from each other give a tree without an end, but only as deep
 * as the user opens it.
 */
void TestClassTree::circle()
{
	for (const ClassTreeDlg::View view : { ClassTreeDlg::Children,
		ClassTreeDlg::Parents }) {
		ClassTreeDlg dlg;
		QTreeWidgetItem* pItem = shownRoot(dlg, "Snake", view);
		QCOMPARE(childNames(pItem), QStringList { "Ring" });
		for (int i = 0; i < 4; i++) {
			pItem = pItem->child(0);
			QCOMPARE(pItem->childCount(), 0);
			QCOMPARE(expand(pItem), QStringList { i % 2 ? "Ring" : "Snake" });
		}
		QCOMPARE(pItem->child(0)->childCount(), 0);
	}
}

/**
 * A class without children, or one that does not exist, loses its marker.
 */
void TestClassTree::noResult()
{
	ClassTreeDlg dlg;
	const QTreeWidgetItem* pRoot = shownRoot(dlg, "NoSuchClass",
		ClassTreeDlg::Children);

	QCOMPARE(pRoot->childCount(), 0);
	QVERIFY(!hasMarker(pRoot));
	QCOMPARE(dlg.m_pChildrenWidget->topLevelItemCount(), 1);
	QCOMPARE(m_nRefused, 0);
}

/**
 * Without class data, the node stays as it is, and can be opened later.
 */
void TestClassTree::notReady()
{
	ClassTreeDlg dlg;
	QTreeWidgetItem* pRoot = shownRoot(dlg, "Animal", ClassTreeDlg::Children);
	QTreeWidgetItem* pDog = childOf(pRoot, "zoo::Dog");

	QVERIFY(QFile::remove(ClassIndex::filePath()));
	QCOMPARE(expand(pDog), QStringList());
	QCOMPARE(m_nRefused, 1);
	QVERIFY(hasMarker(pDog));

	QVERIFY(writeFile(ClassIndex::filePath(), m_baData));
	QCOMPARE(expand(pDog), QStringList { "zoo::Puppy" });
	QCOMPARE(m_nRefused, 1);
}

/**
 * Return on a class asks the owner to show its line; the root has none.
 */
void TestClassTree::lineRequested()
{
	CallTreeManager mgr(nullptr);
	QSignalSpy spy(&mgr, &CallTreeManager::lineRequested);
	ClassTreeDlg* pDlg = mgr.addClassDialog();
	QTreeWidgetItem* pRoot = shownRoot(*pDlg, "Walker", ClassTreeDlg::Children);

	pDlg->m_pChildrenWidget->slotRecordSelected(pRoot);
	QCOMPARE(spy.size(), 0);
	pDlg->m_pChildrenWidget->slotRecordSelected(childOf(pRoot, "zoo::Register"));
	QCOMPARE(spy.size(), 1);
	QCOMPARE(spy.at(0), (QVariantList { m_dir.filePath("zoo.h"), 86u }));
}

/**
 * The file has both trees and the view; the same window comes back, without any
 * query.
 */
void TestClassTree::saveLoad()
{
	QString sFile;
	{
		ClassTreeDlg dlg;
		QTreeWidgetItem* pRoot = shownRoot(dlg, "zoo::Puppy",
			ClassTreeDlg::Parents);
		expand(pRoot->child(0));
		QVERIFY(dlg.getFileName().isEmpty());
		QVERIFY(dlg.store(m_dir.path()));
		sFile = dlg.getFileName();
		QCOMPARE(sFile, QStringLiteral("zoo__Puppy1"));
	}

	const QJsonObject obj = QJsonDocument::fromJson(
		readFile(m_dir.filePath(sFile))).object();
	QCOMPARE(obj.keys(), (QStringList { "caseSensitive", "children", "format",
		"parents", "version", "view" }));
	QCOMPARE(obj["caseSensitive"].toBool(), true);
	QCOMPARE(obj["format"].toString(), QStringLiteral("kscope-classtree"));
	QCOMPARE(obj["version"].toInt(), 1);
	QCOMPARE(obj["view"].toInt(), 1);
	QCOMPARE(obj["children"].toArray().size(), 1);
	QCOMPARE(obj["parents"].toArray().size(), 5);
	QCOMPARE(obj["parents"].toArray().at(1).toObject()["function"].toString(),
		QStringLiteral("zoo::Dog"));

	QVERIFY(QFile::remove(ClassIndex::filePath()));
	ClassTreeDlg dlg;
	QVERIFY(dlg.load(m_dir.path(), sFile));
	dlg.show();
	QCOMPARE(dlg.windowTitle(), QStringLiteral("Parents of zoo::Puppy"));
	QVERIFY(dlg.m_pParentsButton->isChecked());
	QCOMPARE(dlg.m_pStack->currentIndex(), 1);
	QCOMPARE(dlg.m_pParentsWidget->headerItem()->text(0), QStringLiteral("Class"));
	const QTreeWidgetItem* pRoot = dlg.m_pParentsWidget->topLevelItem(0);
	QVERIFY(pRoot->isExpanded());
	QCOMPARE(childNames(pRoot->child(0)),
		(QStringList { "Dog", "zoo::Animal", "zoo::Walker" }));
	QCOMPARE(m_nRefused, 0);

	// The same file again
	QVERIFY(dlg.store(m_dir.path()));
	QCOMPARE(dlg.getFileName(), sFile);
	QVERIFY(QFile::remove(m_dir.filePath(sFile)));
}

/**
 * A window that was saved before its query ended shows no message when it is
 * restored without class data. The user can still open the root.
 */
void TestClassTree::loadKeepsUnknownLevels()
{
	ClassTreeDlg dlgNew;
	dlgNew.setRoot(QStringLiteral("Walker"));
	QVERIFY(dlgNew.store(m_dir.path()));

	QVERIFY(QFile::remove(ClassIndex::filePath()));
	ClassTreeDlg dlg;
	QVERIFY(dlg.load(m_dir.path(), dlgNew.getFileName()));
	dlg.show();
	QCOMPARE(m_nRefused, 0);

	QVERIFY(writeFile(ClassIndex::filePath(), m_baData));
	QCOMPARE(expand(dlg.m_pChildrenWidget->topLevelItem(0)),
		(QStringList { "zoo::Dog", "zoo::Register" }));
}

void TestClassTree::loadBad_data()
{
	QTest::addColumn<QByteArray>("baFile");
	QTest::addColumn<QString>("sWarning");
	const QByteArray baHeader("{\"format\":\"kscope-classtree\",\"version\":1");
	const QByteArray baRoot("[{\"level\":0,\"function\":\"A\"}]");

	QTest::newRow("no trees") << baHeader + "}" << "bad contents";
	QTest::newRow("one tree") << baHeader + ",\"children\":" + baRoot + "}"
		<< "bad contents";
	QTest::newRow("empty trees") << baHeader + ",\"children\":[],\"parents\":[]}"
		<< "bad contents";
	QTest::newRow("bad level") << baHeader + ",\"children\":[{\"level\":1}],"
		"\"parents\":" + baRoot + "}" << "bad contents";
	QTest::newRow("no list") << baHeader + ",\"children\":1,\"parents\":" + baRoot +
		"}" << "bad contents";
	QTest::newRow("call tree") << QByteArray("{\"format\":\"kscope-calltree\","
		"\"version\":1,\"called\":[],\"calling\":[],\"graph\":{}}") << "format";
	QTest::newRow("no JSON") << QByteArray("VERSION=5\n") << "not a JSON object";
}

/**
 * Files that are damaged or of the other kind are refused, and stay.
 */
void TestClassTree::loadBad()
{
	QFETCH(QByteArray, baFile);
	QFETCH(QString, sWarning);
	const QString sPath = m_dir.filePath("bad1");
	CallTreeManager mgr(nullptr);

	QVERIFY(writeFile(sPath, baFile));
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression(sWarning));
	QCOMPARE(mgr.loadClassDialogs(m_dir.path(), { "bad1", "missing1" }),
		QStringList { "bad1" });
	QCOMPARE(readFile(sPath), baFile);
	QStringList slFiles;
	mgr.saveClassDialogs(m_dir.path(), slFiles);
	QCOMPARE(slFiles, QStringList());
}

/**
 * The manager keeps both kinds in one list, and gives each its own files. A file of
 * one kind is refused as the other.
 */
void TestClassTree::managerSeparatesKinds()
{
	CallTreeManager mgr(nullptr);
	QStringList slCalls, slClasses;

	mgr.addDialog()->setRoot(QStringLiteral("main"));
	mgr.addClassDialog()->setRoot(QStringLiteral("Dog"));
	mgr.addDialog()->setRoot(QStringLiteral("Dog"));
	mgr.saveOpenDialogs(m_dir.path(), slCalls);
	mgr.saveClassDialogs(m_dir.path(), slClasses);
	QCOMPARE(slCalls.size(), 2);
	QCOMPARE(slClasses.size(), 1);
	QVERIFY(!slCalls.contains(slClasses.at(0)));
	mgr.applyPrefs();
	mgr.closeAll();

	QCOMPARE(mgr.loadOpenDialogs(m_dir.path(), slClasses), slClasses);
	QCOMPARE(mgr.loadClassDialogs(m_dir.path(), slCalls), slCalls);
	QCOMPARE(mgr.loadClassDialogs(m_dir.path(), slClasses + slClasses),
		QStringList());
	slClasses.clear();
	mgr.saveClassDialogs(m_dir.path(), slClasses);
	QCOMPARE(slClasses.size(), 1);
}

/**
 * Closing a window deletes its file, and it is not saved again.
 */
void TestClassTree::closeDeletesFile()
{
	CallTreeManager mgr(nullptr);
	QPointer<ClassTreeDlg> pDlg = mgr.addClassDialog();
	QStringList slFiles;
	shownRoot(*pDlg, "Walker", ClassTreeDlg::Children);
	mgr.saveClassDialogs(m_dir.path(), slFiles);
	QCOMPARE(slFiles.size(), 1);
	QVERIFY(QFile::exists(m_dir.filePath(slFiles.at(0))));

	pDlg->close();
	QVERIFY(!QFile::exists(m_dir.filePath(slFiles.at(0))));
	QTRY_VERIFY(pDlg.isNull());
	slFiles.clear();
	mgr.saveClassDialogs(m_dir.path(), slFiles);
	QCOMPARE(slFiles, QStringList());
}

QTEST_MAIN(TestClassTree)
#include "tst_classtree.moc"
