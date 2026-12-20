/*
 * tst_classquery: Qt Test for the class data (src/frontends/classindex.cpp and
 * src/frontends/classquery.cpp).
 *
 * The queries run on recorded output of Universal Ctags for the sources in
 * tests/tooldata/classes (tests/tooldata/capture-fixtures.sh), so they need no
 * ctags. The builds use the real ctags if it is Universal Ctags, and are skipped
 * otherwise.
 *
 * See docs/front-ends.md.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "frontends/basetool.h"
#include "frontends/classindex.h"
#include "frontends/classquery.h"
#include "frontends/ctagstool.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

/** Time limit for a build or a query, in milliseconds. */
const int TIMEOUT = 20000;

/** The recorded class data. */
const QString s_sRecorded = QStringLiteral(KSCOPE_SOURCE_DIR
	"/tests/tooldata/fixtures/classes/");

/** The sources of the recorded data. */
const QString s_sSources = QStringLiteral(KSCOPE_SOURCE_DIR
	"/tests/tooldata/classes/");

/**
 * Writes a file.
 * @param	sPath	The path
 * @param	baData	The contents
 * @return	true if successful
 */
bool writeFile(const QString& sPath, const QByteArray& baData)
{
	QFile file(sPath);

	return file.open(QIODevice::WriteOnly) && file.write(baData) == baData.size();
}

/**
 * @param	sPath	The path of a file
 * @return	Its contents, empty if it cannot be read
 */
QByteArray readFile(const QString& sPath)
{
	QFile file(sPath);

	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

/**
 * Keeps the numbers of the queries that have ended. QSignalSpy would write its list
 * in the thread of the query, and miss a signal that comes before its wait().
 */
class DoneList : public QObject
{
public:
	explicit DoneList(const ClassQuery& query)
	{
		connect(&query, &ClassQuery::done, this, [this](uint nQuery) {
			m_listQueries << nQuery;
		}, Qt::QueuedConnection);
	}

	/**
	 * Waits until a query has ended.
	 * @return	true if successful, false after the time-out
	 */
	bool wait() const
	{
		return QTest::qWaitFor([this]() { return !m_listQueries.isEmpty(); },
			TIMEOUT);
	}

	/** The numbers, in the order of the signals. */
	QList<uint> m_listQueries;
};

/**
 * Runs a query and waits for its end.
 * @param	sFile	The path of the class data
 * @param	nType	The query
 * @param	sText	The text
 * @param	bCase	true if the case matters
 * @return	The records as "name file:line"
 */
QStringList ask(const QString& sFile, uint nType, const QString& sText,
	bool bCase = true)
{
	ClassQuery query;
	const DoneList done(query);
	QStringList slResult;

	query.start(sFile, nType, sText, bCase);
	if (!done.wait())
		return { QStringLiteral("timeout") };
	if (query.failed())
		return { QStringLiteral("failed") };

	for (const ClassRecord& rec : query.records()) {
		slResult << QStringLiteral("%1 %2:%3").arg(rec.sName,
			QFileInfo(rec.sFile).fileName()).arg(rec.nLine);
	}

	return slResult;
}

/**
 * Splits the expected records of a data row.
 * @param	sRecords	The records, separated by "; "
 * @return	The records
 */
QStringList records(const QString& sRecords)
{
	return sRecords.split(QStringLiteral("; "), Qt::SkipEmptyParts);
}

/**
 * Runs a build and waits for its end.
 * @param	index	The builder
 * @param	sDir	The project directory
 * @param	slFiles	The file list
 * @return	The number of errors, -1 if the build did not start or end
 */
int buildAndWait(ClassIndex& index, const QString& sDir, const QStringList& slFiles)
{
	QSignalSpy spyDone(&index, &Frontend::finished);
	QSignalSpy spyError(&index, &Frontend::error);

	if (!index.build(sDir, slFiles))
		return -1;
	if (spyDone.isEmpty() && !spyDone.wait(TIMEOUT))
		return -1;

	return spyError.count();
}

/** Warnings of kscope.frontend.classindex, in the order they were written. */
QStringList s_slWarnings;

/** The message handler before catchWarnings() was installed. */
QtMessageHandler s_oldHandler = nullptr;

/**
 * A message handler that keeps the warnings of the builds.
 */
void catchWarnings(QtMsgType type, const QMessageLogContext& context,
	const QString& sMsg)
{
	if (type == QtWarningMsg &&
		qstrcmp(context.category, "kscope.frontend.classindex") == 0) {
		s_slWarnings << sMsg;
	}

	s_oldHandler(type, context, sMsg);
}

} // namespace

class TestClassQuery : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void init();
	void cleanup();

	void nameKey_data();
	void nameKey();
	void splitParents();
	void splitMixins();
	void parseLine();
	void parsePattern_data();
	void parsePattern();
	void parseDamaged_data();
	void parseDamaged();

	void cpp_data();
	void cpp();
	void unnamedOwner();
	void recordText();
	void cTypes_data();
	void cTypes();
	void typedefs_data();
	void typedefs();
	void operatorOwner();
	void separators_data();
	void separators();
	void languages_data();
	void languages();
	void damagedFile();
	void emptyFile();
	void missingFile();
	void readError();
	void cancelQuery();
	void newQueryReplacesOld();

	void statusTable();
	void notReadyHandler();
	void buildSkipped();
	void buildReal();
	void buildOptions();
	void buildFails();
	void buildTwice_data();
	void buildTwice();
	void buildCancelled();
	void queryDuringBuild();
	void ownSources();

private:
	/** The ctags found by its names. */
	QString m_sCtags;

	/** true if it is Universal Ctags. */
	bool m_bUniversal = false;
};

/**
 * Looks for ctags as the program does.
 */
void TestClassQuery::initTestCase()
{
	CtagsTool tool;

	tool.verify();
	m_sCtags = tool.path();
	m_bUniversal = tool.result().bClassData;
	qInfo("ctags: %s, Universal Ctags: %d", qPrintable(m_sCtags), m_bUniversal);
	if (m_bUniversal) {
		QProcess proc;
		proc.start(m_sCtags, { QStringLiteral("--version") });
		proc.waitForFinished();
		qInfo("%s", proc.readLine().trimmed().constData());
	}
}

