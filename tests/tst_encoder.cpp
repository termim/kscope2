/*
 * tst_encoder: Qt Test for Encoder (src/encoder.cpp), the hex encoding KScope uses for
 * the text of calls in saved call-tree/graph files (docs/formats.md, Encoder).
 *
 * Also the quotes and backslashes around names in these files and in the input and output
 * of dot.
 */

#include <QString>
#include <QtTest>

#include "encoder.h"

class TestEncoder : public QObject
{
	Q_OBJECT

private Q_SLOTS:
	void encodeKnownValues_data();
	void encodeKnownValues();
	void roundTrip_data();
	void roundTrip();
	void decodeEveryHexDigit();
	void decode16Text();
	void names_data();
	void names();
	void unescapeOther();
};

void TestEncoder::encodeKnownValues_data()
{
	QTest::addColumn<QString>("plain");
	QTest::addColumn<QString>("encoded");

	QTest::newRow("empty") << QString() << QString();
	QTest::newRow("colon") << QStringLiteral(":") << QStringLiteral("3A");
	QTest::newRow("call") << QStringLiteral("log_msg(n);")
		<< QStringLiteral("6C6F675F6D7367286E293B");
	QTest::newRow("Latin") << QStringLiteral("Gr\u00fc\u00dfe")
		<< QStringLiteral("4772C3BCC39F65");
	QTest::newRow("Cyrillic") << QStringLiteral("\u0434\u0430")
		<< QStringLiteral("D0B4D0B0");
}

void TestEncoder::encodeKnownValues()
{
	QFETCH(QString, plain);
	QFETCH(QString, encoded);

	QCOMPARE(QString::fromLatin1(Encoder::encode(plain)), encoded);
	QCOMPARE(Encoder::decode(encoded), plain);
}

void TestEncoder::roundTrip_data()
{
	QTest::addColumn<QString>("plain");

	QString printable;
	for (int c = 0x20; c < 0x7f; c++)
		printable += QChar(c);

	QTest::newRow("empty") << QString();
	QTest::newRow("printable ascii") << printable;
	// ':' (0x3A), 'J' (0x4A), 'Z' (0x5A), 'j' (0x6A), 'z' (0x7A) have an 'A' nibble
	QTest::newRow("A nibbles") << QStringLiteral(":JZjz");
	QTest::newRow("source line") << QStringLiteral("\tlog_msg(\"total\", total);");
}

void TestEncoder::roundTrip()
{
	QFETCH(QString, plain);

	const QString encoded = QString::fromLatin1(Encoder::encode(plain));
	QCOMPARE(encoded.size(), plain.size() * 2);
	QCOMPARE(Encoder::decode(encoded), plain);
}

void TestEncoder::decodeEveryHexDigit()
{
	// Every digit 0-9 and A-F, high and low nibble. A single byte >= 0x80 is not
	// UTF-8 and is read as Latin-1.
	const char *szDigits = "0123456789ABCDEF";

	for (int hi = 0; hi < 16; hi++) {
		for (int lo = 0; lo < 16; lo++) {
			const QString sHex = QString(QChar(szDigits[hi])) + QChar(szDigits[lo]);
			QCOMPARE(Encoder::decode(sHex), QString(QChar((hi << 4) | lo)));
		}
	}
}

/**
 * KScope 1.6 wrote the characters '(' to '/' for the high digits 8 to F.
 */
void TestEncoder::decode16Text()
{
	// A source file in Latin-1, and one in UTF-8
	QCOMPARE(Encoder::decode(QStringLiteral("4772/C-F65")),
		QStringLiteral("Gr\u00fc\u00dfe"));
	QCOMPARE(Encoder::decode(QStringLiteral("4772,3+C,3)F65")),
		QStringLiteral("Gr\u00fc\u00dfe"));
	QCOMPARE(Encoder::decode(QStringLiteral("(0")), QString(QChar(0x80)));
}

void TestEncoder::names_data()
{
	QTest::addColumn<QString>("plain");
	QTest::addColumn<QString>("quoted");

	QTest::newRow("identifier") << "log_msg2" << "log_msg2";
	QTest::newRow("underscore") << "_x" << "_x";
	QTest::newRow("global") << "<global>" << "\"<global>\"";
	QTest::newRow("method") << "Foo::bar" << "\"Foo::bar\"";
	QTest::newRow("space") << "operator new" << "\"operator new\"";
	QTest::newRow("multi-call") << "00a1" << "\"00a1\"";
	QTest::newRow("keyword") << "node" << "\"node\"";
	QTest::newRow("keyword, other case") << "Strict" << "\"Strict\"";
	QTest::newRow("tree keyword") << "callingtree" << "\"callingtree\"";
	QTest::newRow("part of a keyword") << "nodes" << "nodes";
	QTest::newRow("quote") << "a\"b" << "\"a\\\"b\"";
	QTest::newRow("backslash") << "c\\" << "\"c\\\\\"";
	QTest::newRow("backslash and quote") << "\\\"" << "\"\\\\\\\"\"";
	QTest::newRow("not ASCII") << QStringLiteral("\u00e9")
		<< QStringLiteral("\"\u00e9\"");
	QTest::newRow("empty") << "" << "\"\"";
}

/**
 * Names are quoted only if necessary, and unescape() restores them.
 */
void TestEncoder::names()
{
	QFETCH(QString, plain);
	QFETCH(QString, quoted);

	QCOMPARE(Encoder::quoteName(plain), quoted);
	QCOMPARE(Encoder::unescape(Encoder::escape(plain)), plain);
	if (quoted.startsWith('"'))
		QCOMPARE(Encoder::unescape(quoted.mid(1, quoted.size() - 2)), plain);
}

/**
 * Texts that escape() does not write.
 */
void TestEncoder::unescapeOther()
{
	// A path from a file of an earlier version
	QCOMPARE(Encoder::unescape("/src/a\\b.c"), QString("/src/a\\b.c"));
	// A name that dot has broken
	QCOMPARE(Encoder::unescape("ab\\\ncd"), QString("abcd"));
	QCOMPARE(Encoder::unescape("ab\\"), QString("ab\\"));
}

QTEST_GUILESS_MAIN(TestEncoder)

#include "tst_encoder.moc"
