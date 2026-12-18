/*
 * tst_frontends: Qt Test for the tool back-ends (the *tool.cpp files and
 * makefrontend.cpp of src/frontends). Parser tests feed recorded tool output
 * (tests/tooldata/fixtures, and tests/fixtures/old-tools for make before 4.0 and
 * Exuberant Ctags) through the real parsers, in 1-byte, 7-byte and whole chunks.
 *
 * Technique: run() / query() set up the parser state and start a process. With the
 * program set to /bin/true the process prints nothing, so the test feeds fixture
 * bytes synchronously before the event loop delivers the exit. The same call lets the
 * test check program() / arguments().
 *
 * See docs/front-ends.md.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <QDir>
#include <QFile>
#include <QPointer>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QtTest>
#include <KLocalizedString>

#include "frontends/configfrontend.h"
#include "frontends/cscopetool.h"
#include "frontends/ctagstool.h"
#include "frontends/datafiles.h"
#include "frontends/dottool.h"
#include "frontends/makefrontend.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

const QString sSourceDir = QStringLiteral(KSCOPE_SOURCE_DIR);
const QString sTrue = QStringLiteral("/bin/true");

// Exposes the protected feeding entry points of each front-end.
struct TCscope : CscopeTool {
	using Frontend::feedStdout;
	using Frontend::feedStderr;
};
struct TCtags : CtagsTool { using Frontend::feedStdout; };
struct TDot : DotTool { using Frontend::feedStdout; };
struct TMake : MakeFrontend { using Frontend::feedStdout; };
struct TConfig : ConfigFrontend { using Frontend::feedStdout; };

QByteArray readFile(const QString &sPath)
{
	QFile file(sPath);
	if (!file.open(QIODevice::ReadOnly))
		qFatal("cannot read %s", qPrintable(sPath));
	return file.readAll();
}

// Output recorded from the current tools.
const QString sRecorded = sSourceDir + QStringLiteral("/tests/tooldata/fixtures");

// Output of tools with an older format that the parsers accept, too.
const QString sOldTools = sSourceDir + QStringLiteral("/tests/fixtures/old-tools");

QStringList fixtureDirs()
{
	return { sRecorded, sOldTools };
}

// Feeds bytes in chunks of nChunk (0 = all at once).
template <typename F>
void feedChunks(F &frontend, const QByteArray &baData, int nChunk)
{
	if (nChunk <= 0) {
		frontend.feedStdout(baData);
		return;
	}
	for (qsizetype i = 0; i < baData.size(); i += nChunk)
		frontend.feedStdout(baData.mid(i, nChunk));
}

QList<QStringList> collectRecords(Frontend &frontend, QList<QStringList> *pRecords,
	int nRecordSize)
{
	QObject::connect(&frontend, &Frontend::dataReady, &frontend,
		[pRecords, nRecordSize](FrontendToken *pToken) {
			QStringList slRecord;
			for (int i = 0; i < nRecordSize && pToken; i++) {
				slRecord += pToken->getData();
				pToken = pToken->getNext();
			}
			pRecords->append(slRecord);
		});
	return *pRecords;
}

void waitDone(Frontend &frontend)
{
	if (frontend.isRunning())
		frontend.waitForFinished(5000);
	QCoreApplication::processEvents();
}

// Expected cscope records from a fixture: "file func line text".
QList<QStringList> expectedCscope(const QByteArray &baData)
{
	QList<QStringList> result;
	for (const QString &sLine : QString::fromUtf8(baData).split('\n')) {
		if (sLine.isEmpty() || sLine.startsWith(QLatin1String("cscope:")))
			continue;
		const QStringList sl = sLine.split(QLatin1Char(' '), Qt::SkipEmptyParts);
		const int nTextStart = sLine.indexOf(sl.at(2), sLine.indexOf(sl.at(1))
			+ sl.at(1).size()) + sl.at(2).size();
		QString sText = sLine.mid(nTextStart);
		while (sText.startsWith(QLatin1Char(' ')) || sText.startsWith(QLatin1Char('\t')))
			sText.remove(0, 1);
		result.append({ sl.at(0), sl.at(1), sl.at(2), sText });
	}
	return result;
}

// Expected ctags records from a fixture: "name\tfile\tline;\"\tkind[\t...]".
QList<QStringList> expectedCtags(const QByteArray &baData)
{
	QList<QStringList> result;
	for (const QString &sLine : QString::fromUtf8(baData).split('\n')) {
		if (sLine.isEmpty())
			continue;
		const QStringList sl = sLine.split(QLatin1Char('\t'));
		QString sLineNo = sl.at(2);
		sLineNo.chop(2); // ;"
		result.append({ sl.at(0), sLineNo, sl.at(3) });
	}
	return result;
}

} // namespace

class TestFrontends : public QObject
{
	Q_OBJECT

private Q_SLOTS:
	void initTestCase();

	void cscopeQuery_data();
	void cscopeQuery();
	void cscopeBuildProgress();
	void cscopeArguments();
	void cscopeErrors();

	void ctags_data();
	void ctags();
	void ctagsSplitDefaultCommand();
	void ctagsArguments();

	void dot_data();
	void dot();
	void dotQuotedNames_data();
	void dotQuotedNames();
	void dotCutName();

	void make_data();
	void make();
	void makeText_data();
	void makeText();
	void makeShellArguments();

	void config_data();
	void config();
	void configScriptPath();
	void verifierWithoutScript();
	void dataFiles();

	void utf8SplitAcrossChunks();

	void cscopeEndToEnd();
	void makeEndToEnd();
};

void TestFrontends::initTestCase()
{
	// KScope sets the availability from the checks of the tools; this test runs
	// them without a KScope
	BaseTool::setAvailable(BaseTool::Cscope, true);
	BaseTool::setAvailable(BaseTool::Ctags, true);
	BaseTool::setAvailable(BaseTool::Dot, true);

	// Messages are not translated in tests; setting the domain silences KI18n.
	KLocalizedString::setApplicationDomain("kscope");
	QVERIFY2(QFile::exists(sTrue), "/bin/true is required");
	for (const QString &sDir : fixtureDirs())
		QVERIFY2(QDir(sDir).exists(), qPrintable(sDir));
}

// --- cscope -------------------------------------------------------------------

void TestFrontends::cscopeQuery_data()
{
	QTest::addColumn<QString>("sFile");
	QTest::addColumn<int>("nChunk");
	for (const QString &sName : QDir(sRecorded + "/cscope").entryList(
			{ QStringLiteral("query-*.out") }, QDir::Files, QDir::Name)) {
		for (int nChunk : { 0, 1, 7 })
			QTest::addRow("%s/chunk%d", qPrintable(sName), nChunk)
				<< sRecorded + "/cscope/" + sName << nChunk;
	}
}

void TestFrontends::cscopeQuery()
{
	QFETCH(QString, sFile);
	QFETCH(int, nChunk);
	const QByteArray baData = readFile(sFile);

	CscopeTool::setProgramPath(sTrue);
	CscopeTool::init(QDir::tempPath(), 0);
	TCscope cs;
	QList<QStringList> records;
	collectRecords(cs, &records, CSCOPE_RECORD_SIZE);
	cs.query(CscopeTool::Definition, QStringLiteral("x"));
	feedChunks(cs, baData, nChunk);
	waitDone(cs);

	QCOMPARE(records, expectedCscope(baData));
}

void TestFrontends::cscopeBuildProgress()
{
	// Progress lines are filtered from the captured fixtures (they depend on
	// timing), so this one is hand-written.
	const QByteArray baData = readFile(sSourceDir
		+ QStringLiteral("/tests/fixtures/cscope-progress.out"));
	for (int nChunk : { 0, 1, 7 }) {
		CscopeTool::setProgramPath(sTrue);
		TCscope cs;
		QList<QPair<int, int>> progress;
		connect(&cs, &Frontend::progress, &cs,
			[&progress](int n, int t) { progress.append({ n, t }); });
		cs.rebuild();
		feedChunks(cs, baData, nChunk);
		waitDone(cs);
		// rebuild() itself reports (0, 1) before any output.
		const QList<QPair<int, int>> expected { { 0, 1 }, { 5, 28 }, { 15, 28 },
			{ 28, 28 } };
		QCOMPARE(progress, expected);
	}
}

void TestFrontends::cscopeArguments()
{
	CscopeTool::setProgramPath(sTrue);
	CscopeTool::init(QDir::tempPath(), 0);
	TCscope cs;
	cs.query(CscopeTool::Calling, QStringLiteral("log_msg"), false);
	QCOMPARE(cs.program(), sTrue);
	QCOMPARE(cs.arguments().mid(0, 4), (QStringList { QStringLiteral("-L3"),
		QStringLiteral("log_msg"), QStringLiteral("-d"), QStringLiteral("-C") }));
	QCOMPARE(cs.workingDirectory(), QDir::tempPath());
	waitDone(cs);

	// Project options; -D only if this cscope supports it
	const uint nAll = CscopeTool::Kernel | CscopeTool::InvIndex |
		CscopeTool::NoCompression | CscopeTool::SlowPathDef;
	QStringList slExpected = {QStringLiteral("-b"), QStringLiteral("-k"),
		QStringLiteral("-q"), QStringLiteral("-c")};
	CscopeTool::init(QDir::tempPath(), nAll);
	TCscope csStock;
	csStock.rebuild();
	QCOMPARE(csStock.arguments(), slExpected);
	waitDone(csStock);

	CscopeTool::setSupArgs(CscopeTool::SlowPathDef);
	TCscope csPatched;
	csPatched.rebuild();
	CscopeTool::setSupArgs(0);
	CscopeTool::init(QDir::tempPath(), 0);
	slExpected << QStringLiteral("-D");
	QCOMPARE(csPatched.arguments(), slExpected);
	waitDone(csPatched);
}

// Missing files are reported by a signal of their own
void TestFrontends::cscopeErrors()
{
	CscopeTool::setProgramPath(sTrue);
	CscopeTool::init(QDir::tempPath(), 0);
	TCscope cs;
	QStringList slFiles, slErrors;
	connect(&cs, &CscopeTool::fileNotFound, &cs,
		[&slFiles](const QString &s) { slFiles += s; });
	connect(&cs, &Frontend::error, &cs,
		[&slErrors](const QString &s) { slErrors += s; });
	const auto feed = [&](const QList<QByteArray> &chunks) {
		slFiles.clear();
		slErrors.clear();
		cs.rebuild();
		for (const QByteArray &ba : chunks)
			cs.feedStderr(ba);
		waitDone(cs);
	};

	// Several files in one chunk, one of them with a space
	QCOMPARE(CscopeTool::notFoundMessage("/r/a.c"),
		QStringLiteral("cscope: cannot find file /r/a.c"));
	feed({ CscopeTool::notFoundMessage("/r/a.c").toUtf8() + '\n' +
		CscopeTool::notFoundMessage("../my b.c").toUtf8() + '\n' });
	QCOMPARE(slFiles, (QStringList { "/r/a.c", "../my b.c" }));
	QCOMPARE(slErrors, QStringList());

	// A line split over two chunks
	feed({ "cscope: cannot find", " file /r/a.c\n" });
	QCOMPARE(slFiles, QStringList { "/r/a.c" });
	QCOMPARE(slErrors, QStringList());

	// Mixed with other messages
	feed({ "cscope: -q option mismatch between command line and old symbol "
		"database\ncscope: cannot find file /r/a.c\ncscope: no source files "
		"found\n" });
	QCOMPARE(slFiles, QStringList { "/r/a.c" });
	QCOMPARE(slErrors, QStringList { "cscope: -q option mismatch between command "
		"line and old symbol database\ncscope: no source files found" });

	// Nothing but blank lines
	feed({ "\n\n" });
	QCOMPARE(slErrors, QStringList());

	// An unfinished line does not reach the next build
	feed({ "cscope: cannot fi" });
	feed({ "cscope: cannot find file /r/b.c\n" });
	QCOMPARE(slFiles, QStringList { "/r/b.c" });
	QCOMPARE(slErrors, QStringList());
}

// --- ctags --------------------------------------------------------------------

void TestFrontends::ctags_data()
{
	QTest::addColumn<QString>("sFile");
	QTest::addColumn<int>("nChunk");
	QStringList slFiles { sOldTools + "/ctags-exuberant-5.7.out" };
	for (const QString &sName : QDir(sRecorded + "/ctags").entryList(
			{ QStringLiteral("*.out") }, QDir::Files, QDir::Name))
		slFiles += sRecorded + "/ctags/" + sName;
	for (const QString &sFile : std::as_const(slFiles)) {
		for (int nChunk : { 0, 1, 7 })
			QTest::addRow("%s/chunk%d", qPrintable(QFileInfo(sFile).fileName()),
				nChunk) << sFile << nChunk;
	}
}

void TestFrontends::ctags()
{
	QFETCH(QString, sFile);
	QFETCH(int, nChunk);
	const QByteArray baData = readFile(sFile);

	CtagsTool::setProgramPath(sTrue);
	CtagsTool::setExtraArgs(QString());
	TCtags ct;
	QList<QStringList> records;
	collectRecords(ct, &records, CTAGS_RECORD_SIZE);
	QVERIFY(ct.run(QStringLiteral("file.c")));
	feedChunks(ct, baData, nChunk);
	waitDone(ct);

	QCOMPARE(records, expectedCtags(baData));
}

void TestFrontends::ctagsSplitDefaultCommand()
{
	// DEF_CTAGS_COMMAND (src/project/projectbase.h); read from the
	// source so the test follows any change to the default.
	const QString sHeader = QString::fromUtf8(readFile(sSourceDir
		+ QStringLiteral("/src/project/projectbase.h")));
	const int nStart = sHeader.indexOf(QLatin1String("#define DEF_CTAGS_COMMAND"));
	QVERIFY(nStart >= 0);
	QString sMacro = sHeader.mid(nStart);
	sMacro = sMacro.left(sMacro.indexOf(QLatin1String("\n\n")));
	// Concatenate the C string literals of the macro body.
	QString sCommand;
	static const QRegularExpression reLiteral(QStringLiteral("\"((?:[^\"\\\\]|\\\\.)*)\""));
	for (auto it = reLiteral.globalMatch(sMacro); it.hasNext();) {
		QString sPart = it.next().captured(1);
		sPart.replace(QLatin1String("\\\\"), QLatin1String("\x01"));
		sPart.replace(QLatin1String("\\\""), QLatin1String("\""));
		sPart.replace(QLatin1String("\x01"), QLatin1String("\\"));
		sCommand += sPart;
	}

	// The three arguments after shell splitting (identical to the
	// ones tests/tooldata/capture-fixtures.sh passes to ctags).
	const QStringList expected {
		QStringLiteral("--regex-c=/^[ \\t]*([_a-zA-Z][_a-zA-Z0-9]*):/\\1/l,label/"),
		QStringLiteral("--regex-c=/^[ \\t]*#[ \\t]*include[ \\t]*[\"<]"
			"([_a-zA-Z0-9\\.\\/]*)[\">]/\\1/i,include/"),
		QStringLiteral("--regex-c++=/^[ \\t]*#[ \\t]*include[ \\t]*[\"<]"
			"([_a-zA-Z0-9\\.\\/]*)[\">]/\\1/i,include/") };
	QCOMPARE(CtagsTool::splitShellArgs(sCommand), expected);

	// QProcess::splitCommand() does not handle the backslash escapes.
	QVERIFY(QProcess::splitCommand(sCommand) != expected);
}

void TestFrontends::ctagsArguments()
{
	CtagsTool::setProgramPath(sTrue);
	CtagsTool::setExtraArgs(QStringLiteral("--fields=+n 'a b'"));
	TCtags ct;
	QVERIFY(ct.run(QStringLiteral("src/main.c")));
	QCOMPARE(ct.program(), sTrue);
	QCOMPARE(ct.arguments(), (QStringList { QStringLiteral("--excmd=n"),
		QStringLiteral("-u"), QStringLiteral("-f"), QStringLiteral("-"),
		QStringLiteral("--fields=+n"), QStringLiteral("a b"),
		QStringLiteral("src/main.c") }));
	waitDone(ct);
	CtagsTool::setExtraArgs(QString());
}

// --- dot ----------------------------------------------------------------------

void TestFrontends::dot_data()
{
	QTest::addColumn<QString>("sFile");
	QTest::addColumn<int>("nChunk");
	for (int nChunk : { 0, 1, 7 })
		QTest::addRow("chunk%d", nChunk) << sRecorded + "/dot/callgraph.out" << nChunk;
}

void TestFrontends::dot()
{
	QFETCH(QString, sFile);
	QFETCH(int, nChunk);
	const QByteArray baData = readFile(sFile);
	const double dDpi = 72.0;
	const int nPad = 5;

	// Expected values, computed independently from the -Tplain text.
	QSize expectedSize;
	QList<QPair<QString, QRect>> expectedNodes;
	QList<QStringList> expectedEdges; // head, tail, points as "x,y ..."
	for (const QString &sLine : QString::fromUtf8(baData).split('\n')) {
		const QStringList sl = sLine.split(QLatin1Char(' '), Qt::SkipEmptyParts);
		if (sl.isEmpty())
			continue;
		if (sl.at(0) == QLatin1String("graph")) {
			expectedSize = QSize(int(sl.at(2).toDouble() * dDpi) + nPad * 2,
				int(sl.at(3).toDouble() * dDpi) + nPad * 2);
		}
		else if (sl.at(0) == QLatin1String("node")) {
			const int nX = int(sl.at(2).toDouble() * dDpi) + nPad;
			const int nY = int(sl.at(3).toDouble() * dDpi) + nPad;
			const int nW = int(sl.at(4).toDouble() * dDpi);
			const int nH = int(sl.at(5).toDouble() * dDpi);
			expectedNodes.append({ sl.at(1),
				QRect(nX - nW / 2, nY - nH / 2, nW, nH) });
		}
		else if (sl.at(0) == QLatin1String("edge")) {
			QStringList slEdge { sl.at(1), sl.at(2) };
			const int nPoints = sl.at(3).toInt();
			QStringList slPoints;
			for (int i = 0; i < nPoints; i++) {
				slPoints += QStringLiteral("%1,%2")
					.arg(int(sl.at(4 + 2 * i).toDouble() * dDpi) + nPad)
					.arg(int(sl.at(5 + 2 * i).toDouble() * dDpi) + nPad);
			}
			slEdge += slPoints.join(QLatin1Char(' '));
			expectedEdges.append(slEdge);
		}
	}
	QVERIFY(!expectedNodes.isEmpty());
	QVERIFY(!expectedEdges.isEmpty());

	DotTool::setProgramPath(sTrue);
	TDot dt;
	QSize size;
	QList<QPair<QString, QRect>> nodes;
	QList<QStringList> edges;
	connect(&dt, &DotTool::graphSize, &dt,
		[&size](int w, int h) { size = QSize(w, h); });
	connect(&dt, &DotTool::nodeReady, &dt,
		[&nodes](const QString &s, const QRect &r) { nodes.append({ s, r }); });
	connect(&dt, &DotTool::edgeReady, &dt,
		[&edges](const QString &h, const QString &t, const QPolygon &curve) {
			QStringList slPoints;
			for (const QPoint &pt : curve)
				slPoints += QStringLiteral("%1,%2").arg(pt.x()).arg(pt.y());
			edges.append({ h, t, slPoints.join(QLatin1Char(' ')) });
		});
	QVERIFY(dt.run(QStringLiteral("graph.dot"), dDpi, dDpi));
	feedChunks(dt, baData, nChunk);
	waitDone(dt);

	QCOMPARE(size, expectedSize);
	QCOMPARE(nodes, expectedNodes);
	QCOMPARE(edges, expectedEdges);
}

void TestFrontends::dotQuotedNames_data()
{
	QTest::addColumn<int>("nChunk");
	QTest::newRow("at once") << 0;
	QTest::newRow("byte by byte") << 1;
	QTest::newRow("7 bytes") << 7;
}

/**
 * dot quotes names that are not identifiers, and breaks long ones with a
 * backslash and a line end.
 */
