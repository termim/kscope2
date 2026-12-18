/*
 * tst_encoder: Qt Test for Encoder (src/frontends/encoder.cpp): the quotes and
 * backslashes around names in the input and output of dot.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <QString>
#include <QtTest>

#include "frontends/encoder.h"

class TestEncoder : public QObject
{
	Q_OBJECT

private Q_SLOTS:
	void names_data();
	void names();
	void unescapeOther();
};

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
	// Not a backslash of escape()
	QCOMPARE(Encoder::unescape("/src/a\\b.c"), QString("/src/a\\b.c"));
	// A name that dot has broken
	QCOMPARE(Encoder::unescape("ab\\\ncd"), QString("abcd"));
	QCOMPARE(Encoder::unescape("ab\\"), QString("ab\\"));
}

QTEST_GUILESS_MAIN(TestEncoder)

#include "tst_encoder.moc"
