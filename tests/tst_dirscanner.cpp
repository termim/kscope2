/*
 * tst_dirscanner: Qt Test for DirScanner (src/project/dirscanner.cpp):
 * a QThread that reports progress with signals instead of posting events to a
 * dialog, and receives the already-listed files as a snapshot.
 *
 * See docs/project.md.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "project/dirscanner.h"

namespace {

bool touch(const QString& sPath)
{
	QFile file(sPath);
	return QDir().mkpath(sPath.section('/', 0, -2)) &&
		file.open(QIODevice::WriteOnly);
}

// Creates the test tree below sRoot:
//   a.c B.h c.txt d.cpp sub/e.c sub/deep/f.h other/g.c
bool makeTree(const QString& sRoot)
{
	for (const char* szFile : {"a.c", "B.h", "c.txt", "d.cpp", "sub/e.c",
		"sub/deep/f.h", "other/g.c"}) {
		if (!touch(sRoot + "/" + QLatin1String(szFile)))
			return false;
	}
	return true;
}

// Runs a scan to the end and returns the scanDone() count
int runScan(DirScanner& scanner, const QString& sDir, const QString& sFilter,
	bool bRecursive, const QSet<QString>& setExisting = {})
{
	QSignalSpy spyDone(&scanner, &DirScanner::scanDone);
	scanner.start(sDir, sFilter, bRecursive, setExisting);
	if (!spyDone.wait(10000))
		return -100;
	scanner.wait();
	return spyDone.at(0).at(0).toInt();
}

// Compares a file list with the disk, or only with the directory sDir, and returns
// the scanDone() count
int runCheck(DirScanner& scanner, const QString& sProjDir, const QString& sRoot,
	const QString& sFilter, const QStringList& slListed,
	const QString& sDir = QString())
{
	QSignalSpy spyDone(&scanner, &DirScanner::scanDone);
	scanner.check(sProjDir, sRoot, sFilter, slListed, sDir);
	if (!spyDone.wait(10000))
		return -100;
	scanner.wait();
	return spyDone.at(0).at(0).toInt();
}

QStringList relative(const QString& sRoot, const QStringList& slFiles)
{
	QStringList sl;
	for (const QString& s : slFiles)
		sl.append(s.mid(sRoot.length() + 1));
	return sl;
}

} // namespace

class TestDirScanner : public QObject
{
	Q_OBJECT

private slots:
	void flat();
	void recursive();
	void existingSnapshot();
	void semicolonFilter();
	void symlinkLoop();
	void cancel();
	void destroyWhileRunning();
	void checkFindsBoth();
	void checkTypes();
	void checkHidden();
	void checkSameFile();
	void isMissing_data();
	void isMissing();
	void missingEntries();
	void checkNoRoot();
	void checkCancel();
	void checkDirectory();
	void checkDirectoryEntries();
	void checkDirectoryLink();
	void checkDirectoryHidden();
	void checkDirectoryGone();
};

void TestDirScanner::flat()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	QVERIFY(makeTree(tmp.path()));

	QSignalSpy spyProgress(&scanner, &DirScanner::progress);
	QCOMPARE(runScan(scanner, tmp.path(), QStringLiteral("*.c *.h"), false), 2);
	QCOMPARE(relative(tmp.path(), scanner.getFiles()),
		(QStringList{QStringLiteral("a.c"), QStringLiteral("B.h")}));
	QCOMPARE(spyProgress.count(), 1);
	QVERIFY(!scanner.wasCancelled());
}

void TestDirScanner::recursive()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	QVERIFY(makeTree(tmp.path()));

	QSignalSpy spyProgress(&scanner, &DirScanner::progress);
	QCOMPARE(runScan(scanner, tmp.path(), QStringLiteral("*.c *.h"), true), 5);

	// Files of a directory first (by name, ignoring case), then its
	// sub-directories in the same order
	QCOMPARE(relative(tmp.path(), scanner.getFiles()), (QStringList{
		QStringLiteral("a.c"), QStringLiteral("B.h"),
		QStringLiteral("other/g.c"), QStringLiteral("sub/e.c"),
		QStringLiteral("sub/deep/f.h")}));
	QCOMPARE(spyProgress.count(), 4);

	// A second scan with the same object starts from scratch
	QCOMPARE(runScan(scanner, tmp.path() + "/sub", QStringLiteral("*.c"), true),
		1);
	QCOMPARE(scanner.getFiles().count(), 1);
}

void TestDirScanner::existingSnapshot()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	QVERIFY(makeTree(tmp.path()));

	QSet<QString> setExisting{tmp.path() + "/a.c", tmp.path() + "/sub/e.c"};
	QCOMPARE(runScan(scanner, tmp.path(), QStringLiteral("*.c"), true,
		setExisting), 1);
	QCOMPARE(relative(tmp.path(), scanner.getFiles()),
		QStringList{QStringLiteral("other/g.c")});
}

// Filters can be separated by spaces or semicolons
void TestDirScanner::semicolonFilter()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	QVERIFY(makeTree(tmp.path()));

	QCOMPARE(runScan(scanner, tmp.path(), QStringLiteral("*.cpp;*.txt"),
		false), 2);
	QCOMPARE(relative(tmp.path(), scanner.getFiles()),
		(QStringList{QStringLiteral("c.txt"), QStringLiteral("d.cpp")}));

	// Doubled separators add no empty pattern
	QCOMPARE(runScan(scanner, tmp.path(), QStringLiteral(" *.c  ; *.h "),
		false), 2);
}

void TestDirScanner::symlinkLoop()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	QVERIFY(makeTree(tmp.path()));
	QVERIFY(QFile::link(tmp.path(), tmp.path() + "/sub/loop"));

	QCOMPARE(runScan(scanner, tmp.path(), QStringLiteral("*.c *.h"), true), 5);
}

// cancel() from a progress() handler (running on the worker thread) stops the
// scan at the next directory boundary
void TestDirScanner::cancel()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	for (int i = 0; i < 50; i++)
		QVERIFY(touch(tmp.path() + QStringLiteral("/d%1/x.c").arg(i)));

	connect(&scanner, &DirScanner::progress, &scanner,
		[&scanner](int) { scanner.cancel(); }, Qt::DirectConnection);
	int nFiles = runScan(scanner, tmp.path(), QStringLiteral("*.c"), true);
	QVERIFY(scanner.wasCancelled());
	QVERIFY2(nFiles < 50, qPrintable(QString::number(nFiles)));
	QVERIFY(scanner.getFiles().count() < 50);
}

// Destroying a running scanner cancels and joins the thread
void TestDirScanner::destroyWhileRunning()
{
	QTemporaryDir tmp;
	QVERIFY(tmp.isValid());
	for (int i = 0; i < 200; i++)
		QVERIFY(touch(tmp.path() + QStringLiteral("/d%1/e%1/x.c").arg(i)));

	auto* pScanner = new DirScanner;
	QPointer<DirScanner> guard(pScanner);
	pScanner->start(tmp.path(), QStringLiteral("*.c"), true, {});
	delete pScanner;
	QVERIFY(guard.isNull());
}

// A check finds listed files that do not exist, and files that are not listed
void TestDirScanner::checkFindsBoth()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	QVERIFY(makeTree(tmp.path()));
	QString sRoot = tmp.path();
	QString sFilter = QStringLiteral("*.c *.h");

	QCOMPARE(runCheck(scanner, sRoot, sRoot, sFilter, {sRoot + "/a.c",
		sRoot + "/gone.c", sRoot + "/sub/e.c", sRoot + "/sub/gone.h"}), 3);
	QCOMPARE(relative(sRoot, scanner.getMissing()), (QStringList{
		QStringLiteral("gone.c"), QStringLiteral("sub/gone.h")}));
	QCOMPARE(relative(sRoot, scanner.getFiles()), (QStringList{
		QStringLiteral("B.h"), QStringLiteral("other/g.c"),
		QStringLiteral("sub/deep/f.h")}));
	QVERIFY(!scanner.wasCancelled());

	// A scan with the same object has no missing files
	QCOMPARE(runScan(scanner, sRoot, sFilter, true), 5);
	QVERIFY(scanner.getMissing().isEmpty());
}

// The case of a file type matters in a check; without types it looks for
// missing files only
void TestDirScanner::checkTypes()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	QVERIFY(makeTree(tmp.path()));
	QVERIFY(touch(tmp.path() + "/x.C"));
	QString sRoot = tmp.path();
	QStringList slListed{sRoot + "/a.c", sRoot + "/gone.c"};
	QStringList slMissing{sRoot + "/gone.c"};

	QCOMPARE(runCheck(scanner, sRoot, sRoot, QStringLiteral("*.c *.h"),
		slListed), 4);
	QVERIFY(!scanner.getFiles().contains(sRoot + "/x.C"));

	QCOMPARE(runCheck(scanner, sRoot, sRoot, QStringLiteral("*.C"), slListed), 1);
	QCOMPARE(scanner.getFiles(), QStringList{sRoot + "/x.C"});
	QCOMPARE(scanner.getMissing(), slMissing);

	for (const QString& sFilter : {QString(), QStringLiteral("  ")}) {
		QSignalSpy spyProgress(&scanner, &DirScanner::progress);
		QCOMPARE(runCheck(scanner, sRoot, sRoot, sFilter, slListed), 0);
		QVERIFY(scanner.getFiles().isEmpty());
		QCOMPARE(scanner.getMissing(), slMissing);
		QVERIFY(spyProgress.count() > 0);
		QCOMPARE(spyProgress.at(0).at(0).toInt(), 0);
	}
}

void TestDirScanner::checkHidden()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	QVERIFY(touch(tmp.path() + "/.hidden/h.c"));
	QVERIFY(touch(tmp.path() + "/.cscope/i.c"));

	QCOMPARE(runCheck(scanner, tmp.path(), tmp.path(), QStringLiteral("*.c"),
		{}), 0);
	QVERIFY(scanner.getFiles().isEmpty());
}

// A file that is listed under another name is not new
void TestDirScanner::checkSameFile()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	QString sRoot = tmp.path();
	QVERIFY(touch(sRoot + "/sub/e.c"));
	QVERIFY(QFile::link(sRoot + "/sub", sRoot + "/alias"));

	QCOMPARE(runCheck(scanner, sRoot, sRoot, QStringLiteral("*.c"),
		{sRoot + "/alias/e.c"}), 0);
	QVERIFY(scanner.getMissing().isEmpty());
	QVERIFY(scanner.getFiles().isEmpty());

	// The other way round: the link is found, its target is listed
	QCOMPARE(runCheck(scanner, sRoot, sRoot, QStringLiteral("*.c"),
		{sRoot + "/sub/e.c"}), 0);

	// Two names for one file that is not listed
	QVERIFY(touch(sRoot + "/y.c"));
	QVERIFY(QFile::link(sRoot + "/y.c", sRoot + "/z.c"));
	QCOMPARE(runCheck(scanner, sRoot, sRoot, QStringLiteral("*.c"),
		{sRoot + "/sub/e.c"}), 1);
	QCOMPARE(scanner.getFiles(), QStringList{sRoot + "/y.c"});
}

void TestDirScanner::isMissing_data()
{
	// '@' stands for the temporary directory
	QTest::addColumn<QString>("sEntry");
	QTest::addColumn<bool>("bMissing");

	QTest::newRow("absolute") << QStringLiteral("@/root/a.c") << false;
	QTest::newRow("in project dir") << QStringLiteral("p.c") << false;
	QTest::newRow("in source root") << QStringLiteral("a.c") << false;
	QTest::newRow("quoted") << QStringLiteral("\"@/root/b c.c\"") << false;
	QTest::newRow("escaped") << QStringLiteral("\"@/root/q\\\"q.c\"") << false;
	QTest::newRow("empty") << QString() << false;
	QTest::newRow("not decodable") << (QStringLiteral("@/root/caf") +
		QChar(QChar::ReplacementCharacter)) << false;
	QTest::newRow("directory") << QStringLiteral("@/root") << false;

	QTest::newRow("unknown absolute") << QStringLiteral("@/root/x.c") << true;
	QTest::newRow("unknown relative") << QStringLiteral("x.c") << true;
	QTest::newRow("unknown quoted") << QStringLiteral("\"@/root/x y.c\"")
		<< true;
	QTest::newRow("one quote") << QStringLiteral("\"") << true;
	QTest::newRow("dangling link") << QStringLiteral("@/root/link.c") << true;
}

void TestDirScanner::isMissing()
{
	QFETCH(QString, sEntry);
	QFETCH(bool, bMissing);
	QTemporaryDir tmp;
	QVERIFY(tmp.isValid());
	QString sRoot = tmp.path() + "/root";
	for (const char* szFile : {"proj/p.c", "root/a.c", "root/b c.c",
		"root/q\"q.c"}) {
		QVERIFY(touch(tmp.path() + "/" + QLatin1String(szFile)));
	}
	QVERIFY(QFile::link(tmp.path() + "/nowhere.c", sRoot + "/link.c"));

	sEntry.replace('@', tmp.path());
	QCOMPARE(DirScanner::isMissing(sEntry, tmp.path() + "/proj", sRoot),
		bMissing);
}

void TestDirScanner::checkNoRoot()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	QString sRoot = tmp.path() + "/none";
	QStringList slListed{sRoot + "/a.c", sRoot + "/b.c"};

	QCOMPARE(runCheck(scanner, tmp.path(), sRoot, QStringLiteral("*.c"),
		slListed), 0);
	QCOMPARE(scanner.getMissing(), slListed);
	QVERIFY(scanner.getFiles().isEmpty());

	// An empty source root is not the current directory
	QVERIFY(touch(tmp.path() + "/c.c"));
	const QString sOldDir = QDir::currentPath();
	const auto restore = qScopeGuard([&sOldDir]() {
		QDir::setCurrent(sOldDir);
	});
	QVERIFY(QDir::setCurrent(tmp.path()));
	QCOMPARE(runCheck(scanner, tmp.path(), QString(), QStringLiteral("*.c"),
		slListed), 0);
	QCOMPARE(scanner.getMissing(), slListed);
	QVERIFY(scanner.getFiles().isEmpty());

	// Nor does a relative entry refer to the root of the file system
	QVERIFY(DirScanner::isMissing(QStringLiteral("etc"), tmp.path(), QString()));
}

void TestDirScanner::checkCancel()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	for (int i = 0; i < 50; i++)
		QVERIFY(touch(tmp.path() + QStringLiteral("/d%1/x.c").arg(i)));

	connect(&scanner, &DirScanner::progress, &scanner,
		[&scanner](int) { scanner.cancel(); }, Qt::DirectConnection);
	QCOMPARE(runCheck(scanner, tmp.path(), tmp.path(), QStringLiteral("*.c"),
		{}), -1);
	QVERIFY(scanner.wasCancelled());
	QVERIFY(scanner.getFiles().count() < 50);
}

// A check of one directory reports only the files in it and its sub-directories
void TestDirScanner::checkDirectory()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	const QString sRoot = tmp.path();
	for (const char* szFile : {"new.c", "sub/new.c", "sub/old.c",
		"sub/deep/new2.c", "subway/new.c"}) {
		QVERIFY(touch(sRoot + "/" + QLatin1String(szFile)));
	}
	const QStringList slListed{sRoot + "/sub/old.c", sRoot + "/sub/gone.c",
		sRoot + "/subway/gone.c", sRoot + "/gone.c"};

	// A slash at the end makes no difference
	for (const QString& sDir : {sRoot + "/sub", sRoot + "/sub/"}) {
		QCOMPARE(runCheck(scanner, sRoot, sRoot, QStringLiteral("*.c"), slListed,
			sDir), 2);
		QCOMPARE(relative(sRoot, scanner.getFiles()), (QStringList{
			QStringLiteral("sub/new.c"), QStringLiteral("sub/deep/new2.c")}));
		QCOMPARE(scanner.getMissing(), QStringList{sRoot + "/sub/gone.c"});
	}

	// The next check without a directory is complete again
	QCOMPARE(runCheck(scanner, sRoot, sRoot, QStringLiteral("*.c"), slListed), 4);
	QCOMPARE(scanner.getMissing().count(), 3);
}

// All forms of entries are recognised as files of the directory
void TestDirScanner::checkDirectoryEntries()
{
	QTemporaryDir tmp, tmpProj;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	QVERIFY(tmpProj.isValid());
	const QString sRoot = tmp.path();
	QVERIFY(QDir(sRoot).mkpath(QStringLiteral("sub")));
	const QStringList slSub{QStringLiteral("sub/rel.c"),
		'"' + sRoot + "/sub/with space.c\"", sRoot + "/x/../sub/dots.c"};

	QCOMPARE(runCheck(scanner, tmpProj.path(), sRoot, QStringLiteral("*.c"),
		slSub + QStringList{QStringLiteral("other/rel.c")}, sRoot + "/sub"), 0);
	QCOMPARE(scanner.getMissing(), slSub);

	// Every absolute path is below the top directory. Without file types,
	// the disk is not scanned
	QCOMPARE(runCheck(scanner, tmpProj.path(), sRoot, QString(), slSub,
		QStringLiteral("/")), 0);
	QCOMPARE(scanner.getMissing(), slSub);
}

// A file that is listed under a name outside the directory is not new
void TestDirScanner::checkDirectoryLink()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	const QString sRoot = tmp.path();
	QVERIFY(touch(sRoot + "/sub/a.c"));
	QVERIFY(touch(sRoot + "/sub/b.c"));
	QVERIFY(QFile::link(sRoot + "/sub", sRoot + "/link"));

	QCOMPARE(runCheck(scanner, sRoot, sRoot, QStringLiteral("*.c"),
		{sRoot + "/link/a.c"}, sRoot + "/sub"), 1);
	QCOMPARE(scanner.getFiles(), QStringList{sRoot + "/sub/b.c"});
	QVERIFY(scanner.getMissing().isEmpty());
}

// A hidden directory is scanned if it is the chosen one
void TestDirScanner::checkDirectoryHidden()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	const QString sRoot = tmp.path();
	QVERIFY(touch(sRoot + "/.hid/a.c"));
	QVERIFY(touch(sRoot + "/.hid/.x/b.c"));

	QCOMPARE(runCheck(scanner, sRoot, sRoot, QStringLiteral("*.c"), {},
		sRoot + "/.hid"), 1);
	QCOMPARE(scanner.getFiles(), QStringList{sRoot + "/.hid/a.c"});
}

// All listed files of a deleted directory are missing
void TestDirScanner::checkDirectoryGone()
{
	QTemporaryDir tmp;
	DirScanner scanner;
	QVERIFY(tmp.isValid());
	const QString sRoot = tmp.path();
	QVERIFY(touch(sRoot + "/new.c"));

	QCOMPARE(runCheck(scanner, sRoot, sRoot, QStringLiteral("*.c"),
		{sRoot + "/sub/a.c", sRoot + "/gone.c"}, sRoot + "/sub"), 0);
	QVERIFY(scanner.getFiles().isEmpty());
	QCOMPARE(scanner.getMissing(), QStringList{sRoot + "/sub/a.c"});
}

// Paths as cscope reports them are matched to the entries of the list
void TestDirScanner::missingEntries()
{
	QTemporaryDir tmp, tmpProj;
	QStringList slUnmatched;
	QVERIFY(tmp.isValid());
	QVERIFY(tmpProj.isValid());
	const QString sRoot = tmp.path();
	const QString sProj = tmpProj.path();
	QVERIFY(touch(sRoot + "/here.c"));
	QVERIFY(touch(sRoot + "/inroot.c"));

	const QString sQuoted = '"' + sRoot + "/with space.c\"";
	const QString sDots = sRoot + "/sub/../dot.c";
	const QString sDouble = sRoot + "//dbl.c";
	const QString sUnquoted = sRoot + "/my dir/gone.c";
	const QStringList slListed{sRoot + "/abs.c", sRoot + "/here.c", sQuoted,
		"rel.c", "./cur.c", sDots, sDouble, sRoot + "/abs.c", "../up.c",
		sRoot + "/silent.c", "inroot.c", sUnquoted};

	// In the order of the list, each entry once. silent.c is missing, but was
	// not reported
	QCOMPARE(DirScanner::missingEntries(slListed, {"../up.c", sRoot + "/dbl.c",
		sRoot + "/dot.c", "cur.c", "rel.c", sRoot + "/with space.c",
		sRoot + "/abs.c", sRoot + "/abs.c"}, sProj, sRoot, &slUnmatched),
		(QStringList{sRoot + "/abs.c", sQuoted, "rel.c", "./cur.c", sDots,
		sDouble, "../up.c"}));
	QCOMPARE(slUnmatched, QStringList());

	// An existing file, one that is not listed, one that exists only in the
	// source root, and the two parts of a path with a space
	const QStringList slOther{sRoot + "/here.c", sRoot + "/unknown.c",
		"inroot.c", sRoot + "/my", "dir/gone.c"};
	QCOMPARE(DirScanner::missingEntries(slListed, slOther + slOther, sProj,
		sRoot, &slUnmatched), QStringList());
	QCOMPARE(slUnmatched, slOther);

	// Both results together; the second one is optional
	const QStringList slMixed{sRoot + "/here.c", "rel.c"};
	QCOMPARE(DirScanner::missingEntries(slListed, slMixed, sProj, sRoot,
		&slUnmatched), QStringList{"rel.c"});
	QCOMPARE(slUnmatched, QStringList{sRoot + "/here.c"});
	QCOMPARE(DirScanner::missingEntries(slListed, slMixed, sProj, sRoot),
		QStringList{"rel.c"});
}

QTEST_GUILESS_MAIN(TestDirScanner)
#include "tst_dirscanner.moc"
