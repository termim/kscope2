/*
 * tst_kscopeconfig.cpp - KScopeConfig on KF6 KConfig and the KDE 3 value
 * helpers (src/kscopeconfig.cpp, src/kde3config.cpp).
 *
 * The KDE 3 dumps under tests/fixtures/kscoperc/kde3/ were written and read by
 * KDE 3 itself and are the authority for how values are read. The tests never touch ~/.config or ~/.kde: Qt test mode
 * paths and KDEHOME in a temporary directory.
 */

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <KConfig>
#include <KConfigGroup>
#include "cfgcase.h"
#include "kde3config.h"
#include "kscopeconfig.h"

namespace
{

const QString s_sFixtures = QStringLiteral(KSCOPE_SOURCE_DIR
	"/tests/fixtures/kscoperc");

QStringList fixtureCases()
{
	return { QStringLiteral("custom"), QStringLiteral("defaults"),
		QStringLiteral("empty-programs"), QStringLiteral("oddvalues") };
}

QString readFile(const QString& sPath)
{
	QFile file(sPath);
	if (!file.open(QIODevice::ReadOnly))
		return QString();
	return QString::fromUtf8(file.readAll());
}

/** Writes one raw entry to a configuration file. */
void writeEntry(const QString& sFile, const QString& sGroup, const char* pKey,
	const QString& sValue)
{
	KConfig conf(sFile, KConfig::SimpleConfig);
	KConfigGroup grp = conf.group(sGroup);
	grp.writeEntry(pKey, sValue);
	Kde3Config::syncConfig(&conf);
}

/** Compares two dumps line by line, for a readable failure. */
void compareDumps(const QString& sActual, const QString& sExpected)
{
	const QStringList slActual = sActual.split(QLatin1Char('\n'));
	const QStringList slExpected = sExpected.split(QLatin1Char('\n'));
	for (int i = 0; i < qMin(slActual.count(), slExpected.count()); i++)
		QCOMPARE(slActual[i], slExpected[i]);
	QCOMPARE(slActual.count(), slExpected.count());
}

} // namespace

class TestKScopeConfig : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void cleanup();
	void kde3Values();
	void readKde3Fixture_data();
	void readKde3Fixture();
	void portRoundTrip_data();
	void portRoundTrip();
	void defaultsOnEmptyFile();
	void loadDefault();
	void recentProjects();
	void fontsWrittenOnlyWhenChanged();
	void invalidEnums_data();
	void invalidEnums();
	void toolBarStyle();
	void treeOptions();
	void imageViewer();
	void migration();
	void noMigrationWhenNewExists();
	void noMigrationWithExplicitPath();
	void workspaceState();

private:
	/** An empty KDEHOME for the whole run. */
	QTemporaryDir m_kdeHome;
};

void TestKScopeConfig::initTestCase()
{
	QStandardPaths::setTestModeEnabled(true);
	QVERIFY(m_kdeHome.isValid());
	qputenv("KDEHOME", m_kdeHome.path().toLocal8Bit());
	QFile::remove(KScopeConfig::defaultFilePath());
}

void TestKScopeConfig::cleanup()
{
	qputenv("KDEHOME", m_kdeHome.path().toLocal8Bit());
	QFile::remove(KScopeConfig::defaultFilePath());
}