/**
 * Each test starts with the ctags that was found and without a project.
 */
void TestClassQuery::init()
{
	CtagsTool::setProgramPath(m_sCtags);
	CtagsTool::setExtraArgs(QString());
	CtagsTool::setClassData(m_bUniversal);
	BaseTool::setAvailable(BaseTool::Ctags, m_bUniversal);
	s_slWarnings.clear();
	s_oldHandler = qInstallMessageHandler(catchWarnings);
}

void TestClassQuery::cleanup()
{
	qInstallMessageHandler(s_oldHandler);
	ClassIndex::setNotReadyHandler(nullptr);
	ClassIndex::setProject(QString(), false);
}

void TestClassQuery::nameKey_data()
{
	QTest::addColumn<QString>("sName");
	QTest::addColumn<QString>("sKey");
	QTest::addColumn<QString>("sLast");

	QTest::newRow("plain") << "Dog" << "::Dog" << "Dog";
	QTest::newRow("C++") << "zoo::Dog" << "::zoo::Dog" << "Dog";
	QTest::newRow("global") << "::Dog" << "::Dog" << "Dog";
	QTest::newRow("Java") << "zoo.Dog" << "::zoo::Dog" << "Dog";
	QTest::newRow("PHP") << "\\Zoo\\Dog" << "::Zoo::Dog" << "Dog";
	QTest::newRow("template") << "zoo::Tmpl<a::b, c<d>>::In" << "::zoo::Tmpl::In"
		<< "In";
	QTest::newRow("space") << " zoo :: Tmpl <int> " << "::zoo::Tmpl" << "Tmpl";
	QTest::newRow("empty") << "" << "" << "";
	QTest::newRow("no name") << "::" << "" << "";
}

/**
 * Names of all languages get the same form.
 */
void TestClassQuery::nameKey()
{
	QFETCH(QString, sName);
	QFETCH(QString, sKey);
	QFETCH(QString, sLast);

	QCOMPARE(ClassQuery::nameKey(sName), sKey);
	QCOMPARE(ClassQuery::lastPart(sName), sLast);
}

/**
 * Commas in brackets do not separate parents, and options are no parents.
 */
void TestClassQuery::splitParents()
{
	QCOMPARE(ClassQuery::splitParents(QStringLiteral("::Dog,Base<int,Pair<a,b>>, C")),
		(QStringList { "::Dog", "Base<int,Pair<a,b>>", "C" }));
	QCOMPARE(ClassQuery::splitParents(QStringLiteral("namedtuple(a, [b, c]), D")),
		(QStringList { "namedtuple(a, [b, c])", "D" }));
	QCOMPARE(ClassQuery::splitParents(QStringLiteral("Thing, metaclass=abc.Meta")),
		QStringList { "Thing" });
	QCOMPARE(ClassQuery::splitParents(QStringLiteral(" ,, ")), QStringList());
}

/**
 * The kind of a Ruby mixin is left out.
 */
void TestClassQuery::splitMixins()
{
	QCOMPARE(ClassQuery::splitMixins(QStringLiteral("include:M,prepend:A::N,B::C")),
		(QStringList { "M", "A::N", "B::C" }));
}

/**
 * Fields are found by name, in any order; unknown ones are ignored.
 */
void TestClassQuery::parseLine()
{
	ClassTag tag;
	const QByteArray baLine("Cat\tdir\\tname/c.php\t/^class Cat$/;\"\tline:7\tnew:x\t"
		"inherits:Animal,\\\\Big\\\\X\tflag\tscope:namespace:Zoo\\\\Big\t"
		"access:public\tmixin:include:M\ttyperef:struct:a::b *\tlanguage:PHP\t"
		"kind:class");

	QVERIFY(tag.parse(baLine));
	QCOMPARE(tag.baName.toByteArray(), QByteArray("Cat"));
	QCOMPARE(ClassTag::unescape(tag.baFile), QStringLiteral("dir\tname/c.php"));
	QCOMPARE(tag.baKind.toByteArray(), QByteArray("class"));
	QCOMPARE(tag.baLanguage.toByteArray(), QByteArray("PHP"));
	QCOMPARE(tag.baScopeKind.toByteArray(), QByteArray("namespace"));
	QCOMPARE(ClassTag::unescape(tag.baScope), QStringLiteral("Zoo\\Big"));
	QCOMPARE(ClassTag::unescape(tag.baInherits), QStringLiteral("Animal,\\Big\\X"));
	QCOMPARE(tag.baMixin.toByteArray(), QByteArray("include:M"));
	QCOMPARE(tag.baTyperef.toByteArray(), QByteArray("struct:a::b *"));
	QCOMPARE(tag.nLine, 7u);
	QVERIFY(tag.bAccess);
	QCOMPARE(ClassTag::unescape("a\\x21\\x"), QStringLiteral("a!\\x"));
}

void TestClassQuery::parsePattern_data()
{
	QTest::addColumn<QByteArray>("baPattern");
	QTest::addColumn<QString>("sText");

	QTest::newRow("plain") << QByteArray("/^\tint x;$/") << "int x;";
	QTest::newRow("tab") << QByteArray("/^int\tx;\t\\/\\/ a$/") << "int\tx;\t// a";
	QTest::newRow("end mark") << QByteArray("/^char *s = \";\"\t;\"\t;$/")
		<< "char *s = \";\"\t;\"\t;";
	QTest::newRow("backslash") << QByteArray("/^c = '\\\\\\\\';$/") << "c = '\\\\';";
	QTest::newRow("macro") << QByteArray("/^\tint x; \\\\$/") << "int x; \\";
	QTest::newRow("dollar") << QByteArray("/^int x; \\/\\/ 5\\$$/") << "int x; // 5$";
	QTest::newRow("cut") << QByteArray("/^int very_long/") << "int very_long";
	QTest::newRow("empty") << QByteArray("//") << "";
}

/**
 * The text of a line comes from the pattern.
 */
void TestClassQuery::parsePattern()
{
	QFETCH(QByteArray, baPattern);
	QFETCH(QString, sText);
	ClassTag tag;
	const QByteArray baLine = "x\ta.h\t" + baPattern +
		";\"\tkind:member\tline:3\tscope:class:A";

	QVERIFY(tag.parse(baLine));
	QCOMPARE(tag.text(), sText);
	QCOMPARE(tag.nLine, 3u);
	QCOMPARE(tag.baScope.toByteArray(), QByteArray("A"));
}

