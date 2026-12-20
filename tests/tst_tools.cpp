/*
 * tst_tools: Qt Test for the checks of the external tools (src/frontends/basetool.cpp
 * and the checks of cscopetool.cpp, ctagstool.cpp and dottool.cpp).
 *
 * Technique: fake programs are shell scripts written into a QTemporaryDir. They use
 * only shell built-ins, because the candidate tests set PATH to that directory, where
 * cat or sleep are not found. The hanging fake runs /bin/sleep through exec, so that
 * killing it after the time-out also ends the sleeping process.
 *
 * See docs/front-ends.md.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "frontends/basetool.h"
#include "frontends/cscopetool.h"
#include "frontends/ctagstool.h"
#include "frontends/dottool.h"
#include "query/queryview.h"
#include "query/queryviewdriver.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

/**
 * A tool whose check runs the program with --probe and passes when it prints "ok".
 */
class TTool : public BaseTool
{
public:
	TTool() : BaseTool(1) {}

	Kind kind() const override { return Cscope; }

	QStringList candidates() const override
	{
		return { QStringLiteral("ttool-a"), QStringLiteral("ttool-b") };
	}

protected:
	bool checkProgram(const QString& sProgram, QString* pReason) override
	{
		QByteArray baOut;
		int nExit = 0;

		if (!runProgram(sProgram, { QStringLiteral("--probe") }, QByteArray(),
			&baOut, &nExit, pReason)) {
			return false;
		}

		if (baOut.trimmed() != "ok") {
			*pReason = QStringLiteral("wrong output");
			return false;
		}

		return true;
	}

	ParseResult parseStdout(QString&, ParserDelim) override { return DiscardToken; }
};

/**
 * Writes a shell script into a directory.
 * @param	sDir	The directory
 * @param	sName	The file name
 * @param	sBody	The script after the #! line
 * @param	bExec	Whether the file is made executable
 * @return	The path of the script
 */
QString writeFake(const QString& sDir, const QString& sName, const QString& sBody,
	bool bExec = true)
{
	const QString sPath = sDir + QLatin1Char('/') + sName;
	QFile file(sPath);

	if (!file.open(QIODevice::WriteOnly))
		qFatal("cannot write %s", qPrintable(sPath));
	file.write("#!/bin/sh\n");
	file.write(sBody.toUtf8());
	file.write("\n");
	file.close();

	QFile::Permissions perm = QFile::ReadOwner | QFile::WriteOwner;
	if (bExec)
		perm |= QFile::ExeOwner;
	file.setPermissions(perm);
	return sPath;
}

const QString sPasses = QStringLiteral("echo ok");
const QString sFails = QStringLiteral("echo bad");

/** Output of the real tools, recorded by tests/tooldata/capture-fixtures.sh. */
const QString sProbe = QStringLiteral(KSCOPE_SOURCE_DIR "/tests/tooldata/fixtures/probe");

/**
 * The answer of a fake tool to one first argument.
 */
struct Answer
{
	QString sArg;
	QByteArray baOut;
	QByteArray baErr;
	int nStatus;
};

/**
 * Reads a recorded file; a missing .err file is empty.
 * @param	sName	The file name in the probe directory
 * @return	The contents
 */
QByteArray readProbe(const QString& sName)
{
	QFile file(sProbe + QLatin1Char('/') + sName);

	if (!file.exists())
		return QByteArray();
	if (!file.open(QIODevice::ReadOnly))
		qFatal("cannot read %s", qPrintable(file.fileName()));
	return file.readAll();
}

/**
 * Gives the recorded answer of a tool to one argument.
 * @param	sArg	The first argument the answer is for
 * @param	sCase	The name of the recorded case (cscope-V, ...)
 * @return	The answer
 */
Answer recorded(const QString& sArg, const QString& sCase)
{
	return { sArg, readProbe(sCase + QStringLiteral(".out")),
		readProbe(sCase + QStringLiteral(".err")),
		readProbe(sCase + QStringLiteral(".status")).trimmed().toInt() };
}

/**
 * Writes a fake tool that answers by its first argument and exits with 2 for any
 * other.
 * @param	sDir		The directory
 * @param	sName		The file name
 * @param	answers		The answers
 * @return	The path of the fake
 */