void TestKScopeConfig::kde3Values()
{
	QTemporaryDir dir;
	const QString sFile = dir.filePath(QStringLiteral("values"));
	const QColor clrDef(1, 2, 3);
	
	// Colours: the results KDE 3 gave for the same values (oddvalues.out)
	const QList<QPair<QString, QColor>> colors = {
		{ QStringLiteral("16,32,48"), QColor(16, 32, 48) },
		{ QStringLiteral("#102030"), QColor(0x10, 0x20, 0x30) },
		{ QStringLiteral("invalid"), clrDef },
		{ QStringLiteral("red"), clrDef },
		{ QStringLiteral("#zzzzzz"), QColor() },
		{ QStringLiteral("1,2"), clrDef },
		{ QStringLiteral("a,b,c"), QColor(0, 0, 0) },
		{ QStringLiteral("300,0,0"), QColor() }
	};
	for (const auto& c : colors) {
		writeEntry(sFile, QStringLiteral("Colors"), "Probe", c.first);
		KConfig conf(sFile, KConfig::SimpleConfig);
		QColor clr = Kde3Config::readColor(conf.group(QStringLiteral("Colors")),
			"Probe", clrDef);
		QVERIFY2(clr.isValid() == c.second.isValid(), qPrintable(c.first));
		if (clr.isValid())
			QCOMPARE(clr, c.second);
	}
	{
		KConfig conf(sFile, KConfig::SimpleConfig);
		KConfigGroup grp = conf.group(QStringLiteral("Colors"));
		QCOMPARE(Kde3Config::readColor(grp, "Missing", clrDef), clrDef);
		Kde3Config::writeColor(grp, "Written", QColor(16, 32, 48));
		QCOMPARE(grp.readEntry("Written", QString()),
			QStringLiteral("16,32,48"));
	}
	
	// Fonts: Qt 3 10-field form, Qt 6 form, garbage
	QFont fontDef(QStringLiteral("Default Family"));
	writeEntry(sFile, QStringLiteral("Fonts"), "Qt3",
		QStringLiteral("Monospace,11,-1,5,75,1,0,0,0,0"));
	QFont fontQt6(QStringLiteral("Serif"));
	fontQt6.setPointSize(13);
	fontQt6.setItalic(true);
	writeEntry(sFile, QStringLiteral("Fonts"), "Qt6", fontQt6.toString());
	writeEntry(sFile, QStringLiteral("Fonts"), "Bad",
		QStringLiteral("Mono,abc,-1,5,50,0,0,0,0,0"));
	{
		KConfig conf(sFile, KConfig::SimpleConfig);
		KConfigGroup grp = conf.group(QStringLiteral("Fonts"));
		QFont font = Kde3Config::readFont(grp, "Qt3", fontDef);
		QCOMPARE(font.family(), QStringLiteral("Monospace"));
		QCOMPARE(font.pointSize(), 11);
		QCOMPARE(font.weight(), QFont::Bold);
		QVERIFY(font.italic());
		
		font = Kde3Config::readFont(grp, "Qt6", fontDef);
		QCOMPARE(font.family(), QStringLiteral("Serif"));
		QCOMPARE(font.pointSize(), 13);
		QVERIFY(font.italic());
		
		QCOMPARE(Kde3Config::readFont(grp, "Bad", fontDef), fontDef);
		QCOMPARE(Kde3Config::readFont(grp, "Missing", fontDef), fontDef);
		
		QFont fontOut(QStringLiteral("Sans Serif"));
		fontOut.setPointSize(9);
		fontOut.setBold(true);
		fontOut.setItalic(true);
		Kde3Config::writeFont(grp, "Written", fontOut);
		QStringList slFields = grp.readEntry("Written", QString())
			.split(QLatin1Char(','));
		QCOMPARE(slFields.count(), 10);
		QCOMPARE(slFields[4], QStringLiteral("75"));
		font = Kde3Config::readFont(grp, "Written", fontDef);
		QCOMPARE(font.family(), fontOut.family());
		QCOMPARE(font.pointSize(), 9);
		QVERIFY(font.bold());
		QVERIFY(font.italic());
	}
	
	// Integer list: "abc,300" reads as 0,300 in KDE 3 (oddvalues.out)
	writeEntry(sFile, QStringLiteral("Geometry"), "Editor",
		QStringLiteral("abc,300"));
	KConfig conf(sFile, KConfig::SimpleConfig);
	QCOMPARE(Kde3Config::readIntList(conf.group(QStringLiteral("Geometry")),
		"Editor"), QList<int>({ 0, 300 }));
}

void TestKScopeConfig::readKde3Fixture_data()
{
	QTest::addColumn<QString>("sCase");
	for (const QString& sCase : fixtureCases())
		QTest::newRow(qPrintable(sCase)) << sCase;
}