void TestClassQuery::parseDamaged_data()
{
	QTest::addColumn<QByteArray>("baLine");

	QTest::newRow("empty") << QByteArray("");
	QTest::newRow("name only") << QByteArray("x");
	QTest::newRow("no name") << QByteArray("\ta.h\t1;\"\tkind:class\tline:1");
	QTest::newRow("no address") << QByteArray("x\ta.h");
	QTest::newRow("open pattern") << QByteArray("x\ta.h\t/^class x");
	QTest::newRow("backslash at end") << QByteArray("x\ta.h\t/^class x\\");
	QTest::newRow("no fields") << QByteArray("x\ta.h\t/^class x$/");
	QTest::newRow("no kind") << QByteArray("x\ta.h\t1;\"\tline:1");
	QTest::newRow("no line") << QByteArray("x\ta.h\t1;\"\tkind:class");
}

/**
 * Damaged lines are refused.
 */
void TestClassQuery::parseDamaged()
{
	QFETCH(QByteArray, baLine);
	ClassTag tag;

	QVERIFY(!tag.parse(baLine));
}

void TestClassQuery::cpp_data()
{
	QTest::addColumn<int>("nType");
	QTest::addColumn<QString>("sText");
	QTest::addColumn<bool>("bCase");
	QTest::addColumn<QString>("sRecords");

	const QString sGlobalDog = "globalTag zoo.h:10; sit zoo.h:11";
	const QString sZooDog = "Breed zoo.h:71; speak zoo.h:72; slotBark zoo.h:73; "
		"age zoo.h:74; m_age zoo.h:77";
	const int nMembers = ClassQuery::Members;
	const int nOwner = ClassQuery::Owner;
	const int nParents = ClassQuery::Parents;
	const int nChildren = ClassQuery::Children;

	QTest::newRow("members") << nMembers << "Animal" << true
		<< "speak zoo.h:29; feed zoo.h:30; feed zoo.h:31; hungry zoo.h:34; "
		"slotWake zoo.h:37; m_weight zoo.h:40; Tail zoo.h:42; m_cage zoo.h:49; "
		"m_code zoo.h:50; m_place zoo.h:57; Small zoo.h:59; Large zoo.h:59";
	QTest::newRow("members of both") << nMembers << "Dog" << true
		<< sGlobalDog + "; " + sZooDog;
	QTest::newRow("members of the global one") << nMembers << "::Dog" << true
		<< sGlobalDog;
	QTest::newRow("members by full name") << nMembers << "zoo::Dog" << true << sZooDog;
	QTest::newRow("members, other case") << nMembers << "DOG" << true << "";
	QTest::newRow("members, case ignored") << nMembers << "DOG" << false
		<< sGlobalDog + "; " + sZooDog;
	QTest::newRow("members of a template") << nMembers << "Table<int, a::b>" << true
		<< "find zoo.h:20; m_last zoo.h:21";
	QTest::newRow("members of an enum") << nMembers << "Breed" << true
		<< "Collie zoo.h:71; Beagle zoo.h:71";
	QTest::newRow("members of a nested struct") << nMembers << "Animal::Tail" << true
		<< "length zoo.h:44";
	QTest::newRow("members without a declaration") << nMembers << "Ghost" << true
		<< "haunt zoo.cpp:23";
	QTest::newRow("members of a part of a name") << nMembers << "og" << true << "";
	QTest::newRow("members of nothing") << nMembers << "" << true << "";

	QTest::newRow("owner, overloaded") << nOwner << "feed" << true
		<< "zoo::Animal zoo.h:30; zoo::Animal zoo.h:31";
	QTest::newRow("owner, two classes") << nOwner << "speak" << true
		<< "zoo::Animal zoo.h:29; zoo::Dog zoo.h:72";
	QTest::newRow("owner, using namespace") << nOwner << "slotBark" << true
		<< "zoo::Dog zoo.h:73";
	QTest::newRow("owner, signal") << nOwner << "hungry" << true
		<< "zoo::Animal zoo.h:34";
	QTest::newRow("owner, unnamed union") << nOwner << "m_cage" << true
		<< "zoo::Animal zoo.h:49";
	QTest::newRow("owner, nested") << nOwner << "length" << true
		<< "zoo::Animal::Tail zoo.h:44";
	QTest::newRow("owner, no declaration") << nOwner << "haunt" << true
		<< "Ghost zoo.cpp:23";
	QTest::newRow("owner, case ignored") << nOwner << "GLOBALTAG" << false
		<< "Dog zoo.h:10";
	QTest::newRow("owner, with its class") << nOwner << "Animal::speak" << true
		<< "zoo::Animal zoo.h:29";
	QTest::newRow("owner, with its full class") << nOwner << "zoo::Dog::slotBark"
		<< true << "zoo::Dog zoo.h:73";
	QTest::newRow("owner, with a dot") << nOwner << "Dog.speak" << true
		<< "zoo::Dog zoo.h:72";
	QTest::newRow("owner, exact class") << nOwner << "::Dog::globalTag" << true
		<< "Dog zoo.h:10";
	// The definition has the scope "Dog" after "using namespace"
	QTest::newRow("owner, exact class without it") << nOwner << "::Dog::slotBark"
		<< true << "";
	QTest::newRow("owner, class around an unnamed union") << nOwner
		<< "Animal::m_cage" << true << "zoo::Animal zoo.h:49";
	QTest::newRow("owner, other class") << nOwner << "Walker::speak" << true << "";
	QTest::newRow("owner, end of a class") << nOwner << "og::speak" << true << "";
	QTest::newRow("owner, end of a name") << nOwner << "xspeak" << true << "";
	QTest::newRow("owner, no class") << nOwner << "::speak" << true << "";
	QTest::newRow("owner, class, other case") << nOwner << "dog::SPEAK" << true << "";
	QTest::newRow("owner, class, case ignored") << nOwner << "dog::SPEAK" << false
		<< "zoo::Dog zoo.h:72";
	QTest::newRow("owner of nothing") << nOwner << "" << true << "";
	QTest::newRow("owner of a class in a namespace") << nOwner << "Puppy" << true << "";

	QTest::newRow("parents") << nParents << "zoo::Dog" << true
		<< "Dog zoo.h:7; zoo::Animal zoo.h:24; zoo::Walker zoo.h:62";
	QTest::newRow("parents, only the global one") << nParents << "::Dog" << true << "";
	QTest::newRow("parents outside") << nParents << "Animal" << true
		<< "QObject zoo.h:24";
	QTest::newRow("parents, template") << nParents << "Register" << true
		<< "zoo::Table zoo.h:17; zoo::Walker zoo.h:62";
	QTest::newRow("parents, scope of the child") << nParents << "Puppy" << true
		<< "zoo::Dog zoo.h:68";
	QTest::newRow("parents, no scope") << nParents << "Poodle" << true << "Dog zoo.h:7";
	QTest::newRow("parents, struct") << nParents << "Sheep" << true
		<< "zoo::Animal zoo.h:24";

	QTest::newRow("children of both") << nChildren << "Dog" << true
		<< "zoo::Dog zoo.h:68; zoo::Puppy zoo.h:80; Poodle zoo.h:94";
	QTest::newRow("children of the global one") << nChildren << "::Dog" << true
		<< "zoo::Dog zoo.h:68; Poodle zoo.h:94";
	QTest::newRow("children by full name") << nChildren << "zoo::Dog" << true
		<< "zoo::Puppy zoo.h:80";
	QTest::newRow("children of a class outside") << nChildren << "QObject" << true
		<< "zoo::Animal zoo.h:24";
	QTest::newRow("children, case ignored") << nChildren << "qobject" << false
		<< "zoo::Animal zoo.h:24";
	QTest::newRow("children of a template") << nChildren << "Table" << true
		<< "zoo::Register zoo.h:86";
	QTest::newRow("children, none") << nChildren << "Register" << true << "";
}

