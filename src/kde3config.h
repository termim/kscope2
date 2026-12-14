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

#ifndef KDE3CONFIG_H
#define KDE3CONFIG_H

#include <QChar>
#include <QColor>
#include <QFont>
#include <QList>
#include <QString>
#include <QStringList>
#include <KConfig>
#include <KConfigGroup>

/**
 * KDE 3 KConfig (kdelibs 3.5) value semantics on top of KF6 KConfig.
 * KScope 1.6.2 wrote its files (cscope.proj, kscoperc) with KDE 3 KConfig,
 * whose list, boolean, number, colour and font entries are parsed differently
 * from KF6 KConfig. These functions read and write the plain string entries of
 * KF6 KConfig with the KDE 3 rules, so that files move between 1.6.2 and the
 * port without a change in meaning. The rules are taken from KDE 3 itself
 * (tests/port/fixtures/project and tests/port/fixtures/kscoperc, generated in
 * the reference image).
 * The functions are pure: they do not log; callers report the results.
 */
namespace Kde3Config
{
bool syncConfig(KConfig* pConf);
QStringList readList(const KConfigGroup& g, const char* pKey,
	QChar cSep = QLatin1Char(','));
void writeList(KConfigGroup& g, const char* pKey, const QStringList& sl);
bool isTrue(const QString& sValue);
bool readBool(const KConfigGroup& g, const char* pKey, bool bDefault);
int readInt(const KConfigGroup& g, const char* pKey, int nDefault);
uint readUInt(const KConfigGroup& g, const char* pKey, uint nDefault);
QList<int> readIntList(const KConfigGroup& g, const char* pKey);
void writeIntList(KConfigGroup& g, const char* pKey, const QList<int>& list);
QColor readColor(const KConfigGroup& g, const char* pKey,
	const QColor& clrDefault);
void writeColor(KConfigGroup& g, const char* pKey, const QColor& clr);
QFont readFont(const KConfigGroup& g, const char* pKey,
	const QFont& fontDefault);
void writeFont(KConfigGroup& g, const char* pKey, const QFont& font);
}

#endif
