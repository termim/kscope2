/*
 * tst_sessionfile: Qt Test for SessionFile (src/frontends/sessionfile.cpp), the names and
 * the JSON format of the files that keep query pages and call trees between
 * sessions.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * See docs/formats.md.
 */

#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "frontends/sessionfile.h"

namespace
{
const QString s_sFormat = QStringLiteral("kscope-test");

/**
 * Writes a file in a directory.
 */
bool writeFile(const QString& sPath, const QByteArray& baData)
{
	QFile file(sPath);

	return file.open(QIODevice::WriteOnly) &&
		file.write(baData) == baData.size();
}

QByteArray readFile(const QString& sPath)
{
	QFile file(sPath);

	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
}

/**
 * Tests the names and the contents of session files.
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
	void roundTrip();
	void unreadable_data();
	void unreadable();
	void missingFile();
	void writeFails();
	void deleteFile_data();
	void deleteFile();
	void deleteForbidden();
	void deleteFails();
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

/**
 * A written object is read back, with any characters in its texts.
 */
void TestSessionFile::roundTrip()
{
	QTemporaryDir dir;
	QJsonObject obj, objRead;

	QVERIFY(dir.isValid());
	const QString sPath = dir.filePath("page1");
	obj["text"] = QStringLiteral("a\n\t\"\\ \u00e9\u4e2d <global>");
	obj["records"] = QJsonArray{QJsonObject{{"line", 42}}};
	QVERIFY(SessionFile::write(sPath, s_sFormat, obj));
	QVERIFY(SessionFile::read(sPath, s_sFormat, objRead));
	QCOMPARE(objRead["format"].toString(), s_sFormat);
	QCOMPARE(objRead["version"].toInt(), 1);
	QCOMPARE(objRead["text"], obj["text"]);
	QCOMPARE(objRead["records"], obj["records"]);
	QVERIFY(!SessionFile::isUnreadable(dir.path(), "missing"));

	// An existing file is replaced
	obj["text"] = QStringLiteral("new");
	QVERIFY(SessionFile::write(sPath, s_sFormat, obj));
	QVERIFY(SessionFile::read(sPath, s_sFormat, objRead));
	QCOMPARE(objRead["text"].toString(), QStringLiteral("new"));
}

/**
 * Contents that are refused.
 */
void TestSessionFile::unreadable_data()
{
	QTest::addColumn<QByteArray>("baData");
	QTest::addColumn<QString>("sWarning");

	QTest::newRow("other format")
		<< QByteArray("{\"format\":\"kscope-other\",\"version\":1}")
		<< "wrong format";
	QTest::newRow("no format") << QByteArray("{\"version\":1}")
		<< "wrong format";
	QTest::newRow("higher version")
		<< QByteArray("{\"format\":\"kscope-test\",\"version\":2}")
		<< "wrong version";
	QTest::newRow("no version")
		<< QByteArray("{\"format\":\"kscope-test\"}") << "wrong version";
	QTest::newRow("KScope 1.6") << QByteArray("VERSION=2\nmain\n1\nmain\n")
		<< "not a JSON object";
	QTest::newRow("cut off")
		<< QByteArray("{\"format\":\"kscope-test\",\"version\":1,\"te")
		<< "not a JSON object";
	QTest::newRow("list") << QByteArray("[1]") << "not a JSON object";
	QTest::newRow("empty") << QByteArray("") << "not a JSON object";
}

/**
 * A file with other contents is refused and stays; the object is unchanged.
 */
void TestSessionFile::unreadable()
{
	QFETCH(QByteArray, baData);
	QFETCH(QString, sWarning);
	QTemporaryDir dir;
	QJsonObject obj{{"old", true}};
	const QJsonObject objOld = obj;

	QVERIFY(dir.isValid());
	QVERIFY(writeFile(dir.filePath("page1"), baData));
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression(sWarning));
	QVERIFY(!SessionFile::read(dir.filePath("page1"), s_sFormat, obj));
	QCOMPARE(obj, objOld);
	QVERIFY(SessionFile::isUnreadable(dir.path(), "page1"));
	QCOMPARE(readFile(dir.filePath("page1")), baData);
}

/**
 * A missing file and a refused name are not reported as unreadable files.
 */
void TestSessionFile::missingFile()
{
	QTemporaryDir dir;
	QJsonObject obj;

	QVERIFY(dir.isValid());
	QVERIFY(QDir(dir.path()).mkdir("project"));
	QVERIFY(writeFile(dir.filePath("victim"), "x"));
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("cannot open"));
	QVERIFY(!SessionFile::read(dir.filePath("project/page1"), s_sFormat, obj));

	// Without a warning: a name is reported when the file is loaded
	QTest::failOnWarning(QRegularExpression(".*"));
	const QString sProject = dir.filePath("project");
	QVERIFY(!SessionFile::isUnreadable(sProject, "page1"));
	QVERIFY(!SessionFile::isUnreadable(sProject, "../victim"));
	QVERIFY(!SessionFile::isUnreadable(sProject, ".."));
	QVERIFY(!SessionFile::isUnreadable(sProject, ""));

	// A directory is no saved page
	QVERIFY(QDir(sProject).mkdir("dir"));
	QVERIFY(!SessionFile::isUnreadable(sProject, "dir"));
}

/**
 * If a file cannot be written, the previous one is kept.
 */