void TestFrontends::dotQuotedNames()
{
	QFETCH(int, nChunk);
	const QString sLong = QString(127, 'n') + " x" + QString(130, 'm') + "  y";
	const QByteArray baLong = '"' + QByteArray(127, 'n') + " \\\nx" +
		QByteArray(130, 'm') + "\\\n  y\"";
	const QStringList slNames = {"Foo::bar", "operator new", "a\"b", "a\" b",
		"c\\", " a  b ", "node", sLong, "plain"};
	const QList<QByteArray> listQuoted = {"\"Foo::bar\"", "\"operator new\"",
		"\"a\\\"b\"", "\"a\\\" b\"", "\"c\\\\\"", "\" a  b \"", "\"node\"",
		baLong, "plain"};

	QByteArray baData = "graph 1 2 3\n";
	for (const QByteArray& ba : listQuoted) {
		baData += "node " + ba + " 1 1 1 1 " + ba +
			" filled box black \"#c0ff80\"\n";
	}
	for (const QByteArray& ba : listQuoted)
		baData += "edge " + ba + " \"c\\\\\" 4 1 1 2 2 3 3 4 4 solid black\n";
	baData += "stop\n";

	DotTool::setProgramPath(sTrue);
	TDot dt;
	QStringList slNodes, slHeads, slTails;
	connect(&dt, &DotTool::nodeReady, &dt,
		[&slNodes](const QString& s, const QRect&) { slNodes << s; });
	connect(&dt, &DotTool::edgeReady, &dt,
		[&](const QString& sHead, const QString& sTail, const QPolygon& curve) {
			slHeads << sHead;
			slTails << sTail;
			QCOMPARE(curve.size(), 4);
		});
	QVERIFY(dt.run(QStringLiteral("graph.dot"), 72, 72));
	feedChunks(dt, baData, nChunk);
	waitDone(dt);

	QCOMPARE(slNodes, slNames);
	QCOMPARE(slHeads, slNames);
	QCOMPARE(slTails, QStringList(slNames.size(), "c\\"));
}

