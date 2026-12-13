/*
 * tst_dirscanner: Qt Test for DirScanner (src/dirscanner.cpp) after the Qt 6 port:
 * a QThread that reports progress with signals instead of posting events to a
 * dialog, and receives the already-listed files as a snapshot.
 *
 * See docs/port/project-scanning.md.
 */

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "dirscanner.h"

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

// 1.6.2 accepted filters separated by spaces or semicolons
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

QTEST_GUILESS_MAIN(TestDirScanner)
#include "tst_dirscanner.moc"