/**
 * The queries on C++.
 */
void TestClassQuery::cpp()
{
	QFETCH(int, nType);
	QFETCH(QString, sText);
	QFETCH(bool, bCase);
	QFETCH(QString, sRecords);

	QCOMPARE(ask(s_sRecorded + "cpp.out", nType, sText, bCase), records(sRecords));
}

/**
 * The members of an unnamed struct that a member is declared with are not members
 * of the class around it.
 */
void TestClassQuery::unnamedOwner()
{
	const QStringList slOwner = ask(s_sRecorded + "cpp.out", ClassQuery::Owner, "y");

	QCOMPARE(slOwner.size(), 1);
	QVERIFY2(slOwner.at(0).startsWith("zoo::Animal::__anon"), qPrintable(slOwner.at(0)));
}

/**
 * A record has the absolute path and the text of the line.
 */
void TestClassQuery::recordText()
{
	ClassQuery query;
	const DoneList done(query);

	query.start(s_sRecorded + "cpp.out", ClassQuery::Owner, "age", true);
	QVERIFY(done.wait());
	QCOMPARE(query.records().size(), 1);
	QCOMPARE(query.records().at(0).sFile, s_sRecorded + "zoo.h");
	QCOMPARE(query.records().at(0).sText, QString("int age() const { return m_age; }"));
}

void TestClassQuery::cTypes_data()
{
	QTest::addColumn<int>("nType");
	QTest::addColumn<QString>("sText");
	QTest::addColumn<QString>("sRecords");

	const int nMembers = ClassQuery::Members;
	const int nOwner = ClassQuery::Owner;

	QTest::newRow("struct") << nMembers << "point" << "x shapes.c:3; y shapes.c:4";
	QTest::newRow("typedef") << nMembers << "point_t" << "x shapes.c:3; y shapes.c:4";
	QTest::newRow("unnamed") << nMembers << "circle_t"
		<< "signals shapes.c:10; center shapes.c:11";
	QTest::newRow("pointer") << nMembers << "grid_p" << "cells shapes.c:15";
	QTest::newRow("enum") << nMembers << "color_t" << "RED shapes.c:18; GREEN shapes.c:18";
	QTest::newRow("union") << nMembers << "value" << "number shapes.c:21; text shapes.c:22";
	QTest::newRow("owner") << nOwner << "x" << "point shapes.c:3";
	QTest::newRow("unnamed owner") << nOwner << "signals" << "circle_t shapes.c:10";
	QTest::newRow("owner, typedef") << nOwner << "point_t.x" << "point shapes.c:3";
	QTest::newRow("owner, unnamed typedef") << nOwner << "circle_t.signals"
		<< "circle_t shapes.c:10";
	QTest::newRow("parents") << int(ClassQuery::Parents) << "point" << "";
}

/**
 * Structures, unions and enumerations of C, and their typedefs.
 */
void TestClassQuery::cTypes()
{
	QFETCH(int, nType);
	QFETCH(QString, sText);
	QFETCH(QString, sRecords);

	QCOMPARE(ask(s_sRecorded + "c.out", nType, sText), records(sRecords));
}

void TestClassQuery::typedefs_data()
{
	QTest::addColumn<int>("nType");
	QTest::addColumn<QString>("sText");
	QTest::addColumn<QString>("sRecords");

	const int nMembers = ClassQuery::Members;
	const int nChildren = ClassQuery::Children;

	// "typedef struct foo foo" must not lead to zoo::foo
	QTest::newRow("same name") << nMembers << "::foo" << "global a.cpp:7";
	QTest::newRow("nested name") << nMembers << "zoo::foo" << "nested a.cpp:1";
	QTest::newRow("typedef") << nMembers << "Bar" << "a a.cpp:1";
	QTest::newRow("using") << nMembers << "Baz" << "a a.cpp:1";
	QTest::newRow("const") << nMembers << "Fixed" << "a a.cpp:1";
	QTest::newRow("no class") << nMembers << "Number" << "";
	QTest::newRow("children") << nChildren << "zoo::Foo" << "D a.cpp:5; E a.cpp:6";
	QTest::newRow("parents") << int(ClassQuery::Parents) << "D" << "zoo::Foo a.cpp:1";
}

/**
 * Typedefs and aliases of C++ classes, which Ctags writes as "typename", and a
 * typedef with the name of its type.
 */