void TestSessionFile::writeFails()
{
	QTemporaryDir dir;

	QVERIFY(dir.isValid());
	const QString sPath = dir.filePath("page1");
	QVERIFY(writeFile(sPath, "previous"));
	QVERIFY(QFile::setPermissions(dir.path(),
		QFile::ReadOwner | QFile::ExeOwner));
	const bool bWritable = QFileInfo(dir.path()).isWritable();
	if (!bWritable) {
		QTest::ignoreMessage(QtWarningMsg,
			QRegularExpression("cannot (open|write)"));
	}
	const bool bWritten = !bWritable &&
		SessionFile::write(sPath, s_sFormat, QJsonObject());
	QVERIFY(QFile::setPermissions(dir.path(),
		QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
	if (bWritable)
		QSKIP("The user can write to every directory");

	QVERIFY(!bWritten);
	QCOMPARE(readFile(sPath), QByteArray("previous"));
}

void TestSessionFile::deleteFile_data()
{
	QTest::addColumn<QString>("sName");
	QTest::addColumn<bool>("bReadOnly");
	QTest::addColumn<bool>("bAllowed");

	QTest::newRow("page") << "page1" << false << true;
	QTest::newRow("read-only page") << "page1" << true << true;
	QTest::newRow("1.6 name") << "Functions_calling_<global>1" << false << true;
	QTest::newRow("project file") << "cscope.proj" << false << false;
	QTest::newRow("backup") << "cscope.proj.bak" << false << false;
	QTest::newRow("file list") << "cscope.files" << false << false;
	QTest::newRow("database") << "cscope.out" << false << false;
	QTest::newRow("outside") << "../victim" << false << false;
}

/**
 * Pages can be deleted, also if they are read-only. The files of the project
 * and those in other directories cannot.
 */
void TestSessionFile::deleteFile()
{
	QFETCH(QString, sName);
	QFETCH(bool, bReadOnly);
	QFETCH(bool, bAllowed);
	QTemporaryDir dir;
	QString sError("previous");

	QVERIFY(dir.isValid());
	QVERIFY(QDir(dir.path()).mkdir("project"));
	const QString sProject = dir.filePath("project");
	const QString sPath = sProject + '/' + sName;
	QVERIFY(writeFile(sPath, "x"));
	if (bReadOnly)
		QVERIFY(QFile::setPermissions(sPath, QFile::ReadOwner));

	QVERIFY(SessionFile::deleteState(sProject, sName) == (bAllowed ?
		SessionFile::DeleteState::Allowed : SessionFile::DeleteState::InUse));
	if (!bAllowed) {
		QTest::ignoreMessage(QtWarningMsg,
			QRegularExpression("not deleted, used by the project"));
	}
	QCOMPARE(SessionFile::remove(sProject, sName, &sError), bAllowed);
	QCOMPARE(sError, QString());
	QCOMPARE(QFile::exists(sPath), !bAllowed);
}

/**
 * A file without read permission and a file in a read-only directory are kept.
 * A file that is already gone counts as deleted in both cases.
 */
void TestSessionFile::deleteForbidden()
{
	QTemporaryDir dir;
	QString sError;

	QVERIFY(dir.isValid());
	const QString sPath = dir.filePath("page1");
	QVERIFY(writeFile(sPath, "x"));
	QVERIFY(SessionFile::remove(dir.path(), "gone", &sError));
	QCOMPARE(sError, QString());

	QVERIFY(QFile::setPermissions(sPath, QFile::WriteOwner));
	if (QFileInfo(sPath).isReadable())
		QSKIP("The user can read every file");

	const QRegularExpression reWarning("not deleted, no permission");
	QVERIFY(SessionFile::isUnreadable(dir.path(), "page1"));
	QVERIFY(SessionFile::deleteState(dir.path(), "page1") ==
		SessionFile::DeleteState::NoPermission);
	QTest::ignoreMessage(QtWarningMsg, reWarning);
	QVERIFY(!SessionFile::remove(dir.path(), "page1", &sError));
	QCOMPARE(sError, QString());
	QVERIFY(QFile::exists(sPath));

	QVERIFY(QFile::setPermissions(sPath, QFile::ReadOwner | QFile::WriteOwner));
	QVERIFY(QFile::setPermissions(dir.path(),
		QFile::ReadOwner | QFile::ExeOwner));
	const SessionFile::DeleteState state = SessionFile::deleteState(dir.path(),
		"page1");
	QTest::ignoreMessage(QtWarningMsg, reWarning);
	const bool bRemoved = SessionFile::remove(dir.path(), "page1", &sError);
	const bool bGone = SessionFile::remove(dir.path(), "gone", &sError);
	QVERIFY(QFile::setPermissions(dir.path(),
		QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

	QVERIFY(state == SessionFile::DeleteState::NoPermission);
	QVERIFY(!bRemoved);
	QVERIFY(bGone);
	QCOMPARE(sError, QString());
	QVERIFY(QFile::exists(sPath));
}

/**
 * The error of the system is returned if it refuses to delete. A directory
 * cannot be deleted as a file.
 */
void TestSessionFile::deleteFails()
{
	QTemporaryDir dir;
	QString sError;

	QVERIFY(dir.isValid());
	QVERIFY(QDir(dir.path()).mkdir("page1"));
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("cannot delete"));
	QVERIFY(!SessionFile::remove(dir.path(), "page1", &sError));
	QVERIFY(!sError.isEmpty());
	QVERIFY(QFileInfo(dir.filePath("page1")).isDir());
}

QTEST_GUILESS_MAIN(TestSessionFile)

#include "tst_sessionfile.moc"
