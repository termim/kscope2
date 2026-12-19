/*
 * cfgcase.h - test cases and dumps of the KScope configuration file (kscoperc).
 *
 * The dumps in tests/fixtures/kscoperc/kde3/ were made with KDE 3 in the same
 * format. A dump in native/ replaces the one in kde3/ where KF6 KConfig reads
 * odd values in another way.
 *
 * Case file (one "key=value" per line, '#' comments, values escaped with
 * \\ \n \t \s): cscope=, ctags=, dot=, showtaglist=0|1, editor=a,b,
 * recent[]= (newest first), color.<Key>=#rrggbb (colours of KScope 1.6, ignored),
 * font.<Key>=family|pointSize|bold|italic, opt.<Key>= (Options group keys,
 * booleans 0|1), raw.<Group>/<Key>= (written to the file after store()).
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#ifndef CFGCASE_H
#define CFGCASE_H

#include <QString>
#include <QStringList>

class KScopeConfig;

namespace CfgCase
{
QString escapeValue(const QString& s);
QString unescapeValue(const QString& s);
bool apply(const QString& sCaseFile, KScopeConfig& conf, QStringList& slRaw,
	QString* pError);
bool writeRaw(const QString& sFile, const QStringList& slRaw, QString* pError);
QString expectedPath(const QString& sFixtures, const QString& sCase);
QString dump(KScopeConfig& conf, const QString& sFile);
}

#endif