void TestClassQuery::typedefs()
{
	QFETCH(int, nType);
	QFETCH(QString, sText);
	QFETCH(QString, sRecords);
	QTemporaryDir dir;
	const QString sFile = dir.filePath("cscope.tags");
	const auto line = [](const char* szName, int nLine, const char* szKind,
		const char* szFields) {
		return QByteArray(szName) + "\ta.cpp\t/^x$/;\"\tkind:" + szKind + "\tline:" +
			QByteArray::number(nLine) + "\tlanguage:C++" + szFields + '\n';
	};

	QVERIFY(writeFile(sFile,
		line("Foo", 1, "struct", "\tscope:namespace:zoo") +
		line("a", 1, "member", "\tscope:struct:zoo::Foo\taccess:public") +
		line("foo", 1, "struct", "\tscope:namespace:zoo") +
		line("nested", 1, "member", "\tscope:struct:zoo::foo\taccess:public") +
		line("Bar", 2, "typedef", "\ttyperef:typename:zoo::Foo") +
		line("Baz", 3, "typedef", "\ttyperef:typename:zoo::Foo") +
		line("Fixed", 3, "typedef", "\ttyperef:typename:const zoo::Foo *") +
		line("Number", 4, "typedef", "\ttyperef:typename:int") +
		line("D", 5, "class", "\tinherits:Bar") +
		line("E", 6, "class", "\tinherits:Baz") +
		line("foo", 7, "struct", "") +
		line("global", 7, "member", "\tscope:struct:foo\taccess:public") +
		line("foo", 8, "typedef", "\ttyperef:struct:foo")));
	QCOMPARE(ask(sFile, nType, sText), records(sRecords));
}

/**
 * The name of a conversion operator has a separator itself.
 */
void TestClassQuery::operatorOwner()
{
	QTemporaryDir dir;
	const QString sFile = dir.filePath("cscope.tags");

	QVERIFY(writeFile(sFile, "operator std::string\ta.h\t/^x$/;\"\tkind:prototype\t"
		"line:3\tlanguage:C++\tscope:class:a::Text\taccess:public\n"));
	QCOMPARE(ask(sFile, ClassQuery::Owner, "operator std::string"),
		QStringList { "a::Text a.h:3" });
	QCOMPARE(ask(sFile, ClassQuery::Owner, "Text::operator std::string"),
		QStringList { "a::Text a.h:3" });
}

void TestClassQuery::separators_data()
{
	QTest::addColumn<QByteArray>("baLanguage");
	QTest::addColumn<QString>("sName");

	QTest::newRow("cpp") << QByteArray("C++") << "Outer::Inner";
	QTest::newRow("rs") << QByteArray("Rust") << "Outer::Inner";
	QTest::newRow("php") << QByteArray("PHP") << "Outer\\Inner";
	QTest::newRow("py") << QByteArray("Python") << "Outer.Inner";
	QTest::newRow("rb") << QByteArray("Ruby") << "Outer.Inner";
}

/**
 * Without any scope of several parts, names still have the separator of Ctags.
 */
void TestClassQuery::separators()
{
	QFETCH(QByteArray, baLanguage);
	QFETCH(QString, sName);
	QTemporaryDir dir;
	const QString sFile = dir.filePath("cscope.tags");

	QVERIFY(writeFile(sFile, "Inner\ta\t/^x$/;\"\tkind:class\tline:2\tlanguage:" +
		baLanguage + "\tscope:class:Outer\tinherits:Base\n"));
	QCOMPARE(ask(sFile, ClassQuery::Children, "Base"), QStringList { sName + " a:2" });
}

void TestClassQuery::languages_data()
{
	QTest::addColumn<QString>("sClass");
	QTest::addColumn<QString>("sMembers");
	QTest::addColumn<QString>("sMember");
	QTest::addColumn<QString>("sOwner");
	QTest::addColumn<QString>("sParents");
	QTest::addColumn<QString>("sChildren");

	QTest::newRow("java") << "Dog" << "age Zoo.java:13; feed Zoo.java:14; Collar Zoo.java:15"
		<< "size" << "Dog.Collar Zoo.java:16"
		<< "Animal Zoo.java:7; Feedable Zoo.java:3" << "Dog Zoo.java:12";
	QTest::newRow("cs") << "Dog" << "age Zoo.cs:12; Feed Zoo.cs:13"
		<< "Weight" << "Zoo.Animal Zoo.cs:7"
		<< "Zoo.Animal Zoo.cs:6; Zoo.IFeedable Zoo.cs:2" << "Zoo.Dog Zoo.cs:11";
	QTest::newRow("ts") << "Dog" << "age zoo.ts:11; feed zoo.ts:12"
		<< "weight" << "Animal zoo.ts:6"
		<< "Animal zoo.ts:5; Feedable zoo.ts:1" << "Dog zoo.ts:10";
	QTest::newRow("php") << "Big\\Cat" << "age zoo.php:14; feed zoo.php:15"
		<< "weight" << "Zoo\\Big\\Animal zoo.php:9"
		<< "Zoo\\Big\\Animal zoo.php:8; Zoo\\Big\\Feedable zoo.php:4"
		<< "Zoo\\Big\\Cat zoo.php:13";
	QTest::newRow("js") << "Dog" << "feed zoo.js:6" << "speak" << "Animal zoo.js:2"
		<< "Animal zoo.js:1" << "Dog zoo.js:5";
	QTest::newRow("py") << "Dog" << "feed zoo.py:12; Collar zoo.py:15"
		<< "size" << "Dog.Collar zoo.py:16"
		<< "Animal zoo.py:4; dict zoo.py:11" << "Dog zoo.py:11";
	QTest::newRow("rb") << "Dog" << "bark zoo.rb:14" << "speak" << "Animal zoo.rb:7"
		<< "Animal zoo.rb:6; Feedable zoo.rb:1" << "Dog zoo.rb:11";
	QTest::newRow("go") << "zoo.Dog" << "Animal zoo.go:8; age zoo.go:9"
		<< "weight" << "zoo.Animal zoo.go:4" << "" << "";
	QTest::newRow("rs") << "Dog" << "age zoo.rs:6; feed zoo.rs:10"
		<< "age" << "Dog zoo.rs:6" << "" << "";
	QTest::newRow("kt") << "zoo.Dog" << "name Zoo.kt:7; age Zoo.kt:8; feed Zoo.kt:9"
		<< "age" << "zoo.Dog Zoo.kt:8" << "" << "";
}

