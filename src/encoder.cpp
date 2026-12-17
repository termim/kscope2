/***************************************************************************
 *
 * Copyright (C) 2006 Elad Lahav (elad_lahav@users.sf.net)
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 ***************************************************************************/

#include <QStringDecoder>
#include "encoder.h"

namespace
{
/**
 * @param	ch	A character written by Encoder::encode() or by KScope 1.6
 * @return	The value of the digit (0-15)
 */
int digitValue(QChar ch)
{
	const int nCode = ch.unicode();

	// KScope 1.6 wrote the characters before '0' ('(' to '/') for the high
	// digits 8 to F
	return (nCode >= 'A' ? nCode - 'A' + 0xA : nCode - '0') & 0xF;
}

/**
 * Determines whether a name is understood by dot and by the parser of saved
 * call trees without quotes.
 * @param	sName	The name to test
 * @return	true for C identifiers that are not keywords, false otherwise
 */
bool isPlainName(const QString& sName)
{
	static const char* const KEYWORDS[] = {"graph", "digraph", "subgraph",
		"node", "edge", "strict", "calltree", "callingtree"};

	if (sName.isEmpty() || sName.at(0).isDigit())
		return false;

	for (const QChar ch : sName) {
		if (ch.unicode() >= 0x80 ||
			(!ch.isLetterOrNumber() && ch != QLatin1Char('_'))) {
			return false;
		}
	}

	// Keywords of dot have no case
	for (const char* szKeyword : KEYWORDS) {
		if (sName.compare(QLatin1String(szKeyword), Qt::CaseInsensitive) == 0)
			return false;
	}

	return true;
}
}

/**
 * Encodes a string.
 * @param	str	The string to encode
 * @return	The bytes of the string in UTF-8, as hexadecimal digits
 */
QByteArray Encoder::encode(const QString& str)
{
	return str.toUtf8().toHex().toUpper();
}

/**
 * Decodes a string.
 * KScope 1.6 wrote the bytes it had read from the source file. They are
 * taken as Latin-1 if they are not valid UTF-8.
 * @param	str	The string to decode
 * @return	The decoded string
 */
QString Encoder::decode(const QString& str)
{
	QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
	QByteArray ba;
	QString sResult;
	qsizetype i;

	ba.reserve(str.size() / 2);
	for (i = 0; i + 1 < str.size(); i += 2) {
		ba.append(static_cast<char>((digitValue(str.at(i)) << 4) |
			digitValue(str.at(i + 1))));
	}

	sResult = decoder(ba);
	return decoder.hasError() ? QString::fromLatin1(ba) : sResult;
}

/**
 * Prepares the name of a function for a saved call tree or for dot.
 * @param	sName	The name
 * @return	The name itself if it is a C identifier, or the name in quotes
 */
QString Encoder::quoteName(const QString& sName)
{
	if (isPlainName(sName))
		return sName;

	return QLatin1Char('"') + escape(sName) + QLatin1Char('"');
}

/**
 * Prepares a text that is written between quotes.
 * @param	str	The text
 * @return	The text, with a backslash before quotes and backslashes
 */
QString Encoder::escape(const QString& str)
{
	QString sResult = str;

	sResult.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
	sResult.replace(QLatin1Char('"'), QLatin1String("\\\""));
	return sResult;
}

/**
 * Restores a text that was found between quotes.
 * @param	str	The text, without the quotes
 * @return	The original text. A backslash before another character than a
 *			quote or a backslash stays, as in files of earlier versions, and
 *			a line that dot has broken is joined again
 */
QString Encoder::unescape(const QString& str)
{
	QString sResult;
	qsizetype i;

	sResult.reserve(str.size());
	for (i = 0; i < str.size(); i++) {
		if (str.at(i) == QLatin1Char('\\') && i + 1 < str.size()) {
			const QChar chNext = str.at(i + 1);
			if (chNext == QLatin1Char('\n')) {
				i++;
				continue;
			}

			if (chNext == QLatin1Char('"') || chNext == QLatin1Char('\\'))
				i++;
		}

		sResult += str.at(i);
	}

	return sResult;
}
