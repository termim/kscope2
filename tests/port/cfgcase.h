/*
 * cfgcase.h - test cases and dumps of the KScope configuration file (kscoperc).
 *
 * The same formats are implemented for KDE 3 by tests/port/kde3/kde3cfgtool.cpp,
 * so that files and dumps can be compared between KScope 1.6.2 and the port.
 *
 * Case file (one "key=value" per line, '#' comments, values escaped with
 * \\ \n \t \s): cscope=, ctags=, dot=, showtaglist=0|1, editor=a,b,
 * recent[]= (newest first), color.<Key>=#rrggbb,
 * font.<Key>=family|pointSize|bold|italic, opt.<Key>= (Options group keys,
 * booleans 0|1), raw.<Group>/<Key>= (written to the file after store()).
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
QString dump(KScopeConfig& conf, const QString& sFile);
}

#endif