QString writeAnswering(const QString& sDir, const QString& sName,
	const QList<Answer>& answers)
{
	QString sBody = QStringLiteral("case \"$1\" in\n");

	for (const Answer& answer : answers) {
		sBody += QStringLiteral("%1)\n").arg(answer.sArg);
		sBody += QStringLiteral("/bin/cat <<'KSCOPE_OUT'\n") +
			QString::fromUtf8(answer.baOut) + QStringLiteral("\nKSCOPE_OUT\n");
		sBody += QStringLiteral("/bin/cat >&2 <<'KSCOPE_ERR'\n") +
			QString::fromUtf8(answer.baErr) + QStringLiteral("\nKSCOPE_ERR\n");
		sBody += QStringLiteral("exit %1;;\n").arg(answer.nStatus);
	}
	sBody += QStringLiteral("esac\nexit 2");
	return writeFake(sDir, sName, sBody);
}

/**
 * Removes the lines of a help text that list an option.
 * @param	baHelp	The help text
 * @param	sOption	The option, such as "-v"
 * @return	The help without those lines
 */
QByteArray withoutOption(const QByteArray& baHelp, const QByteArray& baOption)
{
	QList<QByteArray> lines = baHelp.split('\n');

	lines.removeIf([&baOption](const QByteArray& baLine) {
		return baLine.startsWith(baOption + ' ');
	});
	return lines.join('\n');
}

} // namespace

class TestTools : public QObject
{
	Q_OBJECT

private:
	/** The tools passed to the unavailable handler, in order. */
	QList<BaseTool::Kind> m_listRefused;

	/**
	 * Makes one tool unavailable and records the calls of the unavailable handler,
	 * until the returned guard ends; then the old availability comes back and no
	 * handler is set.
	 */
	auto refuse(BaseTool::Kind kind)
	{
		const bool bOld = BaseTool::isAvailable(kind);

		m_listRefused.clear();
		BaseTool::setAvailable(kind, false);
		BaseTool::setUnavailableHandler([this](BaseTool::Kind refused) {
			m_listRefused.append(refused);
		});
		return qScopeGuard([kind, bOld]() {
			BaseTool::setUnavailableHandler(nullptr);
			BaseTool::setAvailable(kind, bOld);
		});
	}

	/**
	 * Sets PATH to the given directory until the returned guard ends.
	 */
	static auto setPath(const QString& sDir)
	{
		const QByteArray baOld = qgetenv("PATH");
		qputenv("PATH", sDir.toLocal8Bit());
		return qScopeGuard([baOld]() { qputenv("PATH", baOld); });
	}

private slots:
	void initTestCase();
	void givenPathPasses();
	void givenPathMissing();
	void notExecutable();
	void wrongOutput();
	void hangingProgram();
	void emptyPathSearchesCandidates();
	void wrongPathFallsBackWithSearch();
	void wrongPathNoFallbackWithoutSearch();
	void candidateOrder();
	void givenPathIsCandidate();
	void reportLines();
	void verifyLeavesAvailability();
	void cscopeRecorded();
	void cscopeWithoutVersion();
	void cscopeTwoDigitMinor();
	void cscopeWithoutVerbose();
	void cscopeWithSlowPath();
	void ctagsRecorded();
	void ctagsWithoutExcmd();
	void ctagsNotUniversal();
	void ctagsUniversalFirst();
	void dotRecorded();
	void dotWithoutPlain();
	void dotWrongOutput();
	void dotWarningFirst();
	void candidateNames();
	void availability();
	void ensureAvailable();
	void refusedCscopeQuery();
	void refusedCscopeRebuild();
	void refusedQueryViewDriver();
	void refusedCtagsRun();
	void refusedDotRun();
	void availableToolRuns();
	void verifyWhileUnavailable();
};

/**
 * No tool is available before the application has checked it; the run tests use
 * /bin/true as the program.
 */