/**
 * The four queries in each language; ctags gives no parents for the last three.
 */
void TestClassQuery::languages()
{
	QFETCH(QString, sClass);
	QFETCH(QString, sMembers);
	QFETCH(QString, sMember);
	QFETCH(QString, sOwner);
	QFETCH(QString, sParents);
	QFETCH(QString, sChildren);
	const QString sFile = s_sRecorded + QTest::currentDataTag() + ".out";
	const QStringList slMembers = ask(sFile, ClassQuery::Members, sClass);
	const QStringList slParents = ask(sFile, ClassQuery::Parents, sClass);
	const QStringList slChildren = ask(sFile, ClassQuery::Children, "Animal");

	qInfo("%s: members %d, parents %d, children %d", QTest::currentDataTag(),
		int(slMembers.size()), int(slParents.size()), int(slChildren.size()));
	QCOMPARE(slMembers, records(sMembers));
	QCOMPARE(ask(sFile, ClassQuery::Owner, sMember), records(sOwner));
	QCOMPARE(slParents, records(sParents));
	QCOMPARE(slChildren, records(sChildren));
}

/**
 * Damaged lines are skipped, and the others still count.
 */
void TestClassQuery::damagedFile()
{
	QTemporaryDir dir;
	const QString sFile = dir.filePath("cscope.tags");

	QVERIFY(writeFile(sFile, "garbage\n\nx\ta.h\t/^int x;\n"
		"x\ta.h\t/^int x;$/;\"\tkind:member\tline:2\tscope:class:A\n"
		"y\ta.h\t/^int y;$/;\"\tkind:member\tline:3\tscope:class:A"));
	QCOMPARE(ask(sFile, ClassQuery::Members, "A"), (QStringList { "x a.h:2", "y a.h:3" }));
}

/**
 * An empty file has no classes, which is no error.
 */
void TestClassQuery::emptyFile()
{
	QTemporaryDir dir;
	const QString sFile = dir.filePath("cscope.tags");

	QVERIFY(writeFile(sFile, QByteArray()));
	QCOMPARE(ask(sFile, ClassQuery::Children, "A"), QStringList());
}

/**
 * A missing file is an error.
 */
void TestClassQuery::missingFile()
{
	QTemporaryDir dir;

	QCOMPARE(ask(dir.filePath("cscope.tags"), ClassQuery::Members, "A"),
		QStringList { "failed" });
}

/**
 * A cancelled query ends soon and is not reported.
 */
void TestClassQuery::cancelQuery()
{
	QTemporaryDir dir;
	const QString sFile = dir.filePath("cscope.tags");
	QByteArray baData;
	ClassQuery query;
	const DoneList done(query);

	for (int i = 0; i < 300000; i++) {
		baData += "x\ta.h\t/^int x;$/;\"\tkind:member\tline:" +
			QByteArray::number(i + 1) + "\tscope:class:A\n";
	}
	QVERIFY(writeFile(sFile, baData));

	query.start(sFile, ClassQuery::Members, "A", true);
	query.cancel();
	QVERIFY(query.isFinished());
	QVERIFY(query.records().isEmpty());
	QTest::qWait(50);
	QVERIFY(done.m_listQueries.isEmpty());
}

/**
 * A new query replaces the one that is running; its number tells them apart.
 */
void TestClassQuery::newQueryReplacesOld()
{
	ClassQuery query;
	const DoneList done(query);
	const QString sFile = s_sRecorded + "cpp.out";

	const uint nOld = query.start(sFile, ClassQuery::Members, "Dog", true);
	const uint nNew = query.start(sFile, ClassQuery::Members, "Walker", true);
	QVERIFY(nOld != nNew);
	QTRY_VERIFY_WITH_TIMEOUT(done.m_listQueries.contains(nNew), TIMEOUT);
	QCOMPARE(query.records().size(), 1);
	QCOMPARE(query.records().at(0).sName, QString("walk"));
}

/**
 * The status in each state of the tool and the data.
 */
void TestClassQuery::statusTable()
{
	QTemporaryDir dir;

	BaseTool::setAvailable(BaseTool::Ctags, false);
	CtagsTool::setClassData(false);
	ClassIndex::setProject(dir.path(), false);
	QCOMPARE(ClassIndex::status(), ClassIndex::NoCtags);

	BaseTool::setAvailable(BaseTool::Ctags, true);
	QCOMPARE(ClassIndex::status(), ClassIndex::OldCtags);

	CtagsTool::setClassData(true);
	QCOMPARE(ClassIndex::status(), ClassIndex::NoData);

	QVERIFY(writeFile(ClassIndex::filePath(dir.path()), QByteArray()));
	QCOMPARE(ClassIndex::status(), ClassIndex::Ready);

	ClassIndex::setProject(dir.path(), true);
	QCOMPARE(ClassIndex::status(), ClassIndex::Temporary);

	ClassIndex::setProject(QString(), false);
	QCOMPARE(ClassIndex::status(), ClassIndex::NoData);
}

/**
 * The handler is called once for each refused query, and not for others.
 */
void TestClassQuery::notReadyHandler()
{
	QTemporaryDir dir;
	QList<ClassIndex::Status> listSeen;

	BaseTool::setAvailable(BaseTool::Ctags, true);
	CtagsTool::setClassData(true);
	ClassIndex::setProject(dir.path(), false);
	ClassIndex::setNotReadyHandler([&](ClassIndex::Status status) {
		listSeen << status;
	});
	QVERIFY(!ClassIndex::ensureReady());
	QCOMPARE(listSeen, QList<ClassIndex::Status> { ClassIndex::NoData });

	QVERIFY(writeFile(ClassIndex::filePath(dir.path()), QByteArray()));
	QVERIFY(ClassIndex::ensureReady());
	QCOMPARE(listSeen.size(), 1);
}

/**
 * Without Universal Ctags, a build does nothing and tells nobody.
 */
