/*
 * tst_project: Qt Test for the project module (src/project/projectbase.cpp, project.cpp,
 * projectmanager.cpp).
 *
 * The cscope.proj contract is checked against KDE 3 KConfig, which KScope 1.6
 * used: tests/fixtures/project/kde3/ holds files written and dumps read by KDE 3
 * itself. KScope must read the files into the same dumps, and write the same files
 * from the same cases. For odd values, which only an editor can write, the dumps in
 * native/ hold what KF6 KConfig reads.
 *
 * See docs/project.md.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "config/configutil.h"
#include "project/dirscanner.h"
#include "projcase.h"
#include "project/project.h"
#include "project/projectmanager.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

const QString sSourceDir = QStringLiteral(KSCOPE_SOURCE_DIR);
const QString sFixtures = sSourceDir + QStringLiteral("/tests/fixtures/project");

QString readFile(const QString& sPath)
{
	QFile file(sPath);
	if (!file.open(QIODevice::ReadOnly))
		return QString();
	return QString::fromUtf8(file.readAll());
}

bool writeFile(const QString& sPath, const QByteArray& data)
{
	QFile file(sPath);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
		return false;
	return file.write(data) == data.size();
}

QStringList caseNames()
{
	QStringList sl = QDir(sFixtures + QStringLiteral("/cases")).entryList(
		QStringList{QStringLiteral("*.in")}, QDir::Files, QDir::Name);
	for (QString& s : sl)
		s.chop(3);
	return sl;
}

// Copies a directory tree (files and sub-directories)
bool copyTree(const QString& sFrom, const QString& sTo)
{
	QDir dirFrom(sFrom);
	if (!QDir().mkpath(sTo))
		return false;
	for (const QString& sName : dirFrom.entryList(QDir::Files))
		if (!QFile::copy(sFrom + "/" + sName, sTo + "/" + sName))
			return false;
	for (const QString& sName :
		dirFrom.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
		if (!copyTree(sFrom + "/" + sName, sTo + "/" + sName))
			return false;
	return true;
}

class ListSource : public FileListSource
{
public:
	explicit ListSource(const QStringList& sl) : m_sl(sl) {}
	bool firstItem(QString& s) override { m_n = 0; return nextItem(s); }
	bool nextItem(QString& s) override
	{
		if (m_n >= m_sl.count())
			return false;
		s = m_sl[m_n++];
		return true;
	}
private:
	QStringList m_sl;
	int m_n = 0;
};

class ListTarget : public FileListTarget
{
public:
	void addItem(const QString& s) override { m_sl.append(s); }
	QStringList m_sl;
};

// Creates and opens a project with default options in sParent/sName
bool makeProject(const QString& sParent, const QString& sName, Project& proj)
{
	ProjectBase::Options opt;
	QString sDir = sParent + "/" + sName;

	ProjectBase::getDefOptions(opt);
	opt.sSrcRootPath = sParent;
	return QDir().mkpath(sDir) && Project::create(sName, sDir, opt) &&
		proj.open(sDir);
}

} // namespace

class TestProject : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();

	void relativePaths_data();
	void relativePaths();
	void readKde3Fixture_data();
	void readKde3Fixture();
	void portRoundTrip_data();
	void portRoundTrip();
	void ctagsCommandMigrated();
	void ctagsCommandCustomKept();
	void sessionRoundTrip();
	void versionAtTop();
	void openErrors();
	void createProject_data();
	void createProject();
	void findHiddenProject();
	void repairProject_data();
	void repairProject();
	void repairFails();
	void setOptionsRoundTrip();
	void cscopeFiles();
	void updateFileList();
	void updateFileListFails();
	void containsHome_data();
	void containsHome();
	void defaultOptions_data();
	void defaultOptions();
	void temporaryProject_data();
	void temporaryProject();
	void sampleProjectEndToEnd();
};

void TestProject::initTestCase()
{
	KLocalizedString::setApplicationDomain("kscope2");
	QVERIFY2(caseNames().count() >= 9, qPrintable(sFixtures));
}

void TestProject::relativePaths_data()
{
	QTest::addColumn<QString>("sPath");
	QTest::addColumn<QString>("sRoot");
	QTest::addColumn<QString>("sRelative");
	QTest::addColumn<QString>("sAbsolute");

	// Path, root, shown relative to the root, resolved from the shown form
	auto row = [](const char* szName, const char* szPath, const char* szRoot,
		const char* szRelative, const char* szAbsolute) {
		QTest::newRow(szName) << QString::fromLatin1(szPath)
			<< QString::fromLatin1(szRoot) << QString::fromLatin1(szRelative)
			<< QString::fromLatin1(szAbsolute);
	};
	row("under", "/p/src/a.c", "/p", "src/a.c", "/p/src/a.c");
	row("outside", "/usr/a.h", "/p", "/usr/a.h", "/usr/a.h");
	row("prefix boundary", "/p2/x.c", "/p", "/p2/x.c", "/p2/x.c");
	row("root inside path", "/x/p/a.c", "/p", "/x/p/a.c", "/x/p/a.c");
	row("root twice", "/p/p/a.c", "/p", "p/a.c", "/p/p/a.c");
	row("trailing slash", "/p/a.c", "/p/", "a.c", "/p/a.c");
	row("dots in root", "/p/a.c", "/p/src/..", "a.c", "/p/a.c");
	row("root is /", "/p/a.c", "/", "/p/a.c", "/p/a.c");
	row("no root", "/p/a.c", "", "/p/a.c", "/p/a.c");
	row("no path", "", "/p", "", "");
	row("path is root", "/p", "/p", "/p", "/p");
	row("dollar", "/p/$a/b$.c", "/p", "$a/b$.c", "/p/$a/b$.c");
	row("already relative", "src/a.c", "/p", "src/a.c", "/p/src/a.c");
	row("relative, no root", "src/a.c", "", "src/a.c", "src/a.c");
	row("relative, dots", "../q/a.c", "/p", "../q/a.c", "/q/a.c");
}

void TestProject::relativePaths()
{
	QFETCH(QString, sPath);
	QFETCH(QString, sRoot);
	QFETCH(QString, sRelative);
	QFETCH(QString, sAbsolute);

	QCOMPARE(ProjectBase::relativePath(sPath, sRoot), sRelative);
	QCOMPARE(ProjectBase::absolutePath(sRelative, sRoot), sAbsolute);
}

void TestProject::readKde3Fixture_data()
{
	QTest::addColumn<QString>("sCase");
	for (const QString& s : caseNames())
		QTest::newRow(qPrintable(s)) << s;
}

// KScope reads files written by KDE 3 into the same values as KDE 3 does, except
// for the odd values in native/
void TestProject::readKde3Fixture()
{
	QFETCH(QString, sCase);
	QTemporaryDir tmp;
	QVERIFY(tmp.isValid());

	// Work on a copy: closing a project syncs its file
	QString sDir = tmp.path() + "/" + sCase;
	QVERIFY(QDir().mkpath(sDir));
	QVERIFY(QFile::copy(sFixtures + "/kde3/" + sCase + "/cscope.proj",
		sDir + "/cscope.proj"));

	QString sExpected = migrateDump(readFile(expectedDump(sFixtures, sCase)));
	QVERIFY(!sExpected.isEmpty());
	QCOMPARE(dumpProject(sDir).split('\n'), sExpected.split('\n'));
}

void TestProject::portRoundTrip_data()
{
	readKde3Fixture_data();
}

// KScope writes, from the same case, the same file as KDE 3 (and reads it
// into the expected dump)
void TestProject::portRoundTrip()
{
	QFETCH(QString, sCase);
	QTemporaryDir tmp;
	ProjCase c;
	QString sError;
	QVERIFY(tmp.isValid());

	QString sDir = tmp.path() + "/" + sCase;
	QVERIFY2(parseCase(sFixtures + "/cases/" + sCase + ".in", c, &sError),
		qPrintable(sError));
	QVERIFY2(writeCase(c, sDir, &sError), qPrintable(sError));

	QCOMPARE(readFile(sDir + "/cscope.proj").split('\n'),
		readFile(sFixtures + "/kde3/" + sCase + "/cscope.proj").split('\n'));
	QCOMPARE(dumpProject(sDir).split('\n'),
		migrateDump(readFile(expectedDump(sFixtures, sCase))).split('\n'));
}

// A project written by KScope 1.6 with its default ctags command gets the
// current default: Universal Ctags rejects the label kind letter of the old one
void TestProject::ctagsCommandMigrated()
{
	QTemporaryDir tmp;
	QVERIFY(tmp.isValid());
	QVERIFY(QFile::copy(sFixtures + "/kde3/new-slow-ctags/cscope.proj",
		tmp.path() + "/cscope.proj"));

	Project proj;
	ProjectBase::Options opt;
	QVERIFY(proj.open(tmp.path()));
	proj.getOptions(opt);
	QCOMPARE(opt.sCtagsCmd, QStringLiteral(DEF_CTAGS_COMMAND));
	QVERIFY(!opt.sCtagsCmd.contains(QLatin1String("/l,label/")));
}

// Only the exact default of KScope 1.6 is replaced: a command that adds to it
// is the user's and stays as it is
void TestProject::ctagsCommandCustomKept()
{
	QTemporaryDir tmp;
	QVERIFY(tmp.isValid());
	const QString sFile = tmp.path() + "/cscope.proj";
	QVERIFY(QFile::copy(sFixtures + "/kde3/new-slow-ctags/cscope.proj", sFile));
	QVERIFY(QFile::setPermissions(sFile, QFile::ReadOwner | QFile::WriteOwner));
	const QString sCustom = QStringLiteral(OLD_DEF_CTAGS_COMMAND " --c-kinds=+p");
	{
		KConfig conf(sFile, KConfig::SimpleConfig);
		conf.group(QStringLiteral("Project")).writeEntry("CtagsCommand", sCustom);
		QVERIFY(syncConfig(&conf));
	}

	Project proj;
	ProjectBase::Options opt;
	QVERIFY(proj.open(tmp.path()));
	proj.getOptions(opt);
	QCOMPARE(opt.sCtagsCmd, sCustom);
}

// Separators and backslashes in the lists of a session are kept, empty entries
// are dropped
void TestProject::sessionRoundTrip()
{
	QTemporaryDir tmp;
	Project proj;
	QVERIFY(tmp.isValid());
	QVERIFY(makeProject(tmp.path(), QStringLiteral("p"), proj));

	const QStringList slPaths = {QStringLiteral("/a,b.c"),
		QStringLiteral("/c\\d.c"), QStringLiteral("/e\\,f\\\\.c"),
		QStringLiteral("/g h\\")};
	const QStringList slNames = {QStringLiteral("q,1"), QStringLiteral("q\\2"),
		QStringLiteral("q3\\,"), QStringLiteral(",")};
	{
		Project::Session sess;
		for (int i = 0; i < slPaths.count(); i++) {
			sess.fllOpenFiles.append(new FileLocation(slPaths[i], i + 1, 2));
			sess.fllBookmarks.append(new FileLocation(slPaths[i], i + 10, 0));
		}
		sess.sLastFile = slPaths[1];
		sess.slQueryFiles = QStringList(QString()) + slNames;
		sess.slCallTreeFiles = slNames + QStringList(QString());
		sess.slClassTreeFiles = slNames;
		proj.storeSession(sess);
		proj.close();
	}

	QVERIFY(proj.open(tmp.path() + "/p"));
	Project::Session sess;
	proj.loadSession(sess);
	QCOMPARE(int(sess.fllOpenFiles.count()), int(slPaths.count()));
	QCOMPARE(int(sess.fllBookmarks.count()), int(slPaths.count()));
	for (int i = 0; i < slPaths.count(); i++) {
		QCOMPARE(sess.fllOpenFiles.at(i)->m_sPath, slPaths[i]);
		QCOMPARE(int(sess.fllOpenFiles.at(i)->m_nLine), i + 1);
		QCOMPARE(int(sess.fllOpenFiles.at(i)->m_nCol), 2);
		QCOMPARE(sess.fllBookmarks.at(i)->m_sPath, slPaths[i]);
		QCOMPARE(int(sess.fllBookmarks.at(i)->m_nLine), i + 10);
	}
	QCOMPARE(sess.sLastFile, slPaths[1]);
	QCOMPARE(sess.slQueryFiles, slNames);
	QCOMPARE(sess.slCallTreeFiles, slNames);
	QCOMPARE(sess.slClassTreeFiles, slNames);

	// The entry is gone after the last class tree
	QVERIFY(readFile(tmp.path() + "/p/cscope.proj").contains("ClassTreeFiles"));
	sess.slClassTreeFiles.clear();
	proj.storeSession(sess);
	proj.close();
	const QString sProj = readFile(tmp.path() + "/p/cscope.proj");
	QVERIFY(sProj.contains("CallTreeFiles"));
	QVERIFY(!sProj.contains("ClassTreeFiles"));
}

void TestProject::versionAtTop()
{
	QTemporaryDir tmp;
	ProjectBase::Options opt;
	QVERIFY(tmp.isValid());

	ProjectBase::getDefOptions(opt);
	QVERIFY(Project::create(QStringLiteral("p"), tmp.path(), opt));
	QString sText = readFile(tmp.path() + "/cscope.proj");
	QCOMPARE(sText.section('\n', 0, 0), QStringLiteral("Version=2"));
	QVERIFY(!sText.contains(QStringLiteral("<default>")));
}

void TestProject::openErrors()
{
	QTemporaryDir tmp;
	QString sError;
	QVERIFY(tmp.isValid());

	{
		Project proj;
		QVERIFY(!proj.open(tmp.path() + "/missing", &sError));
		QCOMPARE(sError, QStringLiteral("Project directory does not exist"));
	}

	QVERIFY(QDir().mkpath(tmp.path() + "/v1"));
	QVERIFY(writeFile(tmp.path() + "/v1/cscope.proj",
		"Version=1\n\n[Project]\nName=x\n"));
	{
		Project proj;
		sError.clear();
		QVERIFY(!proj.open(tmp.path() + "/v1", &sError));
		QCOMPARE(sError, QStringLiteral("Your project is not compatible with "
			"this version of KScope2.\nPlease re-create the project."));
	}

	QVERIFY(QDir().mkpath(tmp.path() + "/noname"));
	QVERIFY(writeFile(tmp.path() + "/noname/cscope.proj", "Version=2\n"));
	{
		Project proj;
		sError.clear();
		QVERIFY(!proj.open(tmp.path() + "/noname", &sError));
		QCOMPARE(sError, QStringLiteral("Cannot read project name"));
	}

	// A missing error pointer is allowed
	{
		Project proj;
		QVERIFY(!proj.open(tmp.path() + "/noname"));
	}
}

void TestProject::createProject_data()
{
	QTest::addColumn<QString>("sSetup");     // directory to create first
	QTest::addColumn<QString>("sPath");      // relative to the temporary dir
	QTest::addColumn<bool>("bOk");
	QTest::addColumn<QString>("sExpect");    // project dir, or text in error

	QTest::newRow("plain") << QString() << QString() << true
		<< QStringLiteral("p");
	QTest::newRow("dot-cscope") << QStringLiteral("src")
		<< QStringLiteral("src/.cscope") << true << QStringLiteral("src/.cscope");
	QTest::newRow("existing") << QStringLiteral("p") << QString() << true
		<< QStringLiteral("p");
	QTest::newRow("existing dot-cscope") << QStringLiteral("src/.cscope")
		<< QStringLiteral("src/.cscope") << true << QStringLiteral("src/.cscope");
	QTest::newRow("missing-parent") << QString() << QStringLiteral("nope")
		<< false << QStringLiteral("The requested parent directory (@/nope) "
			"does not exist");
}

void TestProject::createProject()
{
	QFETCH(QString, sSetup);
	QFETCH(QString, sPath);
	QFETCH(bool, bOk);
	QFETCH(QString, sExpect);
	QTemporaryDir tmp;
	ProjectManager mgr;
	ProjectBase::Options opt;
	QString sProjDir, sError;
	QVERIFY(tmp.isValid());

	QString sBase = QDir(tmp.path()).canonicalPath();
	if (!sSetup.isEmpty())
		QVERIFY(QDir().mkpath(sBase + "/" + sSetup));

	ProjectBase::getDefOptions(opt);
	bool bResult = mgr.create(QStringLiteral("p"),
		sPath.isEmpty() ? sBase : sBase + "/" + sPath, opt, sProjDir, &sError);
	QCOMPARE(bResult, bOk);
	QVERIFY(!sError.contains(QStringLiteral("I18N_ARGUMENT_MISSING")));
	QVERIFY(!sError.contains(QStringLiteral("%1")));

	if (!bOk) {
		sExpect.replace('@', sBase);
		QCOMPARE(sError, sExpect);
		return;
	}

	QVERIFY(sError.isEmpty());
	QCOMPARE(QDir(sProjDir).canonicalPath(), sBase + "/" + sExpect);
	QVERIFY(QFile::exists(sProjDir + "/cscope.proj"));
	QVERIFY(mgr.open(sProjDir));
	QCOMPARE(mgr.curProject()->getName(), QStringLiteral("p"));

	// An existing project is never overwritten
	const QString sPathArg = sPath.isEmpty() ? sBase : sBase + "/" + sPath;
	QCOMPARE(ProjectManager::findProject(QStringLiteral("p"), sPathArg),
		sBase + "/" + sExpect);
	opt.sSrcRootPath = QStringLiteral("/other");
	QVERIFY(!mgr.create(QStringLiteral("p"), sPathArg, opt, sProjDir, &sError));
	QCOMPARE(sError, QStringLiteral("The directory %1/%2 already contains a "
		"project").arg(sBase, sExpect));
	QVERIFY(mgr.open(sBase + "/" + sExpect));
	QCOMPARE(mgr.curProject()->getSourceRoot(), QStringLiteral("/"));
}

// The project in a hidden directory is found, not one in a directory below it
void TestProject::findHiddenProject()
{
	QTemporaryDir tmp;
	QVERIFY(tmp.isValid());
	const QString sHidden = QDir(tmp.path()).canonicalPath() + "/.cscope";
	QVERIFY(QDir().mkpath(sHidden + "/p"));
	QVERIFY(writeFile(sHidden + "/p/cscope.proj", "Version=2\n"));
	QCOMPARE(ProjectManager::findProject(QStringLiteral("p"), sHidden),
		QString());
	QVERIFY(writeFile(sHidden + "/cscope.proj", "Version=2\n"));
	QCOMPARE(ProjectManager::findProject(QStringLiteral("p"), sHidden), sHidden);
}

void TestProject::repairProject_data()
{
	QTest::addColumn<QByteArray>("baFile");
	QTest::addColumn<bool>("bKeep");
	QTest::addColumn<QString>("sName");
	QTest::addColumn<uint>("nTabWidth");
	QTest::addColumn<QString>("sLastFile");

	const QByteArray baSession("\n[Session]\nLastOpenFile=/a.c\n");
	const QByteArray baOld("Version=1\n\n[Project]\nName=old\nTabWidth=3\n" +
		baSession);
	const QByteArray baNoName("Version=2\n\n[Project]\nTabWidth=3\n" +
		baSession);
	const QByteArray baGarbage("\x01\x02[[\n=\nxx\xff\n[Proj");

	QTest::newRow("version, repair") << baOld << true << "old" << 3u << "/a.c";
	QTest::newRow("version, new") << baOld << false << "p" << 5u << "";
	QTest::newRow("name, repair") << baNoName << true << "p" << 3u << "/a.c";
	QTest::newRow("name, new") << baNoName << false << "p" << 5u << "";
	QTest::newRow("garbage, repair") << baGarbage << true << "p" << 5u << "";
	QTest::newRow("garbage, new") << baGarbage << false << "p" << 5u << "";
	QTest::newRow("empty, repair") << QByteArray() << true << "p" << 5u << "";
}

// A project file that cannot be opened is completed or replaced
void TestProject::repairProject()
{
	QFETCH(QByteArray, baFile);
	QFETCH(bool, bKeep);
	QFETCH(QString, sName);
	QFETCH(uint, nTabWidth);
	QFETCH(QString, sLastFile);
	QTemporaryDir tmp;
	ProjectBase::Options opt, res;
	QString sError;
	QVERIFY(tmp.isValid());
	const QString sFile = tmp.path() + "/cscope.proj";
	QVERIFY(writeFile(sFile, baFile));
	QVERIFY(writeFile(sFile + ".bak", "earlier"));
	QVERIFY(writeFile(tmp.path() + "/cscope.files", "/a.c\n"));

	// The check changes nothing
	QVERIFY(!ProjectManager::canOpen(tmp.path()));
	QFile file(sFile);
	QVERIFY(file.open(QIODevice::ReadOnly));
	QCOMPARE(file.readAll(), baFile);
	file.close();

	ProjectBase::getDefOptions(opt);
	opt.sSrcRootPath = QStringLiteral("/root");
	opt.nTabWidth = 5;
	QVERIFY2(ProjectManager::repair(tmp.path(), QStringLiteral("p"), opt, bKeep,
		&sError), qPrintable(sError));
	QVERIFY(ProjectManager::canOpen(tmp.path()));

	Project proj;
	QVERIFY(proj.open(tmp.path()));
	QCOMPARE(proj.getName(), sName);
	proj.getOptions(res);
	QCOMPARE(res.nTabWidth, nTabWidth);
	QCOMPARE(res.sSrcRootPath, opt.sSrcRootPath);
	QCOMPARE(res.slFileTypes, opt.slFileTypes);
	QCOMPARE(res.sCtagsCmd, opt.sCtagsCmd);
	QCOMPARE(res.bACEnabled, opt.bACEnabled);
	Project::Session sess;
	proj.loadSession(sess);
	QCOMPARE(sess.sLastFile, sLastFile);

	// Other files stay, and so does the old project file
	QCOMPARE(readFile(tmp.path() + "/cscope.files"), QStringLiteral("/a.c\n"));
	QCOMPARE(readFile(sFile + ".bak"), QStringLiteral("earlier"));
	QFile backup(sFile + ".bak2");
	QVERIFY(backup.open(QIODevice::ReadOnly));
	QCOMPARE(backup.readAll(), baFile);
}

// Nothing is changed if the old project file cannot be saved
void TestProject::repairFails()
{
	QTemporaryDir tmp;
	ProjectBase::Options opt;
	QVERIFY(tmp.isValid());
	const QString sFile = tmp.path() + "/cscope.proj";
	QVERIFY(writeFile(sFile, "Version=1\n"));
	ProjectBase::getDefOptions(opt);

	const QFile::Permissions perm = QFile::permissions(tmp.path());
	QVERIFY(QFile::setPermissions(tmp.path(),
		QFile::ReadOwner | QFile::ExeOwner));
	const bool bWritable = QFileInfo(tmp.path()).isWritable();
	QString sRepair, sCreate;
	bool bRepair = false, bCreate = false;
	if (!bWritable) {
		bRepair = ProjectManager::repair(tmp.path(), "p", opt, true, &sRepair);
		bCreate = ProjectManager::repair(tmp.path(), "p", opt, false, &sCreate);
	}
	QVERIFY(QFile::setPermissions(tmp.path(), perm));
	if (bWritable)
		QSKIP("the user may write to any directory");

	const QString sExpect = QStringLiteral("Failed to back up the project file "
		"(%1)").arg(sFile);
	QVERIFY(!bRepair);
	QVERIFY(!bCreate);
	QCOMPARE(sRepair, sExpect);
	QCOMPARE(sCreate, sExpect);
	QCOMPARE(readFile(sFile), QStringLiteral("Version=1\n"));
	QCOMPARE(QDir(tmp.path()).entryList(QDir::Files),
		QStringList(QStringLiteral("cscope.proj")));
}

// Project properties changed through setOptions() survive a reopen
void TestProject::setOptionsRoundTrip()
{
	QTemporaryDir tmp;
	ProjectBase::Options opt, optRead;
	QVERIFY(tmp.isValid());

	{
		Project proj;
		QVERIFY(makeProject(tmp.path(), QStringLiteral("p"), proj));
		proj.getOptions(opt);
		opt.bKernel = true;
		opt.nAutoRebuildTime = 42;
		opt.slFileTypes = QStringList{QStringLiteral("*.cc"),
			QStringLiteral("*.hh")};
		opt.sCtagsCmd = QStringLiteral("--fields=+n \"x\\y\"");
		opt.nACMinChars = 7;
		proj.setOptions(opt);
		QCOMPARE(proj.getAutoRebuildTime(), 42);
		proj.close();
	}

	Project proj;
	QVERIFY(proj.open(tmp.path() + "/p"));
	proj.getOptions(optRead);
	QCOMPARE(optRead.bKernel, true);
	QCOMPARE(optRead.nAutoRebuildTime, 42);
	QCOMPARE(optRead.slFileTypes, opt.slFileTypes);
	QCOMPARE(optRead.sCtagsCmd, opt.sCtagsCmd);
	QCOMPARE(optRead.nACMinChars, 7u);
	QCOMPARE(proj.getFileTypes(), QStringLiteral("*.cc *.hh"));
}

void TestProject::cscopeFiles()
{
	QTemporaryDir tmp;
	Project proj;
	ListTarget target;
	QVERIFY(tmp.isValid());
	QVERIFY(makeProject(tmp.path(), QStringLiteral("p"), proj));
	QString sFiles = tmp.path() + "/p/cscope.files";

	QVERIFY(proj.isEmpty());
	QStringList slFiles{QStringLiteral("/a.c"), QStringLiteral("/b c/d.h"),
		QStringLiteral("/e.c")};
	ListSource source(slFiles);
	QVERIFY(proj.storeFileList(&source));
	QVERIFY(proj.loadFileList(&target));
	QCOMPARE(target.m_sl, slFiles);
	QVERIFY(!proj.isEmpty());

	QVERIFY(proj.addFile(QStringLiteral("/f.c")));
	target.m_sl.clear();
	QVERIFY(proj.loadFileList(&target));
	QCOMPARE(target.m_sl, slFiles + QStringList{QStringLiteral("/f.c")});

	// Option lines (cscope -k, -q) are not files
	QVERIFY(writeFile(sFiles, "-k\n-q\n"));
	QVERIFY(proj.isEmpty());
	QVERIFY(writeFile(sFiles, "-k\n/x.c\n-q\n"));
	target.m_sl.clear();
	QVERIFY(proj.loadFileList(&target));
	QCOMPARE(target.m_sl, QStringList{QStringLiteral("/x.c")});
}

// Removing and adding entries leaves all other bytes of the file as they are
void TestProject::updateFileList()
{
	QTemporaryDir tmp;
	Project proj;
	QVERIFY(tmp.isValid());
	QVERIFY(makeProject(tmp.path(), QStringLiteral("p"), proj));
	QString sFiles = tmp.path() + "/p/cscope.files";

	auto readBytes = [&sFiles]() {
		QFile file(sFiles);
		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
	};

	const QByteArray before("-k\n/a.c\n/caf\xe9.c\n/gone.c\n/gone.c\n/b.c");
	const QByteArray after("-k\n/a.c\n/caf\xe9.c\n/b.c\n/new.c\n");
	const QString sNew = QStringLiteral("/new.c");

	// Nothing to change: not even the missing newline is added
	QVERIFY(writeFile(sFiles, before));
	QVERIFY(proj.updateFileList({}, {}));
	QCOMPARE(readBytes(), before);

	QVERIFY(proj.updateFileList({QStringLiteral("/gone.c")},
		{sNew, QStringLiteral("/a.c"), sNew}));
	QCOMPARE(readBytes(), after);

	// Option lines are no entries
	QVERIFY(proj.updateFileList({QStringLiteral("-k")}, {}));
	QCOMPARE(readBytes(), after);

	// Windows line ends do not hide an entry
	QVERIFY(writeFile(sFiles, "/a.c\r\n/gone.c\r\n"));
	QVERIFY(proj.updateFileList({QStringLiteral("/gone.c")}, {}));
	QCOMPARE(readBytes(), QByteArray("/a.c\r\n"));

	// A link to the list stays a link
	QString sTarget = tmp.path() + "/list";
	QVERIFY(QFile::rename(sFiles, sTarget));
	QVERIFY(QFile::link(sTarget, sFiles));
	QVERIFY(proj.updateFileList({}, {sNew}));
	QVERIFY(QFileInfo(sFiles).isSymLink());
	QCOMPARE(readBytes(), QByteArray("/a.c\r\n/new.c\n"));
}

void TestProject::updateFileListFails()
{
	QTemporaryDir tmp;
	Project proj;
	QVERIFY(tmp.isValid());
	QVERIFY(makeProject(tmp.path(), QStringLiteral("p"), proj));

	// A directory cannot be opened as a file, not even by root
	QVERIFY(QDir().mkpath(tmp.path() + "/p/cscope.files"));
	QVERIFY(!proj.updateFileList({}, {QStringLiteral("/a.c")}));
}

void TestProject::containsHome_data()
{
	// '@' stands for the temporary directory
	QTest::addColumn<QString>("sRoot");
	QTest::addColumn<bool>("bContains");

	QTest::newRow("file system root") << QStringLiteral("/") << true;
	QTest::newRow("two levels up") << QStringLiteral("@") << true;
	QTest::newRow("parent") << QStringLiteral("@/home") << true;
	QTest::newRow("home") << QStringLiteral("@/home/me") << true;
	QTest::newRow("trailing slash") << QStringLiteral("@/home/me/") << true;
	QTest::newRow("link to home") << QStringLiteral("@/link") << true;
	QTest::newRow("below home") << QStringLiteral("@/home/me/src") << false;
	QTest::newRow("name prefix") << QStringLiteral("@/home/m") << false;
	QTest::newRow("empty") << QString() << false;
	QTest::newRow("unknown") << QStringLiteral("@/none") << false;
}

void TestProject::containsHome()
{
	QFETCH(QString, sRoot);
	QFETCH(bool, bContains);
	QTemporaryDir tmp;
	QVERIFY(tmp.isValid());
	QVERIFY(QDir().mkpath(tmp.path() + "/home/me/src"));
	QVERIFY(QDir().mkpath(tmp.path() + "/home/m"));
	QVERIFY(QFile::link(tmp.path() + "/home/me", tmp.path() + "/link"));

	const QByteArray oldHome = qgetenv("HOME");
	const auto restore = qScopeGuard([&oldHome]() { qputenv("HOME", oldHome); });
	qputenv("HOME", QFile::encodeName(tmp.path() + "/home/me"));

	sRoot.replace('@', tmp.path());
	QCOMPARE(ProjectBase::containsHome(sRoot), bContains);
}

void TestProject::defaultOptions_data()
{
	QTest::addColumn<bool>("bFast");
	QTest::addColumn<int>("nRebuild");
	QTest::addColumn<bool>("bAC");

	QTest::newRow("fast") << true << 10 << true;
	QTest::newRow("slow") << false << -1 << false;
}

void TestProject::defaultOptions()
{
	QFETCH(bool, bFast);
	QFETCH(int, nRebuild);
	QFETCH(bool, bAC);
	ProjectBase::Options opt;

	ProjectBase::setFastProfileDefaults(bFast);
	ProjectBase::getDefOptions(opt);
	ProjectBase::setFastProfileDefaults(true);

	QCOMPARE(opt.nAutoRebuildTime, nRebuild);
	QCOMPARE(opt.bACEnabled, bAC);
	QCOMPARE(opt.slFileTypes, (QStringList{QStringLiteral("*.c"),
		QStringLiteral("*.h")}));
	QCOMPARE(opt.sSrcRootPath, QStringLiteral("/"));
	QCOMPARE(opt.bInvIndex, DEF_INV_INDEX);
}

void TestProject::temporaryProject_data()
{
	QTest::addColumn<QByteArray>("header");
	QTest::addColumn<bool>("bOk");

	QTest::newRow("cscope 15 long path") << QByteArray("cscope 15 /" +
		QByteArray(5000, 'x') + " -c 0000001234\n") << true;
	QTest::newRow("two spaces") << QByteArray("cscope 15  /p\n") << true;
	QTest::newRow("no space") << QByteArray("cscope15 /p\n") << true;
	QTest::newRow("hello") << QByteArray("hello\n") << false;
	QTest::newRow("no number") << QByteArray("cscope x /p\n") << false;
	QTest::newRow("no path") << QByteArray("cscope 15\n") << false;
	QTest::newRow("empty") << QByteArray() << false;
}

// cscope.out files open as temporary projects (sscanf rules), without
// cscope flags and without an error message
void TestProject::temporaryProject()
{
	QFETCH(QByteArray, header);
	QFETCH(bool, bOk);
	QTemporaryDir tmp;
	ProjectBase proj;
	QString sError;
	QVERIFY(tmp.isValid());

	QString sFile = tmp.path() + "/cscope.out";
	QVERIFY(writeFile(sFile, header + "rest of the database\n"));
	QCOMPARE(proj.open(sFile, &sError), bOk);
	QVERIFY(sError.isEmpty());
	if (!bOk)
		return;

	QCOMPARE(proj.getArgs(), 0u);
	QVERIFY(proj.isTemporary());
	QCOMPARE(proj.getName(), QFileInfo(sFile).absoluteFilePath());
	QCOMPARE(proj.getSourceRoot(), QFileInfo(sFile).absolutePath());
}

// The sample project, created, scanned
// with DirScanner, stored and reopened through ProjectManager
void TestProject::sampleProjectEndToEnd()
{
	QTemporaryDir tmp;
	ProjectManager mgr;
	ProjectBase::Options opt;
	QString sProjDir, sError;
	QVERIFY(tmp.isValid());

	QString sSrc = tmp.path() + "/sample";
	QVERIFY(copyTree(sSourceDir + "/tests/tooldata/sample", sSrc));

	ProjectBase::getDefOptions(opt);
	opt.sSrcRootPath = sSrc;
	QVERIFY(QDir().mkpath(tmp.path() + "/projects"));
	QVERIFY2(mgr.create(QStringLiteral("sample"), tmp.path() + "/projects",
		opt, sProjDir, &sError), qPrintable(sError));
	QVERIFY2(mgr.open(sProjDir, &sError), qPrintable(sError));

	auto* pProj = dynamic_cast<Project*>(mgr.curProject());
	QVERIFY(pProj);
	QCOMPARE(pProj->getFileTypes(), QStringLiteral("*.c *.h"));
	QCOMPARE(pProj->getSourceRoot(), sSrc);

	DirScanner scanner;
	QSignalSpy spyDone(&scanner, &DirScanner::scanDone);
	scanner.start(pProj->getSourceRoot(), pProj->getFileTypes(), true, {});
	QVERIFY(spyDone.wait(10000));
	scanner.wait();

	ListSource source(scanner.getFiles());
	QVERIFY(pProj->storeFileList(&source));
	mgr.close();

	// Independent oracle: every *.c / *.h file of the copy
	QStringList slExpected;
	QDirIterator it(sSrc, QStringList{QStringLiteral("*.c"),
		QStringLiteral("*.h")}, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext())
		slExpected.append(it.next());
	slExpected.sort();
	QVERIFY(slExpected.count() >= 5);

	QVERIFY(mgr.open(sProjDir));
	ListTarget target;
	QVERIFY(mgr.curProject()->loadFileList(&target));
	target.m_sl.sort();
	QCOMPARE(target.m_sl, slExpected);
	QCOMPARE(spyDone.at(0).at(0).toInt(), slExpected.count());
}

QTEST_GUILESS_MAIN(TestProject)
#include "tst_project.moc"
