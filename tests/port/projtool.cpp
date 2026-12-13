/*
 * projtool.cpp - writes and reads KScope project files with the port's project
 * code; the Qt 6 counterpart of tests/port/kde3/kde3projtool.cpp.
 *
 * Usage:
 *   projtool write <case.in> <dir>   create <dir>/cscope.proj from a case
 *   projtool read <dir>              print the dump of <dir>/cscope.proj
 *
 * Exit status: 0 success, 1 failure, 2 usage error.
 */

#include <cstdio>
#include <QCoreApplication>
#include <QFile>
#include <KLocalizedString>
#include "projcase.h"

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QStringList slArgs = app.arguments();
	QString sError;
	
	KLocalizedString::setApplicationDomain("kscope");
	
	if (slArgs.count() == 4 && slArgs[1] == QLatin1String("write")) {
		ProjCase c;
		if (!parseCase(slArgs[2], c, &sError) ||
			!writeCase(c, slArgs[3], &sError)) {
			fprintf(stderr, "projtool: %s\n", qPrintable(sError));
			return 1;
		}
		return 0;
	}
	
	if (slArgs.count() == 3 && slArgs[1] == QLatin1String("read")) {
		QFile out;
		if (!out.open(stdout, QIODevice::WriteOnly))
			return 1;
		out.write(dumpProject(slArgs[2]).toUtf8());
		return 0;
	}
	
	fprintf(stderr, "usage: projtool write <case.in> <dir> | read <dir>\n");
	return 2;
}