void TestKScopeConfig::readKde3Fixture()
{
	QFETCH(QString, sCase);
	QTemporaryDir dir;
	const QString sFile = dir.filePath(QStringLiteral("kscoperc"));
	
	QVERIFY(QFile::copy(s_sFixtures + QStringLiteral("/kde3/") + sCase +
		QStringLiteral("/kscoperc"), sFile));
	KScopeConfig conf;
	conf.setFilePath(sFile);
	conf.load();
	compareDumps(CfgCase::dump(conf, sFile), readFile(s_sFixtures +
		QStringLiteral("/kde3/") + sCase + QStringLiteral(".out")));
}

void TestKScopeConfig::portRoundTrip_data()
{
	readKde3Fixture_data();
}

void TestKScopeConfig::portRoundTrip()
{
	QFETCH(QString, sCase);
	QTemporaryDir dir;
	const QString sFile = dir.filePath(QStringLiteral("kscoperc"));
	QStringList slRaw;
	QString sError;
	
	// Written as cfgtool write does
	{
		KScopeConfig conf;
		conf.setFilePath(sFile);
		conf.load();
		conf.loadDefault();
		QVERIFY2(CfgCase::apply(s_sFixtures + QStringLiteral("/cases/") +
			sCase + QStringLiteral(".in"), conf, slRaw, &sError),
			qPrintable(sError));
		conf.store();
	}
	QVERIFY2(CfgCase::writeRaw(sFile, slRaw, &sError), qPrintable(sError));
	
	// Read by a second object: as KDE 3 read its own file
	KScopeConfig conf;
	conf.setFilePath(sFile);
	conf.load();
	compareDumps(CfgCase::dump(conf, sFile), readFile(s_sFixtures +
		QStringLiteral("/kde3/") + sCase + QStringLiteral(".out")));
	
	if (sCase == QLatin1String("defaults")) {
		KConfig file(sFile, KConfig::SimpleConfig);
		QVERIFY(!file.hasGroup(QStringLiteral("Fonts")));
	}
}

void TestKScopeConfig::defaultsOnEmptyFile()
{
	QTemporaryDir dir;
	const QString sFile = dir.filePath(QStringLiteral("kscoperc"));
	
	{
		KScopeConfig conf;
		conf.setFilePath(sFile);
		conf.load();
		QVERIFY(conf.getCscopePath().isEmpty());
		QVERIFY(conf.getCtagsPath().isEmpty());
		QVERIFY(conf.getDotPath().isEmpty());
		QVERIFY(conf.getShowTagList());
		QCOMPARE(conf.getEditorSizes(), SPLIT_SIZES({ 200, 800 }));
		QVERIFY(conf.getRecentProjects().isEmpty());
		QCOMPARE(conf.getColor(KScopeConfig::FileListFore), QColor(Qt::black));
		QCOMPARE(conf.getColor(KScopeConfig::FileListBack), QColor(Qt::white));
		QCOMPARE(conf.getColor(KScopeConfig::GraphBack),
			QColor(0xc0, 0xc0, 0xc0));
		QCOMPARE(conf.getColor(KScopeConfig::GraphNode),
			QColor(0xc0, 0xff, 0x80));
		QCOMPARE(conf.getColor(KScopeConfig::GraphMultiCall),
			QColor(0xff, 0x80, 0x00));
		QCOMPARE(conf.getCtagSortOrder(), KScopeConfig::NameAsc);
		QVERIFY(!conf.getReadOnlyMode());
		QVERIFY(conf.getLoadLastProj());
		QVERIFY(conf.getAutoTagHl());
		QVERIFY(!conf.getUseBriefQueryCaptions());
		QVERIFY(conf.getWarnModifiedOnDisk());
		QVERIFY(conf.getAutoSortFiles());
		QCOMPARE(conf.getExtEditor(), QStringLiteral("kate --line %L %F"));
		QCOMPARE(conf.getSysProfile(), KScopeConfig::Fast);
		QCOMPARE(conf.getEditorPopup(), KScopeConfig::Embedded);
		QCOMPARE(conf.getToolBarStyle(), KScopeConfig::DesktopDefault);
		QCOMPARE(conf.getTreeDirsFirst(), true);
		QCOMPARE(conf.getTreeShowHidden(), false);
		QVERIFY(conf.getImageViewer().isEmpty());
		QCOMPARE(conf.getGraphOrientation(), QStringLiteral("TB"));
		QCOMPARE(conf.getGraphMaxNodeDegree(), 10);
		QCOMPARE(conf.getDefGraphView(), 0);
		QVERIFY(conf.isFirstTime());
		QVERIFY(conf.showWelcomeDlg());
		conf.store();
	}
	
	KScopeConfig conf;
	conf.setFilePath(sFile);
	conf.load();
	QVERIFY(!conf.isFirstTime());
	QVERIFY(!conf.showWelcomeDlg());
}