void TestTools::initTestCase()
{
	QVERIFY(!BaseTool::isAvailable(BaseTool::Cscope));
	QVERIFY(!BaseTool::isAvailable(BaseTool::Ctags));
	QVERIFY(!BaseTool::isAvailable(BaseTool::Dot));

	CscopeTool::setProgramPath(QStringLiteral("/bin/true"));
	CscopeTool::init(QDir::tempPath(), 0);
	CtagsTool::setProgramPath(QStringLiteral("/bin/true"));
	DotTool::setProgramPath(QStringLiteral("/bin/true"));
}

/**
 * A given path that passes the check is kept.
 */
void TestTools::givenPathPasses()
{
	QTemporaryDir dir;
	const QString sFake = writeFake(dir.path(), QStringLiteral("good"), sPasses);
	TTool tool;

	tool.setPath(sFake);
	QVERIFY(tool.verify());
	QCOMPARE(tool.status(), BaseTool::Verified);
	QCOMPARE(tool.path(), sFake);
	QVERIFY(tool.verifyError().isEmpty());
}

/**
 * A given path that does not exist is not found (no search).
 */
void TestTools::givenPathMissing()
{
	QTemporaryDir dir;
	const auto guard = setPath(dir.path());
	TTool tool;

	tool.setPath(dir.path() + QStringLiteral("/missing"));
	QVERIFY(!tool.verify());
	QCOMPARE(tool.status(), BaseTool::NotFound);
	QVERIFY(!tool.verifyError().isEmpty());
}

/**
 * A file that cannot be executed counts as not found.
 */
void TestTools::notExecutable()
{
	QTemporaryDir dir;
	const QString sFake = writeFake(dir.path(), QStringLiteral("noexec"), sPasses,
		false);
	const auto guard = setPath(dir.path());
	TTool tool;

	tool.setPath(sFake);
	QVERIFY(!tool.verify());
	QCOMPARE(tool.status(), BaseTool::NotFound);
}

/**
 * A program that runs but fails the check is found but not verified, and the error
 * names it.
 */
void TestTools::wrongOutput()
{
	QTemporaryDir dir;
	const QString sFake = writeFake(dir.path(), QStringLiteral("bad"), sFails);
	const auto guard = setPath(dir.path());
	TTool tool;

	tool.setPath(sFake);
	QVERIFY(!tool.verify());
	QCOMPARE(tool.status(), BaseTool::NotVerified);
	QVERIFY2(tool.verifyError().contains(sFake), qPrintable(tool.verifyError()));
}

/**
 * A program that does not end is stopped after the time-out of 2 s and reported as
 * such.
 */
void TestTools::hangingProgram()
{
	QTemporaryDir dir;
	const QString sFake = writeFake(dir.path(), QStringLiteral("hang"),
		QStringLiteral("exec /bin/sleep 5"));
	const auto guard = setPath(dir.path());
	TTool tool;
	QElapsedTimer timer;

	tool.setPath(sFake);
	timer.start();
	QVERIFY(!tool.verify());
	QVERIFY2(timer.elapsed() < 4000, qPrintable(QString::number(timer.elapsed())));
	QCOMPARE(tool.status(), BaseTool::NotVerified);
	QVERIFY2(tool.verifyError().contains(QLatin1String("2 s")),
		qPrintable(tool.verifyError()));
}

/**
 * An empty path is looked up by the candidate names, even with the search off.
 */
void TestTools::emptyPathSearchesCandidates()
{
	QTemporaryDir dir;
	const QString sFake = writeFake(dir.path(), QStringLiteral("ttool-b"), sPasses);
	const auto guard = setPath(dir.path());
	TTool tool;

	tool.setPath(QString());
	QVERIFY(tool.verify());
	QCOMPARE(tool.status(), BaseTool::Verified);
	QCOMPARE(tool.path(), sFake);
}

/**
 * A given path that fails is replaced by the first candidate that passes when the
 * search is on.
 */
void TestTools::wrongPathFallsBackWithSearch()
{
	QTemporaryDir dir;
	const QString sWrong = writeFake(dir.path(), QStringLiteral("wrong"), sFails);
	writeFake(dir.path(), QStringLiteral("ttool-a"), sFails);
	const QString sGood = writeFake(dir.path(), QStringLiteral("ttool-b"), sPasses);
	const auto guard = setPath(dir.path());
	TTool tool;

	tool.setPath(sWrong);
	tool.setSearchCandidates(true);
	QVERIFY(tool.verify());
	QCOMPARE(tool.status(), BaseTool::Verified);
	QCOMPARE(tool.path(), sGood);
}

