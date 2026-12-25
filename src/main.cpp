/***************************************************************************
 *
 * Copyright (C) 2005 Elad Lahav (elad_lahav@users.sourceforge.net)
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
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

#include <QApplication>
#include <QCommandLineParser>
#include <QLoggingCategory>
#include <KAboutData>
#include <KLocalizedString>

#include "config.h"
#include "app/kscope.h"
#include "config/kscopeconfig.h"

Q_LOGGING_CATEGORY(lcMain, "kscope.app.main", QtInfoMsg)

/**
 * Defines the programme's entry point.
 * Sets up the application data and the command line, creates KScope's main
 * window, and starts the event loop.
 * @param	argc	Number of command line arguments
 * @param	argv	Command line arguments: options and the paths to open
 * @return	Programme's exit value
 */
int main(int argc, char *argv[])
{
	QApplication app(argc, argv);
	KLocalizedString::setApplicationDomain("kscope2");
	
	// Create the "About" data
	KAboutData about(QStringLiteral("kscope2"), i18n("KScope2"),
		QStringLiteral(VERSION),
		i18n("KScope2 is a source-editing environment for C and C-style languages. "
			"It combines the Kate editor component with Cscope, Ctags and Graphviz."),
		KAboutLicense::BSD_2_Clause,
		i18n("(c) 2003-2007, Elad Lahav") + QLatin1Char('\n') +
			i18n("(c) 2026, Mikhail Terekhov"),
		QString(), QStringLiteral("https://github.com/termim/kscope2"),
		QStringLiteral("https://github.com/termim/kscope2/issues"));
	about.addAuthor(i18n("Elad Lahav"), i18n("Original version for KDE 3"),
		QStringLiteral("elad_lahav@users.sf.net"));
	about.addAuthor(i18n("Mikhail Terekhov"), i18n("Version for Qt 6"),
		QStringLiteral("termim@gmail.com"));
	about.addCredit(i18n("Albert Yosher"),
		i18n("Code completion, patches and bug fixes"),
		QStringLiteral("ayosher@users.sf.net"));
	about.addCredit(i18n("Gabor Fekete"), i18n("Bug fixes and patches"),
		QStringLiteral("feketgai@index.hu"));
	about.setTranslator(i18nc("NAME OF TRANSLATORS", "Your names"),
		i18nc("EMAIL OF TRANSLATORS", "Your emails"));
	about.setDesktopFileName(QStringLiteral("io.github.termim.kscope2"));
	KAboutData::setApplicationData(about);
	qCDebug(lcMain) << "component name:" << about.componentName();
	qCDebug(lcMain) << "desktop file:" << QGuiApplication::desktopFileName();
	qCDebug(lcMain) << "UI languages:" << KLocalizedString::languages()
		<< "translations:"
		<< KLocalizedString::availableDomainTranslations("kscope2");
	
	// Parse command line arguments
	QCommandLineParser parser;
	about.setupCommandLine(&parser);
	parser.addPositionalArgument(QStringLiteral("path"),
		i18n("A cscope.out file to open in a temporary project, or a KScope2 "
			"project (a cscope.proj file or a project directory)"),
		QStringLiteral("[path...]"));
	parser.process(app);
	about.processCommandLine(&parser);

	// Create and display the main window (it deletes itself when closed)
	KScope* pKScope = new KScope();
	pKScope->show();  

	// Handle command-line arguments
	const QStringList slArgs = parser.positionalArguments();
	qCDebug(lcMain) << "arguments:" << slArgs;
	qCDebug(lcMain) << "load last project:" << Config().getLoadLastProj();
	if (!slArgs.isEmpty()) {
		pKScope->parseCmdLine(slArgs);
	} else if (Config().getLoadLastProj()) {
		// No arguments given, load the most recent project
		pKScope->openLastProject();
	}
	
	// Make sure Cscope is properly installed
	pKScope->verifyCscope();
	
	// Start the event loop
	const int nResult = app.exec();
	
	// Release the shared icons while the application object still exists
	KScope::releaseSharedIcons();
	qCDebug(lcMain) << "exit code" << nResult;
	return nResult;
}