void TestKScopeConfig::loadDefault()
{
	QTemporaryDir dir;
	KScopeConfig conf;
	
	conf.setFilePath(dir.filePath(QStringLiteral("kscoperc")));
	conf.load();
	conf.setCscopePath(QStringLiteral("/opt/cscope"));
	conf.setGraphOrientation(QStringLiteral("LR"));
	conf.addRecentProject(QStringLiteral("/home/user/proj"));
	conf.loadDefault();
	QCOMPARE(conf.getCscopePath(), QStringLiteral("/usr/bin/cscope"));
	QCOMPARE(conf.getCtagsPath(), QStringLiteral("/usr/bin/ctags"));
	QCOMPARE(conf.getDotPath(), QStringLiteral("/usr/bin/dot"));
	QCOMPARE(conf.getGraphOrientation(), QStringLiteral("TB"));
	QCOMPARE(conf.getRecentProjects(),
		QStringList({ QStringLiteral("/home/user/proj") }));
}

void TestKScopeConfig::recentProjects()
{
	QTemporaryDir dir;
	const QString sFile = dir.filePath(QStringLiteral("kscoperc"));
	const QString sOdd1 = QStringLiteral("/home/user/a,b");
	const QString sOdd2 = QStringLiteral("/home/user/c\\d");
	
	{
		KScopeConfig conf;
		conf.setFilePath(sFile);
		conf.load();
		conf.addRecentProject(QStringLiteral("a"));
		conf.addRecentProject(QStringLiteral("b"));
		conf.addRecentProject(QStringLiteral("a"));
		QCOMPARE(conf.getRecentProjects(),
			QStringList({ QStringLiteral("a"), QStringLiteral("b") }));
		conf.removeRecentProject(QStringLiteral("b"));
		QCOMPARE(conf.getRecentProjects(),
			QStringList({ QStringLiteral("a") }));
		conf.addRecentProject(sOdd1);
		conf.addRecentProject(sOdd2);
		conf.store();
	}
	
	KScopeConfig conf;
	conf.setFilePath(sFile);
	conf.load();
	QCOMPARE(conf.getRecentProjects(),
		QStringList({ sOdd2, sOdd1, QStringLiteral("a") }));
}

void TestKScopeConfig::fontsWrittenOnlyWhenChanged()
{
	QTemporaryDir dir;
	const QString sFile = dir.filePath(QStringLiteral("kscoperc"));
	KScopeConfig conf;
	
	conf.setFilePath(sFile);
	conf.load();
	conf.store();
	{
		KConfig file(sFile, KConfig::SimpleConfig);
		QVERIFY(!file.hasGroup(QStringLiteral("Fonts")));
	}
	
	conf.setFont(KScopeConfig::Graph, QFont(QStringLiteral("Serif"), 15));
	conf.store();
	KConfig file(sFile, KConfig::SimpleConfig);
	QVERIFY(file.hasGroup(QStringLiteral("Fonts")));
	QVERIFY(file.group(QStringLiteral("Fonts")).hasKey("Graph"));
}

void TestKScopeConfig::invalidEnums_data()
{
	QTest::addColumn<QString>("sKey");
	QTest::addColumn<QString>("sValue");
	QTest::newRow("CtagSortOrder") << "CtagSortOrder" << "9";
	QTest::newRow("SystemProfile") << "SystemProfile" << "7";
	QTest::newRow("EditorPopup") << "EditorPopup" << "3";
	QTest::newRow("ToolBarStyle") << "ToolBarStyle" << "3";
}