/**
 * A given path that fails is not replaced when the search is off.
 */
void TestTools::wrongPathNoFallbackWithoutSearch()
{
	QTemporaryDir dir;
	const QString sWrong = writeFake(dir.path(), QStringLiteral("wrong"), sFails);
	writeFake(dir.path(), QStringLiteral("ttool-a"), sPasses);
	const auto guard = setPath(dir.path());
	TTool tool;

	tool.setPath(sWrong);
	QVERIFY(!tool.verify());
	QCOMPARE(tool.status(), BaseTool::NotVerified);
}

/**
 * The first passing candidate in the order of candidates() wins.
 */
void TestTools::candidateOrder()
{
	QTemporaryDir dir;
	const QString sFirst = writeFake(dir.path(), QStringLiteral("ttool-a"), sPasses);
	writeFake(dir.path(), QStringLiteral("ttool-b"), sPasses);
	const auto guard = setPath(dir.path());
	TTool tool;

	tool.setSearchCandidates(true);
	QVERIFY(tool.verify());
	QCOMPARE(tool.path(), sFirst);
}

/**
 * A given path that fails is not tried again when a candidate name leads to the
 * same program.
 */
void TestTools::givenPathIsCandidate()
{
	QTemporaryDir dir;
	const QString sWrong = writeFake(dir.path(), QStringLiteral("ttool-a"), sFails);
	const QString sGood = writeFake(dir.path(), QStringLiteral("ttool-b"), sPasses);
	const auto guard = setPath(dir.path());
	TTool tool;

	tool.setPath(sWrong);
	tool.setSearchCandidates(true);
	QVERIFY(tool.verify());
	QCOMPARE(tool.path(), sGood);
	const QStringList slTried = tool.report().filter(sWrong + QStringLiteral(" --probe"));
	QVERIFY2(slTried.size() == 1, qPrintable(tool.report().join('\n')));
}

/**
 * The report has one line per step: the run of the program and the result.
 */
void TestTools::reportLines()
{
	QTemporaryDir dir;
	const QString sFake = writeFake(dir.path(), QStringLiteral("good"), sPasses);
	TTool tool;

	tool.setPath(sFake);
	QVERIFY(tool.verify());
	QCOMPARE(tool.report().size(), 2);
	QVERIFY2(tool.report().first().contains(sFake), qPrintable(tool.report().first()));
}

/**
 * verify() changes only its own object, not the availability of its kind.
 */
void TestTools::verifyLeavesAvailability()
{
	QTemporaryDir dir;
	const QString sFake = writeFake(dir.path(), QStringLiteral("good"), sPasses);
	const bool bOld = BaseTool::isAvailable(BaseTool::Cscope);
	const auto guard = qScopeGuard([bOld]() {
		BaseTool::setAvailable(BaseTool::Cscope, bOld);
	});
	TTool tool;

	BaseTool::setAvailable(BaseTool::Cscope, false);
	tool.setPath(sFake);
	QVERIFY(tool.verify());
	QVERIFY(!BaseTool::isAvailable(BaseTool::Cscope));
}

/**
 * The recorded cscope passes (its -h exits 1), with its version and -v; cscope 15.9
 * does not list -D.
 */
void TestTools::cscopeRecorded()
{
	QTemporaryDir dir;
	const QString sFake = writeAnswering(dir.path(), QStringLiteral("cscope"),
		{ recorded(QStringLiteral("-V"), QStringLiteral("cscope-V")),
		recorded(QStringLiteral("-h"), QStringLiteral("cscope-h")) });
	CscopeTool tool;

	QCOMPARE(recorded(QStringLiteral("-h"), QStringLiteral("cscope-h")).nStatus, 1);
	tool.setPath(sFake);
	QVERIFY2(tool.verify(), qPrintable(tool.verifyError()));
	QCOMPARE(tool.status(), BaseTool::Verified);
	QCOMPARE(tool.version(), QStringLiteral("15.9"));
	QVERIFY(tool.hasVerbose());
	QVERIFY(!tool.hasSlowPath());
	QCOMPARE(tool.supArgs(), uint(CscopeTool::VerboseOut));
}

