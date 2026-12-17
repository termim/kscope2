/*
 * tst_sessionfile: Qt Test for SessionFile (src/sessionfile.cpp), the names of the
 * files that keep query pages and call trees between sessions.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/formats.md.
 */

#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "sessionfile.h"

/**
 * Tests the names of session files.
 */
class TestSessionFile : public QObject
{
	Q_OBJECT

private slots:
	void freeName_data();
	void freeName();
	void numbersInUse();
	void validName_data();
	void validName();
};

/**
 * Texts and the names made of them in an empty directory.
 */
void TestSessionFile::freeName_data()
{
	QTest::addColumn<QString>("sBase");
	QTest::addColumn<QString>("sName");

	QTest::newRow("function") << "main" << "main1";
	QTest::newRow("caption") << "References to log_msg"
		<< "References_to_log_msg1";
	QTest::newRow("file") << "Files named my-file.c" << "Files_named_my-file.c1";
	QTest::newRow("slash") << "a/b" << "a_b1";
	QTest::newRow("global") << "<global>" << "_global_1";
	QTest::newRow("method") << "Foo::bar" << "Foo__bar1";
	QTest::newRow("parent directory") << "../x" << "_._x1";
	QTest::newRow("hidden") << ".x" << "_x1";
	QTest::newRow("dot") << "." << "_1";
	QTest::newRow("not ASCII") << QStringLiteral("\u00e9t\u00e9") << "_t_1";
	QTest::newRow("line end") << "a\nb" << "a_b1";
	QTest::newRow("empty") << "" << "saved1";
	QTest::newRow("100 characters") << QString(100, 'x')
		<< QString(100, 'x') + '1';
	QTest::newRow("300 characters") << QString(300, 'x')
		<< QString(100, 'x') + '1';
}

/**
 * Every text gives a name that is valid and can be used for a file.
 */
void TestSessionFile::freeName()
{
	QFETCH(QString, sBase);
	QFETCH(QString, sName);
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	QCOMPARE(SessionFile::freeName(dir.path(), sBase), sName);
	QVERIFY(SessionFile::isValidName(sName));

	QFile file(dir.filePath(sName));
	QVERIFY(file.open(QIODevice::WriteOnly));
}

/**
 * Numbers of existing files are skipped, starting with the given number.
 */
void TestSessionFile::numbersInUse()
{
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	for (const char* szName : {"main1", "main2", "main4", "a_b1"}) {
		QFile file(dir.filePath(QLatin1String(szName)));
		QVERIFY(file.open(QIODevice::WriteOnly));
	}

	QCOMPARE(SessionFile::freeName(dir.path(), "main"), QString("main3"));
	QCOMPARE(SessionFile::freeName(dir.path(), "main", 4), QString("main5"));
	QCOMPARE(SessionFile::freeName(dir.path(), "main", 7), QString("main7"));

	// Different texts can give the same base
	QCOMPARE(SessionFile::freeName(dir.path(), "a/b"), QString("a_b2"));
}

/**
 * Names from a project file.
 */
void TestSessionFile::validName_data()
{
	QTest::addColumn<QString>("sName");
	QTest::addColumn<bool>("bValid");

	QTest::newRow("page") << "References_to_log_msg1" << true;
	QTest::newRow("1.6 name") << "Functions_calling_<global>1" << true;
	QTest::newRow("three dots") << "..." << true;
	QTest::newRow("empty") << "" << false;
	QTest::newRow("directory") << "." << false;
	QTest::newRow("parent") << ".." << false;
	QTest::newRow("outside") << "../victim" << false;
	QTest::newRow("absolute") << "/etc/passwd" << false;
	QTest::newRow("subdirectory") << "a/b" << false;
}

/**
 * Only names of files in the project directory are accepted.
 */
void TestSessionFile::validName()
{
	QFETCH(QString, sName);
	QFETCH(bool, bValid);

	if (!bValid) {
		QTest::ignoreMessage(QtWarningMsg,
			QRegularExpression(QStringLiteral("file name refused")));
	}
	QCOMPARE(SessionFile::isValidName(sName), bValid);
}

QTEST_GUILESS_MAIN(TestSessionFile)

#include "tst_sessionfile.moc"