/**
 * Output that ends inside a quoted name does not disturb the next run.
 */
void TestFrontends::dotCutName()
{
	DotTool::setProgramPath(sTrue);
	TDot dt;
	QStringList slNodes;
	connect(&dt, &DotTool::nodeReady, &dt,
		[&slNodes](const QString& s, const QRect&) { slNodes << s; });

	QTest::ignoreMessage(QtWarningMsg,
		QRegularExpression(QStringLiteral("dot: output ends inside a name")));
	QVERIFY(dt.run(QStringLiteral("graph.dot"), 72, 72));
	feedChunks(dt, "graph 1 2 3\nnode \"a b", 0);
	waitDone(dt);
	QCOMPARE(slNodes, QStringList());

	QVERIFY(dt.run(QStringLiteral("graph.dot"), 72, 72));
	feedChunks(dt, "graph 1 2 3\nnode  x 1 1 1 1 x filled\nstop\n", 0);
	waitDone(dt);
	QCOMPARE(slNodes, QStringList{"x"});
}

// --- make ---------------------------------------------------------------------

void TestFrontends::make_data()
{
	QTest::addColumn<QString>("sFile");
	QTest::addColumn<int>("nChunk");
	for (const QString &sFile : { sRecorded + "/make/broken.out",
			sOldTools + "/make-3.81.out" }) {
		for (int nChunk : { 0, 1, 7 })
			QTest::addRow("%s/chunk%d", qPrintable(QFileInfo(sFile).fileName()),
				nChunk) << sFile << nChunk;
	}
}