/**
 * A program without a version line is not cscope.
 */
void TestTools::cscopeWithoutVersion()
{
	QTemporaryDir dir;
	const QString sFake = writeAnswering(dir.path(), QStringLiteral("cscope"),
		{ { QStringLiteral("-V"), "something else", QByteArray(), 0 },
		recorded(QStringLiteral("-h"), QStringLiteral("cscope-h")) });
	CscopeTool tool;

	tool.setPath(sFake);
	QVERIFY(!tool.verify());
	QCOMPARE(tool.status(), BaseTool::NotVerified);
}

/**
 * The minor version may have two digits.
 */
void TestTools::cscopeTwoDigitMinor()
{
	QTemporaryDir dir;
	const QString sFake = writeAnswering(dir.path(), QStringLiteral("cscope"),
		{ { QStringLiteral("-V"), QByteArray(), "cscope: version 15.10", 0 },
		recorded(QStringLiteral("-h"), QStringLiteral("cscope-h")) });
	CscopeTool tool;

	tool.setPath(sFake);
	QVERIFY2(tool.verify(), qPrintable(tool.verifyError()));
	QCOMPARE(tool.version(), QStringLiteral("15.10"));
}

/**
 * A help without -v still passes, without the verbose option.
 */
void TestTools::cscopeWithoutVerbose()
{
	QTemporaryDir dir;
	Answer help = recorded(QStringLiteral("-h"), QStringLiteral("cscope-h"));
	help.baErr = withoutOption(help.baErr, "-v");
	const QString sFake = writeAnswering(dir.path(), QStringLiteral("cscope"),
		{ recorded(QStringLiteral("-V"), QStringLiteral("cscope-V")), help });
	CscopeTool tool;

	QVERIFY(!help.baErr.contains("\n-v "));
	tool.setPath(sFake);
	QVERIFY2(tool.verify(), qPrintable(tool.verifyError()));
	QVERIFY(!tool.hasVerbose());
	QCOMPARE(tool.supArgs(), uint(0));
}

/**
 * A help that lists -D gives the slow path option.
 */
void TestTools::cscopeWithSlowPath()
{
	QTemporaryDir dir;
	Answer help = recorded(QStringLiteral("-h"), QStringLiteral("cscope-h"));
	help.baErr += "-D            Don't update the cross-reference.\n";
	const QString sFake = writeAnswering(dir.path(), QStringLiteral("cscope"),
		{ recorded(QStringLiteral("-V"), QStringLiteral("cscope-V")), help });
	CscopeTool tool;

	tool.setPath(sFake);
	QVERIFY2(tool.verify(), qPrintable(tool.verifyError()));
	QVERIFY(tool.hasSlowPath());
	QCOMPARE(tool.supArgs(), uint(CscopeTool::VerboseOut | CscopeTool::SlowPathDef));
}

/**
 * The recorded ctags passes.
 */
void TestTools::ctagsRecorded()
{
	QTemporaryDir dir;
	const QString sFake = writeAnswering(dir.path(), QStringLiteral("ctags"),
		{ recorded(QStringLiteral("--help"), QStringLiteral("ctags-help")) });
	CtagsTool tool;

	tool.setPath(sFake);
	QVERIFY2(tool.verify(), qPrintable(tool.verifyError()));
	QCOMPARE(tool.status(), BaseTool::Verified);
	QVERIFY(tool.result().bClassData);

	// A later check that fails gives no class data
	tool.setPath(dir.path() + QStringLiteral("/missing"));
	tool.setSearchCandidates(false);
	QVERIFY(!tool.verify());
	QVERIFY(!tool.result().bClassData);
}

/**
 * A ctags that is not Universal Ctags passes, but gives no class data.
 */
