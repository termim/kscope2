/*
 * cfgtool.cpp - writes and reads kscoperc through the port's KScopeConfig, in
 * the case/dump format shared with tests/port/kde3/kde3cfgtool.cpp.
 *
 * Usage: cfgtool write <case.in> <file> | read <file>
 */

#include <cstdio>
#include <QFile>
#include <QGuiApplication>
#include "cfgcase.h"
#include "kscopeconfig.h"

int main(int argc, char** argv)
{
	QGuiApplication app(argc, argv);
	QStringList slArgs = app.arguments();
	QString sError;
	
	if (slArgs.count() == 4 && slArgs[1] == QLatin1String("write")) {
		KScopeConfig conf;
		QStringList slRaw;
		
		if (QFile::exists(slArgs[3])) {
			fprintf(stderr, "cfgtool: %s already exists\n",
				qPrintable(slArgs[3]));
			return 1;
		}
		
		// Same start as kde3cfgtool: the defaults of 1.6.2
		conf.setFilePath(slArgs[3]);
		conf.load();
		conf.loadDefault();
		if (!CfgCase::apply(slArgs[2], conf, slRaw, &sError)) {
			fprintf(stderr, "cfgtool: %s\n", qPrintable(sError));
			return 1;
		}
		conf.store();
		
		// Close the file before writing the raw entries to it
		conf.setFilePath(QString());
		if (!CfgCase::writeRaw(slArgs[3], slRaw, &sError)) {
			fprintf(stderr, "cfgtool: %s\n", qPrintable(sError));
			return 1;
		}
		return 0;
	}
	
	if (slArgs.count() == 3 && slArgs[1] == QLatin1String("read")) {
		KScopeConfig conf;
		QFile out;
		
		conf.setFilePath(slArgs[2]);
		conf.load();
		if (!out.open(stdout, QIODevice::WriteOnly))
			return 1;
		out.write(CfgCase::dump(conf, slArgs[2]).toUtf8());
		return 0;
	}
	
	fprintf(stderr, "usage: cfgtool write <case.in> <file> | read <file>\n");
	return 2;
}