void TestFrontends::make()
{
	QFETCH(QString, sFile);
	QFETCH(int, nChunk);
	// The fixtures use the placeholder $SAMPLE, which PATH_ELEM does not match;
	// it becomes an existing directory because the process starts in it.
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString sRoot = dir.path();
	QByteArray baData = readFile(sFile);
	baData.replace("$SAMPLE", sRoot.toUtf8());

	TMake mk;
	QList<QStringList> links;
	connect(&mk, qOverload<const QString&, const QString&, const QString&>(
			&MakeFrontend::error), &mk,
		[&links](const QString &f, const QString &l, const QString &) {
			links.append({ f, l });
		});
	QVERIFY(mk.run(QStringLiteral("make"), { sTrue }, sRoot));
	feedChunks(mk, baData, nChunk);
	waitDone(mk);

	// Both the make 3.81 (`dir') and make 4.x ('dir') quoting resolve the
	// relative file name against the entered directory; after "Leaving
	// directory" names resolve against the top directory again (make 4.x
	// prints "[Makefile:7: broken]" inside src/util, "[Makefile:15: broken]"
	// at the top).
	QVERIFY2(!links.isEmpty(), "no error/warning links");
	for (const QStringList &link : links) {
		if (link.at(0).endsWith(QLatin1String("/broken.c")))
			QCOMPARE(link.at(0), sRoot + QStringLiteral("/src/util/broken.c"));
		else if (link.at(1) == QLatin1String("7"))
			QCOMPARE(link.at(0), sRoot + QStringLiteral("/src/util/Makefile"));
		else
			QCOMPARE(link, (QStringList { sRoot + "/Makefile", QStringLiteral("15") }));
	}
	QVERIFY(links.contains(QStringList { sRoot + "/src/util/broken.c",
		QStringLiteral("8") }));
	QVERIFY(links.contains(QStringList { sRoot + "/src/util/broken.c",
		QStringLiteral("6") }));
}