void TestTools::ctagsNotUniversal()
{
	QTemporaryDir dir;
	Answer answer = recorded(QStringLiteral("--help"), QStringLiteral("ctags-help"));
	answer.baOut.replace("Universal Ctags", "Exuberant Ctags");
	const QString sFake = writeAnswering(dir.path(), QStringLiteral("ctags"),
		{ answer });
	CtagsTool tool;

	tool.setPath(sFake);
	QVERIFY2(tool.verify(), qPrintable(tool.verifyError()));
	QVERIFY(!tool.result().bClassData);
}

/**
 * With both variants in PATH, Universal Ctags is found.
 */
void TestTools::ctagsUniversalFirst()
{
	QTemporaryDir dir;
	const auto guard = setPath(dir.path());
	const Answer universal = recorded(QStringLiteral("--help"),
		QStringLiteral("ctags-help"));
	Answer exuberant = universal;
	exuberant.baOut.replace("Universal Ctags", "Exuberant Ctags");
	writeAnswering(dir.path(), QStringLiteral("ctags-exuberant"), { exuberant });
	writeAnswering(dir.path(), QStringLiteral("exctags"), { exuberant });
	const QString sFake = writeAnswering(dir.path(), QStringLiteral("ctags"),
		{ universal });
	CtagsTool tool;

	QVERIFY2(tool.verify(), qPrintable(tool.verifyError()));
	QCOMPARE(tool.path(), sFake);
	QVERIFY(tool.result().bClassData);
}

/**
 * A ctags whose help does not list --excmd=number (the ctags of GNU Emacs) fails.
 */
void TestTools::ctagsWithoutExcmd()
{
	QTemporaryDir dir;
	const QString sFake = writeAnswering(dir.path(), QStringLiteral("ctags"),
		{ { QStringLiteral("--help"),
		"Usage: ctags [options] [[regex-option ...] file-name] ...\n"
		"  -a, --append\n        Append tag entries to existing tags file.\n",
		QByteArray(), 0 } });
	CtagsTool tool;

	tool.setPath(sFake);
	QVERIFY(!tool.verify());
	QCOMPARE(tool.status(), BaseTool::NotVerified);
}

/**
 * The recorded dot passes.
 */
void TestTools::dotRecorded()
{
	QTemporaryDir dir;
	const QString sFake = writeAnswering(dir.path(), QStringLiteral("dot"),
		{ recorded(QStringLiteral("-Tplain"), QStringLiteral("dot-plain")) });
	DotTool tool;

	tool.setPath(sFake);
	QVERIFY2(tool.verify(), qPrintable(tool.verifyError()));
	QCOMPARE(tool.status(), BaseTool::Verified);
}

/**
 * A dot that does not know the plain format fails.
 */
void TestTools::dotWithoutPlain()
{
	QTemporaryDir dir;
	const QString sFake = writeAnswering(dir.path(), QStringLiteral("dot"),
		{ { QStringLiteral("-Tplain"), QByteArray(),
		"Format: \"plain\" not recognized. Use one of: png svg", 1 } });
	DotTool tool;

	tool.setPath(sFake);
	QVERIFY(!tool.verify());
	QCOMPARE(tool.status(), BaseTool::NotVerified);
}

/**
 * A dot whose output does not start with "graph" fails, even when it exits with 0.
 */
void TestTools::dotWrongOutput()
{
	QTemporaryDir dir;
	const QString sFake = writeAnswering(dir.path(), QStringLiteral("dot"),
		{ { QStringLiteral("-Tplain"), "digraph G {}", QByteArray(), 0 } });
	DotTool tool;

	tool.setPath(sFake);
	QVERIFY(!tool.verify());
	QCOMPARE(tool.status(), BaseTool::NotVerified);
}

/**
 * A dot that writes a warning before the graph passes: the warning comes on the
 * error channel, which the check reads together with the output.
 */
void TestTools::dotWarningFirst()
{
	QTemporaryDir dir;
	const QString sFake = writeFake(dir.path(), QStringLiteral("dot"),
		QStringLiteral("echo 'Warning: Could not load a plugin' >&2\n"
		"echo 'graph 1 2.75 0.5'\n"
		"echo 'node Hello 1.375 0.25 0.75 0.5 Hello solid ellipse black lightgrey'\n"
		"echo 'stop'"));
	DotTool tool;

	tool.setPath(sFake);
	QVERIFY2(tool.verify(), qPrintable(tool.verifyError()));
	QCOMPARE(tool.status(), BaseTool::Verified);
}

