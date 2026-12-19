/*
 * ctagscheck.h - finds a ctags program that the tests can run.
 *
 * KScope supports Exuberant and Universal Ctags only; another program named
 * ctags (such as the one of Emacs) rejects their options, so the tests that run
 * the installed ctags skip instead of failing.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#ifndef CTAGSCHECK_H
#define CTAGSCHECK_H

#include <QProcess>
#include <QStandardPaths>
#include <QString>

/**
 * @return	The path of an installed Exuberant or Universal Ctags, or an empty
 *			string if there is none
 */
inline QString findSupportedCtags()
{
	const QString sCtags = QStandardPaths::findExecutable(QStringLiteral("ctags"));
	if (sCtags.isEmpty())
		return QString();

	QProcess proc;
	proc.start(sCtags, {QStringLiteral("--version")});
	if (!proc.waitForFinished())
		return QString();

	const QString sVersion = QString::fromLocal8Bit(proc.readAllStandardOutput());
	if (!sVersion.contains(QLatin1String("Exuberant Ctags")) &&
		!sVersion.contains(QLatin1String("Universal Ctags")))
		return QString();

	return sCtags;
}

#endif