void TestFrontends::makeText_data()
{
	QTest::addColumn<QString>("sOutput");
	QTest::addColumn<QStringList>("slHtml");
	QTest::addColumn<QString>("sError");

	// $HTML is the path of the build directory as HTML
	QTest::newRow("link") << "a.c:8:5: error: vector<int>  bad & \"x\""
		<< QStringList("<a href=\"$HTML/a.c&amp;8\">a.c:8</a>:5: error: "
			"vector&lt;int&gt;  bad &amp; &quot;x&quot;")
		<< "error: vector<int>  bad & \"x\"";
	QTest::newRow("link with a prefix") << "  <p> /usr/a.h:3: note"
		<< QStringList("  &lt;p&gt; <a href=\"/usr/a.h&amp;3\">/usr/a.h:3</a>"
			": note") << "note";
	QTest::newRow("source line") << "    8 |\t  return a<b> && c;"
		<< QStringList("    8 |\t  return a&lt;b&gt; &amp;&amp; c;") << QString();
	QTest::newRow("caret") << "      |\t         ^~~~  "
		<< QStringList("      |\t         ^~~~  ") << QString();
	QTest::newRow("other text") << "<b>cc</b> &amp; \\1"
		<< QStringList("&lt;b&gt;cc&lt;/b&gt; &amp;amp; \\1") << QString();
	QTest::newRow("directories") << "make[1]: Entering directory '/p/src'\n"
		"a.c:1: x\nmake[1]: Leaving directory '/p/src'\nb.c:2: x"
		<< QStringList({"<b>Entering directory</b> /p/src",
			"<a href=\"/p/src/a.c&amp;1\">a.c:1</a>: x",
			"<b>Leaving directory</b> /p/src",
			"<a href=\"$HTML/b.c&amp;2\">b.c:2</a>: x"}) << "x";
	QTest::newRow("leaving the build directory") << "Leaving directory"
		<< QStringList("<b>Leaving directory</b> $HTML") << QString();
	QTest::newRow("empty lines") << "\n\n" << QStringList() << QString();
	QTest::newRow("only white space") << "  \t \n " << QStringList()
		<< QString();
}