void TestKScopeConfig::invalidEnums()
{
	QFETCH(QString, sKey);
	QFETCH(QString, sValue);
	QTemporaryDir dir;
	const QString sFile = dir.filePath(QStringLiteral("kscoperc"));
	KScopeConfig conf;
	
	writeEntry(sFile, QStringLiteral("Options"), sKey.toLatin1().constData(),
		sValue);
	conf.setFilePath(sFile);
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression(
		QStringLiteral("invalid value %1 for %2").arg(sValue, sKey)));
	conf.load();
	QCOMPARE(conf.getCtagSortOrder(), KScopeConfig::NameAsc);
	QCOMPARE(conf.getSysProfile(), KScopeConfig::Fast);
	QCOMPARE(conf.getEditorPopup(), KScopeConfig::Embedded);
	QCOMPARE(conf.getToolBarStyle(), KScopeConfig::DesktopDefault);
}

/**
 * The look of the toolbar buttons is stored, and the defaults reset it.
 */
void TestKScopeConfig::toolBarStyle()
{
	QTemporaryDir dir;
	const QString sFile = dir.filePath(QStringLiteral("kscoperc"));

	for (KScopeConfig::ToolBarStyle style : {KScopeConfig::IconsOnly,
		KScopeConfig::IconsAndText, KScopeConfig::DesktopDefault}) {
		KScopeConfig conf;
		conf.setFilePath(sFile);
		conf.load();
		conf.setToolBarStyle(style);
		conf.store();

		KScopeConfig confRead;
		confRead.setFilePath(sFile);
		confRead.load();
		QCOMPARE(confRead.getToolBarStyle(), style);
		confRead.loadDefault();
		QCOMPARE(confRead.getToolBarStyle(), KScopeConfig::DesktopDefault);
	}
}

/**
 * The options of the file tree are stored, and the defaults reset them.
 */
void TestKScopeConfig::treeOptions()
{
	QTemporaryDir dir;
	const QString sFile = dir.filePath(QStringLiteral("kscoperc"));

	KScopeConfig conf;
	conf.setFilePath(sFile);
	conf.load();
	conf.setTreeDirsFirst(false);
	conf.setTreeShowHidden(true);
	conf.store();

	KScopeConfig confRead;
	confRead.setFilePath(sFile);
	confRead.load();
	QCOMPARE(confRead.getTreeDirsFirst(), false);
	QCOMPARE(confRead.getTreeShowHidden(), true);
	confRead.loadDefault();
	QCOMPARE(confRead.getTreeDirsFirst(), true);
	QCOMPARE(confRead.getTreeShowHidden(), false);
}

/**
 * The program that opens images is stored, and the defaults forget it.
 */
void TestKScopeConfig::imageViewer()
{
	QTemporaryDir dir;
	const QString sFile = dir.filePath(QStringLiteral("kscoperc"));
	const QString sProgram = QStringLiteral("/opt/my viewer/view");

	KScopeConfig conf;
	conf.setFilePath(sFile);
	conf.load();
	conf.setImageViewer(sProgram);
	conf.store();

	KScopeConfig confRead;
	confRead.setFilePath(sFile);
	confRead.load();
	QCOMPARE(confRead.getImageViewer(), sProgram);
	confRead.loadDefault();
	QVERIFY(confRead.getImageViewer().isEmpty());
}