/**
 * The names looked up in PATH, in this order.
 */
void TestTools::candidateNames()
{
	QCOMPARE(CscopeTool().candidates(), QStringList { QStringLiteral("cscope") });
	QCOMPARE(CtagsTool().candidates(), (QStringList {
		QStringLiteral("ctags-universal"), QStringLiteral("ctags"),
		QStringLiteral("exctags"), QStringLiteral("ctags-exuberant"),
		QStringLiteral("exuberant-ctags") }));
	QCOMPARE(DotTool().candidates(), QStringList { QStringLiteral("dot") });
}

/**
 * The availability of each tool follows setAvailable().
 */
void TestTools::availability()
{
	const bool bOld = BaseTool::isAvailable(BaseTool::Ctags);
	const auto guard = qScopeGuard([bOld]() {
		BaseTool::setAvailable(BaseTool::Ctags, bOld);
	});

	BaseTool::setAvailable(BaseTool::Ctags, true);
	QVERIFY(BaseTool::isAvailable(BaseTool::Ctags));
	QVERIFY(!BaseTool::isAvailable(BaseTool::Dot));
	BaseTool::setAvailable(BaseTool::Ctags, false);
	QVERIFY(!BaseTool::isAvailable(BaseTool::Ctags));
}

/**
 * ensureAvailable() gives the availability, and calls the handler once only when
 * the tool is unavailable.
 */
void TestTools::ensureAvailable()
{
	{
		const auto guard = refuse(BaseTool::Dot);

		QVERIFY(!BaseTool::ensureAvailable(BaseTool::Dot));
		QCOMPARE(m_listRefused, QList<BaseTool::Kind> { BaseTool::Dot });
	}
	{
		const auto guard = refuse(BaseTool::Dot);

		BaseTool::setAvailable(BaseTool::Dot, true);
		QVERIFY(BaseTool::ensureAvailable(BaseTool::Dot));
		QVERIFY(m_listRefused.isEmpty());
	}
}

/**
 * A query of an unavailable cscope starts no process and emits no aborted(); it
 * sets the run error, calls the handler once, and delivers finished(0) only after
 * the event loop ran.
 */
void TestTools::refusedCscopeQuery()
{
	const auto guard = refuse(BaseTool::Cscope);
	CscopeTool tool;
	QSignalSpy spyAborted(&tool, &Frontend::aborted);
	QSignalSpy spyFinished(&tool, &Frontend::finished);
	QSignalSpy spyProgress(&tool, &CscopeTool::progress);

	tool.query(CscopeTool::Definition, QStringLiteral("main"));
	QCOMPARE(tool.state(), QProcess::NotRunning);
	QCOMPARE(spyFinished.count(), 0);
	QVERIFY(!tool.getRunError().isEmpty());
	QCOMPARE(m_listRefused, QList<BaseTool::Kind> { BaseTool::Cscope });

	QTRY_COMPARE(spyFinished.count(), 1);
	QCOMPARE(spyFinished.at(0).at(0).toUInt(), 0u);
	QCOMPARE(spyAborted.count(), 0);
	QCOMPARE(spyProgress.count(), 0);
	QCOMPARE(m_listRefused.count(), 1);
}

/**
 * A rebuild of an unavailable cscope starts no process and emits neither
 * progress() nor aborted().
 */
void TestTools::refusedCscopeRebuild()
{
	const auto guard = refuse(BaseTool::Cscope);
	CscopeTool tool;
	QSignalSpy spyAborted(&tool, &Frontend::aborted);
	QSignalSpy spyFinished(&tool, &Frontend::finished);
	QSignalSpy spyProgress(&tool, &CscopeTool::progress);

	tool.rebuild();
	QCOMPARE(tool.state(), QProcess::NotRunning);
	QCOMPARE(m_listRefused, QList<BaseTool::Kind> { BaseTool::Cscope });
	QTest::qWait(50);
	QCOMPARE(spyProgress.count(), 0);
	QCOMPARE(spyAborted.count(), 0);
	QCOMPARE(spyFinished.count(), 0);
}