/**
 * Each line of output becomes HTML that shows it as it was printed. The errors
 * are reported as plain text.
 */
void TestFrontends::makeText()
{
	QFETCH(QString, sOutput);
	QFETCH(QStringList, slHtml);
	QFETCH(QString, sError);

	// Special characters of HTML and of replacement texts
	QTemporaryDir dir;
	const QString sRoot = dir.path() + QStringLiteral("/R&D \\1");
	QVERIFY(QDir().mkpath(sRoot));
	slHtml.replaceInStrings(QStringLiteral("$HTML"), sRoot.toHtmlEscaped());
	slHtml << QStringLiteral("end");

	for (int nChunk : { 0, 1 }) {
		TMake mk;
		QStringList slTokens;
		QString sReported;
		connect(&mk, &Frontend::dataReady, &mk, [&](FrontendToken* pToken) {
			slTokens << pToken->getData();
		});
		connect(&mk, qOverload<const QString&, const QString&, const QString&>(
				&MakeFrontend::error), &mk,
			[&](const QString&, const QString&, const QString& sText) {
				sReported = sText;
			});
		QVERIFY(mk.run(QStringLiteral("make"), { sTrue }, sRoot));
		feedChunks(mk, sOutput.toLocal8Bit() + "\nend\n", nChunk);
		waitDone(mk);

		QCOMPARE(slTokens, slHtml);
		QCOMPARE(sReported, sError);
	}
}

void TestFrontends::makeShellArguments()
{
	TMake mk;
	QVERIFY(mk.run(QStringLiteral("make"), { sTrue, QStringLiteral("broken") },
		QDir::tempPath()));
	QCOMPARE(mk.program(), QStringLiteral("/bin/sh"));
	QCOMPARE(mk.arguments(), (QStringList { QStringLiteral("-c"),
		QStringLiteral("/bin/true broken 2>&1") }));
	waitDone(mk);
}

// --- kscope_config ------------------------------------------------------------

void TestFrontends::config_data()
{
	QTest::addColumn<QString>("sFile");
	QTest::addColumn<bool>("bCscopeOnly");
	QTest::newRow("full") << sRecorded + "/config/full.out" << false;
	QTest::newRow("cscope-only") << sRecorded + "/config/cscope-only.out" << true;
}