void TestKScopeConfig::migration()
{
	QTemporaryDir kdeHome;
	const QString sLegacy = kdeHome.filePath(
		QStringLiteral("share/config/kscoperc"));
	QString sBefore;
	
	QVERIFY(QDir().mkpath(kdeHome.filePath(QStringLiteral("share/config"))));
	QVERIFY(QFile::copy(s_sFixtures + QStringLiteral("/kde3/custom/kscoperc"),
		sLegacy));
	sBefore = readFile(sLegacy);
	qputenv("KDEHOME", kdeHome.path().toLocal8Bit());
	QVERIFY(!QFile::exists(KScopeConfig::defaultFilePath()));
	
	KScopeConfig conf;
	QTest::ignoreMessage(QtInfoMsg, QRegularExpression(
		QStringLiteral("migrated settings from")));
	conf.load();
	QCOMPARE(conf.getCscopePath(), QStringLiteral("/opt/my tools,x/cscope"));
	QCOMPARE(conf.getGraphOrientation(), QStringLiteral("LR"));
	QVERIFY(QFile::exists(KScopeConfig::defaultFilePath()));
	
	// The KDE 3 file is never changed, even by store()
	conf.setCscopePath(QStringLiteral("/usr/local/bin/cscope"));
	conf.store();
	QCOMPARE(readFile(sLegacy), sBefore);
}

void TestKScopeConfig::noMigrationWhenNewExists()
{
	QTemporaryDir kdeHome;
	
	QVERIFY(QDir().mkpath(kdeHome.filePath(QStringLiteral("share/config"))));
	QVERIFY(QFile::copy(s_sFixtures + QStringLiteral("/kde3/custom/kscoperc"),
		kdeHome.filePath(QStringLiteral("share/config/kscoperc"))));
	qputenv("KDEHOME", kdeHome.path().toLocal8Bit());
	QVERIFY(QDir().mkpath(QFileInfo(KScopeConfig::defaultFilePath())
		.absolutePath()));
	writeEntry(KScopeConfig::defaultFilePath(), QStringLiteral("Programs"),
		"CScope", QStringLiteral("/new/cscope"));
	
	KScopeConfig conf;
	conf.load();
	QCOMPARE(conf.getCscopePath(), QStringLiteral("/new/cscope"));
	QCOMPARE(conf.getGraphOrientation(), QStringLiteral("TB"));
}

void TestKScopeConfig::noMigrationWithExplicitPath()
{
	QTemporaryDir kdeHome, dir;
	const QString sFile = dir.filePath(QStringLiteral("kscoperc"));
	
	QVERIFY(QDir().mkpath(kdeHome.filePath(QStringLiteral("share/config"))));
	QVERIFY(QFile::copy(s_sFixtures + QStringLiteral("/kde3/custom/kscoperc"),
		kdeHome.filePath(QStringLiteral("share/config/kscoperc"))));
	qputenv("KDEHOME", kdeHome.path().toLocal8Bit());
	
	KScopeConfig conf;
	conf.setFilePath(sFile);
	conf.load();
	QVERIFY(conf.getCscopePath().isEmpty());
	QVERIFY(!QFile::exists(KScopeConfig::defaultFilePath()));
}

void TestKScopeConfig::workspaceState()
{
	QTemporaryDir dir;
	const QString sFile = dir.filePath(QStringLiteral("kscoperc"));
	const QByteArray baState("\x00\x01layout", 8);
	
	// A KDE 3 dock layout key, written by 1.6.2, stays in the file
	writeEntry(sFile, QStringLiteral("Workspace"), "Version",
		QStringLiteral("1"));
	{
		KScopeConfig conf;
		conf.setFilePath(sFile);
		conf.load();
		QVERIFY(conf.getWorkspaceState().isEmpty());
		conf.setWorkspaceState(baState);
		conf.store();
	}
	{
		KScopeConfig conf;
		conf.setFilePath(sFile);
		conf.load();
		QCOMPARE(conf.getWorkspaceState(), baState);
		KConfig file(sFile, KConfig::SimpleConfig);
		QCOMPARE(file.group(QStringLiteral("Workspace")).readEntry("Version",
			QString()), QStringLiteral("1"));
	}
	
	// Invalid base64: empty state (default layout) and a warning
	writeEntry(sFile, QStringLiteral("Workspace"), "Qt6State",
		QStringLiteral("!!not base64!!"));
	KScopeConfig conf;
	conf.setFilePath(sFile);
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression(
		QStringLiteral("ignoring invalid workspace state")));
	conf.load();
	QVERIFY(conf.getWorkspaceState().isEmpty());
}

QTEST_MAIN(TestKScopeConfig)

#include "tst_kscopeconfig.moc"