void TestClassQuery::buildSkipped()
{
	QTemporaryDir dir;
	ClassIndex index;
	int nRefused = 0;

	BaseTool::setUnavailableHandler([&](BaseTool::Kind) { nRefused++; });
	ClassIndex::setNotReadyHandler([&](ClassIndex::Status) { nRefused++; });
	BaseTool::setAvailable(BaseTool::Ctags, false);
	CtagsTool::setClassData(true);
	QVERIFY(!index.build(dir.path(), { s_sSources + "zoo.h" }));

	BaseTool::setAvailable(BaseTool::Ctags, true);
	CtagsTool::setClassData(false);
	QVERIFY(!index.build(dir.path(), { s_sSources + "zoo.h" }));
	BaseTool::setUnavailableHandler(nullptr);

	QVERIFY(!index.isRunning());
	QCOMPARE(nRefused, 0);
	QVERIFY(QDir(dir.path()).isEmpty());
	QVERIFY(s_slWarnings.isEmpty());
}

/**
 * A build with a path with a space, a quoted entry and an option of cscope. ctags
 * writes no messages, and a missing file is no error.
 */
void TestClassQuery::buildReal()
{
	if (!m_bUniversal)
		QSKIP("Universal Ctags not found");

	QTemporaryDir dir;
	const QString sProject = dir.filePath("my project");
	const QString sSource = sProject + "/a zoo.h";
	ClassIndex index;

	QVERIFY(QDir().mkpath(sProject));
	QVERIFY(QFile::copy(s_sSources + "zoo.h", sSource));
	ClassIndex::setProject(sProject, false);
	QCOMPARE(buildAndWait(index, sProject, { "-k", s_sSources + "shapes.c",
		'"' + sSource + '"' }), 0);
	QVERIFY2(s_slWarnings.isEmpty(), qPrintable(s_slWarnings.join('\n')));
	QCOMPARE(ClassIndex::status(), ClassIndex::Ready);
	QVERIFY(!QFile::exists(ClassIndex::filePath() + ".new"));
	QCOMPARE(ask(ClassIndex::filePath(), ClassQuery::Children, "zoo::Dog"),
		QStringList { "zoo::Puppy a zoo.h:80" });
	QCOMPARE(ask(ClassIndex::filePath(), ClassQuery::Members, "value").size(), 2);

	QCOMPARE(buildAndWait(index, sProject, { sProject + "/gone.h", sSource }), 0);
	QVERIFY(!s_slWarnings.isEmpty());
	QCOMPARE(ask(ClassIndex::filePath(), ClassQuery::Members, "Walker"),
		QStringList { "walk a zoo.h:65" });
	QCOMPARE(ask(ClassIndex::filePath(), ClassQuery::Members, "value"), QStringList());

	// An empty list keeps the data
	QVERIFY(!index.build(sProject, {}));
	QCOMPARE(ClassIndex::status(), ClassIndex::Ready);
}

/**
 * The options of the project for languages count, and others, which would break
 * the output, do not.
 */
void TestClassQuery::buildOptions()
{
	if (!m_bUniversal)
		QSKIP("Universal Ctags not found");

	QTemporaryDir dir;
	const QString sSource = dir.filePath("a.zoo");
	ClassIndex index;

	QVERIFY(QFile::copy(s_sSources + "zoo.h", sSource));
	CtagsTool::setExtraArgs("-x --langmap=c++:+.zoo --excmd=n");
	QCOMPARE(buildAndWait(index, dir.path(), { sSource }), 0);
	QCOMPARE(ask(ClassIndex::filePath(dir.path()), ClassQuery::Members, "Walker"),
		QStringList { "walk a.zoo:65" });

	CtagsTool::setExtraArgs(QString());
	QCOMPARE(buildAndWait(index, dir.path(), { sSource }), 0);
	QCOMPARE(ask(ClassIndex::filePath(dir.path()), ClassQuery::Members, "Walker"),
		QStringList());
}

/**
 * A program that fails keeps the old data and leaves no other file.
 */
void TestClassQuery::buildFails()
{
	QTemporaryDir dir, dirBin;
	const QString sFake = dirBin.filePath("ctags");
	const QString sFile = ClassIndex::filePath(dir.path());
	ClassIndex index;

	QVERIFY(writeFile(sFake, "#!/bin/sh\ncat > /dev/null\n"
		"echo half > cscope.tags.new\nexit 1\n"));
	QVERIFY(QFile::setPermissions(sFake, QFile::ReadOwner | QFile::WriteOwner |
		QFile::ExeOwner));
	QVERIFY(writeFile(sFile, "old"));
	QVERIFY(writeFile(sFile + ".new", "left over"));
	BaseTool::setAvailable(BaseTool::Ctags, true);
	CtagsTool::setClassData(true);
	CtagsTool::setProgramPath(sFake);

	QCOMPARE(buildAndWait(index, dir.path(), { "a.h" }), 1);
	QCOMPARE(readFile(sFile), QByteArray("old"));
	QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList { "cscope.tags" });

	// A program that does not start
	CtagsTool::setProgramPath(dirBin.filePath("missing"));
	QCOMPARE(buildAndWait(index, dir.path(), { "a.h" }), -1);
	QCOMPARE(readFile(sFile), QByteArray("old"));
}

/**
 * A file that can be opened, but not read, is an error and no endless loop.
 */
void TestClassQuery::readError()
{
	const QString sFile = "/proc/self/mem";
	QFile file(sFile);

	if (!file.open(QIODevice::ReadOnly) || !file.readLine().isEmpty() ||
		file.error() == QFileDevice::NoError) {
		QSKIP("no file that cannot be read");
	}
	QCOMPARE(ask(sFile, ClassQuery::Members, "Dog"), QStringList { "failed" });
}

void TestClassQuery::buildTwice_data()
{
	QTest::addColumn<bool>("bFail");

	QTest::newRow("good") << false;
	QTest::newRow("first one fails") << true;
}

/**
 * Builds that are asked for during a build do not stop it: its data can be used, and
 * one more build follows with the last list.
 */