void TestFrontends::config()
{
	QFETCH(QString, sFile);
	QFETCH(bool, bCscopeOnly);
	const QByteArray baData = readFile(sFile);

	// ConfigFrontend locates kscope/kscope_config in the generic data
	// directories: provide an empty script so the real one does not run.
	QTemporaryDir dir;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("kscope")));
	QFile script(dir.path() + QStringLiteral("/kscope/kscope_config"));
	QVERIFY(script.open(QIODevice::WriteOnly));
	script.close();
	qputenv("XDG_DATA_DIRS", dir.path().toUtf8());

	TConfig cf;
	QList<QPair<uint, QString>> results;
	connect(&cf, &ConfigFrontend::result, &cf,
		[&results](uint n, const QString &s) { results.append({ n, s }); });
	QVERIFY(cf.run(QStringLiteral("cscope"), QStringLiteral("ctags"),
		QStringLiteral("dot"), bCscopeOnly));
	QCOMPARE(cf.program(), QStringLiteral("/bin/sh"));
	feedChunks(cf, baData, 0);
	waitDone(cf);

	// Every line is one result, in kscope_config's fixed order
	// (formats.md).
	const QStringList slLines = QString::fromUtf8(baData).split('\n',
		Qt::SkipEmptyParts);
	QCOMPARE(results.size(), slLines.size());
	for (int i = 0; i < results.size(); i++) {
		QCOMPARE(results.at(i).first, uint(i));
		QCOMPARE(results.at(i).second, slLines.at(i));
	}
}

void TestFrontends::configScriptPath()
{
	// The script runs although its path has a space and a quote
	QTemporaryDir dir;
	const QString sData = dir.filePath(QStringLiteral("it's a dir"));
	QVERIFY(QDir().mkpath(sData + QStringLiteral("/kscope")));
	QFile script(sData + QStringLiteral("/kscope/kscope_config"));
	QVERIFY(script.open(QIODevice::WriteOnly));
	script.write("echo \"path $1\"\n");
	script.close();

	const QByteArray baDataDirs = qgetenv("XDG_DATA_DIRS");
	auto guard = qScopeGuard([&baDataDirs]() {
		qputenv("XDG_DATA_DIRS", baDataDirs);
	});
	qputenv("XDG_DATA_DIRS", sData.toUtf8());

	ConfigFrontend cf;
	QSignalSpy spyResult(&cf, &ConfigFrontend::result);
	QSignalSpy spyFinished(&cf, &Frontend::finished);
	QVERIFY(cf.run(QString(), QString(), QString(), true));
	QVERIFY(spyFinished.count() > 0 || spyFinished.wait());
	QCOMPARE(spyResult.count(), 1);
	QCOMPARE(spyResult.first().at(1).toString(), QStringLiteral("path -co"));
}

void TestFrontends::verifierWithoutScript()
{
	QTemporaryDir dir;
	const QByteArray baDataDirs = qgetenv("XDG_DATA_DIRS");
	const QByteArray baDataHome = qgetenv("XDG_DATA_HOME");
	auto guard = qScopeGuard([&baDataDirs, &baDataHome]() {
		qputenv("XDG_DATA_DIRS", baDataDirs);
		qputenv("XDG_DATA_HOME", baDataHome);
	});
	qputenv("XDG_DATA_DIRS", dir.path().toUtf8());
	qputenv("XDG_DATA_HOME", dir.path().toUtf8());

	QPointer<CscopeVerifier> pVer = new CscopeVerifier();
	QSignalSpy spyDone(pVer, &CscopeVerifier::done);
	QSignalSpy spyNotRun(pVer, &CscopeVerifier::notRun);
	pVer->verify(QStringLiteral("cscope"));
	QCOMPARE(spyNotRun.count(), 0);
	QVERIFY(spyNotRun.wait());
	QCOMPARE(spyNotRun.count(), 1);
	QCOMPARE(spyDone.count(), 0);
	QTRY_VERIFY(pVer.isNull());
}

void TestFrontends::dataFiles()
{
	// A program finds files in "share" next to it, before the ones in the data
	// directories. The unique name keeps other tests from finding the file.
	const QString sShare = QCoreApplication::applicationDirPath() +
		QStringLiteral("/share");
	QVERIFY(QDir().mkpath(sShare));
	QTemporaryDir dirOwn(sShare + QStringLiteral("/tst_frontends-XXXXXX"));
	QVERIFY(dirOwn.isValid());
	const QString sName = QDir(dirOwn.path()).dirName() +
		QStringLiteral("/file");

	QTemporaryDir dirData;
	QVERIFY(QDir(dirData.path()).mkpath(QDir(dirOwn.path()).dirName()));
	const QByteArray baDataDirs = qgetenv("XDG_DATA_DIRS");
	auto guard = qScopeGuard([&baDataDirs]() {
		qputenv("XDG_DATA_DIRS", baDataDirs);
	});
	qputenv("XDG_DATA_DIRS", dirData.path().toUtf8());

	QVERIFY(DataFiles::directories().contains(dirData.path()));
	QCOMPARE(DataFiles::directories().first(), sShare);
	QCOMPARE(DataFiles::locate(sName), QString());

	QFile fileData(dirData.filePath(sName));
	QVERIFY(fileData.open(QIODevice::WriteOnly));
	QCOMPARE(DataFiles::locate(sName), fileData.fileName());

	QFile fileOwn(sShare + QLatin1Char('/') + sName);
	QVERIFY(fileOwn.open(QIODevice::WriteOnly));
	QCOMPARE(DataFiles::locate(sName), fileOwn.fileName());
}

// --- encoding -----------------------------------------------------------------

