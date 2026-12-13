/*
 * tst_encoder: Qt Test for Encoder (src/encoder.cpp), the hex encoding KScope uses for
 * the text of calls in saved call-tree/graph files (docs/baseline/formats.md, Encoder).
 *
 * 1.6.2 decoded the hex digit 'A' incorrectly (HEX_TO_CHAR used > 'A'); the port fixes
 * it, so saved files containing bytes with an 'A' nibble (for example ':' = 0x3A) now
 * decode correctly. For bytes >= 0x80, encode() shifts a signed char and writes '/'
 * instead of a hex digit; decode() undoes it, so the round trip works but the encoded
 * text is not standard hex. That is recorded with QEXPECT_FAIL.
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
	void resultSurvivesArgument();
	void nonAsciiRoundTrip();
};

void TestEncoder::encodeKnownValues_data()
{
	QTest::addColumn<QString>("plain");
	QTest::addColumn<QString>("encoded");

	QTest::newRow("empty") << QString() << QString();
	QTest::newRow("colon") << QStringLiteral(":") << QStringLiteral("3A");
	QTest::newRow("call") << QStringLiteral("log_msg(n);")
		<< QStringLiteral("6C6F675F6D7367286E293B");
}

void TestEncoder::encodeKnownValues()
{
	QFETCH(QString, plain);
	QFETCH(QString, encoded);

	Encoder enc;
	QCOMPARE(QString::fromLatin1(enc.encode(plain)), encoded);
}

void TestEncoder::roundTrip_data()
{
	QTest::addColumn<QString>("plain");

	QString printable;
	for (int c = 0x20; c < 0x7f; c++)
		printable += QChar(c);

	QTest::newRow("empty") << QString();
	QTest::newRow("printable ascii") << printable;
	// ':' (0x3A), 'J' (0x4A), 'Z' (0x5A), 'j' (0x6A), 'z' (0x7A) have an 'A' nibble,
	// the case 1.6.2 decoded wrongly.
	QTest::newRow("A nibbles") << QStringLiteral(":JZjz");
	QTest::newRow("source line") << QStringLiteral("\tlog_msg(\"total\", total);");
}

void TestEncoder::roundTrip()
{
	QFETCH(QString, plain);

	Encoder enc;
	const QString encoded = QString::fromLatin1(enc.encode(plain));
	QCOMPARE(encoded.size(), plain.size() * 2);
	QCOMPARE(QString::fromLatin1(enc.decode(encoded)), plain);
}

void TestEncoder::decodeEveryHexDigit()
{
	// Every digit 0-9 and A-F, high and low nibble.
	const char *szDigits = "0123456789ABCDEF";
	Encoder enc;

	for (int hi = 0; hi < 16; hi++) {
		for (int lo = 0; lo < 16; lo++) {
			const int nValue = (hi << 4) | lo;
			if (nValue == 0 || nValue >= 0x80)
				continue; // 0 terminates the C string; >= 0x80 see nonAsciiRoundTrip
			const QString sHex = QString(QChar(szDigits[hi])) + QChar(szDigits[lo]);
			const char *szDecoded = enc.decode(sHex);
			QVERIFY2(static_cast<unsigned char>(szDecoded[0]) == nValue,
				qPrintable(QStringLiteral("decode(%1)").arg(sHex)));
		}
	}
}

void TestEncoder::resultSurvivesArgument()
{
	// The returned buffer belongs to the Encoder and must stay valid after the
	// argument (and its temporary Latin-1 conversion) is gone.
	Encoder enc;
	const char *szResult = enc.encode(QStringLiteral("abc") + QStringLiteral(":"));
	QCOMPARE(QByteArray(szResult), QByteArray("6162633A"));

	szResult = enc.decode(QStringLiteral("6162633A"));
	QCOMPARE(QByteArray(szResult), QByteArray("abc:"));
}

void TestEncoder::nonAsciiRoundTrip()
{
	// Latin-1 "Gr\u00fc\u00dfe" = 47 72 FC DF 65. encode() shifts a signed char, so a
	// byte >= 0x80 has a high nibble of -1, written as '/' instead of 'F'. decode()
	// reverses that consistently, so the round trip still works, but the encoded text
	// is not standard hex (1.6.2 behavior, kept).
	Encoder enc;
	const QString sPlain = QStringLiteral("Gr\u00fc\u00dfe");
	const QString sEncoded = QString::fromLatin1(enc.encode(sPlain));
	QCOMPARE(QString::fromLatin1(enc.decode(sEncoded)), sPlain);

	QEXPECT_FAIL("", "1.6.2 encode() writes '/' for the high nibble of bytes >= 0x80",
		Continue);
	QCOMPARE(sEncoded, QStringLiteral("4772FCDF65"));
}

QTEST_GUILESS_MAIN(TestEncoder)

#include "tst_encoder.moc"