void TestClassQuery::buildTwice()
{
	QFETCH(bool, bFail);
	QTemporaryDir dir, dirBin;
	const QString sFake = dirBin.filePath("ctags");
	const QByteArray baBin = dirBin.path().toLocal8Bit();
	ClassIndex index;
	QSignalSpy spyDone(&index, &Frontend::finished);
	QSignalSpy spyError(&index, &Frontend::error);

	// Each run copies the list, and ends when the file with its number exists
	QVERIFY(writeFile(sFake, "#!/bin/sh\ncd '" + baBin + "' || exit 2\n"
		"echo run >> runs\nn=$(grep -c run runs)\ncd \"$OLDPWD\"\n"
		"cat > cscope.tags.new\n: > '" + baBin + "'/started$n\n"
		"while [ ! -e '" + baBin + "'/end$n ]; do sleep 0.02; done\n" +
		(bFail ? "[ $n != 1 ]\n" : "")));
	QVERIFY(QFile::setPermissions(sFake, QFile::ReadOwner | QFile::WriteOwner |
		QFile::ExeOwner));
	BaseTool::setAvailable(BaseTool::Ctags, true);
	CtagsTool::setClassData(true);
	CtagsTool::setProgramPath(sFake);
	ClassIndex::setProject(dir.path(), false);

	QVERIFY(index.build(dir.path(), { "first.h" }));
	QTRY_VERIFY(QFile::exists(dirBin.filePath("started1")));
	QCOMPARE(ClassIndex::status(), ClassIndex::Building);
	QVERIFY(index.build(dir.path(), { "second.h" }));
	// Ctags would take a name with a dash for an option
	QVERIFY(index.build(dir.path(), { "third.h", "-k", "\"-odd.h\"" }));

	QVERIFY(writeFile(dirBin.filePath("end1"), ""));
	QTRY_VERIFY(QFile::exists(dirBin.filePath("started2")));
	QCOMPARE(readFile(ClassIndex::filePath()),
		bFail ? QByteArray() : QByteArray("first.h\n"));
	QCOMPARE(ClassIndex::status(), bFail ? ClassIndex::Building : ClassIndex::Ready);
	QCOMPARE(spyDone.count(), 0);

	QVERIFY(writeFile(dirBin.filePath("end2"), ""));
	QTRY_COMPARE(spyDone.count(), 1);
	QCOMPARE(readFile(ClassIndex::filePath()), QByteArray("third.h\n./-odd.h\n"));
	QCOMPARE(ClassIndex::status(), ClassIndex::Ready);
	QVERIFY(!index.isRunning());
	QCOMPARE(readFile(dirBin.filePath("runs")), QByteArray("run\nrun\n"));
	QCOMPARE(spyError.count(), bFail ? 1 : 0);
}

/**
 * A cancelled build ends at once and leaves nothing behind.
 */
void TestClassQuery::buildCancelled()
{
	QTemporaryDir dir, dirBin;
	const QString sFake = dirBin.filePath("ctags");
	ClassIndex index;
	QSignalSpy spyError(&index, &Frontend::error);

	QVERIFY(writeFile(sFake, "#!/bin/sh\necho half > cscope.tags.new\nexec sleep 60\n"));
	QVERIFY(QFile::setPermissions(sFake, QFile::ReadOwner | QFile::WriteOwner |
		QFile::ExeOwner));
	BaseTool::setAvailable(BaseTool::Ctags, true);
	CtagsTool::setClassData(true);
	CtagsTool::setProgramPath(sFake);
	ClassIndex::setProject(dir.path(), false);

	QVERIFY(index.build(dir.path(), { "a.h" }));
	QTRY_VERIFY(QFile::exists(dir.filePath("cscope.tags.new")));
	index.cancel();
	QVERIFY(!index.isRunning());
	QVERIFY(QDir(dir.path()).isEmpty());
	QCOMPARE(ClassIndex::status(), ClassIndex::NoData);
	QCOMPARE(spyError.count(), 0);
}

/**
 * Queries read the old data until the new one is complete.
 */
void TestClassQuery::queryDuringBuild()
{
	QTemporaryDir dir, dirBin;
	const QString sFake = dirBin.filePath("ctags");
	ClassIndex index;

	QVERIFY(writeFile(sFake, "#!/bin/sh\necho half > cscope.tags.new\nexec sleep 60\n"));
	QVERIFY(QFile::setPermissions(sFake, QFile::ReadOwner | QFile::WriteOwner |
		QFile::ExeOwner));
	QVERIFY(QFile::copy(s_sRecorded + "cpp.out", ClassIndex::filePath(dir.path())));
	BaseTool::setAvailable(BaseTool::Ctags, true);
	CtagsTool::setClassData(true);
	CtagsTool::setProgramPath(sFake);
	ClassIndex::setProject(dir.path(), false);

	QVERIFY(index.build(dir.path(), { "a.h" }));
	QTRY_VERIFY(QFile::exists(dir.filePath("cscope.tags.new")));
	QCOMPARE(ClassIndex::status(), ClassIndex::Ready);
	QCOMPARE(ask(ClassIndex::filePath(), ClassQuery::Children, "zoo::Dog"),
		QStringList { "zoo::Puppy zoo.h:80" });
}

/**
 * The sources of KScope itself.
 */
void TestClassQuery::ownSources()
{
	if (!m_bUniversal)
		QSKIP("Universal Ctags not found");

	QTemporaryDir dir;
	QStringList slFiles;
	QDirIterator itr(QStringLiteral(KSCOPE_SOURCE_DIR "/src"), { "*.h", "*.cpp" },
		QDir::Files, QDirIterator::Subdirectories);
	ClassIndex index;

	while (itr.hasNext())
		slFiles << itr.next();
	QCOMPARE(buildAndWait(index, dir.path(), slFiles), 0);
	QVERIFY2(s_slWarnings.isEmpty(), qPrintable(s_slWarnings.join('\n')));

	const QString sFile = ClassIndex::filePath(dir.path());
	const QStringList slChildren = ask(sFile, ClassQuery::Children, "QueryView");
	QVERIFY2(!slChildren.filter("TreeWidget treewidget.h:").isEmpty(),
		qPrintable(slChildren.join('\n')));
	QVERIFY(!ask(sFile, ClassQuery::Children, "QDialog").isEmpty());

	// Each of the three is listed once, although it is also defined in a .cpp file
	QStringList slOwners;
	for (const QString& sOwner : ask(sFile, ClassQuery::Owner, "slotFindDef"))
		slOwners << sOwner.section(' ', 0, 0);
	slOwners.sort();
	QCOMPARE(slOwners, (QStringList { "GraphWidget", "QueryResultsMenu", "QueryView" }));
}

QTEST_GUILESS_MAIN(TestClassQuery)

#include "tst_classquery.moc"