/**
 * A query through a QueryViewDriver with an unavailable cscope leaves the view as
 * it was: the old records, no "No results" record, not shown, enabled, idle.
 */
void TestTools::refusedQueryViewDriver()
{
	const auto guard = refuse(BaseTool::Cscope);
	QueryView view;
	auto* pCscope = new CscopeTool;
	QueryViewDriver drv(&view, nullptr, pCscope);
	QSignalSpy spyShow(&view, &QueryView::needToShow);

	view.addRecord(QStringLiteral("main"), QStringLiteral("/src/main.c"),
		QStringLiteral("10"), QStringLiteral("int main()"));
	view.addRecord(QStringLiteral("init"), QStringLiteral("/src/init.c"),
		QStringLiteral("20"), QStringLiteral("void init()"));

	drv.query(CscopeTool::Definition, QStringLiteral("main"), true);
	QTest::qWait(50);
	QCOMPARE(view.topLevelItemCount(), 2);
	QStringList slNames { view.topLevelItem(0)->text(0),
		view.topLevelItem(1)->text(0) };
	slNames.sort();
	QCOMPARE(slNames, (QStringList { QStringLiteral("init"), QStringLiteral("main") }));
	QCOMPARE(spyShow.count(), 0);
	QVERIFY(view.isEnabled());
	QVERIFY(!drv.isRunning());
	QCOMPARE(m_listRefused, QList<BaseTool::Kind> { BaseTool::Cscope });
}

/**
 * A ctags run of an unavailable ctags starts no process and emits no aborted().
 */
void TestTools::refusedCtagsRun()
{
	const auto guard = refuse(BaseTool::Ctags);
	CtagsTool tool;
	QSignalSpy spyAborted(&tool, &Frontend::aborted);

	QVERIFY(!tool.run(QStringLiteral("/dev/null")));
	QCOMPARE(tool.state(), QProcess::NotRunning);
	QVERIFY(!tool.getRunError().isEmpty());
	QCOMPARE(m_listRefused, QList<BaseTool::Kind> { BaseTool::Ctags });
	QTest::qWait(50);
	QCOMPARE(spyAborted.count(), 0);
}

/**
 * A dot run of an unavailable dot starts no process and emits no aborted().
 */
void TestTools::refusedDotRun()
{
	const auto guard = refuse(BaseTool::Dot);
	DotTool tool;
	QSignalSpy spyAborted(&tool, &Frontend::aborted);

	QVERIFY(!tool.run(QStringLiteral("/dev/null"), 96, 96));
	QCOMPARE(tool.state(), QProcess::NotRunning);
	QVERIFY(!tool.getRunError().isEmpty());
	QCOMPARE(m_listRefused, QList<BaseTool::Kind> { BaseTool::Dot });
	QTest::qWait(50);
	QCOMPARE(spyAborted.count(), 0);
}

/**
 * An available tool runs, and the handler is not called.
 */
void TestTools::availableToolRuns()
{
	const auto guard = refuse(BaseTool::Ctags);
	CtagsTool tool;
	QSignalSpy spyFinished(&tool, &Frontend::finished);

	BaseTool::setAvailable(BaseTool::Ctags, true);
	QVERIFY(tool.run(QStringLiteral("/dev/null")));
	QTRY_COMPARE(spyFinished.count(), 1);
	QVERIFY(m_listRefused.isEmpty());
}

/**
 * verify() works while its tool is unavailable: it uses its own process.
 */
void TestTools::verifyWhileUnavailable()
{
	QTemporaryDir dir;
	const QString sFake = writeAnswering(dir.path(), QStringLiteral("dot"),
		{ recorded(QStringLiteral("-Tplain"), QStringLiteral("dot-plain")) });
	const auto guard = refuse(BaseTool::Dot);
	DotTool tool;

	tool.setPath(sFake);
	QVERIFY2(tool.verify(), qPrintable(tool.verifyError()));
	QVERIFY(m_listRefused.isEmpty());
}

QTEST_MAIN(TestTools)
#include "tst_tools.moc"
