/***************************************************************************
 *
 * Copyright (C) 2026 Mikhail Terekhov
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

#include <kconfig_version.h>
#include "kde3config.h"

/*
 * KScope 1.6.2 wrote cscope.proj and kscoperc with the value semantics of
 * KDE 3 KConfig (kdelibs 3.5): the helpers below reproduce its list, bool,
 * number, colour and font parsing on top of the plain string entries of KF6
 * KConfig, so that files move between 1.6.2 and this port without a change in
 * meaning. The string-level escaping (\\, \n, \t, \s) is the same in both
 * versions.
 */

namespace Kde3Config
{

/**
 * Writes pending changes to disk.
 * @param	pConf	The configuration object
 * @return	true if successful, false otherwise
 */
bool syncConfig(KConfig* pConf)
{
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
	return pConf->syncNow();
#else
	return pConf->sync();
#endif
}

/**
 * Splits a string list entry like KDE 3 KConfigBase::readListEntry(): a
 * backslash escapes the next character, a separator ends an item, and a
 * trailing unescaped separator does not start an empty last item.
 * @param	g		The group to read from
 * @param	pKey	The entry key
 * @param	cSep	The list separator (',' by default, ' ' for FileTypes)
 * @return	The list (empty if the key is missing or empty)
 */
QStringList readList(const KConfigGroup& g, const char* pKey, QChar cSep)
{
	QString sValue = g.readEntry(pKey, QString());
	QStringList slResult;
	QString sItem;
	int nLen = sValue.length();

	if (nLen == 0)
		return slResult;
	
	for (int i = 0; i < nLen; i++) {
		if (sValue[i] == QLatin1Char('\\')) {
			if (++i < nLen)
				sItem += sValue[i];
			continue;
		}
		
		if (sValue[i] != cSep) {
			sItem += sValue[i];
			continue;
		}
		
		slResult.append(sItem);
		sItem.clear();
	}
	
	if (sValue[nLen - 1] != cSep ||
		(nLen > 1 && sValue[nLen - 2] == QLatin1Char('\\')))
		slResult.append(sItem);
	
	return slResult;
}

/**
 * Writes a string list entry like KDE 3 KConfigBase::writeEntry(QStringList):
 * separators and backslashes inside items are escaped with a backslash.
 * @param	g		The group to write to
 * @param	pKey	The entry key
 * @param	sl		The list to write
 */
void writeList(KConfigGroup& g, const char* pKey, const QStringList& sl)
{
	QString sValue;
	bool bFirst = true;
	
	for (const QString& sItem : sl) {
		if (!bFirst)
			sValue += QLatin1Char(',');
		bFirst = false;
		
		for (QChar c : sItem) {
			if (c == QLatin1Char(',') || c == QLatin1Char('\\'))
				sValue += QLatin1Char('\\');
			sValue += c;
		}
	}
	
	g.writeEntry(pKey, sValue);
}

/**
 * @param	sValue	An entry value
 * @return	true if KDE 3 KConfig reads the value as the boolean true word
 */
bool isTrue(const QString& sValue)
{
	return sValue == QLatin1String("true") || sValue == QLatin1String("on") ||
		sValue == QLatin1String("yes");
}

/**
 * Reads a boolean entry like KDE 3 KConfigBase::readBoolEntry().
 * @param	g		The group to read from
 * @param	pKey	The entry key
 * @param	bDefault	The value of a missing entry
 * @return	true for "true", "on", "yes" (case-sensitive) or a non-zero number,
 *			false for anything else, including an empty value
 */
bool readBool(const KConfigGroup& g, const char* pKey, bool bDefault)
{
	QString sValue;
	bool bOk;
	
	if (!g.hasKey(pKey))
		return bDefault;
	
	sValue = g.readEntry(pKey, QString());
	if (isTrue(sValue))
		return true;
	
	return sValue.toInt(&bOk) != 0 && bOk;
}

/**
 * Reads a signed number like KDE 3 KConfigBase::readNumEntry().
 * @param	g		The group to read from
 * @param	pKey	The entry key
 * @param	nDefault	The value of a missing or unparsable entry
 * @return	The number (1 for a boolean true word)
 */
int readInt(const KConfigGroup& g, const char* pKey, int nDefault)
{
	QString sValue = g.readEntry(pKey, QString());
	bool bOk;
	int nValue;
	
	if (isTrue(sValue))
		return 1;
	
	nValue = sValue.toInt(&bOk);
	return bOk ? nValue : nDefault;
}

/**
 * Reads an unsigned number like KDE 3 KConfigBase::readUnsignedNumEntry().
 * @param	g		The group to read from
 * @param	pKey	The entry key
 * @param	nDefault	The value of a missing or unparsable entry
 * @return	The number (unlike readInt(), a boolean true word is not
 *			read as 1)
 */
uint readUInt(const KConfigGroup& g, const char* pKey, uint nDefault)
{
	bool bOk;
	uint nValue = g.readEntry(pKey, QString()).toUInt(&bOk);
	
	return bOk ? nValue : nDefault;
}
/**
 * Reads an integer list like KDE 3 KConfigBase::readIntListEntry(): the entry
 * is split as a string list (readList()), and an item that is not a number
 * becomes 0 ("abc,300" reads as 0,300).
 * @param	g		The group to read from
 * @param	pKey	The entry key
 * @return	The list (empty if the key is missing or empty)
 */
QList<int> readIntList(const KConfigGroup& g, const char* pKey)
{
	QList<int> list;
	
	for (const QString& sItem : readList(g, pKey))
		list.append(sItem.toInt());
	
	return list;
}

/**
 * Writes an integer list like KDE 3 KConfigBase::writeEntry() of a Qt 3 int
 * list: the numbers joined with commas (an empty list gives an empty value).
 * @param	g		The group to write to
 * @param	pKey	The entry key
 * @param	list	The list to write
 */
void writeIntList(KConfigGroup& g, const char* pKey, const QList<int>& list)
{
	QStringList sl;
	
	for (int n : list)
		sl.append(QString::number(n));
	
	g.writeEntry(pKey, sl.join(QLatin1Char(',')));
}

/**
 * Reads a colour like KDE 3 KConfigBase::readColorEntry() (results confirmed
 * by tests/port/fixtures/kscoperc/kde3/oddvalues):
 * - a missing or empty entry gives the default;
 * - a value starting with '#' is a colour name ("#102030"); an unparsable one
 *   ("#zzzzzz") gives an invalid colour, not the default;
 * - otherwise the value needs two commas ("r,g,b"), or the default is used
 *   ("invalid", "red", "1,2"); each part that is not a number counts as 0
 *   ("a,b,c" is black), and a part outside 0-255 gives an invalid colour.
 * @param	g			The group to read from
 * @param	pKey		The entry key
 * @param	clrDefault	The colour of a missing or unreadable entry
 * @return	The colour
 */
QColor readColor(const KConfigGroup& g, const char* pKey,
	const QColor& clrDefault)
{
	QString sValue = g.readEntry(pKey, QString());
	int nFirst, nSecond, nRed, nGreen, nBlue;
	
	if (sValue.isEmpty())
		return clrDefault;
	
	if (sValue.startsWith(QLatin1Char('#')))
		return QColor::fromString(sValue);
	
	nFirst = sValue.indexOf(QLatin1Char(','));
	if (nFirst < 0)
		return clrDefault;
	
	nSecond = sValue.indexOf(QLatin1Char(','), nFirst + 1);
	if (nSecond < 0)
		return clrDefault;
	
	nRed = sValue.left(nFirst).toInt();
	nGreen = sValue.mid(nFirst + 1, nSecond - nFirst - 1).toInt();
	nBlue = sValue.mid(nSecond + 1).toInt();
	if (nRed < 0 || nRed > 255 || nGreen < 0 || nGreen > 255 || nBlue < 0 ||
		nBlue > 255)
		return QColor();
	
	return QColor(nRed, nGreen, nBlue);
}

/**
 * Writes a colour like KDE 3 KConfigBase::writeEntry(QColor): "r,g,b", or
 * "invalid" for an invalid colour (which KDE 3 and readColor() read back as
 * the default).
 * @param	g		The group to write to
 * @param	pKey	The entry key
 * @param	clr		The colour to write
 */
void writeColor(KConfigGroup& g, const char* pKey, const QColor& clr)
{
	if (!clr.isValid()) {
		g.writeEntry(pKey, QStringLiteral("invalid"));
		return;
	}
	
	g.writeEntry(pKey, QStringLiteral("%1,%2,%3").arg(clr.red())
		.arg(clr.green()).arg(clr.blue()));
}

namespace
{

/** Number of fields in a Qt 3 QFont::toString() value. */
const int QT3_FONT_FIELDS = 10;

/** The Qt 3 AnyStyle style hint, the largest value Qt 3 knows. */
const int QT3_ANY_STYLE = 5;

/**
 * Maps a Qt 3 font weight (0-99; Light 25, Normal 50, DemiBold 63, Bold 75,
 * Black 87) to the nearest Qt 6 weight.
 * @param	nWeight	The Qt 3 weight
 * @return	The Qt 6 weight
 */
QFont::Weight legacyWeight(int nWeight)
{
	if (nWeight < 38)
		return QFont::Light;
	if (nWeight < 57)
		return QFont::Normal;
	if (nWeight < 69)
		return QFont::DemiBold;
	if (nWeight < 81)
		return QFont::Bold;
	return QFont::Black;
}

/**
 * Maps a Qt 6 font weight to the Qt 3 weight scale (inverse of
 * legacyWeight()).
 * @param	weight	The Qt 6 weight
 * @return	The Qt 3 weight
 */
int qt3Weight(QFont::Weight weight)
{
	if (weight <= QFont::Light)
		return 25;
	if (weight < QFont::DemiBold)
		return 50;
	if (weight < QFont::Bold)
		return 63;
	if (weight < QFont::ExtraBold)
		return 75;
	return 87;
}

/**
 * Builds a font from the fields of a Qt 3 QFont::toString() value (family,
 * pointSizeFloat, pixelSize, styleHint, weight, italic, underline, strikeOut,
 * fixedPitch, rawMode).
 * @param	slFields	The 10 fields
 * @param	font		Receives the font
 * @return	true if fields 1-8 are numbers, false otherwise
 */
bool fontFromQt3Fields(const QStringList& slFields, QFont& font)
{
	double dPointSize;
	int anFields[QT3_FONT_FIELDS];
	bool bOk;
	
	dPointSize = slFields[1].toDouble(&bOk);
	if (!bOk)
		return false;
	
	for (int i = 2; i < QT3_FONT_FIELDS - 1; i++) {
		anFields[i] = slFields[i].toInt(&bOk);
		if (!bOk)
			return false;
	}
	
	font = QFont(slFields[0]);
	if (dPointSize > 0)
		font.setPointSizeF(dPointSize);
	else if (anFields[2] > 0)
		font.setPixelSize(anFields[2]);
	
	// Qt 3 hints 0-5 have the same values in Qt 6; anything else is AnyStyle
	if (anFields[3] < 0 || anFields[3] > QFont::Fantasy)
		anFields[3] = QFont::AnyStyle;
	font.setStyleHint(QFont::StyleHint(anFields[3]));
	font.setWeight(legacyWeight(anFields[4]));
	font.setItalic(anFields[5] != 0);
	font.setUnderline(anFields[6] != 0);
	font.setStrikeOut(anFields[7] != 0);
	font.setFixedPitch(anFields[8] != 0);
	return true;
}

} // namespace

/**
 * Reads a font. KDE 3 KConfigBase::writeEntry(QFont) wrote the 10-field Qt 3
 * QFont::toString() form ("Monospace,11,-1,5,50,0,0,0,0,0"), which is read
 * field by field; any other value is given to the Qt 6 QFont::fromString().
 * @param	g			The group to read from
 * @param	pKey		The entry key
 * @param	fontDefault	The font of a missing or unreadable entry
 * @return	The font
 */
QFont readFont(const KConfigGroup& g, const char* pKey,
	const QFont& fontDefault)
{
	QString sValue = g.readEntry(pKey, QString());
	QStringList slFields;
	QFont font;
	
	if (sValue.isEmpty())
		return fontDefault;
	
	slFields = sValue.split(QLatin1Char(','));
	if (slFields.count() == QT3_FONT_FIELDS)
		return fontFromQt3Fields(slFields, font) ? font : fontDefault;
	
	return font.fromString(sValue) ? font : fontDefault;
}

/**
 * Writes a font in the 10-field Qt 3 QFont::toString() form, so that 1.6.2
 * reads it back: family, point size (-1 for a pixel-sized font), pixel size
 * (-1 for a point-sized font), style hint (at most the Qt 3 AnyStyle), Qt 3
 * weight, italic, underline, strike-out, fixed pitch, raw mode (always 0).
 * @param	g		The group to write to
 * @param	pKey	The entry key
 * @param	font	The font to write
 */
void writeFont(KConfigGroup& g, const char* pKey, const QFont& font)
{
	QStringList slFields;
	int nStyleHint = qMin(int(font.styleHint()), QT3_ANY_STYLE);
	
	slFields << font.family()
		<< (font.pointSizeF() > 0 ? QString::number(font.pointSizeF()) :
			QStringLiteral("-1"))
		<< (font.pointSizeF() > 0 ? QStringLiteral("-1") :
			QString::number(font.pixelSize()))
		<< QString::number(nStyleHint)
		<< QString::number(qt3Weight(font.weight()))
		<< QString::number(font.italic() ? 1 : 0)
		<< QString::number(font.underline() ? 1 : 0)
		<< QString::number(font.strikeOut() ? 1 : 0)
		<< QString::number(font.fixedPitch() ? 1 : 0)
		<< QStringLiteral("0");
	
	g.writeEntry(pKey, slFields.join(QLatin1Char(',')));
}

} // namespace Kde3Config