void TestFrontends::utf8SplitAcrossChunks()
{
	// Output is decoded with the locale (UTF-8) once a token is complete, so a
	// multi-byte character split between chunks survives.
	const QByteArray baData = QStringLiteral(
		"cscope: 1 lines\n/s/log.c log_msg 2 Gr\u00fc\u00dfe \u041f\u0440\u0438\u0432\u0435\u0442\n")
		.toUtf8();
	for (int nChunk : { 0, 1, 3 }) {
		CscopeTool::setProgramPath(sTrue);
		TCscope cs;
		QList<QStringList> records;
		collectRecords(cs, &records, CSCOPE_RECORD_SIZE);
		cs.query(CscopeTool::Text, QStringLiteral("x"));
		feedChunks(cs, baData, nChunk);
		waitDone(cs);
		QCOMPARE(records.size(), 1);
		QCOMPARE(records.first().at(3),
			QStringLiteral("Gr\u00fc\u00dfe \u041f\u0440\u0438\u0432\u0435\u0442"));
	}
}

// --- end to end ----------------------------------------------------------------

void TestFrontends::cscopeEndToEnd()
{
	const QString sCscope = QStandardPaths::findExecutable(QStringLiteral("cscope"));
	if (sCscope.isEmpty())
		QSKIP("cscope not installed");

	// Copy the sample and build its database like capture-fixtures.sh does.
	QTemporaryDir dir;
	const QString sSample = sSourceDir + QStringLiteral("/tests/tooldata/sample");
	QProcess cp;
	cp.start(QStringLiteral("cp"), { QStringLiteral("-R"), sSample + "/.", dir.path() });
	QVERIFY(cp.waitForFinished());
	QStringList slFiles;
	for (const QString &sSub : { QStringLiteral("include"), QStringLiteral("src"),
			QStringLiteral("src/util") }) {
		for (const QString &sName : QDir(dir.path() + "/" + sSub).entryList(
				{ QStringLiteral("*.c"), QStringLiteral("*.h") }, QDir::Files))
			slFiles += dir.path() + "/" + sSub + "/" + sName;
	}
	slFiles.sort();
	QFile files(dir.path() + QStringLiteral("/cscope.files"));
	QVERIFY(files.open(QIODevice::WriteOnly));
	files.write(slFiles.join(QLatin1Char('\n')).toUtf8() + '\n');
	files.close();
	QProcess build;
	build.setWorkingDirectory(dir.path());
	build.start(sCscope, { QStringLiteral("-b") });
	QVERIFY(build.waitForFinished());

	CscopeTool::setProgramPath(sCscope);
	CscopeTool::setSupArgs(CscopeTool::VerboseOut);
	CscopeTool::init(dir.path(), 0);
	CscopeTool cs;
	QList<QStringList> records;
	collectRecords(cs, &records, CSCOPE_RECORD_SIZE);
	QSignalSpy finished(&cs, SIGNAL(finished(uint)));
	cs.query(CscopeTool::Calling, QStringLiteral("log_msg"));
	QVERIFY(finished.wait(10000));
	CscopeTool::setSupArgs(0);

	QByteArray baExpected = readFile(sSourceDir
		+ QStringLiteral("/tests/tooldata/fixtures/cscope/query-L3-log_msg.out"));
	baExpected.replace("$SAMPLE", dir.path().toUtf8());
	QCOMPARE(records, expectedCscope(baExpected));
}

void TestFrontends::makeEndToEnd()
{
	if (QStandardPaths::findExecutable(QStringLiteral("make")).isEmpty() ||
		QStandardPaths::findExecutable(QStringLiteral("cc")).isEmpty())
		QSKIP("make or cc not installed");

	QTemporaryDir dir;
	QProcess cp;
	cp.start(QStringLiteral("cp"), { QStringLiteral("-R"),
		sSourceDir + QStringLiteral("/tests/tooldata/sample/."), dir.path() });
	QVERIFY(cp.waitForFinished());

	MakeFrontend mk;
	QList<QStringList> links;
	connect(&mk, qOverload<const QString&, const QString&, const QString&>(
			&MakeFrontend::error), &mk,
		[&links](const QString &f, const QString &l, const QString &) {
			links.append({ f, l });
		});
	QSignalSpy finished(&mk, SIGNAL(finished(uint)));
	// Real make (4.x on current systems: straight quotes), through /bin/sh -c
	// with 2>&1 so compiler diagnostics reach the parser.
	QVERIFY(mk.run(QStringLiteral("make"), { QStringLiteral("make"),
		QStringLiteral("broken"), QStringLiteral("CFLAGS=-fdiagnostics-color=never") },
		dir.path()));
	QVERIFY(finished.wait(60000));

	const QString sExpected = QFileInfo(dir.path()).canonicalFilePath()
		+ QStringLiteral("/src/util/broken.c");
	QStringList slFiles;
	for (const QStringList &link : links)
		slFiles += QFileInfo(link.at(0)).canonicalFilePath();
	QVERIFY2(slFiles.contains(sExpected), qPrintable(slFiles.join(", ")));
}

QTEST_GUILESS_MAIN(TestFrontends)

#include "tst_frontends.moc"
